// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/joints.h"
#include "core/project.h"

#include <QtTest>

using namespace Qt::StringLiterals;

namespace {

const EndSpec f12{ u"1/2"_s, Gender::Female };
const EndSpec m12{ u"1/2"_s, Gender::Male };
const EndSpec f14{ u"1/4"_s, Gender::Female };
const EndSpec m14{ u"1/4"_s, Gender::Male };
const EndSpec f34{ u"3/4"_s, Gender::Female };
const EndSpec m34{ u"3/4"_s, Gender::Male };
const EndSpec unionOut{ u"1/2"_s, Gender::Male, false, true };

JointSide side(const EndSpec &end)
{
    return JointSide{ end, false };
}
JointSide meterEnd()
{
    return JointSide{ m34, true };
}

QString chain(const std::optional<QList<LinkedFitting>> &result)
{
    if (!result)
        return u"none"_s;
    if (result->isEmpty())
        return u"direct"_s;
    QStringList parts;
    for (const LinkedFitting &f : *result)
        parts << (f.reversed ? f.fitting + u"(r)"_s : f.fitting);
    return parts.join(u' ');
}

QList<LinkedFitting> fittingsOf(const JointSide &a, const JointSide &b, FittingWay way, bool elbow)
{
    return findFittings(embeddedCatalog(), a, b, way, elbow).value_or(QList<LinkedFitting>{});
}

} // namespace

class tst_joints : public QObject
{
    Q_OBJECT
private slots:
    void plainJoinsTheUnitsEnds()
    {
        struct Row
        {
            JointSide a, b;
            bool elbow;
            QString expected;
        };
        const QList<Row> rows{
            { side(f12), side(f12), false, u"nipple"_s },
            { side(m12), side(f12), false, u"direct"_s },
            { side(riserEnd()), side(f12), false, u"direct"_s },
            { side(f12), meterEnd(), false, u"nut-connector(r)"_s },
            { meterEnd(), side(f12), false, u"nut-connector"_s },
            { side(m12), meterEnd(), false, u"coupling nut-connector(r)"_s },
            { side(f12), side(f34), true, u"nipple adapter-3-4m-1-2f(r) elbow-3-4"_s },
            { meterEnd(), side(f34), true, u"nut-connector adapter-3-4m-1-2f(r) elbow-3-4"_s },
            { side(riserEnd()), side(f34), true, u"adapter-3-4m-1-2f(r) elbow-3-4"_s },
            { side(m34), side(f34), false, u"direct"_s },
            { side(m34), side(m12), false, u"adapter-3-4f-1-2f"_s },
            { side(f12), side(m14), false, u"bushing-1-2m-1-4f"_s },
            { side(f14), side(m14), false, u"direct"_s },
            { side(f14), side(m12), false, u"none"_s },
            { meterEnd(), side(f34), false, u"nut-connector adapter-3-4m-1-2f(r)"_s },
            { side(f34), meterEnd(), false, u"adapter-3-4m-1-2f nut-connector(r)"_s },
        };
        for (const Row &row : rows) {
            QCOMPARE(chain(findFittings(embeddedCatalog(), row.a, row.b, FittingWay::Plain,
                                        row.elbow)),
                     row.expected);
        }
    }

    void unionAndExtensionWays()
    {
        struct Row
        {
            JointSide a, b;
            bool elbow;
            FittingWay way;
            QString expected;
        };
        const QList<Row> rows{
            { side(f12), side(f12), false, FittingWay::Union, u"nipple union"_s },
            { side(f12), side(f12), false, FittingWay::Extension, u"nipple extension"_s },
            { side(m12), side(f12), false, FittingWay::Union, u"union"_s },
            { side(f12), side(m12), false, FittingWay::Union, u"union(r)"_s },
            { side(m34), side(m12), false, FittingWay::Union, u"adapter-3-4f-1-2f union(r)"_s },
            { side(f12), side(f34), true, FittingWay::Union,
              u"nipple union adapter-3-4m-1-2f(r) elbow-3-4"_s },
            { side(f12), meterEnd(), false, FittingWay::Union, u"union(r) nut-connector(r)"_s },
            { side(m34), side(f34), false, FittingWay::Union, u"none"_s },
            { side(m34), side(f34), false, FittingWay::Extension, u"none"_s },
            { side(f14), side(m14), false, FittingWay::Union, u"none"_s },
            { side(f14), side(m12), false, FittingWay::Union, u"none"_s },
        };
        for (const Row &row : rows)
            QCOMPARE(chain(findFittings(embeddedCatalog(), row.a, row.b, row.way, row.elbow)),
                     row.expected);
    }

    void sealsFollowTheMeetings()
    {
        const Catalog &c = embeddedCatalog();
        const auto flax = u"flax-paste"_s;
        const auto gasket = u"gasket"_s;
        const QList<Seal> plain{ { SealKind::Thread, u"1/2"_s, 0, flax },
                                 { SealKind::Thread, u"1/2"_s, 1, flax } };
        QCOMPARE(sealsOf(c, side(f12), side(f12),
                         fittingsOf(side(f12), side(f12), FittingWay::Plain, false)),
                 plain);

        const QList<Seal> meter{ { SealKind::Thread, u"1/2"_s, 0, flax },
                                 { SealKind::Nut, u"3/4"_s, 1, gasket } };
        QCOMPARE(sealsOf(c, side(f12), meterEnd(),
                         fittingsOf(side(f12), meterEnd(), FittingWay::Plain, false)),
                 meter);

        const QList<Seal> viaUnion{ { SealKind::Nut, u"1/2"_s, 0, gasket },
                                    { SealKind::Thread, u"1/2"_s, 1, flax } };
        QCOMPARE(sealsOf(c, side(m12), side(f12),
                         fittingsOf(side(m12), side(f12), FittingWay::Union, false)),
                 viaUnion);

        const QList<Seal> direct{ { SealKind::Thread, u"1/2"_s, 0, flax } };
        QCOMPARE(sealsOf(c, side(m12), side(f12), {}), direct);

        const QList<Seal> elbow = sealsOf(
                c, side(f12), side(f34), fittingsOf(side(f12), side(f34), FittingWay::Plain, true));
        QCOMPARE(elbow.size(), 4);
        const QStringList threads{ u"1/2"_s, u"1/2"_s, u"3/4"_s, u"3/4"_s };
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(elbow[i].kind, SealKind::Thread);
            QCOMPARE(elbow[i].thread, threads[i]);
            QCOMPARE(elbow[i].after, i);
            QCOMPARE(elbow[i].sealing, flax);
        }
    }

    void sealingFaults()
    {
        const auto fault = [](SealKind kind, const QString &thread, const QString &sealing) {
            return sealingFault(Seal{ kind, thread, 0, sealing });
        };
        for (const QString &s :
             { u"flax-paste"_s, u"sealing-thread"_s, u"anaerobic-gel"_s, u"ptfe-tape"_s })
            QCOMPARE(fault(SealKind::Thread, u"1/2"_s, s), SealingFault::None);
        QCOMPARE(fault(SealKind::Thread, u"1/2"_s, u"gasket"_s), SealingFault::GasketOnThread);
        QCOMPARE(fault(SealKind::Thread, u"1/4"_s, u"ptfe-tape"_s), SealingFault::None);
        QCOMPARE(fault(SealKind::Thread, u"3/4"_s, u"ptfe-tape"_s),
                 SealingFault::PtfeOnThreeQuarter);
        QCOMPARE(fault(SealKind::Thread, u"3/4"_s, u"flax-paste"_s), SealingFault::None);
        QCOMPARE(fault(SealKind::Nut, u"3/4"_s, u"gasket"_s), SealingFault::None);
        for (const QString &s :
             { u"flax-paste"_s, u"sealing-thread"_s, u"anaerobic-gel"_s, u"ptfe-tape"_s })
            QCOMPARE(fault(SealKind::Nut, u"3/4"_s, s), SealingFault::WindingOnNut);
    }

    void comesApartAtUnionsAndNutConnectors()
    {
        const Catalog &c = embeddedCatalog();
        const auto apart = [&c](const JointSide &a, const JointSide &b, FittingWay way) {
            return comesApart(c, a, b, fittingsOf(a, b, way, false));
        };
        QVERIFY(!apart(side(f12), side(f12), FittingWay::Plain));
        QVERIFY(apart(side(f12), meterEnd(), FittingWay::Plain));
        QVERIFY(apart(side(m12), side(f12), FittingWay::Union));
        QVERIFY(apart(side(unionOut), side(f12), FittingWay::Plain));
        QVERIFY(!apart(side(m12), side(f12), FittingWay::Plain));
    }

    void fittingsComeApartOnlyThroughAFitting()
    {
        const Catalog &c = embeddedCatalog();
        const auto apart = [&c](const JointSide &a, const JointSide &b, FittingWay way) {
            return fittingsComeApart(c, fittingsOf(a, b, way, false));
        };
        QVERIFY(!apart(side(f12), side(f12), FittingWay::Plain));      // a nipple
        QVERIFY(apart(side(f12), meterEnd(), FittingWay::Plain));      // a nut connector
        QVERIFY(apart(side(m12), side(f12), FittingWay::Union));       // a union
        QVERIFY(!apart(side(unionOut), side(f12), FittingWay::Plain)); // the side's own union
        QVERIFY(!fittingsComeApart(c, {}));
    }

    void pipeFittingMatchesThePort()
    {
        const Catalog &c = embeddedCatalog();
        QCOMPARE(pipeFitting(c, u"ppr-20"_s, m12), u"ppr-20-female"_s);
        QCOMPARE(pipeFitting(c, u"ppr-20"_s, f12), u"ppr-20-male"_s);
        QCOMPARE(pipeFitting(c, u"mp-16"_s, m12), u"mp-16-female"_s);
        QCOMPARE(pipeFitting(c, u"mp-16"_s, f12), u"mp-16-male"_s);
        QCOMPARE(pipeFitting(c, u"pex-16"_s, m12), u"pex-16-female"_s);
        QCOMPARE(pipeFitting(c, u"pex-16"_s, f12), u"pex-16-male"_s);
        QVERIFY(pipeFitting(c, u"ppr-20"_s, m34).isEmpty());
        QVERIFY(pipeFitting(c, u"nope"_s, m12).isEmpty());
    }

    // A cold line of a ball valve, a meter and a ball valve.
    void ratedPressureIsTheWeakestFittings()
    {
        Project project(embeddedCatalog());
        QStringList ids;
        for (const QString &type : { u"ball-valve"_s, u"meter"_s, u"ball-valve"_s })
            ids << project.addPart(partFromType(*project.catalog().part(type)),
                                   { .line = Line::Cold, .index = int(ids.size()) });
        const auto rated = [&](const QString &a, const QString &b) {
            return project.joint(a + u'|' + b).value_or(Joint{}).ratedPressure;
        };
        QCOMPARE(rated(ids[0], ids[1]), 10.0); // a coupling, 16, and a nut connector, 10
        QCOMPARE(rated(ids[1], ids[2]), 10.0);
        const Joint riser = project.joint(riserId(Line::Cold) + u'|' + ids[0]).value_or(Joint{});
        QVERIFY(riser.fits);
        QCOMPARE(riser.ratedPressure, 0.0); // no fittings

        // A nipple, an adapter and an elbow, 16 each; with a union, 10.
        project.addPart(partFromType(*project.catalog().part(u"manifold-2"_s)),
                        { .line = Line::Hot, .index = 0 });
        const QString tee = project.addPart(partFromType(*project.catalog().part(u"tee"_s)),
                                            { .line = Line::Hot, .index = 0 });
        const QString section = project.manifold(Line::Hot)[0].id;
        QCOMPARE(rated(tee, section), 16.0);
        QVERIFY(project.setJointChoice(tee + u'|' + section, { FittingWay::Union, {} }));
        QCOMPARE(rated(tee, section), 10.0);
    }

    void riserEndIsHalfInchMale() { QCOMPARE(riserEnd(), (EndSpec{ u"1/2"_s, Gender::Male })); }
};

QTEST_APPLESS_MAIN(tst_joints)
#include "tst_joints.moc"
