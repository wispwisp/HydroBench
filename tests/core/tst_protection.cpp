// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/leaks.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QLineF>
#include <QSignalSpy>
#include <QTest>

#include <cmath>
#include <numbers>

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

// Within 1e-6 s of the hand value.
#define VERIFY_SECONDS(actual, expected) \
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

double pourR(double boreMm) // an open port, discharge coefficient 0.6
{
    return lossR(1 / (0.6 * 0.6), boreMm);
}

constexpr double S = 300;            // a seep: 0.1 L/min at 3 bar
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

// The kinds of the leaks, in order.
QList<LeakKind> kinds(const QList<Leak> &leaks)
{
    QList<LeakKind> listed;
    for (const Leak &leak : leaks)
        listed << leak.kind;
    return listed;
}

// The keys of the leaks, in order.
QStringList keys(const QList<Leak> &leaks)
{
    QStringList listed;
    for (const Leak &leak : leaks)
        listed << leak.key;
    return listed;
}

struct MeterLine
{
    QString first, meter, last;
    QString above, below; // the keys of the meter's joints, whose nut connectors are rated 10
};

// A cold line of a ball valve, a meter (rated 16) and a ball valve, both valves shut.
MeterLine meterLine(Project &project)
{
    MeterLine line;
    line.first = add(project, u"ball-valve"_s, Line::Cold, 0);
    line.meter = add(project, u"meter"_s, Line::Cold, 1);
    line.last = add(project, u"ball-valve"_s, Line::Cold, 2);
    line.above = line.first + u'|' + line.meter;
    line.below = line.meter + u'|' + line.last;
    return line;
}

// How far along the route the point lies, mm; -1 if it isn't on it.
double distanceAlong(const QList<QPointF> &route, QPointF point)
{
    double along = 0;
    for (qsizetype i = 1; i < route.size(); ++i) {
        const double leg = QLineF(route[i - 1], route[i]).length();
        const double before = QLineF(route[i - 1], point).length();
        if (std::abs(before + QLineF(point, route[i]).length() - leg) <= 1e-6)
            return along + before;
        along += leg;
    }
    return -1;
}

constexpr double ColdX = 130; // mm, the cold axis: where the cold riser joint's water lands
const double riserQ = std::sqrt(4 / S); // L/min, a riser joint's seep

// Two closed ball valves on the line, the riser joint sealed with a gasket on its thread, so it
// seeps riserQ. Returns the joint's key.
QString riserSeep(Project &project, Line line = Line::Cold)
{
    const QString first = add(project, u"ball-valve"_s, line, 0);
    add(project, u"ball-valve"_s, line, 1);
    const QString key = riserId(line) + u'|' + first;
    project.setJointChoice(key, { FittingWay::Plain, { u"gasket"_s } });
    return key;
}

// A floor sensor whose picture's left edge is at x, mm; it is 70 mm wide.
QString addSensor(Project &project, double x)
{
    return addAt(project, u"floor-sensor"_s, { .x = x });
}

// The sources of the puddles, in order.
QStringList sources(const QList<Puddle> &puddles)
{
    QStringList listed;
    for (const Puddle &puddle : puddles)
        listed << puddle.source;
    return listed;
}

constexpr double HotX = 710;     // mm, the hot axis: where the hot riser joint's water lands
constexpr double DriveTime = 10; // s, the motorized valve's (catalog)

struct GuardedLine
{
    QString valve, motorized, section;
};

// A ball valve, a motorized valve and a manifold-2 with a cap.
GuardedLine guardedLine(Project &project, Line line)
{
    GuardedLine built;
    built.valve = add(project, u"ball-valve"_s, line, 0);
    built.motorized = add(project, u"motorized-valve"_s, line, 1);
    built.section = addAt(project, u"manifold-2"_s, { .line = line, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = line });
    return built;
}

struct GuardedUnit
{
    GuardedLine cold, hot;
    QString riserKey; // the cold riser joint's
};

// A guarded cold line and a guarded hot line, every valve as it starts, and the cold riser joint
// sealed with a gasket on its thread, so it seeps riserQ at x 130. No controller, no sensor.
GuardedUnit guardedUnit(Project &project)
{
    GuardedUnit unit{ guardedLine(project, Line::Cold), guardedLine(project, Line::Hot), {} };
    unit.riserKey = riserId(Line::Cold) + u'|' + unit.cold.valve;
    project.setJointChoice(unit.riserKey, { FittingWay::Plain, { u"gasket"_s } });
    return unit;
}

QString addController(Project &project)
{
    return addAt(project, u"leak-controller"_s, {});
}

// A sensor whose picture is centred on x.
QString addSensorAround(Project &project, double x)
{
    return addSensor(project, x - 35);
}

// The conditions as "<kind> <key>", so that a failure shows them.
QStringList named(const QList<Condition> &conditions)
{
    QStringList listed;
    for (const Condition &condition : conditions) {
        QString kind;
        switch (condition.kind) {
        case Condition::Kind::Leak:
            kind = u"Leak"_s;
            break;
        case Condition::Kind::WetSensor:
            kind = u"WetSensor"_s;
            break;
        case Condition::Kind::Alarm:
            kind = u"Alarm"_s;
            break;
        case Condition::Kind::ValvesShut:
            kind = u"ValvesShut"_s;
            break;
        case Condition::Kind::NightPressure:
            kind = u"NightPressure"_s;
            break;
        case Condition::Kind::PressureDrop:
            kind = u"PressureDrop"_s;
            break;
        case Condition::Kind::Backflow:
            kind = u"Backflow"_s;
            break;
        case Condition::Kind::Clogged:
            kind = u"Clogged"_s;
            break;
        case Condition::Kind::Fouled:
            kind = u"Fouled"_s;
            break;
        }
        listed << kind + u' ' + condition.key;
    }
    return listed;
}

} // namespace

class TestProtection : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QTest::failOnWarning(); // a solve that doesn't settle warns
    }

    void wrongSealSeepsUnderPressure_data()
    {
        // A ball valve's male outlet goes straight into the next one's inlet, with one seal; the
        // union way puts a union between them, with a seal at its nut and one at its thread.
        QTest::addColumn<bool>("unionWay");
        QTest::addColumn<QStringList>("sealings");
        QTest::newRow("gasket on thread") << false << QStringList{ u"gasket"_s };
        QTest::newRow("winding on a union nut")
                << true << QStringList{ u"flax-paste"_s, u"flax-paste"_s };
    }

    // A cold line of two ball valves, the joint between them sealed wrong.
    void wrongSealSeepsUnderPressure()
    {
        QFETCH(bool, unionWay);
        QFETCH(QStringList, sealings);
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString second = add(project, u"ball-valve"_s, Line::Cold, 1);
        const QString key = first + u'|' + second;
        QVERIFY(project.setJointChoice(
                key, { unionWay ? FittingWay::Union : FittingWay::Plain, sealings }));
        const std::optional<Joint> joint = project.joint(key);
        if (!joint)
            QFAIL("no joint between the valves");
        QVERIFY(joint->fits);
        QVERIFY(simulation.leaks().isEmpty());

        QVERIFY(simulation.setOpen(first, 0, true));
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(leaks.size(), 1);
        QCOMPARE(leaks[0].kind, LeakKind::Joint);
        QCOMPARE(leaks[0].key, u"joint:"_s + key);
        QCOMPARE(leaks[0].id, key);
        VERIFY_NEAR(leaks[0].flow, std::sqrt(4 / (S + bv)));
        QCOMPARE(leaks[0].point, (joint->from + joint->to) / 2);
    }

    void rightSealsDoNotLeak()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 1).isEmpty());
        QVERIFY(simulation.setOpen(first, 0, true));
        QVERIFY(simulation.leaks().isEmpty());
    }

    void riserJointSeepsWithEveryValveClosed()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 1).isEmpty());
        const QString key = riserId(Line::Cold) + u'|' + first;
        QVERIFY(project.setJointChoice(key, { FittingWay::Plain, { u"gasket"_s } }));
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(leaks.size(), 1);
        QCOMPARE(leaks[0].kind, LeakKind::Joint);
        QCOMPARE(leaks[0].key, u"joint:"_s + key);
        VERIFY_NEAR(leaks[0].flow, std::sqrt(4 / S));
    }

    void burstHoseLeaksWhetherOnOrOff()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineUnit unit = machineUnit(project, simulation);
        QVERIFY(simulation.leaks().isEmpty());
        QVERIFY(simulation.setFault(unit.machine, FixtureFault::BurstHose));
        QCOMPARE(simulation.fault(unit.machine), FixtureFault::BurstHose);
        const double upstream = bv + outletR + pipe8;
        {
            const QList<Leak> leaks = simulation.leaks();
            QCOMPARE(leaks.size(), 1);
            QCOMPARE(leaks[0].kind, LeakKind::Fault);
            QCOMPARE(leaks[0].key, u"fault:"_s + unit.machine);
            QCOMPARE(leaks[0].id, unit.machine);
            VERIFY_NEAR(leaks[0].flow, std::sqrt(4 / (upstream + pourR(15))));
            QCOMPARE(leaks[0].point, project.portPosition(unit.machine, u"cold"_s));
        }

        // The hose and the machine draw side by side from its inlet.
        QVERIFY(simulation.setOn(unit.machine, true));
        const double k = 1 / std::sqrt(pourR(15)) + 1 / std::sqrt(orificeR(MachineFlow));
        const double inlet = 4 / (1 + upstream * k * k);
        {
            const QList<Leak> leaks = simulation.leaks();
            QCOMPARE(leaks.size(), 1);
            VERIFY_NEAR(leaks[0].flow, std::sqrt(inlet / pourR(15)));
            VERIFY_NEAR(simulation.fixtureFlow(unit.machine),
                        std::sqrt(inlet / orificeR(MachineFlow)));
        }

        QVERIFY(simulation.setOpen(unit.section, 1, false));
        QVERIFY(simulation.leaks().isEmpty());
    }

    void dripSeeps()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineUnit unit = machineUnit(project, simulation);
        QVERIFY(simulation.setFault(unit.machine, FixtureFault::Drip));
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(leaks.size(), 1);
        QCOMPARE(leaks[0].kind, LeakKind::Fault);
        QCOMPARE(leaks[0].key, u"fault:"_s + unit.machine);
        VERIFY_NEAR(leaks[0].flow, std::sqrt(4 / (bv + outletR + pipe8 + S)));
    }

    void faultIsOnTheColdHose()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const SectionLine hot = sectionLine(project, Line::Hot);
        const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
        QVERIFY(!addPipe(project, hot.section, 1, mixer, u"hot"_s).isEmpty());
        QVERIFY(simulation.setOpen(hot.valve, 0, true));
        QVERIFY(simulation.setOpen(hot.section, 1, true));
        QVERIFY(simulation.setFault(mixer, FixtureFault::BurstHose));
        QVERIFY(simulation.pressure(mixer, u"hot"_s) > 1);
        QVERIFY(simulation.leaks().isEmpty());

        const SectionLine cold = sectionLine(project, Line::Cold);
        QVERIFY(!addPipe(project, cold.section, 1, mixer, u"cold"_s).isEmpty());
        QVERIFY(simulation.setOpen(cold.valve, 0, true));
        QVERIFY(simulation.setOpen(cold.section, 1, true));
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(leaks.size(), 1);
        QCOMPARE(leaks[0].key, u"fault:"_s + mixer);
        QCOMPARE(leaks[0].point, project.portPosition(mixer, u"cold"_s));
    }

    void setFaultRefusesWhatIsNotAFixture()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
        QVERIFY(!simulation.setFault(valve, FixtureFault::BurstHose));
        QCOMPARE(simulation.fault(valve), FixtureFault::None);
        QVERIFY(!simulation.setFault(u"nothing"_s, FixtureFault::Drip));
        QVERIFY(!simulation.setFault(machine, FixtureFault::None));
        QCOMPARE(simulation.fault(machine), FixtureFault::None);
    }

    // A cold line of a ball valve, a check valve (rated 10) and a closed ball valve.
    void partAboveItsRatingIsDamaged()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
        const QString last = add(project, u"ball-valve"_s, Line::Cold, 2);
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.setOpen(first, 0, true));
        VERIFY_NEAR(simulation.damagePressure(check), 12);
        VERIFY_NEAR(simulation.damagePressure(first), 0);
        VERIFY_NEAR(simulation.damagePressure(last), 0);
        {
            const QList<Leak> leaks = simulation.leaks();
            QCOMPARE(leaks.size(), 1);
            QCOMPARE(leaks[0].kind, LeakKind::Damage);
            QCOMPARE(leaks[0].key, u"damage:"_s + check);
            QCOMPARE(leaks[0].id, check);
            VERIFY_NEAR(leaks[0].flow, std::sqrt(12 / (bv + S)));
            QCOMPARE(leaks[0].point, project.partRect(check).center());
        }

        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(leaks.size(), 1);
        VERIFY_NEAR(leaks[0].flow, std::sqrt(4 / (bv + S)));
        VERIFY_NEAR(simulation.damagePressure(check), 12);
    }

    // A cold line of a ball valve, a tee with a gauge-6 and a closed ball valve.
    void gaugesAreNeverDamaged()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString tee = add(project, u"tee"_s, Line::Cold, 1);
        const QString gauge = addAt(project, u"gauge-6"_s, { .host = tee });
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 2).isEmpty());
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.setOpen(first, 0, true));
        VERIFY_NEAR(simulation.pressure(gauge, u"in"_s), 12);
        VERIFY_NEAR(simulation.damagePressure(gauge), 0);
        VERIFY_NEAR(simulation.damagePressure(tee), 0);
        QVERIFY(simulation.leaks().isEmpty());
    }

    void jointAboveItsRatingBreaks()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MeterLine line = meterLine(project);
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.broken().isEmpty());
        QVERIFY(simulation.setOpen(line.first, 0, true));
        QCOMPARE(simulation.broken(), (QStringList{ line.above, line.below }));
        for (const QString &key : { line.above, line.below }) {
            const Break broke = simulation.breakOf(key).value_or(Break{});
            VERIFY_NEAR(broke.at, 12);
            VERIFY_NEAR(broke.rated, 10);
        }
        QVERIFY(!simulation.breakOf(line.meter));
        {
            // The joints seep at the meter's inlet and behind it; both pass the valve.
            const double inlet
                    = 12 / (1 + bv * std::pow(1 / std::sqrt(S) + 1 / std::sqrt(S + zeta15(9)), 2));
            const QList<Leak> leaks = simulation.leaks();
            QCOMPARE(kinds(leaks),
                     (QList<LeakKind>{ LeakKind::JointDamage, LeakKind::JointDamage }));
            QCOMPARE(leaks[0].key, u"damage:"_s + line.above);
            QCOMPARE(leaks[0].id, line.above);
            const Joint joint = project.joint(line.above).value_or(Joint{});
            QCOMPARE(leaks[0].point, (joint.from + joint.to) / 2);
            VERIFY_NEAR(leaks[0].flow, std::sqrt(inlet / S));
            QCOMPARE(leaks[1].key, u"damage:"_s + line.below);
            VERIFY_NEAR(leaks[1].flow, std::sqrt(inlet / (S + zeta15(9))));
        }

        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
        QCOMPARE(keys(simulation.leaks()),
                 (QStringList{ u"damage:"_s + line.above, u"damage:"_s + line.below }));
        VERIFY_NEAR(simulation.breakOf(line.above).value_or(Break{}).at, 12);
    }

    void jointAtItsRatingHolds()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MeterLine line = meterLine(project);
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 10);
        QVERIFY(simulation.setOpen(line.first, 0, true));
        VERIFY_NEAR(simulation.pressure(line.meter, u"out"_s), 10);
        QVERIFY(simulation.broken().isEmpty());
        QVERIFY(simulation.leaks().isEmpty());
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 10.01);
        QCOMPARE(simulation.broken(), (QStringList{ line.above, line.below }));
    }

    void pipeAboveItsRatingBreaks_data()
    {
        QTest::addColumn<QString>("system");
        QTest::addColumn<bool>("open"); // the pipe's outlet
        QTest::addColumn<bool>("breaks");
        QTest::newRow("mp-16, rated 10") << u"mp-16"_s << true << true;
        QTest::newRow("mp-16 behind a shut outlet") << u"mp-16"_s << false << false;
        QTest::newRow("pex-16, rated 16") << u"pex-16"_s << true << false;
        QTest::newRow("ppr-20, rated 20") << u"ppr-20"_s << true << false;
    }

    // A cold sectionLine (the manifold rated 10) with a union (10) between its valve and its
    // manifold, and a washing machine piped from outlet 1, at 12 bar.
    void pipeAboveItsRatingBreaks()
    {
        QFETCH(QString, system);
        QFETCH(bool, open);
        QFETCH(bool, breaks);
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const SectionLine line = sectionLine(project, Line::Cold);
        const QString joint = line.valve + u'|' + line.section;
        QVERIFY(project.setJointChoice(joint, { FittingWay::Union, {} }));
        const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
        const QString pipe = addPipe(project, line.section, 1, machine, u"cold"_s, 8, system);
        QVERIFY(!pipe.isEmpty());
        if (open)
            QVERIFY(simulation.setOpen(line.section, 1, true));
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.setOpen(line.valve, 0, true));
        if (!breaks) {
            QCOMPARE(simulation.broken(), (QStringList{ joint, line.section }));
            QVERIFY(!simulation.breakOf(pipe));
            return;
        }
        QCOMPARE(simulation.broken(), (QStringList{ joint, pipe, line.section }));
        const Break broke = simulation.breakOf(pipe).value_or(Break{});
        VERIFY_NEAR(broke.at, 12);
        VERIFY_NEAR(broke.rated, 10);

        // The joint and the manifold seep at the manifold's inlet, the pipe behind its outlet.
        const double inlet
                = 12 / (1 + bv * std::pow(2 / std::sqrt(S) + 1 / std::sqrt(S + outletR), 2));
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(
                kinds(leaks),
                (QList<LeakKind>{ LeakKind::JointDamage, LeakKind::PipeDamage, LeakKind::Damage }));
        QCOMPARE(leaks[1].key, u"damage:"_s + pipe);
        QCOMPARE(leaks[1].id, pipe);
        VERIFY_NEAR(leaks[1].flow, std::sqrt(inlet / (S + outletR)));
        const QList<QPointF> route = project.pipeRoutes().value(pipe);
        QVERIFY(route.size() >= 2);
        VERIFY_NEAR(distanceAlong(route, leaks[1].point), distanceAlong(route, route.last()) / 2);

        simulation.step(60);
        QCOMPARE(sources(simulation.puddles()), keys(leaks));
        QCOMPARE(simulation.puddles()[1].x, leaks[1].point.x());
        VERIFY_LITRES(simulation.puddles()[1].litres, leaks[1].flow * 60 / 60);

        // Moving the machine moves the pipe's middle.
        QVERIFY(project.moveFixture(machine, 800));
        const QList<QPointF> moved = project.pipeRoutes().value(pipe);
        QVERIFY(moved != route);
        VERIFY_NEAR(distanceAlong(moved, simulation.leaks()[1].point),
                    distanceAlong(moved, moved.last()) / 2);
    }

    void brokenIsKeptByHowItIsMade()
    {
        {
            // A cold sectionLine with a washing machine on a metal-plastic pipe.
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const SectionLine line = sectionLine(project, Line::Cold);
            const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
            const QString id = addPipe(project, line.section, 1, machine, u"cold"_s, 8, u"mp-16"_s);
            QVERIFY(simulation.setOpen(line.valve, 0, true));
            QVERIFY(simulation.setOpen(line.section, 1, true));
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
            const Pipe metalPlastic = *project.pipe(id);
            QCOMPARE(simulation.broken(), (QStringList{ id, line.section }));

            Pipe welded = metalPlastic;
            welded.system = u"ppr-20"_s;
            QVERIFY(project.updatePipe(welded));
            QVERIFY(!simulation.breakOf(id));
            QCOMPARE(simulation.broken(), QStringList{ line.section });
            QVERIFY(project.updatePipe(metalPlastic));
            VERIFY_NEAR(simulation.breakOf(id).value_or(Break{}).at, 12);

            QVERIFY(project.removePipe(id));
            QCOMPARE(simulation.broken(), QStringList{ line.section });
            QCOMPARE(project.addPipe(metalPlastic), id);
            VERIFY_NEAR(simulation.breakOf(id).value_or(Break{}).at, 12);
        }
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MeterLine line = meterLine(project);
        QVERIFY(simulation.setOpen(line.first, 0, true));
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
        QCOMPARE(simulation.broken(), (QStringList{ line.above, line.below }));
        const QHash<QString, JointChoice> plain = project.jointChoices();
        QVERIFY(project.setJointChoice(line.above, { FittingWay::Union, {} }));
        QVERIFY(!simulation.breakOf(line.above));
        QCOMPARE(keys(simulation.leaks()), QStringList{ u"damage:"_s + line.below });
        project.restoreJointChoices(plain);
        VERIFY_NEAR(simulation.breakOf(line.above).value_or(Break{}).at, 12);
        QCOMPARE(simulation.broken(), (QStringList{ line.above, line.below }));
    }

    void jointSealedWrongAndBrokenHasBothLeaks()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MeterLine line = meterLine(project);
        const qsizetype seals = project.joint(line.above).value_or(Joint{}).seals.size();
        QVERIFY(project.setJointChoice(line.above,
                                       { FittingWay::Plain, QStringList(seals, u"gasket"_s) }));
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.setOpen(line.first, 0, true));
        QCOMPARE(keys(simulation.leaks()),
                 (QStringList{ u"joint:"_s + line.above, u"damage:"_s + line.above,
                               u"damage:"_s + line.below }));
    }

    void replacingMakesItWhole()
    {
        {
            // A cold ball valve, a check valve (rated 10) and a closed ball valve, over 12 bar.
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
            const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
            QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 2).isEmpty());
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
            QVERIFY(simulation.setOpen(first, 0, true));
            simulation.step(30);
            const double puddled = simulation.puddles().first().litres;
            QVERIFY(puddled > 0);
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
            QVERIFY(simulation.breakOf(check));
            QVERIFY(simulation.replaceBroken(check));
            QVERIFY(!simulation.breakOf(check));
            QVERIFY(simulation.broken().isEmpty());
            QVERIFY(simulation.leaks().isEmpty());
            QVERIFY(!simulation.replaceBroken(check));
            QVERIFY(simulation.isOpen(first)); // valves stay as they were
            QCOMPARE(simulation.puddles().first().litres, puddled);
        }
        {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const MeterLine line = meterLine(project);
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
            QVERIFY(simulation.setOpen(line.first, 0, true));
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
            QCOMPARE(simulation.broken(), (QStringList{ line.above, line.below }));
            QVERIFY(simulation.replaceBroken(line.above));
            QVERIFY(!simulation.breakOf(line.above));
            QCOMPARE(keys(simulation.leaks()), QStringList{ u"damage:"_s + line.below });
            QVERIFY(!simulation.replaceBroken(line.above));
            QVERIFY(simulation.replaceBroken(line.below));
            QVERIFY(simulation.leaks().isEmpty());
        }
        {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const SectionLine line = sectionLine(project, Line::Cold);
            const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
            const QString pipe
                    = addPipe(project, line.section, 1, machine, u"cold"_s, 8, u"mp-16"_s);
            QVERIFY(simulation.setOpen(line.valve, 0, true));
            QVERIFY(simulation.setOpen(line.section, 1, true));
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
            QVERIFY(simulation.breakOf(pipe));
            QVERIFY(simulation.replaceBroken(pipe));
            QVERIFY(!simulation.breakOf(pipe));
            QCOMPARE(simulation.broken(), QStringList{ line.section });
            QVERIFY(!simulation.replaceBroken(pipe));
        }
        {
            // A meter rated 8 breaks at 12 bar; a new one starts at 0 with a clean mesh.
            Catalog weak = embeddedCatalog();
            for (PartType &type : weak.parts) {
                if (type.id == u"meter")
                    type.ratedPressure = 8;
            }
            Project project(weak);
            Simulation simulation(project);
            const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
            const QString meter = add(project, u"meter"_s, Line::Cold, 1);
            const QString section
                    = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
            addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
            const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
            addPipe(project, section, 1, machine, u"cold"_s);
            QVERIFY(simulation.setOpen(valve, 0, true));
            QVERIFY(simulation.setOpen(section, 1, true));
            QVERIFY(simulation.setOn(machine, true));
            simulation.step(60);
            QVERIFY(simulation.meterLitres(meter) > 0);
            QVERIFY(simulation.caught(meter) > 0);
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
            QVERIFY(simulation.breakOf(meter));
            project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
            QVERIFY(simulation.replaceBroken(meter));
            QCOMPARE(simulation.meterLitres(meter), 0.0);
            QCOMPARE(simulation.caught(meter), 0.0);
            QVERIFY(simulation.isOpen(valve));
        }
    }

    void replacingAtTheSamePressureBreaksItAgain()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 2).isEmpty());
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.setOpen(first, 0, true));
        QVERIFY(simulation.replaceBroken(check));
        VERIFY_NEAR(simulation.breakOf(check).value_or(Break{}).at, 12);
        QVERIFY(!simulation.leaks().isEmpty());
    }

    void replaceAllTakesOnlyTheUnitsOwn()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 2).isEmpty());
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.setOpen(first, 0, true));
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
        const PlacedPart part = *project.part(check);
        const std::optional<Spot> spot = project.spot(check);
        if (!spot)
            QFAIL("no spot for the check valve");
        QVERIFY(project.removePart(check));
        QVERIFY(!simulation.replaceAllBroken()); // nothing of the unit's own is broken
        QCOMPARE(project.addPart(part, *spot), check);
        VERIFY_NEAR(simulation.breakOf(check).value_or(Break{}).at, 12);
        QVERIFY(simulation.replaceAllBroken());
        QVERIFY(simulation.broken().isEmpty());
        QVERIFY(!simulation.replaceAllBroken());
    }

    void replacingDropsTheTest()
    {
        // A ball valve, a check valve rated 8 and the pump at the last port: pumped to 9 bar, the
        // check valve breaks and the test fails.
        Catalog weak = embeddedCatalog();
        for (PartType &type : weak.parts) {
            if (type.id == u"check-valve")
                type.ratedPressure = 8;
        }
        Project project(weak);
        Simulation simulation(project);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 0).isEmpty());
        const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
        QVERIFY(simulation.setTestMode(true));
        QVERIFY(simulation.attachPump({ check, u"out"_s }));
        for (int stroke = 0; stroke < 9; ++stroke)
            QVERIFY(simulation.stroke());
        simulation.step(1800);
        while (simulation.release()) { }
        simulation.step(1800);
        QCOMPARE(simulation.testStage(), TestStage::Done);
        VERIFY_NEAR(simulation.needle(), 0);
        QVERIFY(simulation.breakOf(check));
        QVERIFY(simulation.replaceBroken(check));
        QCOMPARE(simulation.testStage(), TestStage::None);
    }

    void faultAndDamageSurviveRemoveAndUndo()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 2).isEmpty());
        const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        QVERIFY(simulation.setOpen(first, 0, true));
        QVERIFY(simulation.setFault(machine, FixtureFault::Drip));
        VERIFY_NEAR(simulation.damagePressure(check), 12);

        const PlacedFixture fixture = *project.fixture(machine);
        QVERIFY(project.removeFixture(machine));
        QCOMPARE(project.addFixture(fixture), machine);
        QCOMPARE(simulation.fault(machine), FixtureFault::Drip);

        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 4);
        const PlacedPart part = *project.part(check);
        const std::optional<Spot> spot = project.spot(check);
        if (!spot)
            QFAIL("no spot for the check valve");
        QVERIFY(project.removePart(check));
        QCOMPARE(project.addPart(part, *spot), check);
        VERIFY_NEAR(simulation.damagePressure(check), 12);
    }

    // A cold line of a ball valve, a meter, a check valve (rated 10), and a manifold-2 with a
    // cistern on outlet 1 and a washing machine on outlet 2. A controller and a sensor at the check
    // valve.
    void resetStartsTheWaterFresh()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString meter = add(project, u"meter"_s, Line::Cold, 1);
        const QString check = add(project, u"check-valve"_s, Line::Cold, 2);
        const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
        addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
        const QString cistern = project.addFixture({ {}, u"toilet-cistern"_s, 480 });
        const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
        addPipe(project, section, 1, cistern, u"cold"_s, 1.5);
        addPipe(project, section, 2, machine, u"cold"_s);
        QVERIFY(!addController(project).isEmpty());
        const QString sensor = addSensorAround(project, project.partRect(check).center().x());

        const bool valveStart = simulation.isOpen(valve);
        const bool outletStart = simulation.isOpen(section, 1);
        const bool machineStart = simulation.isOn(machine);
        const bool cisternStart = simulation.isOn(cistern);
        const double tank = simulation.tankLevel(cistern);

        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12);
        project.setValue(riserId(Line::Hot), EngineeringValue::DayPressure, 6);
        QVERIFY(simulation.setOpen(valve, 0, true));
        QVERIFY(simulation.setOpen(section, 1, true));
        QVERIFY(simulation.setOpen(section, 2, true));
        QVERIFY(simulation.setOn(machine, true));
        QVERIFY(simulation.setOn(cistern, true));
        QVERIFY(simulation.setFault(machine, FixtureFault::BurstHose));
        simulation.step(30);
        VERIFY_NEAR(simulation.damagePressure(check), 12);
        QVERIFY(simulation.meterLitres(meter) > 0);
        QVERIFY(simulation.tankLevel(cistern) < tank);
        QVERIFY(!simulation.puddles().isEmpty());
        QVERIFY(simulation.isWet(sensor));
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(!simulation.conditions().isEmpty());

        QSignalSpy solved(&simulation, &Simulation::solved);
        simulation.reset();
        QCOMPARE(solved.size(), 1);
        QCOMPARE(simulation.isOpen(valve), valveStart);
        QCOMPARE(simulation.isOpen(section, 1), outletStart);
        QCOMPARE(simulation.isOn(machine), machineStart);
        QCOMPARE(simulation.isOn(cistern), cisternStart);
        QCOMPARE(simulation.fault(machine), FixtureFault::None);
        VERIFY_NEAR(simulation.damagePressure(check), 0);
        VERIFY_LITRES(simulation.tankLevel(cistern), tank);
        VERIFY_LITRES(simulation.meterLitres(meter), 0);
        QVERIFY(simulation.puddles().isEmpty());
        QVERIFY(!simulation.isWet(sensor));
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        QVERIFY(simulation.conditions().isEmpty());
        VERIFY_SECONDS(simulation.elapsed(), 0);
        VERIFY_NEAR(simulation.riserPressure(Line::Cold), 12);
        VERIFY_NEAR(simulation.riserPressure(Line::Hot), 6);

        QVERIFY(simulation.setOpen(valve, 0, true));
        QVERIFY(simulation.setOpen(section, 1, true));
        QVERIFY(simulation.setOn(cistern, true));
        simulation.step(10);
        VERIFY_SECONDS(simulation.elapsed(), 10);
        QVERIFY(simulation.meterLitres(meter) > 0);
    }

    void leaksListPoursFirst()
    {
        // The tee's side port pours, the riser joint has a gasket on its thread, and the washing
        // machine's hose bursts.
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString tee = add(project, u"tee"_s, Line::Cold, 1);
        const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
        addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
        const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
        QVERIFY(!addPipe(project, section, 1, machine, u"cold"_s).isEmpty());
        QVERIFY(project.setJointChoice(riserId(Line::Cold) + u'|' + valve,
                                       { FittingWay::Plain, { u"gasket"_s } }));
        QVERIFY(simulation.setOpen(valve, 0, true));
        QVERIFY(simulation.setOpen(section, 1, true));
        QVERIFY(simulation.setFault(machine, FixtureFault::BurstHose));

        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(kinds(leaks),
                 (QList<LeakKind>{ LeakKind::Pour, LeakKind::Joint, LeakKind::Fault }));
        const QList<Pour> pours = simulation.pours();
        QCOMPARE(pours.size(), 1);
        for (qsizetype i = 0; i < pours.size(); ++i) {
            const Pour &pour = pours[i];
            QCOMPARE(pour.id, tee);
            QCOMPARE(leaks[i].kind, LeakKind::Pour);
            QCOMPARE(leaks[i].key, u"pour:%1/%2"_s.arg(pour.id, pour.port));
            QCOMPARE(leaks[i].id, pour.id);
            QCOMPARE(leaks[i].port, pour.port);
            QCOMPARE(leaks[i].flow, pour.flow);
            QCOMPARE(leaks[i].point, project.portPosition(pour.id, pour.port));
        }
    }

    void leaksFillTheirPuddles()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString key = riserSeep(project);
        QCOMPARE(simulation.leaks().size(), 1);
        QVERIFY(simulation.puddles().isEmpty());

        simulation.step(60);
        const QList<Puddle> puddles = simulation.puddles();
        QCOMPARE(puddles.size(), 1);
        QCOMPARE(puddles[0].source, u"joint:"_s + key);
        QCOMPARE(puddles[0].x, ColdX);
        VERIFY_LITRES(puddles[0].litres, riserQ * 60 / 60);
        const QList<Stretch> wet = simulation.floor();
        QCOMPARE(wet.size(), 1);
        const double half = 300 * std::sqrt(riserQ) / 2;
        VERIFY_NEAR(wet[0].left, ColdX - half);
        VERIFY_NEAR(wet[0].right, ColdX + half);
        VERIFY_LITRES(wet[0].litres, riserQ);
    }

    void waterStaysWhenTheLeakStops()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString key = riserSeep(project);
        const QHash<QString, JointChoice> wrong = project.jointChoices();
        simulation.step(60);

        QVERIFY(project.setJointChoice(key, {}));
        QVERIFY(simulation.leaks().isEmpty());
        simulation.step(60);
        QCOMPARE(simulation.puddles().size(), 1);
        VERIFY_LITRES(simulation.puddles()[0].litres, riserQ);

        project.restoreJointChoices(wrong);
        QCOMPARE(simulation.leaks().size(), 1);
        simulation.step(60);
        QCOMPARE(simulation.puddles().size(), 1);
        VERIFY_LITRES(simulation.puddles()[0].litres, 2 * riserQ);
    }

    void movedLeakStartsANewPuddle()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineUnit unit = machineUnit(project, simulation);
        QVERIFY(simulation.setFault(unit.machine, FixtureFault::BurstHose));
        const double flow = std::sqrt(4 / (bv + outletR + pipe8 + pourR(15)));
        const double oldX = project.portPosition(unit.machine, u"cold"_s).x();
        simulation.step(10);

        QVERIFY(project.moveFixture(unit.machine, project.fixture(unit.machine)->x + 300));
        const double newX = project.portPosition(unit.machine, u"cold"_s).x();
        QCOMPARE(newX, oldX + 300);
        simulation.step(10);
        const QList<Puddle> puddles = simulation.puddles();
        QCOMPARE(puddles.size(), 2);
        QCOMPARE(puddles[0].source, u"fault:"_s + unit.machine);
        QCOMPARE(puddles[0].x, oldX);
        VERIFY_LITRES(puddles[0].litres, flow * 10 / 60);
        QCOMPARE(puddles[1].source, u"fault:"_s + unit.machine);
        QCOMPARE(puddles[1].x, newX);
        VERIFY_LITRES(puddles[1].litres, flow * 10 / 60);
    }

    void sensorGetsWetAtTheExactMoment()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        riserSeep(project);
        const QString sensor = addSensor(project, ColdX + 100);
        QVERIFY(!sensor.isEmpty());
        // The puddle reaches 100 mm from its centre when it is 200 mm across: 300·√L = 2·100.
        const double wetAt = (2 * 100.0 / 300) * (2 * 100.0 / 300) / riserQ * 60;

        simulation.step(wetAt - 1);
        QVERIFY(!simulation.isWet(sensor));
        QVERIFY(simulation.wetSensors().isEmpty());
        simulation.step(2);
        QVERIFY(simulation.isWet(sensor));
        QCOMPARE(simulation.wetSensors(), QStringList{ sensor });
        QCOMPARE(simulation.puddles().size(), 1);
        VERIFY_LITRES(simulation.puddles()[0].litres, riserQ * (wetAt + 1) / 60);
    }

    void sensorPlacedInAPuddleIsWet()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        riserSeep(project);
        simulation.step(60);

        // riserQ L is 300·√riserQ ≈ 102 mm across; the sensor's picture is centred on it.
        const QString sensor = addSensor(project, ColdX - 35);
        QVERIFY(!sensor.isEmpty());
        QVERIFY(simulation.isWet(sensor));
        QCOMPARE(simulation.wetSensors(), QStringList{ sensor });
        QCOMPARE(simulation.elapsed(), 60.0);
    }

    void puddleStopsAtItsCap()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        riserSeep(project);
        const QString sensor = addSensor(project, ColdX + 301);
        QVERIFY(!sensor.isEmpty());

        simulation.step(3600);
        QVERIFY(!simulation.isWet(sensor));
        QCOMPARE(simulation.puddles().size(), 1);
        VERIFY_LITRES(simulation.puddles()[0].litres, riserQ * 60);
    }

    // The cold riser seeps at x 130 and a washing machine's cold hose drips at x 220, so their
    // puddles join in one stretch; the hot riser seeps at x 710, a stretch of its own. The sensor
    // is reached by the cold riser's puddle only.
    void mopDriesTheSensorAndClearsItsStretch()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const SectionLine cold = sectionLine(project, Line::Cold);
        const QString machine = project.addFixture({ {}, u"washing-machine"_s, 220 - 88 });
        QCOMPARE(project.portPosition(machine, u"cold"_s).x(), 220.0);
        QVERIFY(!addPipe(project, cold.section, 1, machine, u"cold"_s).isEmpty());
        QVERIFY(simulation.setOpen(cold.valve, 0, true));
        QVERIFY(simulation.setOpen(cold.section, 1, true));
        QVERIFY(simulation.setFault(machine, FixtureFault::Drip));
        const QString coldKey = riserId(Line::Cold) + u'|' + cold.valve;
        QVERIFY(project.setJointChoice(coldKey, { FittingWay::Plain, { u"gasket"_s } }));
        const QString hotKey = riserSeep(project, Line::Hot);
        QCOMPARE(simulation.leaks().size(), 3);
        const QString sensor = addSensor(project, 40);
        QVERIFY(!sensor.isEmpty());

        simulation.step(60);
        QCOMPARE(simulation.puddles().size(), 3);
        QCOMPARE(simulation.floor().size(), 2);
        QVERIFY(simulation.isWet(sensor));

        QSignalSpy advanced(&simulation, &Simulation::advanced);
        const QRectF picture = project.partRect(sensor);
        QVERIFY(simulation.mop(picture.left(), picture.right()));
        QCOMPARE(advanced.count(), 1);
        QCOMPARE(sources(simulation.puddles()), QStringList{ u"joint:"_s + hotKey });
        VERIFY_LITRES(simulation.puddles()[0].litres, riserQ);
        QCOMPARE(simulation.floor().size(), 1);
        QVERIFY(!simulation.isWet(sensor));
        QVERIFY(simulation.wetSensors().isEmpty());
        QVERIFY(!simulation.mop(picture.left(), picture.right()));

        simulation.step(60);
        const QList<Puddle> puddles = simulation.puddles();
        QCOMPARE(sources(puddles),
                 (QStringList{ u"joint:"_s + hotKey, u"joint:"_s + coldKey,
                               u"fault:"_s + machine }));
        VERIFY_LITRES(puddles[0].litres, 2 * riserQ);
        VERIFY_LITRES(puddles[1].litres, riserQ);
    }

    // The sensor is centred on the cold riser's water, as in sensorPlacedInAPuddleIsWet.
    void wetSensorsWithoutAControllerCloseNothing()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString motorized = add(project, u"motorized-valve"_s, Line::Cold, 1);
        QVERIFY(project.setJointChoice(riserId(Line::Cold) + u'|' + first,
                                       { FittingWay::Plain, { u"gasket"_s } }));
        QVERIFY(!addSensor(project, ColdX - 35).isEmpty());
        QVERIFY(simulation.isOpen(motorized));

        simulation.step(60);
        QVERIFY(simulation.isOpen(motorized));
    }

    // The sensor's picture covers x 130, so the riser's water wets it once the puddle holds
    // WettingLitres; the cold ball valve is open and the hot one closed.
    void alarmShutsEveryMotorizedValveAfterTheDrive()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        QVERIFY(!addController(project).isEmpty());
        QVERIFY(!addSensorAround(project, ColdX).isEmpty());
        QVERIFY(simulation.setOpen(unit.cold.valve, 0, true));
        const double wetAt = WettingLitres / riserQ * 60;

        simulation.step(1);
        QCOMPARE(simulation.alarmState(), AlarmState::Closing);
        VERIFY_SECONDS(simulation.driveTimeLeft(), DriveTime - (1 - wetAt));
        QVERIFY(simulation.isOpen(unit.cold.motorized));
        QVERIFY(simulation.isOpen(unit.hot.motorized));

        simulation.step(9.5);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(!simulation.isOpen(unit.cold.motorized));
        QVERIFY(!simulation.isOpen(unit.hot.motorized));
        QVERIFY(simulation.isOpen(unit.cold.valve));
        QVERIFY(!simulation.isOpen(unit.hot.valve));
    }

    void leakAboveTheMotorizedValveKeepsGoing()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        QVERIFY(!addController(project).isEmpty());
        QVERIFY(!addSensorAround(project, ColdX).isEmpty());
        QVERIFY(simulation.setOpen(unit.cold.valve, 0, true));
        simulation.step(10.5);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QCOMPARE(simulation.puddles().size(), 1);
        const double before = simulation.puddles()[0].litres;

        simulation.step(60);
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(leaks.size(), 1);
        QCOMPARE(leaks[0].key, u"joint:"_s + unit.riserKey);
        VERIFY_NEAR(leaks[0].flow, riserQ);
        QCOMPARE(simulation.puddles().size(), 1);
        VERIFY_LITRES(simulation.puddles()[0].litres - before, riserQ * 60 / 60);
    }

    void heldValvesRefuseSetOpen()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        QVERIFY(!addController(project).isEmpty());
        QVERIFY(!addSensorAround(project, ColdX).isEmpty());
        QVERIFY(simulation.isMotorized(unit.cold.motorized));
        QVERIFY(!simulation.isMotorized(unit.cold.valve));
        QVERIFY(!simulation.holdsValves());

        simulation.step(1);
        QCOMPARE(simulation.alarmState(), AlarmState::Closing);
        QVERIFY(simulation.holdsValves());
        QVERIFY(!simulation.setOpen(unit.cold.motorized, 0, true));
        QVERIFY(!simulation.setOpen(unit.cold.motorized, 0, false));
        QVERIFY(simulation.isOpen(unit.cold.motorized));
        QVERIFY(simulation.setOpen(unit.cold.valve, 0, true));
        QVERIFY(simulation.setOpen(unit.cold.valve, 0, false));

        simulation.step(10);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(simulation.holdsValves());
        QVERIFY(!simulation.setOpen(unit.cold.motorized, 0, true));
        QVERIFY(!simulation.setOpen(unit.cold.motorized, 0, false));
        QVERIFY(!simulation.isOpen(unit.cold.motorized));
        QVERIFY(simulation.setOpen(unit.cold.valve, 0, true));
        QVERIFY(simulation.setOpen(unit.cold.valve, 0, false));
    }

    // The hot riser joint seeps too, at x 710; each riser's water wets its own sensor.
    void resetNeedsEverySensorDry()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        QVERIFY(project.setJointChoice(riserId(Line::Hot) + u'|' + unit.hot.valve,
                                       { FittingWay::Plain, { u"gasket"_s } }));
        QVERIFY(!addController(project).isEmpty());
        const QString cold = addSensorAround(project, ColdX);
        const QString hot = addSensorAround(project, HotX);
        simulation.step(10.5);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QCOMPARE(simulation.wetSensors(), (QStringList{ cold, hot }));
        QVERIFY(!simulation.resetController());

        const QRectF coldPicture = project.partRect(cold);
        QVERIFY(simulation.mop(coldPicture.left(), coldPicture.right()));
        QCOMPARE(simulation.wetSensors(), QStringList{ hot });
        QVERIFY(!simulation.resetController());
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(!simulation.isOpen(unit.cold.motorized));

        const QRectF hotPicture = project.partRect(hot);
        QVERIFY(simulation.mop(hotPicture.left(), hotPicture.right()));
        QVERIFY(simulation.resetController());
        QVERIFY(simulation.isOpen(unit.cold.motorized));
        QVERIFY(simulation.isOpen(unit.hot.motorized));
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        QVERIFY(!simulation.holdsValves());

        simulation.step(1);
        QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    }

    void resetDuringTheDriveCancelsIt()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        QVERIFY(!addController(project).isEmpty());
        const QString sensor = addSensorAround(project, ColdX);
        simulation.step(1);
        QCOMPARE(simulation.alarmState(), AlarmState::Closing);

        QVERIFY(project.setJointChoice(unit.riserKey, {}));
        QVERIFY(simulation.leaks().isEmpty());
        const QRectF picture = project.partRect(sensor);
        QVERIFY(simulation.mop(picture.left(), picture.right()));
        QVERIFY(simulation.resetController());
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        QVERIFY(std::isinf(simulation.driveTimeLeft()));

        simulation.step(20);
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        QVERIFY(simulation.isOpen(unit.cold.motorized));
        QVERIFY(simulation.isOpen(unit.hot.motorized));
    }

    void resetRefusedWhileWatchingOrWithoutAController()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        guardedUnit(project);
        const QString sensor = addSensorAround(project, ColdX);
        const QRectF picture = project.partRect(sensor);
        QVERIFY(!simulation.resetController());
        simulation.step(1);
        QVERIFY(!simulation.resetController());
        QVERIFY(simulation.mop(picture.left(), picture.right()));
        QVERIFY(!simulation.resetController());

        // Watching, every sensor dry.
        const QString controller = addController(project);
        QVERIFY(!controller.isEmpty());
        QVERIFY(!simulation.resetController());
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);

        // The controller is taken away after its drive, and every sensor is dried.
        simulation.step(11);
        QVERIFY(project.removePart(controller));
        QVERIFY(simulation.mop(picture.left(), picture.right()));
        QVERIFY(!simulation.resetController());
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        QVERIFY(!simulation.holdsValves());
    }

    // Two ball valves, the first open, and no motorized valve.
    void noMotorizedValveStillAlarms()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString key = riserSeep(project);
        QVERIFY(!addController(project).isEmpty());
        QVERIFY(!addSensorAround(project, ColdX).isEmpty());
        const QString first = project.lineParts(Line::Cold)[0].id;
        const QString second = project.lineParts(Line::Cold)[1].id;
        QVERIFY(simulation.setOpen(first, 0, true));

        simulation.step(10.5);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(simulation.holdsValves());
        QVERIFY(simulation.isOpen(first));
        QVERIFY(!simulation.isOpen(second));
        const QList<Leak> leaks = simulation.leaks();
        QCOMPARE(leaks.size(), 1);
        QCOMPARE(leaks[0].key, u"joint:"_s + key);
        VERIFY_NEAR(leaks[0].flow, riserQ);
    }

    void controllerPlacedWhileWetAlarmsAtOnce()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        const QString sensor = addSensorAround(project, ColdX);
        simulation.step(1);
        QVERIFY(simulation.isWet(sensor));
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);

        QVERIFY(!addController(project).isEmpty());
        QCOMPARE(simulation.alarmState(), AlarmState::Closing);
        QCOMPARE(simulation.driveTimeLeft(), DriveTime);
        QVERIFY(simulation.isOpen(unit.cold.motorized));
    }

    void controllerStateSurvivesRemoveAndUndo()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        const QString controller = addController(project);
        QVERIFY(!addSensorAround(project, ColdX).isEmpty());
        simulation.step(10.5);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(simulation.holdsValves());

        const PlacedPart part = *project.part(controller);
        const std::optional<Spot> spot = project.spot(controller);
        if (!spot)
            QFAIL("no spot for the controller");
        QVERIFY(project.removePart(controller));
        QVERIFY(!simulation.holdsValves());
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        QVERIFY(simulation.setOpen(unit.cold.motorized, 0, true));

        QCOMPARE(project.addPart(part, *spot), controller);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(simulation.holdsValves());
        QVERIFY(!simulation.setOpen(unit.hot.motorized, 0, true));
    }

    // The sensor's picture starts 100 mm right of the cold riser's water, as in
    // sensorGetsWetAtTheExactMoment. The hot line pours from its outlet 1 until the hot motorized
    // valve shuts, so that pour's puddle tells the moment the valves shut.
    void alarmMomentIsTheSameAtEverySpeed()
    {
        const auto setUp = [](Project &project, Simulation &simulation) {
            const GuardedUnit unit = guardedUnit(project);
            addController(project);
            addSensor(project, ColdX + 100);
            simulation.setOpen(unit.hot.valve, 0, true);
            simulation.setOpen(unit.hot.section, 1, true);
            return unit;
        };
        Project whole(embeddedCatalog());
        Simulation wholeSimulation(whole);
        const GuardedUnit wholeUnit = setUp(whole, wholeSimulation);
        Project parts(embeddedCatalog());
        Simulation partsSimulation(parts);
        const GuardedUnit partsUnit = setUp(parts, partsSimulation);
        const QString pourKey = u"pour:"_s + wholeUnit.hot.section + u"/outlet-1"_s;
        const QList<Pour> pours = wholeSimulation.pours();
        QCOMPARE(pours.size(), 1);
        QCOMPARE(pours[0].id, wholeUnit.hot.section);
        VERIFY_NEAR(pours[0].flow, std::sqrt(4 / (bv + zeta15(0.3) + outletR + pourR(15))));
        const double wetAt = (2 * 100.0 / 300) * (2 * 100.0 / 300) / riserQ * 60;

        wholeSimulation.step(300);
        for (int i = 0; i < 100; ++i)
            partsSimulation.step(3);
        QCOMPARE(partsSimulation.elapsed(), wholeSimulation.elapsed());
        QCOMPARE(wholeSimulation.alarmState(), AlarmState::Shut);
        QCOMPARE(partsSimulation.alarmState(), AlarmState::Shut);
        QVERIFY(!wholeSimulation.isOpen(wholeUnit.cold.motorized));
        QVERIFY(!wholeSimulation.isOpen(wholeUnit.hot.motorized));
        QVERIFY(!partsSimulation.isOpen(partsUnit.cold.motorized));
        QVERIFY(!partsSimulation.isOpen(partsUnit.hot.motorized));
        const QList<Puddle> wholePuddles = wholeSimulation.puddles();
        const QList<Puddle> partsPuddles = partsSimulation.puddles();
        QCOMPARE(sources(partsPuddles), sources(wholePuddles));
        QCOMPARE(sources(wholePuddles), (QStringList{ pourKey, u"joint:"_s + wholeUnit.riserKey }));
        for (qsizetype i = 0; i < wholePuddles.size(); ++i)
            QVERIFY2(std::abs(partsPuddles[i].litres - wholePuddles[i].litres) <= 1e-9,
                     qPrintable(u"%1: %2 L, against %3 L in one step"_s.arg(wholePuddles[i].source)
                                        .arg(partsPuddles[i].litres, 0, 'g', 15)
                                        .arg(wholePuddles[i].litres, 0, 'g', 15)));
        // The pour ran from the start until the valves shut.
        VERIFY_SECONDS(wholePuddles[0].litres / pours[0].flow * 60, wetAt + DriveTime);
    }

    void conditionsInTheOrderTheyStarted()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const GuardedUnit unit = guardedUnit(project);
        const QString controller = addController(project);
        const QString sensor = addSensorAround(project, ColdX);
        const Condition leak{ Condition::Kind::Leak, u"joint:"_s + unit.riserKey };
        const Condition wet{ Condition::Kind::WetSensor, sensor };
        const Condition alarm{ Condition::Kind::Alarm, controller };
        const Condition shut{ Condition::Kind::ValvesShut, controller };
        QCOMPARE(named(simulation.conditions()), named({ leak }));

        QVERIFY(simulation.setOpen(unit.hot.valve, 0, true));
        QVERIFY(simulation.setOpen(unit.hot.section, 1, true));
        QCOMPARE(simulation.pours().size(), 1);
        QCOMPARE(named(simulation.conditions()), named({ leak }));

        simulation.step(1);
        QCOMPARE(named(simulation.conditions()), named({ leak, wet, alarm }));
        simulation.step(10);
        QCOMPARE(named(simulation.conditions()), named({ leak, wet, alarm, shut }));

        // A leak that starts last is listed last.
        const QString hotKey = riserId(Line::Hot) + u'|' + unit.hot.valve;
        QVERIFY(project.setJointChoice(hotKey, { FittingWay::Plain, { u"gasket"_s } }));
        const Condition hotLeak{ Condition::Kind::Leak, u"joint:"_s + hotKey };
        QCOMPARE(named(simulation.conditions()), named({ leak, wet, alarm, shut, hotLeak }));
        QVERIFY(project.setJointChoice(hotKey, {}));
        QCOMPARE(named(simulation.conditions()), named({ leak, wet, alarm, shut }));

        const QRectF picture = project.partRect(sensor);
        QVERIFY(simulation.mop(picture.left(), picture.right()));
        QCOMPARE(named(simulation.conditions()), named({ leak, alarm, shut }));
        QVERIFY(simulation.resetController());
        QCOMPARE(named(simulation.conditions()), named({ leak }));
    }
};

QTEST_APPLESS_MAIN(TestProtection)
#include "tst_protection.moc"
