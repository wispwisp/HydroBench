// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editcommands.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QDebug>
#include <QImage>
#include <QMenu>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTest>
#include <QUndoStack>

#include <utility>

using namespace Qt::StringLiterals;

namespace {
CanvasView *canvasOf(MainWindow &window)
{
    return window.findChild<CanvasView *>(u"canvasView"_s);
}

EditorScene *sceneOf(MainWindow &window)
{
    CanvasView *canvas = canvasOf(window);
    return canvas ? qobject_cast<EditorScene *>(canvas->scene()) : nullptr;
}

PartItem *partItem(EditorScene *scene, const QString &id)
{
    return dynamic_cast<PartItem *>(sceneItem(scene, id));
}

int partItemCount(EditorScene *scene)
{
    int count = 0;
    for (QGraphicsItem *item : scene->items())
        count += dynamic_cast<PartItem *>(item) ? 1 : 0;
    return count;
}

// Every text item's text, sorted; instrument readings are not labels and are not counted.
QStringList texts(EditorScene *scene)
{
    QStringList result;
    for (QGraphicsItem *item : scene->items()) {
        if (item->data(PartItem::ReadingKey).toBool())
            continue;
        if (auto *text = dynamic_cast<TextItem *>(item))
            result << text->text();
    }
    result.sort();
    return result;
}

// The text item that reads text, or nullptr.
TextItem *textItem(EditorScene *scene, const QString &text)
{
    for (QGraphicsItem *item : scene->items()) {
        auto *textItem = dynamic_cast<TextItem *>(item);
        if (textItem && textItem->text() == text)
            return textItem;
    }
    return nullptr;
}

QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// The tutorial's cold line with a gauge on the reducer, two 3-outlet manifold sections with a cap,
// the leak controller and a floor sensor; their ids in that order, "" for a refused one.
QStringList addCabinet(Project &project)
{
    QStringList ids;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s })
        ids << add(project, type, { .line = Line::Cold, .index = index++ });
    ids << add(project, u"gauge-10"_s, { .host = ids[5] });
    ids << add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    ids << add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 1 });
    ids << add(project, u"manifold-cap"_s, { .line = Line::Cold });
    ids << add(project, u"leak-controller"_s, {});
    ids << add(project, u"floor-sensor"_s, { .x = 200 });
    return ids;
}

// The F05a readability unit; returns the cold ball valve's id.
QString buildUnit(Project &project)
{
    QString valve;
    for (const Line line : { Line::Cold, Line::Hot }) {
        int index = 0;
        QString reducer, tee;
        for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s,
                                     u"reducer"_s, u"tee"_s }) {
            const QString id = add(project, type, { .line = line, .index = index++ });
            if (valve.isEmpty())
                valve = id;
            if (type == u"reducer"_s)
                reducer = id;
            if (type == u"tee"_s)
                tee = id;
        }
        add(project, u"gauge-6"_s, { .host = reducer });
        add(project, u"arrestor"_s, { .host = tee });
        add(project, u"manifold-4"_s, { .line = line, .index = 0 });
        add(project, u"manifold-cap"_s, { .line = line });
    }
    add(project, u"leak-controller"_s, {});
    add(project, u"floor-sensor"_s, { .x = 100 });
    return valve;
}

QStringList designations(const Project &project)
{
    QStringList result;
    for (const QString &id : project.partIds())
        result << project.designation(id);
    return result;
}

QStringList sorted(QStringList list)
{
    list.sort();
    return list;
}

// Each part's item lies on the part's rect.
bool itemsOnTheirRects(EditorScene *scene, const Project &project)
{
    for (const QString &id : project.partIds()) {
        const PartItem *item = partItem(scene, id);
        if (!item || item->sceneBoundingRect() != project.partRect(id))
            return false;
    }
    return partItemCount(scene) == project.partIds().size();
}

void chooseLanguage(MainWindow &window, const QString &code)
{
    auto *menu = window.findChild<QMenu *>(u"languageMenu"_s);
    clickMenuBarItem(window, menu);
    clickMenuItem(menu, window.findChild<QAction *>("languageAction_" + code));
}

void chooseTheme(MainWindow &window, const QString &mode)
{
    auto *settingsMenu = window.findChild<QMenu *>(u"settingsMenu"_s);
    auto *themeMenu = window.findChild<QMenu *>(u"themeMenu"_s);
    clickMenuBarItem(window, settingsMenu);
    openSubmenu(settingsMenu, themeMenu);
    clickMenuItem(themeMenu, window.findChild<QAction *>("themeAction_" + mode));
}

// The scene over the rect, one pixel per unit.
QImage rendered(EditorScene *scene, const QRectF &rect)
{
    QImage image(rect.size().toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene->render(&painter, QRectF(image.rect()), rect);
    return image;
}

// How far, in viewport pixels, the scene point shows from the viewport point.
qreal pixelsBetween(QGraphicsView *view, QPointF scenePos, QPoint viewportPos)
{
    return QLineF(view->viewportTransform().map(scenePos), QPointF(viewportPos)).length();
}

// Counts the viewport's resizes. Past the limit it turns the scroll bars off, which ends a layout
// that would never settle, so that the test fails instead of hanging.
class ViewportResizes : public QObject
{
public:
    static constexpr int Limit = 10; // a settled layout takes 5 at most

    explicit ViewportResizes(QGraphicsView *view)
        : m_view(view)
    {
        view->viewport()->installEventFilter(this);
    }
    // The sizes since the last call.
    QList<QSize> take() { return std::exchange(m_sizes, {}); }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize) {
            m_sizes << static_cast<QResizeEvent *>(event)->size();
            if (m_sizes.size() > Limit) {
                m_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
                m_view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QGraphicsView *m_view;
    QList<QSize> m_sizes;
};
} // namespace

class TestCanvas : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void drawsTheEmptyBoard();
    void drawsPartsWhereTheModelHasThem();
    void defaultViewIsReadable();
    void drawsAFlippedPartMirrored();
    void followsTheModel();
    void zoomsAndFits();
    void fitRefitsOnResizeAgain();
    void fitSettlesAtEveryWindowSize_data();
    void fitSettlesAtEveryWindowSize();
    void fitForgetsTheOnesBefore();
    void pansWithMiddleButtonAndSpace();
    void languageSwitchKeepsDesignations();
};

void TestCanvas::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestCanvas::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
}

void TestCanvas::drawsTheEmptyBoard()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    CanvasView *canvas = canvasOf(window);
    QVERIFY(canvas);
    QCOMPARE(window.centralWidget(), canvas);
    EditorScene *scene = sceneOf(window);
    QVERIFY(scene);

    const QRectF board = scene->boardRect();
    QVERIFY(board.contains(QRectF(0, 0, Board::Width, Board::Height)));
    // The board and the floor under it, without the floor's side overhang (F05a).
    QCOMPARE(board, QRectF(0, 0, Board::Width, Board::FloorBandBottom));
    QVERIFY(fullyVisible(canvas, board));
    // Fitted, not merely visible.
    const QRect shown = canvas->mapFromScene(board).boundingRect();
    const QSize viewport = canvas->viewport()->size();
    QVERIFY(shown.width() >= 0.8 * viewport.width() || shown.height() >= 0.8 * viewport.height());

    QCOMPARE(partItemCount(scene), 0);
    QCOMPARE(texts(scene), (QStringList{ u"Cold"_s, u"Hot"_s }));
    QVERIFY(saveScreenshot(window, u"f05"_s, u"empty-board"_s));
}

// At the default window the cabinet fills the view and its labels can be read (F05a).
void TestCanvas::defaultViewIsReadable()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(window.size(), QSize(1280, 800));
    CanvasView *canvas = canvasOf(window);
    EditorScene *scene = sceneOf(window);
    QVERIFY(canvas && scene);
    // On each line: ball valve, strainer, meter, check valve, reducer with a 0–6 gauge, tee with
    // an arrestor; a 4-outlet section and a cap on each; the controller; a sensor at x 100.
    const QString valve = buildUnit(window.project()); // the cold ball valve's id
    QVERIFY(canvas->transform().m11() >= 0.52);
    QVERIFY(PartItem::DesignationPixelSize * canvas->transform().m11() >= 11);
    QVERIFY(fullyVisible(canvas, QRectF(0, 0, Board::Width, Board::Height)));
    QVERIFY(fullyVisible(canvas, QRectF(0, Board::FloorY - 1, Board::Width, 2)));
    const QGraphicsItem *label = sceneItem(scene, valve)->childItems().value(0);
    QVERIFY(label);
    QVERIFY(canvas->mapFromScene(label->sceneBoundingRect()).boundingRect().height() >= 11);
    QVERIFY(saveScreenshot(window, u"f05a"_s, u"default-view-dark"_s));
    QVERIFY(saveScreenshot(window, u"f07"_s, u"default-view"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(window, u"f05a"_s, u"default-view-light"_s));
    Theme::apply(Theme::Mode::Dark);
    QCoreApplication::processEvents();
    installLanguage(Language::Russian);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(window, u"f05a"_s, u"default-view-ru"_s));
}

void TestCanvas::drawsPartsWhereTheModelHasThem()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    EditorScene *scene = sceneOf(window);
    QVERIFY(scene);
    Project &project = window.project();
    const QStringList ids = addCabinet(project);
    QVERIFY(!ids.contains(QString()));

    QCOMPARE(partItemCount(scene), ids.size());
    for (const QString &id : ids) {
        const PartItem *item = partItem(scene, id);
        QVERIFY2(item, qPrintable(id));
        const QRectF rect = project.partRect(id);
        QCOMPARE(item->sceneBoundingRect(), rect);
        QVERIFY(!item->isFlipped());

        const QString designation = project.designation(id);
        const TextItem *label = textItem(scene, designation);
        QVERIFY2(label, qPrintable(designation));
        const QRectF at = label->sceneBoundingRect();
        if (project.catalog().part(project.part(id)->type)->mount == Mount::Line) {
            QCOMPARE(at.right(), rect.left() - 4);
            QCOMPARE(at.center().y(), rect.center().y());
        } else {
            QCOMPARE(at.bottom(), rect.top());
            QCOMPARE(at.center().x(), rect.center().x());
        }
    }
    QVERIFY(saveScreenshot(window, u"f05"_s, u"board-dark"_s));

    chooseTheme(window, u"light"_s);
    QCOMPARE(Theme::currentMode(), Theme::Mode::Light);
    QVERIFY(saveScreenshot(window, u"f05"_s, u"board-light"_s));
}

void TestCanvas::drawsAFlippedPartMirrored()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    EditorScene *scene = sceneOf(window);
    QVERIFY(scene);
    Project &project = window.project();
    const QString plain = add(project, u"meter"_s, { .line = Line::Cold, .index = 0 });
    PlacedPart part = partFromType(*project.catalog().part(u"meter"_s));
    part.flipped = true;
    const QString flipped = project.addPart(part, { .line = Line::Cold, .index = 1 });
    QVERIFY(!plain.isEmpty() && !flipped.isEmpty());

    QVERIFY(partItem(scene, plain) && partItem(scene, flipped));
    QVERIFY(!partItem(scene, plain)->isFlipped());
    QVERIFY(partItem(scene, flipped)->isFlipped());
    const QImage unflippedImage = rendered(scene, project.partRect(plain));
    const QImage flippedImage = rendered(scene, project.partRect(flipped));
    QVERIFY(flippedImage != unflippedImage); // the meter isn't symmetric top to bottom
    QCOMPARE(flippedImage, unflippedImage.flipped(Qt::Vertical));

    // A flip in the model flips the item.
    PlacedPart update = *project.part(plain);
    update.flipped = true;
    QVERIFY(project.updatePart(update));
    QVERIFY(partItem(scene, plain)->isFlipped());
}

void TestCanvas::followsTheModel()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    EditorScene *scene = sceneOf(window);
    QVERIFY(scene);
    Project &project = window.project();
    const QStringList ids = addCabinet(project);
    QVERIFY(!ids.contains(QString()));
    const QString &reducer = ids[5];
    const QString &gauge = ids[7];
    const QStringList labels = sorted(designations(project) + QStringList{ u"Cold"_s, u"Hot"_s });
    QCOMPARE(texts(scene), labels);

    QSignalSpy selection(scene, &EditorScene::selectionChangedTo);
    scene->select(reducer);
    QCOMPARE(scene->selectedPartId(), reducer);
    QCOMPARE(selection.size(), 1);
    QCOMPARE(selection.last().first().toString(), reducer);

    // The reducer takes its gauge with it, and the parts below move up.
    window.undoStack().push(new RemovePartCommand(project, reducer));
    QVERIFY(!project.part(reducer) && !project.part(gauge));
    QVERIFY(!sceneItem(scene, reducer));
    QVERIFY(!sceneItem(scene, gauge));
    QVERIFY(!textItem(scene, u"PRV1"_s));
    QVERIFY(!textItem(scene, u"PG1"_s));
    QCOMPARE(texts(scene), sorted(designations(project) + QStringList{ u"Cold"_s, u"Hot"_s }));
    QVERIFY(itemsOnTheirRects(scene, project));
    QCOMPARE(scene->selectedPartId(), QString());
    QCOMPARE(selection.size(), 2);
    QCOMPARE(selection.last().first().toString(), QString());

    window.undoStack().undo();
    QVERIFY(partItem(scene, reducer));
    QVERIFY(partItem(scene, gauge));
    QVERIFY(textItem(scene, u"PRV1"_s));
    QVERIFY(textItem(scene, u"PG1"_s));
    QCOMPARE(texts(scene), labels);
    QVERIFY(itemsOnTheirRects(scene, project));

    scene->select(gauge);
    scene->select(QString());
    QCOMPARE(scene->selectedPartId(), QString());
    QCOMPARE(selection.size(), 4);
    QCOMPARE(selection.last().first().toString(), QString());
}

void TestCanvas::zoomsAndFits()
{
    MainWindow window;
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    CanvasView *canvas = canvasOf(window);
    EditorScene *scene = sceneOf(window);
    QVERIFY(canvas && scene);
    auto *viewMenu = window.findChild<QMenu *>(u"viewMenu"_s);
    auto *fit = window.findChild<QAction *>(u"fitAction"_s);
    QVERIFY(viewMenu && fit);
    QVERIFY(viewMenu->actions().contains(fit));
    QCOMPARE(viewMenu->title(), u"View"_s);
    QCOMPARE(fit->text(), u"Fit to window"_s);
    QCOMPARE(fit->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_0));
    QWidget *viewport = canvas->viewport();
    const QPoint centre = viewport->rect().center();
    const qreal fitted = canvas->transform().m11();
    const QRectF board = scene->boardRect();

    // Refitted on resize until the user zooms.
    window.resize(900, 560);
    QTRY_COMPARE(window.size(), QSize(900, 560));
    QVERIFY(fullyVisible(canvas, board));
    QVERIFY(canvas->transform().m11() < fitted);
    window.resize(1280, 800);
    QTRY_COMPARE(window.size(), QSize(1280, 800));
    QCOMPARE(canvas->transform().m11(), fitted);

    // A notch up zooms in about the cursor.
    const QPoint cursor = centre + QPoint(120, 60);
    const QPointF underCursor = canvas->mapToScene(cursor);
    wheel(viewport, cursor, 120);
    const qreal zoomed = canvas->transform().m11();
    QVERIFY(zoomed > fitted);
    QVERIFY(pixelsBetween(canvas, underCursor, cursor) < 1);
    window.resize(900, 560);
    QTRY_COMPARE(window.size(), QSize(900, 560));
    QCOMPARE(canvas->transform().m11(), zoomed);
    window.resize(1280, 800);
    QTRY_COMPARE(window.size(), QSize(1280, 800));

    for (int i = 0; i < 40; ++i)
        wheel(viewport, centre, 120);
    QCOMPARE(canvas->transform().m11(), 8.0);
    QVERIFY(!fullyVisible(canvas, board));
    QTest::keyClick(&window, Qt::Key_0, Qt::ControlModifier);
    QVERIFY(fullyVisible(canvas, board));
    QCOMPARE(canvas->transform().m11(), fitted);

    for (int i = 0; i < 60; ++i)
        wheel(viewport, centre, -120);
    QCOMPARE(canvas->transform().m11(), 0.1);
    QTest::keyClick(&window, Qt::Key_0, Qt::ControlModifier);
    QVERIFY(fullyVisible(canvas, board));
    QCOMPARE(canvas->transform().m11(), fitted);
}

// After a zoom, Fit to window turns refitting on resize back on.
void TestCanvas::fitRefitsOnResizeAgain()
{
    MainWindow window;
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    CanvasView *canvas = canvasOf(window);
    EditorScene *scene = sceneOf(window);
    QVERIFY(canvas && scene);
    auto *fit = window.findChild<QAction *>(u"fitAction"_s);
    QVERIFY(fit);
    const QRectF board = scene->boardRect();
    const qreal fitted = canvas->transform().m11();

    wheel(canvas->viewport(), canvas->viewport()->rect().center(), 120);
    QVERIFY(canvas->transform().m11() > fitted);
    fit->trigger();
    QCOMPARE(canvas->transform().m11(), fitted);
    window.resize(900, 560);
    QTRY_COMPARE(window.size(), QSize(900, 560));
    QVERIFY(fullyVisible(canvas, board));
    QVERIFY(canvas->transform().m11() < fitted);
    window.resize(1280, 800);
    QTRY_COMPARE(window.size(), QSize(1280, 800));
    QCOMPARE(canvas->transform().m11(), fitted);
}

void TestCanvas::fitSettlesAtEveryWindowSize_data()
{
    QTest::addColumn<int>("width");
    for (const int width : { 900, 1280, 1920, 2560 })
        QTest::addRow("%d wide", width) << width;
}

// A fit switches the scroll bars, which resizes the viewport and fits again; that must end.
void TestCanvas::fitSettlesAtEveryWindowSize()
{
    QFETCH(int, width);
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(window.openFile(QStringLiteral(TEST_DATA_DIR "/v1-unit.hydro")));
    CanvasView *canvas = canvasOf(window);
    EditorScene *scene = sceneOf(window);
    QVERIFY(canvas && scene);
    const QRectF board = scene->boardRect();
    ViewportResizes resizes(canvas);

    for (int height = 1100; height >= 200; height -= 5) {
        window.resize(width, height);
        QTRY_COMPARE(window.size(), QSize(width, height));
        QCoreApplication::processEvents();
        const QList<QSize> sizes = resizes.take();
        QVERIFY2(sizes.size() <= ViewportResizes::Limit,
                 qPrintable(u"%1x%2: %3"_s.arg(width).arg(height).arg(QDebug::toString(sizes))));
        QVERIFY(fullyVisible(canvas, board));
        if ((width == 1280 && height == 400) || (width == 1920 && height == 675))
            QVERIFY(saveScreenshot(window, u"canvas"_s, u"%1x%2"_s.arg(width).arg(height)));
    }
}

// In a short window the fit has no horizontal scroll bar; a zoom in or a taller window brings one.
void TestCanvas::fitForgetsTheOnesBefore()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    CanvasView *canvas = canvasOf(window);
    EditorScene *scene = sceneOf(window);
    QVERIFY(canvas && scene);
    auto *fit = window.findChild<QAction *>(u"fitAction"_s);
    QVERIFY(fit);
    const auto bar = [&] { return canvas->horizontalScrollBar()->isVisible(); };

    window.resize(1280, 300);
    QTRY_COMPARE(window.size(), QSize(1280, 300));
    QTRY_VERIFY(!bar());
    const QTransform fitted = canvas->transform();
    wheel(canvas->viewport(), canvas->viewport()->rect().center(), 1200);
    QTRY_VERIFY(bar());
    fit->trigger();
    QTRY_VERIFY(!bar());
    QCOMPARE(canvas->transform(), fitted);

    window.resize(1280, 600);
    QTRY_COMPARE(window.size(), QSize(1280, 600));
    QTRY_VERIFY(bar());
    canvas->keepInView(scene->boardRect().adjusted(-2000, 0, 0, 0));
    QTRY_VERIFY(!bar());
    const QTransform kept = canvas->viewportTransform();
    fit->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(canvas->viewportTransform(), kept);
}

void TestCanvas::pansWithMiddleButtonAndSpace()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    CanvasView *canvas = canvasOf(window);
    EditorScene *scene = sceneOf(window);
    QVERIFY(canvas && scene);
    QWidget *viewport = canvas->viewport();
    Project &project = window.project();
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 0 });
    QVERIFY(!meter.isEmpty());
    const QRectF meterRect = project.partRect(meter);
    const std::optional<Spot> spot = project.spot(meter);
    QSignalSpy selection(scene, &EditorScene::selectionChangedTo);
    const auto untouched = [&] {
        const PartItem *item = partItem(scene, meter);
        return project.spot(meter) == spot && project.partRect(meter) == meterRect && item
                && item->sceneBoundingRect() == meterRect && scene->selectedPartId().isEmpty()
                && selection.isEmpty();
    };

    for (const Qt::MouseButton button : { Qt::MiddleButton, Qt::LeftButton }) {
        const bool space = button == Qt::LeftButton;
        // Starts on the meter: a pan neither moves nor selects it.
        QPoint from = viewportPoint(canvas, meterRect.center());
        QPoint to = from + QPoint(100, 40);
        QPointF grabbed = canvas->mapToScene(from);
        if (space)
            QTest::keyPress(canvas, Qt::Key_Space);
        mouseDrag(viewport, from, to, button);
        if (space)
            QTest::keyRelease(canvas, Qt::Key_Space);
        QVERIFY2(pixelsBetween(canvas, grabbed, to) < 1, space ? "Space" : "middle");
        QVERIFY(untouched());

        // The press of a quick second drag arrives as a double click.
        from = viewportPoint(canvas, meterRect.center());
        to = from - QPoint(100, 40);
        if (space)
            QTest::keyPress(canvas, Qt::Key_Space);
        mouseDrag(viewport, from, to, button);
        grabbed = canvas->mapToScene(to);
        QTest::mouseDClick(viewport, button, {}, to);
        QTest::mouseMove(viewport, from);
        QTest::mouseRelease(viewport, button, {}, from);
        if (space)
            QTest::keyRelease(canvas, Qt::Key_Space);
        QVERIFY2(pixelsBetween(canvas, grabbed, from) < 1, space ? "Space" : "middle");
        QVERIFY(untouched());
    }
}

void TestCanvas::languageSwitchKeepsDesignations()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    EditorScene *scene = sceneOf(window);
    QVERIFY(scene);
    Project &project = window.project();
    QVERIFY(!addCabinet(project).contains(QString()));
    const QStringList before = designations(project);
    QCOMPARE(texts(scene), sorted(before + QStringList{ u"Cold"_s, u"Hot"_s }));
    auto *viewMenu = window.findChild<QMenu *>(u"viewMenu"_s);
    auto *fit = window.findChild<QAction *>(u"fitAction"_s);
    QVERIFY(viewMenu && fit);

    chooseLanguage(window, u"ru"_s);
    QCOMPARE(designations(project), before);
    QCOMPARE(texts(scene), sorted(before + QStringList{ u"Холодная"_s, u"Горячая"_s }));
    QCOMPARE(viewMenu->title(), u"Вид"_s);
    QCOMPARE(fit->text(), u"По размеру окна"_s);
    QVERIFY(saveScreenshot(window, u"f05"_s, u"board-ru"_s));

    chooseLanguage(window, u"kk"_s);
    QCOMPARE(texts(scene), sorted(before + QStringList{ u"Суық"_s, u"Ыстық"_s }));
    QCOMPARE(viewMenu->title(), u"Көрініс"_s);
    QCOMPARE(fit->text(), u"Терезе өлшеміне сыйғызу"_s);
}

QTEST_MAIN(TestCanvas)
#include "tst_canvas.moc"
