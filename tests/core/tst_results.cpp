// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/results.h"
#include "tutorialunit.h"

#include <QtTest>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

using Value = EngineeringValue;
using Group = ResultRow::Group;

bool near(double actual, double expected)
{
    return std::abs(actual - expected) <= 0.005;
}

#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(near((actual), (expected)), \
             qPrintable(u"%1, expected %2"_s.arg(double(actual)).arg(double(expected))))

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
        VERIFY_NEAR(*dishwasher.limit, 1.96);
        VERIFY_NEAR(*dishwasher.flow, 11.778);
        VERIFY_NEAR(*dishwasher.designFlow, 12);
        QVERIFY(!dishwasher.lost);

        const ResultRow pipe = rowOf(pipeTo(fixtureOf(m_project, u"dishwasher"_s)));
        VERIFY_NEAR(pipe.pressure, 2.009);
        VERIFY_NEAR(*pipe.pressureTo, 1.888);
        VERIFY_NEAR(*pipe.lost, 0.121);
        VERIFY_NEAR(*pipe.limit, 20);
        VERIFY_NEAR(*pipe.flow, 11.778);

        const ResultRow prv = rowOf(partNamed(m_project, u"PRV1"_s));
        VERIFY_NEAR(prv.pressure, 3.550);
        VERIFY_NEAR(*prv.pressureTo, 2.091);
        VERIFY_NEAR(*prv.lost, 1.458);
        VERIFY_NEAR(*prv.limit, 16);
        VERIFY_NEAR(*prv.flow, 21.311);

        const ResultRow riser = rowOf(riserId(Line::Cold));
        VERIFY_NEAR(riser.pressure, 4.0);
        VERIFY_NEAR(*riser.flow, 21.311);
        QVERIFY(!riser.limit);

        const ResultRow first = rowOf(partNamed(m_project, u"M1"_s));
        VERIFY_NEAR(first.pressure, 2.081);
        VERIFY_NEAR(*first.pressureTo, 2.077);
        VERIFY_NEAR(*first.flow, 21.311);
        const ResultRow second = rowOf(partNamed(m_project, u"M2"_s));
        VERIFY_NEAR(*second.flow, 23.776);
        VERIFY_NEAR(*second.lost, 0);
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
        VERIFY_NEAR(*prv.pressureTo, 3);
        QVERIFY(!prv.lost);

        QVERIFY(m_simulation.setOpen(partNamed(m_project, u"BV1"_s), 0, false));
        const ResultRow shut = rowOf(partNamed(m_project, u"BV1"_s));
        VERIFY_NEAR(shut.pressure, 4);
        VERIFY_NEAR(*shut.pressureTo, 0);
        QVERIFY(!shut.lost);
    }

    void aStoppedMixerShowsBothInlets()
    {
        openEverything(m_project, m_simulation);
        QVERIFY(m_simulation.setOpen(partNamed(m_project, u"M1"_s), 3, false));
        const ResultRow bath = rowOf(fixtureOf(m_project, u"bath-mixer"_s));
        VERIFY_NEAR(bath.pressure, 0);
        QVERIFY(bath.pressureTo);
        VERIFY_NEAR(*bath.pressureTo, 3);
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
        VERIFY_NEAR(*flipped.pressureTo, m_simulation.pressure(id, u"in"_s));
        QVERIFY(*flipped.flow > 0);
        QVERIFY(upright.pressure > 0);
    }

    void limitsAreTheUnitsOwn()
    {
        threeOn();
        const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
        QVERIFY(m_project.setValue(dishwasher, Value::MinPressure, 1.5));
        VERIFY_NEAR(*rowOf(dishwasher).limit, 1.5);
        QCOMPARE(m_simulation.supply(dishwasher), Supply::Enough);
        const QString pipe = pipeTo(dishwasher);
        QVERIFY(m_project.setValue(pipe, Value::RatedPressure, 12));
        VERIFY_NEAR(*rowOf(pipe).limit, 12);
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

        const Joint joint = *m_project.joint(key);
        QStringList sealings;
        for (const Seal &seal : joint.seals)
            sealings << (seal.kind == SealKind::Nut ? u"flax-paste"_s : seal.sealing);
        QVERIFY(m_project.setJointChoice(key, { joint.way, sealings }));
        const QStringList hot = hotObjects();
        QCOMPARE(hot.indexOf(key), hot.indexOf(partNamed(m_project, u"T4"_s)) - 1);
        QVERIFY(*rowOf(key).flow > 0);
    }

    void emptyUnitHasNoRows()
    {
        m_project.replace(Project(embeddedCatalog()));
        QVERIFY(resultRows(m_project, m_simulation).isEmpty());
    }

private:
    QString label(const ResultRow &row) const
    {
        const QString designation = m_project.designation(row.object);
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
