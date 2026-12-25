// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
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

#include <QAbstractGraphicsShapeItem>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGraphicsLineItem>
#include <QGraphicsView>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// The tutorial's cold line; the hot one has a single section.
void addLine(Project &project, Line line, int sections)
{
    QString reducer, tee;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s }) {
        const QString id = addPart(project, type, { .line = line, .index = index++ });
        if (type == u"reducer"_s)
            reducer = id;
        if (type == u"tee"_s)
            tee = id;
    }
    addPart(project, u"gauge-10"_s, { .host = reducer });
    addPart(project, u"arrestor"_s, { .host = tee });
    for (int i = 0; i < sections; ++i)
        addPart(project, u"manifold-3"_s, { .line = line, .index = i });
    addPart(project, u"manifold-cap"_s, { .line = line });
}

// The tutorial's unit with its six fixtures and nine pipes.
void ordinaryUnit(Project &project)
{
    addLine(project, Line::Cold, 2);
    addLine(project, Line::Hot, 1);
    addPart(project, u"leak-controller"_s, {});
    addPart(project, u"floor-sensor"_s, { .x = 900 });
    const QList<std::pair<QString, double>> fixtures
            = { { u"kitchen-mixer"_s, 20 },    { u"washbasin-mixer"_s, 160 },
                { u"bath-mixer"_s, 300 },      { u"toilet-cistern"_s, 480 },
                { u"washing-machine"_s, 610 }, { u"dishwasher"_s, 750 } };
    QStringList ids;
    for (const auto &[type, x] : fixtures)
        ids << project.addFixture({ {}, type, x });
    QList<PortRef> cold, hot;
    for (const PortRef &outlet : project.outlets())
        (project.spot(outlet.id)->line == Line::Cold ? cold : hot).append(outlet);
    qsizetype nextCold = 0, nextHot = 0;
    for (qsizetype i = 0; i < ids.size(); ++i) {
        project.addPipe({ {}, cold[nextCold++], { ids[i], u"cold"_s }, u"ppr-20"_s, 8 });
        if (i < 3)
            project.addPipe({ {}, hot[nextHot++], { ids[i], u"hot"_s }, u"ppr-20"_s, 8 });
    }
}

// Takes every pipe off, leaving the unit's manifolds and fixtures.
void unpipe(Project &project)
{
    while (!project.pipes().isEmpty())
        QVERIFY(project.removePipe(project.pipes().first().id));
}

// The line's outlets in board order.
QList<PortRef> outletsOf(const Project &project, Line line)
{
    QList<PortRef> result;
    for (const PortRef &outlet : project.outlets()) {
        const std::optional<Spot> spot = project.spot(outlet.id);
        if (spot && spot->line == line)
            result << outlet;
    }
    return result;
}

struct SideBySide
{
    QString upper;
    QString lower;
    QPointF onUpper; // on the upper pipe's centre line, in the middle of where the two run along
};

// Two pipes whose horizontal stretches run 9 mm apart along at least 40 mm, both from the line if
// one is given; empty ids if there are none.
SideBySide sideBySide(const Project &project, std::optional<Line> line = std::nullopt)
{
    const auto routes = project.pipeRoutes();
    for (const Pipe &a : project.pipes()) {
        for (const Pipe &b : project.pipes()) {
            if (a.id == b.id
                || (line && (project.pipeLine(a.id) != *line || project.pipeLine(b.id) != *line)))
                continue;
            const QList<QPointF> &ra = routes.value(a.id);
            const QList<QPointF> &rb = routes.value(b.id);
            for (qsizetype i = 1; i < ra.size(); ++i) {
                for (qsizetype j = 1; j < rb.size(); ++j) {
                    if (ra[i].y() != ra[i - 1].y() || rb[j].y() != rb[j - 1].y()
                        || rb[j].y() != ra[i].y() + 9)
                        continue;
                    const double left = std::max(std::min(ra[i].x(), ra[i - 1].x()),
                                                 std::min(rb[j].x(), rb[j - 1].x()));
                    const double right = std::min(std::max(ra[i].x(), ra[i - 1].x()),
                                                  std::max(rb[j].x(), rb[j - 1].x()));
                    if (right - left >= 40)
                        return { a.id, b.id, QPointF((left + right) / 2, ra[i].y()) };
                }
            }
        }
    }
    return {};
}

// From the point to the nearest point of the polyline.
double distanceToRoute(const QList<QPointF> &route, QPointF point)
{
    double nearest = std::numeric_limits<double>::infinity();
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QPointF from = route[i - 1];
        const QPointF along = route[i] - from;
        const double lengthSquared = QPointF::dotProduct(along, along);
        const double t = lengthSquared > 0
                ? std::clamp(QPointF::dotProduct(point - from, along) / lengthSquared, 0.0, 1.0)
                : 0.0;
        nearest = std::min(nearest, QLineF(point, from + along * t).length());
    }
    return nearest;
}

// A left press at from and five held moves ending at to, without the release.
void pressAndMove(QWidget *viewport, QPoint from, QPoint to)
{
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    constexpr int moves = 5;
    for (int i = 1; i <= moves; ++i) {
        const QPoint pos = from + (to - from) * i / moves;
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    }
}

// The middle of the route's longest segment.
QPointF middleOfLongest(const QList<QPointF> &route)
{
    QLineF best;
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QLineF segment(route[i - 1], route[i]);
        if (segment.length() > best.length())
            best = segment;
    }
    return best.center();
}
} // namespace

class TestPiping : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void pipesAreDrawnOnTheirRoutes();
    void clickingAPipeSelectsIt();
    void aClickNearTwoPipesSelectsTheNearer();
    void aSelectedPipeStandsOut();
    void deletingAPipe();
    void pipesHideWhileDragging();
    void pipesFollowAMovedFixture();
    void selectedPipeThatEndsIsCleared();
    void screenshots();
    void theToolbarHasThePipeTool();
    void drawingAPipe();
    void thePortRingFollowsTheCursor();
    void refusedEndsSayWhy();
    void escapeAndCancel();
    void doubleClickingAPort();
    void underTheToolNothingMovesOrSelects();
    void undoCancelsThePipeInProgress();
    void theInstructionOutlastsHints();
    void theInstructionComesBackAfterUndo();
    void theInstructionFollowsLanguage();
    void toolbarFollowsLanguage();
    void scenario();

private:
    [[nodiscard]] QPoint at(QPointF scenePos) const { return viewportPoint(canvas, scenePos); }
    [[nodiscard]] PipeItem *pipeItem(const QString &id) const
    {
        return dynamic_cast<PipeItem *>(sceneItem(scene, id));
    }
    [[nodiscard]] QList<PipeItem *> pipeItems() const;
    void clickPipe(const QString &id, Qt::MouseButton button = Qt::LeftButton);
    [[nodiscard]] QToolBar *toolbar() const
    {
        return window->findChild<QToolBar *>(u"mainToolBar"_s);
    }
    [[nodiscard]] QAction *pipeAction() const
    {
        return window->findChild<QAction *>(u"pipeAction"_s);
    }
    [[nodiscard]] QComboBox *systemCombo() const
    {
        return window->findChild<QComboBox *>(u"newPipeSystemCombo"_s);
    }
    void clickPipeButton() const;
    void clickPort(const PortRef &port, Qt::MouseButton button = Qt::LeftButton) const;
    // As the platform sends a double click: a click, then a press that arrives as a double click,
    // and its release.
    void doubleClickPort(const PortRef &port) const;
    // A mouse move with no button held, which the view's mouse tracking delivers.
    void hover(QPointF scenePos) const;
    [[nodiscard]] QString status() const { return window->statusBar()->currentMessage(); }
    // Lets the status bar's message timeout, if one runs, run out now instead of after the hint
    // timeout; true if one ran.
    [[nodiscard]] bool timeOutStatus() const;
    [[nodiscard]] QAbstractGraphicsShapeItem *portRing() const
    {
        return dynamic_cast<QAbstractGraphicsShapeItem *>(sceneItem(scene, u"portRing"_s));
    }
    [[nodiscard]] QGraphicsLineItem *pipePreview() const
    {
        return dynamic_cast<QGraphicsLineItem *>(sceneItem(scene, u"pipePreview"_s));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
};

QList<PipeItem *> TestPiping::pipeItems() const
{
    QList<PipeItem *> result;
    for (QGraphicsItem *each : scene->items()) {
        if (auto *pipe = dynamic_cast<PipeItem *>(each))
            result << pipe;
    }
    return result;
}

void TestPiping::clickPipe(const QString &id, Qt::MouseButton button)
{
    const QPointF point = middleOfLongest(window->project().pipeRoutes().value(id));
    QTest::mouseClick(canvas->viewport(), button, {}, at(point));
}

void TestPiping::clickPipeButton() const
{
    QToolBar *bar = toolbar();
    QVERIFY(bar && pipeAction());
    QWidget *button = bar->widgetForAction(pipeAction());
    QVERIFY(button);
    QTest::mouseClick(button, Qt::LeftButton);
}

void TestPiping::clickPort(const PortRef &port, Qt::MouseButton button) const
{
    QTest::mouseClick(canvas->viewport(), button, {},
                      at(window->project().portPosition(port.id, port.port)));
}

void TestPiping::doubleClickPort(const PortRef &port) const
{
    const QPoint pos = at(window->project().portPosition(port.id, port.port));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, pos);
    QTest::mouseDClick(canvas->viewport(), Qt::LeftButton, {}, pos);
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, {}, pos);
}

bool TestPiping::timeOutStatus() const
{
    // The status bar times a message out with a timer of its own.
    const QList<QTimer *> timers
            = window->statusBar()->findChildren<QTimer *>(Qt::FindDirectChildrenOnly);
    bool ran = false;
    for (QTimer *timer : timers) {
        if (timer->isActive()) {
            timer->start(1);
            ran = true;
        }
    }
    QTest::qWait(20);
    return ran;
}

void TestPiping::hover(QPointF scenePos) const
{
    // A move to where the pointer already is does nothing.
    const QPoint pos = at(scenePos);
    QTest::mouseMove(canvas->viewport(), pos + QPoint(1, 0));
    QTest::mouseMove(canvas->viewport(), pos);
}

void TestPiping::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPiping::init()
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
    // The scenario builds its own unit through the UI.
    if (qstrcmp(QTest::currentTestFunction(), "scenario") != 0)
        ordinaryUnit(window->project());
}

void TestPiping::cleanup()
{
    window.reset();
}

void TestPiping::pipesAreDrawnOnTheirRoutes()
{
    const Project &project = window->project();
    QCOMPARE(project.pipes().size(), 9);
    QCOMPARE(pipeItems().size(), 9);
    const auto routes = project.pipeRoutes();
    for (const Pipe &pipe : project.pipes()) {
        PipeItem *item = pipeItem(pipe.id);
        QVERIFY(item);
        QCOMPARE(item->route(), routes.value(pipe.id));
        QCOMPARE(item->line(), project.pipeLine(pipe.id));
        QCOMPARE(item->zValue(), PipeItem::PipeZ);
    }
    // The cold line's pipes are blue, the hot one's red.
    QCOMPARE(pipeItem(project.pipes().first().id)->line(), Line::Cold);
    QCOMPARE(pipeItem(project.pipes()[1].id)->line(), Line::Hot);
}

void TestPiping::clickingAPipeSelectsIt()
{
    const Project &project = window->project();
    const QString pipe = project.pipes()[1].id;
    const QString part = project.partIds().first();
    QStringList log;
    connect(scene, &EditorScene::selectionChangedTo, this,
            [&log](const QString &id) { log << u"part:"_s + id; });
    connect(scene, &EditorScene::pipeSelectionChangedTo, this,
            [&log](const QString &id) { log << u"pipe:"_s + id; });

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(project.partRect(part).center()));
    QCOMPARE(scene->selectedPartId(), part);
    log.clear();

    clickPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(pipeItem(pipe)->isSelectedLook());
    QCOMPARE(log, QStringList({ u"part:"_s, u"pipe:"_s + pipe }));

    log.clear();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(project.partRect(part).center()));
    QCOMPARE(scene->selectedPartId(), part);
    QCOMPARE(scene->selectedPipeId(), QString());
    QVERIFY(!pipeItem(pipe)->isSelectedLook());
    QCOMPARE(log, QStringList({ u"pipe:"_s, u"part:"_s + part }));

    // A click on the empty board clears a pipe; an unknown id is ignored.
    clickPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    scene->selectPipe(u"nope"_s);
    QCOMPARE(scene->selectedPipeId(), pipe);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at({ 1100, 150 }));
    QCOMPARE(scene->selectedPipeId(), QString());
}

// Neighbouring pipes run 9 mm apart, closer than their 14 mm click areas are wide: a click where
// both areas reach selects the pipe whose centre line is nearer, whichever is drawn on top.
void TestPiping::aClickNearTwoPipesSelectsTheNearer()
{
    const auto [upper, lower, onUpper] = sideBySide(window->project());
    QVERIFY(!upper.isEmpty());
    // Zoomed in, so that a click lands within a fraction of a millimetre of where it is aimed.
    wheel(canvas->viewport(), at(onUpper), 10 * QWheelEvent::DefaultDeltasPerStep);
    QVERIFY(canvas->transform().m11() > 2);
    for (const auto &[offset, nearer] : { std::pair{ 4.0, upper }, std::pair{ 5.0, lower } }) {
        const QPointF click = canvas->mapToScene(at(onUpper + QPointF(0, offset)));
        QVERIFY(pipeItem(upper)->contains(click));
        QVERIFY(pipeItem(lower)->contains(click));
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(click));
        QCOMPARE(scene->selectedPipeId(), nearer);
    }
}

// A selected pipe of either line looks clearly unlike an unselected one in both themes, and what
// it draws stays within half the 9 mm pitch of its centre line, off its neighbours.
void TestPiping::aSelectedPipeStandsOut()
{
    constexpr int scale = 10;                                        // px per mm
    const QList<QPointF> route{ { 5, 20 }, { 40, 20 }, { 40, 38 } }; // with a bend
    for (const Theme::Mode mode : { Theme::Mode::Dark, Theme::Mode::Light }) {
        Theme::apply(mode);
        for (const Line line : { Line::Cold, Line::Hot }) {
            const QColor water
                    = line == Line::Cold ? Theme::coldWaterColor() : Theme::hotWaterColor();
            PipeItem item(u"pipe"_s);
            item.setRoute(route, line);
            item.setSelectedLook(true);
            QVERIFY(item.isSelectedLook());
            QImage image(60 * scale, 50 * scale, QImage::Format_ARGB32);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            painter.setRenderHint(QPainter::Antialiasing); // as the canvas draws
            painter.scale(scale, scale);
            item.paint(&painter, nullptr, nullptr);
            painter.end();

            double farthest = 0;
            int opaque = 0;
            int unlikeWater = 0;
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    const QColor pixel = image.pixelColor(x, y);
                    if (pixel.alpha() == 0)
                        continue;
                    const QPointF mm((x + 0.5) / scale, (y + 0.5) / scale);
                    farthest = std::max(farthest, distanceToRoute(route, mm));
                    if (pixel.alpha() < 255)
                        continue;
                    ++opaque;
                    const double red = pixel.red() - water.red();
                    const double green = pixel.green() - water.green();
                    const double blue = pixel.blue() - water.blue();
                    if (std::sqrt(red * red + green * green + blue * blue) >= 100)
                        ++unlikeWater;
                }
            }
            const QString what = u"%1 %2"_s.arg(mode == Theme::Mode::Dark ? u"dark"_s : u"light"_s,
                                                line == Line::Cold ? u"cold"_s : u"hot"_s);
            // Antialiasing may tint a pixel whose centre lies up to a pixel past the edge.
            QVERIFY2(farthest <= 4.5 + 1.0 / scale,
                     qPrintable(u"%1: %2 mm"_s.arg(what).arg(farthest)));
            QVERIFY2(unlikeWater * 4 >= opaque,
                     qPrintable(u"%1: %2 of %3"_s.arg(what).arg(unlikeWater).arg(opaque)));
        }
    }
    Theme::apply(Theme::Mode::Dark);

    // On the canvas: a cold pipe selected by a click, beside an unselected one 9 mm away.
    const auto [upper, lower, onUpper] = sideBySide(window->project(), Line::Cold);
    QVERIFY(!upper.isEmpty());
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(onUpper));
    QCOMPARE(scene->selectedPipeId(), upper);
    QVERIFY(pipeItem(upper)->isSelectedLook());
    QVERIFY(!pipeItem(lower)->isSelectedLook());
    wheel(canvas->viewport(), at(onUpper), 6 * QWheelEvent::DefaultDeltasPerStep);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"pipe-selected-dark"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"pipe-selected-light"_s));
    Theme::apply(Theme::Mode::Dark);
    QCoreApplication::processEvents();
}

void TestPiping::deletingAPipe()
{
    Project &project = window->project();
    auto *flip = window->findChild<QAction *>(u"flipAction"_s);
    auto *del = window->findChild<QAction *>(u"deleteAction"_s);
    QVERIFY(flip && del);
    const QString pipe = project.pipes()[2].id;

    clickPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    QVERIFY(del->isEnabled());
    QVERIFY(!flip->isEnabled());
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.pipe(pipe));
    QCOMPARE(project.pipes().size(), 8);
    QCOMPARE(scene->selectedPipeId(), QString());
    QVERIFY(!pipeItem(pipe));
    QVERIFY(!del->isEnabled());

    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(project.pipe(pipe));
    QVERIFY(pipeItem(pipe));

    clickPipe(pipe, Qt::RightButton);
    auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
    QVERIFY(menu);
    QTRY_VERIFY(menu->isVisible());
    QCOMPARE(scene->selectedPipeId(), pipe);
    QVERIFY(del->isEnabled());
    QVERIFY(!flip->isEnabled());
    clickMenuItem(menu, del);
    QVERIFY(!project.pipe(pipe));
    QTRY_VERIFY(!menu->isVisible());
}

void TestPiping::pipesHideWhileDragging()
{
    Project &project = window->project();
    const auto allHidden = [this](bool hidden) {
        for (const PipeItem *item : pipeItems()) {
            if (item->isVisible() == hidden)
                return false;
        }
        return true;
    };
    QCOMPARE(pipeItems().size(), 9);
    QVERIFY(allHidden(false));

    dragPartOver(canvas, palette, u"ball-valve"_s, at({ Board::ColdAxis, 300 }));
    QVERIFY(allHidden(true));
    leaveDrag(canvas);
    QVERIFY(allHidden(false));

    const QString fixture = project.fixtures().last().id;
    const QPoint from = at(project.fixtureRect(fixture).center());
    pressAndMove(canvas->viewport(), from, from + QPoint(-30, -40));
    QVERIFY(allHidden(true));
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, {}, from + QPoint(-30, -40));
    QVERIFY(allHidden(false));
}

void TestPiping::pipesFollowAMovedFixture()
{
    Project &project = window->project();
    const QString dishwasher = project.fixtures().last().id; // the dishwasher
    const QString pipe = project.pipeOn({ dishwasher, u"cold"_s })->id;
    QVERIFY(pipeItem(pipe));
    const QPointF before = pipeItem(pipe)->route().last();

    const QPoint press = at(project.fixtureRect(dishwasher).center());
    mouseDrag(canvas->viewport(), press, press + QPoint(190, 0));
    QVERIFY(project.fixture(dishwasher)->x != 750);
    const QPointF inlet = project.portPosition(dishwasher, u"cold"_s);
    QVERIFY(inlet != before);
    QCOMPARE(pipeItem(pipe)->route().last(), inlet);
    QCOMPARE(pipeItem(pipe)->route(), project.pipeRoutes().value(pipe));
}

void TestPiping::selectedPipeThatEndsIsCleared()
{
    Project &project = window->project();
    const QString fixture = project.fixtures()[3].id;
    const QString pipe = project.pipeOn({ fixture, u"cold"_s })->id;
    QStringList log;
    connect(scene, &EditorScene::pipeSelectionChangedTo, this,
            [&log](const QString &id) { log << id; });
    scene->selectPipe(pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    log.clear();

    QVERIFY(project.removeFixture(fixture));
    QCOMPARE(scene->selectedPipeId(), QString());
    QCOMPARE(log, QStringList({ QString() }));
}

void TestPiping::screenshots()
{
    QTest::keyClick(window.get(), Qt::Key_0, Qt::ControlModifier);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"pipes-dark"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"pipes-light"_s));
    Theme::apply(Theme::Mode::Dark);
    QCoreApplication::processEvents();
}

void TestPiping::theToolbarHasThePipeTool()
{
    QToolBar *bar = toolbar();
    QVERIFY(bar);
    QVERIFY(!bar->isMovable());
    QAction *pipe = pipeAction();
    QVERIFY(pipe);
    QVERIFY(pipe->isCheckable());
    QVERIFY(!pipe->isChecked());
    QVERIFY(!pipe->icon().isNull());
    QCOMPARE(pipe->text(), u"Pipe"_s);
    QCOMPARE(pipe->toolTip(), u"Run pipes: click a manifold outlet, then a fixture inlet."_s);
    QVERIFY(bar->widgetForAction(pipe));
    auto *escape = window->findChild<QAction *>(u"pipeEscapeAction"_s);
    QVERIFY(escape);
    QVERIFY(!escape->isEnabled());

    QComboBox *combo = systemCombo();
    QVERIFY(combo);
    QVERIFY(bar->widgetForAction(bar->actions().last()) == combo);
    QStringList ids;
    for (int i = 0; i < combo->count(); ++i)
        ids << combo->itemData(i).toString();
    QCOMPARE(ids, QStringList({ u"ppr-20"_s, u"mp-16"_s, u"pex-16"_s, u"ppr-25"_s, u"mp-20"_s }));
    QCOMPARE(combo->currentIndex(), 0);
    QCOMPARE(combo->currentText(), u"PPR pipe 20 (welded)"_s);
    QCOMPARE(scene->pipeSystem(), u"ppr-20"_s);
}

void TestPiping::drawingAPipe()
{
    Project &project = window->project();
    unpipe(project);
    const QString kitchen = project.fixtures().first().id; // the kitchen mixer
    const PortRef cold = outletsOf(project, Line::Cold).first();
    const PortRef hot = outletsOf(project, Line::Hot).first();

    clickPipeButton();
    QVERIFY(pipeAction()->isChecked());
    QVERIFY(scene->pipeTool());
    QCOMPARE(status(), u"Click a manifold outlet or a fixture inlet to start a pipe."_s);

    clickPort(cold);
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(cold));
    QCOMPARE(status(), u"Click a fixture inlet. Esc cancels."_s);
    QVERIFY(project.pipes().isEmpty());
    clickPort({ kitchen, u"cold"_s });
    QCOMPARE(project.pipes().size(), 1);
    const Pipe *first = project.pipeOn(cold);
    QVERIFY(first);
    QCOMPARE(first->inlet, PortRef({ kitchen, u"cold"_s }));
    QCOMPARE(first->system, u"ppr-20"_s);
    QCOMPARE(first->length, 8.0);
    QCOMPARE(scene->selectedPipeId(), first->id);
    QVERIFY(scene->pipeTool());
    QVERIFY(pipeAction()->isChecked());
    QVERIFY(!scene->pipeStart());
    QCOMPARE(status(), u"Click a manifold outlet or a fixture inlet to start a pipe."_s);

    // The inlet first, then the outlet, with the system chosen on the toolbar.
    chooseComboItem(systemCombo(), u"PEX pipe 16 (axial sleeve)"_s);
    QCOMPARE(scene->pipeSystem(), u"pex-16"_s);
    clickPort({ kitchen, u"hot"_s });
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(PortRef({ kitchen, u"hot"_s })));
    QCOMPARE(status(), u"Click a manifold outlet. Esc cancels."_s);
    clickPort(hot);
    QCOMPARE(project.pipes().size(), 2);
    const Pipe *second = project.pipeOn(hot);
    QVERIFY(second);
    QCOMPARE(second->inlet, PortRef({ kitchen, u"hot"_s }));
    QCOMPARE(second->system, u"pex-16"_s);
    QCOMPARE(second->length, 8.0);
    QCOMPARE(scene->selectedPipeId(), second->id);
    QVERIFY(scene->pipeTool());
    // One undoable edit each.
    QCOMPARE(window->undoStack().count(), 2);
}

void TestPiping::thePortRingFollowsTheCursor()
{
    Project &project = window->project();
    unpipe(project);
    const QList<PortRef> cold = outletsOf(project, Line::Cold);
    const QString kitchen = project.fixtures().first().id;
    QVERIFY(!project.addPipe({ {}, cold[1], { kitchen, u"cold"_s }, u"ppr-20"_s, 8 }).isEmpty());
    QAbstractGraphicsShapeItem *ring = portRing();
    QGraphicsLineItem *preview = pipePreview();
    QVERIFY(ring && preview);
    QCOMPARE(ring->zValue(), 2.0);
    QCOMPARE(preview->zValue(), 2.0);
    const QPointF free = project.portPosition(cold[0].id, cold[0].port);
    const QPointF taken = project.portPosition(cold[1].id, cold[1].port);

    // Off, the tool shows nothing.
    hover(free + QPointF(0, 5));
    QVERIFY(!ring->isVisible());

    clickPipeButton();
    hover(free + QPointF(0, 5));
    QVERIFY(ring->isVisible());
    QCOMPARE(ring->sceneBoundingRect().center(), free);
    QCOMPARE(ring->pen().color(), QApplication::palette().color(QPalette::Highlight));
    hover(taken + QPointF(5, 0));
    QVERIFY(ring->isVisible());
    QCOMPARE(ring->sceneBoundingRect().center(), taken);
    QCOMPARE(ring->pen().color(), Theme::refusedColor());
    // Leaving the canvas, for the toolbar say, puts the ring out.
    QTest::mouseMove(toolbar(), toolbar()->rect().center() + QPoint(200, 0));
    QVERIFY(!ring->isVisible());
    const QPointF far(1100, 300);
    QVERIFY(!project.portNear(far, 50));
    hover(far);
    QVERIFY(!ring->isVisible());
    QVERIFY(!preview->isVisible());

    clickPort(cold[0]);
    QVERIFY(preview->isVisible());
    const QPointF cursor(400, 300);
    QVERIFY(!project.portNear(cursor, 50));
    hover(cursor);
    QCOMPARE(preview->line().p1(), free);
    QVERIFY(QLineF(preview->line().p2(), cursor).length() < 2);
    QVERIFY(!ring->isVisible());
}

void TestPiping::refusedEndsSayWhy()
{
    Project &project = window->project();
    unpipe(project);
    const QList<PortRef> cold = outletsOf(project, Line::Cold);
    const QString kitchen = project.fixtures().first().id;
    QVERIFY(!project.addPipe({ {}, cold[0], { kitchen, u"cold"_s }, u"ppr-20"_s, 8 }).isEmpty());
    clickPipeButton();

    clickPort(cold[0]);
    QCOMPARE(status(), u"That outlet already has a pipe."_s);
    QVERIFY(!scene->pipeStart());

    clickPort(cold[1]);
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(cold[1]));
    clickPort(cold[2]);
    QCOMPARE(status(), u"A pipe runs from a manifold outlet to a fixture inlet."_s);
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(cold[1]));

    clickPort({ kitchen, u"cold"_s });
    QCOMPARE(status(), u"That inlet already has a pipe."_s);
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(cold[1]));
    QCOMPARE(project.pipes().size(), 1);
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"tool-refused"_s));
}

void TestPiping::escapeAndCancel()
{
    Project &project = window->project();
    unpipe(project);
    const PortRef outlet = outletsOf(project, Line::Cold).first();
    auto *escape = window->findChild<QAction *>(u"pipeEscapeAction"_s);
    QVERIFY(escape);
    clickPipeButton();
    QVERIFY(escape->isEnabled());

    clickPort(outlet);
    QVERIFY(scene->pipeStart());
    QTest::keyClick(window.get(), Qt::Key_Escape);
    QVERIFY(!scene->pipeStart());
    QVERIFY(!pipePreview()->isVisible());
    QVERIFY(scene->pipeTool());
    QVERIFY(pipeAction()->isChecked());
    QCOMPARE(status(), u"Click a manifold outlet or a fixture inlet to start a pipe."_s);
    QTest::keyClick(window.get(), Qt::Key_Escape);
    QVERIFY(!pipeAction()->isChecked());
    QVERIFY(!scene->pipeTool());
    QVERIFY(!escape->isEnabled());
    QCOMPARE(status(), u"Ready"_s);

    // Esc reaches the tool with the focus on the toolbar's drop-down too.
    clickPipeButton();
    clickPort(outlet);
    systemCombo()->setFocus();
    QTest::keyClick(systemCombo(), Qt::Key_Escape);
    QVERIFY(!scene->pipeStart());
    QVERIFY(scene->pipeTool());

    clickPort(outlet);
    QVERIFY(scene->pipeStart());
    clickPort(outlet);
    QVERIFY(!scene->pipeStart());
    QVERIFY(scene->pipeTool());

    // A right-click cancels, on a part too, which then shows no menu.
    const QString part = project.partIds().first();
    clickPort(outlet);
    QVERIFY(scene->pipeStart());
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, at(project.partRect(part).center()));
    QVERIFY(!scene->pipeStart());
    QVERIFY(scene->pipeTool());
    QCOMPARE(scene->selectedPartId(), QString());
    auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
    QVERIFY(!menu || !menu->isVisible());

    clickPort(outlet);
    QVERIFY(scene->pipeStart());
    clickPipeButton();
    QVERIFY(!pipeAction()->isChecked());
    QVERIFY(!scene->pipeTool());
    QVERIFY(!scene->pipeStart());
    QVERIFY(!pipePreview()->isVisible());
    QVERIFY(project.pipes().isEmpty());
}

// The first press of a double click already did what a click does; the second does nothing more.
void TestPiping::doubleClickingAPort()
{
    Project &project = window->project();
    unpipe(project);
    const PortRef outlet = outletsOf(project, Line::Cold).first();
    const PortRef inlet{ project.fixtures().first().id, u"cold"_s };
    clickPipeButton();

    doubleClickPort(outlet);
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(outlet));
    QCOMPARE(status(), u"Click a fixture inlet. Esc cancels."_s);

    doubleClickPort(inlet);
    QCOMPARE(project.pipes().size(), 1);
    QCOMPARE(project.pipes().first().outlet, outlet);
    QCOMPARE(project.pipes().first().inlet, inlet);
    QCOMPARE(window->undoStack().count(), 1);
    QVERIFY(!scene->pipeStart());
    QCOMPARE(status(), u"Click a manifold outlet or a fixture inlet to start a pipe."_s);
}

void TestPiping::underTheToolNothingMovesOrSelects()
{
    Project &project = window->project();
    unpipe(project);
    clickPipeButton();
    QVERIFY(scene->pipeTool());

    const QString part = project.partIds().first();
    const QRectF before = project.partRect(part);
    const QPoint press = at(before.center());
    mouseDrag(canvas->viewport(), press, press + QPoint(60, 80));
    QCOMPARE(project.partRect(part), before);
    QCOMPARE(sceneItem(scene, part)->pos(), before.topLeft());
    QCOMPARE(scene->selectedPartId(), QString());

    const QString fixture = project.fixtures().first().id;
    const double x = project.fixture(fixture)->x;
    const QPoint from = at(project.fixtureRect(fixture).center());
    mouseDrag(canvas->viewport(), from, from + QPoint(150, 0));
    QCOMPARE(project.fixture(fixture)->x, x);
    QCOMPARE(sceneItem(scene, fixture)->pos(), project.fixtureRect(fixture).topLeft());
    QCOMPARE(scene->selectedPartId(), QString());
    QCOMPARE(window->undoStack().count(), 0);

    const qsizetype parts = project.partIds().size();
    dropPart(canvas, palette, u"floor-sensor"_s, at({ 1060, Board::FloorY - 20 }));
    QCOMPARE(project.partIds().size(), parts + 1);
    QVERIFY(scene->pipeTool());
    QVERIFY(pipeAction()->isChecked());
}

void TestPiping::undoCancelsThePipeInProgress()
{
    Project &project = window->project();
    unpipe(project);
    clickPipeButton();
    dropPart(canvas, palette, u"washing-machine"_s, at({ 1060, Board::FloorY - 65 }));
    QCOMPARE(project.fixtures().size(), 7);
    const QString machine = project.fixtures().last().id;
    QCOMPARE(project.fixture(machine)->type, u"washing-machine"_s);

    clickPort({ machine, u"cold"_s });
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(PortRef({ machine, u"cold"_s })));
    QVERIFY(pipePreview()->isVisible());
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(!project.fixture(machine));
    QVERIFY(!scene->pipeStart());
    QVERIFY(!pipePreview()->isVisible());
    QVERIFY(scene->pipeTool());
}

// While the tool is on, the status bar keeps its instruction, which has no timeout; a refusal
// shows for the hint timeout, then the instruction comes back.
void TestPiping::theInstructionOutlastsHints()
{
    Project &project = window->project();
    unpipe(project);
    const QList<PortRef> cold = outletsOf(project, Line::Cold);
    clickPipeButton();
    const QString start = u"Click a manifold outlet or a fixture inlet to start a pipe."_s;
    QCOMPARE(status(), start);
    QVERIFY(!timeOutStatus());
    QCOMPARE(status(), start);

    clickPort(cold[0]);
    QCOMPARE(status(), u"Click a fixture inlet. Esc cancels."_s);
    QVERIFY(!timeOutStatus());
    QCOMPARE(status(), u"Click a fixture inlet. Esc cancels."_s);
    clickPort(cold[1]);
    QCOMPARE(status(), u"A pipe runs from a manifold outlet to a fixture inlet."_s);
    QVERIFY(timeOutStatus());
    QCOMPARE(status(), u"Click a fixture inlet. Esc cancels."_s);

    // Off, the status bar is idle again.
    clickPipeButton();
    QCOMPARE(status(), u"Ready"_s);
}

void TestPiping::theInstructionComesBackAfterUndo()
{
    Project &project = window->project();
    unpipe(project);
    const QList<PortRef> cold = outletsOf(project, Line::Cold);
    const QString kitchen = project.fixtures().first().id;
    clickPipeButton();
    clickPort(cold[0]);
    clickPort({ kitchen, u"cold"_s });
    QCOMPARE(project.pipes().size(), 1);

    clickPort({ kitchen, u"hot"_s });
    QCOMPARE(status(), u"Click a manifold outlet. Esc cancels."_s);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QVERIFY(project.pipes().isEmpty());
    QVERIFY(scene->pipeStart());
    QCOMPARE(status(), u"Click a manifold outlet. Esc cancels."_s);
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(project.pipes().size(), 1);
    QCOMPARE(status(), u"Click a manifold outlet. Esc cancels."_s);
}

void TestPiping::theInstructionFollowsLanguage()
{
    Project &project = window->project();
    unpipe(project);
    clickPipeButton();
    installLanguage(Language::Russian);
    QCoreApplication::processEvents();
    QCOMPARE(status(), u"Щёлкните выход коллектора или вход прибора, чтобы начать трубу."_s);

    clickPort(outletsOf(project, Line::Cold).first());
    QCOMPARE(status(), u"Щёлкните вход прибора. Esc — отмена."_s);
    installLanguage(Language::English);
    QCoreApplication::processEvents();
    QCOMPARE(status(), u"Click a fixture inlet. Esc cancels."_s);
}

void TestPiping::toolbarFollowsLanguage()
{
    QComboBox *combo = systemCombo();
    QVERIFY(combo && pipeAction());
    chooseComboItem(combo, u"PEX pipe 16 (axial sleeve)"_s);
    QCOMPARE(combo->currentData().toString(), u"pex-16"_s);

    installLanguage(Language::Russian);
    QCoreApplication::processEvents();
    QCOMPARE(combo->currentText(), u"Труба PEX 16 (аксиальная гильза)"_s);
    QCOMPARE(combo->currentData().toString(), u"pex-16"_s);
    QCOMPARE(scene->pipeSystem(), u"pex-16"_s);
    QCOMPARE(pipeAction()->text(), u"Труба"_s);
}

// The design's scenario: the manifolds built, a kitchen mixer and a washing machine dropped on the
// floor, three pipes drawn, a taken outlet refused, a pipe changed in the panel, deleted and
// brought back, and the mixer moved along the floor with its pipes.
void TestPiping::scenario()
{
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    const auto shown = [this](const QString &name) {
        const auto *label = window->findChild<QLabel *>(name);
        return label && label->isVisible() ? label->text() : QString();
    };
    auto *panelSystem = window->findChild<QComboBox *>(u"pipeSystemCombo"_s);
    auto *panelLength = window->findChild<QDoubleSpinBox *>(u"pipeLengthSpin"_s);
    QVERIFY(panelSystem && panelLength);

    // 1. The tutorial's two manifolds, built through the editor, with a ball valve above each.
    for (const Line line : { Line::Cold, Line::Hot }) {
        QVERIFY(editor->place(u"ball-valve"_s, { .line = line, .index = 0 }));
        const int sections = line == Line::Cold ? 2 : 1;
        for (int i = 0; i < sections; ++i)
            QVERIFY(editor->place(u"manifold-3"_s, { .line = line, .index = i }));
        QVERIFY(editor->place(u"manifold-cap"_s, { .line = line }));
    }
    const QList<PortRef> cold = outletsOf(project, Line::Cold);
    const QList<PortRef> hot = outletsOf(project, Line::Hot);
    QCOMPARE(cold.size(), 6);
    QCOMPARE(hot.size(), 3);
    // Settle the view's zoom, so that every step is drawn at the same one.
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"scenario-1-manifolds"_s));

    // 2. A kitchen mixer and a washing machine dragged from the palette stand on the floor, centred
    // on the drop's x; both are 110 mm wide.
    const QPoint mixerDrop = at({ 300, Board::FloorY - 60 });
    const QPoint machineDrop = at({ 700, Board::FloorY - 60 });
    dropPart(canvas, palette, u"kitchen-mixer"_s, mixerDrop);
    dropPart(canvas, palette, u"washing-machine"_s, machineDrop);
    QCOMPARE(project.fixtures().size(), 2);
    const PlacedFixture mixer = project.fixtures()[0];
    const PlacedFixture machine = project.fixtures()[1];
    QCOMPARE(mixer.type, u"kitchen-mixer"_s);
    QCOMPARE(machine.type, u"washing-machine"_s);
    QCOMPARE(mixer.x, canvas->mapToScene(mixerDrop).x() - 55);
    QCOMPARE(machine.x, canvas->mapToScene(machineDrop).x() - 55);
    QCOMPARE(project.fixtureRect(mixer.id).bottom(), Board::FloorY);
    QCOMPARE(project.fixtureRect(machine.id).bottom(), Board::FloorY);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"scenario-2-fixtures"_s));

    // 3. The Pipe button, then a cold outlet and the mixer's cold inlet, a hot outlet and its hot
    // inlet, another cold outlet and the machine's inlet.
    clickPipeButton();
    QVERIFY(scene->pipeTool());
    clickPort(cold[1]);
    clickPort({ mixer.id, u"cold"_s });
    clickPort(hot[1]);
    clickPort({ mixer.id, u"hot"_s });
    clickPort(cold[3]);
    clickPort({ machine.id, u"cold"_s });
    QCOMPARE(project.pipes().size(), 3);
    const QList<Pipe> drawn = project.pipes();
    QCOMPARE(drawn[0].outlet, cold[1]);
    QCOMPARE(drawn[0].inlet, PortRef({ mixer.id, u"cold"_s }));
    QCOMPARE(drawn[1].outlet, hot[1]);
    QCOMPARE(drawn[1].inlet, PortRef({ mixer.id, u"hot"_s }));
    QCOMPARE(drawn[2].outlet, cold[3]);
    QCOMPARE(drawn[2].inlet, PortRef({ machine.id, u"cold"_s }));
    for (const Pipe &pipe : drawn)
        QCOMPARE(pipe.system, u"ppr-20"_s);
    QCOMPARE(drawn[0].length, 8.0);
    QCOMPARE(drawn[1].length, 8.0);
    QCOMPARE(drawn[2].length, 3.0);
    const QString machinePipe = drawn[2].id;
    QCOMPARE(scene->selectedPipeId(), machinePipe);
    QCOMPARE(shown(u"pipeTitle"_s), u"Pipe"_s);
    QCOMPARE(shown(u"pipeEnds"_s), u"M2 outlet 1 → Washing machine, cold"_s);
    QCOMPARE(panelSystem->currentText(), u"PPR pipe 20 (welded)"_s);
    QCOMPARE(panelLength->value(), 3.0);
    QCOMPARE(window->undoStack().count(), 7 + 2 + 3); // the placements, the drops, the pipes
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"scenario-3-piped"_s));

    // 4. An outlet that has a pipe is ringed in red, and a click on it is refused with its hint.
    const int edits = window->undoStack().count();
    hover(project.portPosition(cold[1].id, cold[1].port));
    QVERIFY(portRing()->isVisible());
    QCOMPARE(portRing()->pen().color(), Theme::refusedColor());
    clickPort(cold[1]);
    QCOMPARE(status(), u"That outlet already has a pipe."_s);
    QVERIFY(!scene->pipeStart());
    QCOMPARE(project.pipes(), drawn);
    QCOMPARE(window->undoStack().count(), edits);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"scenario-4-refused"_s));

    // 5. Esc twice, the first cancelling a pipe in progress: the tool is off. Then the machine's
    // pipe gets PEX 16 and 5 m in the panel.
    clickPort(cold[0]);
    QCOMPARE(scene->pipeStart(), std::optional<PortRef>(cold[0]));
    QTest::keyClick(window.get(), Qt::Key_Escape);
    QVERIFY(!scene->pipeStart());
    QVERIFY(scene->pipeTool());
    QTest::keyClick(window.get(), Qt::Key_Escape);
    QVERIFY(!scene->pipeTool());
    QVERIFY(!pipeAction()->isChecked());
    clickPipe(machinePipe);
    QCOMPARE(scene->selectedPipeId(), machinePipe);
    chooseComboItem(panelSystem, u"PEX pipe 16 (axial sleeve)"_s);
    panelLength->setFocus();
    panelLength->selectAll();
    QTest::keyClicks(panelLength, u"5"_s);
    QTest::keyClick(panelLength, Qt::Key_Return);
    QCOMPARE(project.pipe(machinePipe)->system, u"pex-16"_s);
    QCOMPARE(project.pipe(machinePipe)->length, 5.0);
    QCOMPARE(project.pipeEndFittings(machinePipe),
             QStringList({ u"pex-16-female"_s, u"pex-16-male"_s }));
    QCOMPARE(shown(u"pipeFittings"_s), u"End fittings: PEX 16 × ½″ F, PEX 16 × ½″ M"_s);
    QCOMPARE(window->undoStack().count(), edits + 2);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"scenario-5-pex"_s));

    // 6. Delete on the canvas takes the pipe off; Ctrl+Z brings it back, still PEX 16 and 5 m.
    clickPipe(machinePipe);
    QTest::keyClick(canvas, Qt::Key_Delete);
    QCOMPARE(project.pipes().size(), 2);
    QVERIFY(!project.pipe(machinePipe));
    QVERIFY(!pipeItem(machinePipe));
    QTest::keyClick(canvas, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(project.pipes().size(), 3);
    const Pipe *back = project.pipe(machinePipe);
    QVERIFY(back);
    QCOMPARE(back->outlet, cold[3]);
    QCOMPARE(back->inlet, PortRef({ machine.id, u"cold"_s }));
    QCOMPARE(back->system, u"pex-16"_s);
    QCOMPARE(back->length, 5.0);
    QVERIFY(pipeItem(machinePipe));
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"scenario-6-undone"_s));

    // 7. The mixer dragged along the floor: its pipes end at its inlets' new places.
    const QHash<QString, QPointF> inletsBefore
            = { { u"cold"_s, project.portPosition(mixer.id, u"cold"_s) },
                { u"hot"_s, project.portPosition(mixer.id, u"hot"_s) } };
    const QPoint press = at(project.fixtureRect(mixer.id).center());
    mouseDrag(canvas->viewport(), press, press + QPoint(100, 0));
    const double shift = project.fixture(mixer.id)->x - mixer.x;
    QVERIFY2(shift > 100, qPrintable(QString::number(shift)));
    QCOMPARE(project.fixtureRect(mixer.id).bottom(), Board::FloorY);
    const auto routes = project.pipeRoutes();
    for (const Pipe &pipe : { drawn[0], drawn[1] }) {
        const QPointF inlet = project.portPosition(mixer.id, pipe.inlet.port);
        QCOMPARE(inlet, inletsBefore.value(pipe.inlet.port) + QPointF(shift, 0));
        QCOMPARE(routes.value(pipe.id).last(), inlet);
        QCOMPARE(routes.value(pipe.id).first(),
                 project.portPosition(pipe.outlet.id, pipe.outlet.port));
        QVERIFY(pipeItem(pipe.id));
        QVERIFY(pipeItem(pipe.id)->isVisible());
        QCOMPARE(pipeItem(pipe.id)->route(), routes.value(pipe.id));
    }
    QCOMPARE(project.pipes().size(), 3);
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"scenario-7-moved"_s));

    // The ordinary unit, its six fixtures piped, in both themes.
    window = std::make_unique<MainWindow>();
    ordinaryUnit(window->project());
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"all-six-dark"_s));
    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"f07"_s, u"all-six-light"_s));
    Theme::apply(Theme::Mode::Dark);
    QCoreApplication::processEvents();
}

QTEST_MAIN(TestPiping)
#include "tst_piping.moc"
