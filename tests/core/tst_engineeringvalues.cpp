// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/engineering.h"
#include "core/project.h"
#include "core/simulation.h"
#include "designcompare.h"

#include <QSignalSpy>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

using namespace Qt::StringLiterals;

// Within 1e-3 bar or L/min of the hand value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-3, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

namespace {

using enum Line;
using Value = EngineeringValue;

QString addAt(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// The tutorial's cold line with a gauge, an arrestor, two sections and a cap, a ball valve on the
// hot riser, the controller with a sensor, three fixtures and a pipe of each system. Gives the
// objects by name: a part's or fixture's type, a pipe's system, "cold-riser", "hot-riser", "test",
// and the joints "riser-joint" (no fittings), "joint" (a nipple) and "section-joint" (no fittings
// and only the plain way).
QHash<QString, QString> buildUnit(Project &project)
{
    QHash<QString, QString> unit{ { u"cold-riser"_s, riserId(Cold) },
                                  { u"hot-riser"_s, riserId(Hot) },
                                  { u"test"_s, pressureTestId() } };
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s })
        unit[type] = addAt(project, type, { .line = Cold, .index = index++ });
    unit[u"gauge-10"_s] = addAt(project, u"gauge-10"_s, { .host = unit[u"reducer"_s] });
    unit[u"arrestor"_s] = addAt(project, u"arrestor"_s, { .host = unit[u"tee"_s] });
    unit[u"manifold-2"_s] = addAt(project, u"manifold-2"_s, { .line = Cold, .index = 0 });
    unit[u"manifold-3"_s] = addAt(project, u"manifold-3"_s, { .line = Cold, .index = 1 });
    unit[u"manifold-cap"_s] = addAt(project, u"manifold-cap"_s, { .line = Cold });
    addAt(project, u"ball-valve"_s, { .line = Hot, .index = 0 });
    unit[u"leak-controller"_s] = addAt(project, u"leak-controller"_s, {});
    unit[u"floor-sensor"_s] = addAt(project, u"floor-sensor"_s, { .x = 900 });
    double x = 0;
    for (const QString &type : { u"kitchen-mixer"_s, u"toilet-cistern"_s, u"washing-machine"_s }) {
        unit[type] = project.addFixture({ {}, type, x });
        x += 200;
    }
    const PortRef mixer{ unit[u"kitchen-mixer"_s], u"cold"_s };
    const PortRef cistern{ unit[u"toilet-cistern"_s], u"cold"_s };
    const PortRef machine{ unit[u"washing-machine"_s], u"cold"_s };
    const QString section = unit[u"manifold-3"_s];
    unit[u"ppr-20"_s] = project.addPipe({ {}, { section, u"outlet-1"_s }, mixer, u"ppr-20"_s, 8 });
    unit[u"mp-16"_s] = project.addPipe({ {}, { section, u"outlet-2"_s }, cistern, u"mp-16"_s, 2 });
    unit[u"pex-16"_s]
            = project.addPipe({ {}, { section, u"outlet-3"_s }, machine, u"pex-16"_s, 3 });
    unit[u"riser-joint"_s] = riserId(Cold) + u'|' + unit[u"ball-valve"_s];
    unit[u"joint"_s] = unit[u"motorized-valve"_s] + u'|' + unit[u"y-strainer"_s];
    unit[u"section-joint"_s] = unit[u"manifold-2"_s] + u'|' + unit[u"manifold-3"_s];
    return unit;
}

// F19's three line parts on the cold line, a section with a cap, and the bidet and the shower piped
// from its outlets in PPR 25 and metal-plastic 20. Gives the objects by their type, a pipe by its
// system.
QHash<QString, QString> buildNewItems(Project &project)
{
    QHash<QString, QString> items;
    int index = 0;
    for (const QString &type :
         { u"self-cleaning-strainer"_s, u"pulse-meter"_s, u"piston-reducer"_s })
        items[type] = addAt(project, type, { .line = Cold, .index = index++ });
    const QString section = addAt(project, u"manifold-2"_s, { .line = Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Cold });
    items[u"bidet"_s] = project.addFixture({ {}, u"bidet"_s, 0 });
    items[u"shower"_s] = project.addFixture({ {}, u"shower"_s, 200 });
    items[u"ppr-25"_s] = project.addPipe(
            { {}, { section, u"outlet-1"_s }, { items[u"bidet"_s], u"cold"_s }, u"ppr-25"_s, 2 });
    items[u"mp-20"_s] = project.addPipe(
            { {}, { section, u"outlet-2"_s }, { items[u"shower"_s], u"cold"_s }, u"mp-20"_s, 3 });
    return items;
}

// A bar or L/min figure of the solve: within its rounding of the number.
bool isNear(double actual, double expected)
{
    return std::abs(actual - expected) <= 1e-6; // false for NaN
}

bool strokes(Simulation &simulation, int count)
{
    for (int stroke = 0; stroke < count; ++stroke) {
        if (!simulation.stroke())
            return false;
    }
    return true;
}

// A strainer, a check valve (rated 10) and a shut ball valve on the cold riser, which presses the
// check valve with every valve as it starts. Returns the check valve.
QString checkLine(Project &project)
{
    addAt(project, u"y-strainer"_s, { .line = Cold, .index = 0 });
    const QString check = addAt(project, u"check-valve"_s, { .line = Cold, .index = 1 });
    addAt(project, u"ball-valve"_s, { .line = Cold, .index = 2 });
    return check;
}

Joint jointOf(const Project &project, const QString &key)
{
    return project.joint(key).value_or(Joint{});
}

// The laws of ADR 0023 and ADR 0027, written out: bar per (L/min)².
double lossR(double zeta, double boreMm) // ζ·ρ/(2A²)
{
    const double area = std::numbers::pi * (boreMm / 2000) * (boreMm / 2000);
    return zeta * 500 / (3.6e14 * area * area);
}

double zeta15(double z) // R of a part's ζ, which refers to a 15 mm bore
{
    return lossR(z, 15);
}

double pipeR(double lengthM, double innerMm, double friction = 0.03)
{
    return friction * (lengthM / (innerMm / 1000)) * lossR(1, innerMm);
}

double orificeR(double flow, double bar = 1.96) // a fixture gives its flow at its minimum pressure
{
    return bar / (flow * flow);
}

double spike(double flow, double innerMm) // bar: ρ·a·v, v the flow over the bore's area
{
    const double area = std::numbers::pi * (innerMm / 2000) * (innerMm / 2000);
    return 1000 * 480 * (flow / 60000) / area / 100000;
}

const double bv = zeta15(0.3);       // an open ball valve
const double outletR = zeta15(11);   // a manifold section's open outlet
const double pipe8 = pipeR(8, 14.4); // 8 m of PPR 20
const double machineR = orificeR(12);

struct MachineLine
{
    QStringList parts; // the line parts, top to bottom
    QString section, machine, pipe;
};

// The given line parts on the cold line top to bottom, then a manifold-2 with a cap, and a washing
// machine piped from outlet 1; every valve on the way and outlet 1 open, the machine off.
MachineLine machineLine(Project &project, Simulation &simulation, const QStringList &parts,
                        const QString &system = u"ppr-20"_s, double length = 8)
{
    MachineLine built;
    for (const QString &type : parts)
        built.parts << addAt(project, type, { .line = Cold, .index = int(built.parts.size()) });
    built.section = addAt(project, u"manifold-2"_s, { .line = Cold, .index = 0 });
    addAt(project, u"manifold-cap"_s, { .line = Cold });
    built.machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    built.pipe = project.addPipe(
            { {}, { built.section, u"outlet-1"_s }, { built.machine, u"cold"_s }, system, length });
    for (const QString &id : built.parts)
        simulation.setOpen(id, 0, true);
    simulation.setOpen(built.section, 1, true);
    return built;
}

// What the only line of the last knock felt; a default one unless one line knocked.
LineKnock onlyKnock(const Simulation &simulation)
{
    const QList<LineKnock> &lines = simulation.lastKnock().lines;
    return lines.size() == 1 ? lines.first() : LineKnock{};
}

// A cold line of a ball valve and two motorized valves: the first with 5 s, the second with
// 20 s.
struct DrivenLine
{
    QString first, second, sensor;
};

// The line, its riser joint seeping onto a sensor that is already wet: a controller placed now
// raises its alarm at once.
DrivenLine drivenLine(Project &project, Simulation &simulation)
{
    const QString valve = addAt(project, u"ball-valve"_s, { .line = Cold, .index = 0 });
    DrivenLine line;
    line.first = addAt(project, u"motorized-valve"_s, { .line = Cold, .index = 1 });
    line.second = addAt(project, u"motorized-valve"_s, { .line = Cold, .index = 2 });
    project.setValue(line.first, Value::DriveTime, 5);
    project.setValue(line.second, Value::DriveTime, 20);
    project.setJointChoice(riserId(Cold) + u'|' + valve, { FittingWay::Plain, { u"gasket"_s } });
    line.sensor = addAt(project, u"floor-sensor"_s, { .x = 95 }); // around the line's water
    simulation.step(1);
    return line;
}

bool mopAround(const Project &project, Simulation &simulation, const QString &sensor)
{
    const QRectF picture = project.partRect(sensor);
    return simulation.mop(picture.left(), picture.right());
}

} // namespace

class TstEngineeringValues : public QObject
{
    Q_OBJECT
private slots:
    void unitIsWhole();
    void defaultsAreTheCatalogsAndTheNorms_data();
    void defaultsAreTheCatalogsAndTheNorms();
    void newItemsHaveTheirDefaults_data();
    void newItemsHaveTheirDefaults();
    void foulLitresAreChecked();
    void rangesAreChecked_data();
    void rangesAreChecked();
    void onlyTheObjectsOwnKindsOfValue();
    void theDefaultIsNotKept();
    void workingNeverAboveTest();
    void flippingAndMovingKeepValues();
    void copiesKeepValues();
    void aJointsRatingIsKeptWithPlainSeals();
    void jointChoicesCarryTheRating();
    void aChoiceThatCantBeUsedHasNoRating();
    void showsTheSameRounds();
    void risersFollowTheUnit();
    void aRiserAtZeroLeavesTheUnitDry();
    void pumpedToIsInWholeStrokes();
    void testFollowsTheUnit();
    void replacedUnitStartsWhole();
    void lossesChangeTheFlow();
    void pipeValuesChangeTheFlowAndTheKnock_data();
    void pipeValuesChangeTheFlowAndTheKnock();
    void ratingsMoveTheBreakingPoint();
    void fixtureValuesSizeTheOpening();
    void clogLitresSetTheStep();
    void clogStepsAreTheSameAtEveryTick();
    void theBestArrestorCounts_data();
    void theBestArrestorCounts();
    void aSlowerCloseKnocksSofter();
    void aSlowerMixerKnocksEachLineByItsPipe();
    void valvesShutAtTheirOwnTimes();
    void valvesShutAtTheSameMomentsAtEveryTick_data();
    void valvesShutAtTheSameMomentsAtEveryTick();
    void resetDuringTheDriveReopensWhatItShut();
    void aValveDeletedDuringTheDrive();
    void aTimeChangedDuringTheDriveCountsFromTheAlarm();
    void aControllerWithoutAValveKeepsTenSeconds();
    void extremeValuesStillSettle_data();
    void extremeValuesStillSettle();
};

// The other tests stand on this unit: everything in it was accepted.
void TstEngineeringValues::unitIsWhole()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    for (auto it = unit.cbegin(); it != unit.cend(); ++it)
        QVERIFY2(!it.value().isEmpty(), qPrintable(it.key()));
    for (const QString &name : { u"riser-joint"_s, u"joint"_s, u"section-joint"_s })
        QVERIFY2(project.joint(unit[name]), qPrintable(name));
}

void TstEngineeringValues::defaultsAreTheCatalogsAndTheNorms_data()
{
    using Defaults = QList<std::pair<Value, double>>;
    QTest::addColumn<QString>("object");
    QTest::addColumn<Defaults>("expected"); // in row order

    const auto row = [](const char *object, const Defaults &expected) {
        QTest::newRow(object) << QString::fromLatin1(object) << expected;
    };
    row("cold-riser",
        { { Value::DayPressure, 4 }, { Value::NightPressure, 7.5 }, { Value::DropPressure, 1.5 } });
    row("hot-riser", { { Value::DayPressure, 4 }, { Value::NightPressure, 7.5 } });
    row("ball-valve", { { Value::RatedPressure, 40 }, { Value::Loss, 0.3 } });
    row("motorized-valve",
        { { Value::RatedPressure, 40 }, { Value::Loss, 0.3 }, { Value::DriveTime, 10 } });
    row("y-strainer",
        { { Value::RatedPressure, 20 }, { Value::Loss, 8.2 }, { Value::ClogLitres, 300 } });
    row("meter", { { Value::RatedPressure, 16 }, { Value::Loss, 9 }, { Value::ClogLitres, 300 } });
    row("reducer", { { Value::RatedPressure, 16 }, { Value::Loss, 45 } });
    row("arrestor", { { Value::RatedPressure, 10 }, { Value::KnockShare, 25 } });
    row("manifold-2",
        { { Value::RatedPressure, 10 }, { Value::Loss, 0.16 }, { Value::OutletLoss, 11 } });
    row("manifold-cap", { { Value::RatedPressure, 40 } });
    row("gauge-10", {});
    row("leak-controller", {});
    row("floor-sensor", {});
    row("joint", { { Value::RatedPressure, 16 } }); // a nipple
    row("riser-joint", {});
    row("ppr-20",
        { { Value::RatedPressure, 20 },
          { Value::InnerDiameter, 14.4 },
          { Value::Friction, 0.03 } });
    row("mp-16",
        { { Value::RatedPressure, 10 }, { Value::InnerDiameter, 12 }, { Value::Friction, 0.03 } });
    row("pex-16",
        { { Value::RatedPressure, 16 },
          { Value::InnerDiameter, 11.6 },
          { Value::Friction, 0.03 } });
    row("kitchen-mixer",
        { { Value::Flow, 7.2 }, { Value::MinPressure, 1.96 }, { Value::ClosingTime, 0 } });
    row("washing-machine",
        { { Value::Flow, 12 }, { Value::MinPressure, 1.96 }, { Value::ClosingTime, 0 } });
    row("toilet-cistern", { { Value::Flow, 6 }, { Value::MinPressure, 1.96 } });
    row("test",
        { { Value::TestPressure, 9 }, { Value::WorkingPressure, 6 }, { Value::HoldMinutes, 30 } });
}

void TstEngineeringValues::defaultsAreTheCatalogsAndTheNorms()
{
    using Defaults = QList<std::pair<Value, double>>;
    QFETCH(const QString, object);
    QFETCH(const Defaults, expected);
    Project project(embeddedCatalog());
    const QString id = buildUnit(project)[object];

    QList<Value> values;
    for (const auto &[value, number] : expected)
        values << value;
    QCOMPARE(project.valuesOf(id), values);
    for (const auto &[value, number] : expected) {
        QCOMPARE(project.defaultValue(id, value), number);
        QCOMPARE(project.value(id, value), number);
    }
    QVERIFY(project.ownValues(id).isEmpty());
}

void TstEngineeringValues::newItemsHaveTheirDefaults_data()
{
    using Defaults = QList<std::pair<Value, double>>;
    QTest::addColumn<QString>("object");
    QTest::addColumn<Defaults>("expected"); // in row order

    const auto row = [](const char *object, const Defaults &expected) {
        QTest::newRow(object) << QString::fromLatin1(object) << expected;
    };
    row("self-cleaning-strainer",
        { { Value::RatedPressure, 10 }, { Value::Loss, 9 }, { Value::ClogLitres, 300 } });
    row("pulse-meter",
        { { Value::RatedPressure, 16 }, { Value::Loss, 9 }, { Value::ClogLitres, 300 } });
    row("piston-reducer",
        { { Value::RatedPressure, 16 }, { Value::Loss, 30 }, { Value::FoulLitres, 600 } });
    row("ppr-25",
        { { Value::RatedPressure, 20 }, { Value::InnerDiameter, 18 }, { Value::Friction, 0.03 } });
    row("mp-20",
        { { Value::RatedPressure, 10 }, { Value::InnerDiameter, 16 }, { Value::Friction, 0.03 } });
    row("bidet", { { Value::Flow, 4.8 }, { Value::MinPressure, 1.96 }, { Value::ClosingTime, 0 } });
    row("shower",
        { { Value::Flow, 7.2 }, { Value::MinPressure, 1.96 }, { Value::ClosingTime, 0 } });
}

void TstEngineeringValues::newItemsHaveTheirDefaults()
{
    using Defaults = QList<std::pair<Value, double>>;
    QFETCH(const QString, object);
    QFETCH(const Defaults, expected);
    const Catalog &catalog = embeddedCatalog();
    QVERIFY(catalog.part(u"self-cleaning-strainer"_s) && catalog.part(u"pulse-meter"_s));
    Project project(catalog);
    const QString id = buildNewItems(project)[object];
    QVERIFY2(!id.isEmpty(), qPrintable(object));

    QList<Value> values;
    for (const auto &[value, number] : expected)
        values << value;
    QCOMPARE(project.valuesOf(id), values);
    for (const auto &[value, number] : expected) {
        QCOMPARE(project.defaultValue(id, value), number);
        QCOMPARE(project.value(id, value), number);
    }
    QVERIFY(project.ownValues(id).isEmpty());
}

// As rangesAreChecked() checks each value of buildUnit(), whose parts have no FoulLitres.
void TstEngineeringValues::foulLitresAreChecked()
{
    const ValueSpec &spec = valueSpec(Value::FoulLitres);
    QCOMPARE(QString::fromLatin1(spec.key), u"foulLitres"_s);
    QCOMPARE(spec.value, Value::FoulLitres);
    QCOMPARE(spec.min, 10.0);
    QCOMPARE(spec.max, 100000.0);
    QCOMPARE(spec.step, 10.0);
    QCOMPARE(spec.decimals, 0);
    QCOMPARE(valueFromKey(u"foulLitres"), std::optional(Value::FoulLitres));
    QCOMPARE(valueFromKey(u"FOULLITRES"), std::nullopt);

    Project project(embeddedCatalog());
    const QString id = buildNewItems(project)[u"piston-reducer"_s];
    QSignalSpy changed(&project, &Project::changed);
    for (const double good : { 100000.0, 10.0 }) {
        QVERIFY(project.setOwnValues(id, { { Value::FoulLitres, good } }));
        QCOMPARE(project.value(id, Value::FoulLitres), good);
    }
    QCOMPARE(changed.count(), 2);

    const EngineeringValues before = project.ownValues(id);
    for (const double bad : { 0.0, 100010.0, std::numeric_limits<double>::quiet_NaN() }) {
        QVERIFY2(!project.setOwnValues(id, { { Value::FoulLitres, bad } }),
                 qPrintable(QString::number(bad)));
        QCOMPARE(project.ownValues(id), before);
    }
    QCOMPARE(changed.count(), 2);
}

void TstEngineeringValues::rangesAreChecked_data()
{
    QTest::addColumn<QString>("object");
    QTest::addColumn<Value>("value");
    QTest::addColumn<double>("min");
    QTest::addColumn<double>("max");
    QTest::addColumn<double>("step");
    QTest::addColumn<int>("decimals");

    const auto row = [](const char *key, const char *object, Value value, double min, double max,
                        double step, int decimals) {
        QTest::newRow(key) << QString::fromLatin1(object) << value << min << max << step
                           << decimals;
    };
    row("dayPressure", "cold-riser", Value::DayPressure, 0, 16, 0.1, 1);
    row("nightPressure", "hot-riser", Value::NightPressure, 0, 16, 0.1, 1);
    row("dropPressure", "cold-riser", Value::DropPressure, 0, 16, 0.1, 1);
    row("ratedPressure", "check-valve", Value::RatedPressure, 1, 100, 1, 1);
    row("loss", "ball-valve", Value::Loss, 0.01, 1000, 0.1, 2);
    row("outletLoss", "manifold-2", Value::OutletLoss, 0.01, 1000, 0.1, 2);
    row("clogLitres", "y-strainer", Value::ClogLitres, 10, 100000, 10, 0);
    row("knockShare", "arrestor", Value::KnockShare, 0, 100, 5, 0);
    row("driveTime", "motorized-valve", Value::DriveTime, 1, 120, 1, 0);
    row("innerDiameter", "ppr-20", Value::InnerDiameter, 4, 50, 0.1, 1);
    row("friction", "mp-16", Value::Friction, 0.005, 0.2, 0.001, 3);
    row("flow", "toilet-cistern", Value::Flow, 0.5, 60, 0.1, 1);
    row("minPressure", "washing-machine", Value::MinPressure, 0.1, 6, 0.01, 2);
    row("closingTime", "kitchen-mixer", Value::ClosingTime, 0, 5, 0.01, 2);
    row("testPressure", "test", Value::TestPressure, 1, 25, 0.5, 1);
    row("workingPressure", "test", Value::WorkingPressure, 1, 16, 0.5, 1);
    row("holdMinutes", "test", Value::HoldMinutes, 1, 240, 5, 0);
}

void TstEngineeringValues::rangesAreChecked()
{
    QFETCH(const QString, object);
    QFETCH(const Value, value);
    QFETCH(const double, min);
    QFETCH(const double, max);
    QFETCH(const double, step);
    QFETCH(const int, decimals);
    const QString key = QString::fromLatin1(QTest::currentDataTag());
    const ValueSpec &spec = valueSpec(value);
    QCOMPARE(QString::fromLatin1(spec.key), key);
    QCOMPARE(spec.value, value);
    QCOMPARE(spec.min, min);
    QCOMPARE(spec.max, max);
    QCOMPARE(spec.step, step);
    QCOMPARE(spec.decimals, decimals);
    QCOMPARE(valueFromKey(key), std::optional(value));
    QCOMPARE(valueFromKey(key.toUpper()), std::nullopt);

    Project project(embeddedCatalog());
    const QString id = buildUnit(project)[object];
    // The test and the working pressure go together, so that only the range decides, except for a
    // test pressure below its minimum: that is below the lowest working pressure too.
    const auto with = [value](double x) {
        EngineeringValues values{ { value, x } };
        if (value == Value::TestPressure)
            values[Value::WorkingPressure] = valueSpec(Value::WorkingPressure).min;
        if (value == Value::WorkingPressure)
            values[Value::TestPressure] = valueSpec(Value::TestPressure).max;
        return values;
    };
    QSignalSpy changed(&project, &Project::changed);
    for (const double good : { max, min }) {
        QVERIFY(project.setOwnValues(id, with(good)));
        QCOMPARE(project.value(id, value), good);
    }
    QCOMPARE(changed.count(), 2);

    const EngineeringValues before = project.ownValues(id);
    for (const double bad : { min - step, max + step, std::numeric_limits<double>::quiet_NaN() }) {
        QVERIFY2(!project.setOwnValues(id, with(bad)), qPrintable(QString::number(bad)));
        QCOMPARE(project.ownValues(id), before);
    }
    QCOMPARE(changed.count(), 2);
}

void TstEngineeringValues::onlyTheObjectsOwnKindsOfValue()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QString hot = unit[u"hot-riser"_s];
    QVERIFY(project.setValue(hot, Value::DayPressure, 5));
    const EngineeringValues before = project.ownValues(hot);
    QCOMPARE(before, (EngineeringValues{ { Value::DayPressure, 5 } }));

    QSignalSpy changed(&project, &Project::changed);
    // One value it doesn't have refuses the good one beside it too.
    QVERIFY(!project.setOwnValues(hot, { { Value::DayPressure, 6 }, { Value::DropPressure, 1 } }));
    QVERIFY(!project.setValue(hot, Value::DropPressure, 1));
    QCOMPARE(project.ownValues(hot), before);
    QCOMPARE(project.value(hot, Value::DropPressure), 0.0);
    QVERIFY(!project.setValue(unit[u"gauge-10"_s], Value::Loss, 1));
    QVERIFY(!project.setValue(unit[u"riser-joint"_s], Value::RatedPressure, 25));
    QVERIFY(!project.setValue(unit[u"toilet-cistern"_s], Value::ClosingTime, 1));
    QVERIFY(!project.setValue(u"nobody"_s, Value::RatedPressure, 25));
    QVERIFY(!project.setOwnValues(u"nobody"_s, {}));
    QVERIFY(project.valuesOf(u"nobody"_s).isEmpty());
    QCOMPARE(changed.count(), 0);
}

void TstEngineeringValues::theDefaultIsNotKept()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QString pipe = unit[u"ppr-20"_s];
    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(project.setValue(pipe, Value::InnerDiameter, 12));
    QVERIFY(project.setValue(pipe, Value::Friction, 0.05)); // the other stays
    QCOMPARE(project.ownValues(pipe),
             (EngineeringValues{ { Value::InnerDiameter, 12 }, { Value::Friction, 0.05 } }));
    QCOMPARE(project.value(pipe, Value::InnerDiameter), 12.0);
    QCOMPARE(project.defaultValue(pipe, Value::InnerDiameter), 14.4);
    QCOMPARE(project.pipe(pipe)->values, project.ownValues(pipe));
    QCOMPARE(changed.count(), 2);
    QVERIFY(project.setValue(pipe, Value::InnerDiameter, 12)); // nothing differs
    QCOMPARE(changed.count(), 2);

    QVERIFY(project.setValue(pipe, Value::InnerDiameter,
                             project.defaultValue(pipe, Value::InnerDiameter)));
    QCOMPARE(project.ownValues(pipe), (EngineeringValues{ { Value::Friction, 0.05 } }));
    QVERIFY(project.setOwnValues(pipe, {}));
    QVERIFY(project.ownValues(pipe).isEmpty());
    QCOMPARE(changed.count(), 4);

    for (const QString &name : { u"cold-riser"_s, u"check-valve"_s, u"washing-machine"_s }) {
        const QString id = unit[name];
        const Value value = project.valuesOf(id).first();
        QVERIFY(project.setValue(id, value, 12.5));
        QCOMPARE(project.ownValues(id), (EngineeringValues{ { value, 12.5 } }));
        QVERIFY(project.setValue(id, value, project.defaultValue(id, value)));
        QVERIFY2(project.ownValues(id).isEmpty(), qPrintable(name));
    }
}

void TstEngineeringValues::workingNeverAboveTest()
{
    Project project(embeddedCatalog());
    const QString test = pressureTestId();
    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(!project.setValue(test, Value::TestPressure, 5)); // the working pressure is 6
    QVERIFY(project.ownValues(test).isEmpty());
    QCOMPARE(changed.count(), 0);
    const EngineeringValues low{ { Value::TestPressure, 5 }, { Value::WorkingPressure, 4 } };
    QVERIFY(project.setOwnValues(test, low));
    QCOMPARE(changed.count(), 1);
    QVERIFY(!project.setValue(test, Value::WorkingPressure, 5.5));
    QVERIFY(!project.setOwnValues(test, { { Value::TestPressure, 5 } })); // back to 6
    QCOMPARE(project.ownValues(test), low);
    QCOMPARE(changed.count(), 1);
    QVERIFY(project.setValue(test, Value::WorkingPressure, 5)); // the same is not above
}

void TstEngineeringValues::flippingAndMovingKeepValues()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QString strainer = unit[u"y-strainer"_s];
    const EngineeringValues litres{ { Value::ClogLitres, 100 } };
    QVERIFY(project.setOwnValues(strainer, litres));
    PlacedPart flipped = *project.part(strainer);
    flipped.flipped = true;
    flipped.values = {}; // an update carries only the flip and the set point
    QVERIFY(project.updatePart(flipped));
    QVERIFY(project.part(strainer)->flipped);
    QCOMPARE(project.ownValues(strainer), litres);
    QVERIFY(project.movePart(strainer, { .line = Hot, .index = 1 }));
    QCOMPARE(project.ownValues(strainer), litres);

    const QString machine = unit[u"washing-machine"_s], pipe = unit[u"pex-16"_s];
    QVERIFY(project.setValue(machine, Value::Flow, 20));
    QVERIFY(project.setValue(pipe, Value::Friction, 0.05));
    QVERIFY(project.moveFixture(machine, 600));
    QCOMPARE(project.value(machine, Value::Flow), 20.0);
    Pipe longer = *project.pipe(pipe);
    longer.length = 10;
    QVERIFY(project.updatePipe(longer));
    QCOMPARE(project.value(pipe, Value::Friction), 0.05);
}

void TstEngineeringValues::copiesKeepValues()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    QHash<QString, EngineeringValues> own;
    for (const QString &name : { u"check-valve"_s, u"ppr-20"_s, u"joint"_s })
        own[unit[name]] = { { Value::RatedPressure, 25 } };
    own[unit[u"kitchen-mixer"_s]] = { { Value::Flow, 9 } };
    own[unit[u"cold-riser"_s]] = { { Value::DayPressure, 5 }, { Value::DropPressure, 1 } };
    own[unit[u"hot-riser"_s]] = { { Value::NightPressure, 6 } };
    own[unit[u"test"_s]] = { { Value::TestPressure, 8 }, { Value::HoldMinutes, 10 } };
    for (auto it = own.cbegin(); it != own.cend(); ++it)
        QVERIFY2(project.setOwnValues(it.key(), it.value()), qPrintable(it.key()));
    const auto hasThem = [&own](const Project &in) {
        return std::ranges::all_of(own.keys(), [&](const QString &object) {
            return in.ownValues(object) == own[object];
        });
    };

    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(!project.layoutIfAdded(u"ball-valve"_s, { .line = Hot, .index = 0 }).isEmpty());
    QCOMPARE(changed.count(), 0);
    QVERIFY(hasThem(project));

    Project copy(embeddedCatalog());
    QVERIFY(copy.setValue(riserId(Hot), Value::DayPressure, 3)); // goes with the design before
    copy.replace(project);
    QVERIFY(hasThem(copy));
    compareDesigns(copy, project);
    if (QTest::currentTestFailed())
        return;
    for (auto it = own.cbegin(); it != own.cend(); ++it) // the source keeps its own
        QVERIFY2(copy.setOwnValues(it.key(), {}), qPrintable(it.key()));
    QVERIFY(hasThem(project));

    const Project empty(embeddedCatalog());
    copy.replace(empty);
    compareDesigns(copy, empty);
    QCOMPARE(copy.value(riserId(Cold), Value::DayPressure), RiserPressure);
}

void TstEngineeringValues::aJointsRatingIsKeptWithPlainSeals()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QString key = unit[u"joint"_s];
    const QString flax = u"flax-paste"_s;
    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(project.setValue(key, Value::RatedPressure, 25));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(jointOf(project, key).ratedPressure, 25.0);
    QCOMPARE(project.value(key, Value::RatedPressure), 25.0);
    QCOMPARE(project.defaultValue(key, Value::RatedPressure), 16.0);
    QCOMPARE(project.ownValues(key), (EngineeringValues{ { Value::RatedPressure, 25 } }));
    const QHash<QString, JointChoice> rated{
        { key, { FittingWay::Plain, { flax, flax }, { { Value::RatedPressure, 25 } } } }
    };
    QCOMPARE(project.jointChoices(), rated);

    QVERIFY(project.setValue(key, Value::RatedPressure, 16));
    QVERIFY(project.jointChoices().isEmpty());
    QCOMPARE(jointOf(project, key).ratedPressure, 16.0);

    QVERIFY(project.setValue(key, Value::RatedPressure, 25));
    const PlacedPart neighbour = *project.part(unit[u"y-strainer"_s]);
    QVERIFY(project.removePart(neighbour.id));
    QVERIFY(project.jointChoices().isEmpty());
    QCOMPARE(project.addPart(neighbour, { .line = Cold, .index = 2 }), neighbour.id);
    QCOMPARE(jointOf(project, key).ratedPressure, 16.0);
    project.restoreJointChoices(rated);
    QCOMPARE(jointOf(project, key).ratedPressure, 25.0);
    QCOMPARE(project.value(key, Value::RatedPressure), 25.0);
}

void TstEngineeringValues::jointChoicesCarryTheRating()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QString key = unit[u"joint"_s];
    const QString flax = u"flax-paste"_s, thread = u"sealing-thread"_s;
    const QStringList sealings{ thread, u"gasket"_s, flax };
    QVERIFY(project.setJointChoice(key, { FittingWay::Union, sealings }));

    // A rating leaves the way and the sealings as they are.
    QVERIFY(project.setValue(key, Value::RatedPressure, 25));
    QCOMPARE(project.jointChoices().value(key),
             (JointChoice{ FittingWay::Union, sealings, { { Value::RatedPressure, 25 } } }));
    QCOMPARE(project.defaultValue(key, Value::RatedPressure), 10.0); // the union's
    // Another way puts other fittings in.
    QVERIFY(project.setJointChoice(key, { FittingWay::Plain, {} }));
    QVERIFY(project.ownValues(key).isEmpty());
    QCOMPARE(jointOf(project, key).ratedPressure, 16.0);

    // The choice's values are checked as setOwnValues() checks them, against the way's fittings.
    QVERIFY(project.setJointChoice(key,
                                   { FittingWay::Union, {}, { { Value::RatedPressure, 16 } } }));
    QCOMPARE(jointOf(project, key).ratedPressure, 16.0);
    QVERIFY(project.setJointChoice(key,
                                   { FittingWay::Plain, {}, { { Value::RatedPressure, 16 } } }));
    QVERIFY(project.jointChoices().isEmpty()); // the nipple's default
    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(!project.setJointChoice(key,
                                    { FittingWay::Plain, {}, { { Value::RatedPressure, 101 } } }));
    QVERIFY(!project.setJointChoice(key, { FittingWay::Plain, {}, { { Value::Loss, 1 } } }));
    QVERIFY(!project.setJointChoice(unit[u"riser-joint"_s],
                                    { FittingWay::Plain, {}, { { Value::RatedPressure, 25 } } }));
    QCOMPARE(changed.count(), 0);
}

void TstEngineeringValues::aChoiceThatCantBeUsedHasNoRating()
{
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QString key = unit[u"joint"_s], sections = unit[u"section-joint"_s];
    const QString flax = u"flax-paste"_s;
    const EngineeringValues rating{ { Value::RatedPressure, 25 } };
    // A union has three seals, and two sections screw together the plain way only.
    project.restoreJointChoices({ { key, { FittingWay::Union, { flax }, rating } },
                                  { sections, { FittingWay::Union, {}, rating } } });
    QCOMPARE(jointOf(project, key).way, FittingWay::Plain);
    QCOMPARE(jointOf(project, key).ratedPressure, 16.0);
    QCOMPARE(project.value(key, Value::RatedPressure), 16.0);
    QVERIFY(project.ownValues(key).isEmpty());
    QCOMPARE(jointOf(project, sections).ratedPressure, 0.0);
    QCOMPARE(project.value(sections, Value::RatedPressure), 0.0);
    QVERIFY(project.ownValues(sections).isEmpty());

    QVERIFY(project.setValue(key, Value::RatedPressure, 30)); // for the joint as it is made
    QCOMPARE(project.jointChoices().value(key),
             (JointChoice{ FittingWay::Plain, { flax, flax }, { { Value::RatedPressure, 30 } } }));
}

void TstEngineeringValues::showsTheSameRounds()
{
    QVERIFY(showsTheSame(Value::InnerDiameter, 14.4, 14.399999));
    QVERIFY(!showsTheSame(Value::InnerDiameter, 14.4, 14.3));
    QVERIFY(!showsTheSame(Value::Friction, 0.030, 0.031));
    QVERIFY(showsTheSame(Value::Friction, 0.030, 0.0304));
    QVERIFY(showsTheSame(Value::ClogLitres, 300, 300.4));
}

void TstEngineeringValues::risersFollowTheUnit()
{
    Project project(embeddedCatalog());
    const QString cold = buildUnit(project)[u"ball-valve"_s];
    const QString hot = project.lineParts(Hot).first().id;
    Simulation simulation(project);
    QSignalSpy solved(&simulation, &Simulation::solved);
    const auto risersAt = [&](double coldBar, double hotBar) {
        return simulation.riserPressure(Cold) == coldBar && simulation.riserPressure(Hot) == hotBar
                && isNear(simulation.pressure(cold, u"in"_s), coldBar)
                && isNear(simulation.pressure(hot, u"in"_s), hotBar);
    };
    QVERIFY(project.setValue(riserId(Cold), Value::DayPressure, 5));
    QVERIFY(project.setValue(riserId(Hot), Value::DayPressure, 3.5));
    QVERIFY(risersAt(5, 3.5));
    QCOMPARE(solved.count(), 2);
    QVERIFY(project.setValue(riserId(Cold), Value::DayPressure, 5)); // nothing differs
    QCOMPARE(solved.count(), 2);

    QVERIFY(project.setValue(riserId(Cold), Value::NightPressure, 8));
    QVERIFY(project.setValue(riserId(Hot), Value::NightPressure, 6));
    QVERIFY(project.setValue(riserId(Cold), Value::DropPressure, 1));
    QVERIFY(risersAt(5, 3.5)); // neither event is on
    QCOMPARE(solved.count(), 5);
    QVERIFY(simulation.setNightPressure(true));
    QVERIFY(risersAt(8, 6));
    QVERIFY(simulation.setPressureDrop(true));
    QVERIFY(risersAt(1, 6));
    QCOMPARE(solved.count(), 7);
}

void TstEngineeringValues::aRiserAtZeroLeavesTheUnitDry()
{
    QTest::failOnWarning(); // a solve that doesn't settle warns
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QString cistern = unit[u"toilet-cistern"_s];
    QVERIFY(project.removePart(project.lineParts(Hot).first().id)); // the cold line is all
    Simulation simulation(project);
    QVERIFY(simulation.setOpen(unit[u"ball-valve"_s], 0, true));
    QVERIFY(simulation.setOpen(unit[u"manifold-3"_s], 2, true));
    QVERIFY(simulation.setOn(cistern, true));
    simulation.step(10);
    const double level = simulation.tankLevel(cistern);
    QVERIFY(level > 0);
    QVERIFY(simulation.fixtureFlow(cistern) > MinShownFlow);

    QVERIFY(project.setValue(riserId(Cold), Value::DayPressure, 0));
    const auto isDry = [&] {
        const auto isZero = [](double x) { return isNear(x, 0); };
        return std::ranges::all_of(simulation.solution().pressures, isZero)
                && std::ranges::all_of(simulation.solution().flows, isZero);
    };
    QVERIFY(isDry());
    QVERIFY(simulation.isSettled());
    simulation.step(60);
    QVERIFY(isDry());
    QVERIFY(simulation.isSettled());
    QVERIFY(simulation.isOn(cistern)); // still waiting for water
    QVERIFY(isNear(simulation.tankLevel(cistern), level));
}

void TstEngineeringValues::pumpedToIsInWholeStrokes()
{
    QCOMPARE(pumpedTo(9), 9.0);
    QCOMPARE(pumpedTo(8.5), 9.0);
}

// On a tee between two shut ball valves, which nothing leaks from.
void TstEngineeringValues::testFollowsTheUnit()
{
    Project project(embeddedCatalog());
    addAt(project, u"ball-valve"_s, { .line = Cold, .index = 0 });
    const QString tee = addAt(project, u"tee"_s, { .line = Cold, .index = 1 });
    addAt(project, u"ball-valve"_s, { .line = Cold, .index = 2 });
    const QString test = pressureTestId();
    QVERIFY(project.setOwnValues(test,
                                 { { Value::TestPressure, 8 },
                                   { Value::WorkingPressure, 5 },
                                   { Value::HoldMinutes, 10 } }));
    Simulation simulation(project);
    QSignalSpy done(&simulation, &Simulation::testDone);
    QVERIFY(simulation.setTestMode(true));
    QVERIFY(simulation.attachPump({ tee, u"side"_s }));

    QVERIFY(strokes(simulation, 7));
    QCOMPARE(simulation.testStage(), TestStage::Pumping);
    QVERIFY(strokes(simulation, 1));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    QCOMPARE(simulation.stageTimeLeft(), 600.0);
    simulation.step(600);
    QCOMPARE(simulation.testStage(), TestStage::Lowering);
    QVERIFY(simulation.release() && simulation.release());
    QCOMPARE(simulation.testStage(), TestStage::Lowering);
    QVERIFY(simulation.release());
    QCOMPARE(simulation.testStage(), TestStage::Working);
    QCOMPARE(simulation.stageTimeLeft(), 600.0);
    QCOMPARE(done.count(), 0);
    simulation.step(600);
    QCOMPARE(simulation.testStage(), TestStage::Done);
    QCOMPARE(done.count(), 1);

    QVERIFY(project.setValue(test, Value::TestPressure, 8.5));
    QCOMPARE(simulation.testStage(), TestStage::None);
    while (simulation.holdsPressure())
        simulation.release();
    QVERIFY(strokes(simulation, 8));
    QCOMPARE(simulation.testStage(), TestStage::Pumping);
    QVERIFY(strokes(simulation, 1));
    QCOMPARE(simulation.testStage(), TestStage::Holding);
    QCOMPARE(simulation.needle(), pumpedTo(8.5));
    QVERIFY(project.setValue(test, Value::HoldMinutes, 20));
    QCOMPARE(simulation.testStage(), TestStage::None);
}

void TstEngineeringValues::replacedUnitStartsWhole()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const QString check = checkLine(project);
    QCOMPARE(check, u"p2"_s);
    QVERIFY(project.setValue(riserId(Cold), Value::DayPressure, 12));
    simulation.step(30);
    QVERIFY(simulation.setTestMode(true));
    QVERIFY(simulation.broken().contains(check));
    QVERIFY(!simulation.puddles().isEmpty());

    Project other(embeddedCatalog());
    QCOMPARE(checkLine(other), check);
    QSignalSpy solved(&simulation, &Simulation::solved);
    project.replace(other);
    QCOMPARE(simulation.broken(), QStringList());
    QCOMPARE(solved.count(), 1); // the old unit isn't solved again
    QVERIFY(isNear(simulation.pressure(check, u"in"_s), 4));
    QCOMPARE(simulation.elapsed(), 0.0);
    QVERIFY(simulation.puddles().isEmpty());
    QVERIFY(!simulation.isTestMode());

    // What the new unit's own pressure breaks, it breaks.
    QVERIFY(other.setValue(riserId(Cold), Value::DayPressure, 12));
    project.replace(other);
    QVERIFY(simulation.broken().contains(check));
}

// The machine on the second of two sections, so that its water passes along the first; a second
// machine on the second section's other outlet.
void TstEngineeringValues::lossesChangeTheFlow()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
    const QString upper = addAt(project, u"manifold-2"_s, { .line = Cold, .index = 0 });
    const QString other = project.addFixture({ {}, u"washing-machine"_s, 750 });
    QVERIFY(!project.addPipe({ {},
                               { line.section, u"outlet-2"_s },
                               { other, u"cold"_s },
                               u"ppr-20"_s,
                               8 })
                     .isEmpty());
    QVERIFY(simulation.setOpen(line.section, 2, true));
    const auto flowWith = [](double valve, double section, double outlet) {
        return std::sqrt(4 / (zeta15(valve) + zeta15(section) + zeta15(outlet) + pipe8 + machineR));
    };
    QVERIFY(simulation.setOn(line.machine, true));
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(0.3, 0.16, 11));

    QVERIFY(project.setValue(line.parts[0], Value::Loss, 5));
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(5, 0.16, 11));
    QVERIFY(project.setOwnValues(line.parts[0], {}));

    QVERIFY(project.setValue(upper, Value::Loss, 3));
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(0.3, 3, 11));
    QVERIFY(project.setOwnValues(upper, {}));

    QVERIFY(project.setValue(line.section, Value::OutletLoss, 40));
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(0.3, 0.16, 40));
    QVERIFY(simulation.setOpen(line.section, 1, false)); // a knock's leaks would change the flow
    QVERIFY(simulation.setOn(other, true));
    VERIFY_NEAR(simulation.fixtureFlow(other), flowWith(0.3, 0.16, 40));
}

void TstEngineeringValues::pipeValuesChangeTheFlowAndTheKnock_data()
{
    QTest::addColumn<Value>("value");
    QTest::addColumn<double>("number");
    QTest::addColumn<double>("resistance"); // the pipe's
    QTest::addColumn<double>("inner");      // mm, what the knock uses
    QTest::newRow("inner 10 mm") << Value::InnerDiameter << 10.0 << pipeR(8, 10) << 10.0;
    QTest::newRow("friction 0.05") << Value::Friction << 0.05 << pipeR(8, 14.4, 0.05) << 14.4;
}

void TstEngineeringValues::pipeValuesChangeTheFlowAndTheKnock()
{
    QFETCH(const Value, value);
    QFETCH(const double, number);
    QFETCH(const double, resistance);
    QFETCH(const double, inner);
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
    QVERIFY(project.setValue(line.pipe, value, number));
    QVERIFY(simulation.setOn(line.machine, true));
    const double flow = std::sqrt(4 / (bv + outletR + resistance + machineR));
    VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
    QVERIFY(simulation.setOn(line.machine, false));
    VERIFY_NEAR(onlyKnock(simulation).spike, spike(flow, inner));
}

void TstEngineeringValues::ratingsMoveTheBreakingPoint()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const MachineLine line = machineLine(
            project, simulation, { u"ball-valve"_s, u"meter"_s, u"check-valve"_s }, u"mp-16"_s);
    const QString meter = line.parts[1], check = line.parts[2];
    const QString above = line.parts[0] + u'|' + meter, below = meter + u'|' + check;
    const QString toSection = check + u'|' + line.section;
    // The meter's nuts, the check valve, the section and the pipe are rated 10, the rest more.
    for (const QString &object : { check, above, below })
        QCOMPARE(project.value(object, Value::RatedPressure), 10.0);
    QVERIFY(project.value(toSection, Value::RatedPressure) > 12);
    for (const QString &object : { check, above, line.section })
        QVERIFY(project.setValue(object, Value::RatedPressure, 25));
    QVERIFY(simulation.broken().isEmpty());

    QVERIFY(project.setValue(line.pipe, Value::RatedPressure, 5));
    QVERIFY(simulation.broken().isEmpty()); // at 4 bar
    QVERIFY(project.setValue(riserId(Cold), Value::DayPressure, 6));
    QCOMPARE(simulation.broken(), QStringList{ line.pipe });
    const Break pipeBreak = simulation.breakOf(line.pipe).value_or(Break{});
    VERIFY_NEAR(pipeBreak.at, 6);
    QCOMPARE(pipeBreak.rated, 5.0);

    // The joint above the meter holds with its own rating, the same one below it breaks.
    QVERIFY(project.setValue(riserId(Cold), Value::DayPressure, 12));
    QCOMPARE(simulation.broken(), (QStringList{ below, line.pipe }));
    QCOMPARE(simulation.breakOf(below).value_or(Break{}).rated, 10.0);

    // A higher rating mends nothing, and what broke keeps the rating it broke at.
    QVERIFY(project.setValue(line.pipe, Value::RatedPressure, 25));
    QVERIFY(project.setValue(below, Value::RatedPressure, 25));
    QCOMPARE(simulation.broken(), (QStringList{ below, line.pipe }));
    QCOMPARE(simulation.breakOf(line.pipe).value_or(Break{}), pipeBreak);
    QCOMPARE(simulation.breakOf(below).value_or(Break{}).rated, 10.0);
}

void TstEngineeringValues::fixtureValuesSizeTheOpening()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s });
    QVERIFY(simulation.setOn(line.machine, true));
    const auto flowWith
            = [](double opening) { return std::sqrt(4 / (bv + outletR + pipe8 + opening)); };
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(1.96 / 144));
    QVERIFY(project.setValue(line.machine, Value::Flow, 20));
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(1.96 / 400));
    QVERIFY(project.setValue(line.machine, Value::MinPressure, 1));
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(1.0 / 400));
    QVERIFY(project.setOwnValues(line.machine, { { Value::MinPressure, 1 } }));
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowWith(1.0 / 144));
}

void TstEngineeringValues::clogLitresSetTheStep()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const MachineLine line
            = machineLine(project, simulation, { u"ball-valve"_s, u"y-strainer"_s, u"meter"_s });
    const QString strainer = line.parts[1];
    QVERIFY(project.setValue(strainer, Value::ClogLitres, 100));
    QVERIFY(simulation.setOn(line.machine, true));
    const auto flowAt = [](double share) {
        return std::sqrt(
                4 / (bv + zeta15(8.2 / (share * share)) + zeta15(9) + outletR + pipe8 + machineR));
    };
    simulation.step(100 / flowAt(1) * 60 - 1);
    QCOMPARE(simulation.openShare(strainer), 1.0);
    simulation.step(2);
    QCOMPARE(simulation.openShare(strainer), 0.9);
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowAt(0.9));
    VERIFY_NEAR(simulation.caught(strainer), 100 + flowAt(0.9) / 60); // a second at the new flow
    simulation.step(100 / flowAt(0.9) * 60 - 2);
    QCOMPARE(simulation.openShare(strainer), 0.9);
    simulation.step(2);
    QCOMPARE(simulation.openShare(strainer), 0.8);
    const double caught = simulation.caught(strainer);
    VERIFY_NEAR(caught, 200 + flowAt(0.8) / 60);

    QVERIFY(project.setValue(strainer, Value::ClogLitres, 50));
    QCOMPARE(simulation.openShare(strainer), 0.6);
    VERIFY_NEAR(simulation.fixtureFlow(line.machine), flowAt(0.6));
    QCOMPARE(simulation.caught(strainer), caught);
}

// The meter's mesh catches here, as no strainer sits above it.
void TstEngineeringValues::clogStepsAreTheSameAtEveryTick()
{
    const auto caughtIn = [](double tick, double &share) { // L in an hour
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line = machineLine(project, simulation, { u"ball-valve"_s, u"meter"_s });
        const QString meter = line.parts[1];
        project.setValue(meter, Value::ClogLitres, 130);
        simulation.setOn(line.machine, true);
        while (simulation.elapsed() < 3600 - 1e-6)
            simulation.step(tick);
        share = simulation.openShare(meter);
        return simulation.caught(meter);
    };
    double slowShare = 0, fastShare = 0;
    const double slow = caughtIn(1, slowShare), fast = caughtIn(60, fastShare);
    QVERIFY2(slow > 5 * 130 && slow < 9 * 130, qPrintable(QString::number(slow)));
    QCOMPARE(slowShare, 1 - 0.1 * std::floor(slow / 130));
    QCOMPARE(fastShare, slowShare);
    QVERIFY2(isNear(fast, slow), qPrintable(u"%1 and %2"_s.arg(fast, 0, 'g', 12).arg(slow)));
}

void TstEngineeringValues::theBestArrestorCounts_data()
{
    QTest::addColumn<double>("nearShare"); // %, what each lets through; near: the manifold
    QTest::addColumn<double>("farShare");
    QTest::addColumn<bool>("nearCounts");
    QTest::newRow("the farther is better") << 25.0 << 10.0 << false;
    QTest::newRow("the nearer is better") << 10.0 << 25.0 << true;
    QTest::newRow("equal defaults") << 25.0 << 25.0 << true;
    QTest::newRow("equal") << 40.0 << 40.0 << true;
    QTest::newRow("nothing gets through") << 25.0 << 0.0 << false;
    QTest::newRow("all gets through") << 100.0 << 100.0 << true;
}

void TstEngineeringValues::theBestArrestorCounts()
{
    QFETCH(const double, nearShare);
    QFETCH(const double, farShare);
    QFETCH(const bool, nearCounts);
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const MachineLine line
            = machineLine(project, simulation, { u"ball-valve"_s, u"tee"_s, u"tee"_s });
    const QString farArrestor = addAt(project, u"arrestor"_s, { .host = line.parts[1] });
    const QString nearArrestor = addAt(project, u"arrestor"_s, { .host = line.parts[2] });
    QVERIFY(project.setValue(farArrestor, Value::KnockShare, farShare));
    QVERIFY(project.setValue(nearArrestor, Value::KnockShare, nearShare));
    QVERIFY(simulation.setOn(line.machine, true));
    const double flow = std::sqrt(4 / (bv + 2 * zeta15(0.5) + outletR + pipe8 + machineR));
    VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
    QVERIFY(simulation.setOn(line.machine, false));
    QCOMPARE(simulation.lastKnock().lines.size(), 1);
    const LineKnock knock = onlyKnock(simulation);
    const double left = std::min(nearShare, farShare) / 100 * spike(flow, 14.4);
    VERIFY_NEAR(knock.spike, left);
    VERIFY_NEAR(knock.peak, 4 + left);
    QCOMPARE(knock.arrestor, nearCounts ? nearArrestor : farArrestor);
}

void TstEngineeringValues::aSlowerCloseKnocksSofter()
{
    // A 3 m pipe's reflection is back after 2 · 3 / 480 = 0.0125 s.
    VERIFY_NEAR(closingShare(3, 0.05), 0.25);
    QCOMPARE(closingShare(3, 0), 1.0);
    QCOMPARE(closingShare(3, 0.01), 1.0);

    const double flow = std::sqrt(4 / (bv + outletR + pipeR(3, 14.4) + machineR));
    for (const auto &[seconds, share] : { std::pair(0.0, 1.0), std::pair(0.05, 0.25) }) {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const MachineLine line
                = machineLine(project, simulation, { u"ball-valve"_s }, u"ppr-20"_s, 3);
        // Whole at any knock, so that the pipe stands still after it.
        for (const QString &object : { line.section, line.pipe })
            QVERIFY(project.setValue(object, Value::RatedPressure, 100));
        QVERIFY(project.setValue(line.machine, Value::ClosingTime, seconds));
        QVERIFY(simulation.setOn(line.machine, true));
        VERIFY_NEAR(simulation.pipeFlow(line.pipe), flow);
        QVERIFY(simulation.setOn(line.machine, false));
        QVERIFY(isNear(simulation.pipeFlow(line.pipe), 0)); // the water still stops at once
        VERIFY_NEAR(onlyKnock(simulation).spike, share * spike(flow, 14.4));
    }
}

void TstEngineeringValues::aSlowerMixerKnocksEachLineByItsPipe()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    for (const Line side : { Cold, Hot }) {
        const QString valve = addAt(project, u"ball-valve"_s, { .line = side, .index = 0 });
        const QString section = addAt(project, u"manifold-2"_s, { .line = side, .index = 0 });
        addAt(project, u"manifold-cap"_s, { .line = side });
        QVERIFY(!project.addPipe({ {},
                                   { section, u"outlet-1"_s },
                                   { mixer, side == Cold ? u"cold"_s : u"hot"_s },
                                   u"ppr-20"_s,
                                   side == Cold ? 3.0 : 6.0 })
                         .isEmpty());
        QVERIFY(simulation.setOpen(valve, 0, true));
        QVERIFY(simulation.setOpen(section, 1, true));
    }
    QVERIFY(project.setValue(mixer, Value::ClosingTime, 0.05));
    QVERIFY(simulation.setOn(mixer, true));
    // Both lines lose the same 4 − p bar up to the mixer, which is at p = M·Q²: each carries
    // √((4 − p)/R), so with g the sum of their 1/√R, Q² = (4 − p)·g² and 4 − p = 4/(1 + M·g²).
    const double coldR = bv + outletR + pipeR(3, 14.4), hotR = bv + outletR + pipeR(6, 14.4);
    const double g = 1 / std::sqrt(coldR) + 1 / std::sqrt(hotR);
    const double lost = 4 / (1 + orificeR(7.2) * g * g);
    QVERIFY(simulation.setOn(mixer, false));
    const QList<LineKnock> &lines = simulation.lastKnock().lines;
    QCOMPARE(lines.size(), 2);
    VERIFY_NEAR(lines[0].spike, 0.25 * spike(std::sqrt(lost / coldR), 14.4));
    VERIFY_NEAR(lines[1].spike, 0.5 * spike(std::sqrt(lost / hotR), 14.4)); // 12 / 480 / 0.05
}

void TstEngineeringValues::valvesShutAtTheirOwnTimes()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const DrivenLine line = drivenLine(project, simulation);
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QCOMPARE(simulation.driveTimeLeft(), 20.0);

    simulation.step(4.9);
    QVERIFY(simulation.isOpen(line.first));
    QVERIFY(simulation.isOpen(line.second));
    simulation.step(0.2);
    QVERIFY(!simulation.isOpen(line.first));
    QVERIFY(simulation.isOpen(line.second));
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(!simulation.setOpen(line.first, 0, true)); // held until the reset

    simulation.step(14.8);
    QVERIFY(simulation.isOpen(line.second));
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    simulation.step(0.2);
    QVERIFY(!simulation.isOpen(line.first));
    QVERIFY(!simulation.isOpen(line.second));
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(std::isinf(simulation.driveTimeLeft()));
}

void TstEngineeringValues::valvesShutAtTheSameMomentsAtEveryTick_data()
{
    QTest::addColumn<double>("tick"); // s
    QTest::newRow("one step of 60") << 60.0;
    QTest::newRow("sixty steps of 1") << 1.0;
    QTest::newRow("steps that miss both times") << 0.7;
}

void TstEngineeringValues::valvesShutAtTheSameMomentsAtEveryTick()
{
    QFETCH(const double, tick);
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const DrivenLine line = drivenLine(project, simulation);
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    const double alarm = simulation.elapsed();
    QList<std::pair<QString, double>> moments; // each valve that shut, and s from the alarm
    connect(&simulation, &Simulation::solved, this, [&] {
        for (const QString &id : { line.first, line.second }) {
            const auto listed = [&id](const auto &moment) { return moment.first == id; };
            if (!simulation.isOpen(id) && std::ranges::none_of(moments, listed))
                moments.append({ id, simulation.elapsed() - alarm });
        }
    });
    while (simulation.elapsed() < alarm + 60 - 1e-6)
        simulation.step(tick);
    QCOMPARE(moments.size(), 2);
    QCOMPARE(moments[0].first, line.first);
    QVERIFY2(isNear(moments[0].second, 5), qPrintable(QString::number(moments[0].second)));
    QCOMPARE(moments[1].first, line.second);
    QVERIFY2(isNear(moments[1].second, 20), qPrintable(QString::number(moments[1].second)));
}

void TstEngineeringValues::resetDuringTheDriveReopensWhatItShut()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const DrivenLine line = drivenLine(project, simulation);
    const QString byHand = addAt(project, u"motorized-valve"_s, { .line = Cold, .index = 3 });
    QVERIFY(project.setValue(byHand, Value::DriveTime, 5));
    QVERIFY(simulation.setOpen(byHand, 0, false));
    QVERIFY(simulation.valvesToReopen().isEmpty());
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    QVERIFY(simulation.valvesToReopen().isEmpty());

    simulation.step(7);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QCOMPARE(simulation.valvesToReopen(), QStringList{ line.first });
    QVERIFY(!simulation.resetController()); // the sensor is wet
    QVERIFY(!simulation.isOpen(line.first));
    QVERIFY(mopAround(project, simulation, line.sensor));
    QVERIFY(simulation.resetController());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    QVERIFY(simulation.isOpen(line.first));
    QVERIFY(simulation.isOpen(line.second));
    QVERIFY(!simulation.isOpen(byHand));
    QVERIFY(simulation.valvesToReopen().isEmpty());

    // What the last alarm shut is forgotten at the next.
    QVERIFY(simulation.setOpen(line.first, 0, false));
    simulation.step(7);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(simulation.valvesToReopen().isEmpty());
    QVERIFY(mopAround(project, simulation, line.sensor));
    QVERIFY(simulation.resetController());
    QVERIFY(!simulation.isOpen(line.first));
    QVERIFY(simulation.isOpen(line.second));

    // Once the alarm is Shut, every one opens.
    simulation.step(30);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QCOMPARE(simulation.valvesToReopen(), (QStringList{ line.first, line.second, byHand }));
    QVERIFY(mopAround(project, simulation, line.sensor));
    QVERIFY(simulation.resetController());
    for (const QString &id : { line.first, line.second, byHand })
        QVERIFY(simulation.isOpen(id));
}

void TstEngineeringValues::aValveDeletedDuringTheDrive()
{
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const DrivenLine line = drivenLine(project, simulation);
        QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
        simulation.step(7);
        QVERIFY(!simulation.isOpen(line.first));
        const PlacedPart first = *project.part(line.first);
        QVERIFY(project.removePart(line.first));
        QCOMPARE(project.addPart(first, { .line = Cold, .index = 1 }), line.first);
        QVERIFY(!simulation.isOpen(line.first));
        QCOMPARE(simulation.valvesToReopen(), QStringList{ line.first });
        QCOMPARE(simulation.alarmState(), AlarmState::Closing);
        simulation.step(14);
        QCOMPARE(simulation.alarmState(), AlarmState::Shut);
        QVERIFY(!simulation.isOpen(line.second));
    }
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const DrivenLine line = drivenLine(project, simulation);
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    simulation.step(7);
    const PlacedPart second = *project.part(line.second);
    QVERIFY(project.removePart(line.second));
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QCOMPARE(project.addPart(second, { .line = Cold, .index = 2 }), line.second);
    QVERIFY(simulation.isOpen(line.second));
    QVERIFY(mopAround(project, simulation, line.sensor));
    QVERIFY(simulation.resetController());
    QVERIFY(simulation.isOpen(line.first));
    QVERIFY(simulation.isOpen(line.second));
}

void TstEngineeringValues::aTimeChangedDuringTheDriveCountsFromTheAlarm()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const DrivenLine line = drivenLine(project, simulation);
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    simulation.step(3);
    QVERIFY(project.setValue(line.first, Value::DriveTime, 2)); // the second still drives
    QVERIFY(!simulation.isOpen(line.first));
    QVERIFY(simulation.isOpen(line.second));
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(isNear(simulation.driveTimeLeft(), 17));

    simulation.step(4);
    QVERIFY(project.setValue(line.first, Value::DriveTime, 60)); // it has shut: nothing to wait for
    QVERIFY(!simulation.isOpen(line.first));
    QVERIFY(isNear(simulation.driveTimeLeft(), 13));
    QVERIFY(project.setValue(line.second, Value::DriveTime, 30));
    QVERIFY(isNear(simulation.driveTimeLeft(), 23));

    QSignalSpy solved(&simulation, &Simulation::solved);
    QVERIFY(project.setValue(line.second, Value::DriveTime, 3));
    QVERIFY(!simulation.isOpen(line.second));
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QCOMPARE(solved.count(), 1);
}

void TstEngineeringValues::aControllerWithoutAValveKeepsTenSeconds()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const DrivenLine line = drivenLine(project, simulation);
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    QCOMPARE(simulation.driveTimeLeft(), 20.0);
    simulation.step(4);
    QVERIFY(project.removePart(line.first));
    QVERIFY(project.removePart(line.second));
    QVERIFY(isNear(simulation.driveTimeLeft(), 6));
    simulation.step(5.9);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    simulation.step(0.2);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    QVERIFY(simulation.valvesToReopen().isEmpty());

    QVERIFY(mopAround(project, simulation, line.sensor));
    QVERIFY(simulation.resetController());
    simulation.step(1);
    QCOMPARE(simulation.alarmState(), AlarmState::Closing);
    QVERIFY(simulation.driveTimeLeft() <= 10 && simulation.driveTimeLeft() > 9);
}

void TstEngineeringValues::extremeValuesStillSettle_data()
{
    QTest::addColumn<bool>("evenAtMax"); // the values with an even number in the enum, else at min
    QTest::addColumn<bool>("oddAtMax");
    QTest::addColumn<double>("length"); // m, every pipe's
    QTest::newRow("min") << false << false << MinPipeLength;
    QTest::newRow("max") << true << true << MaxPipeLength;
    // The highest ζ and λ with the narrowest bore and the fixtures' smallest openings, all broken.
    QTest::newRow("alternating") << true << false << MaxPipeLength;
    QTest::newRow("the opposite") << false << true << MinPipeLength;
}

void TstEngineeringValues::extremeValuesStillSettle()
{
    QTest::failOnWarning(); // a solve that doesn't settle warns
    QFETCH(const bool, evenAtMax);
    QFETCH(const bool, oddAtMax);
    QFETCH(const double, length);
    const auto extreme = [&](Value value) {
        // FoulLitres is left out of the count, so the values after it keep their extremes.
        const bool isEven = (static_cast<int>(value) - (value > Value::FoulLitres)) % 2 == 0;
        // The test pressure can't be below the working pressure, which has an odd number.
        const bool atMax
                = isEven ? evenAtMax || (value == Value::TestPressure && oddAtMax) : oddAtMax;
        return atMax ? valueSpec(value).max : valueSpec(value).min;
    };
    Project project(embeddedCatalog());
    const QHash<QString, QString> unit = buildUnit(project);
    const QList<Pipe> pipes = project.pipes();
    for (Pipe pipe : pipes) {
        pipe.length = length;
        QVERIFY(project.updatePipe(pipe));
    }
    for (const QString &object : unit) {
        EngineeringValues values;
        for (const Value value : project.valuesOf(object))
            values[value] = extreme(value);
        QVERIFY2(project.setOwnValues(object, values), qPrintable(object));
    }
    Simulation simulation(project);
    const auto isSound = [&] {
        const auto isFinite = [](double x) { return std::isfinite(x); };
        return simulation.isSettled()
                && std::ranges::all_of(simulation.solution().pressures, isFinite)
                && std::ranges::all_of(simulation.solution().flows, isFinite);
    };
    QVERIFY(simulation.setOpen(unit[u"ball-valve"_s], 0, true));
    for (const int outlet : { 1, 2, 3 })
        QVERIFY(simulation.setOpen(unit[u"manifold-3"_s], outlet, true));
    // By day, at night and in a pressure drop, as a riser at its least is at 0 bar.
    for (const auto &[night, drop] :
         { std::pair(false, false), std::pair(true, false), std::pair(false, true) }) {
        simulation.setNightPressure(night);
        simulation.setPressureDrop(drop);
        for (const QString &name : { u"kitchen-mixer"_s, u"toilet-cistern"_s }) {
            simulation.setOn(unit[name], true);
            QVERIFY(isSound());
        }
        for (const bool on : { true, false }) {
            QVERIFY(simulation.setOn(unit[u"washing-machine"_s], on));
            QVERIFY(isSound());
            simulation.step(60);
            QVERIFY(isSound());
        }
        QVERIFY(simulation.setOn(unit[u"kitchen-mixer"_s], false));
        QVERIFY(isSound());
    }
}

QTEST_GUILESS_MAIN(TstEngineeringValues)
#include "tst_engineeringvalues.moc"
