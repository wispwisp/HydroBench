// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/actiongate.h"
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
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
#include <QLabel>
#include <QMenu>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <memory>
#include <numbers>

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
    void aMixerNamesBothLines();
    void noWaterNoHint();
    void theDamageStaysNamedAfterTheHint();
    void knockTextIsTranslated();
    void strainerMenuCleansIt();
    void meterMenuHasNoClean();
    void cleanAsksTheGate();
    void cloggedIsNamed();
    void dirtSurvivesDeleteAndUndo();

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

QTEST_MAIN(TestWaterEvents)
#include "tst_waterevents.moc"
