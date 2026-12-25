// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/leaks.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

// Within that many bar of the hand value.
#define VERIFY_BAR(actual, expected, within) \
    QVERIFY2(std::abs((actual) - (expected)) <= (within), \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

namespace {

// The laws of the plan's global constraints, written out.
constexpr double Seep = 300; // bar per (L/min)², a wrong seal's or a damaged part's (ADR 0025)
constexpr double Tau = 120;  // s, the pipes' stretch's time constant
constexpr double BarSeconds = 60 * 0.045; // s 1 L/min takes to let out a bar of needle (45 mL)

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

// The same, pumped at the manifold's free outlet instead: the top tee gets a plug first.
void prepareAtTheManifold(Project &project, Simulation &simulation, const TestUnit &unit)
{
    addAt(project, u"plug-1-2"_s, { .host = unit.t1 });
    simulation.setTestMode(true);
    simulation.plugOutlets();
    simulation.attachPump({ unit.m1, u"outlet-2"_s });
}

// That many strokes; false if one is refused.
bool strokes(Simulation &simulation, int count)
{
    for (int stroke = 0; stroke < count; ++stroke) {
        if (!simulation.stroke())
            return false;
    }
    return true;
}

// Every seal of the joint a gasket, the plain way; false if it doesn't fit. A gasket on a thread
// seeps (F09).
bool sealWithGaskets(Project &project, const QString &key)
{
    const std::optional<Joint> joint = project.joint(key);
    return joint && joint->fits
            && project.setJointChoice(
                    key, { FittingWay::Plain, QStringList(joint->seals.size(), u"gasket"_s) });
}

QStringList leakKeys(const QList<Leak> &leaks)
{
    QStringList keys;
    for (const Leak &leak : leaks)
        keys << leak.key;
    return keys;
}

// The leak keys of the latest solve.
QStringList leakKeys(const Simulation &simulation)
{
    return leakKeys(simulation.leaks());
}

// The sections as text, each highest to 6 decimals, so that a comparison ignores the solve's
// rounding.
QString sectionsText(const QList<TestSection> &sections)
{
    QStringList lines;
    for (const TestSection &section : sections)
        lines << u"%1 to %2: %3"_s.arg(section.above, section.below)
                         .arg(section.highest, 0, 'f', 6);
    return lines.join(u"; "_s);
}

// Releases until the needle is at 0; false if that takes more than 20 releases.
bool releaseAll(Simulation &simulation)
{
    for (int release = 0; release < 20; ++release) {
        if (!simulation.release())
            return true;
    }
    return false;
}

// The whole test on the ready unit: pumped to 9, stage 1, let down to 6, stage 2. False if a
// stroke or a release is refused.
bool runTest(Simulation &simulation, const TestUnit &unit)
{
    prepare(simulation, unit);
    if (!strokes(simulation, 9))
        return false;
    simulation.step(1800);
    for (int release = 0; release < 3; ++release) {
        if (!simulation.release())
            return false;
    }
    simulation.step(1800);
    return true;
}

// Steps to that simulated time in ticks of at most that many s.
void stepTo(Simulation &simulation, double time, double tick)
{
    while (simulation.elapsed() < time - 1e-9)
        simulation.step(std::min(tick, time - simulation.elapsed()));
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
    void aUnitWithoutFixturesFeedsWithoutPlugging();
    void meterCheck();
    void gaugesAndArrestorsCheck();
    void aStrainersOwnGaugeIsNotFitted();
    void openPortsCheck();
    void inletCheck();
    void outletsCheck();
    void readyNeedsAllFour();
    void guardsTestTheInletsAndTheBareOutlets();
    void guardsTestALowerValveWithAFreeOut();
    void checksNarrowToThePumpsLine();
    void guardsTestFollowsThePumpsLine();
    void resetLeavesTheMode();
    void strokesRaiseTheNeedleABarEach();
    void strokeRefusedUntilReady();
    void releaseLowersABarAndEmptiesAtZero();
    void noPipeInReachNoStretch();
    void seepAtThePumpsPort();
    void seepBehindTheReducerDrawsThroughIt();
    void stretchBehindTheReducer();
    void stretchPumpedAtTheManifold();
    void tenthStrokeDamagesNothingEleventhDamagesTheCheckValve();
    void overpumpedBelowTheReducerDamagesTheManifold();
    void overpumpingBreaksAMetalPlasticPipe();
    void pumpOnAnOpenLineReadsTheRiser();
    void needleMovesTheSameAtEveryTick();
    void pumpFeedsOnlyOncePlugged();
    void aNeedleNeverStaysBelowZero();
    void stageOneStartsWhenTheNeedleReachesNine();
    void theStagesRunHalfAnHourEach();
    void aLeakInStageOneStartsStageTwoAtItsEnd();
    void aLeakThatStartsInStageTwoFails();
    void stagesAreTheSameAtEveryTick();
    void sectionsReportTheHighestEachHeld();
    void aPipeJoinsTheTestWhenItsValveOpens();
    void pumpedFromBelowTheCheckValveTheTopIsUntested();
    void thePumpsOwnPortIsNeverTested();
    void aLineWithoutCutsIsOneSection();
    void ratedBelowNamesThePartsTheTestWouldDamage();
    void whatDropsTheTest();
    void aStrokeAfterTheResultStartsAgain();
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

void tst_pressuretest::aUnitWithoutFixturesFeedsWithoutPlugging()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    project.removeFixture(unit.wm);
    simulation.setTestMode(true);
    QVERIFY(simulation.attachPump({ unit.t1, u"side"_s }));
    QVERIFY(simulation.testChecks().ready());
    QVERIFY(simulation.stroke());
    VERIFY_BAR(simulation.needle(), 1.0, 1e-9);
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

// Its gauge reads to 10 bar and stays on for the test; a side gauge still has to come off.
void tst_pressuretest::aStrainersOwnGaugeIsNotFitted()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const QString strainer = add(project, u"self-cleaning-strainer"_s, Line::Cold, 3);
    QVERIFY(!strainer.isEmpty());
    QVERIFY(project.removePart(unit.prvPlug));
    const QString gauge = addAt(project, u"gauge-10"_s, { .host = unit.prv });
    QVERIFY(!gauge.isEmpty());
    const QStringList fitted = simulation.testChecks().fitted;
    QVERIFY(!fitted.contains(strainer));
    QVERIFY(fitted.contains(gauge));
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
        QVERIFY(simulation.testChecks().openLines.isEmpty()); // F13 (c): the pump is on cold
        QVERIFY(simulation.detachPump());
        QCOMPARE(simulation.testChecks().openLines,
                 QList<Line>{ Line::Hot }); // no pump: whole unit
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

// F13 (c): once a pump is attached, the checks cover the pump's line only.
struct HotLine
{
    QString valve, meter, tee, gauge, manifold;
};

HotLine addHotLine(Project &project)
{
    HotLine hot;
    hot.valve = add(project, u"ball-valve"_s, Line::Hot, 0);
    hot.meter = add(project, u"meter"_s, Line::Hot, 1);
    hot.tee = add(project, u"tee"_s, Line::Hot, 2);
    hot.gauge = addAt(project, u"gauge-10"_s, { .host = hot.tee });
    hot.manifold = addAt(project, u"manifold-2"_s, { .line = Line::Hot, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Hot });
    return hot;
}

void tst_pressuretest::checksNarrowToThePumpsLine()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project, true);
    const HotLine hot = addHotLine(project);
    simulation.setTestMode(true);
    // A free open outlet on each line is an open port for check 2.
    simulation.setOpen(unit.m1, 2, true);
    simulation.setOpen(hot.manifold, 2, true);
    // partIds() order: the cold line, then the hot one.
    QCOMPARE(simulation.testChecks().meters, (QStringList{ unit.sp1, hot.meter })); // no pump
    QVERIFY(simulation.attachPump({ unit.t1, u"side"_s }));
    QCOMPARE(simulation.testChecks().meters, QStringList{ unit.sp1 });
    QVERIFY(!simulation.testChecks().fitted.contains(hot.gauge));
    QVERIFY(simulation.testChecks().open.contains(PortRef{ unit.m1, u"outlet-2"_s }));
    QVERIFY(std::ranges::none_of(simulation.testChecks().open,
                                 [&](const PortRef &port) { return port.id == hot.manifold; }));
    simulation.setOpen(hot.valve, 0, true);
    QVERIFY(!simulation.testChecks().openLines.contains(Line::Hot));
    simulation.setOpen(hot.valve, 0, false);

    // Pumped on the hot tee, the cold meter no longer counts.
    QVERIFY(simulation.detachPump());
    QVERIFY(project.removePart(hot.gauge));
    QVERIFY(simulation.attachPump({ hot.tee, u"side"_s }));
    QCOMPARE(simulation.testChecks().meters, QStringList{ hot.meter });
    QVERIFY(std::ranges::any_of(simulation.testChecks().open,
                                [&](const PortRef &port) { return port.id == hot.manifold; }));
    QVERIFY(!simulation.testChecks().open.contains(PortRef{ unit.m1, u"outlet-2"_s }));
}

void tst_pressuretest::guardsTestFollowsThePumpsLine()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const HotLine hot = addHotLine(project);
    simulation.setTestMode(true);
    simulation.plugOutlets();
    QVERIFY(simulation.attachPump({ unit.t1, u"side"_s }));
    QVERIFY(simulation.stroke());
    QVERIFY(simulation.needle() > 0);
    QVERIFY(simulation.guardsTest(unit.bv));
    QVERIFY(!simulation.guardsTest(hot.valve));
    QVERIFY(!simulation.guardsTest(hot.manifold, 1)); // a hot outlet with no pipe
    QVERIFY(simulation.guardsTest(unit.m1, 2));       // a cold one still guards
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

// Ruling R13: a valve lower in the line whose out is free keeps the pump's water in, as check 2
// counts it, unless the pump is on that out.
void tst_pressuretest::guardsTestALowerValveWithAFreeOut()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const QString inlet = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString tee = add(project, u"tee"_s, Line::Cold, 1);
    const QString lower = add(project, u"ball-valve"_s, Line::Cold, 2);
    simulation.setTestMode(true);
    QVERIFY(simulation.attachPump({ tee, u"side"_s }));
    QVERIFY(strokes(simulation, 9));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    QVERIFY(simulation.guardsTest(inlet));
    QVERIFY(simulation.guardsTest(lower));
    QVERIFY(releaseAll(simulation));
    QVERIFY(simulation.detachPump());
    QVERIFY(simulation.attachPump({ lower, u"out"_s }));
    QVERIFY(!simulation.guardsTest(lower));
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

void tst_pressuretest::strokesRaiseTheNeedleABarEach()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    QCOMPARE(simulation.needle(), 9.0);
    VERIFY_BAR(simulation.pressure(unit.bv, u"out"_s), 9.0, 1e-9);
    VERIFY_BAR(simulation.pressure(unit.cv, u"in"_s), 9.0, 1e-9);
    VERIFY_BAR(simulation.pressure(unit.prv, u"out"_s), 3.0, 1e-9); // its set point
    VERIFY_BAR(simulation.pressure(unit.bv, u"in"_s), 4.0, 1e-9);   // the riser, untouched
}

void tst_pressuretest::strokeRefusedUntilReady()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project, true);
    prepare(simulation, unit);
    QVERIFY(!simulation.stroke());
    QCOMPARE(simulation.needle(), 0.0);
    QVERIFY(project.removePart(unit.sp1)); // the line closes up without its meter
    QVERIFY(simulation.stroke());
    QCOMPARE(simulation.needle(), 1.0);
}

void tst_pressuretest::releaseLowersABarAndEmptiesAtZero()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(simulation.setOpen(unit.m1, 1, true)); // its pipe is in reach behind the reducer
    QVERIFY(strokes(simulation, 9));
    simulation.step(300);
    const double before = simulation.needle();
    QVERIFY(simulation.release());
    QCOMPARE(before - simulation.needle(), 1.0);
    int releases = 0;
    while (releases < 20 && simulation.release())
        ++releases;
    QVERIFY(releases < 20);
    QVERIFY(simulation.needle() == 0);
    QVERIFY(!simulation.holdsPressure());
    simulation.step(600);
    QVERIFY(simulation.needle() == 0); // the stretch was let out too
}

void tst_pressuretest::noPipeInReachNoStretch()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    simulation.step(600);
    QVERIFY2(simulation.needle() == 9, qPrintable(QString::number(simulation.needle(), 'g', 17)));
}

void tst_pressuretest::seepAtThePumpsPort()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const QString key = unit.bv + u'|' + unit.t1; // it seeps from t1's in, the pump's node
    QVERIFY(sealWithGaskets(project, key));
    prepare(simulation, unit);
    QVERIFY(simulation.leaks().isEmpty());
    QVERIFY(strokes(simulation, 9));
    QCOMPARE(leakKeys(simulation), QStringList{ u"joint:"_s + key });
    VERIFY_BAR(simulation.leaks().first().flow, std::sqrt(9 / Seep), 1e-9);
    simulation.step(0.1);
    VERIFY_BAR(simulation.needle(), 9 - 0.1 * std::sqrt(9 / Seep) / BarSeconds, 1e-6); // 8.993585
    // √needle falls at a steady 1 / (2 · BarSeconds · √300) per s: from 3 to 0 in about 281 s.
    simulation.step(269.9);
    QVERIFY(simulation.needle() > 0);
    simulation.step(12);
    QVERIFY(simulation.needle() == 0);
    QVERIFY(!simulation.holdsPressure());
}

void tst_pressuretest::seepBehindTheReducerDrawsThroughIt()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const QString key = unit.t2 + u'|' + unit.m1;
    QVERIFY(sealWithGaskets(project, key));
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    QCOMPARE(leakKeys(simulation), QStringList{ u"joint:"_s + key });
    simulation.step(0.1);
    // The reducer holds the seep at 3 bar.
    VERIFY_BAR(simulation.needle(), 9 - 0.1 * std::sqrt(3 / Seep) / BarSeconds, 1e-6); // 8.996296
}

void tst_pressuretest::stretchBehindTheReducer()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(simulation.setOpen(unit.m1, 1, true));
    QVERIFY(strokes(simulation, 9));
    simulation.step(300);
    // The pipe sits at the reducer's 3 bar: the stretch moves toward 0.3 bar of needle.
    VERIFY_BAR(simulation.needle(), 9 - 0.3 * (1 - std::exp(-300 / Tau)), 1e-6); // 8.724625
    QVERIFY(simulation.stroke());
    VERIFY_BAR(simulation.needle(), 10 - 0.3 * (1 - std::exp(-300 / Tau)), 1e-6); // 9.724625
    simulation.step(1500);
    VERIFY_BAR(simulation.needle(), 10 - 0.3 * (1 - std::exp(-1800 / Tau)), 1e-6); // 9.7
}

void tst_pressuretest::stretchPumpedAtTheManifold()
{
    // The pipe sits at the needle: with s the stretch, ds/dt = (0.1 · (9 − s) − s) / Tau, so the
    // needle settles at 9 / 1.1 with a time constant of Tau / 1.1.
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        prepareAtTheManifold(project, simulation, unit);
        QVERIFY(simulation.setOpen(unit.m1, 2, true));
        QVERIFY(simulation.setOpen(unit.m1, 1, true));
        QVERIFY(strokes(simulation, 9));
        simulation.step(300);
        VERIFY_BAR(simulation.needle(), 9 - 0.9 / 1.1 * (1 - std::exp(-300 * 1.1 / Tau)),
                   0.005); // 8.2341
        simulation.step(1500);
        VERIFY_BAR(simulation.needle(), 9 / 1.1, 0.005);
    }
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepareAtTheManifold(project, simulation, unit);
    QVERIFY(simulation.setOpen(unit.m1, 2, true));
    QVERIFY(simulation.setOpen(unit.m1, 1, true));
    QVERIFY(strokes(simulation, 9));
    simulation.step(300);
    QVERIFY(simulation.stroke()); // the needle and the stretch now hold 10 bar between them
    simulation.step(1500);
    VERIFY_BAR(simulation.needle(), 10 / 1.1, 0.005);
}

void tst_pressuretest::tenthStrokeDamagesNothingEleventhDamagesTheCheckValve()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 10));
    QCOMPARE(simulation.damagePressure(unit.cv), 0.0); // rated 10 bar: damage is strictly above
    QVERIFY(simulation.leaks().isEmpty());
    QVERIFY(simulation.stroke());
    VERIFY_BAR(simulation.damagePressure(unit.cv), 11.0, 1e-9);
    QVERIFY(leakKeys(simulation).contains(u"damage:"_s + unit.cv));
}

void tst_pressuretest::overpumpedBelowTheReducerDamagesTheManifold()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepareAtTheManifold(project, simulation, unit);
    QVERIFY(simulation.setOpen(unit.m1, 2, true));
    QVERIFY(strokes(simulation, 11));
    VERIFY_BAR(simulation.damagePressure(unit.m1), 11.0, 1e-9);
    QCOMPARE(simulation.damagePressure(unit.cv), 0.0); // the reducer shut against the pump
}

void tst_pressuretest::overpumpingBreaksAMetalPlasticPipe()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    Pipe pipe = *project.pipe(unit.pipe);
    pipe.system = u"mp-16"_s;
    QVERIFY(project.updatePipe(pipe));
    prepareAtTheManifold(project, simulation, unit);
    QVERIFY(simulation.setOpen(unit.m1, 2, true));
    QVERIFY(simulation.setOpen(unit.m1, 1, true));
    QVERIFY(strokes(simulation, 10));
    QCOMPARE(simulation.broken(), QStringList{}); // both rated 10 bar
    QVERIFY(simulation.stroke());
    QCOMPARE(simulation.broken(), (QStringList{ unit.pipe, unit.m1 }));
    const TestResult result = simulation.testResult();
    QCOMPARE(leakKeys(result.leaks),
             (QStringList{ u"damage:"_s + unit.pipe, u"damage:"_s + unit.m1 }));
    QVERIFY(!result.passed());
}

void tst_pressuretest::pumpOnAnOpenLineReadsTheRiser()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(simulation.setOpen(unit.bv, 0, true));
    VERIFY_BAR(simulation.needle(), 4.0, 1e-9);
    QVERIFY(!simulation.holdsPressure()); // edits stay free: the pump holds no water of its own
    QVERIFY(!simulation.stroke());
    QVERIFY(simulation.setOpen(unit.bv, 0, false));
    QCOMPARE(simulation.needle(), 0.0);
}

void tst_pressuretest::needleMovesTheSameAtEveryTick()
{
    // The needle after that many ticks of that many seconds, on the unit with the seep behind the
    // reducer and a pipe in reach; -1 if the unit can't be pumped.
    const auto needleAfter = [](int ticks, double tick) {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        const bool sealed = sealWithGaskets(project, unit.t2 + u'|' + unit.m1);
        prepare(simulation, unit);
        if (!sealed || !simulation.setOpen(unit.m1, 1, true) || !strokes(simulation, 9))
            return -1.0;
        for (int i = 0; i < ticks; ++i)
            simulation.step(tick);
        return simulation.needle();
    };
    const double whole = needleAfter(1, 600);
    QVERIFY(whole >= 0);
    VERIFY_BAR(needleAfter(12000, 0.05), whole, 1e-6);
    VERIFY_BAR(needleAfter(200, 3), whole, 1e-6);
    const double falling = needleAfter(1, 300); // still moving
    QVERIFY(falling > 0);
    VERIFY_BAR(needleAfter(6000, 0.05), falling, 1e-6);
    VERIFY_BAR(needleAfter(100, 3), falling, 1e-6);
}

void tst_pressuretest::pumpFeedsOnlyOncePlugged()
{
    // A kitchen mixer on both lines, running before the outlets are plugged: the hot riser's water
    // reaches the cold line below its check valve.
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const QString hotValve = add(project, u"ball-valve"_s, Line::Hot, 0);
    const QString hotManifold = addAt(project, u"manifold-2"_s, { .line = Line::Hot, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Hot });
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 400 });
    addPipe(project, unit.m1, 2, mixer, u"cold"_s);
    addPipe(project, hotManifold, 1, mixer, u"hot"_s);
    QVERIFY(simulation.setOpen(hotValve, 0, true));
    QVERIFY(simulation.setOpen(hotManifold, 1, true));
    QVERIFY(simulation.setOpen(unit.m1, 2, true));
    simulation.setTestMode(true);
    QVERIFY(simulation.setOn(mixer, true));
    QVERIFY(simulation.attachPump({ unit.t1, u"side"_s }));
    QVERIFY(simulation.fixtureFlow(mixer) > 0);
    QSignalSpy solves(&simulation, &Simulation::solved);
    simulation.step(60);
    QVERIFY2(solves.count() < 100, qPrintable(QString::number(solves.count())));
    QCOMPARE(simulation.needle(), simulation.pressure(unit.t1, u"side"_s));
    QVERIFY(!simulation.holdsPressure());

    QVERIFY(simulation.plugOutlets());
    QCOMPARE(simulation.needle(), 0.0);
    QVERIFY(simulation.setOpen(
            hotValve, 0, false)); // shut too, though since F13 only the cold line's checks count
    QVERIFY(simulation.stroke());
    QCOMPARE(simulation.needle(), 1.0);
    solves.clear();
    simulation.step(60);
    QVERIFY2(solves.count() < 100, qPrintable(QString::number(solves.count())));
}

void tst_pressuretest::aNeedleNeverStaysBelowZero()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QVERIFY(sealWithGaskets(project, unit.bv + u'|' + unit.t1));
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    // The seep takes the needle to just above 1 bar, inside a moment; a release leaves it less
    // than a NeedleStep, which its next moment would take below 0 in about 3.6 s.
    simulation.step(170);
    for (int tick = 0; tick < 10000 && simulation.needle() > 1.006; ++tick)
        simulation.step(0.01);
    QVERIFY(simulation.needle() > 1.001 && simulation.needle() <= 1.006);
    QVERIFY(simulation.release());
    QVERIFY(simulation.needle() > 1e-9 && simulation.needle() < 0.01);
    for (int tick = 0; tick < 8; ++tick) {
        simulation.step(0.5);
        QVERIFY2(simulation.needle() >= 0, qPrintable(QString::number(simulation.needle())));
    }
    QVERIFY(simulation.setOpen(unit.m1, 1, true)); // a solve inside the moment
    QVERIFY(simulation.needle() == 0);
    QVERIFY(!simulation.holdsPressure());
    QVERIFY(strokes(simulation, 9));
    VERIFY_BAR(simulation.needle(), 9.0, 1e-9);
}

void tst_pressuretest::stageOneStartsWhenTheNeedleReachesNine()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QCOMPARE(simulation.testStage(), TestStage::None);
    QVERIFY(strokes(simulation, 8));
    QCOMPARE(simulation.testStage(), TestStage::Pumping);
    QVERIFY(simulation.stroke());
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    QCOMPARE(simulation.stageTimeLeft(), 1800.0);
    simulation.step(1000);
    QCOMPARE(simulation.stageTimeLeft(), 800.0);
}

void tst_pressuretest::theStagesRunHalfAnHourEach()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QSignalSpy done(&simulation, &Simulation::testDone);
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    simulation.step(1800);
    QCOMPARE(simulation.testStage(), TestStage::Lowering);
    QCOMPARE(simulation.stageTimeLeft(), 0.0);
    QVERIFY(simulation.release());
    QVERIFY(simulation.release());
    VERIFY_BAR(simulation.needle(), 7.0, 1e-9);
    QCOMPARE(simulation.testStage(), TestStage::Lowering);
    QVERIFY(simulation.release());
    VERIFY_BAR(simulation.needle(), 6.0, 1e-9);
    QCOMPARE(simulation.testStage(), TestStage::Working);
    QCOMPARE(simulation.stageTimeLeft(), 1800.0);
    simulation.step(1799.9);
    QCOMPARE(simulation.testStage(), TestStage::Working);
    QCOMPARE(done.count(), 0);
    simulation.step(0.1);
    QCOMPARE(simulation.testStage(), TestStage::Done);
    QCOMPARE(done.count(), 1);
    QVERIFY(simulation.testResult().passed());
}

void tst_pressuretest::aLeakInStageOneStartsStageTwoAtItsEnd()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    const QString key = unit.bv + u'|' + unit.t1;
    QVERIFY(sealWithGaskets(project, key));
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    simulation.step(1800);
    QCOMPARE(simulation.needle(), 0.0); // the seep let it all out in about 281 s
    QCOMPARE(simulation.testStage(), TestStage::Working);
    QCOMPARE(simulation.stageTimeLeft(), 1800.0);
    simulation.step(1800);
    QCOMPARE(simulation.testStage(), TestStage::Done);
    const TestResult result = simulation.testResult();
    QVERIFY(!result.passed());
    QCOMPARE(leakKeys(result.leaks), QStringList{ u"joint:"_s + key });
}

void tst_pressuretest::aLeakThatStartsInStageTwoFails()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    simulation.step(1800);
    for (int release = 0; release < 3; ++release)
        QVERIFY(simulation.release());
    VERIFY_BAR(simulation.needle(), 6.0, 1e-9);
    QCOMPARE(simulation.testStage(), TestStage::Working);
    QVERIFY(strokes(simulation, 5));
    VERIFY_BAR(simulation.damagePressure(unit.cv), 11.0, 1e-9);
    simulation.step(1800);
    QCOMPARE(simulation.testStage(), TestStage::Done);
    const TestResult result = simulation.testResult();
    QVERIFY(leakKeys(result.leaks).contains(u"damage:"_s + unit.cv));
    QVERIFY(!result.passed());
}

void tst_pressuretest::stagesAreTheSameAtEveryTick()
{
    // One unit with the seep behind the reducer and a pipe in reach, three simulations of it:
    // stepped whole, in 0.05 s ticks and in 3 s ticks. The seep empties the needle long before
    // stage 1 ends at 1800 s, so stage 2 starts there and ends at 3600 s.
    Project project(embeddedCatalog());
    const TestUnit unit = testUnit(project);
    QVERIFY(sealWithGaskets(project, unit.t2 + u'|' + unit.m1));
    Simulation whole(project);
    Simulation fine(project);
    Simulation coarse(project);
    const std::array<std::pair<Simulation *, double>, 3> copies{
        { { &whole, 1e9 }, { &fine, 0.05 }, { &coarse, 3 } }
    };
    for (const auto &[simulation, tick] : copies) {
        prepare(*simulation, unit);
        QVERIFY(simulation->setOpen(unit.m1, 1, true));
        QVERIFY(strokes(*simulation, 9));
    }
    const std::array<std::tuple<double, TestStage, double>, 3> expected{
        { { 1799, TestStage::Holding, 1 },
          { 1801, TestStage::Working, 1799 },
          { 3601, TestStage::Done, 0 } }
    };
    for (const auto &[time, stage, left] : expected) {
        for (const auto &[simulation, tick] : copies)
            stepTo(*simulation, time, tick);
        QCOMPARE(whole.testStage(), stage);
        VERIFY_BAR(whole.stageTimeLeft(), left, 1e-6);
        for (const Simulation *other : { &fine, &coarse }) {
            QCOMPARE(other->testStage(), whole.testStage());
            VERIFY_BAR(other->needle(), whole.needle(), 1e-6);
            VERIFY_BAR(other->stageTimeLeft(), whole.stageTimeLeft(), 1e-6);
        }
    }
}

void tst_pressuretest::sectionsReportTheHighestEachHeld()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QCOMPARE(sectionsText(simulation.testResult().sections),
             sectionsText({ { QString(), unit.cv, 0 },
                            { unit.cv, unit.prv, 0 },
                            { unit.prv, QString(), 0 } })); // nothing pumped yet
    QVERIFY(strokes(simulation, 9));
    const QString held = sectionsText({ { QString(), unit.cv, 9.0 },
                                        { unit.cv, unit.prv, 9.0 },
                                        { unit.prv, QString(), 3.0 } }); // the reducer's set point
    QCOMPARE(sectionsText(simulation.testResult().sections), held);
    for (int release = 0; release < 4; ++release)
        QVERIFY(simulation.release());
    VERIFY_BAR(simulation.needle(), 5.0, 1e-9);
    const TestResult result = simulation.testResult();
    QCOMPARE(sectionsText(result.sections), held);
    QVERIFY(result.untestedParts.isEmpty());
    QCOMPARE(result.untestedPipes, QStringList{ unit.pipe }); // outlet 1 is shut
}

void tst_pressuretest::aPipeJoinsTheTestWhenItsValveOpens()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepare(simulation, unit);
    QVERIFY(strokes(simulation, 9));
    QCOMPARE(simulation.testResult().untestedPipes, QStringList{ unit.pipe });
    QVERIFY(simulation.setOpen(unit.m1, 1, true));
    QVERIFY(simulation.testResult().untestedPipes.isEmpty());
}

void tst_pressuretest::pumpedFromBelowTheCheckValveTheTopIsUntested()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepareAtTheManifold(project, simulation, unit);
    QVERIFY(simulation.setOpen(unit.m1, 2, true));
    QVERIFY(strokes(simulation, 9));
    const TestResult result = simulation.testResult();
    // The reducer passed the pump's water up until its outlet went above its set point, then shut
    // against it; the check valve passed none of it.
    QCOMPARE(sectionsText(result.sections),
             sectionsText({ { QString(), unit.cv, 0 },
                            { unit.cv, unit.prv, 3.0 },
                            { unit.prv, QString(), 9.0 } }));
    const PlacedPart *plug = project.sidePart(unit.t1);
    QVERIFY(plug);
    QCOMPARE(result.untestedParts, (QStringList{ unit.bv, unit.t1, plug->id, unit.f1, unit.sp1 }));
}

// Ruling R12: the pump's own port never counts as tested, only the ports its water reaches beyond
// it. On a shut outlet it reaches none, so the line stays untested, with a seep below the reducer
// or without one.
void tst_pressuretest::thePumpsOwnPortIsNeverTested()
{
    for (const bool seep : { false, true }) {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        if (seep)
            QVERIFY(sealWithGaskets(project, unit.t2 + u'|' + unit.m1));
        prepareAtTheManifold(project, simulation, unit);
        QVERIFY(!simulation.isOpen(unit.m1, 2));
        QVERIFY(strokes(simulation, 9));
        simulation.step(HoldSeconds);
        for (int release = 0; release < 3; ++release)
            QVERIFY(simulation.release());
        simulation.step(HoldSeconds);
        QCOMPARE(simulation.testStage(), TestStage::Done);
        const TestResult result = simulation.testResult();
        QCOMPARE(sectionsText(result.sections),
                 sectionsText({ { QString(), unit.cv, 0 },
                                { unit.cv, unit.prv, 0 },
                                { unit.prv, QString(), 0 } }));
        QVERIFY2(result.untestedParts.contains(unit.m1), seep ? "with a seep" : "without a seep");
    }
}

void tst_pressuretest::aLineWithoutCutsIsOneSection()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    add(project, u"ball-valve"_s, Line::Hot, 0);
    const QString tee = add(project, u"tee"_s, Line::Hot, 1);
    addAt(project, u"manifold-2"_s, { .line = Line::Hot, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Hot });
    simulation.setTestMode(true);
    QVERIFY(simulation.plugOutlets());
    QVERIFY(simulation.attachPump({ tee, u"side"_s }));
    QVERIFY(strokes(simulation, 9));
    const TestResult result = simulation.testResult();
    QCOMPARE(result.line, Line::Hot);
    QCOMPARE(sectionsText(result.sections), sectionsText({ { QString(), QString(), 9.0 } }));
}

void tst_pressuretest::ratedBelowNamesThePartsTheTestWouldDamage()
{
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        QVERIFY(simulation.ratedBelow(11.0).isEmpty()); // no pump
        prepare(simulation, unit);
        QVERIFY(simulation.ratedBelow(9.0).isEmpty());
        QVERIFY(simulation.ratedBelow(10.0).isEmpty()); // rated 10 bar: damage is strictly above
        QCOMPARE(simulation.ratedBelow(11.0),
                 (QStringList{ unit.f1 + u'|' + unit.sp1, unit.sp1 + u'|' + unit.cv, unit.cv }));
        QCOMPARE(simulation.damagePressure(unit.cv), 0.0);
        QVERIFY(simulation.leaks().isEmpty());
    }
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    prepareAtTheManifold(project, simulation, unit);
    QVERIFY(simulation.setOpen(unit.m1, 2, true));
    QCOMPARE(simulation.ratedBelow(11.0), QStringList{ unit.m1 }); // the reducer shuts against it
    QCOMPARE(simulation.damagePressure(unit.m1), 0.0);
}

void tst_pressuretest::whatDropsTheTest()
{
    using Drop = std::function<bool(Project &, Simulation &, const TestUnit &)>;
    const QList<std::pair<const char *, Drop>> drops{
        { "a joint's choice",
          [](Project &project, Simulation &, const TestUnit &unit) {
              return sealWithGaskets(project, unit.bv + u'|' + unit.t1);
          } },
        { "the inlet opened",
          [](Project &, Simulation &simulation, const TestUnit &unit) {
              return simulation.setOpen(unit.bv, 0, true);
          } },
        { "the pump taken off",
          [](Project &, Simulation &simulation, const TestUnit &) {
              return simulation.detachPump();
          } },
        { "the mode left",
          [](Project &, Simulation &simulation, const TestUnit &) {
              return simulation.setTestMode(false);
          } },
        { "reset",
          [](Project &, Simulation &simulation, const TestUnit &) {
              simulation.reset();
              return true;
          } },
    };
    for (const auto &[name, drop] : drops) {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TestUnit unit = testUnit(project);
        QVERIFY2(runTest(simulation, unit) && releaseAll(simulation), name);
        QVERIFY2(simulation.testStage() == TestStage::Done, name);
        QVERIFY2(simulation.testResult().passed(), name);
        QVERIFY2(drop(project, simulation, unit), name);
        QVERIFY2(simulation.testStage() == TestStage::None, name);
        const TestResult result = simulation.testResult();
        QVERIFY2(result.leaks.isEmpty(), name);
        const auto untested = [](const TestSection &section) { return section.highest == 0; };
        QVERIFY2(std::ranges::all_of(result.sections, untested), name);
    }
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QVERIFY(runTest(simulation, unit) && releaseAll(simulation));
    QVERIFY(simulation.setOpen(unit.m1, 1, true)); // piped: no check unticks
    QCOMPARE(simulation.testStage(), TestStage::Done);
}

void tst_pressuretest::aStrokeAfterTheResultStartsAgain()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const TestUnit unit = testUnit(project);
    QVERIFY(runTest(simulation, unit));
    QCOMPARE(simulation.testStage(), TestStage::Done);
    const double before = simulation.needle();
    QVERIFY(simulation.stroke());
    VERIFY_BAR(simulation.needle() - before, 1.0, 1e-9);
    QCOMPARE(simulation.testStage(), TestStage::Pumping);
    QCOMPARE(simulation.stageTimeLeft(), 0.0);
    // The record starts again from this stroke: 6.0 + 1.0, not the test's 9.0.
    QCOMPARE(sectionsText(simulation.testResult().sections),
             sectionsText({ { QString(), unit.cv, 7.0 },
                            { unit.cv, unit.prv, 7.0 },
                            { unit.prv, QString(), 3.0 } }));
}

QTEST_APPLESS_MAIN(tst_pressuretest)
#include "tst_pressuretest.moc"
