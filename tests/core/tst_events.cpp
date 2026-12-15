// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QTest>

#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;

// Within 1e-3 bar or L/min of the hand value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-3, \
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

bool hasBackflow(const Simulation &simulation, Line line)
{
    return simulation.conditions().contains({ Condition::Kind::Backflow, riserId(line) });
}

bool hasEventCondition(const Simulation &simulation, Condition::Kind kind)
{
    return simulation.conditions().contains({ kind, QString() });
}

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
        simulation.setRiserPressure(Line::Cold, 3.2);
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
};

QTEST_APPLESS_MAIN(TestEvents)
#include "tst_events.moc"
