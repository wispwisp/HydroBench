// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/results.h"
#include "tutorialunit.h"

#include <QtTest>

#include <algorithm>
#include <cmath>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

using Value = EngineeringValue;
using Group = ResultRow::Group;
using Kind = ResultState::Kind;

bool near(double actual, double expected)
{
    return std::abs(actual - expected) <= 0.005;
}

double numberOf(double value)
{
    return value;
}

// An empty value is no number, so it is near none.
double numberOf(const std::optional<double> &value)
{
    return value.value_or(std::nan(""));
}

#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(near(numberOf(actual), (expected)), \
             qPrintable(u"%1, expected %2"_s.arg(numberOf(actual)).arg(double(expected))))

} // namespace

class TstResults : public QObject
{
    Q_OBJECT
private slots:
    void init()
    {
        m_project.replace(tutorialUnit());
        m_simulation.reset();
    }

    void rowsFollowTheUnit()
    {
        const QList<ResultRow> rows = resultRows(m_project, m_simulation);
        const auto objects = [&](Group group) {
            QStringList list;
            for (const ResultRow &row : rows) {
                if (row.group == group)
                    list << label(row);
            }
            return list;
        };
        QCOMPARE(objects(Group::Fixtures),
                 (QStringList{ u"kitchen-mixer"_s, u"washbasin-mixer"_s, u"bath-mixer"_s,
                               u"toilet-cistern"_s, u"washing-machine"_s, u"dishwasher"_s }));
        QCOMPARE(objects(Group::Pipes).size(), 9);
        QCOMPARE(objects(Group::Cold),
                 (QStringList{ u"cold-riser"_s, u"BV1"_s, u"MV1"_s, u"F1"_s, u"WM1"_s, u"CV1"_s,
                               u"T1"_s, u"PRV1"_s, u"T2"_s, u"WA1"_s, u"M1"_s, u"M2"_s, u"C1"_s }));
        QCOMPARE(objects(Group::Hot),
                 (QStringList{ u"hot-riser"_s, u"BV2"_s, u"MV2"_s, u"F2"_s, u"WM2"_s, u"CV2"_s,
                               u"T3"_s, u"PRV2"_s, u"T4"_s, u"WA2"_s, u"M3"_s, u"C2"_s }));
        // The pipes follow their fixtures, a mixer's cold pipe before its hot one.
        QStringList pipeInlets;
        for (const ResultRow &row : rows) {
            if (row.group == Group::Pipes) {
                const Pipe &pipe = *m_project.pipe(row.object);
                pipeInlets << pipe.inlet.id + u'/' + pipe.inlet.port;
            }
        }
        QList<PlacedFixture> byX = m_project.fixtures();
        std::ranges::stable_sort(byX, {}, &PlacedFixture::x);
        QStringList expected;
        for (const PlacedFixture &fixture : byX) {
            for (const QString &port : { u"cold"_s, u"hot"_s }) {
                if (m_project.pipeOn({ fixture.id, port }))
                    expected << fixture.id + u'/' + port;
            }
        }
        QCOMPARE(pipeInlets, expected);
    }

    void numbersOfThreeFixtures()
    {
        threeOn();
        const ResultRow dishwasher = rowOf(fixtureOf(m_project, u"dishwasher"_s));
        VERIFY_NEAR(dishwasher.pressure, 1.888);
        VERIFY_NEAR(dishwasher.limit, 1.96);
        VERIFY_NEAR(dishwasher.flow, 11.778);
        VERIFY_NEAR(dishwasher.designFlow, 12);
        QVERIFY(!dishwasher.lost);

        const ResultRow pipe = rowOf(pipeTo(fixtureOf(m_project, u"dishwasher"_s)));
        VERIFY_NEAR(pipe.pressure, 2.009);
        VERIFY_NEAR(pipe.pressureTo, 1.888);
        VERIFY_NEAR(pipe.lost, 0.121);
        VERIFY_NEAR(pipe.limit, 20);
        VERIFY_NEAR(pipe.flow, 11.778);

        const ResultRow prv = rowOf(partNamed(m_project, u"PRV1"_s));
        VERIFY_NEAR(prv.pressure, 3.550);
        VERIFY_NEAR(prv.pressureTo, 2.091);
        VERIFY_NEAR(prv.lost, 1.458);
        VERIFY_NEAR(prv.limit, 16);
        VERIFY_NEAR(prv.flow, 21.311);

        const ResultRow riser = rowOf(riserId(Line::Cold));
        VERIFY_NEAR(riser.pressure, 4.0);
        VERIFY_NEAR(riser.flow, 21.311);
        QVERIFY(!riser.limit);

        const ResultRow first = rowOf(partNamed(m_project, u"M1"_s));
        VERIFY_NEAR(first.pressure, 2.081);
        VERIFY_NEAR(first.pressureTo, 2.077);
        VERIFY_NEAR(first.flow, 21.311);
        const ResultRow second = rowOf(partNamed(m_project, u"M2"_s));
        VERIFY_NEAR(second.flow, 23.776);
        VERIFY_NEAR(second.lost, 0);
    }

    void weakIsJudgedAsShown()
    {
        threeOn();
        QCOMPARE(m_simulation.supply(fixtureOf(m_project, u"dishwasher"_s)), Supply::Weak);
        QCOMPARE(m_simulation.supply(fixtureOf(m_project, u"washing-machine"_s)), Supply::Enough);
        QCOMPARE(m_simulation.supply(fixtureOf(m_project, u"toilet-cistern"_s)), Supply::Off);
    }

    void restLosesNothing()
    {
        openEverything(m_project, m_simulation);
        const ResultRow prv = rowOf(partNamed(m_project, u"PRV1"_s));
        VERIFY_NEAR(prv.pressure, 4);
        VERIFY_NEAR(prv.pressureTo, 3);
        QVERIFY(!prv.lost);

        QVERIFY(m_simulation.setOpen(partNamed(m_project, u"BV1"_s), 0, false));
        const ResultRow shut = rowOf(partNamed(m_project, u"BV1"_s));
        VERIFY_NEAR(shut.pressure, 4);
        VERIFY_NEAR(shut.pressureTo, 0);
        QVERIFY(!shut.lost);
    }

    void aStoppedMixerShowsBothInlets()
    {
        openEverything(m_project, m_simulation);
        QVERIFY(m_simulation.setOpen(partNamed(m_project, u"M1"_s), 3, false));
        const ResultRow bath = rowOf(fixtureOf(m_project, u"bath-mixer"_s));
        VERIFY_NEAR(bath.pressure, 0);
        QVERIFY(bath.pressureTo);
        VERIFY_NEAR(bath.pressureTo, 3);
    }

    void aFlippedPartReadsTopDown()
    {
        threeOn();
        const QString id = partNamed(m_project, u"F1"_s);
        const ResultRow upright = rowOf(id);
        PlacedPart part = *m_project.part(id);
        part.flipped = true;
        QVERIFY(m_project.updatePart(part));
        const ResultRow flipped = rowOf(id);
        VERIFY_NEAR(flipped.pressure, m_simulation.pressure(id, u"out"_s));
        VERIFY_NEAR(flipped.pressureTo, m_simulation.pressure(id, u"in"_s));
        QVERIFY(flipped.flow.value_or(0) > 0);
        QVERIFY(upright.pressure > 0);
    }

    void limitsAreTheUnitsOwn()
    {
        threeOn();
        const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
        QVERIFY(m_project.setValue(dishwasher, Value::MinPressure, 1.5));
        VERIFY_NEAR(rowOf(dishwasher).limit, 1.5);
        QCOMPARE(m_simulation.supply(dishwasher), Supply::Enough);
        const QString pipe = pipeTo(dishwasher);
        QVERIFY(m_project.setValue(pipe, Value::RatedPressure, 12));
        VERIFY_NEAR(rowOf(pipe).limit, 12);
    }

    void aRiserAtZeroGivesNoWater()
    {
        QVERIFY(m_project.setValue(riserId(Line::Cold), Value::DayPressure, 0));
        QVERIFY(m_project.setValue(riserId(Line::Hot), Value::DayPressure, 0));
        threeOn();
        QCOMPARE(m_simulation.supply(fixtureOf(m_project, u"dishwasher"_s)), Supply::NoWater);
        for (const ResultRow &row : resultRows(m_project, m_simulation)) {
            QVERIFY(std::isfinite(row.pressure));
            for (const std::optional<double> &value :
                 { row.pressureTo, row.lost, row.limit, row.flow, row.designFlow })
                QVERIFY(!value || std::isfinite(*value));
        }
    }

    void aJointHasARowOnlyWhileItLeaks()
    {
        openEverything(m_project, m_simulation);
        const QString key = partNamed(m_project, u"PRV2"_s) + u'|' + partNamed(m_project, u"T4"_s);
        const auto hotObjects = [&] {
            QStringList list;
            for (const ResultRow &row : resultRows(m_project, m_simulation)) {
                if (row.group == Group::Hot)
                    list << row.object;
            }
            return list;
        };
        QVERIFY(!hotObjects().contains(key));

        QVERIFY(m_project.joint(key));
        const Joint joint = m_project.joint(key).value_or(Joint{});
        QStringList sealings;
        for (const Seal &seal : joint.seals)
            sealings << (seal.kind == SealKind::Nut ? u"flax-paste"_s : seal.sealing);
        QVERIFY(m_project.setJointChoice(key, { joint.way, sealings }));
        const QStringList hot = hotObjects();
        QCOMPARE(hot.indexOf(key), hot.indexOf(partNamed(m_project, u"T4"_s)) - 1);
        QVERIFY(rowOf(key).flow.value_or(0) > 0);
    }

    void emptyUnitHasNoRows()
    {
        m_project.replace(Project(embeddedCatalog()));
        QVERIFY(resultRows(m_project, m_simulation).isEmpty());
    }

    void fixtureStates()
    {
        threeOn();
        QCOMPARE(kindsOf(fixtureOf(m_project, u"dishwasher"_s)), (QList<Kind>{ Kind::Weak }));
        QCOMPARE(kindsOf(fixtureOf(m_project, u"washing-machine"_s)), (QList<Kind>{ Kind::On }));
        QCOMPARE(kindsOf(fixtureOf(m_project, u"kitchen-mixer"_s)), (QList<Kind>{ Kind::Off }));

        const QString cistern = fixtureOf(m_project, u"toilet-cistern"_s);
        QVERIFY(m_simulation.setOn(cistern, true));
        QCOMPARE(kindsOf(cistern),
                 m_simulation.supply(cistern) == Supply::Weak
                         ? (QList<Kind>{ Kind::Weak, Kind::Filling })
                         : (QList<Kind>{ Kind::Filling }));
    }

    void valveAndSectionStates()
    {
        openEverything(m_project, m_simulation);
        const QString valve = partNamed(m_project, u"BV1"_s);
        QCOMPARE(kindsOf(valve), (QList<Kind>{ Kind::Open }));
        QVERIFY(m_simulation.setOpen(valve, 0, false));
        QCOMPARE(kindsOf(valve), (QList<Kind>{ Kind::Shut }));

        const QString section = partNamed(m_project, u"M1"_s);
        for (int outlet = 1; m_simulation.hasValve(section, outlet); ++outlet)
            m_simulation.setOpen(section, outlet, outlet == 1 || outlet == 3);
        QList<ResultState> states = rowOf(section).states;
        QCOMPARE(states.size(), 1);
        QCOMPARE(states.first().kind, Kind::OutletsOpen);
        QCOMPARE(states.first().outlets, (QList<int>{ 1, 3 }));
        for (int outlet = 1; m_simulation.hasValve(section, outlet); ++outlet)
            m_simulation.setOpen(section, outlet, false);
        QCOMPARE(kindsOf(section), (QList<Kind>{ Kind::Shut }));
    }

    void waterFlowingBack()
    {
        threeOn();
        const ResultRow pipe
                = rowOf(m_project.pipeOn({ fixtureOf(m_project, u"bath-mixer"_s), u"cold"_s })->id);
        VERIFY_NEAR(pipe.flow, -2.465);
        QVERIFY(pipe.lost.value_or(-1) >= 0);
        QCOMPARE(kindsOf(pipe), (QList<Kind>{ Kind::FlowsBack }));
        QCOMPARE(mark(pipe), Mark::Warning);
    }

    void brokenPartKeepsItsNumbers()
    {
        openEverything(m_project, m_simulation);
        const QString section = partNamed(m_project, u"M1"_s);
        QVERIFY(m_project.setValue(section, Value::RatedPressure, 2.5));
        const ResultRow broken = rowOf(section);
        QCOMPARE(kindsOf(broken), (QList<Kind>{ Kind::Broken, Kind::Leaks, Kind::OutletsOpen }));
        QCOMPARE(broken.states[0].kind, Kind::Broken);
        VERIFY_NEAR(broken.states[0].value, 3);
        VERIFY_NEAR(broken.states[0].rated, 2.5);
        QCOMPARE(broken.states[1].kind, Kind::Leaks);
        QVERIFY(broken.states[1].value > 0);
        QCOMPARE(mark(broken), Mark::Fault);

        QVERIFY(m_project.setValue(section, Value::RatedPressure, 10));
        QCOMPARE(rowOf(section).states, broken.states);
    }

    void meshStates()
    {
        threeOn();
        const QString mesh = partNamed(m_project, u"F1"_s);
        QVERIFY(m_project.setValue(mesh, Value::ClogLitres, 10));
        QCOMPARE(kindsOf(mesh), QList<Kind>{});
        runUntil([&] { return m_simulation.openShare(mesh) < 1; });
        ResultRow row = rowOf(mesh);
        QCOMPARE(row.states.size(), 1);
        QCOMPARE(row.states[0].kind, Kind::MeshOpen);
        VERIFY_NEAR(row.states[0].value, 0.9);
        QCOMPARE(mark(row), Mark::None);

        runUntil([&] { return m_simulation.openShare(mesh) <= CloggedShare; });
        row = rowOf(mesh);
        QCOMPARE(kindsOf(row), (QList<Kind>{ Kind::Clogged, Kind::MeshOpen }));
        VERIFY_NEAR(row.states[1].value, 0.5);
        QCOMPARE(mark(row), Mark::Warning);
    }

    void fouledReducerState()
    {
        // Above everything on the cold line, so that the riser's dirt gets to it.
        const QString prv
                = m_project.addPart(partFromType(*m_project.catalog().part(u"piston-reducer"_s)),
                                    { .line = Line::Cold, .index = 0 });
        QVERIFY(!prv.isEmpty());
        QVERIFY(!m_project
                         .addPart(partFromType(*m_project.catalog().part(u"plug-1-4"_s)),
                                  { .host = prv })
                         .isEmpty());
        QVERIFY(m_project.setValue(prv, Value::FoulLitres, 10));
        threeOn();
        QCOMPARE(kindsOf(prv), QList<Kind>{});
        runUntil([&] { return m_simulation.isFouled(prv); });
        const ResultRow row = rowOf(prv);
        QCOMPARE(kindsOf(row), QList<Kind>{ Kind::Fouled });
        QCOMPARE(mark(row), Mark::Warning);
    }

    // Its own gauge doesn't make it a gauge part: it carries water and has a rating.
    void aStrainerWithItsOwnGaugeHasARow()
    {
        const QString strainer = m_project.addPart(
                partFromType(*m_project.catalog().part(u"self-cleaning-strainer"_s)),
                { .line = Line::Cold, .index = 0 });
        QVERIFY(!strainer.isEmpty());
        threeOn();
        QVERIFY(objectsOf(Group::Cold).contains(strainer));
        VERIFY_NEAR(rowOf(strainer).limit, 10);
    }

    void leakingJointHasARow()
    {
        openEverything(m_project, m_simulation);
        const QString above = partNamed(m_project, u"WM1"_s);
        const QString below = partNamed(m_project, u"CV1"_s);
        const QString key = above + u'|' + below;
        sealWrong(key);
        const QStringList cold = objectsOf(Group::Cold);
        QCOMPARE(cold.indexOf(key), cold.indexOf(above) + 1);
        QCOMPARE(cold.indexOf(key), cold.indexOf(below) - 1);
        const ResultRow row = rowOf(key);
        QCOMPARE(kindsOf(row), (QList<Kind>{ Kind::Leaks }));
        QVERIFY(row.flow);
        QCOMPARE(row.states[0].value, row.flow.value_or(0));
        VERIFY_NEAR(row.limit, 10);
        QCOMPARE(mark(row), Mark::Fault);

        QVERIFY(m_simulation.setOpen(partNamed(m_project, u"BV1"_s), 0, false));
        QVERIFY(!objectsOf(Group::Cold).contains(key));
    }

    void aSideJointFollowsItsHost()
    {
        openEverything(m_project, m_simulation);
        QString key;
        for (const Joint &joint : m_project.joints()) {
            if (joint.kind == JointKind::Side) {
                sealWrong(joint.key);
                if (objectsOf(Group::Cold).contains(joint.key)
                    || objectsOf(Group::Hot).contains(joint.key)) {
                    key = joint.key;
                    break;
                }
            }
        }
        QVERIFY(!key.isEmpty());
        QVERIFY(m_project.joint(key));
        const Joint joint = m_project.joint(key).value_or(Joint{});
        const QStringList line = objectsOf(joint.line == Line::Cold ? Group::Cold : Group::Hot);
        QCOMPARE(line.indexOf(key), line.indexOf(joint.a) + 1);
    }

    void burstHoseAndPour()
    {
        threeOn();
        const QString machine = fixtureOf(m_project, u"washing-machine"_s);
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        ResultRow row = rowOf(machine);
        QCOMPARE(kindsOf(row), (QList<Kind>{ Kind::BurstHose, Kind::Weak }));
        VERIFY_NEAR(row.states[0].value, 31.67);
        QCOMPARE(mark(row), Mark::Fault);

        const PortRef outlet = m_project.pipeOn({ machine, u"cold"_s })->outlet;
        QVERIFY(m_simulation.setOpen(outlet.id, outlet.port.mid(7).toInt(), false));
        QCOMPARE(kindsOf(machine), (QList<Kind>{ Kind::NoWater }));

        m_project.replace(Project(embeddedCatalog()));
        const QString valve = m_project.addPart(
                partFromType(*m_project.catalog().part(u"ball-valve"_s)), { .line = Line::Cold });
        QVERIFY(m_simulation.setOpen(valve, 0, true));
        row = rowOf(valve);
        QCOMPARE(row.states.first().kind, Kind::Pours);
        QVERIFY(row.states.first().value > 0);
        QCOMPARE(mark(row), Mark::Fault);
    }

    void riserEvents()
    {
        const QString cold = riserId(Line::Cold);
        const QString hot = riserId(Line::Hot);
        QVERIFY(m_simulation.setNightPressure(true));
        QCOMPARE(kindsOf(cold), (QList<Kind>{ Kind::NightPressure }));
        QCOMPARE(kindsOf(hot), (QList<Kind>{ Kind::NightPressure }));
        QVERIFY(m_simulation.setPressureDrop(true));
        QCOMPARE(kindsOf(cold), (QList<Kind>{ Kind::PressureDrop }));
        QCOMPARE(kindsOf(hot), (QList<Kind>{ Kind::NightPressure }));
    }

    void pluggedFixtures()
    {
        QVERIFY(m_simulation.setTestMode(true));
        QVERIFY(m_simulation.plugOutlets());
        int fixtures = 0;
        for (const ResultRow &row : resultRows(m_project, m_simulation)) {
            if (row.group == Group::Fixtures) {
                QCOMPARE(row.states, (QList<ResultState>{ { Kind::Plugged } }));
                ++fixtures;
            }
        }
        QCOMPARE(fixtures, 6);
    }

    // What a test changes in its unit stays in that test.
    void tutorialUnitSharesNothing()
    {
        const QString mixer = fixtureOf(m_project, u"kitchen-mixer"_s);
        QCOMPARE(m_project.fixture(mixer)->x, -250.0);
        QVERIFY(m_project.moveFixture(mixer, 850));
        QCOMPARE(tutorialUnit().fixture(mixer)->x, -250.0);
    }

private:
    QStringList objectsOf(Group group) const
    {
        QStringList list;
        for (const ResultRow &row : resultRows(m_project, m_simulation)) {
            if (row.group == group)
                list << row.object;
        }
        return list;
    }
    static QList<Kind> kindsOf(const ResultRow &row)
    {
        QList<Kind> kinds;
        for (const ResultState &state : row.states)
            kinds << state.kind;
        return kinds;
    }
    QList<Kind> kindsOf(const QString &object) const { return kindsOf(rowOf(object)); }
    // Runs the unit a second at a time, for at most ten simulated minutes.
    template<typename Done>
    void runUntil(Done done)
    {
        for (int second = 0; second < 600 && !done(); ++second)
            m_simulation.step(1);
    }
    // Seals the joint wrongly: flax on its nuts, or a gasket on its threads if it has no nut.
    void sealWrong(const QString &key)
    {
        QVERIFY(m_project.joint(key));
        const Joint joint = m_project.joint(key).value_or(Joint{});
        const bool hasNut = std::ranges::any_of(
                joint.seals, [](const Seal &seal) { return seal.kind == SealKind::Nut; });
        QStringList sealings;
        for (const Seal &seal : joint.seals) {
            if (seal.kind == SealKind::Nut)
                sealings << u"flax-paste"_s;
            else
                sealings << (hasNut ? seal.sealing : u"gasket"_s);
        }
        QVERIFY(m_project.setJointChoice(key, { joint.way, sealings }));
    }
    QString label(const ResultRow &row) const
    {
        QString designation = m_project.designation(row.object);
        if (!designation.isEmpty())
            return designation;
        const PlacedFixture *fixture = m_project.fixture(row.object);
        return fixture ? fixture->type : row.object;
    }
    ResultRow rowOf(const QString &object) const
    {
        for (const ResultRow &row : resultRows(m_project, m_simulation)) {
            if (row.object == object)
                return row;
        }
        QTest::qFail(qPrintable(u"no row for "_s + object), __FILE__, __LINE__);
        return {};
    }
    QString pipeTo(const QString &fixture) const
    {
        for (const Pipe &pipe : m_project.pipes()) {
            if (pipe.inlet.id == fixture)
                return pipe.id;
        }
        return {};
    }
    void threeOn()
    {
        openEverything(m_project, m_simulation);
        for (const QString &type : { u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s })
            QVERIFY(m_simulation.setOn(fixtureOf(m_project, type), true));
    }

    Project m_project{ embeddedCatalog() };
    Simulation m_simulation{ m_project };
};

QTEST_APPLESS_MAIN(TstResults)
#include "tst_results.moc"
