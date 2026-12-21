// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/conditiontext.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QImage>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QSignalSpy>
#include <QStatusBar>
#include <QStyleOptionGraphicsItem>
#include <QSvgRenderer>
#include <QTest>
#include <QToolBar>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <numbers>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

// Within 1e-3 L/min of the hand value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-3, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

// Within 1e-6 L of the hand value.
#define VERIFY_LITRES(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-6, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

// Within 1e-6 s of the hand value.
#define VERIFY_SECONDS(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-6, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

namespace {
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

// Clicks Pause on the simulation toolbar, so that only the test's own steps move time; false if
// time still runs.
bool pause(MainWindow &window)
{
    auto *bar = window.findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *action = window.findChild<QAction *>(u"pauseAction"_s);
    if (!bar || !action)
        return false;
    QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
    return action->isChecked();
}

constexpr int kPixelsPerMm = 10;

// The box of the item's scene, drawn at kPixelsPerMm on transparency.
QImage draw(QGraphicsItem &item, const QRectF &box)
{
    QGraphicsScene scene;
    scene.addItem(&item);
    QImage image((box.size() * kPixelsPerMm).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, QRectF(image.rect()), box);
    painter.end();
    scene.removeItem(&item);
    return image;
}

// The part alone, at the origin.
QImage draw(PartItem &item)
{
    return draw(item, item.boundingRect());
}

// The pixel at the scene point, in an image of the box.
QColor pixelAt(const QImage &image, const QRectF &box, QPointF mm)
{
    return image.pixelColor(((mm - box.topLeft()) * kPixelsPerMm).toPoint());
}

QRectF mappedBounds(QSvgRenderer &renderer, const QString &id)
{
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}

// Within a few levels of the colour, opaque.
bool near(const QColor &color, const QColor &expected)
{
    constexpr int levels = 3;
    return color.alpha() == 255 && std::abs(color.red() - expected.red()) <= levels
            && std::abs(color.green() - expected.green()) <= levels
            && std::abs(color.blue() - expected.blue()) <= levels;
}

const QColor kAlarmRed(0xE0, 0x40, 0x40);

// The item paints some pixel in kAlarmRed, the leaks' red; painted on its own, so it stays in its
// scene.
bool paintsRed(QGraphicsItem &item)
{
    const QRectF box = item.boundingRect();
    QImage image((box.size() * kPixelsPerMm).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.scale(kPixelsPerMm, kPixelsPerMm);
    painter.translate(-box.topLeft());
    const QStyleOptionGraphicsItem option;
    item.paint(&painter, &option, nullptr);
    painter.end();
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (near(image.pixelColor(x, y), kAlarmRed))
                return true;
        }
    }
    return false;
}

QString add(Project &project, const QString &type, Line line, int index)
{
    return project.addPart(partFromType(*project.catalog().part(type)),
                           { .line = line, .index = index });
}

QString addAt(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

constexpr double ColdX = 130; // mm, the cold axis: where the cold riser joint's water lands

// Two closed ball valves on the line, the riser joint sealed with a gasket on its thread, so it
// seeps with every valve closed.
void riserSeep(Project &project, Line line = Line::Cold)
{
    const QString first = add(project, u"ball-valve"_s, line, 0);
    add(project, u"ball-valve"_s, line, 1);
    project.setJointChoice(riserId(line) + u'|' + first, { FittingWay::Plain, { u"gasket"_s } });
}

// The joint leak at the cold riser that riserSeep() makes; a default Leak if none.
Leak riserLeak(const Simulation &simulation)
{
    for (const Leak &leak : simulation.leaks()) {
        if (leak.kind == LeakKind::Joint && leak.id.startsWith(riserId(Line::Cold)))
            return leak;
    }
    return {};
}

// A floor sensor whose picture is centred on x; it is 70 mm wide.
QString addSensorAround(Project &project, double x)
{
    return addAt(project, u"floor-sensor"_s, { .x = x - 35 });
}

QString addController(Project &project)
{
    return addAt(project, u"leak-controller"_s, {});
}

// On each line a ball valve, a motorized valve and a manifold-2 with a cap; the cold riser joint
// sealed with a gasket on its thread; a controller and a sensor in the riser's water. Returns the
// cold ball valve.
QString guardedUnit(Project &project)
{
    QString coldValve;
    for (const Line line : { Line::Cold, Line::Hot }) {
        const QString valve = add(project, u"ball-valve"_s, line, 0);
        add(project, u"motorized-valve"_s, line, 1);
        addAt(project, u"manifold-2"_s, { .line = line, .index = 0 });
        addAt(project, u"manifold-cap"_s, { .line = line });
        if (line == Line::Cold)
            coldValve = valve;
    }
    project.setJointChoice(riserId(Line::Cold) + u'|' + coldValve,
                           { FittingWay::Plain, { u"gasket"_s } });
    addController(project);
    addSensorAround(project, ColdX);
    return coldValve;
}

// A cold ball valve and a manifold-2 with a cap, a washing machine piped from outlet 1, the valve
// and the outlet open. Returns the machine.
QString machineUnit(Project &project, Simulation &simulation)
{
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { section, u"outlet-1"_s }, { machine, u"cold"_s }, u"ppr-20"_s, 8 });
    simulation.setOpen(valve, 0, true);
    simulation.setOpen(section, 1, true);
    return machine;
}

enum Setup : std::uint8_t {
    GasketOnThread,
    WindingOnNut,
    BurstHose,
    Drip,
    Damage,
    WetSensor,
    Alarm,
    ValvesShut,
    RiserJoint,
    ShutWithoutMotorized
};

// Builds the setup on the project and returns the kind of the condition it names.
Condition::Kind build(Setup setup, Project &project, Simulation &simulation)
{
    switch (setup) {
    case GasketOnThread:
    case WindingOnNut: {
        // A ball valve with the next part on its outlet: straight in with one seal, or through a
        // union with a seal at its nut and one at its thread.
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString second = setup == GasketOnThread
                ? add(project, u"ball-valve"_s, Line::Cold, 1)
                : add(project, u"motorized-valve"_s, Line::Cold, 1);
        project.setJointChoice(
                first + u'|' + second,
                setup == GasketOnThread
                        ? JointChoice{ FittingWay::Plain, { u"gasket"_s } }
                        : JointChoice{ FittingWay::Union, { u"flax-paste"_s, u"flax-paste"_s } });
        simulation.setOpen(first, 0, true);
        return Condition::Kind::Leak;
    }
    case BurstHose:
    case Drip:
        simulation.setFault(machineUnit(project, simulation),
                            setup == BurstHose ? FixtureFault::BurstHose : FixtureFault::Drip);
        return Condition::Kind::Leak;
    case Damage: {
        // A check valve, rated 10 bar, between two ball valves; the second stays closed.
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        add(project, u"check-valve"_s, Line::Cold, 1);
        add(project, u"ball-valve"_s, Line::Cold, 2);
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        simulation.setOpen(first, 0, true);
        return Condition::Kind::Leak;
    }
    case WetSensor:
        riserSeep(project);
        addSensorAround(project, ColdX);
        simulation.step(1);
        return Condition::Kind::WetSensor;
    case Alarm:
        riserSeep(project);
        addController(project);
        addSensorAround(project, ColdX);
        simulation.step(1);
        return Condition::Kind::Alarm;
    case ValvesShut:
        simulation.setOpen(guardedUnit(project), 0, true);
        simulation.step(11); // past the drive time
        return Condition::Kind::ValvesShut;
    case RiserJoint:
        riserSeep(project);
        return Condition::Kind::Leak;
    case ShutWithoutMotorized:
        riserSeep(project);
        addController(project);
        addSensorAround(project, ColdX);
        simulation.step(11);
        return Condition::Kind::ValvesShut;
    }
    return Condition::Kind::Leak;
}

std::optional<Condition> firstOf(const QList<Condition> &conditions, Condition::Kind kind)
{
    for (const Condition &condition : conditions) {
        if (condition.kind == kind)
            return condition;
    }
    return std::nullopt;
}

// Refuses the kinds in refused with its answer, lets the rest through, and records every action
// it is asked about.
class KindGate : public ActionGate
{
public:
    QList<UserAction::Kind> refused;
    QList<UserAction> asked;
    QString refusal(const UserAction &action) override
    {
        asked << action;
        return refused.contains(action.kind) ? u"Not now."_s : QString();
    }
};

// The window with its open popups painted over it where they show, saved as saveScreenshot()
// saves a widget.
bool saveWithPopups(QWidget &window, const QList<QWidget *> &popups, const QString &step)
{
    const QString dir = QStringLiteral(SCREENSHOT_DIR);
    if (!QDir().mkpath(dir))
        return false;
    QPixmap pixmap = window.grab();
    QPainter painter(&pixmap);
    for (QWidget *popup : popups)
        painter.drawPixmap(window.mapFromGlobal(popup->pos()), popup->grab());
    painter.end();
    return pixmap.save(dir + u"/f09-"_s + step + u".png"_s);
}

// Clicks ×60 on the simulation toolbar; false if time doesn't run.
bool runAt60(MainWindow &window)
{
    auto *bar = window.findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *action = window.findChild<QAction *>(u"speed60Action"_s);
    if (!bar || !action)
        return false;
    QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
    return action->isChecked();
}

// Runs time at ×60 until done() holds after a tick, then clicks Pause; false if it never holds
// or time doesn't stop.
template<typename Done>
bool runUntil(MainWindow &window, Done done)
{
    const bool reached = runAt60(window) && QTest::qWaitFor(done, 30000);
    return pause(window) && reached;
}

// The laws of the plan's global constraints, written out for the scenario's hand values: bar per
// (L/min)².
double lossR(double zeta, double boreMm) // ζ·ρ/(2A²)
{
    const double area = std::numbers::pi * (boreMm / 2000) * (boreMm / 2000);
    return zeta * 500 / (3.6e14 * area * area);
}

constexpr double DriveTime = 10; // s, the motorized valve's (catalog)

// The simulation's leak with that key; a default Leak if none.
Leak leakOf(const Simulation &simulation, const QString &key)
{
    for (const Leak &leak : simulation.leaks()) {
        if (leak.key == key)
            return leak;
    }
    return {};
}

double floorLitres(const Simulation &simulation) // on the whole floor
{
    double litres = 0;
    for (const Stretch &stretch : simulation.floor())
        litres += stretch.litres;
    return litres;
}

// The scenario's unit, by id.
struct ScenarioUnit
{
    QString coldValve, coldMotor, coldSection, hotValve, hotMotor, controller, machine;
};
} // namespace

class TestProtecting : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void wetSensorDrawsWater();
    void alarmLightsTheLight();
    void dropsHangBelowThePoint();
    void puddleSpansItsStretch();
    void conditionTexts_data();
    void conditionTexts();
    void hintTexts();
    void nothingReopenedWithoutAMotorizedValve();
    void conditionTextsFollowLanguage();
    void pictures();
    void leaksShowTheirFlowAndDrops();
    void poursKeepTheirLabels();
    void floorShowsStretchesAndLitres_data();
    void floorShowsStretchesAndLitres();
    void litresKeepClearOfFixtureReadings();
    void wetSensorAndAlarmFollowTheSimulation();
    void dropsHideWhileAPartIsMoved();
    void dropsStayAboveARestoredPart();
    void boardWithLeaks();
    void faultMenuOnFixturesOnly();
    void faultMenuSetsTheFault();
    void refusedFaultChangesNothing();
    void choosingTheSameFaultAsksNothing();
    void clickOnWetSensorMops();
    void dragFromWetSensorMovesWithoutMopping();
    void clickOnPuddleMops();
    void controllerClickResets();
    void controllerRefusesWhileWet();
    void resetWithoutAMotorizedValveSaysNothing();
    void knobRefusedWhileTheAlarmHolds();
    void mopAndResetAskTheGate();
    void pointerShowsMopAndReset();
    void pipeToolClicksDoNotMopOrReset();
    void dragOffTheControllerDoesNotReset();
    void dragOffAPuddleDoesNotMop();
    void resetDuringTheDriveClaimsNothingOpened();
    void resetDuringTheDriveNamesOnlyWhatItOpened();
    void escCancelsAPressOnTheController();
    void escCancelsAPressOnAPuddle();
    void controllerDeletedDuringThePressDoesNothing();
    void clicksAreNotEdits();
    void menuAndHintsFollowLanguage();
    void statusBarShowsTheNewestCondition();
    void poursAreNotConditions();
    void brokenPipeAndJointAreNamed_data();
    void brokenPipeAndJointAreNamed();
    void brokenPipeAndJointAreNamedInRussianAndKazakh_data();
    void brokenPipeAndJointAreNamedInRussianAndKazakh();
    void brokenPipeDripsFromItsMiddle();
    void brokenPartHasReplace();
    void brokenPipeHasReplace();
    void brokenJointHasOnlyReplace();
    void replacingAboveTheRatingHints();
    void replacingHintsFollowLanguage();
    void replaceAsksTheGateAndTheTest();
    void hintStaysUntilItsTimeout();
    void conditionsFollowLanguage();
    void scenarioFlaxOnAUnion();
    void scenarioBurstHoseToReset();
    void scenarioWithoutASensorWaterPilesUp();

private:
    [[nodiscard]] QGraphicsScene *scene() const;
    [[nodiscard]] PartItem *partItem(const QString &id) const;
    [[nodiscard]] CanvasView *canvas() const;
    [[nodiscard]] EditorScene *editorScene() const;
    [[nodiscard]] QPoint at(QPointF scenePos) const; // the viewport point over the scene point
    void click(QPointF scenePos, Qt::MouseButton button = Qt::LeftButton);
    // The scene point over a valve's handle: outlet 0 is a part's own valve, n the one on a
    // manifold section's outlet-<n>.
    [[nodiscard]] QPointF handleOf(const QString &valve, int outlet = 0) const;
    // A left press at the scene point, a move past the drag distance and back, and the release
    // there.
    void dragAwayAndBack(QPointF scenePos);
    // The shape of the canvas's cursor once the mouse has moved over the scene point.
    Qt::CursorShape pointerOver(QPointF scenePos);
    // Right-clicks the fixture and opens the Fault submenu of its menu; nullptr if it has none.
    QMenu *openFaultMenu(const QString &fixture);
    // Chooses the action, by object name, in the fixture's Fault menu; false if it isn't there.
    bool chooseFault(const QString &fixture, const QString &action);
    void closeMenus(); // the part menu and its submenu
    // Right-clicks the scene point as a user's pointer does; the context menu if it opened.
    QMenu *openMenuAt(QPointF scenePos);
    [[nodiscard]] QAction *action(const QString &name) const;
    [[nodiscard]] QString message() const; // the status bar's
    // The scenario's unit, built through the editor and the Pipe tool: a cold line of a ball
    // valve, a motorized valve, a meter and a manifold-2 with a cap; a hot line of a ball valve, a
    // motorized valve and a manifold-2 with a cap; the controller; and a washing machine at x 900
    // piped from cold outlet 1. Every valve as it starts, no sensor.
    void buildScenarioUnit(ScenarioUnit *unit);

    std::unique_ptr<MainWindow> window;
};

void TestProtecting::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestProtecting::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
}

void TestProtecting::cleanup()
{
    window.reset();
}

QGraphicsScene *TestProtecting::scene() const
{
    return window->findChild<CanvasView *>(u"canvasView"_s)->scene();
}

PartItem *TestProtecting::partItem(const QString &id) const
{
    return static_cast<PartItem *>(sceneItem(scene(), id));
}

CanvasView *TestProtecting::canvas() const
{
    return window->findChild<CanvasView *>(u"canvasView"_s);
}

EditorScene *TestProtecting::editorScene() const
{
    return window->findChild<EditorScene *>();
}

QPoint TestProtecting::at(QPointF scenePos) const
{
    return viewportPoint(canvas(), scenePos);
}

void TestProtecting::click(QPointF scenePos, Qt::MouseButton button)
{
    QTest::mouseClick(canvas()->viewport(), button, {}, at(scenePos));
}

QPointF TestProtecting::handleOf(const QString &valve, int outlet) const
{
    const PartItem *item = partItem(valve);
    return item->mapToScene(item->handleTarget(outlet).center());
}

void TestProtecting::dragAwayAndBack(QPointF scenePos)
{
    QWidget *viewport = canvas()->viewport();
    const QPoint from = at(scenePos);
    const auto moveHeld = [&](QPoint pos) {
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    };
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    moveHeld(from + QPoint(QApplication::startDragDistance() + 10, 0));
    moveHeld(from);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, from);
}

Qt::CursorShape TestProtecting::pointerOver(QPointF scenePos)
{
    QWidget *viewport = canvas()->viewport();
    const QPoint point = at(scenePos);
    QMouseEvent move(QEvent::MouseMove, point, viewport->mapToGlobal(point), Qt::NoButton,
                     Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
    return viewport->cursor().shape();
}

QMenu *TestProtecting::openFaultMenu(const QString &fixture)
{
    // The pointer goes there first, as a user's does: a menu ignores a click that lands where the
    // pointer was when it opened.
    const QPoint point = at(window->project().fixtureRect(fixture).center());
    QTest::mouseMove(canvas()->viewport(), point);
    QTest::mouseClick(canvas()->viewport(), Qt::RightButton, {}, point);
    auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
    auto *faults = window->findChild<QMenu *>(u"faultMenu"_s);
    if (!menu || !faults || !QTest::qWaitFor([&] { return menu->isVisible(); })
        || !menu->actions().contains(faults->menuAction()))
        return nullptr;
    openSubmenu(menu, faults);
    return faults->isVisible() ? faults : nullptr;
}

bool TestProtecting::chooseFault(const QString &fixture, const QString &action)
{
    QMenu *faults = openFaultMenu(fixture);
    auto *choice = window->findChild<QAction *>(action);
    if (!faults || !choice || !faults->actions().contains(choice))
        return false;
    clickMenuItem(faults, choice);
    return true;
}

void TestProtecting::closeMenus()
{
    for (const QString &name : { u"faultMenu"_s, u"partContextMenu"_s }) {
        auto *menu = window->findChild<QMenu *>(name);
        if (menu && menu->isVisible())
            QTest::keyClick(menu, Qt::Key_Escape);
    }
}

QMenu *TestProtecting::openMenuAt(QPointF scenePos)
{
    QTest::mouseMove(canvas()->viewport(), at(scenePos));
    QTest::mouseClick(canvas()->viewport(), Qt::RightButton, {}, at(scenePos));
    auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
    return menu && menu->isVisible() ? menu : nullptr;
}

QAction *TestProtecting::action(const QString &name) const
{
    return window->findChild<QAction *>(name);
}

QString TestProtecting::message() const
{
    return window->statusBar()->currentMessage();
}

void TestProtecting::buildScenarioUnit(ScenarioUnit *unit)
{
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    auto *mainBar = window->findChild<QToolBar *>(u"mainToolBar"_s);
    QAction *pipeAction = action(u"pipeAction"_s);
    QVERIFY(editor && mainBar && pipeAction);
    QVERIFY(editor->place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"motorized-valve"_s, { .line = Line::Cold, .index = 1 }));
    QVERIFY(editor->place(u"meter"_s, { .line = Line::Cold, .index = 2 }));
    QVERIFY(editor->place(u"manifold-2"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-cap"_s, { .line = Line::Cold }));
    QVERIFY(editor->place(u"ball-valve"_s, { .line = Line::Hot, .index = 0 }));
    QVERIFY(editor->place(u"motorized-valve"_s, { .line = Line::Hot, .index = 1 }));
    QVERIFY(editor->place(u"manifold-2"_s, { .line = Line::Hot, .index = 0 }));
    QVERIFY(editor->place(u"manifold-cap"_s, { .line = Line::Hot }));
    QVERIFY(editor->place(u"leak-controller"_s, {}));
    QVERIFY(editor->placeFixture(u"washing-machine"_s, 900));
    const QList<PlacedPart> cold = project.lineParts(Line::Cold);
    const QList<PlacedPart> hot = project.lineParts(Line::Hot);
    QCOMPARE(cold.size(), 3);
    QCOMPARE(hot.size(), 2);
    QCOMPARE(project.fixtures().size(), 1);
    QVERIFY(project.controller());
    unit->coldValve = cold[0].id;
    unit->coldMotor = cold[1].id;
    unit->coldSection = project.manifold(Line::Cold).first().id;
    unit->hotValve = hot[0].id;
    unit->hotMotor = hot[1].id;
    unit->controller = project.controller()->id;
    unit->machine = project.fixtures().first().id;

    const PortRef outlet{ unit->coldSection, u"outlet-1"_s };
    const PortRef inlet{ unit->machine, u"cold"_s };
    QTest::mouseClick(mainBar->widgetForAction(pipeAction), Qt::LeftButton);
    QVERIFY(editorScene()->pipeTool());
    click(project.portPosition(outlet.id, outlet.port));
    click(project.portPosition(inlet.id, inlet.port));
    QTest::mouseClick(mainBar->widgetForAction(pipeAction), Qt::LeftButton);
    QVERIFY(!editorScene()->pipeTool());
    QCOMPARE(project.pipes().size(), 1);
    QCOMPARE(project.pipes().first().outlet, outlet);
    QCOMPARE(project.pipes().first().inlet, inlet);
}

void TestProtecting::wetSensorDrawsWater()
{
    PartItem item(partPicturePath(u"floor-sensor.svg"_s), u"s"_s);
    QVERIFY(!item.isWet());
    const QImage dry = draw(item);
    item.setWet(true);
    QVERIFY(item.isWet());
    const QImage wet = draw(item);
    const int half = dry.height() / 2;
    const QRect upper(0, 0, dry.width(), half);
    const QRect lower(0, half, dry.width(), dry.height() - half);
    QCOMPARE(wet.copy(upper), dry.copy(upper));
    QVERIFY(wet.copy(lower) != dry.copy(lower));

    item.setWet(false);
    QVERIFY(!item.isWet());
    QCOMPARE(draw(item), dry);
}

void TestProtecting::alarmLightsTheLight()
{
    const QString path = partPicturePath(u"leak-controller.svg"_s);
    QSvgRenderer &renderer = svgRenderer(path);
    QVERIFY(renderer.elementExists(u"light"_s));
    const QPointF centre = mappedBounds(renderer, u"light"_s).center();
    PartItem item(path, u"c"_s);
    const QRectF box = item.boundingRect();
    QVERIFY(!item.alarm());
    QVERIFY(!near(pixelAt(draw(item), box, centre), kAlarmRed));

    item.setAlarm(true);
    QVERIFY(item.alarm());
    const QColor lit = pixelAt(draw(item), box, centre);
    QVERIFY2(near(lit, kAlarmRed), qPrintable(lit.name(QColor::HexArgb)));

    item.setAlarm(false);
    QVERIFY(!item.alarm());
    QVERIFY(!near(pixelAt(draw(item), box, centre), kAlarmRed));
}

void TestProtecting::dropsHangBelowThePoint()
{
    constexpr qreal first = 6; // mm, from the point to the first drop's top
    constexpr qreal height = 6;
    const QPointF point(130, 400);
    DropsItem drops(point);
    QCOMPARE(drops.point(), point);
    const QRectF box = drops.boundingRect();
    QCOMPARE(box.top(), point.y() + first);
    QCOMPARE(box.bottom(),
             point.y() + first + (DropsItem::Count - 1) * DropsItem::Spacing + height);
    QCOMPARE(box.center().x(), point.x());

    // Each drop is water, with nothing between them.
    const QImage image = draw(drops, box);
    const QColor water = Theme::coldWaterColor();
    for (int n = 0; n < DropsItem::Count; ++n) {
        const qreal top = box.top() + n * DropsItem::Spacing;
        QVERIFY(near(pixelAt(image, box, { point.x(), top + 4 }), water));
        if (n + 1 < DropsItem::Count)
            QCOMPARE(pixelAt(image, box, { point.x(), top + 9 }).alpha(), 0);
    }

    drops.setPoint({ 300, 500 });
    QCOMPARE(drops.point(), QPointF(300, 500));
    QCOMPARE(drops.boundingRect().top(), 500 + first);
    QCOMPARE(drops.boundingRect().center().x(), 300.0);
}

void TestProtecting::puddleSpansItsStretch()
{
    PuddleItem puddle;
    puddle.setSpan(100, 400);
    QCOMPARE(puddle.left(), 100.0);
    QCOMPARE(puddle.right(), 400.0);
    const QRectF box = puddle.boundingRect();
    QCOMPARE(box.left(), 100.0);
    QCOMPARE(box.right(), 400.0);
    QCOMPARE(box.top(), Board::FloorY - 12);
    QCOMPARE(box.bottom(), Board::FloorY + 4);

    // The strip is water at alpha 160 from FloorY − Height to FloorY, and nothing above it.
    const QImage image = draw(puddle, box);
    const QColor strip = pixelAt(image, box, { 250, Board::FloorY - PuddleItem::Height / 2 });
    QVERIFY2(std::abs(strip.alpha() - 160) <= 1, qPrintable(strip.name(QColor::HexArgb)));
    QCOMPARE(pixelAt(image, box, { 250, Board::FloorY - PuddleItem::Height - 2 }).alpha(), 0);
}

void TestProtecting::conditionTexts_data()
{
    QTest::addColumn<int>("setup");
    QTest::addColumn<QString>("expected");
    QTest::newRow("gasket on a thread")
            << int(GasketOnThread) << u"Joint BV1 – BV2 leaks: a gasket on a thread"_s;
    QTest::newRow("winding on a union nut")
            << int(WindingOnNut) << u"Joint BV1 – MV1 leaks: winding on a union nut"_s;
    QTest::newRow("burst hose") << int(BurstHose) << u"Washing machine: burst hose"_s;
    QTest::newRow("drip") << int(Drip) << u"Washing machine drips"_s;
    QTest::newRow("damage") << int(Damage) << u"CV1 leaks: damaged at 12.0 bar, rated 10.0 bar"_s;
    QTest::newRow("wet sensor") << int(WetSensor) << u"LS1 is wet"_s;
    QTest::newRow("alarm") << int(Alarm) << u"LC1: leak alarm"_s;
    QTest::newRow("valves shut") << int(ValvesShut) << u"LC1 has shut MV1, MV2"_s;
    QTest::newRow("riser joint") << int(RiserJoint)
                                 << u"Joint cold riser – BV1 leaks: a gasket on a thread"_s;
    // Nothing was shut, so the alarm is all there is to say.
    QTest::newRow("shut without a motorized valve")
            << int(ShutWithoutMotorized) << u"LC1: leak alarm"_s;
}

void TestProtecting::conditionTexts()
{
    QFETCH(int, setup);
    QFETCH(QString, expected);
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const Condition::Kind kind = build(Setup(setup), project, simulation);
    const std::optional<Condition> condition = firstOf(simulation.conditions(), kind);
    if (!condition)
        QFAIL("the setup has no such condition");
    QCOMPARE(conditionText(project, simulation, *condition), expected);
}

void TestProtecting::hintTexts()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString motorized = project.lineParts(Line::Cold)[1].id;
    QCOMPARE(holdText(project, controller, motorized),
             u"LC1 holds MV1 shut: dry the wet sensors, then click LC1."_s);
    QCOMPARE(stillWetText(project, sensor), u"LS1 is still wet: click it to mop up."_s);
    QCOMPARE(reopenedText(project, simulation.motorizedValves(), controller),
             u"LC1 opened MV1, MV2"_s);
}

void TestProtecting::nothingReopenedWithoutAMotorizedValve()
{
    Project &project = window->project();
    riserSeep(project);
    const QString controller = addController(project);
    QCOMPARE(reopenedText(project, window->simulation().motorizedValves(), controller), QString());
}

void TestProtecting::conditionTextsFollowLanguage()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    build(GasketOnThread, project, simulation);
    const QString first = project.lineParts(Line::Cold)[0].id;
    project.setJointChoice(riserId(Line::Cold) + u'|' + first,
                           { FittingWay::Plain, { u"gasket"_s } });
    const QList<Condition> conditions = simulation.conditions();
    QCOMPARE(conditions.size(), 2);
    const auto texts = [&] {
        return QStringList{ conditionText(project, simulation, conditions[0]),
                            conditionText(project, simulation, conditions[1]) };
    };
    QCOMPARE(texts(),
             (QStringList{ u"Joint BV1 – BV2 leaks: a gasket on a thread"_s,
                           u"Joint cold riser – BV1 leaks: a gasket on a thread"_s }));

    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(texts(),
             (QStringList{ u"Соединение BV1 – BV2 течёт: прокладка на резьбе"_s,
                           u"Соединение холодный стояк – BV1 течёт: прокладка на резьбе"_s }));
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(
            texts(),
            (QStringList{ u"Қосылыс BV1 – BV2 ағып тұр: бұрандадағы тығыздама"_s,
                          u"Қосылыс суық су тік құбыры – BV1 ағып тұр: бұрандадағы тығыздама"_s }));
    chooseLanguage(*window, u"en"_s);
    QCOMPARE(texts()[0], u"Joint BV1 – BV2 leaks: a gasket on a thread"_s);
}

// A wet sensor in a puddle under drops beside a dry one, and a controller in alarm beside a calm
// one, on the board, in both themes.
void TestProtecting::pictures()
{
    for (const auto &[mode, name] : { std::pair{ Theme::Mode::Dark, u"dark"_s },
                                      std::pair{ Theme::Mode::Light, u"light"_s } }) {
        Theme::apply(mode);
        QGraphicsScene scene; // owns the items
        auto *board = new BoardItem;
        board->setZValue(-1);
        scene.addItem(board);
        const QString sensorPath = partPicturePath(u"floor-sensor.svg"_s);
        const QSizeF sensorSize = svgRenderer(sensorPath).viewBoxF().size();
        auto *wet = new PartItem(sensorPath, u"wet"_s);
        wet->setPos(ColdX - sensorSize.width() / 2, Board::FloorY - sensorSize.height());
        wet->setWet(true);
        auto *dry = new PartItem(sensorPath, u"dry"_s);
        dry->setPos(ColdX + 130, Board::FloorY - sensorSize.height());
        auto *puddle = new PuddleItem;
        puddle->setZValue(PuddleItem::PuddleZ);
        puddle->setSpan(ColdX - 90, ColdX + 90);
        auto *drops = new DropsItem({ ColdX, Board::FloorY - 120 });
        for (QGraphicsItem *item :
             std::initializer_list<QGraphicsItem *>{ wet, dry, puddle, drops })
            scene.addItem(item);

        const QString controllerPath = partPicturePath(u"leak-controller.svg"_s);
        auto *alarm = new PartItem(controllerPath, u"alarm"_s);
        alarm->setPos(Board::ControllerX, Board::ControllerY);
        alarm->setAlarm(true);
        auto *calm = new PartItem(controllerPath, u"calm"_s);
        calm->setPos(Board::ControllerX, Board::ControllerY + 110);
        scene.addItem(alarm);
        scene.addItem(calm);

        QGraphicsView view(&scene);
        view.resize(700, 420);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        view.fitInView(QRectF(ColdX - 120, Board::FloorY - 150, 380, 180), Qt::KeepAspectRatio);
        QVERIFY(saveScreenshot(view, u"f09"_s, u"wet-sensor-"_s + name));
        view.fitInView(QRectF(Board::ControllerX - 30, Board::ControllerY - 20, 160, 230),
                       Qt::KeepAspectRatio);
        QVERIFY(saveScreenshot(view, u"f09"_s, u"alarm-"_s + name));
    }
}

void TestProtecting::leaksShowTheirFlowAndDrops()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    const Leak leak = riserLeak(simulation);
    QVERIFY(leak.flow >= MinShownFlow);
    QCOMPARE(leak.key, u"joint:"_s + leak.id);

    auto *label = static_cast<TextItem *>(sceneItem(scene(), leak.key));
    QVERIFY(label);
    QVERIFY(label->isVisible());
    QCOMPARE(label->text(), flowText(leak.flow));
    QCOMPARE(label->pos(), leak.point + QPointF(4, 4));
    QVERIFY(label->data(PartItem::ReadingKey).toBool());
    QVERIFY(paintsRed(*label));
    const auto *drops = static_cast<DropsItem *>(sceneItem(scene(), u"drops:"_s + leak.key));
    QVERIFY(drops);
    QVERIFY(drops->isVisible());
    QCOMPARE(drops->point(), leak.point);

    // Sealed right, the joint stops leaking: its label and drops go.
    project.setJointChoice(leak.id, { FittingWay::Plain, { u"flax-paste"_s } });
    QCOMPARE(riserLeak(simulation).key, QString());
    QVERIFY(!sceneItem(scene(), leak.key));
    QVERIFY(!sceneItem(scene(), u"drops:"_s + leak.key));
}

void TestProtecting::poursKeepTheirLabels()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    QVERIFY(simulation.setOpen(valve, 0, true));
    QVERIFY(simulation.setOpen(section, 1, true));
    QCOMPARE(simulation.pours().size(), 1);
    const QPointF port = project.portPosition(section, u"outlet-1"_s);

    const QString key = u"pour:%1/outlet-1"_s.arg(section);
    const auto *label = static_cast<TextItem *>(sceneItem(scene(), key));
    QVERIFY(label);
    QCOMPARE(label->text(), flowText(simulation.pours().first().flow));
    QCOMPARE(label->pos(), port + QPointF(4, 4));
    const auto *drops = static_cast<DropsItem *>(sceneItem(scene(), u"drops:"_s + key));
    QVERIFY(drops);
    QVERIFY(drops->isVisible());
    QCOMPARE(drops->point(), port);
}

void TestProtecting::floorShowsStretchesAndLitres_data()
{
    QTest::addColumn<bool>("farApart");
    QTest::newRow("far apart") << true;
    QTest::newRow("close together") << false;
}

void TestProtecting::floorShowsStretchesAndLitres()
{
    QFETCH(bool, farApart);
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    if (farApart) {
        // The two risers' joints, 580 mm apart.
        riserSeep(project, Line::Cold);
        riserSeep(project, Line::Hot);
    } else {
        // The cold riser's joint and the one under it, both on the cold axis.
        build(GasketOnThread, project, simulation);
        project.setJointChoice(riserId(Line::Cold) + u'|' + project.lineParts(Line::Cold)[0].id,
                               { FittingWay::Plain, { u"gasket"_s } });
    }
    QCOMPARE(simulation.leaks().size(), 2);
    simulation.step(60);
    QCOMPARE(simulation.puddles().size(), 2);
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), farApart ? 2 : 1);

    for (qsizetype n = 0; n < floor.size(); ++n) {
        const QString number = QString::number(n + 1);
        const auto *puddle = static_cast<PuddleItem *>(sceneItem(scene(), u"puddle:"_s + number));
        QVERIFY(puddle);
        QCOMPARE(puddle->left(), floor[n].left);
        QCOMPARE(puddle->right(), floor[n].right);
        QCOMPARE(puddle->zValue(), PuddleItem::PuddleZ);
        const auto *litres = static_cast<TextItem *>(sceneItem(scene(), u"litres:"_s + number));
        QVERIFY(litres);
        QCOMPARE(litres->text(), litresText(floor[n].litres));
        QVERIFY(litres->data(PartItem::ReadingKey).toBool());
        // Centred under its stretch, just below the floor line.
        const QRectF rect = litres->sceneBoundingRect();
        QCOMPARE(rect.center().x(), (floor[n].left + floor[n].right) / 2);
        QCOMPARE(rect.top(), Board::FloorY + PartItem::ReadingGap);
    }
    const QString next = QString::number(floor.size() + 1);
    QVERIFY(!sceneItem(scene(), u"puddle:"_s + next));
    QVERIFY(!sceneItem(scene(), u"litres:"_s + next));
    QVERIFY(saveScreenshot(*window, u"f09"_s,
                           farApart ? u"leaks-floor-apart"_s : u"leaks-floor-together"_s));

    if (farApart) {
        // The second stretch mopped up: its puddle and litres go, the first stays.
        const QGraphicsItem *first = sceneItem(scene(), u"puddle:1"_s);
        QVERIFY(simulation.mop(floor[1].left, floor[1].right));
        QCOMPARE(sceneItem(scene(), u"puddle:1"_s), first);
        QVERIFY(!sceneItem(scene(), u"puddle:2"_s));
        QVERIFY(!sceneItem(scene(), u"litres:2"_s));
    }
}

void TestProtecting::litresKeepClearOfFixtureReadings()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString machine = machineUnit(project, simulation);
    QVERIFY(simulation.setOn(machine, true));
    QVERIFY(simulation.setFault(machine, FixtureFault::Drip));
    simulation.step(60);
    QCOMPARE(simulation.floor().size(), 1);

    const TextItem *reading = partItem(machine)->readingItem();
    QVERIFY(reading);
    QVERIFY(reading->isVisible());
    const QRectF readingRect = reading->sceneBoundingRect();
    const QGraphicsItem *litres = sceneItem(scene(), u"litres:1"_s);
    QVERIFY(litres);
    const QRectF rect = litres->sceneBoundingRect();
    // Under the stretch it would cover the reading, so it goes just below it.
    QVERIFY(rect.left() < readingRect.right() && readingRect.left() < rect.right());
    QVERIFY(!rect.intersects(readingRect));
    QCOMPARE(rect.top(), readingRect.bottom());
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-litres"_s));
}

void TestProtecting::wetSensorAndAlarmFollowTheSimulation()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    const QString controller = addController(project);
    const QString sensor = addSensorAround(project, ColdX);
    const PartItem *sensorItem = partItem(sensor);
    const PartItem *controllerItem = partItem(controller);
    QVERIFY(!sensorItem->isWet());
    QVERIFY(!controllerItem->alarm());

    simulation.step(1);
    QVERIFY(simulation.isWet(sensor));
    QVERIFY(sensorItem->isWet());
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(controllerItem->alarm());
    simulation.step(10); // past the drive time
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(controllerItem->alarm());

    const Stretch stretch = simulation.floor().first();
    QVERIFY(simulation.mop(stretch.left, stretch.right));
    QVERIFY(!sensorItem->isWet());
    QVERIFY(controllerItem->alarm()); // until the reset
    QVERIFY(simulation.resetController());
    QVERIFY(!controllerItem->alarm());
}

void TestProtecting::dropsHideWhileAPartIsMoved()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    riserSeep(project);
    simulation.step(60);
    const QString key = riserLeak(simulation).key;
    const auto item = [&](const QString &id) { return sceneItem(scene(), id); };
    const QStringList leakItems{ key, u"drops:"_s + key };
    const QStringList floorItems{ u"puddle:1"_s, u"litres:1"_s };
    for (const QString &id : leakItems + floorItems) {
        QVERIFY2(item(id), qPrintable(id));
        QVERIFY2(item(id)->isVisible(), qPrintable(id));
    }

    const QString moved = project.lineParts(Line::Cold)[1].id;
    QWidget *viewport = canvas->viewport();
    const QPoint from = viewportPoint(canvas, project.partRect(moved).center());
    const QPoint away = from + QPoint(60, 0);
    const auto moveHeld = [&](QPoint pos) {
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    };
    QTest::mousePress(viewport, Qt::LeftButton, {}, from);
    for (int i = 1; i <= 5; ++i)
        moveHeld(from + (away - from) * i / 5);
    QCOMPARE(partItem(moved)->zValue(), PartItem::LiftedZ);
    const auto hiddenWhileLifted = [&] {
        for (const QString &id : leakItems)
            QVERIFY2(!item(id)->isVisible(), qPrintable(id));
        for (const QString &id : floorItems)
            QVERIFY2(item(id)->isVisible(), qPrintable(id));
    };
    hiddenWhileLifted();
    simulation.step(1); // time goes on during the move
    hiddenWhileLifted();
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-lifted"_s));

    // Dropped where it started: the model doesn't change.
    moveHeld(from);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, from);
    for (const QString &id : leakItems + floorItems)
        QVERIFY2(item(id)->isVisible(), qPrintable(id));
}

// An undo brings back a part and its leak in one change: the leak's drops and label, made when
// the simulation solves before the scene has the part's item again, still show over the part.
void TestProtecting::dropsStayAboveARestoredPart()
{
    Project &project = window->project();
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    riserSeep(project);
    const QString valve = project.lineParts(Line::Cold)[0].id;
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, partItem(valve)->mapToScene({ 22, 6 })));
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.part(valve));
    auto *editMenu = window->findChild<QMenu *>(u"editMenu"_s);
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, window->findChild<QAction *>(u"undoAction"_s));
    QVERIFY(project.part(valve));

    const QString key = riserLeak(window->simulation()).key;
    QGraphicsItem *label = sceneItem(scene(), key);
    QGraphicsItem *drops = sceneItem(scene(), u"drops:"_s + key);
    QGraphicsItem *part = partItem(valve);
    QVERIFY(label && drops && part);
    const auto drawnOver = [&](QGraphicsItem *item, QPointF at) {
        const QList<QGraphicsItem *> stack = scene()->items(at); // topmost first
        return stack.contains(part) && stack.indexOf(item) >= 0
                && stack.indexOf(item) < stack.indexOf(part);
    };
    const QPointF dropsCentre = drops->sceneBoundingRect().center();
    QVERIFY(part->sceneBoundingRect().contains(dropsCentre));
    QVERIFY(drawnOver(drops, dropsCentre));
    const QRectF shared = label->sceneBoundingRect() & part->sceneBoundingRect();
    QVERIFY(!shared.isEmpty());
    QVERIFY(drawnOver(label, shared.center()));
}

// A guarded unit whose cold riser joint seeps onto the sensor, with a washing machine whose hose
// has burst: the sensor wet and the alarm raised, the drive time still running.
void TestProtecting::boardWithLeaks()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString valve = guardedUnit(project);
    const QString section = project.manifold(Line::Cold).first().id;
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { section, u"outlet-1"_s }, { machine, u"cold"_s }, u"ppr-20"_s, 8 });
    QVERIFY(simulation.setOpen(valve, 0, true));
    QVERIFY(simulation.setOpen(section, 1, true));
    QVERIFY(simulation.setFault(machine, FixtureFault::BurstHose));
    simulation.step(5);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);

    const QString sensor = project.sensors().first().id;
    QVERIFY(partItem(sensor)->isWet());
    QVERIFY(partItem(project.controller()->id)->alarm());
    for (const QString &key : { riserLeak(simulation).key, u"fault:"_s + machine }) {
        QVERIFY2(sceneItem(scene(), key), qPrintable(key));
        QVERIFY2(sceneItem(scene(), u"drops:"_s + key), qPrintable(key));
    }
    QCOMPARE(simulation.floor().size(), 2);
    QVERIFY(sceneItem(scene(), u"puddle:2"_s));

    chooseTheme(*window, u"dark"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-dark"_s));
    chooseTheme(*window, u"light"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"leaks-light"_s));

    // Close-ups, each fitted to a small box: the machine's drops and label, the machine on its
    // puddle, the riser joint's drops and label, the wet sensor and the controller's light.
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    const auto closeUp = [&](const QRectF &box, const QString &step) {
        canvas->fitInView(box, Qt::KeepAspectRatio);
        return saveScreenshot(*window, u"f09"_s, step);
    };
    const auto pointOf = [&](const QString &key) {
        for (const Leak &leak : simulation.leaks()) {
            if (leak.key == key)
                return leak.point;
        }
        return QPointF();
    };
    const QPointF inlet = pointOf(u"fault:"_s + machine);
    QVERIFY(closeUp({ inlet.x() - 60, inlet.y() - 20, 200, 110 }, u"leaks-close-machine"_s));
    QVERIFY(closeUp({ inlet.x() - 150, inlet.y() - 30, 300, 200 }, u"leaks-close-floor"_s));
    const QPointF joint = riserLeak(simulation).point;
    QVERIFY(closeUp({ joint.x() - 60, joint.y() - 20, 200, 110 }, u"leaks-close-riser"_s));
    QVERIFY(closeUp({ ColdX - 100, Board::FloorY - 90, 200, 130 }, u"leaks-close-sensor"_s));
    QVERIFY(closeUp(project.partRect(project.controller()->id).adjusted(-30, -30, 30, 30),
                    u"leaks-close-controller"_s));
}

// A fixture's menu has Flip, Delete and the Fault submenu with the fixture's fault checked; a
// part's has Flip and Delete only.
void TestProtecting::faultMenuOnFixturesOnly()
{
    Project &project = window->project();
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    QAction *flip = action(u"flipAction"_s);
    QAction *del = action(u"deleteAction"_s);
    QVERIFY(flip && del);

    QMenu *faults = openFaultMenu(machine);
    QVERIFY(faults);
    auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
    QCOMPARE(editorScene()->selectedPartId(), machine);
    const QList<QAction *> actions = menu->actions();
    QCOMPARE(actions.size(), 4);
    QCOMPARE(actions[0], flip);
    QCOMPARE(actions[1], del);
    QVERIFY(actions[2]->isSeparator());
    QCOMPARE(actions[3], faults->menuAction());
    QCOMPARE(faults->title(), u"Fault"_s);
    QAction *none = action(u"noFaultAction"_s);
    QAction *burst = action(u"burstHoseAction"_s);
    QAction *drip = action(u"dripAction"_s);
    QCOMPARE(faults->actions(), (QList<QAction *>{ none, burst, drip }));
    QCOMPARE(none->text(), u"None"_s);
    QCOMPARE(burst->text(), u"Burst hose"_s);
    QCOMPARE(drip->text(), u"Drip"_s);
    for (const QAction *fault : { none, burst, drip })
        QVERIFY(fault->isCheckable());
    QVERIFY(none->isChecked());
    QVERIFY(!burst->isChecked());
    QVERIFY(!drip->isChecked());
    QVERIFY(saveWithPopups(*window, { menu, faults }, u"fault-menu"_s));
    closeMenus();

    click(project.partRect(valve).center(), Qt::RightButton);
    QTRY_VERIFY(menu->isVisible());
    QCOMPARE(editorScene()->selectedPartId(), valve);
    QCOMPARE(menu->actions(), (QList<QAction *>{ flip, del }));
    closeMenus();
}

void TestProtecting::faultMenuSetsTheFault()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString machine = machineUnit(project, simulation);
    const int edits = window->undoStack().count();

    QVERIFY(chooseFault(machine, u"burstHoseAction"_s));
    QCOMPARE(simulation.fault(machine), FixtureFault::BurstHose);
    QVERIFY(sceneItem(scene(), u"fault:"_s + machine)); // its red flow
    QMenu *faults = openFaultMenu(machine);
    QVERIFY(faults);
    QVERIFY(action(u"burstHoseAction"_s)->isChecked());
    QVERIFY(!action(u"noFaultAction"_s)->isChecked());
    clickMenuItem(faults, action(u"dripAction"_s));
    QCOMPARE(simulation.fault(machine), FixtureFault::Drip);
    QVERIFY(chooseFault(machine, u"noFaultAction"_s));
    QCOMPARE(simulation.fault(machine), FixtureFault::None);
    QVERIFY(!sceneItem(scene(), u"fault:"_s + machine));
    QCOMPARE(window->undoStack().count(), edits);
}

void TestProtecting::refusedFaultChangesNothing()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString machine = machineUnit(project, simulation);
    KindGate gate;
    gate.refused = { UserAction::Kind::SetFault };
    window->setActionGate(&gate);

    QVERIFY(chooseFault(machine, u"burstHoseAction"_s));
    QCOMPARE(simulation.fault(machine), FixtureFault::None);
    QCOMPARE(message(), u"Not now."_s);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::SetFault);
    QCOMPARE(gate.asked[0].id, machine);
    QCOMPARE(gate.asked[0].fault, FixtureFault::BurstHose);

    // Opened again, the menu still checks None.
    QVERIFY(openFaultMenu(machine));
    QVERIFY(action(u"noFaultAction"_s)->isChecked());
    QVERIFY(!action(u"burstHoseAction"_s)->isChecked());
    closeMenus();
}

// The fault a fixture already has changes nothing, so the gate isn't asked (ADR 0018).
void TestProtecting::choosingTheSameFaultAsksNothing()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString machine = machineUnit(project, simulation);
    KindGate gate;
    gate.refused = { UserAction::Kind::SetFault };
    window->setActionGate(&gate);
    const QString before = message();

    QVERIFY(chooseFault(machine, u"noFaultAction"_s));
    QCOMPARE(simulation.fault(machine), FixtureFault::None);
    QVERIFY(gate.asked.isEmpty());
    QCOMPARE(message(), before);

    QVERIFY(chooseFault(machine, u"burstHoseAction"_s));
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::SetFault);
}

void TestProtecting::clickOnWetSensorMops()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project, Line::Cold);
    riserSeep(project, Line::Hot);
    const QString sensor = addSensorAround(project, ColdX);
    simulation.step(60);
    QVERIFY(simulation.isWet(sensor));
    QCOMPARE(simulation.floor().size(), 2);
    const Stretch hot = simulation.floor()[1];
    KindGate gate;
    window->setActionGate(&gate);

    const QRectF picture = project.partRect(sensor);
    click(picture.center());
    QVERIFY(!simulation.isWet(sensor));
    QVERIFY(!partItem(sensor)->isWet());
    QCOMPARE(simulation.floor(), QList<Stretch>{ hot }); // its stretch only
    QCOMPARE(editorScene()->selectedPartId(), sensor);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::Mop);
    QCOMPARE(gate.asked[0].id, sensor);
    QCOMPARE(gate.asked[0].spot.x, picture.center().x());
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"sensor-mopped"_s));
}

void TestProtecting::dragFromWetSensorMovesWithoutMopping()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    const QString sensor = addSensorAround(project, ColdX);
    simulation.step(60);
    QVERIFY(simulation.isWet(sensor));
    const QList<Puddle> puddles = simulation.puddles();

    const QRectF picture = project.partRect(sensor);
    const QPoint from = at(picture.center());
    const QPoint to = at(picture.center() + QPointF(400, 0));
    mouseDrag(canvas()->viewport(), from, to);
    const double moved = (canvas()->mapToScene(to) - canvas()->mapToScene(from)).x();
    QCOMPARE(project.partRect(sensor), picture.translated(moved, 0));
    QVERIFY(!simulation.isWet(sensor));
    QCOMPARE(simulation.puddles(), puddles);
}

void TestProtecting::clickOnPuddleMops()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project, Line::Cold);
    riserSeep(project, Line::Hot);
    simulation.step(60);
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), 2);
    editorScene()->select(project.lineParts(Line::Cold)[0].id);
    KindGate gate;
    window->setActionGate(&gate);

    // On the strip, under the cold riser's joint.
    const QPointF water((floor[0].left + floor[0].right) / 2, Board::FloorY - 2);
    click(water);
    QCOMPARE(simulation.floor(), QList<Stretch>{ floor[1] });
    QVERIFY(!sceneItem(scene(), u"puddle:2"_s));
    QCOMPARE(editorScene()->selectedPartId(), QString());
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::Mop);
    QCOMPARE(gate.asked[0].id, QString());
    QCOMPARE(gate.asked[0].spot.x, canvas()->mapToScene(at(water)).x());
}

void TestProtecting::controllerClickResets()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString coldMotor = project.lineParts(Line::Cold)[1].id;
    const QString hotMotor = project.lineParts(Line::Hot)[1].id;
    simulation.step(11); // past the drive time
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(coldMotor));
    QVERIFY(!simulation.isOpen(hotMotor));
    const QRectF picture = project.partRect(sensor);
    QVERIFY(simulation.mop(picture.left(), picture.right()));
    QVERIFY(simulation.wetSensors().isEmpty());
    QVERIFY(partItem(controller)->alarm());
    KindGate gate;
    window->setActionGate(&gate);

    click(project.partRect(controller).center());
    QVERIFY(simulation.isOpen(coldMotor));
    QVERIFY(simulation.isOpen(hotMotor));
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QVERIFY(!partItem(controller)->alarm());
    QCOMPARE(message(), reopenedText(project, simulation.motorizedValves(), controller));
    QCOMPARE(message(), u"LC1 opened MV1, MV2"_s);
    QCOMPARE(editorScene()->selectedPartId(), controller);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::ResetController);
    QCOMPARE(gate.asked[0].id, controller);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"controller-reset"_s));

    // Calm, a click only selects it.
    editorScene()->select({});
    click(project.partRect(controller).center());
    QCOMPARE(editorScene()->selectedPartId(), controller);
    QCOMPARE(gate.asked.size(), 1);
}

void TestProtecting::controllerRefusesWhileWet()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    // The hot riser's joint seeps too, onto a second sensor.
    project.setJointChoice(riserId(Line::Hot) + u'|' + project.lineParts(Line::Hot)[0].id,
                           { FittingWay::Plain, { u"gasket"_s } });
    const QString second = addSensorAround(project, Board::HotAxis);
    const QString first = project.sensors().first().id;
    const QString controller = project.controller()->id;
    const QString coldMotor = project.lineParts(Line::Cold)[1].id;
    simulation.step(11);
    QCOMPARE(simulation.wetSensors(), (QStringList{ first, second }));
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    const QRectF picture = project.partRect(first);
    QVERIFY(simulation.mop(picture.left(), picture.right()));
    QCOMPARE(simulation.wetSensors(), QStringList{ second });
    KindGate gate;
    window->setActionGate(&gate);

    click(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(coldMotor));
    QVERIFY(partItem(controller)->alarm());
    QCOMPARE(message(), stillWetText(project, second));
    QCOMPARE(message(), u"LS2 is still wet: click it to mop up."_s);
    QVERIFY(gate.asked.isEmpty());
}

// Nothing was opened, so there is nothing to say.
void TestProtecting::resetWithoutAMotorizedValveSaysNothing()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    const QString controller = addController(project);
    const QString sensor = addSensorAround(project, ColdX);
    simulation.step(11); // past the drive time
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    const QRectF picture = project.partRect(sensor);
    QVERIFY(simulation.mop(picture.left(), picture.right()));
    QSignalSpy hints(editorScene(), &EditorScene::hint);

    click(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QCOMPARE(hints.count(), 0);
}

void TestProtecting::knobRefusedWhileTheAlarmHolds()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString motor = project.lineParts(Line::Cold)[1].id;
    KindGate gate;
    window->setActionGate(&gate);

    simulation.step(1);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(simulation.isOpen(motor));
    click(handleOf(motor));
    QVERIFY(simulation.isOpen(motor));
    QCOMPARE(message(), holdText(project, controller, motor));
    QCOMPARE(message(), u"LC1 holds MV1 shut: dry the wet sensors, then click LC1."_s);

    window->statusBar()->clearMessage();
    simulation.step(10); // past the drive time
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(motor));
    click(handleOf(motor));
    QVERIFY(!simulation.isOpen(motor));
    QCOMPARE(message(), holdText(project, controller, motor));
    QVERIFY(gate.asked.isEmpty());
}

void TestProtecting::mopAndResetAskTheGate()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString motor = project.lineParts(Line::Cold)[1].id;
    // Shut, then the water spreads well past the sensor: a step that shuts the valves shows the
    // board as it was then, so the spreading is a step of its own.
    simulation.step(11);
    simulation.step(600);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(simulation.isWet(sensor));
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), 1);
    const QPointF water(ColdX + 100, Board::FloorY - 2); // right of the sensor
    QVERIFY(water.x() < floor[0].right);
    KindGate gate;
    gate.refused = { UserAction::Kind::Mop, UserAction::Kind::ResetController };
    window->setActionGate(&gate);

    click(project.partRect(sensor).center());
    QVERIFY(simulation.isWet(sensor));
    QCOMPARE(simulation.floor(), floor);
    QCOMPARE(message(), u"Not now."_s);
    window->statusBar()->clearMessage();
    click(water);
    QCOMPARE(simulation.floor(), floor);
    QCOMPARE(message(), u"Not now."_s);
    window->statusBar()->clearMessage();
    QVERIFY(simulation.mop(floor[0].left, floor[0].right));
    click(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(motor));
    QVERIFY(partItem(controller)->alarm());
    QCOMPARE(message(), u"Not now."_s);

    QCOMPARE(gate.asked.size(), 3);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::Mop);
    QCOMPARE(gate.asked[0].id, sensor);
    QCOMPARE(gate.asked[1].kind, UserAction::Kind::Mop);
    QCOMPARE(gate.asked[1].id, QString());
    QCOMPARE(gate.asked[2].kind, UserAction::Kind::ResetController);
    QCOMPARE(gate.asked[2].id, controller);
}

void TestProtecting::pointerShowsMopAndReset()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString wet = project.sensors().first().id;
    const QString dry = addSensorAround(project, 1000);
    QCOMPARE(pointerOver(project.partRect(controller).center()), Qt::ArrowCursor);
    QCOMPARE(pointerOver(project.partRect(wet).center()), Qt::ArrowCursor);

    simulation.step(11);  // shut
    simulation.step(600); // the water spreads well past the sensor
    QVERIFY(simulation.isWet(wet));
    QVERIFY(!simulation.isWet(dry));
    QCOMPARE(pointerOver(project.partRect(wet).center()), Qt::PointingHandCursor);
    QCOMPARE(pointerOver({ ColdX + 100, Board::FloorY - 2 }), Qt::PointingHandCursor);
    QCOMPARE(pointerOver(project.partRect(controller).center()), Qt::PointingHandCursor);
    QCOMPARE(pointerOver(project.partRect(dry).center()), Qt::ArrowCursor);
    QCOMPARE(pointerOver({ 600, Board::FloorY - 2 }), Qt::ArrowCursor); // a dry floor

    editorScene()->setPipeTool(true);
    QCOMPARE(pointerOver(project.partRect(wet).center()), Qt::ArrowCursor);
    QCOMPARE(pointerOver({ ColdX + 100, Board::FloorY - 2 }), Qt::ArrowCursor);
    QCOMPARE(pointerOver(project.partRect(controller).center()), Qt::ArrowCursor);
}

void TestProtecting::pipeToolClicksDoNotMopOrReset()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString motor = project.lineParts(Line::Cold)[1].id;
    simulation.step(11);  // shut
    simulation.step(600); // the water spreads well past the sensor
    const QList<Stretch> floor = simulation.floor();
    QVERIFY(ColdX + 100 < floor[0].right);
    KindGate gate;
    window->setActionGate(&gate);
    editorScene()->setPipeTool(true);

    click(project.partRect(sensor).center());
    QVERIFY(simulation.isWet(sensor));
    click({ ColdX + 100, Board::FloorY - 2 });
    QCOMPARE(simulation.floor(), floor);
    click(handleOf(motor));
    QVERIFY(simulation.mop(floor[0].left, floor[0].right));
    click(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(motor));
    QCOMPARE(message(), editorScene()->pipeInstruction());
    QVERIFY(gate.asked.isEmpty());
}

// As on a handle, a press that moves past the drag distance is no click, even if it comes back.
void TestProtecting::dragOffTheControllerDoesNotReset()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString motor = project.lineParts(Line::Cold)[1].id;
    simulation.step(11); // past the drive time
    const QRectF picture = project.partRect(sensor);
    QVERIFY(simulation.mop(picture.left(), picture.right()));
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    KindGate gate;
    window->setActionGate(&gate);

    dragAwayAndBack(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(motor));
    QVERIFY(gate.asked.isEmpty());
}

void TestProtecting::dragOffAPuddleDoesNotMop()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    simulation.step(60);
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), 1);
    KindGate gate;
    window->setActionGate(&gate);

    dragAwayAndBack({ (floor[0].left + floor[0].right) / 2, Board::FloorY - 2 });
    QCOMPARE(simulation.floor(), floor);
    QVERIFY(gate.asked.isEmpty());
}

// A reset while the valves are still closing cancels the drive: nothing was opened.
void TestProtecting::resetDuringTheDriveClaimsNothingOpened()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    simulation.step(5); // within the drive time
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    click(project.partRect(sensor).center());
    QVERIFY(simulation.wetSensors().isEmpty());
    window->statusBar()->clearMessage();

    click(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QVERIFY(!message().contains(u"opened"_s));
}

// With unequal drive times a reset during the drive opens the valves that have already shut.
void TestProtecting::resetDuringTheDriveNamesOnlyWhatItOpened()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString coldMotor = project.lineParts(Line::Cold)[1].id;
    const QString hotMotor = project.lineParts(Line::Hot)[1].id;
    QVERIFY(project.setValue(coldMotor, EngineeringValue::DriveTime, 5));
    QVERIFY(project.setValue(hotMotor, EngineeringValue::DriveTime, 20));
    simulation.step(7);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(!simulation.isOpen(coldMotor));
    QVERIFY(simulation.isOpen(hotMotor));
    click(project.partRect(sensor).center());
    QVERIFY(simulation.wetSensors().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"drive-first-valve-shut"_s));

    click(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QVERIFY(simulation.isOpen(coldMotor));
    QVERIFY(simulation.isOpen(hotMotor));
    QCOMPARE(message(), u"LC1 opened MV1"_s);
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"reset-during-drive"_s));
}

// Esc cancels a press on the controller as it does one on a handle.
void TestProtecting::escCancelsAPressOnTheController()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString motor = project.lineParts(Line::Cold)[1].id;
    simulation.step(11); // past the drive time
    const QRectF picture = project.partRect(sensor);
    QVERIFY(simulation.mop(picture.left(), picture.right()));
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    KindGate gate;
    window->setActionGate(&gate);

    QWidget *viewport = canvas()->viewport();
    const QPoint onController = at(project.partRect(controller).center());
    QTest::mousePress(viewport, Qt::LeftButton, {}, onController);
    QTest::keyClick(canvas(), Qt::Key_Escape);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, onController);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(motor));
    QVERIFY(gate.asked.isEmpty());
}

void TestProtecting::escCancelsAPressOnAPuddle()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    simulation.step(60);
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), 1);
    KindGate gate;
    window->setActionGate(&gate);

    QWidget *viewport = canvas()->viewport();
    const QPoint onPuddle = at({ (floor[0].left + floor[0].right) / 2, Board::FloorY - 2 });
    QTest::mousePress(viewport, Qt::LeftButton, {}, onPuddle);
    QTest::keyClick(canvas(), Qt::Key_Escape);
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, onPuddle);
    QCOMPARE(simulation.floor(), floor);
    QVERIFY(gate.asked.isEmpty());
}

// The press was on the controller, which is gone by the release: nothing is clicked.
void TestProtecting::controllerDeletedDuringThePressDoesNothing()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    // The hot riser's joint seeps too, so that the floor is wet under the controller.
    project.setJointChoice(riserId(Line::Hot) + u'|' + project.lineParts(Line::Hot)[0].id,
                           { FittingWay::Plain, { u"gasket"_s } });
    const QString controller = project.controller()->id;
    simulation.step(11); // past the drive time
    simulation.step(3000);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    const QPointF centre = project.partRect(controller).center();
    const QList<Stretch> floor = simulation.floor();
    QVERIFY(std::ranges::any_of(floor, [&](const Stretch &stretch) {
        return stretch.left <= centre.x() && centre.x() <= stretch.right;
    }));
    KindGate gate;
    window->setActionGate(&gate);

    QWidget *viewport = canvas()->viewport();
    QTest::mousePress(viewport, Qt::LeftButton, {}, at(centre));
    QCOMPARE(editorScene()->selectedPartId(), controller);
    QTest::keyClick(canvas(), Qt::Key_Delete);
    QVERIFY(!project.controller());
    QTest::mouseRelease(viewport, Qt::LeftButton, {}, at(centre));
    QCOMPARE(simulation.floor(), floor);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::DeletePart);
}

void TestProtecting::clicksAreNotEdits()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    QVERIFY(window->findChild<Editor *>()->placeFixture(u"washing-machine"_s, 900));
    const QString machine = project.fixtures().first().id;
    const QString controller = project.controller()->id;
    const QString sensor = project.sensors().first().id;
    const QString motor = project.lineParts(Line::Cold)[1].id;
    QUndoStack &stack = window->undoStack();
    QCOMPARE(stack.count(), 1);
    simulation.step(11);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);

    QVERIFY(chooseFault(machine, u"burstHoseAction"_s));
    QCOMPARE(simulation.fault(machine), FixtureFault::BurstHose);
    click(project.partRect(sensor).center());
    QVERIFY(simulation.floor().isEmpty());
    click(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QCOMPARE(stack.count(), 1);

    const auto unchanged = [&] {
        QCOMPARE(simulation.fault(machine), FixtureFault::BurstHose);
        QVERIFY(simulation.floor().isEmpty());
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        QVERIFY(simulation.isOpen(motor));
    };
    stack.undo();
    QVERIFY(!project.fixture(machine));
    unchanged();
    stack.redo();
    QVERIFY(project.fixture(machine));
    unchanged();
}

void TestProtecting::menuAndHintsFollowLanguage()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    guardedUnit(project);
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    const QString motor = project.lineParts(Line::Cold)[1].id;
    const auto texts = [&] {
        const auto *faults = window->findChild<QMenu *>(u"faultMenu"_s);
        return QStringList{ faults ? faults->title() : QString(),
                            action(u"noFaultAction"_s)->text(),
                            action(u"burstHoseAction"_s)->text(), action(u"dripAction"_s)->text() };
    };

    chooseLanguage(*window, u"ru"_s);
    QVERIFY(openFaultMenu(machine));
    QCOMPARE(texts(),
             (QStringList{ u"Неисправность"_s, u"Нет"_s, u"Разрыв шланга"_s, u"Подтекание"_s }));
    closeMenus();
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(texts(), (QStringList{ u"Ақау"_s, u"Жоқ"_s, u"Шлангтың жарылуы"_s, u"Тамшылау"_s }));
    QMenu *faults = openFaultMenu(machine);
    QVERIFY(faults);
    QVERIFY(saveWithPopups(*window, { window->findChild<QMenu *>(u"partContextMenu"_s), faults },
                           u"fault-menu-kk"_s));
    closeMenus();

    simulation.step(1); // the alarm holds the valves
    click(handleOf(motor));
    QCOMPARE(
            message(),
            u"LC1 MV1 кранын жабық ұстап тұр: сулы датчиктерді құрғатып, содан кейін LC1 басыңыз."_s);
    chooseLanguage(*window, u"ru"_s);
    click(handleOf(motor));
    QCOMPARE(message(),
             u"LC1 держит MV1 закрытым: просушите мокрые датчики, затем нажмите на LC1."_s);
    chooseLanguage(*window, u"en"_s);
    QCOMPARE(texts()[0], u"Fault"_s);
}

void TestProtecting::statusBarShowsTheNewestCondition()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    QCOMPARE(message(), u"Ready"_s);

    // A cold ball valve and a motorized valve; the riser joint seals wrong, with a gasket.
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    add(project, u"motorized-valve"_s, Line::Cold, 1);
    const QString joint = riserId(Line::Cold) + u'|' + valve;
    project.setJointChoice(joint, { FittingWay::Plain, { u"gasket"_s } });
    QCOMPARE(message(), u"Joint cold riser \u2013 BV1 leaks: a gasket on a thread"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"status-leak"_s));

    addSensorAround(project, ColdX);
    simulation.step(1);
    QCOMPARE(message(), u"LS1 is wet"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"status-wet"_s));

    addController(project);
    QCOMPARE(message(), u"LC1: leak alarm"_s);
    simulation.step(5);
    QCOMPARE(message(), u"LC1: leak alarm"_s);
    simulation.step(4);
    simulation.step(1);
    QCOMPARE(message(), u"LC1 has shut MV1"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"status-shut"_s));

    // The water is mopped up and the reset reopens the valve: its moment, then the leak again.
    QVERIFY(simulation.mop(-1e6, 1e6));
    QCOMPARE(message(), u"LC1 has shut MV1"_s);
    click(project.partRect(project.controller()->id).center());
    QCOMPARE(message(), u"LC1 opened MV1"_s);
    window->statusBar()->clearMessage(); // what the hint's timeout does
    QCOMPARE(message(), u"Joint cold riser \u2013 BV1 leaks: a gasket on a thread"_s);

    project.setJointChoice(joint, { FittingWay::Plain, { u"ptfe-tape"_s } });
    QVERIFY(simulation.conditions().isEmpty());
    QCOMPARE(message(), u"Ready"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"status-ready"_s));
}

namespace {
// A cold ball valve, a meter and a closed ball valve, the first open at 12 bar: the meter's two
// joints, rated 10 bar, break, the one below it last.
void brokenJoint(Project &project, Simulation &simulation)
{
    const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
    add(project, u"meter"_s, Line::Cold, 1);
    add(project, u"ball-valve"_s, Line::Cold, 2);
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
    simulation.setOpen(first, 0, true);
}

// The washing machine's pipe in metal-plastic, rated 10 bar, at 12 bar: the manifold breaks as the
// riser rises, the pipe when its outlet opens, so that the pipe is the newest. Returns the pipe.
QString brokenPipe(Project &project, Simulation &simulation)
{
    machineUnit(project, simulation);
    const QString section = project.manifold(Line::Cold).first().id;
    simulation.setOpen(section, 1, false);
    Pipe pipe = project.pipes().first();
    pipe.system = u"mp-16"_s;
    project.updatePipe(pipe);
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
    simulation.setOpen(section, 1, true);
    return pipe.id;
}
} // namespace

void TestProtecting::brokenPipeAndJointAreNamed_data()
{
    QTest::addColumn<bool>("pipe");
    QTest::addColumn<QString>("expected");
    QTest::addColumn<QString>("newest");
    QTest::newRow("pipe") << true
                          << u"Pipe to Washing machine, cold leaks: damaged at 12.0 bar, rated "
                             u"10.0 bar"_s
                          << u"Pipe to Washing machine, cold leaks: damaged at 12.0 bar, rated "
                             u"10.0 bar"_s;
    QTest::newRow("joint") << false
                           << u"Joint BV1 \u2013 WM1 leaks: Meter nut connector damaged at 12.0 "
                              u"bar, rated 10.0 bar"_s
                           << u"Joint WM1 \u2013 BV2 leaks: Meter nut connector damaged at 12.0 "
                              u"bar, rated 10.0 bar"_s;
}

void TestProtecting::brokenPipeAndJointAreNamed()
{
    QVERIFY(pause(*window));
    QFETCH(bool, pipe);
    QFETCH(QString, expected);
    QFETCH(QString, newest);
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    if (pipe)
        brokenPipe(project, simulation);
    else
        brokenJoint(project, simulation);
    const QList<Leak> leaks = simulation.leaks();
    const auto leak = std::ranges::find(leaks, pipe ? LeakKind::PipeDamage : LeakKind::JointDamage,
                                        &Leak::kind);
    QVERIFY(leak != leaks.end());
    QCOMPARE(leakText(project, simulation, *leak), expected);
    QCOMPARE(message(), newest);
}

void TestProtecting::brokenPipeAndJointAreNamedInRussianAndKazakh_data()
{
    QTest::addColumn<bool>("pipe");
    QTest::addColumn<QString>("language");
    QTest::addColumn<QString>("expected");
    QTest::newRow("pipe, ru")
            << true << u"ru"_s
            << u"Подводка к прибору «Стиральная машина», холодная, течёт: повреждена при 12,0 бар, "
               u"рассчитана на 10,0 бар"_s;
    QTest::newRow("pipe, kk")
            << true << u"kk"_s
            << u"«Кір жуғыш машина» құбыры, суық су ағып тұр: 12,0 бар кезінде зақымданды, "
               u"есептік қысымы 10,0 бар"_s;
    QTest::newRow("joint, ru")
            << false << u"ru"_s
            << u"Соединение BV1 – WM1 течёт: Накидная гайка для счётчика, повреждено при 12,0 бар, "
               u"рассчитано на 10,0 бар"_s;
    QTest::newRow("joint, kk")
            << false << u"kk"_s
            << u"Қосылыс BV1 – WM1 ағып тұр: Есептегіш үшін айналмалы гайка 12,0 бар кезінде "
               u"зақымданды, есептік қысымы 10,0 бар"_s;
}

void TestProtecting::brokenPipeAndJointAreNamedInRussianAndKazakh()
{
    QVERIFY(pause(*window));
    QFETCH(bool, pipe);
    QFETCH(QString, language);
    QFETCH(QString, expected);
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    if (pipe)
        brokenPipe(project, simulation);
    else
        brokenJoint(project, simulation);
    chooseLanguage(*window, language);
    const QList<Leak> leaks = simulation.leaks();
    const auto leak = std::ranges::find(leaks, pipe ? LeakKind::PipeDamage : LeakKind::JointDamage,
                                        &Leak::kind);
    QVERIFY(leak != leaks.end());
    QCOMPARE(leakText(project, simulation, *leak), expected);
}

namespace {
// A cold ball valve, a check valve (rated 10) for each id wanted, and a closed ball valve, the
// first open at 12 bar and then at 4: the check valves broke at 12 and still leak. Returns the
// check valves.
QStringList brokenChecks(Project &project, Simulation &simulation, int count)
{
    const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
    QStringList checks;
    for (int index = 1; index <= count; ++index)
        checks << add(project, u"check-valve"_s, Line::Cold, index);
    add(project, u"ball-valve"_s, Line::Cold, count + 1);
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
    simulation.setOpen(first, 0, true);
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
    return checks;
}
} // namespace

void TestProtecting::brokenPartHasReplace()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString whole = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QStringList checks = brokenChecks(project, simulation, 1);
    QCOMPARE(simulation.broken(), checks);

    QMenu *menu = openMenuAt(project.partRect(whole).center());
    QVERIFY(menu);
    QVERIFY(!menu->actions().contains(action(u"replaceAction"_s)));
    QVERIFY(!menu->actions().contains(action(u"replaceAllAction"_s)));
    closeMenus();

    menu = openMenuAt(project.partRect(checks.first()).center());
    QVERIFY(menu);
    QCOMPARE(menu->actions().last(), action(u"replaceAction"_s));
    QCOMPARE(action(u"replaceAction"_s)->text(), u"Replace with a new one"_s);
    QVERIFY(!menu->actions().contains(action(u"replaceAllAction"_s)));
    closeMenus();
}

void TestProtecting::brokenPipeHasReplace()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString pipe = brokenPipe(project, simulation);
    // The pipe and the manifold section are broken; the ball valve above them is whole.
    QCOMPARE(simulation.broken().size(), 2);
    const QString valve = project.partIds().first();
    QVERIFY(!simulation.breakOf(valve));
    const QList<Leak> leaks = simulation.leaks();
    const auto leak = std::ranges::find(leaks, LeakKind::PipeDamage, &Leak::kind);
    QVERIFY(leak != leaks.end());

    QMenu *menu = openMenuAt(project.partRect(valve).center());
    QVERIFY(menu);
    QVERIFY(!menu->actions().contains(action(u"replaceAction"_s)));
    QVERIFY(!menu->actions().contains(action(u"replaceAllAction"_s)));
    closeMenus();

    menu = openMenuAt(leak->point);
    QVERIFY(menu);
    QCOMPARE(editorScene()->selectedPipeId(), pipe);
    QCOMPARE(menu->actions().last(), action(u"replaceAllAction"_s));
    QVERIFY(menu->actions().contains(action(u"replaceAction"_s)));
    closeMenus();

    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
    menu = openMenuAt(leak->point);
    QVERIFY(menu);
    clickMenuItem(menu, action(u"replaceAction"_s));
    QVERIFY(!simulation.breakOf(pipe));
    const QList<Leak> after = simulation.leaks();
    QVERIFY(std::ranges::find(after, LeakKind::PipeDamage, &Leak::kind) == after.end());
    QCOMPARE(simulation.broken().size(), 1);
}

void TestProtecting::brokenJointHasOnlyReplace()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString meter = add(project, u"meter"_s, Line::Cold, 1);
    add(project, u"ball-valve"_s, Line::Cold, 2);
    const Joint joint = project.joint(first + u'|' + meter).value_or(Joint{});
    QVERIFY(!joint.key.isEmpty());
    const QPointF middle = (joint.from + joint.to) / 2;

    // Whole: selected, no menu.
    QVERIFY(!openMenuAt(middle));
    QCOMPARE(editorScene()->selectedJointKey(), joint.key);

    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
    simulation.setOpen(first, 0, true);
    QCOMPARE(simulation.broken().size(), 2);
    QMenu *menu = openMenuAt(middle);
    QVERIFY(menu);
    QCOMPARE(menu->actions(),
             (QList<QAction *>{ action(u"replaceAction"_s), action(u"replaceAllAction"_s) }));
    QVERIFY(saveScreenshot(*menu, u"f14"_s, u"replace-menu"_s));
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"replace-window"_s));
    closeMenus();
}

void TestProtecting::replacingAboveTheRatingHints()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QStringList checks = brokenChecks(project, simulation, 1);
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
    const int edits = window->undoStack().count();
    QMenu *menu = openMenuAt(project.partRect(checks.first()).center());
    QVERIFY(menu);
    clickMenuItem(menu, action(u"replaceAction"_s));
    QCOMPARE(message(), u"CV1 broke again at 12.0 bar: lower the pressure first"_s);
    VERIFY_NEAR(simulation.breakOf(checks.first()).value_or(Break{}).at, 12);

    // Lowered, it is replaced for good, and nothing says so.
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
    window->statusBar()->clearMessage();
    menu = openMenuAt(project.partRect(checks.first()).center());
    QVERIFY(menu);
    clickMenuItem(menu, action(u"replaceAction"_s));
    QVERIFY(!simulation.breakOf(checks.first()));
    QCOMPARE(message(), u"Ready"_s);
    QCOMPARE(window->undoStack().count(), edits);
    QVERIFY(!window->isWindowModified());
}

void TestProtecting::replacingHintsFollowLanguage()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QStringList checks = brokenChecks(project, simulation, 2);
    project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
    QVERIFY(simulation.broken().size() >= 2);
    const auto replace = [&](const QString &id, const QString &which) {
        QMenu *menu = openMenuAt(project.partRect(id).center());
        QVERIFY(menu);
        clickMenuItem(menu, action(which));
    };
    QCOMPARE(action(u"replaceAllAction"_s)->text(), u"Replace everything broken"_s);
    replace(checks.first(), u"replaceAllAction"_s);
    const QStringList again = simulation.broken();
    QCOMPARE(message(),
             ::objectName(project, again.first()) + u", "_s + ::objectName(project, again.last())
                     + u" broke again: lower the pressure first"_s);
    chooseLanguage(*window, u"ru"_s);
    replace(checks.first(), u"replaceAction"_s);
    QCOMPARE(message(),
             u"%1: снова поломка при 12,0 бар, сначала снизьте давление"_s.arg(
                     ::objectName(project, checks.first())));
    replace(checks.first(), u"replaceAllAction"_s);
    QCOMPARE(message(),
             ::objectName(project, again.first()) + u", "_s + ::objectName(project, again.last())
                     + u": снова поломка, сначала снизьте давление"_s);
    chooseLanguage(*window, u"kk"_s);
    replace(checks.first(), u"replaceAction"_s);
    QCOMPARE(message(),
             u"%1 12,0 бар кезінде қайтадан бұзылды: алдымен қысымды төмендетіңіз"_s.arg(
                     ::objectName(project, checks.first())));
    replace(checks.first(), u"replaceAllAction"_s);
    QCOMPARE(message(),
             ::objectName(project, again.first()) + u", "_s + ::objectName(project, again.last())
                     + u" қайтадан бұзылды: алдымен қысымды төмендетіңіз"_s);
}

void TestProtecting::replaceAsksTheGateAndTheTest()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QStringList checks = brokenChecks(project, simulation, 2);
    const std::optional<Break> broke = simulation.breakOf(checks.first());
    QVERIFY(broke);
    const int edits = window->undoStack().count();

    KindGate gate;
    gate.refused = { UserAction::Kind::Replace };
    window->setActionGate(&gate);
    QMenu *menu = openMenuAt(project.partRect(checks.first()).center());
    QVERIFY(menu);
    clickMenuItem(menu, action(u"replaceAction"_s));
    QVERIFY(simulation.breakOf(checks.first()));
    QCOMPARE(message(), u"Not now."_s);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::Replace);
    QCOMPARE(gate.asked[0].id, checks.first());
    window->statusBar()->clearMessage();
    menu = openMenuAt(project.partRect(checks.first()).center());
    QVERIFY(menu);
    clickMenuItem(menu, action(u"replaceAllAction"_s));
    QCOMPARE(simulation.broken().size(), 2);
    QCOMPARE(message(), u"Not now."_s);
    QCOMPARE(gate.asked.size(), 2);
    QCOMPARE(gate.asked[1].kind, UserAction::Kind::Replace);
    QCOMPARE(gate.asked[1].id, QString());
    window->setActionGate(nullptr);

    // The pump holds water: the real gate refuses.
    const QString last = project.partIds().last();
    simulation.setOpen(project.partIds().first(), 0, false);
    QVERIFY(simulation.setTestMode(true));
    QVERIFY(simulation.plugOutlets());
    QVERIFY(simulation.attachPump({ last, u"out"_s }));
    QVERIFY(simulation.stroke());
    QVERIFY(simulation.holdsPressure());
    menu = openMenuAt(project.partRect(checks.first()).center());
    QVERIFY(menu);
    clickMenuItem(menu, action(u"replaceAction"_s));
    QCOMPARE(message(), u"Release the pressure first"_s);
    QVERIFY(simulation.breakOf(checks.first()));
    QCOMPARE(window->undoStack().count(), edits);
}

void TestProtecting::brokenPipeDripsFromItsMiddle()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString id = brokenPipe(project, simulation);
    const QList<Leak> leaks = simulation.leaks();
    const auto leak = std::ranges::find(leaks, LeakKind::PipeDamage, &Leak::kind);
    QVERIFY(leak != leaks.end());
    QCOMPARE(leak->id, id);
    const auto *drops = static_cast<DropsItem *>(sceneItem(scene(), u"drops:damage:"_s + id));
    QVERIFY(drops);
    QVERIFY(drops->isVisible());
    QCOMPARE(drops->point(), leak->point);
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"broken-pipe"_s));
}

void TestProtecting::poursAreNotConditions()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    addAt(project, u"meter"_s, { .line = Line::Cold });
    QVERIFY(!simulation.leaks().isEmpty());
    QVERIFY(simulation.conditions().isEmpty());
    QCOMPARE(message(), u"Ready"_s);
}

void TestProtecting::hintStaysUntilItsTimeout()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString machine = machineUnit(project, simulation);
    KindGate gate;
    gate.refused = { UserAction::Kind::SetFault };
    window->setActionGate(&gate);
    QVERIFY(chooseFault(machine, u"burstHoseAction"_s));
    QCOMPARE(message(), u"Not now."_s);

    simulation.setFault(machine, FixtureFault::Drip);
    QCOMPARE(simulation.conditions().size(), 1);
    QCOMPARE(message(), u"Not now."_s);
    window->statusBar()->clearMessage();
    QCOMPARE(message(), u"Washing machine drips"_s);
}

void TestProtecting::conditionsFollowLanguage()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    riserSeep(project);
    addSensorAround(project, ColdX);
    simulation.step(1);
    QCOMPARE(message(), u"LS1 is wet"_s);

    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(message(), u"LS1 \u043d\u0430\u043c\u043e\u043a"_s);
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(message(), u"LS1 \u0441\u0443 \u0431\u043e\u043b\u0434\u044b"_s);
}

// The design's scenario 1: flax under the union's nut between BV1 and MV1 leaks once BV1 opens,
// onto the floor under the cold line; a sensor dropped there raises the alarm and both motorized
// valves shut 10 s later, but the joint is above MV1, so it keeps leaking.
void TestProtecting::scenarioFlaxOnAUnion()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();

    // The joint selected and set in the panel: the union way, flax with paste under its nut.
    const QString key = unit.coldValve + u'|' + unit.coldMotor;
    const std::optional<Joint> joint = project.joint(key);
    if (!joint)
        QFAIL("no joint between BV1 and MV1");
    click((joint->from + joint->to) / 2);
    QCOMPARE(editorScene()->selectedJointKey(), key);
    auto *way = window->findChild<QComboBox *>(u"jointWayCombo"_s);
    QVERIFY(way && way->isVisible());
    chooseComboItem(way, u"With a union"_s);
    QCOMPARE(project.joint(key).value_or(Joint{}).way, FittingWay::Union);
    const QList<Seal> seals = project.joint(key).value_or(Joint{}).seals;
    const auto nut = std::ranges::find(seals, SealKind::Nut, &Seal::kind);
    QVERIFY(nut != seals.end());
    const qsizetype nutIndex = nut - seals.begin();
    auto *nutSeal = window->findChild<QComboBox *>(u"sealCombo_%1"_s.arg(nutIndex));
    QVERIFY(nutSeal && nutSeal->isVisible());
    chooseComboItem(nutSeal, u"Flax with paste"_s);
    const Seal flax = project.joint(key).value_or(Joint{}).seals.value(nutIndex);
    QCOMPARE(flax.sealing, u"flax-paste"_s);
    QCOMPARE(sealingFault(flax), SealingFault::WindingOnNut);
    // BV1 is closed, so the joint has no pressure.
    QVERIFY(simulation.leaks().isEmpty());
    QVERIFY(simulation.conditions().isEmpty());

    // BV1 opened by its handle: the riser's 4 bar through the open ball valve (ζ 0.3) into the
    // seep (300 bar per (L/min)²).
    click(handleOf(unit.coldValve));
    QVERIFY(simulation.isOpen(unit.coldValve));
    const double seep = std::sqrt(4 / (300 + lossR(0.3, 15)));
    const Leak leak = leakOf(simulation, u"joint:"_s + key);
    QCOMPARE(leak.kind, LeakKind::Joint);
    VERIFY_NEAR(leak.flow, seep);
    auto *label = static_cast<TextItem *>(sceneItem(scene(), leak.key));
    QVERIFY(label);
    QVERIFY(label->isVisible());
    QCOMPARE(label->text(), flowText(leak.flow));
    QVERIFY(paintsRed(*label));
    QCOMPARE(message(), u"Joint BV1 – MV1 leaks: winding on a union nut"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"scenario-1-joint"_s));

    // A simulated minute at ×60: its puddle, under the cold line, holds what it leaked.
    const double e0 = simulation.elapsed();
    QVERIFY(runUntil(*window, [&] { return simulation.elapsed() >= e0 + 60; }));
    const double e1 = simulation.elapsed();
    QCOMPARE(simulation.puddles().size(), 1);
    const Puddle puddle = simulation.puddles().first();
    QCOMPARE(puddle.source, leak.key);
    QCOMPARE(puddle.x, Board::ColdAxis);
    VERIFY_LITRES(puddle.litres, leak.flow * (e1 - e0) / 60);
    const auto *litres = static_cast<TextItem *>(sceneItem(scene(), u"litres:1"_s));
    QVERIFY(litres);
    QCOMPARE(litres->text(), litresText(puddle.litres));

    // A sensor dropped under the cold line is wet at once, and the alarm starts.
    QVERIFY(window->findChild<Editor *>()->place(u"floor-sensor"_s, { .x = Board::ColdAxis - 35 }));
    QCOMPARE(project.sensors().size(), 1);
    const QString sensor = project.sensors().first().id;
    QVERIFY(simulation.isWet(sensor));
    QVERIFY(partItem(sensor)->isWet());
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QCOMPARE(simulation.driveTimeLeft(), DriveTime);
    QVERIFY(partItem(unit.controller)->alarm());
    QVERIFY(simulation.isOpen(unit.coldMotor));
    QVERIFY(simulation.isOpen(unit.hotMotor));

    // 10 s later MV1 and MV2 are shut, but the joint above MV1 leaks as before, and its litres
    // keep rising at its flow.
    QVERIFY(runUntil(*window, [&] { return simulation.elapsed() >= e1 + DriveTime; }));
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(unit.coldMotor));
    QVERIFY(!simulation.isOpen(unit.hotMotor));
    VERIFY_NEAR(leakOf(simulation, leak.key).flow, seep);
    const double e2 = simulation.elapsed();
    const double shutLitres = floorLitres(simulation);
    QVERIFY(runUntil(*window, [&] { return simulation.elapsed() >= e2 + 30; }));
    QVERIFY(floorLitres(simulation) > shutLitres);
    VERIFY_LITRES(floorLitres(simulation) - shutLitres,
                  leak.flow * (simulation.elapsed() - e2) / 60);
    QVERIFY(partItem(sensor)->isWet());
    QVERIFY(partItem(unit.controller)->alarm());
    QCOMPARE(message(), u"LC1 has shut MV1, MV2"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"scenario-1-alarm"_s));

    // The conditions and the litres in Russian and Kazakh.
    chooseLanguage(*window, u"ru"_s);
    QCOMPARE(message(), u"LC1 перекрыл MV1, MV2"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"conditions-ru"_s));
    chooseLanguage(*window, u"kk"_s);
    QCOMPARE(message(), u"LC1 MV1, MV2 жапты"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"conditions-kk"_s));
    chooseLanguage(*window, u"en"_s);
    QCOMPARE(message(), u"LC1 has shut MV1, MV2"_s);
}

// The design's scenarios 2 to 4, which go on with one unit. 2: the washing machine's hose bursts,
// and a sensor beside it gets wet the moment its puddle reaches it; both motorized valves shut
// 10 s later. 3: the litres on the floor stop rising. 4: the reset refuses while the sensor is
// wet; with the fault cleared, the sensor mopped and the controller clicked, the water is back.
void TestProtecting::scenarioBurstHoseToReset()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();

    // 2. A sensor 40 mm right of the machine and none under the cabinet; BV1, BV2 and outlet 1
    // opened by their handles; Fault ▸ Burst hose on the machine.
    QVERIFY(window->findChild<Editor *>()->place(
            u"floor-sensor"_s, { .x = project.fixtureRect(unit.machine).right() + 40 }));
    QCOMPARE(project.sensors().size(), 1);
    const QString sensor = project.sensors().first().id;
    click(handleOf(unit.coldValve));
    click(handleOf(unit.hotValve));
    click(handleOf(unit.coldSection, 1));
    QVERIFY(simulation.isOpen(unit.coldValve));
    QVERIFY(simulation.isOpen(unit.hotValve));
    QVERIFY(simulation.isOpen(unit.coldSection, 1));
    QVERIFY(simulation.leaks().isEmpty());
    QMenu *faults = openFaultMenu(unit.machine);
    QVERIFY(faults);
    QVERIFY(saveWithPopups(*window, { window->findChild<QMenu *>(u"partContextMenu"_s), faults },
                           u"scenario-2-fault-menu"_s));
    clickMenuItem(faults, action(u"burstHoseAction"_s));
    QCOMPARE(simulation.fault(unit.machine), FixtureFault::BurstHose);
    const Leak burst = leakOf(simulation, u"fault:"_s + unit.machine);
    QCOMPARE(burst.kind, LeakKind::Fault);
    QVERIFY(burst.flow >= MinShownFlow);
    auto *label = static_cast<TextItem *>(sceneItem(scene(), burst.key));
    QVERIFY(label);
    QVERIFY(label->isVisible());
    QCOMPARE(label->text(), flowText(burst.flow));
    QVERIFY(paintsRed(*label));

    // Time runs until the sensor is wet: the alarm started when the puddle under the cold inlet,
    // growing by the burst's flow, held the litres to reach the sensor.
    const double e0 = simulation.elapsed();
    const QRectF picture = project.partRect(sensor);
    const double reach = litresToReach(project.portPosition(unit.machine, u"cold"_s).x(),
                                       picture.left(), picture.right());
    const double wetting = reach / burst.flow * 60; // s after e0
    QVERIFY(!simulation.isWet(sensor));
    QVERIFY(runUntil(*window, [&] { return simulation.isWet(sensor); }));
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    VERIFY_SECONDS(simulation.elapsed() - (DriveTime - simulation.driveTimeLeft()), e0 + wetting);
    QVERIFY(partItem(sensor)->isWet());
    QVERIFY(partItem(unit.controller)->alarm());
    QVERIFY(simulation.isOpen(unit.coldMotor));
    QVERIFY(simulation.isOpen(unit.hotMotor));
    QCOMPARE(message(), u"LC1: leak alarm"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"scenario-2-wet"_s));

    // 10 s later MV1 and MV2 are shut: the hose poured until then, and no more.
    QVERIFY(runUntil(*window, [&] { return simulation.alarmState() == AlarmState::Shut; }));
    QVERIFY(!simulation.isOpen(unit.coldMotor));
    QVERIFY(!simulation.isOpen(unit.hotMotor));
    QVERIFY(simulation.leaks().isEmpty());
    VERIFY_LITRES(floorLitres(simulation), burst.flow * (wetting + DriveTime) / 60);

    // 3. 60 s more: the litres on the floor are unchanged.
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), 1);
    const double e1 = simulation.elapsed();
    QVERIFY(runUntil(*window, [&] { return simulation.elapsed() >= e1 + 60; }));
    QCOMPARE(simulation.floor(), floor);
    const auto *litres = static_cast<TextItem *>(sceneItem(scene(), u"litres:1"_s));
    QVERIFY(litres);
    QCOMPARE(litres->text(), litresText(floor[0].litres));
    QCOMPARE(message(), u"LC1 has shut MV1, MV2"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"scenario-3-stopped"_s));

    // 4. A click on the controller is refused while the sensor is wet, and the hint names it.
    click(project.partRect(unit.controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(!simulation.isOpen(unit.coldMotor));
    QVERIFY(!simulation.isOpen(unit.hotMotor));
    QCOMPARE(message(), u"LS1 is still wet: click it to mop up."_s);

    // Fault ▸ None; a click on the sensor mops its puddle, and a click on the controller opens
    // MV1 and MV2.
    QVERIFY(chooseFault(unit.machine, u"noFaultAction"_s));
    QCOMPARE(simulation.fault(unit.machine), FixtureFault::None);
    click(picture.center());
    QVERIFY(!simulation.isWet(sensor));
    QVERIFY(!partItem(sensor)->isWet());
    QVERIFY(simulation.floor().isEmpty());
    QVERIFY(!sceneItem(scene(), u"puddle:1"_s));
    click(project.partRect(unit.controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QVERIFY(simulation.isOpen(unit.coldMotor));
    QVERIFY(simulation.isOpen(unit.hotMotor));
    QVERIFY(!partItem(unit.controller)->alarm());
    QCOMPARE(message(), u"LC1 opened MV1, MV2"_s);

    // The machine's button: it runs at its flow, and nothing leaks.
    const PartItem *machine = partItem(unit.machine);
    click(machine->mapToScene(machine->buttonTarget().center()));
    QVERIFY(simulation.isOn(unit.machine));
    QVERIFY(simulation.fixtureFlow(unit.machine) > 0);
    QVERIFY(simulation.leaks().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"scenario-4-reset"_s));
}

// The design's scenario 5: with only a sensor under the cold line, the burst hose's water piles up
// beside the machine for five minutes; its puddle stops growing at 600 mm, short of the sensor,
// and the motorized valves stay open.
void TestProtecting::scenarioWithoutASensorWaterPilesUp()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    QVERIFY(window->findChild<Editor *>()->place(u"floor-sensor"_s, { .x = Board::ColdAxis - 35 }));
    QCOMPARE(project.sensors().size(), 1);
    const QString sensor = project.sensors().first().id;
    click(handleOf(unit.coldValve));
    click(handleOf(unit.coldSection, 1));
    QVERIFY(simulation.isOpen(unit.coldValve));
    QVERIFY(simulation.isOpen(unit.coldSection, 1));
    QVERIFY(chooseFault(unit.machine, u"burstHoseAction"_s));
    QCOMPARE(simulation.fault(unit.machine), FixtureFault::BurstHose);
    const Leak burst = leakOf(simulation, u"fault:"_s + unit.machine);
    QVERIFY(burst.flow >= MinShownFlow);

    // Five simulated minutes at ×60: every litre the hose poured is on the floor, in one
    // puddle as wide as a puddle gets.
    const double e0 = simulation.elapsed();
    QVERIFY(runUntil(*window, [&] { return simulation.elapsed() >= e0 + 300; }));
    const double e1 = simulation.elapsed();
    VERIFY_LITRES(floorLitres(simulation), burst.flow * (e1 - e0) / 60);
    const QList<Stretch> floor = simulation.floor();
    QCOMPARE(floor.size(), 1);
    QCOMPARE(floor[0].right - floor[0].left, 600.0);
    QCOMPARE((floor[0].left + floor[0].right) / 2, burst.point.x());
    const auto *puddle = static_cast<PuddleItem *>(sceneItem(scene(), u"puddle:1"_s));
    QVERIFY(puddle);
    QCOMPARE(puddle->right() - puddle->left(), 600.0);
    QVERIFY(!simulation.isWet(sensor));
    QVERIFY(!partItem(sensor)->isWet());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QVERIFY(!partItem(unit.controller)->alarm());
    QVERIFY(simulation.isOpen(unit.coldMotor));
    QVERIFY(simulation.isOpen(unit.hotMotor));
    QCOMPARE(message(), u"Washing machine: burst hose"_s);
    QVERIFY(saveScreenshot(*window, u"f09"_s, u"scenario-5-piling-up"_s));
}

QTEST_MAIN(TestProtecting)
#include "tst_protecting.moc"
