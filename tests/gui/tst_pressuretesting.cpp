// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/conditiontext.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/pressuretestpanel.h"
#include "app/pressuretesttext.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QGraphicsEllipseItem>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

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

QString add(Project &project, const QString &type, Line line, int index)
{
    return project.addPart(partFromType(*project.catalog().part(type)),
                           { .line = line, .index = index });
}

QString addAt(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// The cold line of a pressure test: ball valve, tee (side free), strainer, spacer or meter, check
// valve, reducer with a plug on its side, tee with a plug, then a two-outlet manifold with a cap
// and a washing machine piped from outlet 1.
struct Unit
{
    QString bv, t1, t2, m1, wm;
};

// The unit outside the mode.
Unit buildUnit(Project &project, bool withMeter = false)
{
    Unit unit;
    unit.bv = add(project, u"ball-valve"_s, Line::Cold, 0);
    unit.t1 = add(project, u"tee"_s, Line::Cold, 1);
    add(project, u"y-strainer"_s, Line::Cold, 2);
    add(project, withMeter ? u"meter"_s : u"meter-spacer"_s, Line::Cold, 3);
    add(project, u"check-valve"_s, Line::Cold, 4);
    const QString prv = add(project, u"reducer"_s, Line::Cold, 5);
    addAt(project, u"plug-1-4"_s, { .host = prv });
    unit.t2 = add(project, u"tee"_s, Line::Cold, 6);
    addAt(project, u"plug-1-2"_s, { .host = unit.t2 });
    unit.m1 = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    unit.wm = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { unit.m1, u"outlet-1"_s }, { unit.wm, u"cold"_s }, u"ppr-20"_s, 8 });
    return unit;
}

// The unit in the mode, its outlets plugged and the pump on t1's side.
Unit readyUnit(Project &project, Simulation &simulation, bool withMeter = false)
{
    const Unit unit = buildUnit(project, withMeter);
    simulation.setTestMode(true);
    simulation.plugOutlets();
    simulation.attachPump({ unit.t1, u"side"_s });
    return unit;
}

bool strokes(Simulation &simulation, int count)
{
    for (int stroke = 0; stroke < count; ++stroke) {
        if (!simulation.stroke())
            return false;
    }
    return true;
}

bool releaseAll(Simulation &simulation)
{
    while (simulation.holdsPressure()) {
        if (!simulation.release())
            return false;
    }
    return true;
}

const QString Under = u"Release the pressure first"_s;

// Times out the status bar's message at once; false if it had no timeout.
bool timeOutStatus(MainWindow &window)
{
    // The status bar times a message out with a timer of its own.
    const QList<QTimer *> timers
            = window.statusBar()->findChildren<QTimer *>(Qt::FindDirectChildrenOnly);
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

CanvasView *canvasOf(MainWindow &window)
{
    return window.findChild<CanvasView *>(u"canvasView"_s);
}

void clickAt(MainWindow &window, QPointF scenePos)
{
    CanvasView *canvas = canvasOf(window);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, scenePos));
}

// The scene point over a valve's handle: outlet 0 is a part's own valve, n the one on a manifold
// section's outlet-<n>.
QPointF handleOf(MainWindow &window, const QString &valve, int outlet = 0)
{
    const auto *item = static_cast<const PartItem *>(sceneItem(canvasOf(window)->scene(), valve));
    return item->mapToScene(item->handleTarget(outlet).center());
}

// Refuses every action with "Not now.", remembering what it was asked.
class RefusingGate : public ActionGate
{
public:
    QList<UserAction> asked;
    QString refusal(const UserAction &action) override
    {
        asked << action;
        return u"Not now."_s;
    }
};

// The parts, fixtures and joints whose rects the pump's picture overlaps, by id or key; "no pump"
// without one.
QStringList underThePump(const QGraphicsScene *scene)
{
    const QList<QGraphicsItem *> items = scene->items();
    const auto pump = std::ranges::find_if(items, [](const QGraphicsItem *item) {
        return item->data(PartItem::IdKey).toString() == u"pump"_s;
    });
    if (pump == items.end())
        return { u"no pump"_s };
    QStringList under;
    for (const QGraphicsItem *item : items) {
        if (item == *pump
            || (!dynamic_cast<const PartItem *>(item) && !dynamic_cast<const JointItem *>(item)))
            continue;
        if (item->sceneBoundingRect().intersects((*pump)->sceneBoundingRect()))
            under << item->data(PartItem::IdKey).toString();
    }
    return under;
}

// The data of each lit port's ring, "pump-port:<id>/<port>", sorted.
QStringList litPorts(const QGraphicsScene *scene)
{
    QStringList keys;
    for (const QGraphicsItem *item : scene->items()) {
        const QString key = item->data(PartItem::IdKey).toString();
        if (key.startsWith(u"pump-port:"_s))
            keys << key;
    }
    keys.sort();
    return keys;
}

// The radius of a lit port's ring; 0 with none lit.
qreal litRingRadius(const QGraphicsScene *scene)
{
    for (const QGraphicsItem *item : scene->items()) {
        if (item->data(PartItem::IdKey).toString().startsWith(u"pump-port:"_s))
            return static_cast<const QGraphicsEllipseItem *>(item)->rect().width() / 2;
    }
    return 0;
}

// Every port on the board, the parts' and the fixtures', with its position.
QList<std::pair<PortRef, QPointF>> boardPorts(const Project &project)
{
    QList<std::pair<PortRef, QPointF>> ports;
    for (const QString &id : project.partIds()) {
        for (const PortSpec &port : project.catalog().part(project.part(id)->type)->ports)
            ports.append({ { id, port.name }, project.portPosition(id, port.name) });
    }
    for (const PlacedFixture &fixture : project.fixtures()) {
        for (const PortSpec &port : project.catalog().fixture(fixture.type)->ports)
            ports.append(
                    { { fixture.id, port.name }, project.portPosition(fixture.id, port.name) });
    }
    return ports;
}

// The design's scenario unit, by id.
struct ScenarioUnit
{
    QString bv, topTee, topPlug, strainer, meter, checkValve, coldReducer, coldGauge, coldTee,
            arrestor, coldSection, hotValve, hotReducer, hotGauge, hotTee, hotPlug, hotSection,
            mixer, machine, mixerCold, mixerHot, machinePipe;
};

// The design's scenario unit, built through the editor and the Pipe tool. The cold line: ball
// valve, the top tee with a ½″ plug, strainer, meter, check valve, reducer with a gauge-6, tee with
// an arrestor, and a manifold-3 with a cap. The hot line: ball valve, reducer with a gauge-6, tee
// with a ½″ plug, and a manifold-2 with a cap. A kitchen mixer piped on PPR 20 from outlet 1 of
// both, a washing machine on metal-plastic 16 from cold outlet 2; those three outlet valves are
// clicked open, the ball valves and cold outlet 3 stay shut.
void buildScenarioUnit(MainWindow &window, ScenarioUnit *unit)
{
    Project &project = window.project();
    Simulation &simulation = window.simulation();
    auto *editor = window.findChild<Editor *>();
    auto *mainBar = window.findChild<QToolBar *>(u"mainToolBar"_s);
    auto *systems = window.findChild<QComboBox *>(u"newPipeSystemCombo"_s);
    auto *scene = window.findChild<EditorScene *>();
    auto *pipeAction = window.findChild<QAction *>(u"pipeAction"_s);
    QVERIFY(editor && mainBar && systems && scene && pipeAction);
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"tee"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s })
        QVERIFY(editor->place(type, { .line = Line::Cold, .index = index++ }));
    index = 0;
    for (const QString &type : { u"ball-valve"_s, u"reducer"_s, u"tee"_s })
        QVERIFY(editor->place(type, { .line = Line::Hot, .index = index++ }));
    QVERIFY(editor->place(u"manifold-3"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-2"_s, { .line = Line::Hot, .index = 0 }));
    for (const Line line : { Line::Cold, Line::Hot })
        QVERIFY(editor->place(u"manifold-cap"_s, { .line = line }));
    const QList<PlacedPart> cold = project.lineParts(Line::Cold);
    const QList<PlacedPart> hot = project.lineParts(Line::Hot);
    QCOMPARE(cold.size(), 7);
    QCOMPARE(hot.size(), 3);
    unit->bv = cold[0].id;
    unit->topTee = cold[1].id;
    unit->strainer = cold[2].id;
    unit->meter = cold[3].id;
    unit->checkValve = cold[4].id;
    unit->coldReducer = cold[5].id;
    unit->coldTee = cold[6].id;
    unit->coldSection = project.manifold(Line::Cold).first().id;
    unit->hotValve = hot[0].id;
    unit->hotReducer = hot[1].id;
    unit->hotTee = hot[2].id;
    unit->hotSection = project.manifold(Line::Hot).first().id;
    QVERIFY(editor->place(u"plug-1-2"_s, { .host = unit->topTee }));
    QVERIFY(editor->place(u"gauge-6"_s, { .host = unit->coldReducer }));
    QVERIFY(editor->place(u"arrestor"_s, { .host = unit->coldTee }));
    QVERIFY(editor->place(u"gauge-6"_s, { .host = unit->hotReducer }));
    QVERIFY(editor->place(u"plug-1-2"_s, { .host = unit->hotTee }));
    unit->topPlug = project.sidePart(unit->topTee)->id;
    unit->coldGauge = project.sidePart(unit->coldReducer)->id;
    unit->arrestor = project.sidePart(unit->coldTee)->id;
    unit->hotGauge = project.sidePart(unit->hotReducer)->id;
    unit->hotPlug = project.sidePart(unit->hotTee)->id;
    QVERIFY(editor->placeFixture(u"kitchen-mixer"_s, 300));
    QVERIFY(editor->placeFixture(u"washing-machine"_s, 900));
    QCOMPARE(project.fixtures().size(), 2);
    unit->mixer = project.fixtures()[0].id;
    unit->machine = project.fixtures()[1].id;

    // The Pipe tool draws each pipe from a click on the outlet and one on the inlet, in the
    // system chosen beside it.
    const auto drawPipes = [&](const QList<std::pair<PortRef, PortRef>> &pipes) {
        QTest::mouseClick(mainBar->widgetForAction(pipeAction), Qt::LeftButton);
        QVERIFY(scene->pipeTool());
        for (const auto &[outlet, inlet] : pipes) {
            clickAt(window, project.portPosition(outlet.id, outlet.port));
            clickAt(window, project.portPosition(inlet.id, inlet.port));
        }
        QTest::mouseClick(mainBar->widgetForAction(pipeAction), Qt::LeftButton);
        QVERIFY(!scene->pipeTool());
    };
    QCOMPARE(systems->currentData().toString(), u"ppr-20"_s);
    drawPipes({ { { unit->coldSection, u"outlet-1"_s }, { unit->mixer, u"cold"_s } },
                { { unit->hotSection, u"outlet-1"_s }, { unit->mixer, u"hot"_s } } });
    chooseComboItem(systems, u"Metal-plastic pipe 16 (compression)"_s);
    drawPipes({ { { unit->coldSection, u"outlet-2"_s }, { unit->machine, u"cold"_s } } });
    const QList<Pipe> pipes = project.pipes();
    QCOMPARE(pipes.size(), 3);
    QCOMPARE(pipes[0].inlet, (PortRef{ unit->mixer, u"cold"_s }));
    QCOMPARE(pipes[1].inlet, (PortRef{ unit->mixer, u"hot"_s }));
    QCOMPARE(pipes[2].inlet, (PortRef{ unit->machine, u"cold"_s }));
    QCOMPARE(pipes[2].system, u"mp-16"_s);
    unit->mixerCold = pipes[0].id;
    unit->mixerHot = pipes[1].id;
    unit->machinePipe = pipes[2].id;

    for (const int outlet : { 1, 2 })
        clickAt(window, handleOf(window, unit->coldSection, outlet));
    clickAt(window, handleOf(window, unit->hotSection, 1));
    QVERIFY(simulation.isOpen(unit->coldSection, 1));
    QVERIFY(simulation.isOpen(unit->coldSection, 2));
    QVERIFY(!simulation.isOpen(unit->coldSection, 3));
    QVERIFY(simulation.isOpen(unit->hotSection, 1));
    QVERIFY(!simulation.isOpen(unit->bv));
    QVERIFY(!simulation.isOpen(unit->hotValve));
    QVERIFY(simulation.leaks().isEmpty());
}

} // namespace

class TestPressureTesting : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void editsAreRefusedUnderPressure();
    void strokeRefusedUntilReady();
    void inletsAndBareOutletsLockUnderPressure();
    void aLowerValveWithAFreeOutLocksUnderPressure();
    void resetOpeningTheInletIsRefusedUnderPressure();
    void resetDuringTheDriveOpeningTheInletIsRefusedUnderPressure();
    void disconnectedFixtureClickShowsTheHint();
    void undoNeverUndoesAStroke();
    void resultTextsNameTheSectionsAndPipes();
    void resultLeakIsNamedFromTheLeak();
    void ratedBelowShowsOnlyBeforeTheStages();
    void overpumpedPipeIsFlaggedAndListed();
    void toolbarHoldsTheModeButton();
    void modeButtonShowsAndHidesThePanel();
    void checksTickAsTheUnitChanges();
    void plugTheOutletsButton();
    void checksFollowThePumpsLine();
    void refusedStrokeShowsWhatIsLeft();
    void pumpingStartsStageOne();
    void theWindowRefusesUnderPressure();
    void resultShowsAndHints();
    void leavingTheModeMidTestDropsIt();
    void resultFollowsTheLanguage();
    void newLeavesTheMode();
    void toolbarRowFitsEveryLanguage();
    void attachPumpLightsThePorts();
    void escapeCancelsThePick();
    void pickAsksTheGate();
    void thePickInstructionLastsUntilThePickEnds();
    void pumpReadingFollowsTheNeedle();
    void pluggedFixturesAreDimmedAndPipesCapped();
    void disconnectedFixtureClickShowsTheHintOnTheBoard();
    void failedLeaksAreOutlined();
    void pumpOverlapsNothingOnTheBoard();
    void theHoseTouchesNoPortButItsOwn();
    void scenarioMeterStillFittedIsRefused();
    void scenarioCleanUnitFromTheTopPasses();
    void scenarioFlaxOnAUnionFails_data();
    void scenarioFlaxOnAUnionFails();
    void scenarioFromAManifoldOutletLeavesTheTopUntested();
    void scenarioFixingTheJointPasses();

private:
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return window->findChild<T *>(name);
    }
    [[nodiscard]] QString labelText(const QString &name) const
    {
        const auto *label = named<QLabel>(name);
        return label ? label->text() : QString();
    }
    [[nodiscard]] bool ticked(const QString &name) const
    {
        const auto *box = named<QCheckBox>(name);
        return box && box->isChecked();
    }
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    // Clicks the mode's button on its toolbar; false if there is none.
    bool clickModeButton()
    {
        auto *bar = named<QToolBar>(u"pressureTestToolBar"_s);
        auto *action = named<QAction>(u"pressureTestAction"_s);
        if (!bar || !action || !bar->widgetForAction(action))
            return false;
        QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
        return true;
    }
    // Clicks the panel's button; false if it isn't shown.
    bool press(const QString &name)
    {
        auto *button = named<QPushButton>(name);
        if (!button || !button->isVisible())
            return false;
        QTest::mouseClick(button, Qt::LeftButton);
        return true;
    }
    void chooseLanguage(const QString &code)
    {
        auto *menu = named<QMenu>(u"languageMenu"_s);
        clickMenuBarItem(*window, menu);
        clickMenuItem(menu, named<QAction>("languageAction_" + code));
    }
    // The scenario unit in the mode, ready for the test with the pump on the top tee's side: the
    // outlets plugged by the panel's button, the gauges and the arrestor swapped for plugs, the top
    // tee's plug taken off, and the meter swapped for the spacer unless withMeter.
    void readyScenario(ScenarioUnit *unit, bool withMeter = false);
    // Nine clicks on Pump, stage 1 stepped through, Release clicked down to 6 bar and stage 2
    // stepped through.
    void runTheTest();
    // From stage 1: its rest stepped through, Release clicked until stage 2 starts, and stage 2
    // stepped through.
    void holdBothStages();
    // Scenario case 1: the scenario unit in the mode, the outlets plugged by the panel's button,
    // the gauges and the arrestor swapped for plugs, the top tee's plug taken off and the pump
    // attached on its side by clicks. The meter is still fitted, so a click on Pump is refused.
    void meterStillFitted(ScenarioUnit *unit);
    // Case 1, then the meter swapped for the spacer: every check ticked.
    void cleanScenario(ScenarioUnit *unit);
    // Scenario case 2 from cleanScenario(): nine strokes, five minutes' sag, one stroke to top it
    // up, then both stages held; passed.
    void passFromTheTop(const ScenarioUnit &unit);
    // Scenario case 3 from cleanScenario(): the joint below the reducer (or above it) a union with
    // flax under its nut, nine strokes, the needle below sagged 6 s later, both stages held; failed
    // on that joint, which is outlined.
    void failOnFlax(const ScenarioUnit &unit, bool below, double sagged);

    std::unique_ptr<MainWindow> window;
};

void TestPressureTesting::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPressureTesting::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
}

void TestPressureTesting::cleanup()
{
    window.reset();
}

void TestPressureTesting::readyScenario(ScenarioUnit *unit, bool withMeter)
{
    buildScenarioUnit(*window, unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(clickModeButton());
    QVERIFY(press(u"plugOutletsButton"_s));
    const std::array<std::pair<QString, QString>, 3> swaps{ {
            { unit->coldGauge, u"plug-1-4"_s },
            { unit->arrestor, u"plug-1-2"_s },
            { unit->hotGauge, u"plug-1-4"_s },
    } };
    for (const auto &[id, plug] : swaps) {
        const QString host = project.spot(id).value_or(Spot{}).host;
        QVERIFY(editor->remove(id));
        QVERIFY(editor->place(plug, { .host = host }));
    }
    QVERIFY(editor->remove(unit->topPlug));
    if (!withMeter) {
        QVERIFY(editor->remove(unit->meter));
        QVERIFY(editor->place(u"meter-spacer"_s, { .line = Line::Cold, .index = 3 }));
    }
    QVERIFY(simulation.attachPump({ unit->topTee, u"side"_s }));
    const TestChecks checks = simulation.testChecks();
    QCOMPARE(checks.meters.isEmpty(), !withMeter);
    QVERIFY(checks.fitted.isEmpty());
    QVERIFY(checks.open.isEmpty());
    QVERIFY(checks.openLines.isEmpty());
    QVERIFY(checks.plugged);
}

void TestPressureTesting::runTheTest()
{
    Simulation &simulation = window->simulation();
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    simulation.step(HoldSeconds);
    QCOMPARE(simulation.testStage(), TestStage::Lowering);
    for (int click = 0; click < 9 && simulation.needle() > WorkingPressure; ++click)
        QVERIFY(press(u"releaseButton"_s));
    QCOMPARE(simulation.testStage(), TestStage::Working);
    simulation.step(HoldSeconds);
    QCOMPARE(simulation.testStage(), TestStage::Done);
}

void TestPressureTesting::holdBothStages()
{
    Simulation &simulation = window->simulation();
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    simulation.step(simulation.stageTimeLeft());
    QVERIFY(simulation.testStage() != TestStage::Holding);
    for (int click = 0; click < 10 && simulation.testStage() == TestStage::Lowering; ++click)
        QVERIFY(press(u"releaseButton"_s));
    QCOMPARE(simulation.testStage(), TestStage::Working);
    simulation.step(HoldSeconds);
    QCOMPARE(simulation.testStage(), TestStage::Done);
}

void TestPressureTesting::meterStillFitted(ScenarioUnit *unit)
{
    buildScenarioUnit(*window, unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(clickModeButton());
    QVERIFY(press(u"plugOutletsButton"_s));
    const std::array<std::pair<QString, QString>, 3> swaps{ {
            { unit->coldGauge, u"plug-1-4"_s },
            { unit->hotGauge, u"plug-1-4"_s },
            { unit->arrestor, u"plug-1-2"_s },
    } };
    for (const auto &[id, plug] : swaps) {
        const QString host = project.spot(id).value_or(Spot{}).host;
        QVERIFY(editor->remove(id));
        QVERIFY(editor->place(plug, { .host = host }));
    }
    QVERIFY(editor->remove(unit->topPlug));
    QVERIFY(press(u"attachPumpButton"_s));
    const PortRef side{ unit->topTee, u"side"_s };
    clickAt(*window, project.portPosition(side.id, side.port));
    QCOMPARE(window->simulation().pump(), std::optional<PortRef>(side));

    QVERIFY(!ticked(u"meterCheck"_s));
    QVERIFY(ticked(u"portsCheck"_s));
    QVERIFY(ticked(u"inletsCheck"_s));
    QVERIFY(ticked(u"outletsCheck"_s));
    QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(message(), u"Not ready for the test: swap the meter for the spacer"_s);
    QCOMPARE(labelText(u"needleLabel"_s), u"0.0 bar"_s);
}

void TestPressureTesting::cleanScenario(ScenarioUnit *unit)
{
    meterStillFitted(unit);
    if (QTest::currentTestFailed())
        return;
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor->remove(unit->meter));
    QVERIFY(editor->place(u"meter-spacer"_s, { .line = Line::Cold, .index = 3 }));
    for (const QString &check :
         { u"meterCheck"_s, u"portsCheck"_s, u"inletsCheck"_s, u"outletsCheck"_s })
        QVERIFY2(ticked(check), qPrintable(check));
}

void TestPressureTesting::passFromTheTop(const ScenarioUnit &unit)
{
    const Project &project = window->project();
    Simulation &simulation = window->simulation();
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(labelText(u"needleLabel"_s), u"9.0 bar"_s);
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    QCOMPARE(labelText(u"stageLabel"_s), u"Stage 1 of 2: hold at 9.0 bar"_s);
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"scenario-2-stage-1"_s));

    // The pipes sit behind the reducer at its 3.0 bar, so they stretch toward 0.3 needle bars:
    // 9 − 0.3 · (1 − e^−2.5) after five minutes. One stroke tops it up by 1 bar.
    simulation.step(300);
    QVERIFY2(std::abs(simulation.needle() - 8.72) < 0.01, qPrintable(labelText(u"needleLabel"_s)));
    QVERIFY(press(u"pumpButton"_s));
    QVERIFY2(std::abs(simulation.needle() - 9.72) < 0.01, qPrintable(labelText(u"needleLabel"_s)));
    holdBothStages();
    if (QTest::currentTestFailed())
        return;

    const QString result = labelText(u"resultLabel"_s);
    const QStringList lines = result.split(u'\n');
    const QString cv = project.designation(unit.checkValve);
    const QString prv = project.designation(unit.coldReducer);
    QCOMPARE(lines.first(), u"Passed"_s);
    QVERIFY2(lines.contains(u"  above %1: 9.7 bar"_s.arg(cv)), qPrintable(result));
    QVERIFY2(lines.contains(u"  %1 to %2: 9.7 bar"_s.arg(cv, prv)), qPrintable(result));
    QVERIFY2(lines.contains(u"  below %1: 3.0 bar"_s.arg(prv)), qPrintable(result));
    QCOMPARE(lines.last(), u"Hot line: untested"_s);
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"scenario-2-passed"_s));
}

void TestPressureTesting::failOnFlax(const ScenarioUnit &unit, bool below, double sagged)
{
    const Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    const QString key = below ? unit.coldReducer + u'|' + unit.coldTee
                              : unit.checkValve + u'|' + unit.coldReducer;
    QVERIFY(editor->setJointWay(key, FittingWay::Union));
    const Joint joint = project.joint(key).value_or(Joint{});
    QVERIFY(joint.fits);
    QCOMPARE(joint.way, FittingWay::Union);
    const auto nut = std::ranges::find(joint.seals, SealKind::Nut, &Seal::kind);
    QVERIFY(nut != joint.seals.end());
    QVERIFY(editor->setSealing(key, static_cast<int>(nut - joint.seals.begin()), u"flax-paste"_s));

    // The seep lets water out from the first stroke: at the needle above the reducer, and at the
    // reducer's 3.0 bar below it, which the reducer opens again to feed.
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    simulation.step(6);
    QVERIFY2(simulation.needle() < sagged, qPrintable(labelText(u"needleLabel"_s)));
    holdBothStages();
    if (QTest::currentTestFailed())
        return;

    const QList<Leak> leaks = simulation.testResult().leaks;
    QCOMPARE(leaks.size(), 1);
    QCOMPARE(leaks.first().key, u"joint:"_s + key);
    const QString leak = leakText(project, simulation, leaks.first());
    QCOMPARE(leak,
             u"Joint %1 – %2 leaks: winding on a union nut"_s.arg(project.designation(joint.a),
                                                                  project.designation(joint.b)));
    const QString result = labelText(u"resultLabel"_s);
    const QStringList lines = result.split(u'\n');
    QCOMPARE(lines.first(), u"Failed"_s);
    QVERIFY2(lines.contains(u"  "_s + leak), qPrintable(result));
    const auto *item = static_cast<const JointItem *>(sceneItem(canvasOf(*window)->scene(), key));
    QVERIFY(item);
    QVERIFY(item->isFlagged());
}

void TestPressureTesting::editsAreRefusedUnderPressure()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hint(&editor, &Editor::hint);
    readyUnit(project, simulation);
    QVERIFY(strokes(simulation, 9));

    const qsizetype parts = project.partIds().size();
    QVERIFY(!editor.place(u"tee"_s, { .line = Line::Hot, .index = 0 }));
    QCOMPARE(hint.last().first().toString(), Under);
    QCOMPARE(project.partIds().size(), parts);

    QVERIFY(!editor.undo());
    QCOMPARE(hint.last().first().toString(), Under);
    QVERIFY(!editor.allowed({ .kind = UserAction::Kind::DetachPump }));
    QCOMPARE(hint.last().first().toString(), Under);

    QVERIFY(releaseAll(simulation));
    QVERIFY(editor.place(u"tee"_s, { .line = Line::Hot, .index = 0 }));
    QCOMPARE(project.partIds().size(), parts + 1);
}

void TestPressureTesting::strokeRefusedUntilReady()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hint(&editor, &Editor::hint);
    const Unit unit = readyUnit(project, simulation, true);

    QVERIFY(!editor.allowed({ .kind = UserAction::Kind::Stroke }));
    QCOMPARE(hint.last().first().toString(),
             u"Not ready for the test: swap the meter for the spacer"_s);
    simulation.setOpen(unit.bv, 0, true);
    QVERIFY(!editor.allowed({ .kind = UserAction::Kind::Stroke }));
    QCOMPARE(hint.last().first().toString(),
             u"Not ready for the test: swap the meter for the spacer; close the inlet valves"_s);
}

void TestPressureTesting::inletsAndBareOutletsLockUnderPressure()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hint(&editor, &Editor::hint);
    const Unit unit = readyUnit(project, simulation);
    QVERIFY(strokes(simulation, 9));

    const UserAction openInlet{ .kind = UserAction::Kind::SetValve, .id = unit.bv, .on = true };
    const UserAction openBare{
        .kind = UserAction::Kind::SetValve, .id = unit.m1, .valveOutlet = 2, .on = true
    };
    const UserAction openPiped{
        .kind = UserAction::Kind::SetValve, .id = unit.m1, .valveOutlet = 1, .on = true
    };
    const UserAction shutInlet{ .kind = UserAction::Kind::SetValve, .id = unit.bv };
    QVERIFY(!editor.allowed(openInlet));
    QCOMPARE(hint.last().first().toString(), Under);
    QVERIFY(!editor.allowed(openBare));
    QCOMPARE(hint.last().first().toString(), Under);
    QVERIFY(editor.allowed(openPiped));
    QVERIFY(editor.allowed(shutInlet));

    QVERIFY(releaseAll(simulation));
    QVERIFY(editor.allowed(openInlet));
    QVERIFY(editor.allowed(openBare));
    QVERIFY(editor.allowed(openPiped));
    QVERIFY(editor.allowed(shutInlet));
}

// Ruling R13: a valve lower in the line whose out is free locks too.
void TestPressureTesting::aLowerValveWithAFreeOutLocksUnderPressure()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hint(&editor, &Editor::hint);
    add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString tee = add(project, u"tee"_s, Line::Cold, 1);
    const QString lower = add(project, u"ball-valve"_s, Line::Cold, 2);
    QVERIFY(simulation.setTestMode(true));
    QVERIFY(simulation.attachPump({ tee, u"side"_s }));
    QVERIFY(strokes(simulation, 9));
    QVERIFY(simulation.needle() > 0);

    const UserAction openLower{ .kind = UserAction::Kind::SetValve, .id = lower, .on = true };
    QVERIFY(!editor.allowed(openLower));
    QCOMPARE(hint.last().first().toString(), Under);
    QVERIFY(releaseAll(simulation));
    QVERIFY(editor.allowed(openLower));
}

void TestPressureTesting::resetOpeningTheInletIsRefusedUnderPressure()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hint(&editor, &Editor::hint);
    add(project, u"motorized-valve"_s, Line::Cold, 0);
    const QString tee = add(project, u"tee"_s, Line::Cold, 1);
    const QString controller = addAt(project, u"leak-controller"_s, {});
    addAt(project, u"floor-sensor"_s, { .x = project.partRect(tee).center().x() - 35 });

    // The tee's free ports pour until the sensor is wet and the drive shuts the valve.
    for (int second = 0; second < 30 && simulation.alarmState() != AlarmState::Shut; ++second)
        simulation.step(1);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(simulation.mop(-1e6, 1e6));

    QVERIFY(simulation.setTestMode(true));
    addAt(project, u"plug-1-2"_s, { .host = tee });
    QVERIFY(simulation.attachPump({ tee, u"out"_s }));
    QVERIFY(strokes(simulation, 9));
    QVERIFY(!editor.allowed({ .kind = UserAction::Kind::ResetController, .id = controller }));
    QCOMPARE(hint.last().first().toString(), Under);
}

// The cold inlet has shut while the hot line's slower valve still drives: a reset would open it.
void TestPressureTesting::resetDuringTheDriveOpeningTheInletIsRefusedUnderPressure()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hint(&editor, &Editor::hint);
    const QString inlet = add(project, u"motorized-valve"_s, Line::Cold, 0);
    const QString tee = add(project, u"tee"_s, Line::Cold, 1);
    const QString slow = add(project, u"motorized-valve"_s, Line::Hot, 0);
    QVERIFY(project.setValue(inlet, EngineeringValue::DriveTime, 5));
    QVERIFY(project.setValue(slow, EngineeringValue::DriveTime, 120));
    const QString controller = addAt(project, u"leak-controller"_s, {});
    addAt(project, u"floor-sensor"_s, { .x = project.partRect(tee).center().x() - 35 });

    // The tee's free ports pour until the sensor is wet and the drive shuts the inlet.
    for (int second = 0; second < 30 && simulation.isOpen(inlet); ++second)
        simulation.step(1);
    QVERIFY(!simulation.isOpen(inlet));
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(simulation.mop(-1e6, 1e6));

    QVERIFY(simulation.setTestMode(true));
    addAt(project, u"plug-1-2"_s, { .host = tee });
    QVERIFY(simulation.attachPump({ tee, u"out"_s }));
    QVERIFY(strokes(simulation, 9));
    const UserAction reset{ .kind = UserAction::Kind::ResetController, .id = controller };
    QVERIFY(!editor.allowed(reset));
    QCOMPARE(hint.last().first().toString(), Under);
    QVERIFY(releaseAll(simulation));
    QVERIFY(editor.allowed(reset));
}

void TestPressureTesting::disconnectedFixtureClickShowsTheHint()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    QSignalSpy hint(&editor, &Editor::hint);
    const Unit unit = readyUnit(project, simulation);

    QVERIFY(simulation.isPlugged());
    QVERIFY(!editor.allowed(
            { .kind = UserAction::Kind::SwitchFixture, .id = unit.wm, .on = true }));
    QCOMPARE(hint.last().first().toString(),
             u"Washing machine is disconnected for the pressure test"_s);
}

void TestPressureTesting::undoNeverUndoesAStroke()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    readyUnit(project, simulation);
    const QString pipe = project.pipes().first().id;
    const double length = project.pipes().first().length;
    QVERIFY(editor.setPipeLength(pipe, length + 2));
    const int count = stack.count();
    QVERIFY(strokes(simulation, 9));
    QVERIFY(releaseAll(simulation));
    QCOMPARE(stack.count(), count);

    QVERIFY(simulation.stroke());
    QVERIFY(!editor.undo());
    QVERIFY(releaseAll(simulation));
    QVERIFY(editor.undo());
    QCOMPARE(project.pipe(pipe)->length, length);
    QCOMPARE(simulation.testStage(), TestStage::None);
}

void TestPressureTesting::resultTextsNameTheSectionsAndPipes()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    readyUnit(project, simulation);
    const QString cv = project.lineParts(Line::Cold)[4].id;
    const QString prv = project.lineParts(Line::Cold)[5].id;
    QCOMPARE(project.part(cv)->type, u"check-valve"_s);
    QCOMPARE(project.part(prv)->type, u"reducer"_s);
    QCOMPARE(sectionName(project, { QString(), cv, 0 }, Line::Cold),
             u"above "_s + project.designation(cv));
    QCOMPARE(sectionName(project, { cv, prv, 0 }, Line::Cold),
             u"%1 to %2"_s.arg(project.designation(cv), project.designation(prv)));
    QCOMPARE(sectionName(project, { prv, QString(), 0 }, Line::Cold),
             u"below "_s + project.designation(prv));
    QCOMPARE(sectionName(project, {}, Line::Cold), u"the cold line"_s);
    QCOMPARE(sectionName(project, {}, Line::Hot), u"the hot line"_s);
    QCOMPARE(testPipeName(project, project.pipes().first().id), u"pipe to Washing machine"_s);
    QCOMPARE(testDoneText(Line::Cold, true), u"Pressure test on the cold line: passed"_s);
    QCOMPARE(testDoneText(Line::Hot, false), u"Pressure test on the hot line: failed"_s);
}

// A plugged fixture's fault doesn't leak, so it isn't among leaks(); a result's leak is still
// named.
void TestPressureTesting::resultLeakIsNamedFromTheLeak()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const Unit unit = readyUnit(project, simulation);
    QVERIFY(simulation.setFault(unit.wm, FixtureFault::Drip));
    QVERIFY(simulation.leaks().isEmpty());
    Leak drip;
    drip.kind = LeakKind::Fault;
    drip.key = u"fault:"_s + unit.wm;
    drip.id = unit.wm;
    QCOMPARE(leakText(project, simulation, drip), u"Washing machine drips"_s);
}

// The parts the test would press above their rating are a warning before pumping: listed until
// the needle reaches the test pressure, not in the stages. No catalog part is rated below it, so
// the strainer here is rated at 8 bar.
void TestPressureTesting::ratedBelowShowsOnlyBeforeTheStages()
{
    Catalog catalog = embeddedCatalog();
    const auto strainerType = std::ranges::find(catalog.parts, u"y-strainer"_s, &PartType::id);
    QVERIFY(strainerType != catalog.parts.end());
    strainerType->ratedPressure = 8;
    Project project(catalog);
    Simulation simulation(project);
    QUndoStack stack;
    Editor editor(project, stack);
    editor.setSimulation(&simulation);
    PressureTestPanel panel(project, simulation, editor);
    panel.show();
    QVERIFY(QTest::qWaitForWindowExposed(&panel));
    readyUnit(project, simulation);
    const QString strainer = project.lineParts(Line::Cold)[2].id;
    QCOMPARE(project.part(strainer)->type, u"y-strainer"_s);
    const auto *label = panel.findChild<QLabel *>(u"ratedBelowLabel"_s);
    QVERIFY(label);

    QVERIFY(label->isVisible());
    QVERIFY2(label->text().endsWith(u": "_s + project.designation(strainer)),
             qPrintable(label->text()));
    QVERIFY(saveScreenshot(panel, u"f12"_s, u"rated-below"_s));
    QVERIFY(strokes(simulation, 8));
    QCOMPARE(simulation.testStage(), TestStage::Pumping);
    QVERIFY(label->isVisible());
    QVERIFY(simulation.stroke());
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    QVERIFY(!label->isVisible());
}

// A pipe of metal-plastic, rated 10 bar, pumped from the manifold to 11: the result lists it and
// its outline is red, its neighbours' not. Before the pumping, a pipe rated 8 is in the warning.
void TestPressureTesting::overpumpedPipeIsFlaggedAndListed()
{
    {
        Catalog catalog = embeddedCatalog();
        const auto system = std::ranges::find(catalog.pipes, u"mp-16"_s, &PipeType::id);
        QVERIFY(system != catalog.pipes.end());
        system->ratedPressure = 8;
        Project project(catalog);
        Simulation simulation(project);
        QUndoStack stack;
        Editor editor(project, stack);
        editor.setSimulation(&simulation);
        PressureTestPanel panel(project, simulation, editor);
        panel.show();
        QVERIFY(QTest::qWaitForWindowExposed(&panel));
        const Unit unit = buildUnit(project);
        Pipe pipe = project.pipes().first();
        pipe.system = u"mp-16"_s;
        QVERIFY(project.updatePipe(pipe));
        addAt(project, u"plug-1-2"_s, { .host = unit.t1 });
        simulation.setTestMode(true);
        simulation.plugOutlets();
        // Below the reducer, which holds the pressure from the top at 3 bar.
        simulation.attachPump({ unit.m1, u"outlet-2"_s });
        QVERIFY(simulation.setOpen(unit.m1, 2, true));
        QVERIFY(simulation.setOpen(unit.m1, 1, true));
        const auto *label = panel.findChild<QLabel *>(u"ratedBelowLabel"_s);
        QVERIFY(label);
        QVERIFY(label->isVisible());
        QVERIFY2(label->text().contains(u"pipe to Washing machine"_s), qPrintable(label->text()));
    }

    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const Unit unit = buildUnit(project);
    Pipe pipe = project.pipes().first();
    pipe.system = u"mp-16"_s;
    QVERIFY(project.updatePipe(pipe));
    addAt(project, u"plug-1-2"_s, { .host = unit.t1 }); // the pump is on the manifold
    const QString other = project.addFixture({ {}, u"kitchen-mixer"_s, 900 });
    const QString second = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 1 });
    project.addPipe({ {}, { second, u"outlet-1"_s }, { other, u"cold"_s }, u"ppr-20"_s, 8 });
    const QString otherPipe = project.pipes().last().id;
    simulation.setTestMode(true);
    simulation.plugOutlets();
    QVERIFY(simulation.attachPump({ unit.m1, u"outlet-2"_s }));
    QVERIFY(simulation.setOpen(unit.m1, 2, true));
    QVERIFY(simulation.setOpen(unit.m1, 1, true));
    QVERIFY(simulation.setOpen(second, 1, true));
    QVERIFY(strokes(simulation, 11));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    simulation.step(HoldSeconds);
    for (int click = 0; click < 12 && simulation.testStage() == TestStage::Lowering; ++click)
        QVERIFY(simulation.release());
    simulation.step(HoldSeconds);
    QCOMPARE(simulation.testStage(), TestStage::Done);
    QVERIFY(!simulation.testResult().passed());
    const QString text = labelText(u"resultLabel"_s);
    QVERIFY2(text.contains(u"Pipe to Washing machine, cold leaks: damaged at 11.0 bar, rated "
                           u"10.0 bar"_s),
             qPrintable(text));
    const auto *flagged
            = static_cast<const PipeItem *>(sceneItem(canvasOf(*window)->scene(), pipe.id));
    const auto *neighbour
            = static_cast<const PipeItem *>(sceneItem(canvasOf(*window)->scene(), otherPipe));
    QVERIFY(flagged && neighbour);
    QVERIFY(flagged->isFlagged());
    QVERIFY(!neighbour->isFlagged());
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"test-broken-pipe"_s));
}

void TestPressureTesting::toolbarHoldsTheModeButton()
{
    QVERIFY(pause(*window));
    auto *bar = named<QToolBar>(u"pressureTestToolBar"_s);
    auto *risers = named<QToolBar>(u"riserToolBar"_s);
    auto *mode = named<QAction>(u"pressureTestAction"_s);
    QVERIFY(bar && risers);
    QVERIFY(mode);
    QCOMPARE(bar->actions(), QList<QAction *>{ mode });
    QVERIFY(mode->isCheckable());
    QVERIFY(!mode->isChecked());
    QVERIFY(!mode->icon().isNull());
    QCOMPARE(mode->text(), u"Pressure test"_s);
    // The button shows its icon only, so that the row fits in Kazakh: its tooltip names it.
    QVERIFY2(mode->toolTip().startsWith(u"Pressure test\n"_s), qPrintable(mode->toolTip()));
    QVERIFY(!bar->isMovable());
    QCOMPARE(window->toolBarArea(bar), Qt::TopToolBarArea);
    QVERIFY(!window->toolBarBreak(bar));
    QCOMPARE(bar->y(), risers->y());
    QVERIFY(bar->x() > risers->x());
}

void TestPressureTesting::modeButtonShowsAndHidesThePanel()
{
    QVERIFY(pause(*window));
    auto *dock = named<QDockWidget>(u"pressureTestDock"_s);
    auto *properties = named<QDockWidget>(u"propertiesDock"_s);
    auto *panel = named<QWidget>(u"pressureTestPanel"_s);
    QVERIFY(dock && properties && panel);
    QCOMPARE(window->dockWidgetArea(dock), Qt::RightDockWidgetArea);
    QVERIFY(!dock->isVisible());
    QVERIFY(properties->isVisible());
    const QSize canvas = canvasOf(*window)->viewport()->size();

    QVERIFY(clickModeButton());
    QVERIFY(window->simulation().isTestMode());
    QVERIFY(named<QAction>(u"pressureTestAction"_s)->isChecked());
    QVERIFY(panel->isVisible());
    QVERIFY(window->tabifiedDockWidgets(dock).contains(properties));
    QCOMPARE(dock->windowTitle(), u"Pressure test"_s);
    QCOMPARE(labelText(u"testTitleLabel"_s), u"Pressure test"_s);
    QTest::qWait(100); // the docks lay out again on the event loop
    QCOMPARE(canvasOf(*window)->viewport()->size(), canvas);

    QVERIFY(clickModeButton());
    QVERIFY(!window->simulation().isTestMode());
    QVERIFY(!named<QAction>(u"pressureTestAction"_s)->isChecked());
    QVERIFY(!dock->isVisible());
    QVERIFY(properties->isVisible());
}

void TestPressureTesting::checksTickAsTheUnitChanges()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(*window, &unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    clickAt(*window, handleOf(*window, unit.bv));
    QVERIFY(simulation.isOpen(unit.bv));
    QVERIFY(clickModeButton());
    auto *meterCheck = named<QCheckBox>(u"meterCheck"_s);
    auto *inletsCheck = named<QCheckBox>(u"inletsCheck"_s);
    QVERIFY(meterCheck && inletsCheck);
    QVERIFY(!meterCheck->isChecked());
    QVERIFY(!inletsCheck->isChecked());
    QCOMPARE(labelText(u"meterCheckDetail"_s),
             u"Still fitted: "_s + project.designation(unit.meter));
    QCOMPARE(labelText(u"inletsCheckDetail"_s), u"The cold line is open to its riser"_s);
    // A user's click on a check goes through the window, and doesn't tick it.
    QTest::mouseClick(window->windowHandle(), Qt::LeftButton, {},
                      inletsCheck->mapTo(window.get(), inletsCheck->rect().center()));
    QVERIFY(!inletsCheck->isChecked());

    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor->remove(unit.meter));
    QVERIFY(editor->place(u"meter-spacer"_s, { .line = Line::Cold, .index = 3 }));
    clickAt(*window, handleOf(*window, unit.bv));
    QVERIFY(!simulation.isOpen(unit.bv));
    QVERIFY(meterCheck->isChecked());
    QVERIFY(inletsCheck->isChecked());
    QVERIFY(!named<QLabel>(u"meterCheckDetail"_s)->isVisible());
    QVERIFY(!named<QLabel>(u"inletsCheckDetail"_s)->isVisible());
    QVERIFY(!ticked(u"portsCheck"_s));
    QVERIFY(!ticked(u"outletsCheck"_s));
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"checks-half"_s));
}

void TestPressureTesting::plugTheOutletsButton()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(*window, &unit);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(clickModeButton());
    auto *check = named<QCheckBox>(u"outletsCheck"_s);
    QVERIFY(check);
    QVERIFY(!check->isChecked());
    QVERIFY(press(u"plugOutletsButton"_s));
    QVERIFY(window->simulation().isPlugged());
    QVERIFY(!named<QPushButton>(u"plugOutletsButton"_s)->isVisible());
    QVERIFY(check->isChecked());
}

void TestPressureTesting::checksFollowThePumpsLine()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(*window, &unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    QVERIFY(clickModeButton());
    QVERIFY(!ticked(u"meterCheck"_s)); // the cold meter
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor->remove(unit.hotPlug));
    QVERIFY(press(u"attachPumpButton"_s));
    const PortRef side{ unit.hotTee, u"side"_s };
    clickAt(*window, project.portPosition(side.id, side.port));
    QCOMPARE(window->simulation().pump(), std::optional<PortRef>(side));
    QVERIFY(project.part(unit.meter));
    QVERIFY(ticked(u"meterCheck"_s)); // the hot line has none
    QVERIFY(saveScreenshot(*window, u"checksFollowThePumpsLine"_s, u"hot"_s));
}

void TestPressureTesting::refusedStrokeShowsWhatIsLeft()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit, true);
    if (QTest::currentTestFailed())
        return;
    QCOMPARE(labelText(u"needleLabel"_s), u"0.0 bar"_s);
    QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(message(), u"Not ready for the test: swap the meter for the spacer"_s);
    QCOMPARE(window->simulation().needle(), 0.0);
    QCOMPARE(labelText(u"needleLabel"_s), u"0.0 bar"_s);
}

void TestPressureTesting::pumpingStartsStageOne()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    // No part in today's catalog is rated below 9 bar.
    auto *ratedBelow = named<QLabel>(u"ratedBelowLabel"_s);
    QVERIFY(ratedBelow);
    QVERIFY(!ratedBelow->isVisible());
    QVERIFY(!named<QPushButton>(u"attachPumpButton"_s)->isVisible());
    QCOMPARE(labelText(u"testTitleLabel"_s), u"Pressure test: cold line"_s);
    QCOMPARE(labelText(u"pumpLabel"_s), u"Pump on "_s + window->project().designation(unit.topTee));
    QCOMPARE(labelText(u"stageLabel"_s), u"Pump to 9.0 bar"_s);
    QVERIFY(!named<QLabel>(u"timeLeftLabel"_s)->isVisible());

    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(labelText(u"needleLabel"_s), u"9.0 bar"_s);
    QCOMPARE(labelText(u"stageLabel"_s), u"Stage 1 of 2: hold at 9.0 bar"_s);
    QCOMPARE(labelText(u"timeLeftLabel"_s), u"30:00 left"_s);
    QVERIFY(named<QLabel>(u"timeLeftLabel"_s)->isVisible());
    QVERIFY(!named<QLabel>(u"resultLabel"_s)->isVisible());
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"stage-1"_s));
}

// Under pressure a click on the inlet's handle, Undo and "Take off the pump" are refused with the
// hint; at 0 bar the inlet opens, which drops the test.
void TestPressureTesting::theWindowRefusesUnderPressure()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    Simulation &simulation = window->simulation();
    const QUndoStack &stack = window->undoStack();
    QSignalSpy hint(window->findChild<Editor *>(), &Editor::hint);
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(labelText(u"needleLabel"_s), u"9.0 bar"_s);
    QCOMPARE(simulation.testStage(), TestStage::Holding);

    clickAt(*window, handleOf(*window, unit.bv));
    QCOMPARE(hint.size(), 1);
    QCOMPARE(message(), Under);
    QVERIFY(!simulation.isOpen(unit.bv));
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"locked"_s));

    QVERIFY(stack.canUndo());
    const int index = stack.index();
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(hint.size(), 2);
    QCOMPARE(message(), Under);
    QCOMPARE(stack.index(), index);

    QVERIFY(press(u"detachPumpButton"_s));
    QCOMPARE(hint.size(), 3);
    QCOMPARE(message(), Under);
    QCOMPARE(simulation.pump(), std::optional<PortRef>(PortRef{ unit.topTee, u"side"_s }));
    QCOMPARE(simulation.testStage(), TestStage::Holding);

    for (int click = 0; click < 10 && simulation.holdsPressure(); ++click)
        QVERIFY(press(u"releaseButton"_s));
    QCOMPARE(labelText(u"needleLabel"_s), u"0.0 bar"_s);
    clickAt(*window, handleOf(*window, unit.bv));
    QCOMPARE(hint.size(), 3);
    QVERIFY(simulation.isOpen(unit.bv));
    QCOMPARE(simulation.testStage(), TestStage::None);
}

void TestPressureTesting::resultShowsAndHints()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    runTheTest();
    if (QTest::currentTestFailed())
        return;
    const Project &project = window->project();
    auto *result = named<QLabel>(u"resultLabel"_s);
    QVERIFY(result);
    QVERIFY(result->isVisible());
    const QStringList lines = result->text().split(u'\n');
    QVERIFY2(lines.contains(u"Passed"_s), qPrintable(result->text()));
    QVERIFY2(lines.contains(u"Sections"_s), qPrintable(result->text()));
    // Pumped at the top to 9.0 bar: the reducer holds its 3.0 bar below it.
    const QString cv = project.designation(unit.checkValve);
    const QString prv = project.designation(unit.coldReducer);
    QVERIFY2(lines.contains(u"  above %1: 9.0 bar"_s.arg(cv)), qPrintable(result->text()));
    QVERIFY2(lines.contains(u"  %1 to %2: 9.0 bar"_s.arg(cv, prv)), qPrintable(result->text()));
    QVERIFY2(lines.contains(u"  below %1: 3.0 bar"_s.arg(prv)), qPrintable(result->text()));
    QCOMPARE(lines.last(), u"Hot line: untested"_s);
    QVERIFY(!named<QLabel>(u"stageLabel"_s)->isVisible());
    QVERIFY(!named<QLabel>(u"timeLeftLabel"_s)->isVisible());
    QCOMPARE(message(), u"Pressure test on the cold line: passed"_s);
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"panel-result"_s));
}

// Review Focus 3: leaving the mode in stage 1 drops the test and leaves the unit as it was.
void TestPressureTesting::leavingTheModeMidTestDropsIt()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    const QStringList parts = project.partIds();

    QVERIFY(clickModeButton());
    QVERIFY(!simulation.isTestMode());
    QVERIFY(!simulation.pump());
    QVERIFY(!simulation.isPlugged());
    QCOMPARE(simulation.needle(), 0.0);
    QCOMPARE(simulation.testStage(), TestStage::None);
    QVERIFY(!named<QDockWidget>(u"pressureTestDock"_s)->isVisible());
    QCOMPARE(project.partIds(), parts);
    QCOMPARE(project.lineParts(Line::Cold)[3].type, u"meter-spacer"_s);
    QVERIFY(!simulation.isOpen(unit.bv));
    QVERIFY(!simulation.isOpen(unit.hotValve));
    QVERIFY(!simulation.isOn(unit.mixer));
    QVERIFY(!simulation.isOn(unit.machine));
}

// Review Focus 2: the result and the mode's button follow a language switch at once.
void TestPressureTesting::resultFollowsTheLanguage()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    runTheTest();
    if (QTest::currentTestFailed())
        return;
    QVERIFY(labelText(u"resultLabel"_s).contains(u"Passed"_s));
    chooseLanguage(u"ru"_s);
    QVERIFY2(labelText(u"resultLabel"_s).contains(u"Пройдена"_s),
             qPrintable(labelText(u"resultLabel"_s)));
    QCOMPARE(named<QAction>(u"pressureTestAction"_s)->text(), u"Опрессовка"_s);
    QTest::qWait(100); // the toolbars lay out the new texts on the event loop
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"panel-result-ru"_s));
}

void TestPressureTesting::newLeavesTheMode()
{
    QVERIFY(pause(*window));
    QVERIFY(clickModeButton());
    auto *dock = named<QDockWidget>(u"pressureTestDock"_s);
    QVERIFY(dock->isVisible());
    auto *fileMenu = named<QMenu>(u"fileMenu"_s);
    clickMenuBarItem(*window, fileMenu);
    clickMenuItem(fileMenu, named<QAction>(u"newAction"_s));
    QVERIFY(!window->simulation().isTestMode());
    QVERIFY(!named<QAction>(u"pressureTestAction"_s)->isChecked());
    QVERIFY(!dock->isVisible());
}

void TestPressureTesting::toolbarRowFitsEveryLanguage()
{
    QVERIFY(pause(*window));
    auto *bar = named<QToolBar>(u"pressureTestToolBar"_s);
    QVERIFY(bar);
    QVERIFY(named<QAction>(u"pressureTestAction"_s));
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s }) {
        chooseLanguage(code);
        QTest::qWait(100); // the toolbars lay out again on the event loop
        QVERIFY(saveScreenshot(*window, u"f12"_s, u"toolbar-"_s + code));
        QVERIFY2(bar->geometry().right() <= window->width(), qPrintable(code));
        for (const QToolBar *toolBar : window->findChildren<QToolBar *>()) {
            const auto *extension = toolBar->findChild<QToolButton *>(u"qt_toolbar_ext_button"_s);
            QVERIFY2(!extension || extension->isHidden(),
                     qPrintable(code + u" "_s + toolBar->objectName()));
        }
    }
}

void TestPressureTesting::attachPumpLightsThePorts()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    QGraphicsScene *scene = canvasOf(*window)->scene();
    const Unit unit = buildUnit(project);
    QVERIFY(clickModeButton());
    QVERIFY(press(u"plugOutletsButton"_s));
    QVERIFY(!simulation.pump());

    QVERIFY(press(u"attachPumpButton"_s));
    QStringList ports;
    for (const PortRef &port : simulation.pumpPorts())
        ports << u"pump-port:%1/%2"_s.arg(port.id, port.port);
    ports.sort();
    QVERIFY(!ports.isEmpty());
    QCOMPARE(litPorts(scene), ports);
    QCOMPARE(message(), u"Click a lit port to attach the pump"_s);
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"ports-lit"_s));

    const QPointF side = project.portPosition(unit.t1, u"side"_s);
    clickAt(*window, side);
    QCOMPARE(simulation.pump(), std::optional<PortRef>(PortRef{ unit.t1, u"side"_s }));
    QVERIFY(litPorts(scene).isEmpty());
    const auto *pump = static_cast<const PartItem *>(sceneItem(scene, u"pump"_s));
    const auto *hose = static_cast<const QGraphicsPathItem *>(sceneItem(scene, u"pump-hose"_s));
    QVERIFY(pump && hose);
    const QRectF tee = sceneItem(scene, unit.t1)->sceneBoundingRect();
    QVERIFY(!pump->sceneBoundingRect().intersects(tee));
    // On the cold line's side away from the hot line, its hose from the port.
    QVERIFY(pump->sceneBoundingRect().right() < tee.left());
    QCOMPARE(hose->mapToScene(hose->path().elementAt(0)), side);
    QVERIFY(pump->readingItem());
    QCOMPARE(pump->readingItem()->text(), u"0.0 bar"_s);
}

void TestPressureTesting::escapeCancelsThePick()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    const Simulation &simulation = window->simulation();
    QGraphicsScene *scene = canvasOf(*window)->scene();
    buildUnit(project);
    QVERIFY(clickModeButton());
    QVERIFY(press(u"plugOutletsButton"_s));
    QVERIFY(press(u"attachPumpButton"_s));
    QVERIFY(!litPorts(scene).isEmpty());
    QTest::keyClick(window.get(), Qt::Key_Escape);
    QVERIFY(litPorts(scene).isEmpty());
    QVERIFY(!simulation.pump());
    QVERIFY(!sceneItem(scene, u"pump"_s));

    // A click elsewhere on the board cancels it too, as does leaving the mode.
    QVERIFY(press(u"attachPumpButton"_s));
    QVERIFY(!litPorts(scene).isEmpty());
    clickAt(*window, QPointF(400, 300));
    QVERIFY(litPorts(scene).isEmpty());
    QVERIFY(!simulation.pump());
    QVERIFY(press(u"attachPumpButton"_s));
    QVERIFY(!litPorts(scene).isEmpty());
    QVERIFY(clickModeButton());
    QVERIFY(!simulation.isTestMode());
    QVERIFY(litPorts(scene).isEmpty());
}

void TestPressureTesting::pickAsksTheGate()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    const Unit unit = buildUnit(project);
    QVERIFY(clickModeButton());
    QVERIFY(press(u"plugOutletsButton"_s));
    QVERIFY(press(u"attachPumpButton"_s));
    RefusingGate gate;
    window->setActionGate(&gate);
    clickAt(*window, project.portPosition(unit.t1, u"side"_s));
    window->setActionGate(nullptr);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked.first().kind, UserAction::Kind::AttachPump);
    QCOMPARE(gate.asked.first().outlet, (PortRef{ unit.t1, u"side"_s }));
    QCOMPARE(message(), u"Not now."_s);
    QVERIFY(!window->simulation().pump());
    QVERIFY(litPorts(canvasOf(*window)->scene()).isEmpty());
}

// The pick's instruction has no timeout, as the pipe tool's has none, and goes when the pick ends:
// on the pump attached, Esc, a click elsewhere and leaving the mode.
void TestPressureTesting::thePickInstructionLastsUntilThePickEnds()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    const Unit unit = buildUnit(project);
    QVERIFY(clickModeButton());
    QVERIFY(press(u"plugOutletsButton"_s));
    const QString instruction = u"Click a lit port to attach the pump"_s;

    QVERIFY(press(u"attachPumpButton"_s));
    QCOMPARE(message(), instruction);
    QVERIFY(!timeOutStatus(*window));
    QCOMPARE(message(), instruction);
    clickAt(*window, project.portPosition(unit.t1, u"side"_s));
    QVERIFY(window->simulation().pump());
    QCOMPARE(message(), u"Ready"_s);
    QVERIFY(press(u"detachPumpButton"_s));

    QVERIFY(press(u"attachPumpButton"_s));
    QCOMPARE(message(), instruction);
    QTest::keyClick(window.get(), Qt::Key_Escape);
    QCOMPARE(message(), u"Ready"_s);

    QVERIFY(press(u"attachPumpButton"_s));
    QCOMPARE(message(), instruction);
    clickAt(*window, QPointF(400, 300));
    QCOMPARE(message(), u"Ready"_s);

    QVERIFY(press(u"attachPumpButton"_s));
    QCOMPARE(message(), instruction);
    QVERIFY(clickModeButton());
    QCOMPARE(message(), u"Ready"_s);
}

void TestPressureTesting::pumpReadingFollowsTheNeedle()
{
    QVERIFY(pause(*window));
    readyUnit(window->project(), window->simulation());
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    const auto *pump
            = static_cast<const PartItem *>(sceneItem(canvasOf(*window)->scene(), u"pump"_s));
    QVERIFY(pump && pump->readingItem());
    QCOMPARE(pump->readingItem()->text(), u"9.0 bar"_s);
    QCOMPARE(pump->needle(), 9.0 / 60); // its own gauge reads to 60 bar
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"pump-on-board"_s));
}

void TestPressureTesting::pluggedFixturesAreDimmedAndPipesCapped()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    QGraphicsScene *scene = canvasOf(*window)->scene();
    const Unit unit = buildUnit(project);
    const QGraphicsItem *machine = sceneItem(scene, unit.wm);
    const auto *pipe = static_cast<const PipeItem *>(sceneItem(scene, project.pipes().first().id));
    QVERIFY(machine && pipe);
    QVERIFY(clickModeButton());
    QCOMPARE(machine->opacity(), 1.0);
    QVERIFY(!pipe->isCapped());

    QVERIFY(press(u"plugOutletsButton"_s));
    QVERIFY(machine->opacity() < 1);
    QVERIFY(pipe->isCapped());

    QVERIFY(clickModeButton());
    QVERIFY(!window->simulation().isTestMode());
    QCOMPARE(machine->opacity(), 1.0);
    QVERIFY(!pipe->isCapped());
}

void TestPressureTesting::disconnectedFixtureClickShowsTheHintOnTheBoard()
{
    QVERIFY(pause(*window));
    const Unit unit = readyUnit(window->project(), window->simulation());
    const auto *machine
            = static_cast<const PartItem *>(sceneItem(canvasOf(*window)->scene(), unit.wm));
    QVERIFY(machine);
    clickAt(*window, machine->mapToScene(machine->buttonTarget().center()));
    QCOMPARE(message(), u"Washing machine is disconnected for the pressure test"_s);
    QVERIFY(!window->simulation().isOn(unit.wm));
}

void TestPressureTesting::failedLeaksAreOutlined()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    const Unit unit = readyUnit(project, simulation);
    // A gasket on each thread of the joint below the reducer: it seeps (F09).
    const QString key = unit.t2 + u'|' + unit.m1;
    const Joint joint = project.joint(key).value_or(Joint{});
    QVERIFY(joint.fits);
    QList<int> changed;
    for (int seal = 0; seal < joint.seals.size(); ++seal) {
        if (joint.seals[seal].sealing == u"gasket"_s)
            continue;
        QVERIFY(editor->setSealing(key, seal, u"gasket"_s));
        changed << seal;
    }
    QVERIFY(!changed.isEmpty());
    const auto *item = static_cast<const JointItem *>(sceneItem(canvasOf(*window)->scene(), key));
    QVERIFY(item);

    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    QVERIFY(!item->isFlagged()); // not before the result is in
    // The seep lets the needle down to 0 in stage 1, so stage 2 starts as stage 1 ends.
    simulation.step(HoldSeconds);
    QCOMPARE(simulation.testStage(), TestStage::Working);
    QVERIFY(!item->isFlagged());
    simulation.step(HoldSeconds);
    QCOMPARE(simulation.testStage(), TestStage::Done);
    QVERIFY(!simulation.testResult().passed());
    QVERIFY(item->isFlagged());
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"failed"_s));

    QCOMPARE(simulation.needle(), 0.0);
    for (const int seal : std::as_const(changed))
        QVERIFY(editor->setSealing(key, seal, joint.seals[seal].sealing));
    QVERIFY(!item->isFlagged());
}

// Ruling R10: the pump steps further out along its side until it overlaps nothing.
void TestPressureTesting::pumpOverlapsNothingOnTheBoard()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    const Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    const QGraphicsScene *scene = canvasOf(*window)->scene();
    QVERIFY(press(u"detachPumpButton"_s));
    QVERIFY(editor->remove(unit.hotPlug));
    // The hot tee stands just above the hot manifold.
    const PortRef hotSide{ unit.hotTee, u"side"_s };
    QVERIFY(press(u"attachPumpButton"_s));
    clickAt(*window, project.portPosition(hotSide.id, hotSide.port));
    QCOMPARE(simulation.pump(), std::optional<PortRef>(hotSide));
    QVERIFY2(underThePump(scene).isEmpty(), qPrintable(underThePump(scene).join(u", "_s)));
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"pump-hot"_s));

    // The free cold outlet is beside the line's drop into the manifold.
    const PortRef outlet{ unit.coldSection, u"outlet-3"_s };
    QVERIFY(press(u"detachPumpButton"_s));
    QVERIFY(press(u"attachPumpButton"_s));
    clickAt(*window, project.portPosition(outlet.id, outlet.port));
    QCOMPARE(simulation.pump(), std::optional<PortRef>(outlet));
    QVERIFY2(underThePump(scene).isEmpty(), qPrintable(underThePump(scene).join(u", "_s)));
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"pump-cold-outlet"_s));
}

void TestPressureTesting::theHoseTouchesNoPortButItsOwn()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    readyScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    const Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    QGraphicsScene *scene = canvasOf(*window)->scene();
    QVERIFY(press(u"detachPumpButton"_s));
    QVERIFY(editor->remove(unit.hotPlug));
    // A sideways port on each line, and a free outlet facing down beside two piped ones.
    for (const PortRef &own :
         { PortRef{ unit.topTee, u"side"_s }, PortRef{ unit.hotTee, u"side"_s },
           PortRef{ unit.coldSection, u"outlet-3"_s } }) {
        QVERIFY(press(u"attachPumpButton"_s));
        const qreal reach = litRingRadius(scene);
        QVERIFY(reach > 0);
        clickAt(*window, project.portPosition(own.id, own.port));
        QCOMPARE(simulation.pump(), std::optional<PortRef>(own));
        const QGraphicsItem *hose = sceneItem(scene, u"pump-hose"_s);
        QVERIFY(hose);
        const QPainterPath shape = hose->mapToScene(hose->shape());
        QStringList touched;
        for (const auto &[port, at] : boardPorts(project)) {
            QPainterPath ring;
            ring.addEllipse(at, reach, reach);
            if (port != own && shape.intersects(ring))
                touched << port.id + u'/' + port.port;
        }
        QVERIFY2(touched.isEmpty(),
                 qPrintable(own.id + u'/' + own.port + u" touches "_s + touched.join(u", "_s)));
        QVERIFY(press(u"detachPumpButton"_s));
    }
}

// The design's scenario 1: starting with the meter still fitted is refused with a hint.
void TestPressureTesting::scenarioMeterStillFittedIsRefused()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    meterStillFitted(&unit);
    if (QTest::currentTestFailed())
        return;
    QCOMPARE(window->simulation().needle(), 0.0);
    QCOMPARE(window->simulation().testStage(), TestStage::None);
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"scenario-1-refused"_s));
}

// The design's scenario 2: a clean unit pumped from the top holds after a top-up and reports the
// part below the reducer at its set point; the panel also in Russian and Kazakh.
void TestPressureTesting::scenarioCleanUnitFromTheTopPasses()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    cleanScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    passFromTheTop(unit);
    if (QTest::currentTestFailed())
        return;
    const std::array<std::pair<QString, QString>, 2> languages{ {
            { u"ru"_s, u"Пройдена"_s },
            { u"kk"_s, u"Өтті"_s },
    } };
    for (const auto &[code, passed] : languages) {
        chooseLanguage(code);
        QTest::qWait(100); // the docks lay out the new texts on the event loop
        QCOMPARE(labelText(u"resultLabel"_s).split(u'\n').first(), passed);
        QVERIFY(saveScreenshot(*window, u"f12"_s, u"scenario-2-passed-"_s + code));
    }
}

void TestPressureTesting::scenarioFlaxOnAUnionFails_data()
{
    QTest::addColumn<bool>("below");    // the reducer | tee joint, else check valve | reducer
    QTest::addColumn<double>("sagged"); // bar the needle is below 6 s after the ninth stroke
    QTest::newRow("above") << false << 8.7;
    QTest::newRow("below") << true << 8.85;
}

// The design's scenario 3: flax on a union joint fails the test, and that joint is shown, both
// above and below the reducer.
void TestPressureTesting::scenarioFlaxOnAUnionFails()
{
    QFETCH(bool, below);
    QFETCH(double, sagged);
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    cleanScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    failOnFlax(unit, below, sagged);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(saveScreenshot(*window, u"f12"_s,
                           u"scenario-3-failed-"_s + QLatin1StringView(QTest::currentDataTag())));
}

// The design's scenario 4: pumped from a manifold outlet, the parts above the check valve are
// reported as untested.
void TestPressureTesting::scenarioFromAManifoldOutletLeavesTheTopUntested()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    cleanScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    passFromTheTop(unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    for (int click = 0; click < 10 && simulation.holdsPressure(); ++click)
        QVERIFY(press(u"releaseButton"_s));
    QCOMPARE(simulation.needle(), 0.0);
    QVERIFY(press(u"detachPumpButton"_s));
    QVERIFY(!simulation.pump());

    // The top tee plugged again, the pump on the free cold outlet, then its valve opened.
    QVERIFY(editor->place(u"plug-1-2"_s, { .host = unit.topTee }));
    const QString plug = project.sidePart(unit.topTee)->id;
    const PortRef outlet{ unit.coldSection, u"outlet-3"_s };
    QVERIFY(press(u"attachPumpButton"_s));
    clickAt(*window, project.portPosition(outlet.id, outlet.port));
    QCOMPARE(simulation.pump(), std::optional<PortRef>(outlet));
    clickAt(*window, handleOf(*window, unit.coldSection, 3));
    QVERIFY(simulation.isOpen(unit.coldSection, 3));

    // The pipes, at the needle here, sag it toward 9 / 1.1 bar: about 8.23 after five minutes,
    // 9.23 after the top-up. The reducer passes the pump's water up until its outlet reaches 3.0
    // bar, and the check valve none.
    for (int stroke = 0; stroke < 9; ++stroke)
        QVERIFY(press(u"pumpButton"_s));
    simulation.step(300);
    QVERIFY(press(u"pumpButton"_s));
    holdBothStages();
    if (QTest::currentTestFailed())
        return;
    const QString result = labelText(u"resultLabel"_s);
    const QStringList lines = result.split(u'\n');
    const QString cv = project.designation(unit.checkValve);
    const QString prv = project.designation(unit.coldReducer);
    QCOMPARE(lines.first(), u"Passed"_s);
    QVERIFY2(lines.contains(u"  below %1: 9.2 bar"_s.arg(prv)), qPrintable(result));
    QVERIFY2(lines.contains(u"  %1 to %2: 3.0 bar"_s.arg(cv, prv)), qPrintable(result));
    QVERIFY2(lines.contains(u"  above %1: untested"_s.arg(cv)), qPrintable(result));

    const QString spacer = project.lineParts(Line::Cold)[3].id;
    QCOMPARE(project.part(spacer)->type, u"meter-spacer"_s);
    const QStringList above{ unit.bv, unit.topTee, plug, unit.strainer, spacer };
    QStringList untested;
    for (const QString &id : project.partIds()) {
        if (above.contains(id))
            untested << id;
    }
    QCOMPARE(untested.size(), above.size());
    QCOMPARE(simulation.testResult().untestedParts, untested);
    QStringList names;
    for (const QString &id : std::as_const(untested))
        names << project.designation(id);
    QVERIFY2(lines.contains(u"Untested: "_s + names.join(u", "_s)), qPrintable(result));
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"scenario-4-untested"_s));
}

// The design's scenario 5: fixing the joint and testing again passes.
void TestPressureTesting::scenarioFixingTheJointPasses()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    cleanScenario(&unit);
    if (QTest::currentTestFailed())
        return;
    failOnFlax(unit, true, 8.85);
    if (QTest::currentTestFailed())
        return;
    const Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    for (int click = 0; click < 10 && simulation.holdsPressure(); ++click)
        QVERIFY(press(u"releaseButton"_s));
    QCOMPARE(simulation.needle(), 0.0);

    // The nut's seal back to its default: a design change at 0 bar, which drops the result.
    const QString key = unit.coldReducer + u'|' + unit.coldTee;
    const QList<Seal> seals = project.joint(key).value_or(Joint{}).seals;
    const auto nut = std::ranges::find(seals, SealKind::Nut, &Seal::kind);
    QVERIFY(nut != seals.end());
    QVERIFY(editor->setSealing(key, static_cast<int>(nut - seals.begin()),
                               defaultSealing(SealKind::Nut)));
    QCOMPARE(simulation.testStage(), TestStage::None);
    const auto *item = static_cast<const JointItem *>(sceneItem(canvasOf(*window)->scene(), key));
    QVERIFY(item);
    QVERIFY(!item->isFlagged());

    runTheTest();
    if (QTest::currentTestFailed())
        return;
    QVERIFY(simulation.testResult().passed());
    QCOMPARE(labelText(u"resultLabel"_s).split(u'\n').first(), u"Passed"_s);
    QVERIFY(saveScreenshot(*window, u"f12"_s, u"scenario-5-passed"_s));
}

QTEST_MAIN(TestPressureTesting)
#include "tst_pressuretesting.moc"
