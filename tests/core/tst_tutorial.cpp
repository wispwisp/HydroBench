// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"

#include <QTest>

using namespace Qt::StringLiterals;

namespace {

QByteArray script(const QString &steps, int version = 1)
{
    return u"{\"version\": %1, \"steps\": [%2]}"_s.arg(version).arg(steps).toUtf8();
}

// The last step is the ending, as the loader demands, unless a test says otherwise.
QString step(const QString &actions, const QString &id = u"a"_s,
             const QString &head = u"\"title\": \"T\", \"text\": \"X\","_s, bool ending = true)
{
    return u"{\"id\": \"%1\", %2 \"ending\": %3, \"actions\": [%4]}"_s.arg(
            id, head, ending ? u"true"_s : u"false"_s, actions);
}

QString action(const QString &body)
{
    return u"{%1}"_s.arg(body);
}

using Kind = TutorialAction::Kind;
using Until = TutorialAction::Until;

QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

} // namespace

class TestTutorial : public QObject
{
    Q_OBJECT

private slots:
    void loadsEveryActionKind()
    {
        const QStringList actions = {
            u"\"do\":\"place\",\"part\":\"ball-valve\",\"line\":\"cold\""_s,
            u"\"do\":\"place\",\"part\":\"motorized-valve\",\"after\":\"cold:ball-valve\""_s,
            u"\"do\":\"place\",\"part\":\"gauge-10\",\"host\":\"cold:tee#1\""_s,
            u"\"do\":\"place\",\"part\":\"manifold-cap\",\"line\":\"cold\""_s,
            u"\"do\":\"place\",\"auto\":true,\"part\":\"floor-sensor\",\"x\":450"_s,
            u"\"do\":\"place\",\"auto\":true,\"part\":\"leak-controller\""_s,
            u"\"do\":\"remove\",\"target\":\"hot:tee#1/side\""_s,
            u"\"do\":\"fixture\",\"part\":\"kitchen-mixer\",\"x\":-250"_s,
            u"\"do\":\"pipe\",\"from\":\"cold:manifold-3#1.outlet-1\","_s
                    + u"\"to\":\"fixture:kitchen-mixer.cold\",\"system\":\"ppr-20\""_s,
            u"\"do\":\"joint\",\"from\":\"hot:reducer\",\"to\":\"hot:tee#2\","_s
                    + u"\"way\":\"union\",\"nutSealing\":\"flax-paste\""_s,
            u"\"do\":\"valve\",\"target\":\"hot:manifold-3\",\"outlet\":1,\"on\":true"_s,
            u"\"do\":\"switch\",\"target\":\"fixture:kitchen-mixer\",\"on\":true"_s,
            u"\"do\":\"fault\",\"target\":\"fixture:washing-machine\",\"fault\":\"burstHose\""_s,
            u"\"do\":\"mop\""_s,
            u"\"do\":\"reset\""_s,
            u"\"do\":\"plug\""_s,
            u"\"do\":\"detachPump\""_s,
            u"\"do\":\"nightPressure\",\"on\":true"_s,
            u"\"do\":\"pressureDrop\",\"on\":false"_s,
            u"\"do\":\"testMode\",\"on\":true"_s,
            u"\"do\":\"attachPump\",\"target\":\"hot:tee#1.side\""_s,
            u"\"do\":\"stroke\",\"value\":9"_s,
            u"\"do\":\"release\",\"value\":6"_s,
            u"\"do\":\"wait\",\"until\":\"seconds\",\"value\":60"_s,
            u"\"do\":\"wait\",\"until\":\"firstHoldOver\""_s,
            u"\"do\":\"wait\",\"until\":\"testDone\""_s,
            u"\"do\":\"wait\",\"until\":\"controllerShut\""_s,
        };
        QStringList bodies;
        for (const QString &body : actions)
            bodies << action(body);
        const TutorialLoad load = loadTutorial(script(step(bodies.join(u','))), embeddedCatalog());
        QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
        QCOMPARE(load.steps.size(), 1);
        QVERIFY(load.steps.first().ending);
        const QList<TutorialAction> &a = load.steps.first().actions;
        QCOMPARE(a.size(), actions.size());

        QCOMPARE(a[0].kind, Kind::Place);
        QCOMPARE(a[0].part, u"ball-valve"_s);
        QCOMPARE(a[0].line, std::optional(Line::Cold));
        QVERIFY(!a[0].automatic);
        QCOMPARE(a[1].after, u"cold:ball-valve"_s);
        QVERIFY(!a[1].line);
        QCOMPARE(a[2].host, u"cold:tee#1"_s);
        QCOMPARE(a[3].part, u"manifold-cap"_s);
        QVERIFY(a[4].automatic);
        QCOMPARE(a[4].x, 450.0);
        QCOMPARE(a[5].part, u"leak-controller"_s);
        QVERIFY(a[5].automatic);
        QCOMPARE(a[6].kind, Kind::Remove);
        QCOMPARE(a[6].target, u"hot:tee#1/side"_s);
        QCOMPARE(a[7].kind, Kind::PlaceFixture);
        QCOMPARE(a[7].part, u"kitchen-mixer"_s);
        QCOMPARE(a[7].x, -250.0);
        QCOMPARE(a[8].kind, Kind::Pipe);
        QCOMPARE(a[8].from, u"cold:manifold-3#1.outlet-1"_s);
        QCOMPARE(a[8].to, u"fixture:kitchen-mixer.cold"_s);
        QCOMPARE(a[8].system, u"ppr-20"_s);
        QCOMPARE(a[9].kind, Kind::Joint);
        QCOMPARE(a[9].from, u"hot:reducer"_s);
        QCOMPARE(a[9].to, u"hot:tee#2"_s);
        QCOMPARE(a[9].way, std::optional(FittingWay::Union));
        QCOMPARE(a[9].nutSealing, u"flax-paste"_s);
        QCOMPARE(a[10].kind, Kind::Valve);
        QCOMPARE(a[10].target, u"hot:manifold-3"_s);
        QCOMPARE(a[10].outlet, 1);
        QVERIFY(a[10].on);
        QCOMPARE(a[11].kind, Kind::Switch);
        QCOMPARE(a[11].target, u"fixture:kitchen-mixer"_s);
        QCOMPARE(a[12].kind, Kind::Fault);
        QCOMPARE(a[12].target, u"fixture:washing-machine"_s);
        QCOMPARE(a[12].fault, FixtureFault::BurstHose);
        QCOMPARE(a[13].kind, Kind::Mop);
        QCOMPARE(a[14].kind, Kind::Reset);
        QCOMPARE(a[15].kind, Kind::Plug);
        QCOMPARE(a[16].kind, Kind::DetachPump);
        QCOMPARE(a[17].kind, Kind::NightPressure);
        QVERIFY(a[17].on);
        QCOMPARE(a[18].kind, Kind::PressureDrop);
        QVERIFY(!a[18].on);
        QCOMPARE(a[19].kind, Kind::TestMode);
        QCOMPARE(a[20].kind, Kind::AttachPump);
        QCOMPARE(a[20].target, u"hot:tee#1.side"_s);
        QCOMPARE(a[21].kind, Kind::Stroke);
        QCOMPARE(a[21].value, 9.0);
        QCOMPARE(a[22].kind, Kind::Release);
        QCOMPARE(a[22].value, 6.0);
        QCOMPARE(a[23].kind, Kind::Wait);
        QCOMPARE(a[23].until, Until::Seconds);
        QCOMPARE(a[23].value, 60.0);
        QCOMPARE(a[24].until, Until::FirstHoldOver);
        QCOMPARE(a[25].until, Until::TestDone);
        QCOMPARE(a[26].until, Until::ControllerShut);
    }

    void rejectsInvalidScript_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<QString>("error");
        const auto one = [](const QString &body) { return script(step(action(body))); };
        QTest::newRow("not json") << QByteArray("{") << u"parse"_s;
        QTest::newRow("version") << script(step(action(u"\"do\":\"mop\""_s)), 2) << u"version"_s;
        QTest::newRow("no title") << script(
                step(action(u"\"do\":\"mop\""_s), u"a"_s, u"\"text\": \"X\","_s))
                                  << u"needs id, title and text"_s;
        QTest::newRow("duplicate id")
                << script(step(action(u"\"do\":\"mop\""_s), u"x"_s,
                               u"\"title\": \"T\", \"text\": \"X\","_s, false)
                          + u","_s + step(action(u"\"do\":\"mop\""_s), u"x"_s))
                << u"duplicate id"_s;
        QTest::newRow("unknown kind") << one(u"\"do\":\"dance\""_s) << u"unknown kind"_s;
        QTest::newRow("unknown part")
                << one(u"\"do\":\"place\",\"part\":\"widget\",\"line\":\"cold\""_s)
                << u"unknown part"_s;
        QTest::newRow("unknown fixture")
                << one(u"\"do\":\"fixture\",\"part\":\"widget\",\"x\":0"_s) << u"unknown fixture"_s;
        QTest::newRow("place without a place") << one(u"\"do\":\"place\",\"part\":\"ball-valve\""_s)
                                               << u"needs line, after or host"_s;
        QTest::newRow("bad reference")
                << one(u"\"do\":\"remove\",\"target\":\"cold-ball\""_s) << u"bad reference"_s;
        QTest::newRow("unknown type in reference")
                << one(u"\"do\":\"remove\",\"target\":\"cold:widget\""_s)
                << u"unknown type in reference"_s;
        QTest::newRow("pipe without to")
                << one(u"\"do\":\"pipe\",\"from\":\"cold:manifold-3.outlet-1\","_s
                       + u"\"system\":\"ppr-20\""_s)
                << u"needs from and to"_s;
        QTest::newRow("unknown system")
                << one(u"\"do\":\"pipe\",\"from\":\"cold:manifold-3.outlet-1\","_s
                       + u"\"to\":\"fixture:kitchen-mixer.cold\",\"system\":\"steel\""_s)
                << u"unknown system"_s;
        QTest::newRow("unknown way")
                << one(u"\"do\":\"joint\",\"from\":\"cold:tee\",\"to\":\"cold:reducer\","_s
                       + u"\"way\":\"glue\""_s)
                << u"unknown way"_s;
        QTest::newRow("unknown sealing")
                << one(u"\"do\":\"joint\",\"from\":\"cold:tee\",\"to\":\"cold:reducer\","_s
                       + u"\"way\":\"union\",\"nutSealing\":\"spit\""_s)
                << u"unknown sealing"_s;
        QTest::newRow("unknown fault")
                << one(u"\"do\":\"fault\",\"target\":\"fixture:washing-machine\","_s
                       + u"\"fault\":\"melt\""_s)
                << u"unknown fault"_s;
        QTest::newRow("unknown until")
                << one(u"\"do\":\"wait\",\"until\":\"later\""_s) << u"unknown wait"_s;
        QTest::newRow("seconds without a value")
                << one(u"\"do\":\"wait\",\"until\":\"seconds\""_s) << u"needs a value"_s;
        QTest::newRow("stroke without a value")
                << one(u"\"do\":\"stroke\""_s) << u"needs a value"_s;
        QTest::newRow("valve without a target")
                << one(u"\"do\":\"valve\",\"on\":true"_s) << u"needs a target"_s;
        QTest::newRow("last step not ending")
                << script(step(action(u"\"do\":\"mop\""_s), u"a"_s,
                               u"\"title\": \"T\", \"text\": \"X\","_s, false))
                << u"last step must be ending"_s;
    }
    void rejectsInvalidScript()
    {
        QFETCH(QByteArray, json);
        QFETCH(QString, error);
        const TutorialLoad load = loadTutorial(json, embeddedCatalog());
        QVERIFY2(!load.errors.isEmpty(), "the script was accepted");
        QVERIFY2(load.errors.join(u'\n').contains(error), qPrintable(load.errors.join(u'\n')));
    }

    void errorsAreCollectedWithTheirPlace()
    {
        const QString two = action(u"\"do\":\"dance\""_s) + u","_s
                + action(u"\"do\":\"valve\",\"on\":true"_s);
        const TutorialLoad load = loadTutorial(script(step(two)), embeddedCatalog());
        QCOMPARE(load.errors.size(), 2);
        QVERIFY(load.errors.at(0).startsWith(u"step 1 action 1:"_s));
        QVERIFY(load.errors.at(1).startsWith(u"step 1 action 2:"_s));
    }

    void referencesResolve()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial({}, project, simulation);
        const QString bv = addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        const QString t1 = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
        const QString red = addPart(project, u"reducer"_s, { .line = Line::Cold, .index = 2 });
        const QString t2 = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 3 });
        const QString gauge = addPart(project, u"gauge-10"_s, { .host = t1 });
        const QString s1 = addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
        const QString s2 = addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 1 });
        const QString cap = addPart(project, u"manifold-cap"_s, { .line = Line::Cold });
        const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 300 });
        QVERIFY(!bv.isEmpty() && !gauge.isEmpty() && !s2.isEmpty() && !cap.isEmpty());
        QVERIFY(!mixer.isEmpty());

        QCOMPARE(tutorial.objectId(u"cold:ball-valve"_s), bv);
        QCOMPARE(tutorial.objectId(u"cold:tee"_s), t1);
        QCOMPARE(tutorial.objectId(u"cold:tee#2"_s), t2);
        QCOMPARE(tutorial.objectId(u"cold:tee#1/side"_s), gauge);
        QCOMPARE(tutorial.objectId(u"cold:tee#2/side"_s), QString());
        QCOMPARE(tutorial.objectId(u"cold:manifold-3#2"_s), s2);
        QCOMPARE(tutorial.objectId(u"cold:manifold-cap"_s), cap);
        QCOMPARE(tutorial.objectId(u"fixture:kitchen-mixer"_s), mixer);
        QCOMPARE(tutorial.objectId(u"hot:tee"_s), QString());
        QCOMPARE(tutorial.objectId(u"cold:tee#3"_s), QString());
        QCOMPARE(tutorial.objectId(u"controller"_s), QString());
        const QString controller = addPart(project, u"leak-controller"_s, {});
        QCOMPARE(tutorial.objectId(u"controller"_s), controller);

        QCOMPARE(tutorial.portRef(u"cold:manifold-3#1.outlet-2"_s),
                 std::optional(PortRef{ s1, u"outlet-2"_s }));
        QCOMPARE(tutorial.portRef(u"fixture:kitchen-mixer.hot"_s),
                 std::optional(PortRef{ mixer, u"hot"_s }));
        QCOMPARE(tutorial.portRef(u"cold:tee#1.side"_s), std::optional(PortRef{ t1, u"side"_s }));
        QVERIFY(!tutorial.portRef(u"hot:manifold-3.outlet-1"_s));

        QString key;
        for (const Joint &j : project.joints()) {
            if (j.a == t1 && j.b == red)
                key = j.key;
        }
        QVERIFY(!key.isEmpty());
        QCOMPARE(tutorial.jointKey(u"cold:tee#1"_s, u"cold:reducer"_s), key);
        QCOMPARE(tutorial.jointKey(u"cold:reducer"_s, u"cold:tee#1"_s), key);
        QCOMPARE(tutorial.jointKey(u"cold:ball-valve"_s, u"cold:reducer"_s), QString());
    }

    void spotsFollowTheMount()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial({}, project, simulation);
        addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        addPart(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
        const QString red = addPart(project, u"reducer"_s, { .line = Line::Cold, .index = 2 });
        addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });

        TutorialAction a;
        a.kind = Kind::Place;
        a.part = u"ball-valve"_s;
        a.after = u"cold:tee#1"_s;
        QCOMPARE(tutorial.spot(a), std::optional(Spot{ .line = Line::Cold, .index = 2 }));
        a.after = {};
        a.line = Line::Hot;
        QCOMPARE(tutorial.spot(a), std::optional(Spot{ .line = Line::Hot, .index = 0 }));

        a = {};
        a.kind = Kind::Place;
        a.part = u"gauge-10"_s;
        a.host = u"cold:reducer"_s;
        QCOMPARE(tutorial.spot(a), std::optional(Spot{ .host = red }));

        a = {};
        a.kind = Kind::Place;
        a.part = u"manifold-3"_s;
        a.after = u"cold:manifold-3#1"_s;
        QCOMPARE(tutorial.spot(a), std::optional(Spot{ .line = Line::Cold, .index = 1 }));

        a = {};
        a.kind = Kind::Place;
        a.part = u"manifold-cap"_s;
        a.line = Line::Cold;
        QCOMPARE(tutorial.spot(a), std::optional(Spot{ .line = Line::Cold }));

        a = {};
        a.kind = Kind::Place;
        a.part = u"floor-sensor"_s;
        a.x = 450;
        QCOMPARE(tutorial.spot(a), std::optional(Spot{ .x = 450 }));

        a = {};
        a.kind = Kind::Place;
        a.part = u"leak-controller"_s;
        QCOMPARE(tutorial.spot(a), std::optional(Spot{}));

        a = {};
        a.kind = Kind::Place;
        a.part = u"ball-valve"_s;
        a.after = u"hot:tee"_s; // not on the board
        QVERIFY(!tutorial.spot(a));
        a.kind = Kind::Mop;
        QVERIFY(!tutorial.spot(a));
    }
};

QTEST_APPLESS_MAIN(TestTutorial)
#include "tst_tutorial.moc"
