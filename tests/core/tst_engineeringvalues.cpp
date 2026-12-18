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

using namespace Qt::StringLiterals;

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

} // namespace

class TstEngineeringValues : public QObject
{
    Q_OBJECT
private slots:
    void unitIsWhole();
    void defaultsAreTheCatalogsAndTheNorms_data();
    void defaultsAreTheCatalogsAndTheNorms();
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

QTEST_GUILESS_MAIN(TstEngineeringValues)
#include "tst_engineeringvalues.moc"
