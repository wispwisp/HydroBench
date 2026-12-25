// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/eventlog.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/readings.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QStatusBar>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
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

// Within 1e-3 of the hand value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-3, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

double spike(double flow, double innerMm) // bar: rho * a * v, v the flow over the bore's area
{
    const double area = std::numbers::pi * (innerMm / 2000) * (innerMm / 2000);
    return 1000 * 480 * (flow / 60000) / area / 100000;
}

// What the item shows beside or under it; "" when nothing is shown.
QString readingOf(const PartItem *item)
{
    const TextItem *reading = item->readingItem();
    return reading && reading->isVisible() ? reading->text() : QString();
}

QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// A cold line: ball valve, reducer with a gauge-6, a tee with the given part on it, a manifold-2
// and a cap; a washing machine piped from outlet 1 with 3 m of mp-16. Everything is open.
struct MachineLine
{
    QString tee, gauge, protector, section, machine, pipe;
};

// The design's scenario unit, by id.
struct ScenarioUnit
{
    QString coldValve, strainer, meter, checkValve, coldReducer, coldGauge, coldTee, arrestor,
            coldSection, hotValve, hotReducer, hotTee, hotGauge, hotSection, mixer, machine,
            mixerCold, mixerHot, machinePipe;
};
} // namespace

class TestWaterEvents : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void riserToolBarHoldsTheReadoutAndButtons();
    void nightPressureButtonRaisesBothRisers();
    void pressureDropButtonLowersTheColdRiser();
    void newTurnsTheEventsOff();
    void readoutFollowsTheLanguage();
    void riserEventsAskTheGate();
    void toolbarRowFitsEveryLanguage();
    void backflowIsNamed();
    void switchingOffKnocksWithAHint();
    void theArrestorIsNamed();
    void theGaugeJumpsToThePeakForASecond();
    void knockWhilePaused();
    void aNewUnitShowsNoEarlierPeak();
    void aMixerNamesBothLines();
    void noWaterNoHint();
    void theDamageStaysNamedAfterTheHint();
    void knockTextIsTranslated();
    void strainerMenuCleansIt();
    void meterMenuHasNoClean();
    void cleanAsksTheGate();
    void cleanWithTheWaterOnIsRefused();
    void selfCleaningStrainerMenuFlushes();
    void cloggedIsNamed();
    void aStrainerAboveTheClogTakesTheLongTextAway();
    void dirtSurvivesDeleteAndUndo();
    void scenarioNightPressureWithTheReducer();
    void scenarioPressureDropAndTheCheckValve();
    void scenarioNightPressureWithoutTheReducer();
    void scenarioWaterHammerAndTheArrestor();
    void scenarioStrainerClogsAndIsCleaned();
    void scenarioInRussianAndKazakh();

private:
    [[nodiscard]] QToolBar *bar() const { return window->findChild<QToolBar *>(u"riserToolBar"_s); }
    [[nodiscard]] QAction *action(const QString &name) const
    {
        return window->findChild<QAction *>(name);
    }
    void clickAction(const QString &name)
    {
        QTest::mouseClick(bar()->widgetForAction(action(name)), Qt::LeftButton);
    }
    [[nodiscard]] QString labelText(const QString &name) const
    {
        auto *label = window->findChild<QLabel *>(name);
        return label ? label->text() : QString();
    }
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    void chooseLanguage(const QString &code)
    {
        auto *menu = window->findChild<QMenu *>(u"languageMenu"_s);
        clickMenuBarItem(*window, menu);
        clickMenuItem(menu, window->findChild<QAction *>("languageAction_" + code));
    }

    [[nodiscard]] PartItem *partItem(const QString &id) const
    {
        auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
        return static_cast<PartItem *>(sceneItem(canvas->scene(), id));
    }
    void clickButton(const QString &fixture)
    {
        auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
        const PartItem *item = partItem(fixture);
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                          viewportPoint(canvas, item->mapToScene(item->buttonTarget().center())));
    }
    // Right-clicks the part, pointer first as a user's, and returns its menu; null if none shows.
    QMenu *openPartMenu(const QString &id)
    {
        auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
        const QPoint point = viewportPoint(canvas, window->project().partRect(id).center());
        QTest::mouseMove(canvas->viewport(), point);
        QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, point);
        auto *menu = window->findChild<QMenu *>(u"partContextMenu"_s);
        return menu && QTest::qWaitFor([&] { return menu->isVisible(); }) ? menu : nullptr;
    }
    // Steps a minute at a time until the part has caught more than the litres; false if that
    // takes more than eight simulated hours.
    bool stepUntilCaught(const QString &id, double litres)
    {
        Simulation &simulation = window->simulation();
        while (simulation.caught(id) <= litres) {
            if (simulation.elapsed() > 8 * 3600)
                return false;
            simulation.step(60);
        }
        return true;
    }
    // A cold line of ball valve, the part, a meter, a manifold-2 and a cap, and a washing machine
    // on outlet 1, running. Returns the part's id; the meter's and the machine's go to the outs.
    QString dirtyLine(const QString &partType, QString *meter, QString *machine = nullptr)
    {
        Project &project = window->project();
        Simulation &simulation = window->simulation();
        QVector<QString> ids;
        int index = 0;
        ids << addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = index++ });
        const bool withPart = !partType.isEmpty();
        const QString part = withPart
                ? addPart(project, partType, { .line = Line::Cold, .index = index++ })
                : QString();
        *meter = addPart(project, u"meter"_s, { .line = Line::Cold, .index = index++ });
        const QString section
                = addPart(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
        addPart(project, u"manifold-cap"_s, { .line = Line::Cold });
        const QString washer = project.addFixture({ {}, u"washing-machine"_s, 610 });
        project.addPipe({ {}, { section, u"outlet-1"_s }, { washer, u"cold"_s }, u"mp-16"_s, 3 });
        simulation.setOpen(ids.first(), 0, true);
        simulation.setOpen(section, 1, true);
        clickButton(washer);
        if (machine)
            *machine = washer;
        return part;
    }
    // The line is built and the machine is running; the pipe's flow is in *flow.
    MachineLine runningMachine(const QString &protectorType, double *flow, bool outletOpen = true);
    void click(QPointF scenePos)
    {
        auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, scenePos));
    }
    // The scene point over a valve's handle: outlet 0 is a part's own valve, n the one on a
    // manifold section's outlet-<n>.
    [[nodiscard]] QPointF handleOf(const QString &valve, int outlet = 0) const
    {
        const PartItem *item = partItem(valve);
        return item->mapToScene(item->handleTarget(outlet).center());
    }
    // Deletes the part from its right-click menu; false if it is still there.
    bool deleteFromMenu(const QString &id)
    {
        QMenu *menu = openPartMenu(id);
        if (!menu)
            return false;
        clickMenuItem(menu, action(u"deleteAction"_s));
        return !window->project().part(id);
    }
    // The design's scenario unit, built through the editor and the Pipe tool, with every valve on
    // the way opened by its handle: a cold line of ball valve, strainer, meter, check valve,
    // reducer with a gauge-6, tee with an arrestor, and a manifold-2 with a cap; a hot line of
    // ball valve, reducer with a plug-1-4, tee with a gauge-6, and a manifold-2 with a cap; a
    // kitchen mixer piped from outlet 1 of both on PPR 20; a washing machine piped from cold
    // outlet 2 on metal-plastic 16.
    void buildScenarioUnit(ScenarioUnit *unit);

    std::unique_ptr<MainWindow> window;
};

void TestWaterEvents::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestWaterEvents::init()
{
    Theme::apply(Theme::Mode::Dark);
    installLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window.get()));
}

void TestWaterEvents::cleanup()
{
    window.reset();
}

void TestWaterEvents::riserToolBarHoldsTheReadoutAndButtons()
{
    QVERIFY(pause(*window));
    auto *risers = bar();
    auto *simulationBar = window->findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *main = window->findChild<QToolBar *>(u"mainToolBar"_s);
    QVERIFY(risers && simulationBar && main);
    QVERIFY(!risers->isMovable());
    QCOMPARE(window->toolBarArea(risers), Qt::TopToolBarArea);
    QVERIFY(!window->toolBarBreak(risers));
    QCOMPARE(risers->y(), main->y());
    QVERIFY(risers->x() > simulationBar->x());

    const QList<QAction *> actions = risers->actions();
    QCOMPARE(actions.size(), 5);
    QCOMPARE(risers->widgetForAction(actions.at(0)), window->findChild<QLabel *>(u"risersLabel"_s));
    QCOMPARE(risers->widgetForAction(actions.at(1)),
             window->findChild<QLabel *>(u"coldRiserLabel"_s));
    QCOMPARE(risers->widgetForAction(actions.at(2)),
             window->findChild<QLabel *>(u"hotRiserLabel"_s));
    QCOMPARE(actions.at(3), action(u"nightPressureAction"_s));
    QCOMPARE(actions.at(4), action(u"pressureDropAction"_s));
    for (QAction *button : { actions.at(3), actions.at(4) }) {
        QVERIFY(button->isCheckable());
        QVERIFY(!button->isChecked());
    }
    QCOMPARE(labelText(u"risersLabel"_s), u"Risers:"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 4.0 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
    QCOMPARE(actions.at(3)->text(), u"Night pressure"_s);
    QCOMPARE(actions.at(4)->text(), u"Pressure drop"_s);
    QCOMPARE(
            window->findChild<QLabel *>(u"coldRiserLabel"_s)->palette().color(QPalette::WindowText),
            Theme::coldWaterColor());
    QCOMPARE(window->findChild<QLabel *>(u"hotRiserLabel"_s)->palette().color(QPalette::WindowText),
             Theme::hotWaterColor());
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"toolbar"_s));
}

void TestWaterEvents::nightPressureButtonRaisesBothRisers()
{
    QVERIFY(pause(*window));
    clickAction(u"nightPressureAction"_s);
    const Simulation &simulation = window->simulation();
    QVERIFY(simulation.isNightPressure());
    QVERIFY(action(u"nightPressureAction"_s)->isChecked());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 7.5 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 7.5 bar"_s);
    QCOMPARE(message(), u"Night pressure: the risers are at 7.5 bar"_s);
    QVERIFY(window->findChild<QUndoStack *>()->isClean());
    QCOMPARE(window->findChild<QUndoStack *>()->count(), 0);
    QVERIFY(!window->isWindowModified());

    clickAction(u"nightPressureAction"_s);
    QVERIFY(!simulation.isNightPressure());
    QVERIFY(!action(u"nightPressureAction"_s)->isChecked());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 4.0 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
    QCOMPARE(message(), u"Ready"_s);
}

void TestWaterEvents::pressureDropButtonLowersTheColdRiser()
{
    QVERIFY(pause(*window));
    clickAction(u"pressureDropAction"_s);
    QVERIFY(window->simulation().isPressureDrop());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 1.5 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
    QCOMPARE(message(), u"Pressure drop: the cold riser is at 1.5 bar"_s);
    clickAction(u"nightPressureAction"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 1.5 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 7.5 bar"_s);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"both-events"_s));
}

void TestWaterEvents::newTurnsTheEventsOff()
{
    QVERIFY(pause(*window));
    clickAction(u"nightPressureAction"_s);
    clickAction(u"pressureDropAction"_s);
    auto *fileMenu = window->findChild<QMenu *>(u"fileMenu"_s);
    clickMenuBarItem(*window, fileMenu);
    clickMenuItem(fileMenu, action(u"newAction"_s));
    QVERIFY(!action(u"nightPressureAction"_s)->isChecked());
    QVERIFY(!action(u"pressureDropAction"_s)->isChecked());
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 4.0 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 4.0 bar"_s);
}

void TestWaterEvents::readoutFollowsTheLanguage()
{
    QVERIFY(pause(*window));
    clickAction(u"nightPressureAction"_s);
    chooseLanguage(u"ru"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"холодный 7,5 бар"_s);
    QCOMPARE(action(u"nightPressureAction"_s)->text(), u"Ночное давление"_s);
    chooseLanguage(u"kk"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"суық 7,5 бар"_s);
    chooseLanguage(u"en"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 7.5 bar"_s);
}

void TestWaterEvents::riserEventsAskTheGate()
{
    QVERIFY(pause(*window));
    KindGate gate;
    gate.refused = { UserAction::Kind::NightPressure, UserAction::Kind::PressureDrop };
    window->setActionGate(&gate);
    clickAction(u"nightPressureAction"_s);
    QVERIFY(!window->simulation().isNightPressure());
    QVERIFY(!action(u"nightPressureAction"_s)->isChecked());
    QCOMPARE(message(), u"Not now."_s);
    clickAction(u"pressureDropAction"_s);
    QVERIFY(!window->simulation().isPressureDrop());
    QVERIFY(!action(u"pressureDropAction"_s)->isChecked());
    QCOMPARE(message(), u"Not now."_s);
    QCOMPARE(gate.asked.size(), 2);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::NightPressure);
    QVERIFY(gate.asked[0].on);
    QCOMPARE(gate.asked[1].kind, UserAction::Kind::PressureDrop);
    QVERIFY(gate.asked[1].on);

    gate.refused.clear();
    clickAction(u"nightPressureAction"_s);
    QVERIFY(window->simulation().isNightPressure());
    QVERIFY(action(u"nightPressureAction"_s)->isChecked());
}

void TestWaterEvents::toolbarRowFitsEveryLanguage()
{
    QVERIFY(pause(*window));
    for (const QString &code : { u"en"_s, u"ru"_s, u"kk"_s }) {
        chooseLanguage(code);
        QTest::qWait(100); // the toolbars lay out again on the event loop
        auto *risers = bar();
        QVERIFY2(risers->geometry().right() <= window->width(), qPrintable(code));
        auto *extension = risers->findChild<QToolButton *>(u"qt_toolbar_ext_button"_s);
        QVERIFY2(!extension || extension->isHidden(), qPrintable(code));
        QVERIFY(saveScreenshot(*window, u"f11"_s, u"toolbar-"_s + code));
    }
}

void TestWaterEvents::backflowIsNamed()
{
    QVERIFY(pause(*window));
    auto *editor = window->findChild<Editor *>();
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    QVERIFY(editor);
    for (const Line line : { Line::Cold, Line::Hot }) {
        QVERIFY(editor->place(u"ball-valve"_s, { .line = line, .index = 0 }));
        QVERIFY(editor->place(u"meter"_s, { .line = line, .index = 1 }));
        QVERIFY(editor->place(u"manifold-2"_s, { .line = line, .index = 0 }));
        QVERIFY(editor->place(u"manifold-cap"_s, { .line = line }));
    }
    QVERIFY(editor->placeFixture(u"kitchen-mixer"_s, 900));
    const QString mixer = project.fixtures().first().id;
    for (const Line line : { Line::Cold, Line::Hot }) {
        const QString section = project.manifold(line).first().id;
        QVERIFY(editor->addPipe({ section, u"outlet-1"_s },
                                { mixer, line == Line::Cold ? u"cold"_s : u"hot"_s }, u"ppr-20"_s));
        simulation.setOpen(project.lineParts(line).first().id, 0, true);
        simulation.setOpen(section, 1, true);
    }
    QVERIFY(simulation.setOn(mixer, true));
    clickAction(u"pressureDropAction"_s);
    QCOMPARE(message(), u"Water flows back into the cold riser"_s);
}

MachineLine TestWaterEvents::runningMachine(const QString &protectorType, double *flow,
                                            bool outletOpen)
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    MachineLine line;
    const QString valve = addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    const QString reducer = addPart(project, u"reducer"_s, { .line = Line::Cold, .index = 1 });
    line.tee = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 2 });
    line.gauge = addPart(project, u"gauge-6"_s, { .host = reducer });
    line.protector = addPart(project, protectorType, { .host = line.tee });
    line.section = addPart(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addPart(project, u"manifold-cap"_s, { .line = Line::Cold });
    line.machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    line.pipe = project.addPipe(
            { {}, { line.section, u"outlet-1"_s }, { line.machine, u"cold"_s }, u"mp-16"_s, 3 });
    for (const QString &id : { valve, reducer, line.tee })
        simulation.setOpen(id, 0, true);
    simulation.setOpen(line.section, 1, outletOpen);
    clickButton(line.machine);
    *flow = std::abs(simulation.pipeFlow(line.pipe));
    return line;
}

void TestWaterEvents::switchingOffKnocksWithAHint()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"plug-1-2"_s, &flow);
    QVERIFY(window->simulation().isOn(line.machine));
    QVERIFY(flow > MinShownFlow);
    clickButton(line.machine);
    QVERIFY(!window->simulation().isOn(line.machine));
    QCOMPARE(message(),
             u"Washing machine shut off: water hammer, cold line up to %1"_s.arg(
                     pressureText(3 + spike(flow, 12.0))));
    VERIFY_NEAR(window->simulation().damagePressure(line.section), 3 + spike(flow, 12.0));
}

void TestWaterEvents::theArrestorIsNamed()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"arrestor"_s, &flow);
    clickButton(line.machine);
    QCOMPARE(message(),
             u"Washing machine shut off: water hammer, cold line up to %1, %2 softened it"_s.arg(
                     pressureText(3 + 0.25 * spike(flow, 12.0)),
                     window->project().designation(line.protector)));
    QVERIFY(u"WA1"_s == window->project().designation(line.protector));
    QVERIFY(window->simulation().leaks().isEmpty());
}

void TestWaterEvents::theGaugeJumpsToThePeakForASecond()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"plug-1-2"_s, &flow);
    const PartItem *gauge = partItem(line.gauge);
    clickButton(line.machine);
    QCOMPARE(readingOf(gauge), u"6.0 bar"_s);
    QCOMPARE(gauge->needle(), 1.0);
    const auto *timer
            = window->findChild<EditorScene *>()->findChild<QTimer *>(u"gaugeJumpTimer"_s);
    QVERIFY(timer);
    QVERIFY(timer->isActive());
    QVERIFY(timer->isSingleShot());
    QCOMPARE(timer->interval(), 1000);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"knock"_s));
    QTRY_COMPARE_WITH_TIMEOUT(readingOf(gauge), u"3.0 bar"_s, 3000);
    QVERIFY(!timer->isActive());
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"knock-after"_s));
}

void TestWaterEvents::knockWhilePaused()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"plug-1-2"_s, &flow);
    const double elapsed = window->simulation().elapsed();
    clickButton(line.machine);
    QCOMPARE(window->simulation().elapsed(), elapsed);
    QVERIFY(!window->simulation().leaks().isEmpty());
    QVERIFY(message().contains(u"water hammer"_s));
    QCOMPARE(readingOf(partItem(line.gauge)), u"6.0 bar"_s);
}

void TestWaterEvents::aNewUnitShowsNoEarlierPeak()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"plug-1-2"_s, &flow);
    auto *timer = window->findChild<EditorScene *>()->findChild<QTimer *>(u"gaugeJumpTimer"_s);
    QVERIFY(timer);
    timer->setInterval(60000); // the peak still held at the end, however slowly the test runs
    clickButton(line.machine);
    QCOMPARE(readingOf(partItem(line.gauge)), u"6.0 bar"_s);

    // File > New and the same unit again: its gauge gets the old gauge's id.
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QTest::keyClick(canvas, Qt::Key_N, Qt::ControlModifier);
    QVERIFY(window->project().partIds().isEmpty());
    const MachineLine again = runningMachine(u"plug-1-2"_s, &flow);
    QCOMPARE(again.gauge, line.gauge);
    QCOMPARE(readingOf(partItem(again.gauge)),
             pressureText(window->simulation().gaugeReading(again.gauge)));
    QVERIFY(!timer->isActive());
}

void TestWaterEvents::aMixerNamesBothLines()
{
    QVERIFY(pause(*window));
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    QStringList pipes;
    for (const Line line : { Line::Cold, Line::Hot }) {
        const QString valve = addPart(project, u"ball-valve"_s, { .line = line, .index = 0 });
        const QString section = addPart(project, u"manifold-2"_s, { .line = line, .index = 0 });
        addPart(project, u"manifold-cap"_s, { .line = line });
        pipes << project.addPipe({ {},
                                   { section, u"outlet-1"_s },
                                   { mixer, line == Line::Cold ? u"cold"_s : u"hot"_s },
                                   u"ppr-20"_s,
                                   8 });
        simulation.setOpen(valve, 0, true);
        simulation.setOpen(section, 1, true);
    }
    clickButton(mixer);
    const double coldFlow = std::abs(simulation.pipeFlow(pipes[0]));
    const double hotFlow = std::abs(simulation.pipeFlow(pipes[1]));
    QVERIFY(coldFlow > MinShownFlow);
    QVERIFY(hotFlow > MinShownFlow);
    clickButton(mixer);
    const QString expected
            = u"Kitchen mixer shut off: water hammer, cold line up to %1; hot line up to %2"_s.arg(
                    pressureText(4 + spike(coldFlow, 14.4)),
                    pressureText(4 + spike(hotFlow, 14.4)));
    QCOMPARE(message(), expected);
}

void TestWaterEvents::noWaterNoHint()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"plug-1-2"_s, &flow, false);
    QVERIFY(window->simulation().isOn(line.machine));
    clickButton(line.machine);
    QVERIFY(!window->simulation().isOn(line.machine));
    QCOMPARE(message(), u"Ready"_s);
    const auto *timer
            = window->findChild<EditorScene *>()->findChild<QTimer *>(u"gaugeJumpTimer"_s);
    QVERIFY(timer);
    QVERIFY(!timer->isActive());
}

void TestWaterEvents::theDamageStaysNamedAfterTheHint()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"plug-1-2"_s, &flow);
    clickButton(line.machine);
    window->statusBar()->clearMessage();
    QCOMPARE(message(),
             u"%1 leaks: damaged at %2, rated 10.0 bar"_s.arg(
                     window->project().designation(line.section),
                     pressureText(3 + spike(flow, 12.0))));
}

void TestWaterEvents::knockTextIsTranslated()
{
    QVERIFY(pause(*window));
    double flow = 0;
    const MachineLine line = runningMachine(u"plug-1-2"_s, &flow);
    chooseLanguage(u"ru"_s);
    clickButton(line.machine);
    QVERIFY2(message().startsWith(
                     u"Стиральная машина: резкое закрытие, гидроудар — холодная линия до "_s),
             qPrintable(message()));
}

void TestWaterEvents::strainerMenuCleansIt()
{
    QVERIFY(pause(*window));
    QString meter;
    const QString strainer = dirtyLine(u"y-strainer"_s, &meter);
    Simulation &simulation = window->simulation();
    QMenu *menu = openPartMenu(strainer);
    QVERIFY(menu);
    auto *clean = window->findChild<QAction *>(u"cleanStrainerAction"_s);
    QVERIFY(clean);
    const QList<QAction *> actions = menu->actions();
    QCOMPARE(actions.size(), 4);
    QCOMPARE(actions.at(0), action(u"flipAction"_s));
    QCOMPARE(actions.at(1), action(u"deleteAction"_s));
    QVERIFY(actions.at(2)->isSeparator());
    QCOMPARE(actions.at(3), clean);
    QCOMPARE(clean->text(), u"Clean strainer"_s);
    QVERIFY(!clean->isEnabled());
    QTest::keyClick(menu, Qt::Key_Escape);

    simulation.step(10);
    QVERIFY(simulation.caught(strainer) > 0);
    menu = openPartMenu(strainer);
    QVERIFY(menu);
    QVERIFY(clean->isEnabled());
    QTest::keyClick(menu, Qt::Key_Escape);

    QVERIFY(stepUntilCaught(strainer, 300));
    click(handleOf(window->project().lineParts(Line::Cold).first().id));
    menu = openPartMenu(strainer);
    QVERIFY(menu);
    QVERIFY(simulation.openShare(strainer) < 1);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"strainer-dirty"_s));
    QVERIFY(saveScreenshot(*menu, u"f11"_s, u"strainer-menu"_s));
    clickMenuItem(menu, clean);
    QCOMPARE(simulation.caught(strainer), 0.0);
    QCOMPARE(simulation.openShare(strainer), 1.0);
    QCOMPARE(window->findChild<QUndoStack *>()->count(), 0);
}

void TestWaterEvents::meterMenuHasNoClean()
{
    QVERIFY(pause(*window));
    QString meter;
    dirtyLine(QString(), &meter);
    QVERIFY(stepUntilCaught(meter, 300));
    QMenu *menu = openPartMenu(meter);
    QVERIFY(menu);
    QCOMPARE(menu->actions().size(), 2);
    QVERIFY(!menu->actions().contains(window->findChild<QAction *>(u"cleanStrainerAction"_s)));
    QTest::keyClick(menu, Qt::Key_Escape);
}

void TestWaterEvents::cleanAsksTheGate()
{
    QVERIFY(pause(*window));
    QString meter;
    const QString strainer = dirtyLine(u"y-strainer"_s, &meter);
    Simulation &simulation = window->simulation();
    QVERIFY(stepUntilCaught(strainer, 300));
    const double dirt = simulation.caught(strainer);
    KindGate gate;
    gate.refused = { UserAction::Kind::CleanStrainer };
    window->setActionGate(&gate);
    QMenu *menu = openPartMenu(strainer);
    QVERIFY(menu);
    clickMenuItem(menu, window->findChild<QAction *>(u"cleanStrainerAction"_s));
    QCOMPARE(simulation.caught(strainer), dirt);
    QCOMPARE(message(), u"Not now."_s);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::CleanStrainer);
    QCOMPARE(gate.asked[0].id, strainer);
}

// The gate is asked first and lets it through; the water still runs, so the click is refused.
void TestWaterEvents::cleanWithTheWaterOnIsRefused()
{
    QVERIFY(pause(*window));
    QString meter;
    const QString strainer = dirtyLine(u"y-strainer"_s, &meter);
    Simulation &simulation = window->simulation();
    QVERIFY(stepUntilCaught(strainer, 300));
    const double dirt = simulation.caught(strainer);
    KindGate gate;
    window->setActionGate(&gate);
    QMenu *menu = openPartMenu(strainer);
    QVERIFY(menu);
    auto *clean = window->findChild<QAction *>(u"cleanStrainerAction"_s);
    QVERIFY(clean->isEnabled());
    clickMenuItem(menu, clean);
    QCOMPARE(message(), u"Shut the water above F1 first"_s);
    QCOMPARE(simulation.caught(strainer), dirt);
    QCOMPARE(gate.asked.size(), 1);
    QCOMPARE(gate.asked[0].kind, UserAction::Kind::CleanStrainer);
    QVERIFY(saveScreenshot(*window, u"f19"_s, u"strainer-refused-menu"_s));
}

void TestWaterEvents::selfCleaningStrainerMenuFlushes()
{
    QVERIFY(pause(*window));
    QString meter;
    const QString strainer = dirtyLine(u"self-cleaning-strainer"_s, &meter);
    QVERIFY(!strainer.isEmpty());
    Simulation &simulation = window->simulation();
    QMenu *menu = openPartMenu(strainer);
    QVERIFY(menu);
    auto *flush = window->findChild<QAction *>(u"flushStrainerAction"_s);
    QVERIFY(flush);
    const QList<QAction *> actions = menu->actions();
    QCOMPARE(actions.size(), 4);
    QCOMPARE(actions.at(0), action(u"flipAction"_s));
    QCOMPARE(actions.at(1), action(u"deleteAction"_s));
    QVERIFY(actions.at(2)->isSeparator());
    QCOMPARE(actions.at(3), flush);
    QCOMPARE(flush->text(), u"Flush strainer"_s);
    QVERIFY(!flush->isEnabled());
    QTest::keyClick(menu, Qt::Key_Escape);

    QVERIFY(stepUntilCaught(strainer, 300));
    menu = openPartMenu(strainer);
    QVERIFY(menu);
    QVERIFY(flush->isEnabled());
    QVERIFY(!simulation.isWaterOff(strainer));
    QVERIFY(saveScreenshot(*menu, u"f19"_s, u"flush-menu"_s));
    clickMenuItem(menu, flush);
    QCOMPARE(simulation.caught(strainer), 0.0);
    const auto *log = window->findChild<EventLog *>();
    QVERIFY(log);
    const auto *table = log->findChild<QTableWidget *>(u"logTable"_s);
    QVERIFY(table && table->rowCount() > 0);
    QCOMPARE(table->item(table->rowCount() - 1, 1)->text(), u"F1 flushed"_s);
}

void TestWaterEvents::cloggedIsNamed()
{
    QVERIFY(pause(*window));
    {
        QString meter;
        const QString strainer = dirtyLine(u"y-strainer"_s, &meter);
        QVERIFY(stepUntilCaught(strainer, 1500));
        QCOMPARE(message(), window->project().designation(strainer) + u" is clogged"_s);
        QVERIFY(u"F1"_s == window->project().designation(strainer));
        chooseLanguage(u"ru"_s);
        QCOMPARE(message(), u"F1 засорился"_s);
        chooseLanguage(u"en"_s);
    }
    auto *fileMenu = window->findChild<QMenu *>(u"fileMenu"_s);
    clickMenuBarItem(*window, fileMenu);
    clickMenuItem(fileMenu, action(u"newAction"_s));
    QVERIFY(action(u"pauseAction"_s)->isChecked() || pause(*window));
    QString meter;
    dirtyLine(QString(), &meter);
    QVERIFY(stepUntilCaught(meter, 1500));
    QVERIFY(u"WM1"_s == window->project().designation(meter));
    QCOMPARE(message(), u"WM1 is clogged: no strainer above it catches the dirt"_s);
}

void TestWaterEvents::aStrainerAboveTheClogTakesTheLongTextAway()
{
    QVERIFY(pause(*window));
    QString meter;
    dirtyLine(QString(), &meter);
    QVERIFY(stepUntilCaught(meter, 1500));
    QCOMPARE(message(), u"WM1 is clogged: no strainer above it catches the dirt"_s);
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor->place(u"y-strainer"_s, { .line = Line::Cold, .index = 1 }));
    QCOMPARE(message(), u"WM1 is clogged"_s);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"meter-clogged-strainer-above"_s));
}

void TestWaterEvents::dirtSurvivesDeleteAndUndo()
{
    QVERIFY(pause(*window));
    QString meter;
    const QString strainer = dirtyLine(u"y-strainer"_s, &meter);
    Simulation &simulation = window->simulation();
    QVERIFY(stepUntilCaught(strainer, 1500));
    QCOMPARE(message(), u"F1 is clogged"_s);
    QMenu *menu = openPartMenu(strainer);
    QVERIFY(menu);
    clickMenuItem(menu, action(u"deleteAction"_s));
    QVERIFY(!window->project().part(strainer));
    QVERIFY(!message().contains(u"clogged"_s));

    auto *editMenu = window->findChild<QMenu *>(u"editMenu"_s);
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, action(u"undoAction"_s));
    QVERIFY(window->project().part(strainer));
    QCOMPARE(simulation.openShare(strainer), 0.5);
    QCOMPARE(message(), u"F1 is clogged"_s);

    const QString hotStrainer
            = addPart(window->project(), u"y-strainer"_s, { .line = Line::Hot, .index = 0 });
    QCOMPARE(simulation.caught(hotStrainer), 0.0);
    QCOMPARE(simulation.openShare(hotStrainer), 1.0);
}

void TestWaterEvents::buildScenarioUnit(ScenarioUnit *unit)
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    auto *mainBar = window->findChild<QToolBar *>(u"mainToolBar"_s);
    auto *systems = window->findChild<QComboBox *>(u"newPipeSystemCombo"_s);
    auto *scene = window->findChild<EditorScene *>();
    QAction *pipeAction = action(u"pipeAction"_s);
    QVERIFY(editor && mainBar && systems && scene && pipeAction);
    int index = 0;
    for (const QString &type :
         { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s, u"reducer"_s, u"tee"_s })
        QVERIFY(editor->place(type, { .line = Line::Cold, .index = index++ }));
    index = 0;
    for (const QString &type : { u"ball-valve"_s, u"reducer"_s, u"tee"_s })
        QVERIFY(editor->place(type, { .line = Line::Hot, .index = index++ }));
    for (const Line line : { Line::Cold, Line::Hot }) {
        QVERIFY(editor->place(u"manifold-2"_s, { .line = line, .index = 0 }));
        QVERIFY(editor->place(u"manifold-cap"_s, { .line = line }));
    }
    const QList<PlacedPart> cold = project.lineParts(Line::Cold);
    const QList<PlacedPart> hot = project.lineParts(Line::Hot);
    QCOMPARE(cold.size(), 6);
    QCOMPARE(hot.size(), 3);
    unit->coldValve = cold[0].id;
    unit->strainer = cold[1].id;
    unit->meter = cold[2].id;
    unit->checkValve = cold[3].id;
    unit->coldReducer = cold[4].id;
    unit->coldTee = cold[5].id;
    unit->coldSection = project.manifold(Line::Cold).first().id;
    unit->hotValve = hot[0].id;
    unit->hotReducer = hot[1].id;
    unit->hotTee = hot[2].id;
    unit->hotSection = project.manifold(Line::Hot).first().id;
    QVERIFY(editor->place(u"gauge-6"_s, { .host = unit->coldReducer }));
    QVERIFY(editor->place(u"arrestor"_s, { .host = unit->coldTee }));
    QVERIFY(editor->place(u"plug-1-4"_s, { .host = unit->hotReducer }));
    QVERIFY(editor->place(u"gauge-6"_s, { .host = unit->hotTee }));
    unit->coldGauge = project.sidePart(unit->coldReducer)->id;
    unit->arrestor = project.sidePart(unit->coldTee)->id;
    unit->hotGauge = project.sidePart(unit->hotTee)->id;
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
            click(project.portPosition(outlet.id, outlet.port));
            click(project.portPosition(inlet.id, inlet.port));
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
    QCOMPARE(pipes[0].system, u"ppr-20"_s);
    QCOMPARE(pipes[1].system, u"ppr-20"_s);
    QCOMPARE(pipes[2].system, u"mp-16"_s);
    unit->mixerCold = pipes[0].id;
    unit->mixerHot = pipes[1].id;
    unit->machinePipe = pipes[2].id;

    click(handleOf(unit->coldValve));
    click(handleOf(unit->hotValve));
    for (const int outlet : { 1, 2 })
        click(handleOf(unit->coldSection, outlet));
    click(handleOf(unit->hotSection, 1));
    QVERIFY(simulation.isOpen(unit->coldValve));
    QVERIFY(simulation.isOpen(unit->hotValve));
    QVERIFY(simulation.isOpen(unit->coldSection, 1));
    QVERIFY(simulation.isOpen(unit->coldSection, 2));
    QVERIFY(simulation.isOpen(unit->hotSection, 1));
    QVERIFY(simulation.leaks().isEmpty());
}

// The design's scenario 1: at night the risers are at 7.5 bar, and the gauges after the reducers
// still read their 3 bar.
void TestWaterEvents::scenarioNightPressureWithTheReducer()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    clickAction(u"nightPressureAction"_s);
    QCOMPARE(labelText(u"coldRiserLabel"_s), u"cold 7.5 bar"_s);
    QCOMPARE(labelText(u"hotRiserLabel"_s), u"hot 7.5 bar"_s);
    QCOMPARE(message(), u"Night pressure: the risers are at 7.5 bar"_s);
    QCOMPARE(readingOf(partItem(unit.coldGauge)), u"3.0 bar"_s);
    QCOMPARE(readingOf(partItem(unit.hotGauge)), u"3.0 bar"_s);
    QVERIFY(window->simulation().leaks().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-1-night"_s));
}

// The design's scenarios 2 and 3: with the cold check valve deleted, the mixer on and the cold
// riser dropped, hot water runs back through the mixer and the cold meter into the cold riser;
// with the check valve back, it doesn't.
void TestWaterEvents::scenarioPressureDropAndTheCheckValve()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    Simulation &simulation = window->simulation();

    // 2. A simulated minute of the backflow: the meter counts down by its flow.
    QVERIFY(deleteFromMenu(unit.checkValve));
    clickButton(unit.mixer);
    QVERIFY(simulation.isOn(unit.mixer));
    clickAction(u"pressureDropAction"_s);
    QVERIFY(simulation.isPressureDrop());
    const double flow = simulation.partFlow(unit.meter);
    QVERIFY2(flow < -MinShownFlow, qPrintable(QString::number(flow)));
    const double before = simulation.meterLitres(unit.meter);
    simulation.step(60);
    VERIFY_NEAR(simulation.meterLitres(unit.meter) - before, flow * 1);
    QVERIFY(simulation.meterLitres(unit.meter) < before);
    QVERIFY(simulation.pipeFlow(unit.mixerCold) < 0);
    QCOMPARE(message(), u"Water flows back into the cold riser"_s);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-2-backflow"_s));

    // 3. Edit ▸ Undo brings the check valve back: the meter stops counting down. Its flow is at
    // least -1e-6 L/min, so a minute takes at most 1e-6 L off it.
    auto *editMenu = window->findChild<QMenu *>(u"editMenu"_s);
    clickMenuBarItem(*window, editMenu);
    clickMenuItem(editMenu, action(u"undoAction"_s));
    QVERIFY(window->project().part(unit.checkValve));
    QVERIFY2(simulation.partFlow(unit.meter) >= -1e-6,
             qPrintable(QString::number(simulation.partFlow(unit.meter))));
    const double held = simulation.meterLitres(unit.meter);
    simulation.step(60);
    QVERIFY(simulation.meterLitres(unit.meter) >= held - 1e-6);
    QVERIFY(message() != u"Water flows back into the cold riser"_s);
    QCOMPARE(message(), u"Pressure drop: the cold riser is at 1.5 bar"_s);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-3-check-valve"_s));
}

// The design's scenario 4: without the hot reducer, night pressure takes the hot tee's 0–6 gauge
// to the end of its scale.
void TestWaterEvents::scenarioNightPressureWithoutTheReducer()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(deleteFromMenu(unit.hotReducer));
    clickAction(u"nightPressureAction"_s);
    const PartItem *gauge = partItem(unit.hotGauge);
    QCOMPARE(readingOf(gauge), u"6.0 bar"_s);
    QCOMPARE(gauge->needle(), 1.0);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-4-stuck-gauge"_s));
}

// The design's scenarios 5 and 6: the washing machine shut with the arrestor on the cold tee knocks
// a quarter of its spike and breaks nothing; with a plug in its place the whole spike breaks the
// 10-bar manifold section, and the check valve above the reducer stays whole.
void TestWaterEvents::scenarioWaterHammerAndTheArrestor()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    Project &project = window->project();
    Simulation &simulation = window->simulation();

    // 5. The machine on, then off by click.
    clickButton(unit.machine);
    QVERIFY(simulation.isOn(unit.machine));
    const double softened = std::abs(simulation.pipeFlow(unit.machinePipe));
    QVERIFY(softened > MinShownFlow);
    clickButton(unit.machine);
    QVERIFY(!simulation.isOn(unit.machine));
    QVERIFY(u"WA1"_s == project.designation(unit.arrestor));
    const QString softText
            = u"Washing machine shut off: water hammer, cold line up to %1, WA1 softened it"_s;
    const double softPeak = 3 + 0.25 * spike(softened, 12.0);
    QCOMPARE(message(), softText.arg(pressureText(softPeak)));
    QCOMPARE(readingOf(partItem(unit.coldGauge)), pressureText(softPeak));
    QVERIFY(simulation.leaks().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-5-arrestor"_s));

    // 6. The arrestor deleted and a ½″ plug dropped on the tee's side port; the machine on and off
    // again.
    QVERIFY(deleteFromMenu(unit.arrestor));
    QVERIFY(!project.sidePart(unit.coldTee));
    auto *canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    auto *palette = window->findChild<PaletteWidget *>(u"paletteTree"_s);
    QVERIFY(palette);
    dropPart(canvas, palette, u"plug-1-2"_s,
             viewportPoint(canvas, project.portPosition(unit.coldTee, u"side"_s) + QPointF(40, 0)));
    const PlacedPart *plug = project.sidePart(unit.coldTee);
    QVERIFY(plug);
    QCOMPARE(plug->type, u"plug-1-2"_s);
    clickButton(unit.machine);
    QVERIFY(simulation.isOn(unit.machine));
    const double whole = std::abs(simulation.pipeFlow(unit.machinePipe));
    QVERIFY(whole > MinShownFlow);
    clickButton(unit.machine);
    const double peak = 3 + spike(whole, 12.0);
    QCOMPARE(message(),
             u"Washing machine shut off: water hammer, cold line up to %1"_s.arg(
                     pressureText(peak)));
    VERIFY_NEAR(simulation.damagePressure(unit.coldSection), peak);
    const QList<Leak> leaks = simulation.leaks();
    QVERIFY(std::ranges::any_of(
            leaks, [&](const Leak &leak) { return leak.key == u"damage:"_s + unit.coldSection; }));
    QCOMPARE(simulation.damagePressure(unit.checkValve), 0.0);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-6-knock"_s));
    window->statusBar()->clearMessage();
    QCOMPARE(message(),
             u"%1 leaks: damaged at %2, rated 10.0 bar"_s.arg(project.designation(unit.coldSection),
                                                              pressureText(peak)));
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-6-leak"_s));
}

// The design's scenario 7: the strainer catches the riser's dirt and clogs; behind the reducer the
// machine's flow fades only near the end, and cleaning the strainer brings it back.
void TestWaterEvents::scenarioStrainerClogsAndIsCleaned()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    Simulation &simulation = window->simulation();
    clickButton(unit.machine);
    QVERIFY(simulation.isOn(unit.machine));
    const double clean = simulation.fixtureFlow(unit.machine);
    QVERIFY(clean > MinShownFlow);

    QVERIFY(stepUntilCaught(unit.strainer, 1500));
    QVERIFY(u"F1"_s == window->project().designation(unit.strainer));
    QCOMPARE(message(), u"F1 is clogged"_s);
    QCOMPARE(simulation.openShare(unit.strainer), 0.5);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-7-clogged"_s));

    QVERIFY(stepUntilCaught(unit.strainer, 2400));
    QVERIFY2(simulation.fixtureFlow(unit.machine) < clean,
             qPrintable(u"%1, clean %2"_s.arg(simulation.fixtureFlow(unit.machine)).arg(clean)));
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-7-fading"_s));

    click(handleOf(unit.coldValve));
    QMenu *menu = openPartMenu(unit.strainer);
    QVERIFY(menu);
    clickMenuItem(menu, action(u"cleanStrainerAction"_s));
    QVERIFY(!message().contains(u"clogged"_s));
    click(handleOf(unit.coldValve));
    VERIFY_NEAR(simulation.fixtureFlow(unit.machine), clean);
    QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-7-cleaned"_s));
}

// The design's scenarios 1 and 5 in Russian and Kazakh: the readout, the night's condition, the
// gauges and the knock's hint.
void TestWaterEvents::scenarioInRussianAndKazakh()
{
    QVERIFY(pause(*window));
    ScenarioUnit unit;
    buildScenarioUnit(&unit);
    if (QTest::currentTestFailed())
        return;
    Simulation &simulation = window->simulation();
    struct Texts
    {
        QString code, cold, hot, night, gauge, knock;
    };
    const QString russianKnock
            = u"Стиральная машина: резкое закрытие, гидроудар — холодная линия до %1, WA1 смягчил его"_s;
    const QString kazakhKnock
            = u"Кір жуғыш машина: кенет жабылу, гидросоққы — суық желі %1 дейін, WA1 оны жұмсартты"_s;
    const QList<Texts> languages{
        { u"ru"_s, u"холодный 7,5 бар"_s, u"горячий 7,5 бар"_s,
          u"Ночное давление: в стояках 7,5 бар"_s, u"3,0 бар"_s, russianKnock },
        { u"kk"_s, u"суық 7,5 бар"_s, u"ыстық 7,5 бар"_s, u"Түнгі қысым: тік құбырларда 7,5 бар"_s,
          u"3,0 бар"_s, kazakhKnock },
    };
    for (const Texts &texts : languages) {
        chooseLanguage(texts.code);
        clickAction(u"nightPressureAction"_s);
        QCOMPARE(labelText(u"coldRiserLabel"_s), texts.cold);
        QCOMPARE(labelText(u"hotRiserLabel"_s), texts.hot);
        QCOMPARE(message(), texts.night);
        QCOMPARE(readingOf(partItem(unit.coldGauge)), texts.gauge);
        QCOMPARE(readingOf(partItem(unit.hotGauge)), texts.gauge);

        clickButton(unit.machine);
        QVERIFY(simulation.isOn(unit.machine));
        const double flow = std::abs(simulation.pipeFlow(unit.machinePipe));
        clickButton(unit.machine);
        QCOMPARE(message(), texts.knock.arg(pressureText(3 + 0.25 * spike(flow, 12.0))));
        // The toolbars lay out the new texts on the event loop.
        const auto *risers = window->findChild<QLabel *>(u"risersLabel"_s);
        QTRY_VERIFY(risers->width() >= risers->sizeHint().width());
        QVERIFY(saveScreenshot(*window, u"f11"_s, u"scenario-"_s + texts.code));
        window->statusBar()->clearMessage(); // the hint's time runs out
        QTRY_COMPARE_WITH_TIMEOUT(readingOf(partItem(unit.coldGauge)), texts.gauge, 3000);
        clickAction(u"nightPressureAction"_s);
        QVERIFY(!simulation.isNightPressure());
    }
}

QTEST_MAIN(TestWaterEvents)
#include "tst_waterevents.moc"
