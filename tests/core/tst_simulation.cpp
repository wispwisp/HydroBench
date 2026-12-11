// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QSignalSpy>
#include <QTest>

#include <algorithm>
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

} // namespace

class TestSimulation : public QObject
{
    Q_OBJECT

private slots:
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
        simulation.setRiserPressure(Line::Cold, 1.5);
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
        for (const MeteredLine &line : { cold, hot }) {
            for (const QString &id : { line.valve, line.meter, line.section })
                VERIFY_NEAR(simulation.partFlow(id), 0);
        }
        VERIFY_NEAR(simulation.pipeFlow(coldPipe), 0);
        VERIFY_NEAR(simulation.pipeFlow(hotPipe), 0);
        VERIFY_NEAR(simulation.fixtureFlow(mixer), 0);

        QVERIFY(!add(project, u"check-valve"_s, Line::Cold, 2).isEmpty());
        QVERIFY(allJointsFit(project));
        QVERIFY(simulation.setOn(mixer, true));
        VERIFY_NEAR(simulation.pipeFlow(coldPipe), 0);
        const double onHot = std::sqrt(
                4 / (zeta15(0.3) + zeta15(9) + zeta15(11) + pipeR(8, 14.4) + orificeR(MixerFlow)));
        VERIFY_NEAR(simulation.fixtureFlow(mixer), onHot);
        VERIFY_NEAR(simulation.pipeFlow(hotPipe), onHot);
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
};

QTEST_APPLESS_MAIN(TestSimulation)
#include "tst_simulation.moc"
