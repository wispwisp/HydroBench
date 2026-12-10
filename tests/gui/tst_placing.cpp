// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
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
#include <QApplication>
#include <QCoreApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QGraphicsView>
#include <QImage>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTest>
#include <QTreeWidget>
#include <QUndoStack>
#include <QtMath>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
QString add(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// Meters at the bottom of the line until one more would run past the board's bottom.
void fill(Project &project, Line line)
{
    auto index = int(project.lineParts(line).size());
    while (!add(project, u"meter"_s, { .line = line, .index = index }).isEmpty())
        ++index;
}

void chooseLanguage(MainWindow &window, const QString &code)
{
    auto *menu = window.findChild<QMenu *>(u"languageMenu"_s);
    clickMenuBarItem(window, menu);
    clickMenuItem(menu, window.findChild<QAction *>("languageAction_" + code));
}

QStringList types(const QList<PlacedPart> &parts)
{
    QStringList result;
    for (const PlacedPart &part : parts)
        result << part.type;
    return result;
}

// The selected part's picture over the rect, at the size the canvas shows it, so that the part
// draws the image it cached for the canvas rather than a fresh one at another size. Without the
// selection outline, which lies within 4 units of the picture's edge and is never mirrored: the
// crop is the same at the top and the bottom.
QImage shownPicture(QGraphicsView *canvas, const QRectF &rect)
{
    const qreal scale = canvas->viewportTransform().m11();
    const QSizeF size = rect.size() * scale;
    QImage image(size.toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    canvas->scene()->render(&painter, QRectF(QPointF(), size), rect, Qt::IgnoreAspectRatio);
    painter.end();
    const int margin = qCeil(4 * scale) + 1;
    return image.copy(margin, margin, image.width() - 2 * margin, image.height() - 2 * margin);
}
} // namespace

class TestPlacing : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void paletteProvidesPartDragData();
    void dragIconStaysOffThePreview();
    void buildsTheColdLine();
    void previewShowsWhereThePartLands();
    void previewGoesAwayOnLeaveAndRefusal();
    void previewHidesWhereTheModelGivesNoRect();
    void foreignDragsAreIgnored();
    void refusesWithHints_data();
    void refusesWithHints();
    void placesTheOtherKinds();
    void dropBelowTheManifoldGoesAboveIt();
    void successfulEditClearsTheHint();
    void hintsNamePartsAsThePaletteDoes_data();
    void hintsNamePartsAsThePaletteDoes();
    void partsMakeRoomWhileDragging();
    void partsGoBackWhereThePartHasNoPlace();
    void refusedDragMovesNothing();
    void sectionsMakeRoomAlongTheManifold();

private:
    [[nodiscard]] QPoint at(QPointF scenePos) const; // the viewport point over the scene point
    [[nodiscard]] QString message() const;
    [[nodiscard]] QList<PartItem *> previews() const; // the part items with an empty id
    [[nodiscard]] QStringList coldTypes() const;
    [[nodiscard]] bool nothingShifted() const; // every placed part's item on the model's rect

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QPoint TestPlacing::at(QPointF scenePos) const
{
    return viewportPoint(canvas, scenePos);
}

QString TestPlacing::message() const
{
    return window->statusBar()->currentMessage();
}

QList<PartItem *> TestPlacing::previews() const
{
    QList<PartItem *> result;
    for (QGraphicsItem *item : scene->items()) {
        auto *part = dynamic_cast<PartItem *>(item);
        if (part && part->data(PartItem::IdKey).toString().isEmpty())
            result << part;
    }
    return result;
}

QStringList TestPlacing::coldTypes() const
{
    return types(window->project().lineParts(Line::Cold));
}

bool TestPlacing::nothingShifted() const
{
    const Project &project = window->project();
    return std::ranges::all_of(project.partIds(), [&](const QString &id) {
        return sceneItem(scene, id)->sceneBoundingRect() == project.partRect(id);
    });
}

void TestPlacing::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPlacing::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = window->findChild<PaletteWidget *>(u"paletteTree"_s);
    QVERIFY(palette);
}

void TestPlacing::cleanup()
{
    window.reset();
}

void TestPlacing::paletteProvidesPartDragData()
{
    QVERIFY(palette->mimeTypes().contains(PaletteWidget::PartMimeType));
    QVERIFY(palette->mimeTypes().contains(PaletteWidget::FixtureMimeType));
    QTreeWidgetItem *meter = paletteItem(palette, u"meter"_s);
    QTreeWidgetItem *mixer = paletteItem(palette, u"kitchen-mixer"_s);
    QVERIFY(meter && mixer);
    const std::unique_ptr<QMimeData> data(palette->mimeData({ meter }));
    QVERIFY(data);
    QVERIFY(data->hasFormat(PaletteWidget::PartMimeType));
    QCOMPARE(data->data(PaletteWidget::PartMimeType), QByteArray("meter"));
    // A fixture's row gives its id under the fixture type, never the part type.
    const std::unique_ptr<QMimeData> fixtureData(palette->mimeData({ mixer }));
    QVERIFY(fixtureData);
    QCOMPARE(fixtureData->data(PaletteWidget::FixtureMimeType), QByteArray("kitchen-mixer"));
    QVERIFY(!fixtureData->hasFormat(PaletteWidget::PartMimeType));

    QWidget *viewport = palette->viewport();
    const int distance = QApplication::startDragDistance();
    palette->scrollToItem(mixer);
    QPoint start = palette->visualItemRect(mixer).center();
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    QTest::mouseMove(viewport, start + QPoint(distance + 10, 0));
    auto *fixtureDrag = palette->findChild<QDrag *>();
    QVERIFY(fixtureDrag);
    QCOMPARE(fixtureDrag->mimeData()->data(PaletteWidget::FixtureMimeType),
             QByteArray("kitchen-mixer"));
    QVERIFY(!fixtureDrag->mimeData()->hasFormat(PaletteWidget::PartMimeType));
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, start + QPoint(distance + 10, 0));
    // The finished drag goes before the meter's part, which looks for a new one.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // A press and a short move don't start a drag; moving beyond the start distance does. The
    // offscreen platform ends the drag at once, and Qt deletes the QDrag later.
    palette->scrollToItem(meter);
    start = palette->visualItemRect(meter).center();
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    QTest::mouseMove(viewport, start + QPoint(distance - 2, 0));
    QVERIFY(!palette->findChild<QDrag *>());
    QTest::mouseMove(viewport, start + QPoint(distance + 10, 0));
    auto *drag = palette->findChild<QDrag *>();
    QVERIFY(drag);
    QCOMPARE(drag->mimeData()->data(PaletteWidget::PartMimeType), QByteArray("meter"));
    QCOMPARE(drag->supportedActions(), Qt::CopyAction);
    QVERIFY(!drag->pixmap().isNull());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, start + QPoint(distance + 10, 0));
    QVERIFY(window->project().partIds().isEmpty());
}

// The cursor marks the part's centre, where the preview shows, so the drag icon hangs to the lower
// right of the cursor, small and translucent, and never hides the preview.
void TestPlacing::dragIconStaysOffThePreview()
{
    QTreeWidgetItem *meter = paletteItem(palette, u"meter"_s);
    QVERIFY(meter);
    palette->scrollToItem(meter);
    QWidget *viewport = palette->viewport();
    const QPoint start = palette->visualItemRect(meter).center();
    const QPoint end = start + QPoint(QApplication::startDragDistance() + 10, 0);
    QTest::mousePress(viewport, Qt::LeftButton, {}, start);
    QTest::mouseMove(viewport, end);
    auto *drag = palette->findChild<QDrag *>();
    QVERIFY(drag);
    const QPoint hotSpot = drag->hotSpot();
    const QPixmap pixmap = drag->pixmap();
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, end);

    QCOMPARE(hotSpot, QPoint(0, 0));
    QVERIFY(!pixmap.isNull());
    const qreal ratio = pixmap.devicePixelRatio();
    const QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
    // Parts show at most about 30 px across at the default fit, so the 15 px right of and below
    // the cursor stay clear.
    const int clear = qCeil(15 * ratio);
    int maxAlpha = 0;
    QRect shown;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const int alpha = qAlpha(image.pixel(x, y));
            if (alpha == 0)
                continue;
            QVERIFY2(x >= clear && y >= clear, qPrintable(u"pixel at %1, %2"_s.arg(x).arg(y)));
            maxAlpha = std::max(maxAlpha, alpha);
            shown |= QRect(x, y, 1, 1);
        }
    }
    QVERIFY(maxAlpha > 0);
    QVERIFY(maxAlpha < 255);
    QVERIFY(shown.width() / ratio < palette->iconSize().width());
    QVERIFY(shown.height() / ratio < palette->iconSize().height());
}

// The roadmap's scenario.
void TestPlacing::buildsTheColdLine()
{
    Project &project = window->project();
    QVERIFY(canvas->viewport()->acceptDrops());
    const auto lineBottom = [&] {
        const QList<PlacedPart> &parts = project.lineParts(Line::Cold);
        return parts.isEmpty() ? Board::RiserBottom : project.partRect(parts.last().id).bottom();
    };
    for (const QString &type : { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s })
        dropPart(canvas, palette, type, at({ Board::ColdAxis, lineBottom() + 60 }));
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s }));
    const QList<PlacedPart> &cold = project.lineParts(Line::Cold);
    QStringList designations;
    for (const PlacedPart &part : cold)
        designations << project.designation(part.id);
    QCOMPARE(designations, (QStringList{ u"BV1"_s, u"F1"_s, u"WM1"_s, u"CV1"_s }));
    QCOMPARE(window->undoStack().count(), 4);
    QVERIFY(previews().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"scenario-1-four-parts"_s));

    const double between
            = (project.partRect(cold[2].id).bottom() + project.partRect(cold[3].id).top()) / 2;
    dropPart(canvas, palette, u"reducer"_s, at({ Board::ColdAxis, between }));
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"reducer"_s,
                           u"check-valve"_s }));
    QCOMPARE(project.designation(project.lineParts(Line::Cold)[3].id), u"PRV1"_s);
    QVERIFY(previews().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"scenario-2-reducer"_s));

    const QString meter = cold[2].id;
    const QString reducer = cold[3].id;
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(project.partRect(meter).center()));
    QCOMPARE(scene->selectedPartId(), meter);
    const QRectF meterRect = sceneItem(scene, meter)->sceneBoundingRect();
    const QImage upright = shownPicture(canvas, meterRect);
    auto *editMenu = window->findChild<QMenu *>(u"editMenu"_s);
    auto *flip = window->findChild<QAction *>(u"flipAction"_s);
    QVERIFY(editMenu && flip);
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, flip);
    QVERIFY(project.part(meter)->flipped);
    // The item's cached picture is drawn again, mirrored.
    QCOMPARE(shownPicture(canvas, meterRect), upright.flipped(Qt::Vertical));
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"scenario-3-flipped"_s));

    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(!project.part(meter)->flipped);
    QCOMPARE(shownPicture(canvas, meterRect), upright);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QVERIFY(project.part(meter)->flipped);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(!project.part(meter)->flipped);
    QTest::keyClick(window.get(), Qt::Key_Y, Qt::ControlModifier);
    QVERIFY(project.part(meter)->flipped);

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.partRect(reducer).center()));
    QCOMPARE(scene->selectedPartId(), reducer);
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.part(reducer));
    QCOMPARE(coldTypes(),
             (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s }));
    QCOMPARE(project.partRect(cold[3].id).top(),
             project.partRect(meter).bottom() + Board::JointGap);
    QVERIFY(previews().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"scenario-4-deleted"_s));
}

void TestPlacing::previewShowsWhereThePartLands()
{
    Project &project = window->project();
    const QString valve = add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString check = add(project, u"check-valve"_s, { .line = Line::Cold, .index = 1 });
    QVERIFY(!valve.isEmpty() && !check.isEmpty());
    fill(project, Line::Hot);
    const QStringList before = project.partIds();

    const double gap = (project.partRect(valve).bottom() + project.partRect(check).top()) / 2;
    dragPartOver(canvas, palette, u"meter"_s, at({ Board::ColdAxis, gap }));
    QCOMPARE(previews().size(), 1);
    PartItem *preview = previews().first();
    QVERIFY(preview->isVisible());
    QCOMPARE(preview->opacity(), 0.6);
    QVERIFY(preview->zValue() > dynamic_cast<PartItem *>(sceneItem(scene, valve))->zValue());
    QCOMPARE(preview->sceneBoundingRect(),
             project.rectIfPlaced(u"meter"_s, { .line = Line::Cold, .index = 1 }));
    QVERIFY(!preview->isRefused());
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"preview"_s));

    const QList<PlacedPart> &hot = project.lineParts(Line::Hot);
    dragPartOver(canvas, palette, u"meter"_s,
                 at({ Board::HotAxis, project.partRect(hot[2].id).bottom() + 15 }));
    QCOMPARE(previews().size(), 1);
    preview = previews().first();
    QVERIFY(preview->isVisible());
    QCOMPARE(preview->sceneBoundingRect(),
             project.rectIfPlaced(u"meter"_s, { .line = Line::Hot, .index = 3 }));
    QVERIFY(preview->isRefused());
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"preview-refused"_s));

    // Where a meter has no spot at all, nothing shows.
    dragPartOver(canvas, palette, u"meter"_s, at({ Board::ColdAxis, Board::FloorY }));
    QCOMPARE(previews().size(), 1);
    QVERIFY(!previews().first()->isVisible());

    leaveDrag(canvas);
    QCOMPARE(project.partIds(), before);
}

void TestPlacing::previewGoesAwayOnLeaveAndRefusal()
{
    Project &project = window->project();
    dragPartOver(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(previews().size(), 1);
    leaveDrag(canvas);
    QVERIFY(previews().isEmpty());
    QVERIFY(project.partIds().isEmpty());

    fill(project, Line::Cold);
    const QStringList before = project.partIds();
    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 500 }));
    QCOMPARE(project.partIds(), before);
    QVERIFY(previews().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"refused-drop"_s));

    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, Board::FloorY }));
    QCOMPARE(project.partIds(), before);
    QVERIFY(previews().isEmpty());
}

void TestPlacing::previewHidesWhereTheModelGivesNoRect()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(!add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QRectF coldEnd = project.rectIfPlaced(u"manifold-cap"_s, { .line = Line::Cold });
    QVERIFY(!coldEnd.isNull());
    // The hot line has no manifold, so the model gives a cap there no rect: nothing shows, rather
    // than a preview at the board's top-left.
    const QPoint hot = at({ Board::HotAxis + 100, 600 });
    const QPoint cold = at({ 300, 600 });

    dragPartOver(canvas, palette, u"manifold-cap"_s, hot);
    for (const PartItem *preview : previews())
        QVERIFY(!preview->isVisible());

    moveDrag(canvas, cold);
    QCOMPARE(previews().size(), 1);
    QVERIFY(previews().first()->isVisible());
    QCOMPARE(previews().first()->sceneBoundingRect(), coldEnd);

    moveDrag(canvas, hot);
    for (const PartItem *preview : previews())
        QVERIFY(!preview->isVisible());

    leaveDrag(canvas);
    QVERIFY(previews().isEmpty());
}

void TestPlacing::foreignDragsAreIgnored()
{
    QMimeData text;
    text.setText(u"meter"_s);
    QMimeData fixture; // a fixture id under the part type
    fixture.setData(PaletteWidget::PartMimeType, "kitchen-mixer");
    const QPoint pos = at({ Board::ColdAxis, 300 });
    for (QMimeData *data : { &text, &fixture }) {
        QDragEnterEvent enter(QPointF(pos), Qt::CopyAction, data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas->viewport(), &enter);
        QVERIFY(!enter.isAccepted());
        QDragMoveEvent move(QPointF(pos), Qt::CopyAction, data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas->viewport(), &move);
        QVERIFY(!move.isAccepted());
        QVERIFY(previews().isEmpty());
        QDropEvent drop(QPointF(pos), Qt::CopyAction, data, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas->viewport(), &drop);
        QVERIFY(!drop.isAccepted());
        QVERIFY(previews().isEmpty());
        QVERIFY(window->project().partIds().isEmpty());
        QCOMPARE(window->undoStack().count(), 0);
        QCOMPARE(message(), u"Ready"_s);
    }
}

void TestPlacing::refusesWithHints_data()
{
    QTest::addColumn<QString>("type");
    QTest::addColumn<QPointF>("point"); // in the scene, or from the reducer's side port
    QTest::addColumn<bool>("fromSidePort");
    QTest::addColumn<QString>("hint");

    QTest::newRow("full line") << u"meter"_s << QPointF(Board::ColdAxis, 500) << false
                               << u"No room: the line would run past the bottom of the board."_s;
    QTest::newRow("no tee") << u"gauge-10"_s << QPointF(1000, 600) << false
                            << u"Gauges, arrestors and plugs go on a tee or on the reducer's "
                               "gauge port."_s;
    QTest::newRow("taken port") << u"gauge-6"_s << QPointF(69, 0) << true
                                << u"That port is taken."_s;
    QTest::newRow("no manifold")
            << u"manifold-cap"_s << QPointF(Board::HotAxis + 100, 600) << false
            << u"A cap or an air vent closes a manifold's free end. Place a manifold section "
               "first."_s;
    QTest::newRow("manifold too wide")
            << u"manifold-3"_s << QPointF(300, 600) << false
            << u"No room: the manifold would run into the other line or off the board."_s;
    QTest::newRow("second controller") << u"leak-controller"_s << QPointF(400, 600) << false
                                       << u"The unit already has a leak controller."_s;
    QTest::newRow("sensor on the board") << u"floor-sensor"_s << QPointF(400, 600) << false
                                         << u"Floor sensors go on the floor."_s;
    QTest::newRow("meter on the floor") << u"meter"_s << QPointF(Board::ColdAxis, 1370) << false
                                        << u"Drop parts onto the cabinet board."_s;
}

void TestPlacing::refusesWithHints()
{
    QFETCH(QString, type);
    QFETCH(QPointF, point);
    QFETCH(bool, fromSidePort);
    QFETCH(QString, hint);
    // The cold line: six meters and two 3-outlet sections, so neither a seventh meter nor a third
    // section fits. The hot line: a reducer with a gauge, and no manifold. The leak controller.
    Project &project = window->project();
    for (int i = 0; i < 6; ++i)
        QVERIFY(!add(project, u"meter"_s, { .line = Line::Cold, .index = i }).isEmpty());
    QVERIFY(!add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(!add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 1 }).isEmpty());
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Hot, .index = 0 });
    QVERIFY(!add(project, u"gauge-10"_s, { .host = reducer }).isEmpty());
    QVERIFY(!add(project, u"leak-controller"_s, {}).isEmpty());
    if (fromSidePort)
        point += project.portPosition(reducer, u"side");
    const QStringList before = project.partIds();
    const int commands = window->undoStack().count();

    dropPart(canvas, palette, type, at(point));
    QCOMPARE(project.partIds(), before);
    QCOMPARE(window->undoStack().count(), commands);
    QCOMPARE(message(), hint);
    QVERIFY(previews().isEmpty());
}

void TestPlacing::placesTheOtherKinds()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 1 });
    QVERIFY(!reducer.isEmpty());

    dropPart(canvas, palette, u"gauge-10"_s,
             at(project.portPosition(reducer, u"side") + QPointF(69, 0)));
    QVERIFY(project.sidePart(reducer));
    QCOMPARE(project.sidePart(reducer)->type, u"gauge-10"_s);

    for (int i = 0; i < 2; ++i)
        dropPart(canvas, palette, u"manifold-3"_s,
                 at(project.rectIfPlaced(u"manifold-3"_s, { .line = Line::Cold, .index = i })
                            .center()));
    const QList<PlacedPart> &sections = project.manifold(Line::Cold);
    QCOMPARE(types(sections), (QStringList{ u"manifold-3"_s, u"manifold-3"_s }));
    const QPointF firstOut = project.portPosition(sections[0].id, u"out");
    QCOMPARE(project.portPosition(sections[1].id, u"in"), firstOut + QPointF(Board::JointGap, 0));

    dropPart(canvas, palette, u"manifold-cap"_s,
             at(project.rectIfPlaced(u"manifold-cap"_s, { .line = Line::Cold }).center()));
    const PlacedPart *cap = project.manifoldEnd(Line::Cold);
    QVERIFY(cap);
    QCOMPARE(cap->type, u"manifold-cap"_s);
    QCOMPARE(project.portPosition(cap->id, u"in"),
             project.portPosition(sections[1].id, u"out") + QPointF(Board::JointGap, 0));

    dropPart(canvas, palette, u"leak-controller"_s, at({ 400, 700 }));
    QVERIFY(project.controller());
    QCOMPARE(project.partRect(project.controller()->id).topLeft(),
             QPointF(Board::ControllerX, Board::ControllerY));

    // The drop lands on the viewport pixel nearest to (200, Board::FloorY), within a unit of it.
    const QPoint floor = at({ 200, Board::FloorY });
    dropPart(canvas, palette, u"floor-sensor"_s, floor);
    QCOMPARE(project.sensors().size(), 1);
    const double sensorX = project.partRect(project.sensors().first().id).left();
    QCOMPARE(sensorX, canvas->mapToScene(floor).x() - 35);
    QVERIFY(qAbs(sensorX - 165) <= 1.5);

    QCOMPARE(window->undoStack().count(), 6);
    QVERIFY(previews().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f05"_s, u"all-kinds"_s));
}

void TestPlacing::dropBelowTheManifoldGoesAboveIt()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(!add(project, u"check-valve"_s, { .line = Line::Cold, .index = 1 }).isEmpty());
    const QString section = add(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    QVERIFY(!section.isEmpty());

    dropPart(canvas, palette, u"meter"_s,
             at({ Board::ColdAxis, project.partRect(section).bottom() + 40 }));
    QCOMPARE(coldTypes(), (QStringList{ u"ball-valve"_s, u"check-valve"_s, u"meter"_s }));
    QCOMPARE(project.manifold(Line::Cold).size(), 1);
}

// A hint explains the last refusal, so an edit that goes through takes it away.
void TestPlacing::successfulEditClearsTheHint()
{
    const QString noSidePort
            = u"Gauges, arrestors and plugs go on a tee or on the reducer's gauge port."_s;
    dropPart(canvas, palette, u"gauge-10"_s, at({ 1000, 600 }));
    QCOMPARE(message(), noSidePort);
    dropPart(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 300 }));
    QCOMPARE(window->project().partIds().size(), 1);
    QCOMPARE(message(), u"Ready"_s);

    dropPart(canvas, palette, u"gauge-10"_s, at({ 1000, 600 }));
    QCOMPARE(message(), noSidePort);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(window->project().partIds().isEmpty());
    QCOMPARE(message(), u"Ready"_s);
}

void TestPlacing::hintsNamePartsAsThePaletteDoes_data()
{
    QTest::addColumn<QString>("code");
    QTest::newRow("kk") << u"kk"_s;
    QTest::newRow("ru") << u"ru"_s;
}

// In Russian and Kazakh the hints name the parts as the palette does.
void TestPlacing::hintsNamePartsAsThePaletteDoes()
{
    QFETCH(QString, code);
    chooseLanguage(*window, code);
    const auto catalogName
            = [](const char *source) { return QCoreApplication::translate("Catalog", source); };

    const char *noSidePort
            = "Gauges, arrestors and plugs go on a tee or on the reducer's gauge port.";
    dropPart(canvas, palette, u"gauge-10"_s, at({ 1000, 600 }));
    const QString hint = QCoreApplication::translate("Editor", noSidePort);
    QVERIFY(hint != QLatin1StringView(noSidePort));
    QCOMPARE(message(), hint);
    QVERIFY2(hint.contains(catalogName("Tee").toLower()), qPrintable(hint));
    QVERIFY(saveScreenshot(*window, u"f05"_s, "hint-" + code));

    const char *noManifold
            = "A cap or an air vent closes a manifold's free end. Place a manifold section first.";
    dropPart(canvas, palette, u"manifold-cap"_s, at({ Board::HotAxis + 100, 600 }));
    const QString capHint = QCoreApplication::translate("Editor", noManifold);
    QVERIFY(capHint != QLatin1StringView(noManifold));
    QCOMPARE(message(), capHint);
    QVERIFY2(capHint.contains(catalogName("Manifold cap")), qPrintable(capHint));
    QVERIFY(window->project().partIds().isEmpty());
}

// While a part is dragged over a gap, the parts below it move to where the drop would put them and
// the faded copy sits in the gap; the project doesn't change.
void TestPlacing::partsMakeRoomWhileDragging()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 2 });
    QVERIFY(!meter.isEmpty() && !reducer.isEmpty());
    QVERIFY(!add(project, u"gauge-6"_s, { .host = reducer }).isEmpty());
    QVERIFY(!add(project, u"tee"_s, { .line = Line::Cold, .index = 3 }).isEmpty());
    QVERIFY(!add(project, u"manifold-4"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QStringList before = project.partIds();
    QSignalSpy changes(&project, &Project::changed);

    const double gap = (project.partRect(meter).bottom() + project.partRect(reducer).top()) / 2;
    dragPartOver(canvas, palette, u"check-valve"_s, at({ Board::ColdAxis, gap }));
    const QHash<QString, QRectF> expected
            = project.layoutIfAdded(u"check-valve"_s, { .line = Line::Cold, .index = 2 });
    QVERIFY(!expected.isEmpty());
    for (const QString &id : project.partIds())
        QCOMPARE(sceneItem(scene, id)->sceneBoundingRect(), expected[id]);
    QVERIFY(sceneItem(scene, reducer)->sceneBoundingRect().top() > project.partRect(reducer).top());
    QCOMPARE(previews().size(), 1);
    QCOMPARE(previews().first()->sceneBoundingRect(), expected[QString()]);
    QCOMPARE(project.partIds(), before);
    QCOMPARE(changes.size(), 0);
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(saveScreenshot(*window, u"f05a"_s, u"making-room"_s));

    leaveDrag(canvas);
    QVERIFY(nothingShifted());
    QVERIFY(previews().isEmpty());
}

// Where the part has no spot or no rect, the parts go back to where the model has them.
void TestPlacing::partsGoBackWhereThePartHasNoPlace()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QString meter = add(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
    const QString reducer = add(project, u"reducer"_s, { .line = Line::Cold, .index = 2 });
    QVERIFY(!meter.isEmpty() && !reducer.isEmpty());
    QVERIFY(!add(project, u"gauge-6"_s, { .host = reducer }).isEmpty());
    QVERIFY(!add(project, u"tee"_s, { .line = Line::Cold, .index = 3 }).isEmpty());
    QVERIFY(!add(project, u"manifold-4"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    const QPoint gap
            = at({ Board::ColdAxis,
                   (project.partRect(meter).bottom() + project.partRect(reducer).top()) / 2 });
    const auto reducerShifted = [&] {
        return sceneItem(scene, reducer)->sceneBoundingRect().top()
                > project.partRect(reducer).top();
    };

    dragPartOver(canvas, palette, u"check-valve"_s, gap);
    QVERIFY(reducerShifted());
    moveDrag(canvas, at({ Board::ColdAxis, Board::FloorY }));
    QVERIFY(nothingShifted());
    QCOMPARE(previews().size(), 1);
    QVERIFY(!previews().first()->isVisible());
    moveDrag(canvas, gap);
    QVERIFY(reducerShifted());
    leaveDrag(canvas);

    // The hot line has no manifold, so a cap has no rect there.
    dragPartOver(canvas, palette, u"manifold-cap"_s, at({ Board::HotAxis + 100, 600 }));
    QVERIFY(nothingShifted());
    leaveDrag(canvas);
}

void TestPlacing::refusedDragMovesNothing()
{
    Project &project = window->project();
    fill(project, Line::Cold);
    dragPartOver(canvas, palette, u"meter"_s, at({ Board::ColdAxis, 500 }));
    QCOMPARE(previews().size(), 1);
    QVERIFY(previews().first()->isRefused());
    QVERIFY(nothingShifted());
    leaveDrag(canvas);
}

void TestPlacing::sectionsMakeRoomAlongTheManifold()
{
    Project &project = window->project();
    QVERIFY(!add(project, u"ball-valve"_s, { .line = Line::Hot, .index = 0 }).isEmpty());
    const QString section = add(project, u"manifold-4"_s, { .line = Line::Hot, .index = 0 });
    const QString cap = add(project, u"manifold-cap"_s, { .line = Line::Hot });
    QVERIFY(!section.isEmpty() && !cap.isEmpty());

    const QRectF m4 = project.partRect(section);
    dragPartOver(canvas, palette, u"manifold-2"_s, at({ m4.left() + 10, m4.center().y() }));
    const QHash<QString, QRectF> expected
            = project.layoutIfAdded(u"manifold-2"_s, { .line = Line::Hot, .index = 0 });
    QVERIFY(!expected.isEmpty());
    for (const QString &id : project.partIds())
        QCOMPARE(sceneItem(scene, id)->sceneBoundingRect(), expected[id]);
    QVERIFY(sceneItem(scene, cap)->sceneBoundingRect().left() > project.partRect(cap).left());
    leaveDrag(canvas);
}

QTEST_MAIN(TestPlacing)
#include "tst_placing.moc"
