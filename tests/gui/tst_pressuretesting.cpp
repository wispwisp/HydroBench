// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editor.h"
#include "core/catalog.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"

#include <QAction>
#include <QSignalSpy>
#include <QTest>
#include <QToolBar>
#include <QUndoStack>

#include "app/mainwindow.h"

using namespace Qt::StringLiterals;

namespace {

// Clicks Pause on the simulation toolbar, so that only the test's own steps move time; false if
// time still runs.
[[maybe_unused]] bool pause(MainWindow &window)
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
    QString bv, t1, m1, wm;
};

Unit readyUnit(Project &project, Simulation &simulation, bool withMeter = false)
{
    Unit unit;
    unit.bv = add(project, u"ball-valve"_s, Line::Cold, 0);
    unit.t1 = add(project, u"tee"_s, Line::Cold, 1);
    add(project, u"y-strainer"_s, Line::Cold, 2);
    add(project, withMeter ? u"meter"_s : u"meter-spacer"_s, Line::Cold, 3);
    add(project, u"check-valve"_s, Line::Cold, 4);
    const QString prv = add(project, u"reducer"_s, Line::Cold, 5);
    addAt(project, u"plug-1-4"_s, { .host = prv });
    const QString t2 = add(project, u"tee"_s, Line::Cold, 6);
    addAt(project, u"plug-1-2"_s, { .host = t2 });
    unit.m1 = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    unit.wm = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { unit.m1, u"outlet-1"_s }, { unit.wm, u"cold"_s }, u"ppr-20"_s, 8 });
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

} // namespace

class TestPressureTesting : public QObject
{
    Q_OBJECT
private slots:
    void editsAreRefusedUnderPressure();
    void strokeRefusedUntilReady();
    void inletsAndBareOutletsLockUnderPressure();
    void resetOpeningTheInletIsRefusedUnderPressure();
    void disconnectedFixtureClickShowsTheHint();
    void undoNeverUndoesAStroke();
};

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

    const int parts = project.partIds().size();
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
    QVERIFY(simulation.plugOutlets());
    addAt(project, u"plug-1-2"_s, { .host = tee });
    QVERIFY(simulation.attachPump({ tee, u"out"_s }));
    QVERIFY(strokes(simulation, 9));
    QVERIFY(!editor.allowed({ .kind = UserAction::Kind::ResetController, .id = controller }));
    QCOMPARE(hint.last().first().toString(), Under);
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

QTEST_MAIN(TestPressureTesting)
#include "tst_pressuretesting.moc"
