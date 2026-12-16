// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/leaks.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QTest>

using namespace Qt::StringLiterals;

namespace {

QString add(Project &project, const QString &type, Line line, int index, bool flipped = false)
{
    PlacedPart part = partFromType(*project.catalog().part(type));
    part.flipped = flipped;
    return project.addPart(part, { .line = line, .index = index });
}

QString addAt(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

QString addPipe(Project &project, const QString &section, int outlet, const QString &fixture,
                const QString &port, double length = 8, const QString &system = u"ppr-20"_s)
{
    return project.addPipe(
            { {}, { section, u"outlet-%1"_s.arg(outlet) }, { fixture, port }, system, length });
}

// The cold line of a pressure test: ball valve, tee (side free), strainer, spacer or meter, check
// valve, reducer with a plug on its side, tee with a plug, then a two-outlet manifold with a cap
// and a washing machine piped from outlet 1.
struct TestUnit
{
    QString bv, t1, f1, sp1, cv, prv, prvPlug, t2, t2Plug, m1, cap, wm, pipe;
};

TestUnit testUnit(Project &project, bool withMeter = false)
{
    TestUnit unit;
    unit.bv = add(project, u"ball-valve"_s, Line::Cold, 0);
    unit.t1 = add(project, u"tee"_s, Line::Cold, 1);
    unit.f1 = add(project, u"y-strainer"_s, Line::Cold, 2);
    unit.sp1 = add(project, withMeter ? u"meter"_s : u"meter-spacer"_s, Line::Cold, 3);
    unit.cv = add(project, u"check-valve"_s, Line::Cold, 4);
    unit.prv = add(project, u"reducer"_s, Line::Cold, 5);
    unit.prvPlug = addAt(project, u"plug-1-4"_s, { .host = unit.prv });
    unit.t2 = add(project, u"tee"_s, Line::Cold, 6);
    unit.t2Plug = addAt(project, u"plug-1-2"_s, { .host = unit.t2 });
    unit.m1 = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    unit.cap = addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    unit.wm = project.addFixture({ {}, u"washing-machine"_s, 610 });
    unit.pipe = addPipe(project, unit.m1, 1, unit.wm, u"cold"_s);
    return unit;
}

// Opens the line's inlet and the washing machine's outlet.
void openAll(Simulation &simulation, const TestUnit &unit)
{
    simulation.setOpen(unit.bv, 0, true);
    simulation.setOpen(unit.m1, 1, true);
}

// A tidy unit ready for the pump: everything checked except what the test makes of the pump.
void prepare(Simulation &simulation, const TestUnit &unit)
{
    simulation.setTestMode(true);
    simulation.plugOutlets();
    simulation.attachPump({ unit.t1, u"side"_s });
}

} // namespace

class tst_pressuretest : public QObject
{
    Q_OBJECT
private slots:
    void init()
    {
        QTest::failOnWarning(); // a solve that doesn't settle warns
    }
    void modeTurnsOnAndOff();
    void plugOutletsDisconnectsTheFixtures();
    void aDisconnectedFixturesFaultDoesNotLeak();
    void pumpPortsAreThePortsNothingIsScrewedOnto();
    void attachPumpTakesOnlyAFreePort();
    void thePumpStopsItsPortPouring();
    void pumpComesOffWhenItsPortGoes();
    void meterCheck();
    void gaugesAndArrestorsCheck();
    void openPortsCheck();
    void inletCheck();
    void outletsCheck();
    void readyNeedsAllFour();
    void guardsTestTheInletsAndTheBareOutlets();
    void resetLeavesTheMode();
};

void tst_pressuretest::modeTurnsOnAndOff()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    QVERIFY(simulation.setTestMode(true));
    QVERIFY(simulation.isTestMode());
    QVERIFY(!simulation.setTestMode(true));
    QVERIFY(simulation.setTestMode(false));
    QVERIFY(!simulation.isTestMode());
}

void tst_pressuretest::plugOutletsDisconnectsTheFixtures()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    openAll(simulation, unit);
    QVERIFY(simulation.setOn(unit.wm, true));
    QVERIFY(simulation.fixtureFlow(unit.wm) > 0);
    QVERIFY(!simulation.plugOutlets());
    QVERIFY(simulation.isOn(unit.wm));
    simulation.setTestMode(true);
    QVERIFY(simulation.plugOutlets());
    QVERIFY(simulation.isPlugged());
    QVERIFY(!simulation.isOn(unit.wm));
    QCOMPARE(simulation.fixtureFlow(unit.wm), 0.0);
    QCOMPARE(simulation.lastKnock().fixture, QString());
    QVERIFY(!simulation.setOn(unit.wm, true));
    QVERIFY(simulation.setTestMode(false));
    QVERIFY(!simulation.isPlugged());
    QVERIFY(!simulation.isOn(unit.wm));
    QVERIFY(simulation.setOn(unit.wm, true));
}

void tst_pressuretest::aDisconnectedFixturesFaultDoesNotLeak()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    openAll(simulation, unit);
    simulation.setTestMode(true);
    simulation.plugOutlets();
    QVERIFY(simulation.setFault(unit.wm, FixtureFault::BurstHose));
    const auto hasFault = [&] {
        for (const Leak &leak : simulation.leaks()) {
            if (leak.key == u"fault:"_s + unit.wm)
                return true;
        }
        return false;
    };
    QVERIFY(!hasFault());
    simulation.setTestMode(false);
    QVERIFY(hasFault());
}

void tst_pressuretest::pumpPortsAreThePortsNothingIsScrewedOnto()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const QList<PortRef> expected{ { unit.t1, u"side"_s }, { unit.m1, u"outlet-2"_s } };
    QCOMPARE(simulation.pumpPorts(), expected);
}

void tst_pressuretest::attachPumpTakesOnlyAFreePort()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QVERIFY(!simulation.attachPump({ unit.t1, u"side"_s }));
    simulation.setTestMode(true);
    QVERIFY(!simulation.attachPump({ unit.t1, u"in"_s }));
    QVERIFY(simulation.attachPump({ unit.t1, u"side"_s }));
    QVERIFY(!simulation.attachPump({ unit.m1, u"outlet-2"_s }));
    QCOMPARE(simulation.pump(), (PortRef{ unit.t1, u"side"_s }));
    QCOMPARE(simulation.pumpLine(), Line::Cold);
    QVERIFY(simulation.detachPump());
    QVERIFY(!simulation.detachPump());
    QVERIFY(!simulation.pump());
}

void tst_pressuretest::thePumpStopsItsPortPouring()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    simulation.setOpen(unit.bv, 0, true);
    const QList<Pour> before = simulation.pours();
    QVERIFY(!before.isEmpty());
    QCOMPARE(before.first().id, unit.t1);
    QCOMPARE(before.first().port, u"side"_s);
    simulation.setTestMode(true);
    simulation.attachPump({ unit.t1, u"side"_s });
    QVERIFY(simulation.pours().isEmpty());
}

void tst_pressuretest::pumpComesOffWhenItsPortGoes()
{
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        simulation.setTestMode(true);
        simulation.attachPump({ unit.t1, u"side"_s });
        QVERIFY(simulation.pump());
        addAt(project, u"plug-1-2"_s, { .host = unit.t1 });
        QVERIFY(!simulation.pump());
    }
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        simulation.setTestMode(true);
        simulation.attachPump({ unit.t1, u"side"_s });
        QVERIFY(project.removePart(unit.t1));
        QVERIFY(!simulation.pump());
    }
}

void tst_pressuretest::meterCheck()
{
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project, true);
        QCOMPARE(simulation.testChecks().meters, QStringList{ unit.sp1 });
    }
    Project project(embeddedCatalog());
    Simulation simulation(project);
    testUnit(project);
    QVERIFY(simulation.testChecks().meters.isEmpty());
}

void tst_pressuretest::gaugesAndArrestorsCheck()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QVERIFY(simulation.testChecks().fitted.isEmpty());
    QVERIFY(project.removePart(unit.prvPlug));
    QVERIFY(project.removePart(unit.t2Plug));
    const QString gauge = addAt(project, u"gauge-6"_s, { .host = unit.prv });
    const QString arrestor = addAt(project, u"arrestor"_s, { .host = unit.t2 });
    QCOMPARE(simulation.testChecks().fitted, (QStringList{ gauge, arrestor }));
}

void tst_pressuretest::openPortsCheck()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QList<PortRef> expected{ { unit.t1, u"side"_s } };
    QCOMPARE(simulation.testChecks().open, expected);
    simulation.setOpen(unit.m1, 2, true);
    expected << PortRef{ unit.m1, u"outlet-2"_s };
    QCOMPARE(simulation.testChecks().open, expected);
    simulation.setOpen(unit.m1, 2, false);
    simulation.setTestMode(true);
    simulation.attachPump({ unit.t1, u"side"_s });
    QVERIFY(simulation.testChecks().open.isEmpty());
    QVERIFY(project.removePart(unit.cap));
    const QList<PortRef> bare{ { unit.m1, u"out"_s } };
    QCOMPARE(simulation.testChecks().open, bare);
}

void tst_pressuretest::inletCheck()
{
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        simulation.setTestMode(true);
        simulation.attachPump({ unit.t1, u"side"_s });
        QVERIFY(simulation.testChecks().openLines.isEmpty());
        simulation.setOpen(unit.bv, 0, true);
        QCOMPARE(simulation.testChecks().openLines, QList<Line>{ Line::Cold });
        simulation.setOpen(unit.bv, 0, false);
        const QString hotValve = add(project, u"ball-valve"_s, Line::Hot, 0);
        add(project, u"tee"_s, Line::Hot, 1);
        QVERIFY(simulation.testChecks().openLines.isEmpty());
        simulation.setOpen(hotValve, 0, true);
        QCOMPARE(simulation.testChecks().openLines, QList<Line>{ Line::Hot });
        simulation.setOpen(hotValve, 0, false);
        QVERIFY(simulation.testChecks().openLines.isEmpty());
    }
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const QString above = add(project, u"tee"_s, Line::Cold, 0);
    simulation.setTestMode(true);
    simulation.attachPump({ above, u"side"_s });
    QCOMPARE(simulation.pump(), (PortRef{ above, u"side"_s }));
    QCOMPARE(simulation.testChecks().openLines, QList<Line>{ Line::Cold });
}

void tst_pressuretest::outletsCheck()
{
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        add(project, u"ball-valve"_s, Line::Cold, 0);
        QVERIFY(simulation.testChecks().plugged);
    }
    Project project(embeddedCatalog());
    Simulation simulation(project);
    testUnit(project);
    QVERIFY(!simulation.testChecks().plugged);
    simulation.setTestMode(true);
    QVERIFY(!simulation.testChecks().plugged);
    simulation.plugOutlets();
    QVERIFY(simulation.testChecks().plugged);
}

void tst_pressuretest::readyNeedsAllFour()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project, true);
    simulation.setTestMode(true);
    simulation.plugOutlets();
    simulation.attachPump({ unit.t1, u"side"_s });
    QVERIFY(!simulation.testChecks().ready()); // the meter
    QVERIFY(project.removePart(unit.sp1));
    QVERIFY(simulation.testChecks().ready());

    QVERIFY(project.removePart(unit.prvPlug));
    const QString gauge = addAt(project, u"gauge-6"_s, { .host = unit.prv });
    QVERIFY(!simulation.testChecks().ready()); // a gauge fitted
    QVERIFY(project.removePart(gauge));
    addAt(project, u"plug-1-4"_s, { .host = unit.prv });
    QVERIFY(simulation.testChecks().ready());

    simulation.setOpen(unit.m1, 2, true);
    QVERIFY(!simulation.testChecks().ready()); // an open port
    simulation.setOpen(unit.m1, 2, false);
    QVERIFY(simulation.testChecks().ready());

    simulation.setOpen(unit.bv, 0, true);
    QVERIFY(!simulation.testChecks().ready()); // an open line
    simulation.setOpen(unit.bv, 0, false);
    QVERIFY(simulation.testChecks().ready());

    simulation.setTestMode(false);
    simulation.setTestMode(true);
    simulation.attachPump({ unit.t1, u"side"_s });
    QVERIFY(!simulation.testChecks().ready()); // the outlets
}

void tst_pressuretest::guardsTestTheInletsAndTheBareOutlets()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QVERIFY(simulation.guardsTest(unit.bv));
    QVERIFY(simulation.guardsTest(unit.m1, 2));
    QVERIFY(!simulation.guardsTest(unit.m1, 1));
    simulation.setTestMode(true);
    simulation.attachPump({ unit.m1, u"outlet-2"_s });
    QVERIFY(!simulation.guardsTest(unit.m1, 2));
    simulation.detachPump();
    const QString lower = add(project, u"ball-valve"_s, Line::Cold, 3);
    QVERIFY(!simulation.guardsTest(lower));
    QVERIFY(simulation.guardsTest(unit.bv));
}

void tst_pressuretest::resetLeavesTheMode()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(simulation.pump());
    simulation.reset();
    QVERIFY(!simulation.isTestMode());
    QVERIFY(!simulation.pump());
    QVERIFY(!simulation.isPlugged());
}

QTEST_APPLESS_MAIN(tst_pressuretest)
#include "tst_pressuretest.moc"
