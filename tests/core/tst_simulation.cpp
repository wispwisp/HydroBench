// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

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

constexpr double MixerFlow = 7.2; // L/min, the kitchen mixer's design flow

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

bool allJointsFit(const Project &project)
{
    const QList<Joint> joints = project.joints();
    return std::ranges::all_of(joints, &Joint::fits);
}

// "<id>/<port>" of each pour, in order.
QStringList pourPorts(const Simulation &simulation)
{
    QStringList ports;
    for (const Pour &pour : simulation.pours())
        ports << pour.id + u'/' + pour.port;
    return ports;
}

struct ReducerLine
{
    QString valve, teeGauge, reducer, reducerGauge, section;
};

// A cold line: a ball valve, a tee with a gauge-10, the reducer with a gauge-10, and a manifold-3
// with a cap.
ReducerLine reducerLine(Project &project)
{
    ReducerLine line;
    line.valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString tee = add(project, u"tee"_s, Line::Cold, 1);
    line.teeGauge = addAt(project, u"gauge-10"_s, { .host = tee });
    line.reducer = add(project, u"reducer"_s, Line::Cold, 2);
    line.reducerGauge = addAt(project, u"gauge-10"_s, { .host = line.reducer });
    line.section = addAt(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
    return line;
}

struct MixerLine : ReducerLine
{
    QString mixer, pipe;
};

// reducerLine with a kitchen mixer whose cold inlet has a PPR 20 pipe of 8 m from outlet-1.
MixerLine mixerLine(Project &project)
{
    MixerLine line{ reducerLine(project), {}, {} };
    line.mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    line.pipe = addPipe(project, line.section, 1, line.mixer, u"cold"_s);
    return line;
}

// Opens the line's valve, outlet 1 and the mixer.
void runMixer(Simulation &simulation, const MixerLine &line)
{
    simulation.setOpen(line.valve, 0, true);
    simulation.setOpen(line.section, 1, true);
    simulation.setOn(line.mixer, true);
}

struct TimedLine : MixerLine
{
    QString meter, cistern, cisternPipe;
};

// mixerLine with a meter above the reducer and a toilet cistern piped from outlet 2 with 1.5 m of
// PPR 20. Outlet 2 starts closed.
TimedLine timedLine(Project &project)
{
    TimedLine line{ mixerLine(project), {}, {}, {} };
    line.meter = add(project, u"meter"_s, Line::Cold, 2);
    line.cistern = project.addFixture({ {}, u"toilet-cistern"_s, 480 });
    line.cisternPipe = addPipe(project, line.section, 2, line.cistern, u"cold"_s, 1.5);
    return line;
}

constexpr double CisternFlow = 6; // L/min, the cistern's design flow

double mixerAlone()
{
    return std::sqrt(3 / (zeta15(45) + zeta15(11) + pipeR(8, 14.4) + orificeR(MixerFlow)));
}

double cisternAlone()
{
    return std::sqrt(3 / (zeta15(45) + zeta15(11) + pipeR(1.5, 14.4) + orificeR(CisternFlow)));
}

// Opens the line's valve and outlet 2 only.
void feedCistern(Simulation &simulation, const TimedLine &line)
{
    simulation.setOpen(line.valve, 0, true);
    simulation.setOpen(line.section, 2, true);
}

struct MeteredLine
{
    QString valve, meter, section;
};

// A ball valve, a meter, and a manifold-2 with a cap.
MeteredLine meteredLine(Project &project, Line line)
{
    MeteredLine metered;
    metered.valve = add(project, u"ball-valve"_s, line, 0);
    metered.meter = add(project, u"meter"_s, line, 1);
    metered.section = addAt(project, u"manifold-2"_s, { .line = line, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = line });
    return metered;
}

struct TutorialLine
{
    QString reducer, gauge; // the gauge on the reducer's port
};

// The tutorial's line, as ADR 0014 lists it, less the types in `without`: its parts, the
// manifold-3 sections asked for and a cap.
TutorialLine tutorialLine(Project &project, Line line, int sections,
                          const QStringList &without = {})
{
    TutorialLine built;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s }) {
        if (without.contains(type))
            continue;
        const QString id = add(project, type, line, index++);
        if (type == u"reducer"_s) {
            built.reducer = id;
            built.gauge = addAt(project, u"gauge-10"_s, { .host = id });
        }
        if (type == u"tee"_s)
            addAt(project, u"arrestor"_s, { .host = id });
    }
    for (int i = 0; i < sections; ++i)
        addAt(project, u"manifold-3"_s, { .line = line, .index = i });
    if (!without.contains(u"manifold-cap"_s))
        addAt(project, u"manifold-cap"_s, { .line = line });
    return built;
}

struct WholeUnit
{
    TutorialLine cold, hot;
    QStringList fixtures; // kitchen mixer, washbasin, bath, cistern, washing machine, dishwasher
};

// The tutorial's unit: the cold line with two sections, the hot with one, and six fixtures, each
// piped with 8 m of PPR 20 from the next free outlet of each line it takes.
WholeUnit wholeUnit(Project &project, const QStringList &coldWithout = {},
                    const QStringList &hotWithout = {})
{
    WholeUnit unit{ tutorialLine(project, Line::Cold, 2, coldWithout),
                    tutorialLine(project, Line::Hot, 1, hotWithout),
                    {} };
    const QList<std::pair<QString, double>> fixtures
            = { { u"kitchen-mixer"_s, 20 },    { u"washbasin-mixer"_s, 160 },
                { u"bath-mixer"_s, 300 },      { u"toilet-cistern"_s, 480 },
                { u"washing-machine"_s, 610 }, { u"dishwasher"_s, 750 } };
    for (const auto &[type, x] : fixtures)
        unit.fixtures << project.addFixture({ {}, type, x });
    QList<PortRef> cold, hot;
    for (const PortRef &outlet : project.outlets())
        (project.spot(outlet.id)->line == Line::Cold ? cold : hot).append(outlet);
    for (qsizetype i = 0; i < unit.fixtures.size(); ++i) {
        project.addPipe({ {}, cold[i], { unit.fixtures[i], u"cold"_s }, u"ppr-20"_s, 8 });
        if (i < 3)
            project.addPipe({ {}, hot[i], { unit.fixtures[i], u"hot"_s }, u"ppr-20"_s, 8 });
    }
    return unit;
}

// Opens every valve on the lines and every piped outlet.
void openEverything(Simulation &simulation, const Project &project)
{
    for (const Line line : { Line::Cold, Line::Hot }) {
        for (const PlacedPart &part : project.lineParts(line))
            simulation.setOpen(part.id, 0, true);
    }
    for (const Pipe &pipe : project.pipes())
        simulation.setOpen(pipe.outlet.id, pipe.outlet.port.mid(7).toInt(), true); // "outlet-<n>"
}

constexpr double LawTolerance = 1e-5; // bar or L/min

// Why the answer breaks a law of ADR 0023, or "" if it keeps them: every element keeps its law in
// one of its states, water is conserved at every node but a riser's, and nothing is NaN.
QString brokenLaw(const Network &network, const Solution &solution)
{
    for (const double value : solution.pressures + solution.flows) {
        if (!std::isfinite(value))
            return u"not a number"_s;
    }
    const auto near = [](double a, double b) { return std::abs(a - b) <= LawTolerance; };
    const auto pressure
            = [&](int node) { return node == OpenAir ? 0.0 : solution.pressures[node]; };
    QList<double> gained(network.nodes);
    for (qsizetype i = 0; i < network.elements.size(); ++i) {
        const Element &element = network.elements[i];
        const double q = solution.flows[i];
        const double from = pressure(element.from);
        const double to = pressure(element.to);
        const double set = element.setPoint;
        const double loss = element.resistance * q * std::abs(q);
        const bool conducts = near(from - to, loss);
        const bool still = near(q, 0);
        bool kept = conducts;
        if (element.kind == ElementKind::OneWay) // open along it, or shut against it
            kept = (conducts && q >= -LawTolerance) || (still && from <= to + LawTolerance);
        if (element.kind == ElementKind::Reducer) {
            const bool open
                    = conducts && (q >= 0 ? from <= set + LawTolerance : to <= set + LawTolerance);
            const bool holding
                    = near(to, set - loss) && q >= -LawTolerance && from >= set - LawTolerance;
            const bool shut = still && to >= set - LawTolerance;
            kept = open || holding || shut;
        }
        if (!kept)
            return u"element %1 (kind %2, set %3): %4 L/min, %5 to %6 bar"_s.arg(i)
                    .arg(int(element.kind))
                    .arg(set)
                    .arg(q, 0, 'g', 10)
                    .arg(from, 0, 'g', 10)
                    .arg(to, 0, 'g', 10);
        if (element.from != OpenAir)
            gained[element.from] -= q;
        if (element.to != OpenAir)
            gained[element.to] += q;
    }
    for (int node = 0; node < network.nodes; ++node) {
        if (!network.sources.contains(node) && !near(gained[node], 0))
            return u"node %1 gains %2 L/min"_s.arg(node).arg(gained[node], 0, 'g', 10);
    }
    return {};
}

} // namespace

class TestSimulation : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QTest::failOnWarning(); // a solve that doesn't settle warns
    }

    void startingStates()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString ball = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString ballUnion = add(project, u"ball-valve-union"_s, Line::Cold, 1);
        const QString motor = add(project, u"motorized-valve"_s, Line::Cold, 2);
        const QString meter = add(project, u"meter"_s, Line::Cold, 3);
        const QString section = addAt(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
        QVERIFY(!section.isEmpty());
        for (const QString &id : { ball, ballUnion }) {
            QVERIFY(simulation.hasValve(id));
            QVERIFY(!simulation.isOpen(id));
        }
        QVERIFY(simulation.hasValve(motor));
        QVERIFY(simulation.isOpen(motor));
        for (int outlet = 1; outlet <= 3; ++outlet) {
            QVERIFY(simulation.hasValve(section, outlet));
            QVERIFY(!simulation.isOpen(section, outlet));
        }
        QVERIFY(!simulation.hasValve(meter));
        QVERIFY(!simulation.hasValve(section));
        QVERIFY(!simulation.hasValve(section, 4));

        const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
        const QString cistern = project.addFixture({ {}, u"toilet-cistern"_s, 480 });
        QVERIFY(!cistern.isEmpty());
        QVERIFY(!simulation.isOn(mixer));
        QVERIFY(!simulation.isOn(cistern));
        VERIFY_NEAR(simulation.tankLevel(cistern), 6);
        VERIFY_NEAR(simulation.tankLevel(mixer), 0);
        QVERIFY(simulation.pours().isEmpty());
    }

    void bareRisersAreDry()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        QVERIFY(simulation.pours().isEmpty());
        const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString meter = add(project, u"meter"_s, Line::Cold, 1);
        QVERIFY(simulation.setOpen(valve, 0, true));
        QCOMPARE(pourPorts(simulation), QStringList{ meter + u"/out"_s });
    }

    void closedValveKeepsTheLineDry()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString meter = add(project, u"meter"_s, Line::Cold, 1);
        QVERIFY(allJointsFit(project));
        QVERIFY(simulation.pours().isEmpty());

        QSignalSpy solved(&simulation, &Simulation::solved);
        QVERIFY(simulation.setOpen(valve, 0, true));
        QCOMPARE(solved.count(), 1);
        QCOMPARE(pourPorts(simulation), QStringList{ meter + u"/out"_s });
        VERIFY_NEAR(simulation.pours().value(0).flow,
                    std::sqrt(4 / (zeta15(0.3) + zeta15(9) + pourR(20))));

        QVERIFY(!simulation.setOpen(valve, 0, true));
        QCOMPARE(solved.count(), 1);
    }

    void gaugesReadBeforeAndAfterTheReducer()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const ReducerLine line = reducerLine(project);
        QVERIFY(allJointsFit(project));
        VERIFY_NEAR(simulation.gaugeReading(line.teeGauge), 0);
        VERIFY_NEAR(simulation.gaugeReading(line.reducerGauge), 0);

        QVERIFY(simulation.setOpen(line.valve, 0, true));
        VERIFY_NEAR(simulation.gaugeReading(line.teeGauge), 4.0);
        VERIFY_NEAR(simulation.gaugeReading(line.reducerGauge), 3.0);
        QVERIFY(simulation.pours().isEmpty());

        PlacedPart reducer = *project.part(line.reducer);
        reducer.setPoint = 2.5;
        QVERIFY(project.updatePart(reducer));
        VERIFY_NEAR(simulation.gaugeReading(line.reducerGauge), 2.5);
    }

    void fixtureFlowsThroughItsPipe()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerLine line = mixerLine(project);
        QVERIFY(!line.pipe.isEmpty());
        runMixer(simulation, line);
        const double flow
                = std::sqrt(3 / (zeta15(45) + zeta15(11) + pipeR(8, 14.4) + orificeR(MixerFlow)));
        VERIFY_NEAR(simulation.fixtureFlow(line.mixer), flow);
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.pipeFlow(line.pipe) > 0);
        VERIFY_NEAR(simulation.gaugeReading(line.reducerGauge), 3 - zeta15(45) * flow * flow);
        QVERIFY(simulation.pours().isEmpty());
    }

    void secondFixtureLowersTheFirst()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerLine line = mixerLine(project);
        runMixer(simulation, line);
        const double alone = simulation.fixtureFlow(line.mixer);
        QVERIFY(alone > MinShownFlow);

        const QString basin = project.addFixture({ {}, u"washbasin-mixer"_s, 160 });
        QVERIFY(!addPipe(project, line.section, 2, basin, u"cold"_s, 2).isEmpty());
        QVERIFY(simulation.setOpen(line.section, 2, true));
        QVERIFY(simulation.setOn(basin, true));
        QVERIFY(simulation.fixtureFlow(basin) > MinShownFlow);
        QVERIFY(simulation.fixtureFlow(line.mixer) < alone);
    }

    void longThinPipeCutsTheFlow()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerLine line = mixerLine(project);
        runMixer(simulation, line);
        Pipe pipe = *project.pipe(line.pipe);
        pipe.system = u"pex-16"_s;
        pipe.length = 50;
        QVERIFY(project.updatePipe(pipe));
        VERIFY_NEAR(
                simulation.fixtureFlow(line.mixer),
                std::sqrt(3 / (zeta15(45) + zeta15(11) + pipeR(50, 11.6) + orificeR(MixerFlow))));
    }

    void openPortsPour()
    {
        {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
            const QString tee = add(project, u"tee"_s, Line::Cold, 1);
            addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
            addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
            QVERIFY(allJointsFit(project));
            QVERIFY(simulation.setOpen(valve, 0, true));
            QCOMPARE(pourPorts(simulation), QStringList{ tee + u"/side"_s });
            VERIFY_NEAR(simulation.pours().value(0).flow, std::sqrt(4 / (zeta15(0.3) + pourR(15))));
        }
        {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
            addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
            const QString last
                    = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 1 });
            QVERIFY(allJointsFit(project));
            QVERIFY(simulation.setOpen(valve, 0, true));
            QCOMPARE(pourPorts(simulation), QStringList{ last + u"/out"_s });
            VERIFY_NEAR(simulation.pours().value(0).flow,
                        std::sqrt(4 / (zeta15(0.3) + 2 * zeta15(0.16) + pourR(20))));
        }
        {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
            const QString section
                    = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
            addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
            QVERIFY(allJointsFit(project));
            QVERIFY(simulation.setOpen(valve, 0, true));
            QVERIFY(simulation.pours().isEmpty());
            QVERIFY(simulation.setOpen(section, 2, true));
            QCOMPARE(pourPorts(simulation), QStringList{ section + u"/outlet-2"_s });
            VERIFY_NEAR(simulation.pours().value(0).flow,
                        std::sqrt(4 / (zeta15(0.3) + zeta15(11) + pourR(15))));
        }
        {
            // The arrestor on the reducer's ¼″ gauge port: no fitting can make that joint.
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
            const QString arrestor = addAt(project, u"arrestor"_s, { .host = reducer });
            QVERIFY(!arrestor.isEmpty());
            const std::optional<Joint> joint = project.joint(reducer + u'|' + arrestor);
            if (!joint)
                QFAIL("no joint between the reducer and the arrestor");
            QVERIFY(!joint->fits);
            addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
            QVERIFY(!addAt(project, u"manifold-cap"_s, { .line = Line::Cold }).isEmpty());
            QCOMPARE(pourPorts(simulation), QStringList{ reducer + u"/side"_s });
            VERIFY_NEAR(simulation.pours().value(0).flow, std::sqrt(3 / (zeta15(45) + pourR(8))));
        }
    }

    void backwardsPartsBlock_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<bool>("flipped");
        QTest::addColumn<double>("flow"); // out of outlet 1; 0: nothing pours
        const double outlet = zeta15(11) + pourR(15);
        const double check = std::sqrt(4 / (zeta15(4) + outlet));
        const double reducer = std::sqrt(3 / (zeta15(45) + outlet));
        const double strainer = std::sqrt(4 / (zeta15(8.2) + outlet));
        QTest::newRow("check valve") << u"check-valve"_s << false << check;
        QTest::newRow("check valve backwards") << u"check-valve"_s << true << 0.0;
        QTest::newRow("reducer") << u"reducer"_s << false << reducer;
        QTest::newRow("reducer backwards") << u"reducer"_s << true << 0.0;
        QTest::newRow("strainer") << u"y-strainer"_s << false << strainer;
        QTest::newRow("strainer backwards") << u"y-strainer"_s << true << strainer;
    }

    // A cold line of the one part above a manifold-2 with a cap and its outlet 1 open.
    void backwardsPartsBlock()
    {
        QFETCH(QString, type);
        QFETCH(bool, flipped);
        QFETCH(double, flow);
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString id = add(project, type, Line::Cold, 0, flipped);
        if (type == u"reducer"_s) // its gauge port taken, so only the outlet can pour
            addAt(project, u"gauge-10"_s, { .host = id });
        const QString section = addAt(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
        addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
        QVERIFY(allJointsFit(project));
        QVERIFY(simulation.setOpen(section, 1, true));
        QCOMPARE(pourPorts(simulation),
                 flow > 0 ? QStringList{ section + u"/outlet-1"_s } : QStringList{});
        VERIFY_NEAR(simulation.pours().value(0).flow, flow);
        VERIFY_NEAR(std::abs(simulation.partFlow(id)), flow);
    }

    void meterFlowFollowsItsArrow()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
        const QString meter = add(project, u"meter"_s, Line::Cold, 1);
        QVERIFY(simulation.setOpen(valve, 0, true));
        const double flow = std::sqrt(4 / (zeta15(0.3) + zeta15(9) + pourR(20)));
        VERIFY_NEAR(simulation.partFlow(meter), flow);

        PlacedPart flipped = *project.part(meter);
        flipped.flipped = true;
        QVERIFY(project.updatePart(flipped));
        VERIFY_NEAR(simulation.partFlow(meter), -flow);
    }

    void backflowThroughAnOpenMixer()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MeteredLine cold = meteredLine(project, Line::Cold);
        const MeteredLine hot = meteredLine(project, Line::Hot);
        const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
        const QString coldPipe = addPipe(project, cold.section, 1, mixer, u"cold"_s);
        const QString hotPipe = addPipe(project, hot.section, 1, mixer, u"hot"_s);
        QVERIFY(!coldPipe.isEmpty());
        QVERIFY(!hotPipe.isEmpty());
        QVERIFY(allJointsFit(project));
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 1.5);
        QCOMPARE(simulation.riserPressure(Line::Cold), 1.5);
        for (const MeteredLine &line : { cold, hot }) {
            QVERIFY(simulation.setOpen(line.valve, 0, true));
            QVERIFY(simulation.setOpen(line.section, 1, true));
        }
        QVERIFY(simulation.setOn(mixer, true));
        QVERIFY(simulation.fixtureFlow(mixer) > MinShownFlow);
        QVERIFY(simulation.partFlow(cold.meter) < -MinShownFlow);
        QVERIFY(simulation.pipeFlow(coldPipe) < -MinShownFlow);
        VERIFY_NEAR(simulation.pipeFlow(hotPipe),
                    simulation.fixtureFlow(mixer) - simulation.pipeFlow(coldPipe));

        QVERIFY(simulation.setOn(mixer, false));
        // The shut knocks and damages both sections and the hot meter; the check-valve part
        // needs an undamaged one.
        // Before the shut the mixer's node is at p: hot comes in √((4 − p)/R), cold goes back
        // √((p − 1.5)/R), and their difference leaves the mixer √(p/M). Squared twice, that is
        // (k⁴ + 4)p² − (5k² + 22)p + 30.25 = 0 with k² = R/M, and p is its smaller root.
        const double lineR = zeta15(0.3) + zeta15(9) + zeta15(11) + pipeR(8, 14.4);
        const double k2 = lineR / orificeR(MixerFlow);
        const double qa = k2 * k2 + 4, qb = 5 * k2 + 22, qc = 30.25;
        const double node = (qb - std::sqrt(qb * qb - 4 * qa * qc)) / (2 * qa);
        const auto spike = [](double flow) { // bar, Joukowsky in PPR 20's 14.4 mm bore
            return 1000 * 480 * (flow / 60000) / (std::numbers::pi * 0.0072 * 0.0072) / 1e5;
        };
        // Nothing runs after the shut, so each part in reach feels its riser plus its line's spike.
        const double hotFelt = 4 + spike(std::sqrt((4 - node) / lineR));
        const double coldFelt = 1.5 + spike(std::sqrt((node - 1.5) / lineR));
        VERIFY_NEAR(simulation.damagePressure(cold.section), coldFelt); // over 10
        VERIFY_NEAR(simulation.damagePressure(cold.meter), 0);          // under 16
        VERIFY_NEAR(simulation.damagePressure(hot.section), hotFelt);   // over 10
        VERIFY_NEAR(simulation.damagePressure(hot.meter), hotFelt);     // over 16
        // What broke seeps (S = 300), a part from its "in"; a section's own flow goes on to the
        // cap. The meter's joints are rated 10, so both broke on each line. At the meter's inlet,
        // at pressure i, the joint seeps on cold, the joint and the meter on hot: a seeps. Behind
        // it the other joint and the section do, together S/4. All of it passes the valve, so
        // P − i = bv·i·(a/√S + 1/√(S/4 + meterR))².
        constexpr double S = 300;
        const double bv = zeta15(0.3), meterR = zeta15(9);
        const auto inlet = [&](double riser, double seeps) {
            return riser
                    / (1 + bv * std::pow(seeps / std::sqrt(S) + 1 / std::sqrt(S / 4 + meterR), 2));
        };
        const double coldInlet = inlet(1.5, 1);
        const double coldBehind = std::sqrt(coldInlet / (S / 4 + meterR));
        VERIFY_NEAR(simulation.partFlow(cold.valve), coldBehind + std::sqrt(coldInlet / S));
        VERIFY_NEAR(simulation.partFlow(cold.meter), coldBehind);
        VERIFY_NEAR(simulation.partFlow(cold.section), 0);
        const double hotInlet = inlet(4, 2);
        const double hotBehind = std::sqrt(hotInlet / (S / 4 + meterR));
        VERIFY_NEAR(simulation.partFlow(hot.valve), hotBehind + 2 * std::sqrt(hotInlet / S));
        VERIFY_NEAR(simulation.partFlow(hot.meter), hotBehind);
        VERIFY_NEAR(simulation.partFlow(hot.section), 0);
        VERIFY_NEAR(simulation.pipeFlow(coldPipe), 0);
        VERIFY_NEAR(simulation.pipeFlow(hotPipe), 0);
        VERIFY_NEAR(simulation.fixtureFlow(mixer), 0);

        Simulation undamaged(project);
        project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 1.5);
        for (const MeteredLine &line : { cold, hot }) {
            QVERIFY(undamaged.setOpen(line.valve, 0, true));
            QVERIFY(undamaged.setOpen(line.section, 1, true));
        }
        QVERIFY(!add(project, u"check-valve"_s, Line::Cold, 2).isEmpty());
        QVERIFY(allJointsFit(project));
        QVERIFY(undamaged.setOn(mixer, true));
        VERIFY_NEAR(undamaged.pipeFlow(coldPipe), 0);
        const double onHot = std::sqrt(
                4 / (zeta15(0.3) + zeta15(9) + zeta15(11) + pipeR(8, 14.4) + orificeR(MixerFlow)));
        VERIFY_NEAR(undamaged.fixtureFlow(mixer), onHot);
        VERIFY_NEAR(undamaged.pipeFlow(hotPipe), onHot);
    }

    void stateSurvivesRemoveAndUndo()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerLine line = mixerLine(project);
        QVERIFY(simulation.setOpen(line.valve, 0, true));
        QVERIFY(simulation.setOn(line.mixer, true));

        const PlacedPart valve = *project.part(line.valve);
        const std::optional<Spot> spot = project.spot(line.valve);
        if (!spot)
            QFAIL("no spot for the valve");
        QVERIFY(project.removePart(line.valve));
        QCOMPARE(project.addPart(valve, *spot), line.valve);
        QVERIFY(simulation.isOpen(line.valve));

        const PlacedFixture mixer = *project.fixture(line.mixer);
        QVERIFY(project.removeFixture(line.mixer));
        QCOMPARE(project.addFixture(mixer), line.mixer);
        QVERIFY(simulation.isOn(line.mixer));

        const QString fresh = add(project, u"ball-valve"_s, Line::Cold, 0);
        QVERIFY(!fresh.isEmpty());
        QVERIFY(fresh != line.valve);
        QVERIFY(simulation.hasValve(fresh));
        QVERIFY(!simulation.isOpen(fresh));
    }

    void closingTheMainValveEmptiesTheLine()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MixerLine line = mixerLine(project);
        runMixer(simulation, line);
        QVERIFY(simulation.fixtureFlow(line.mixer) > MinShownFlow);

        QVERIFY(simulation.setOpen(line.valve, 0, false));
        VERIFY_NEAR(simulation.gaugeReading(line.teeGauge), 0);
        VERIFY_NEAR(simulation.gaugeReading(line.reducerGauge), 0);
        VERIFY_NEAR(simulation.fixtureFlow(line.mixer), 0);
        QVERIFY(simulation.pours().isEmpty());
        QVERIFY(simulation.isSettled());
    }

    void metersCountWithTime()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TimedLine line = timedLine(project);
        QVERIFY(allJointsFit(project));
        runMixer(simulation, line);
        const double flow = mixerAlone();
        VERIFY_NEAR(simulation.partFlow(line.meter), flow);
        QSignalSpy solved(&simulation, &Simulation::solved);
        QSignalSpy advanced(&simulation, &Simulation::advanced);
        simulation.step(60);
        VERIFY_LITRES(simulation.meterLitres(line.meter), flow);
        VERIFY_LITRES(simulation.elapsed(), 60);
        QCOMPARE(advanced.count(), 1);
        QCOMPARE(solved.count(), 0);
    }

    void flippedMeterCountsDown()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TimedLine line = timedLine(project);
        runMixer(simulation, line);
        const double flow = mixerAlone();
        simulation.step(60);
        PlacedPart meter = *project.part(line.meter);
        meter.flipped = true;
        QVERIFY(project.updatePart(meter));
        simulation.step(60);
        VERIFY_LITRES(simulation.meterLitres(line.meter), 0);
        simulation.step(60);
        VERIFY_LITRES(simulation.meterLitres(line.meter), -flow);
    }

    void stepIsTheSameAtEverySpeed()
    {
        Project whole(embeddedCatalog());
        Simulation wholeSimulation(whole);
        const TimedLine wholeLine = timedLine(whole);
        runMixer(wholeSimulation, wholeLine);
        wholeSimulation.step(60);

        Project parts(embeddedCatalog());
        Simulation partsSimulation(parts);
        const TimedLine partsLine = timedLine(parts);
        runMixer(partsSimulation, partsLine);
        for (int i = 0; i < 1200; ++i)
            partsSimulation.step(0.05);
        QVERIFY(wholeSimulation.meterLitres(wholeLine.meter) > 1);
        VERIFY_LITRES(partsSimulation.meterLitres(partsLine.meter),
                      wholeSimulation.meterLitres(wholeLine.meter));
    }

    void cisternFillsAndStops()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TimedLine line = timedLine(project);
        feedCistern(simulation, line);
        const double flow = cisternAlone();
        QVERIFY(simulation.setOn(line.cistern, true));
        QVERIFY(simulation.isOn(line.cistern));
        VERIFY_LITRES(simulation.tankLevel(line.cistern), 0);
        VERIFY_NEAR(simulation.fixtureFlow(line.cistern), flow);

        QSignalSpy solved(&simulation, &Simulation::solved);
        QSignalSpy advanced(&simulation, &Simulation::advanced);
        simulation.step(6 / flow * 60 + 10);
        VERIFY_LITRES(simulation.tankLevel(line.cistern), 6);
        QVERIFY(!simulation.isOn(line.cistern));
        VERIFY_NEAR(simulation.fixtureFlow(line.cistern), 0);
        VERIFY_LITRES(simulation.meterLitres(line.meter), 6);
        QCOMPARE(solved.count(), 1);
        QCOMPARE(advanced.count(), 0);
    }

    void cisternClickWhileFillingDoesNothing()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TimedLine line = timedLine(project);
        feedCistern(simulation, line);
        QVERIFY(simulation.setOn(line.cistern, true));
        simulation.step(5);
        const double level = simulation.tankLevel(line.cistern);
        QVERIFY(level > 0);
        QVERIFY(!simulation.setOn(line.cistern, true));
        QVERIFY(!simulation.setOn(line.cistern, false));
        VERIFY_LITRES(simulation.tankLevel(line.cistern), level);
    }

    void cisternWaitsWithoutWater()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TimedLine line = timedLine(project);
        feedCistern(simulation, line);
        QVERIFY(simulation.setOn(line.cistern, true));
        simulation.step(10);
        const double level = cisternAlone() * 10 / 60;
        VERIFY_LITRES(simulation.tankLevel(line.cistern), level);
        QVERIFY(simulation.setOpen(line.section, 2, false));
        simulation.step(30);
        VERIFY_LITRES(simulation.tankLevel(line.cistern), level);
        QVERIFY(simulation.isOn(line.cistern));
        QVERIFY(simulation.setOpen(line.section, 2, true));
        simulation.step(10);
        VERIFY_LITRES(simulation.tankLevel(line.cistern), 2 * level);
    }

    void pausedNothingCounts()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const TimedLine line = timedLine(project);
        runMixer(simulation, line);
        QVERIFY(simulation.fixtureFlow(line.mixer) > MinShownFlow);
        VERIFY_LITRES(simulation.meterLitres(line.meter), 0);
        VERIFY_LITRES(simulation.elapsed(), 0);
    }

    void solvesOncePerChange()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        QSignalSpy solved(&simulation, &Simulation::solved);
        QVERIFY(!add(project, u"ball-valve"_s, Line::Cold, 0).isEmpty());
        QCOMPARE(solved.count(), 1);

        solved.clear();
        QString mixer;
        {
            ChangeBatch batch(project);
            add(project, u"meter"_s, Line::Cold, 1);
            add(project, u"tee"_s, Line::Cold, 2);
            mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
        }
        QVERIFY(!mixer.isEmpty());
        QCOMPARE(solved.count(), 1);

        solved.clear();
        QVERIFY(simulation.setOn(mixer, true));
        QCOMPARE(solved.count(), 1);
    }

    void reducersHoldWithoutTheCheckValve()
    {
        // The hot line reaches the cold one through the running mixer, the cold line has no check
        // valve, and both reducers are set to 3 bar.
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const WholeUnit unit = wholeUnit(project, { u"check-valve"_s });
        QVERIFY(allJointsFit(project));
        openEverything(simulation, project);
        const QString mixer = unit.fixtures[0];
        QVERIFY(simulation.setOn(mixer, true));
        QVERIFY(simulation.isSettled());
        for (const QString &gauge : { unit.cold.gauge, unit.hot.gauge })
            QVERIFY2(simulation.gaugeReading(gauge) <= 3 + LawTolerance,
                     qPrintable(QString::number(simulation.gaugeReading(gauge))));
        const double flow = simulation.fixtureFlow(mixer);
        QVERIFY(flow > MinShownFlow);
        VERIFY_NEAR(flow, std::sqrt(simulation.pressure(mixer, u"cold"_s) / orificeR(MixerFlow)));
        QVERIFY2(flow <= std::sqrt(3 / orificeR(MixerFlow)), qPrintable(QString::number(flow)));
    }

    void gaugesStayAtOrBelowTheSetPoints()
    {
        // Set points cold 1.7 and hot 2.3; the hot line reaches the cold one through the running
        // mixer, and the dishwasher draws from the cold line.
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const WholeUnit unit = wholeUnit(project);
        for (const auto &[reducer, set] :
             { std::pair{ unit.cold.reducer, 1.7 }, std::pair{ unit.hot.reducer, 2.3 } }) {
            PlacedPart part = *project.part(reducer);
            part.setPoint = set;
            QVERIFY(project.updatePart(part));
        }
        openEverything(simulation, project);
        const QString mixer = unit.fixtures[0];
        const QString dishwasher = unit.fixtures[5];
        QVERIFY(simulation.setOn(mixer, true));
        QVERIFY(simulation.setOn(dishwasher, true));
        QVERIFY(simulation.isSettled());
        for (const QString &gauge : { unit.cold.gauge, unit.hot.gauge })
            QVERIFY2(simulation.gaugeReading(gauge) <= 2.3 + LawTolerance,
                     qPrintable(QString::number(simulation.gaugeReading(gauge))));
        QVERIFY(simulation.fixtureFlow(mixer) > MinShownFlow);
        VERIFY_NEAR(simulation.fixtureFlow(mixer),
                    std::sqrt(simulation.pressure(mixer, u"cold"_s) / orificeR(MixerFlow)));
        QVERIFY(simulation.fixtureFlow(dishwasher) > MinShownFlow);
        VERIFY_NEAR(simulation.fixtureFlow(dishwasher),
                    std::sqrt(simulation.pressure(dishwasher, u"cold"_s) / orificeR(12)));
    }

    void everySolveKeepsTheLaws()
    {
        // Variants of the tutorial unit a user can build: optional parts left out or fitted
        // backwards, other set points, pipe lengths and riser pressures, valves and outlets
        // switched, fixtures on and off, cisterns flushed and filling.
        const QStringList optional = { u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                       u"check-valve"_s,     u"tee"_s,        u"manifold-cap"_s };
        QRandomGenerator random(2026);
        int solves = 0;
        for (int variant = 0; variant < 25; ++variant) {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            QString broken;
            connect(&simulation, &Simulation::solved, this, [&] {
                ++solves;
                if (broken.isEmpty() && !simulation.isSettled())
                    broken = u"not settled"_s;
                if (broken.isEmpty())
                    broken = brokenLaw(simulation.network(), simulation.solution());
            });
            WholeUnit unit;
            {
                ChangeBatch batch(project);
                std::array<QStringList, 2> without;
                for (QStringList &line : without) {
                    for (const QString &type : optional) {
                        if (random.bounded(3) == 0)
                            line << type;
                    }
                }
                unit = wholeUnit(project, without[0], without[1]);
                for (const Line line : { Line::Cold, Line::Hot }) {
                    for (PlacedPart part : project.lineParts(line)) {
                        const bool flips = part.type == u"check-valve"_s
                                || part.type == u"reducer"_s || part.type == u"meter"_s;
                        part.flipped = flips && random.bounded(8) == 0;
                        if (part.setPoint > 0 && random.bounded(3) == 0)
                            part.setPoint = 1.5 + random.bounded(46) / 10.0;
                        project.updatePart(part);
                    }
                }
                for (Pipe pipe : project.pipes()) {
                    pipe.length = 1 + random.bounded(15);
                    project.updatePipe(pipe);
                }
            }
            if (random.bounded(4) == 0) {
                project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure,
                                 1 + random.bounded(50) / 10.0);
                project.setValue(riserId(Line::Hot), EngineeringValue::DayPressure,
                                 1 + random.bounded(50) / 10.0);
            }
            openEverything(simulation, project);
            QList<std::pair<QString, int>> valves;
            for (const QString &id : project.partIds()) {
                for (int outlet = 0; outlet <= 3; ++outlet) {
                    if (simulation.hasValve(id, outlet))
                        valves.append({ id, outlet });
                }
            }
            for (int change = 0; change < 8; ++change) {
                const int pick = random.bounded(10);
                if (pick < 2) {
                    const auto &[id, outlet] = valves[random.bounded(int(valves.size()))];
                    simulation.setOpen(id, outlet, !simulation.isOpen(id, outlet));
                } else if (pick < 9) {
                    const QString &fixture
                            = unit.fixtures[random.bounded(int(unit.fixtures.size()))];
                    if (!simulation.setOn(fixture, !simulation.isOn(fixture)))
                        simulation.step(random.bounded(200));
                } else {
                    simulation.step(random.bounded(200));
                }
            }
            QVERIFY2(broken.isEmpty(), qPrintable(u"variant %1: %2"_s.arg(variant).arg(broken)));
        }
        QVERIFY(solves >= 400);
    }
};

QTEST_APPLESS_MAIN(TestSimulation)
#include "tst_simulation.moc"
