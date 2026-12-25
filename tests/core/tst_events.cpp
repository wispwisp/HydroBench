// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

using namespace Qt::StringLiterals;

// Within 1e-3 bar or L/min of the hand value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-3, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

// Within 1e-6 L of the hand value.
#define VERIFY_LITRES(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-6, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

namespace {

// The laws of the plan's global constraints, written out: bar per (L/min)².
double lossR(double zeta, double boreMm) // ζ·ρ/(2A²)
{
    const double area = std::numbers::pi * (boreMm / 2000) * (boreMm / 2000);
    return zeta * 500 / (3.6e14 * area * area);
}

double zeta15(double z) // R of a part's ζ, which refers to a 15 mm bore
{
    return lossR(z, 15);
}

double pipeR(double lengthM, double innerMm)
{
    return 0.03 * (lengthM / (innerMm / 1000)) * lossR(1, innerMm);
}

double orificeR(double designFlow) // a fixture gives its design flow at 1.96 bar
{
    return 1.96 / (designFlow * designFlow);
}

double spike(double flow, double innerMm) // bar: ρ·a·v, v the flow over the bore's area
{
    const double area = std::numbers::pi * (innerMm / 2000) * (innerMm / 2000);
    return 1000 * 480 * (flow / 60000) / area / 100000;
}

constexpr double MachineFlow = 12;   // L/min, the washing machine's design flow
const double bv = zeta15(0.3);       // an open ball valve
const double outletR = zeta15(11);   // a manifold section's open outlet
const double pipe8 = pipeR(8, 14.4); // 8 m of PPR 20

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

struct SectionLine
{
    QString valve, section;
};

// A ball valve and a manifold-2 with a cap.
SectionLine sectionLine(Project &project, Line line)
{
    SectionLine built;
    built.valve = add(project, u"ball-valve"_s, line, 0);
    built.section = addAt(project, u"manifold-2"_s, { .line = line, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = line });
    return built;
}

struct MachineUnit : SectionLine
{
    QString machine;
};

// A cold sectionLine with a washing machine piped from outlet 1 with 8 m of PPR 20; the valve and
// the outlet open, the machine off.
MachineUnit machineUnit(Project &project, Simulation &simulation)
{
    MachineUnit unit{ sectionLine(project, Line::Cold), {} };
    unit.machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    addPipe(project, unit.section, 1, unit.machine, u"cold"_s);
    simulation.setOpen(unit.valve, 0, true);
    simulation.setOpen(unit.section, 1, true);
    return unit;
}

struct MixerUnit
{
    QString coldValve, coldMeter, mixer;
};

// On each line a ball valve, a meter and a manifold-2 with a cap; a kitchen mixer piped from
// outlet 1 of each; everything open, the mixer off.
MixerUnit mixerUnit(Project &project, Simulation &simulation)
{
    MixerUnit unit;
    unit.mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    for (const Line line : { Line::Cold, Line::Hot }) {
        const SectionLine built = sectionLine(project, line);
        const QString meter = add(project, u"meter"_s, line, 1);
        addPipe(project, built.section, 1, unit.mixer, line == Line::Cold ? u"cold"_s : u"hot"_s);
        simulation.setOpen(built.valve, 0, true);
        simulation.setOpen(built.section, 1, true);
        if (line == Line::Cold) {
            unit.coldValve = built.valve;
            unit.coldMeter = meter;
        }
    }
    return unit;
}

struct MachineLine
{
    QStringList parts; // the line parts, top to bottom
    QString section, cap, machine, pipe;
};

// The given line parts on the cold line top to bottom, then a manifold-2 with a cap, and a washing
// machine piped from outlet 1 with 8 m of the system; every valve on the way and outlet 1 open, the
// machine off.
MachineLine machineLine(Project &project, Simulation &simulation, const QStringList &parts,
                        const QString &system = u"ppr-20"_s)
{
    MachineLine built;
    for (const QString &type : parts)
        built.parts << add(project, type, Line::Cold, int(built.parts.size()));
    built.section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    built.cap = addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    built.machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    built.pipe = addPipe(project, built.section, 1, built.machine, u"cold"_s, 8, system);
    for (const QString &id : built.parts)
        simulation.setOpen(id, 0, true);
    simulation.setOpen(built.section, 1, true);
    return built;
}

QStringList sorted(QStringList ids)
{
    ids.sort();
    return ids;
}

QStringList reach(const LineKnock &knock) // the parts that felt it, sorted
{
    return sorted(knock.felt.keys());
}

bool hasLeak(const Simulation &simulation, const QString &key)
{
    return std::ranges::any_of(simulation.leaks(),
                               [&](const Leak &leak) { return leak.key == key; });
}

bool hasBackflow(const Simulation &simulation, Line line)
{
    return simulation.conditions().contains({ Condition::Kind::Backflow, riserId(line) });
}

bool hasEventCondition(const Simulation &simulation, Condition::Kind kind)
{
    return simulation.conditions().contains({ kind, QString() });
}

// Steps a minute at a time until the part has caught more than the litres; false if that takes
// more than eight simulated hours.
bool clogPast(Simulation &simulation, const QString &id, double litres)
{
    while (simulation.caught(id) <= litres) {
        if (simulation.elapsed() >= 8 * 3600)
            return false;
        simulation.step(60);
    }
    return true;
}

// Steps a minute at a time until the part has taken in more than the litres of dirty water; false
// if that takes more than eight simulated hours.
bool foulPast(Simulation &simulation, const QString &id, double litres)
{
    while (simulation.fouling(id) <= litres) {
        if (simulation.elapsed() >= 8 * 3600)
            return false;
        simulation.step(60);
    }
    return true;
}

// Steps a minute at a time until the meter has counted more than the litres; false if that takes
// more than eight simulated hours.
bool meterPast(Simulation &simulation, const QString &meter, double litres)
{
    while (simulation.meterLitres(meter) <= litres) {
        if (simulation.elapsed() >= 8 * 3600)
            return false;
        simulation.step(60);
    }
    return true;
}

// machineLine's line with a plug in every side port, so that nothing pours.
MachineLine pluggedLine(Project &project, Simulation &simulation, const QStringList &parts)
{
    MachineLine built = machineLine(project, simulation, parts);
    for (const QString &id : std::as_const(built.parts)) {
        if (project.catalog().part(project.part(id)->type)->port(u"side"_s))
            addAt(project, u"plug-1-4"_s, { .host = id });
    }
    return built;
}

const QStringList PistonLine{ u"ball-valve"_s, u"piston-reducer"_s, u"y-strainer"_s, u"meter"_s };

} // namespace

class TestEvents : public QObject
{
    Q_OBJECT
private slots:
    void nightPressureRaisesBothRisers()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const SectionLine cold = sectionLine(project, Line::Cold);
        const SectionLine hot = sectionLine(project, Line::Hot);
        VERIFY_NEAR(simulation.pressure(cold.valve, u"in"_s), 4.0);
        VERIFY_NEAR(simulation.pressure(hot.valve, u"in"_s), 4.0);
        QVERIFY(simulation.setNightPressure(true));
        QVERIFY(simulation.isNightPressure());
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 7.5);
        VERIFY_NEAR(simulation.riserPressure(Line::Hot), 7.5);
        VERIFY_NEAR(simulation.pressure(cold.valve, u"in"_s), 7.5);
        VERIFY_NEAR(simulation.pressure(hot.valve, u"in"_s), 7.5);
        QVERIFY(!simulation.setNightPressure(true));
        QVERIFY(simulation.setNightPressure(false));
        QVERIFY(!simulation.isNightPressure());
        VERIFY_NEAR(simulation.pressure(cold.valve, u"in"_s), 4.0);
        VERIFY_NEAR(simulation.pressure(hot.valve, u"in"_s), 4.0);
    }

    void pressureDropLowersTheColdRiser()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        sectionLine(project, Line::Cold);
        sectionLine(project, Line::Hot);
        QVERIFY(simulation.setPressureDrop(true));
        QVERIFY(simulation.isPressureDrop());
        QVERIFY(!simulation.setPressureDrop(true));
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 1.5);
        VERIFY_NEAR(simulation.riserPressure(Line::Hot), 4.0);
        QVERIFY(simulation.setNightPressure(true));
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 1.5);
        VERIFY_NEAR(simulation.riserPressure(Line::Hot), 7.5);
    }

    void endingTheDropKeepsTheNight()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const SectionLine cold = sectionLine(project, Line::Cold);
        sectionLine(project, Line::Hot);
        QVERIFY(simulation.setNightPressure(true));
        QVERIFY(simulation.setPressureDrop(true));
        QVERIFY(simulation.setPressureDrop(false));
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 7.5);
        VERIFY_NEAR(simulation.riserPressure(Line::Hot), 7.5);
        VERIFY_NEAR(simulation.pressure(cold.valve, u"in"_s), 7.5);
    }

    void dayPressureStaysUnderTheEvents()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 3.2);
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 3.2);
        QVERIFY(simulation.setNightPressure(true));
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 7.5);
        QVERIFY(simulation.setNightPressure(false));
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 3.2);
    }

    void eventsAreConditionsWhileOn()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        QVERIFY(simulation.setNightPressure(true));
        QVERIFY(simulation.setPressureDrop(true));
        const QList<Condition> both = simulation.conditions();
        QCOMPARE(both.size(), 2);
        QCOMPARE(both[0], (Condition{ Condition::Kind::NightPressure, QString() }));
        QCOMPARE(both[1], (Condition{ Condition::Kind::PressureDrop, QString() }));
        QVERIFY(simulation.setNightPressure(false));
        QVERIFY(!hasEventCondition(simulation, Condition::Kind::NightPressure));
        QVERIFY(hasEventCondition(simulation, Condition::Kind::PressureDrop));
        QVERIFY(simulation.setPressureDrop(false));
        QVERIFY(!hasEventCondition(simulation, Condition::Kind::PressureDrop));
        QVERIFY(simulation.conditions().isEmpty());
    }

    void riserFlowIsWhatTheUnitDraws()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineUnit unit = machineUnit(project, simulation);
        QVERIFY(simulation.setOn(unit.machine, true));
        const double expected
                = std::sqrt(4 / (zeta15(0.3) + zeta15(11) + pipeR(8, 14.4) + orificeR(12)));
        VERIFY_NEAR(simulation.riserFlow(Line::Cold), expected);
        VERIFY_NEAR(simulation.riserFlow(Line::Hot), 0);
    }

    void hotWaterFlowsBackIntoTheDroppedColdRiser()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerUnit unit = mixerUnit(project, simulation);
        QVERIFY(simulation.setOn(unit.mixer, true));
        QVERIFY(simulation.riserFlow(Line::Cold) > MinShownFlow);
        QVERIFY(!hasBackflow(simulation, Line::Cold));
        QVERIFY(simulation.setPressureDrop(true));
        QVERIFY(simulation.riserFlow(Line::Cold) < -MinShownFlow);
        QVERIFY(simulation.partFlow(unit.coldMeter) < -MinShownFlow);
        QVERIFY(hasBackflow(simulation, Line::Cold));
        QVERIFY(!hasBackflow(simulation, Line::Hot));
        QVERIFY(simulation.setPressureDrop(false));
        QVERIFY(!hasBackflow(simulation, Line::Cold));
    }

    void checkValveStopsTheBackflow()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerUnit unit = mixerUnit(project, simulation);
        QVERIFY(!add(project, u"check-valve"_s, Line::Cold, 2).isEmpty());
        QVERIFY(simulation.setOn(unit.mixer, true));
        QVERIFY(simulation.setPressureDrop(true));
        QVERIFY(simulation.riserFlow(Line::Cold) >= -1e-6);
        QVERIFY(!hasBackflow(simulation, Line::Cold));
    }

    void nightPressureAloneDamagesNothing()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
        const QString tee = add(project, u"tee"_s, Line::Cold, 2);
        const QString arrestor = addAt(project, u"arrestor"_s, { .host = tee });
        const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
        const QString vent = addAt(project, u"air-vent"_s, { .line = Line::Cold });
        QVERIFY(simulation.setOpen(valve, 0, true));
        QVERIFY(simulation.setNightPressure(true));
        for (const QString &id : { valve, check, tee, arrestor, section, vent })
            QVERIFY2(!id.isEmpty() && simulation.damagePressure(id) == 0, qPrintable(id));
        for (const QString &id : project.partIds())
            QCOMPARE(simulation.damagePressure(id), 0.0);
    }

    void resetTurnsTheEventsOff()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        QVERIFY(simulation.setNightPressure(true));
        QVERIFY(simulation.setPressureDrop(true));
        simulation.reset();
        QVERIFY(!simulation.isNightPressure());
        QVERIFY(!simulation.isPressureDrop());
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 4.0);
        VERIFY_NEAR(simulation.riserPressure(Line::Hot), 4.0);
        QVERIFY(simulation.conditions().isEmpty());
    }

    void knockSpikeIsJoukowsky()
    {
        VERIFY_NEAR(knockSpike(13.5, 14.4),
                    1000 * 480 * (13.5 / 60000) / (std::numbers::pi * 0.0072 * 0.0072) / 1e5);
        QCOMPARE(knockSpike(0, 12), 0.0);
    }

    void machineKnocksTheLineUpToTheRiser()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
        const QString valve = line.parts[0];
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow = std::sqrt(4 / (bv + outletR + pipe8 + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QSignalSpy solved(&simulation, &Simulation::solved);
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(solved.size(), 1);
        const Knock &knock = simulation.lastKnock();
        QCOMPARE(knock.fixture, line.machine);
        QCOMPARE(knock.lines.size(), 1);
        const LineKnock &cold = knock.lines[0];
        QCOMPARE(cold.line, Line::Cold);
        const double expected = spike(flow, 14.4);
        VERIFY_NEAR(cold.spike, expected);
        QCOMPARE(cold.arrestor, QString());
        QCOMPARE(reach(cold), sorted({ valve, line.section, line.cap }));
        for (const QString &id : { valve, line.section, line.cap })
            VERIFY_NEAR(cold.felt.value(id), 4 + expected);
        VERIFY_NEAR(cold.peak, 4 + expected);
        VERIFY_NEAR(simulation.damagePressure(line.section), 4 + expected);
        QCOMPARE(simulation.damagePressure(valve), 0.0);
        QCOMPARE(simulation.damagePressure(line.cap), 0.0);
        QVERIFY(hasLeak(simulation, u"damage:"_s + line.section));
    }

    void knockStopsAtTheCheckValve()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line
                = machineLine(project, simulation, { u"ball-valve"_s, u"check-valve"_s });
        const QString check = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow
                = std::sqrt(4 / (bv + zeta15(4) + outletR + pipe8 + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(simulation.lastKnock().lines.size(), 1);
        const LineKnock &cold = simulation.lastKnock().lines[0];
        QCOMPARE(reach(cold), sorted({ check, line.section, line.cap }));
        const double felt = 4 + spike(flow, 14.4);
        VERIFY_NEAR(cold.felt.value(check), felt);
        VERIFY_NEAR(simulation.damagePressure(check), felt);
    }

    void knockStopsAtTheReducer()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line
                = machineLine(project, simulation, { u"ball-valve"_s, u"reducer"_s });
        const QString reducer = line.parts[1];
        const QString plug = addAt(project, u"plug-1-4"_s, { .host = reducer });
        QVERIFY(!plug.isEmpty());
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow = std::sqrt(3 / (zeta15(45) + outletR + pipe8 + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(simulation.lastKnock().lines.size(), 1);
        const LineKnock &cold = simulation.lastKnock().lines[0];
        QCOMPARE(reach(cold), sorted({ reducer, plug, line.section, line.cap }));
        for (const QString &id : { reducer, plug, line.section, line.cap })
            VERIFY_NEAR(cold.felt.value(id), 3 + spike(flow, 14.4));
        for (const QString &id : project.partIds())
            QCOMPARE(simulation.damagePressure(id), 0.0);
    }

    void knockBehindTheReducerOnMetalPlasticBreaksTheManifold()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line
                = machineLine(project, simulation, { u"ball-valve"_s, u"reducer"_s }, u"mp-16"_s);
        QVERIFY(!addAt(project, u"plug-1-4"_s, { .host = line.parts[1] }).isEmpty());
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow
                = std::sqrt(3 / (zeta15(45) + outletR + pipeR(8, 12.0) + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.setOn(line.machine, false));
        VERIFY_NEAR(simulation.damagePressure(line.section), 3 + spike(flow, 12.0));
    }

    void arrestorCutsTheKnockToAQuarter()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s, u"tee"_s });
        const QString arrestor = addAt(project, u"arrestor"_s, { .host = line.parts[1] });
        QVERIFY(!arrestor.isEmpty());
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow
                = std::sqrt(4 / (bv + zeta15(0.5) + outletR + pipe8 + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(simulation.lastKnock().lines.size(), 1);
        const LineKnock &cold = simulation.lastKnock().lines[0];
        VERIFY_NEAR(cold.spike, 0.25 * spike(flow, 14.4));
        QCOMPARE(cold.arrestor, arrestor);
        for (const QString &id : project.partIds())
            QCOMPARE(simulation.damagePressure(id), 0.0);
    }

    void knockBreaksPipesAndJoints()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line
                = machineLine(project, simulation, { u"ball-valve"_s, u"meter"_s }, u"mp-16"_s);
        const QString valve = line.parts[0], meter = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow = std::sqrt(
                4 / (bv + zeta15(9) + outletR + pipeR(8, 12.0) + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.broken().isEmpty());
        QVERIFY(simulation.setOn(line.machine, false));
        const double felt = 4 + spike(flow, 12.0);
        // The meter is rated 16, the riser's joint and the cap's have no fittings.
        const QStringList broken{ valve + u'|' + meter, meter + u'|' + line.section, line.pipe,
                                  line.section };
        QCOMPARE(simulation.broken(), broken);
        for (const QString &object : broken) {
            const Break broke = simulation.breakOf(object).value_or(Break{});
            VERIFY_NEAR(broke.at, felt);
            VERIFY_NEAR(broke.rated, 10);
            QVERIFY2(hasLeak(simulation, u"damage:"_s + object), qPrintable(object));
        }
        QCOMPARE(simulation.lastKnock().lines.size(), 1);
        const LineKnock &cold = simulation.lastKnock().lines[0];
        QCOMPARE(reach(cold), sorted({ valve, meter, line.section, line.cap }));
        VERIFY_NEAR(cold.peak, felt);
    }

    // The line of knockBreaksPipesAndJoints with an arrestor on a tee.
    void anArrestorSparesPipesAndJoints()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation,
                                             { u"ball-valve"_s, u"meter"_s, u"tee"_s }, u"mp-16"_s);
        const QString arrestor = addAt(project, u"arrestor"_s, { .host = line.parts[2] });
        QVERIFY(!arrestor.isEmpty());
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow = std::sqrt(4
                                      / (bv + zeta15(9) + zeta15(0.5) + outletR + pipeR(8, 12.0)
                                         + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(4 + spike(flow, 12.0) > 10); // what would break the pipe and the meter's joints
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(simulation.broken(), QStringList());
        QVERIFY(!hasLeak(simulation, u"damage:"_s + line.pipe));
    }

    void knockSparesWhatItDoesNotReach_data()
    {
        QTest::addColumn<bool>("open"); // the idle pipe's outlet
        QTest::newRow("shut outlet") << false;
        QTest::newRow("open outlet") << true;
    }

    // The knock stops at the check valve, below the meter; a second washing machine, off, on
    // outlet 2.
    void knockSparesWhatItDoesNotReach()
    {
        QFETCH(bool, open);
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(
                project, simulation, { u"ball-valve"_s, u"meter"_s, u"check-valve"_s }, u"mp-16"_s);
        const QString idle = project.addFixture({ {}, u"washing-machine"_s, 750 });
        const QString idlePipe = addPipe(project, line.section, 2, idle, u"cold"_s, 8, u"mp-16"_s);
        QVERIFY(!idlePipe.isEmpty());
        if (open)
            QVERIFY(simulation.setOpen(line.section, 2, true));
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.setOn(line.machine, false));
        QStringList broken{ line.pipe };
        if (open)
            broken << idlePipe;
        broken << line.parts[2] << line.section;
        QCOMPARE(simulation.broken(), broken);
    }

    void aGaugeInReachFeelsTheKnock()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line
                = machineLine(project, simulation, { u"ball-valve"_s, u"reducer"_s });
        const QString gauge = addAt(project, u"gauge-6"_s, { .host = line.parts[1] });
        QVERIFY(!gauge.isEmpty());
        QVERIFY(simulation.setOn(line.machine, true));
        const double flow = std::sqrt(3 / (zeta15(45) + outletR + pipe8 + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(simulation.lastKnock().lines.size(), 1);
        VERIFY_NEAR(simulation.lastKnock().lines[0].felt.value(gauge), 3 + spike(flow, 14.4));
        QCOMPARE(simulation.damagePressure(gauge), 0.0);
    }

    void aMixerKnocksBothLines()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
        std::array<QString, 2> pipes;
        for (const Line line : { Line::Cold, Line::Hot }) {
            const SectionLine built = sectionLine(project, line);
            pipes[std::size_t(line)] = addPipe(project, built.section, 1, mixer,
                                               line == Line::Cold ? u"cold"_s : u"hot"_s);
            QVERIFY(simulation.setOpen(built.valve, 0, true));
            QVERIFY(simulation.setOpen(built.section, 1, true));
        }
        QVERIFY(simulation.setOn(mixer, true));
        const double coldFlow = std::abs(simulation.pipeFlow(pipes[0]));
        const double hotFlow = std::abs(simulation.pipeFlow(pipes[1]));
        QVERIFY(coldFlow > MinShownFlow);
        QVERIFY(hotFlow > MinShownFlow);
        QVERIFY(simulation.setOn(mixer, false));
        const Knock &knock = simulation.lastKnock();
        QCOMPARE(knock.fixture, mixer);
        QCOMPARE(knock.lines.size(), 2);
        QCOMPARE(knock.lines[0].line, Line::Cold);
        VERIFY_NEAR(knock.lines[0].spike, spike(coldFlow, 14.4));
        QCOMPARE(knock.lines[1].line, Line::Hot);
        VERIFY_NEAR(knock.lines[1].spike, spike(hotFlow, 14.4));
    }

    void wrongPipingKnocksTheLineItComesFrom()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
        const SectionLine cold = sectionLine(project, Line::Cold);
        sectionLine(project, Line::Hot);
        const QString coldPipe = addPipe(project, cold.section, 1, mixer, u"cold"_s);
        const QString hotPipe = addPipe(project, cold.section, 2, mixer, u"hot"_s, 3);
        QVERIFY(simulation.setOpen(cold.valve, 0, true));
        QVERIFY(simulation.setOpen(cold.section, 1, true));
        QVERIFY(simulation.setOpen(cold.section, 2, true));
        QVERIFY(simulation.setOn(mixer, true));
        const double coldFlow = std::abs(simulation.pipeFlow(coldPipe));
        const double hotFlow = std::abs(simulation.pipeFlow(hotPipe));
        QVERIFY(hotFlow > coldFlow + MinShownFlow); // the shorter pipe carries more
        QVERIFY(simulation.setOn(mixer, false));
        const Knock &knock = simulation.lastKnock();
        QCOMPARE(knock.lines.size(), 1);
        QCOMPARE(knock.lines[0].line, Line::Cold);
        VERIFY_NEAR(knock.lines[0].spike, spike(std::max(coldFlow, hotFlow), 14.4));
    }

    void aBurstHoseKnocksOnlyByTheDrop()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.setFault(line.machine, FixtureFault::BurstHose));
        const double before = simulation.pipeFlow(line.pipe);
        QVERIFY(simulation.setOn(line.machine, false));
        const double after = simulation.pipeFlow(line.pipe);
        QVERIFY(after > MinShownFlow);
        QCOMPARE(simulation.lastKnock().lines.size(), 1);
        VERIFY_NEAR(simulation.lastKnock().lines[0].spike, spike(before - after, 14.4));
    }

    void aShutWithNoWaterDoesNotKnock()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
        QVERIFY(simulation.setOpen(line.parts[0], 0, false));
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(simulation.lastKnock(), (Knock{ line.machine, {} }));
    }

    void slowClosersNeverKnock()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
        const QString valve = line.parts[0];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.setOpen(valve, 0, false));
        QCOMPARE(simulation.lastKnock(), Knock{});
        QVERIFY(simulation.setOpen(valve, 0, true));

        const QString cistern = project.addFixture({ {}, u"toilet-cistern"_s, 480 });
        QVERIFY(!addPipe(project, line.section, 2, cistern, u"cold"_s).isEmpty());
        QVERIFY(simulation.setOpen(line.section, 2, true));
        QVERIFY(simulation.setOn(cistern, true));
        simulation.step(600);
        QVERIFY(!simulation.isOn(cistern));
        QCOMPARE(simulation.lastKnock(), Knock{});

        QVERIFY(simulation.isOn(line.machine));
        QVERIFY(project.removeFixture(line.machine));
        QCOMPARE(simulation.lastKnock(), Knock{});

        const QString dishwasher = project.addFixture({ {}, u"dishwasher"_s, 750 });
        QVERIFY(!addPipe(project, line.section, 1, dishwasher, u"cold"_s).isEmpty());
        QVERIFY(simulation.setOn(dishwasher, true));
        QVERIFY(simulation.setOn(dishwasher, false));
        QCOMPARE(simulation.lastKnock().fixture, dishwasher);
        QCOMPARE(simulation.lastKnock().lines.size(), 1);
    }

    void motorizedValveNeverKnocks()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"motorized-valve"_s });
        const QString valve = line.parts[0];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.setOpen(valve, 0, false));
        simulation.step(30);
        QCOMPARE(simulation.lastKnock(), Knock{});
    }

    void resetForgetsTheKnock()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.setOn(line.machine, false));
        QCOMPARE(simulation.lastKnock().fixture, line.machine);
        simulation.reset();
        QCOMPARE(simulation.lastKnock(), Knock{});
    }

    void theFirstMeshFromTheRiserCatches()
    {
        // The type of the cold line's catcher; "" if none.
        const auto catcherType = [](const QStringList &parts) {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            machineLine(project, simulation, parts);
            const PlacedPart *catcher = project.part(simulation.catcher(Line::Cold));
            return catcher ? catcher->type : QString();
        };
        QCOMPARE(catcherType({ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s }), u"y-strainer"_s);
        QCOMPARE(catcherType({ u"ball-valve"_s, u"meter"_s, u"y-strainer"_s }), u"meter"_s);
        QCOMPARE(catcherType({ u"ball-valve"_s }), QString());
    }

    void aStrainerClogsInStepsAtTheirMoments()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation,
                                             { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s });
        const QString strainer = line.parts[1];
        const QString meter = line.parts[2];
        QVERIFY(simulation.setOn(line.machine, true));
        const double rest = bv + zeta15(9) + outletR + pipe8 + orificeR(MachineFlow);
        const double q0 = std::sqrt(4 / (zeta15(8.2) + rest));
        VERIFY_NEAR(simulation.fixtureFlow(line.machine), q0);
        QSignalSpy solved(&simulation, &Simulation::solved);
        simulation.step(300 / q0 * 60 - 1);
        QCOMPARE(simulation.openShare(strainer), 1.0);
        QCOMPARE(solved.size(), 0);
        simulation.step(2);
        QCOMPARE(solved.size(), 1);
        QCOMPARE(simulation.openShare(strainer), 0.9);
        const double q1 = std::sqrt(4 / (zeta15(8.2 / 0.81) + rest));
        VERIFY_NEAR(simulation.fixtureFlow(line.machine), q1);
        VERIFY_NEAR(simulation.caught(strainer), 300 + q1 / 60); // a second at the new flow
        QCOMPARE(simulation.caught(meter), 0.0);
    }

    void cloggingIsTheSameAtEverySpeed()
    {
        const QStringList parts = { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s };
        Project fastProject(embeddedCatalog());
        Simulation fast(fastProject);
        const MachineLine fastLine = machineLine(fastProject, fast, parts);
        Project slowProject(embeddedCatalog());
        Simulation slow(slowProject);
        const MachineLine slowLine = machineLine(slowProject, slow, parts);
        QVERIFY(fast.setOn(fastLine.machine, true));
        QVERIFY(slow.setOn(slowLine.machine, true));
        fast.step(3000);
        for (int tick = 0; tick < 600; ++tick)
            slow.step(5);
        QVERIFY(fast.caught(fastLine.parts[1]) > 600); // about 790 L: two steps on the way
        VERIFY_LITRES(slow.elapsed(), fast.elapsed());
        VERIFY_LITRES(slow.caught(slowLine.parts[1]), fast.caught(fastLine.parts[1]));
        VERIFY_LITRES(slow.openShare(slowLine.parts[1]), fast.openShare(fastLine.parts[1]));
        VERIFY_LITRES(slow.meterLitres(slowLine.parts[2]), fast.meterLitres(fastLine.parts[2]));
    }

    void theMeshStopsAtItsFloor()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation,
                                             { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s });
        const QString strainer = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(clogPast(simulation, strainer, 3000));
        QCOMPARE(simulation.openShare(strainer), 0.1);
        const double rest = bv + zeta15(9) + outletR + pipe8 + orificeR(MachineFlow);
        const double flow = std::sqrt(4 / (zeta15(8.2 / 0.01) + rest));
        VERIFY_NEAR(simulation.fixtureFlow(line.machine), flow);
        QVERIFY(simulation.fixtureFlow(line.machine) > MinShownFlow);
    }

    void aFlippedStrainerStillCatches()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation,
                                             { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s });
        PlacedPart strainer = *project.part(line.parts[1]);
        strainer.flipped = true;
        QVERIFY(project.updatePart(strainer));
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.partFlow(strainer.id) < -MinShownFlow); // from "out" to "in"
        simulation.step(60);
        const double flow = std::sqrt(
                4 / (bv + zeta15(8.2) + zeta15(9) + outletR + pipe8 + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.caught(strainer.id), flow); // a minute's water
    }

    void aMeterClogsWithoutAStrainer()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s, u"meter"_s });
        const QString meter = line.parts[1];
        const Condition clogged{ Condition::Kind::Clogged, meter };
        QVERIFY(simulation.setOn(line.machine, true));
        while (simulation.caught(meter) < 1500 - 1e-6) {
            QVERIFY(simulation.openShare(meter) > 0.5);
            QVERIFY(!simulation.conditions().contains(clogged));
            QVERIFY2(simulation.elapsed() < 8 * 3600, "the meter never caught 1,500 L");
            simulation.step(10);
        }
        QVERIFY(simulation.conditions().contains(clogged));
        QCOMPARE(simulation.openShare(meter), 0.5);
        QVERIFY(!simulation.cleanStrainer(meter)); // its mesh is sealed in its body
    }

    void waterGoingBackBringsNoDirt()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerUnit unit = mixerUnit(project, simulation);
        const QString hotMeter = project.lineParts(Line::Hot)[1].id;
        QVERIFY(simulation.setOn(unit.mixer, true));
        QVERIFY(simulation.setPressureDrop(true));
        QVERIFY(simulation.partFlow(unit.coldMeter) < -MinShownFlow);
        simulation.step(600);
        QCOMPARE(simulation.caught(unit.coldMeter), 0.0);
        QVERIFY(simulation.caught(hotMeter) > 0); // hot water goes down its own line
    }

    void cleaningRestoresTheStrainer()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation,
                                             { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s });
        const QString strainer = line.parts[1];
        const Condition clogged{ Condition::Kind::Clogged, strainer };
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(clogPast(simulation, strainer, 1500));
        QVERIFY(simulation.conditions().contains(clogged));
        simulation.setOpen(line.parts[0], 0, false);
        QSignalSpy solved(&simulation, &Simulation::solved);
        QVERIFY(simulation.cleanStrainer(strainer));
        QCOMPARE(solved.size(), 1);
        QCOMPARE(simulation.caught(strainer), 0.0);
        QCOMPARE(simulation.openShare(strainer), 1.0);
        simulation.setOpen(line.parts[0], 0, true);
        const double q0 = std::sqrt(
                4 / (bv + zeta15(8.2) + zeta15(9) + outletR + pipe8 + orificeR(MachineFlow)));
        VERIFY_NEAR(simulation.fixtureFlow(line.machine), q0);
        QVERIFY(!simulation.conditions().contains(clogged));
        QVERIFY(!simulation.cleanStrainer(strainer));
        QVERIFY(!simulation.cleanStrainer(line.parts[2]));
    }

    void cleaningNeedsTheWaterOff()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation,
                                             { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s });
        const QString strainer = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(clogPast(simulation, strainer, 300));
        const double dirt = simulation.caught(strainer);
        QVERIFY(!simulation.isWaterOff(strainer));
        QVERIFY(!simulation.cleanStrainer(strainer));
        QCOMPARE(simulation.caught(strainer), dirt);
        QVERIFY(simulation.setOpen(line.parts[0], 0, false));
        QVERIFY(simulation.isWaterOff(strainer));
        QVERIFY(simulation.cleanStrainer(strainer));
        QCOMPARE(simulation.caught(strainer), 0.0);
    }

    void flushingWorksWithTheWaterOn()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(
                project, simulation, { u"ball-valve"_s, u"self-cleaning-strainer"_s, u"meter"_s });
        const QString strainer = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(clogPast(simulation, strainer, 300));
        QVERIFY(!simulation.isWaterOff(strainer));
        QVERIFY(simulation.cleanStrainer(strainer));
        QCOMPARE(simulation.caught(strainer), 0.0);
    }

    // With no check valve on the hot line, the running mixer lets the cold line's water up to the
    // hot strainer past its shut valve.
    void waterFromBelowKeepsCleanRefused()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerUnit unit = mixerUnit(project, simulation);
        const QString hotValve = project.lineParts(Line::Hot)[0].id;
        const QString hotStrainer = add(project, u"y-strainer"_s, Line::Hot, 1);
        QVERIFY(!hotStrainer.isEmpty());
        QVERIFY(simulation.setOn(unit.mixer, true));
        QVERIFY(clogPast(simulation, hotStrainer, 300));
        const double dirt = simulation.caught(hotStrainer);
        QVERIFY(simulation.setOpen(hotValve, 0, false));
        QVERIFY(simulation.isOn(unit.mixer));
        QVERIFY(!simulation.isWaterOff(hotStrainer));
        QVERIFY(!simulation.cleanStrainer(hotStrainer));
        QCOMPARE(simulation.caught(hotStrainer), dirt);
    }

    void ownGaugeReadsBeforeTheMesh()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(
                project, simulation, { u"ball-valve"_s, u"self-cleaning-strainer"_s, u"meter"_s });
        const QString strainer = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.partFlow(strainer) > MinShownFlow);
        QCOMPARE(simulation.gaugeReading(strainer), simulation.pressure(strainer, u"in"_s));
        QVERIFY(simulation.gaugeReading(strainer) > simulation.pressure(strainer, u"out"_s));
    }

    void aNewStrainerAboveTakesOverTheDirt()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s, u"meter"_s });
        const QString meter = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(clogPast(simulation, meter, 300));
        const double held = simulation.caught(meter);
        const QString strainer = add(project, u"y-strainer"_s, Line::Cold, 1);
        QVERIFY(!strainer.isEmpty());
        QCOMPARE(simulation.catcher(Line::Cold), strainer);
        simulation.step(60);
        QCOMPARE(simulation.caught(meter), held);
        QCOMPARE(simulation.openShare(meter), 0.9);
        const double rest = bv + zeta15(8.2) + outletR + pipe8 + orificeR(MachineFlow);
        const double flow = std::sqrt(4 / (zeta15(9 / 0.81) + rest));
        VERIFY_NEAR(simulation.fixtureFlow(line.machine), flow); // the meter keeps its loss
        VERIFY_NEAR(simulation.caught(strainer), flow);          // a minute's water
    }

    void resetCleansEveryMesh()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerUnit unit = mixerUnit(project, simulation);
        const QString hotMeter = project.lineParts(Line::Hot)[1].id;
        QVERIFY(simulation.setOn(unit.mixer, true));
        QVERIFY(clogPast(simulation, unit.coldMeter, 300));
        QVERIFY(simulation.caught(hotMeter) > 0);
        simulation.reset();
        for (const QString &id : project.partIds()) {
            QCOMPARE(simulation.caught(id), 0.0);
            QCOMPARE(simulation.openShare(id), 1.0);
        }
    }

    void pistonReducerFoulsWhereDirtReachesIt()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation, PistonLine);
        const QString prv = line.parts[1];
        const Condition fouled{ Condition::Kind::Fouled, prv };
        QVERIFY(simulation.dirtReaches(prv));
        std::optional<double> atFouling; // L, at the solve where it fouled
        connect(&simulation, &Simulation::solved, this, [&] {
            if (!atFouling && simulation.isFouled(prv))
                atFouling = simulation.fouling(prv);
        });
        QVERIFY(simulation.setOn(line.machine, true));
        while (simulation.fouling(prv) < 600 - 1e-6) {
            QVERIFY(!simulation.isFouled(prv));
            QVERIFY(!simulation.conditions().contains(fouled));
            QVERIFY2(simulation.elapsed() < 8 * 3600, "the reducer never took in 600 L");
            simulation.step(60);
        }
        QVERIFY(simulation.isFouled(prv));
        QVERIFY(simulation.conditions().contains(fouled));
        QVERIFY(atFouling.has_value());
        VERIFY_LITRES(atFouling.value_or(0), 600);
    }

    void fouledReducerPassesTheRisersPressure()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation, PistonLine);
        const QString prv = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(foulPast(simulation, prv, 600));
        // The outlet's valve stops the water first, so that the machine's own valve doesn't knock.
        QVERIFY(simulation.setOpen(line.section, 1, false));
        QVERIFY(simulation.setOn(line.machine, false));
        QVERIFY(simulation.setNightPressure(true));
        QVERIFY(simulation.isFouled(prv));
        QVERIFY2(std::abs(simulation.pressure(prv, u"out"_s) - 7.5) <= 1e-6,
                 qPrintable(QString::number(simulation.pressure(prv, u"out"_s), 'g', 12)));
        QVERIFY(simulation.isSettled());
    }

    void diaphragmReducerKeepsItsSetPoint()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line
                = pluggedLine(project, simulation,
                              { u"ball-valve"_s, u"reducer"_s, u"y-strainer"_s, u"meter"_s });
        const QString prv = line.parts[1];
        QVERIFY(simulation.dirtReaches(prv)); // it doesn't mind it
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(meterPast(simulation, line.parts[3], 600));
        QVERIFY(simulation.setOpen(line.section, 1, false));
        QVERIFY(simulation.setOn(line.machine, false));
        QVERIFY(simulation.setNightPressure(true));
        VERIFY_NEAR(simulation.pressure(prv, u"out"_s), 3.0);
        QVERIFY(!simulation.conditions().contains({ Condition::Kind::Fouled, prv }));
    }

    void pistonReducerBelowAStrainerNeverFouls()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(
                project, simulation,
                { u"ball-valve"_s, u"y-strainer"_s, u"piston-reducer"_s, u"meter"_s });
        const QString prv = line.parts[2];
        QVERIFY(simulation.dirtReaches(line.parts[1])); // the strainer catches it
        QVERIFY(!simulation.dirtReaches(prv));
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(meterPast(simulation, line.parts[3], 1500));
        QCOMPARE(simulation.fouling(prv), 0.0);
        QVERIFY(!simulation.isFouled(prv));
    }

    void meterAboveKeepsItClean()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation,
                                             { u"ball-valve"_s, u"meter"_s, u"piston-reducer"_s });
        const QString prv = line.parts[2];
        QVERIFY(simulation.dirtReaches(line.parts[1]));
        QVERIFY(!simulation.dirtReaches(prv));
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(meterPast(simulation, line.parts[1], 600));
        QCOMPARE(simulation.fouling(prv), 0.0);
    }

    void reversedPistonReducerDoesntFoul()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation, PistonLine);
        PlacedPart prv = *project.part(line.parts[1]);
        prv.flipped = true;
        QVERIFY(project.updatePart(prv));
        QVERIFY(simulation.dirtReaches(prv.id)); // but no water comes down through it
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(simulation.fixtureFlow(line.machine) < MinShownFlow); // it blocks the line
        simulation.step(3600);
        QCOMPARE(simulation.fouling(prv.id), 0.0);
        QVERIFY(!simulation.isFouled(prv.id));
    }

    void fouledFollowsFoulLitres()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation, PistonLine);
        const QString prv = line.parts[1];
        const Condition fouled{ Condition::Kind::Fouled, prv };
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(foulPast(simulation, prv, 600));
        QVERIFY(simulation.isFouled(prv));
        QVERIFY(simulation.fouling(prv) < 1000);
        QVERIFY(project.setValue(prv, EngineeringValue::FoulLitres, 1000));
        QVERIFY(!simulation.isFouled(prv));
        QVERIFY(!simulation.conditions().contains(fouled));
        QVERIFY(project.setValue(prv, EngineeringValue::FoulLitres, 500));
        QVERIFY(simulation.isFouled(prv));
        QVERIFY(simulation.conditions().contains(fouled));
    }

    void fouledIsKeptAfterRemoval()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation, PistonLine);
        const PlacedPart prv = *project.part(line.parts[1]);
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(foulPast(simulation, prv.id, 600));
        const double held = simulation.fouling(prv.id);
        const std::optional<Spot> spot = project.spot(prv.id);
        if (!spot)
            QFAIL("no spot for the reducer");
        QVERIFY(project.removePart(prv.id));
        const QString fresh = addAt(project, u"piston-reducer"_s, *spot);
        QVERIFY(!fresh.isEmpty());
        QVERIFY(fresh != prv.id);
        QCOMPARE(simulation.fouling(fresh), 0.0);
        QVERIFY(!simulation.isFouled(fresh));
        QVERIFY(project.removePart(fresh));
        QCOMPARE(project.addPart(prv, *spot), prv.id);
        QCOMPARE(simulation.fouling(prv.id), held);
        QVERIFY(simulation.isFouled(prv.id));
    }

    void resetForgetsFouling()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation, PistonLine);
        const QString prv = line.parts[1];
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(foulPast(simulation, prv, 600));
        simulation.reset();
        QCOMPARE(simulation.fouling(prv), 0.0);
        QVERIFY(!simulation.isFouled(prv));
        QVERIFY(!simulation.conditions().contains({ Condition::Kind::Fouled, prv }));
    }

    // Both start at the one solve of an edit: a step ends a moment at each of them.
    void fouledComesAfterClogged()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = pluggedLine(project, simulation,
                                             { u"ball-valve"_s, u"piston-reducer"_s, u"meter"_s });
        const QString prv = line.parts[1];
        const QString meter = line.parts[2];
        QVERIFY(project.setValue(prv, EngineeringValue::FoulLitres, 100000));
        QVERIFY(project.setValue(meter, EngineeringValue::ClogLitres, 100000));
        QVERIFY(simulation.setOn(line.machine, true));
        QVERIFY(foulPast(simulation, prv, 700));
        QCOMPARE(simulation.conditions(), QList<Condition>{});
        {
            const ChangeBatch batch(project);
            QVERIFY(project.setValue(meter, EngineeringValue::ClogLitres, 100)); // 30% open
            QVERIFY(project.setValue(prv, EngineeringValue::FoulLitres, 600));
        }
        QCOMPARE(simulation.conditions(),
                 (QList<Condition>{ { Condition::Kind::Clogged, meter },
                                    { Condition::Kind::Fouled, prv } }));
    }
};

QTEST_APPLESS_MAIN(TestEvents)
#include "tst_events.moc"
