// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/leaks.h"
#include "core/project.h"
#include "core/simulation.h"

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
        simulation.setRiserPressure(Line::Cold, 12);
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

        simulation.setRiserPressure(Line::Cold, 4);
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
        simulation.setRiserPressure(Line::Cold, 12);
        QVERIFY(simulation.setOpen(first, 0, true));
        VERIFY_NEAR(simulation.pressure(gauge, u"in"_s), 12);
        VERIFY_NEAR(simulation.damagePressure(gauge), 0);
        VERIFY_NEAR(simulation.damagePressure(tee), 0);
        QVERIFY(simulation.leaks().isEmpty());
    }

    void faultAndDamageSurviveRemoveAndUndo()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString first = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString check = add(project, u"check-valve"_s, Line::Cold, 1);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 2).isEmpty());
        const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
        simulation.setRiserPressure(Line::Cold, 12);
        QVERIFY(simulation.setOpen(first, 0, true));
        QVERIFY(simulation.setFault(machine, FixtureFault::Drip));
        VERIFY_NEAR(simulation.damagePressure(check), 12);

        const PlacedFixture fixture = *project.fixture(machine);
        QVERIFY(project.removeFixture(machine));
        QCOMPARE(project.addFixture(fixture), machine);
        QCOMPARE(simulation.fault(machine), FixtureFault::Drip);

        simulation.setRiserPressure(Line::Cold, 4);
        const PlacedPart part = *project.part(check);
        const std::optional<Spot> spot = project.spot(check);
        if (!spot)
            QFAIL("no spot for the check valve");
        QVERIFY(project.removePart(check));
        QCOMPARE(project.addPart(part, *spot), check);
        VERIFY_NEAR(simulation.damagePressure(check), 12);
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
};

QTEST_APPLESS_MAIN(TestProtection)
#include "tst_protection.moc"
