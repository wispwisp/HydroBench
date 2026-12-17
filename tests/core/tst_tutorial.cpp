// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "core/tutorialstrings.h"

#include <QFile>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

#include <cmath>
#include <functional>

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

// The steps of a script that must load cleanly.
QList<TutorialStep> loadSteps(const QString &json)
{
    const TutorialLoad load = loadTutorial(script(json), embeddedCatalog());
    if (!load.errors.isEmpty())
        qWarning("%s", qPrintable(load.errors.join(u'\n')));
    return load.steps;
}

const QString placeBall = u"\"do\":\"place\",\"part\":\"ball-valve\",\"line\":\"cold\""_s;
const QString placeMotor
        = u"\"do\":\"place\",\"part\":\"motorized-valve\",\"after\":\"cold:ball-valve\""_s;

QString addPipe(Project &project, const QString &section, int outlet, const QString &fixture,
                const QString &port)
{
    return project.addPipe(
            { {}, { section, u"outlet-%1"_s.arg(outlet) }, { fixture, port }, u"ppr-20"_s, 8 });
}

// The cold line of a pressure test, as tst_pressuretest builds it, with the pump ready.
struct TestUnit
{
    QString t1;
};

TestUnit readyTestUnit(Project &project, Simulation &simulation)
{
    TestUnit unit;
    addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    unit.t1 = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
    addPart(project, u"y-strainer"_s, { .line = Line::Cold, .index = 2 });
    addPart(project, u"meter-spacer"_s, { .line = Line::Cold, .index = 3 });
    addPart(project, u"check-valve"_s, { .line = Line::Cold, .index = 4 });
    const QString prv = addPart(project, u"reducer"_s, { .line = Line::Cold, .index = 5 });
    addPart(project, u"plug-1-4"_s, { .host = prv });
    const QString t2 = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 6 });
    addPart(project, u"plug-1-2"_s, { .host = t2 });
    const QString m1 = addPart(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addPart(project, u"manifold-cap"_s, { .line = Line::Cold });
    const QString wm = project.addFixture({ {}, u"washing-machine"_s, 610 });
    addPipe(project, m1, 1, wm, u"cold"_s);
    simulation.setTestMode(true);
    simulation.plugOutlets();
    simulation.attachPump({ unit.t1, u"side"_s });
    return unit;
}

// A small board whose objects the filter's references point at; nothing in it is done yet.
struct FilterUnit
{
    Project project{ embeddedCatalog() };
    Simulation simulation{ project };
    QString ballValve, tee, reducer, section, mixer, controller;
    FilterUnit()
    {
        ballValve = addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        tee = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
        reducer = addPart(project, u"reducer"_s, { .line = Line::Cold, .index = 2 });
        section = addPart(project, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
        mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 300 });
        controller = addPart(project, u"leak-controller"_s, {});
    }
};

using Reason = Refusal::Reason;
using UserKind = UserAction::Kind;
using UserMaker = std::function<UserAction(const FilterUnit &)>;

// The page's index in the embedded script; -1 if it has none.
int pageOf(const QString &id)
{
    const QList<TutorialStep> &steps = embeddedTutorial();
    for (int i = 0; i < steps.size(); ++i) {
        if (steps.at(i).id == id)
            return i;
    }
    return -1;
}

// The embedded script on a board of its own.
struct Run
{
    Project project{ embeddedCatalog() };
    Simulation simulation{ project };
    Tutorial tutorial{ embeddedTutorial(), project, simulation };
};

bool near(double value, double expected)
{
    return std::abs(value - expected) < 1e-6;
}

QStringList types(const QList<PlacedPart> &parts)
{
    QStringList list;
    for (const PlacedPart &part : parts)
        list << part.type;
    return list;
}

// The references of the current page's items that name nothing on the board now.
QSet<QString> unresolved(const Tutorial &t)
{
    QSet<QString> refs;
    const auto object = [&](const QString &ref) {
        if (!ref.isEmpty() && t.objectId(ref).isEmpty())
            refs << ref;
    };
    const auto port = [&](const QString &ref) {
        if (!t.portRef(ref))
            refs << ref;
    };
    for (const TutorialAction &a : t.steps().at(t.step()).actions) {
        switch (a.kind) {
        case Kind::Pipe:
            port(a.from);
            port(a.to);
            break;
        case Kind::AttachPump:
            port(a.target);
            break;
        case Kind::Joint:
            if (t.jointKey(a.from, a.to).isEmpty())
                refs << a.from + u'|' + a.to;
            break;
        default:
            object(a.after);
            object(a.host);
            object(a.target);
            break;
        }
    }
    return refs;
}

// The unit the main path builds (ADR 0030), its planted joint fixed and the test put away.
void checkTutorialUnit(const Tutorial &t, const Project &project, const Simulation &simulation)
{
    const QStringList lineTypes = { u"ball-valve"_s,  u"motorized-valve"_s,
                                    u"y-strainer"_s,  u"meter"_s,
                                    u"check-valve"_s, u"tee"_s,
                                    u"reducer"_s,     u"tee"_s };
    const QStringList sideTypes = { u"gauge-10"_s, u"gauge-10"_s, u"arrestor"_s };
    const QList<std::pair<QString, QString>> unions = { { u"y-strainer"_s, u"meter"_s },
                                                        { u"meter"_s, u"check-valve"_s },
                                                        { u"tee#1"_s, u"reducer"_s },
                                                        { u"reducer"_s, u"tee#2"_s } };
    for (const Line line : { Line::Cold, Line::Hot }) {
        const QString prefix = line == Line::Cold ? u"cold:"_s : u"hot:"_s;
        QCOMPARE(types(project.lineParts(line)), lineTypes);
        QStringList sides;
        for (const QString &host : { u"tee#1"_s, u"reducer"_s, u"tee#2"_s }) {
            const PlacedPart *side = project.part(t.objectId(prefix + host + u"/side"_s));
            sides << (side ? side->type : QString());
        }
        QCOMPARE(sides, sideTypes);
        const PlacedPart *end = project.manifoldEnd(line);
        QVERIFY(end);
        QCOMPARE(end->type, u"manifold-cap"_s);
        for (const auto &[from, to] : unions) {
            const std::optional<Joint> joint
                    = project.joint(t.jointKey(prefix + from, prefix + to));
            QVERIFY2(joint, qPrintable(prefix + from + u'|' + to));
            QCOMPARE(joint->way, FittingWay::Union);
        }
    }
    QCOMPARE(types(project.manifold(Line::Cold)),
             (QStringList{ u"manifold-3"_s, u"manifold-3"_s }));
    QCOMPARE(types(project.manifold(Line::Hot)), QStringList{ u"manifold-3"_s });
    QCOMPARE(project.fixtures().size(), 6);
    QCOMPARE(project.pipes().size(), 9);

    const std::optional<Joint> planted
            = project.joint(t.jointKey(u"hot:reducer"_s, u"hot:tee#2"_s));
    QVERIFY(planted);
    QStringList nuts;
    for (const Seal &seal : planted->seals) {
        if (seal.kind == SealKind::Nut)
            nuts << seal.sealing;
    }
    QCOMPARE(nuts, QStringList{ u"gasket"_s });
    QVERIFY(!simulation.isTestMode());
    QVERIFY(!simulation.pump());
}

} // namespace

Q_DECLARE_METATYPE(UserMaker)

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

    void releaseMayGoDownToZero()
    {
        const TutorialLoad load = loadTutorial(
                script(step(action(u"\"do\":\"release\",\"value\":0"_s))), embeddedCatalog());
        QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
        QCOMPARE(load.steps.first().actions.first().value, 0.0);
        for (const QString &body :
             { u"\"do\":\"release\""_s, u"\"do\":\"release\",\"value\":-1"_s }) {
            const TutorialLoad bad = loadTutorial(script(step(action(body))), embeddedCatalog());
            QVERIFY2(bad.errors.join(u'\n').contains(u"needs a value"_s), qPrintable(body));
        }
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
    void learnerActionsTickOff()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString both = action(placeBall) + u","_s
                + action(u"\"do\":\"place\",\"part\":\"tee\",\"after\":\"cold:ball-valve\""_s);
        Tutorial tutorial(loadSteps(step(both)), project, simulation);
        QVERIFY(tutorial.nextAction());
        QCOMPARE(tutorial.nextAction()->part, u"ball-valve"_s);

        const QString wrong = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 0 });
        QVERIFY(tutorial.nextAction());
        QCOMPARE(tutorial.nextAction()->part, u"ball-valve"_s);
        project.removePart(wrong);

        QSignalSpy spy(&tutorial, &Tutorial::progressed);
        addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        QCOMPARE(spy.count(), 1);
        QVERIFY(tutorial.nextAction());
        QCOMPARE(tutorial.nextAction()->part, u"tee"_s);
        QVERIFY(!tutorial.isStepDone());
        addPart(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
        QVERIFY(tutorial.isStepDone());
        QVERIFY(!tutorial.nextAction());
        QCOMPARE(tutorial.step(), 0);
    }

    void automaticActionsRunWhenReached()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString actions = action(placeBall) + u","_s
                + action(u"\"auto\":true,"_s + placeMotor) + u","_s
                + action(u"\"do\":\"valve\",\"target\":\"cold:ball-valve\",\"on\":true"_s);
        Tutorial tutorial(loadSteps(step(actions)), project, simulation);
        addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        QCOMPARE(project.lineParts(Line::Cold).size(), 2);
        QVERIFY(tutorial.nextAction());
        QCOMPARE(tutorial.nextAction()->kind, Kind::Valve);
    }

    void finishStepDoesTheRest()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString actions = action(placeBall) + u","_s + action(placeMotor) + u","_s
                + action(u"\"do\":\"valve\",\"target\":\"cold:ball-valve\",\"on\":true"_s);
        Tutorial tutorial(loadSteps(step(actions)), project, simulation);
        QVERIFY(tutorial.finishStep());
        QVERIFY(tutorial.isStepDone());
        QCOMPARE(project.lineParts(Line::Cold).size(), 2);
        QCOMPARE(project.lineParts(Line::Cold).at(1).type, u"motorized-valve"_s);
        QVERIFY(simulation.isOpen(tutorial.objectId(u"cold:ball-valve"_s), 0));
    }

    void goToReplaysEarlierSteps()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString steps
                = step(action(placeBall), u"a"_s, u"\"title\": \"T\", \"text\": \"X\","_s, false)
                + u","_s + step(action(placeMotor), u"b"_s);
        Tutorial tutorial(loadSteps(steps), project, simulation);
        QSignalSpy spy(&tutorial, &Tutorial::progressed);
        QVERIFY(tutorial.goTo(1));
        QCOMPARE(project.lineParts(Line::Cold).size(), 1);
        QCOMPARE(tutorial.step(), 1);
        QCOMPARE(spy.count(), 1);
        QVERIFY(tutorial.nextAction());
        QCOMPARE(tutorial.nextAction()->kind, Kind::Place);
        QVERIFY(!tutorial.goTo(2));
    }

    void goToRunsEarlierWaits()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString wait = u"\"do\":\"wait\",\"until\":\"seconds\",\"value\":60"_s;
        const QString steps = step(action(placeBall) + u","_s + action(wait), u"a"_s,
                                   u"\"title\": \"T\", \"text\": \"X\","_s, false)
                + u","_s + step(action(placeMotor), u"b"_s);
        Tutorial tutorial(loadSteps(steps), project, simulation);
        QVERIFY(tutorial.goTo(1));
        QCOMPARE(simulation.elapsed(), 60.0);
        QCOMPARE(project.lineParts(Line::Cold).size(), 1);
    }

    void goToReplaysValvesJointsAndPipes()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QStringList items = {
            placeBall,
            u"\"do\":\"place\",\"part\":\"reducer\",\"after\":\"cold:ball-valve\""_s,
            u"\"do\":\"place\",\"part\":\"tee\",\"after\":\"cold:reducer\""_s,
            u"\"do\":\"joint\",\"from\":\"cold:reducer\",\"to\":\"cold:tee\","_s
                    + u"\"way\":\"union\",\"nutSealing\":\"flax-paste\""_s,
            u"\"do\":\"place\",\"part\":\"manifold-2\",\"line\":\"cold\""_s,
            u"\"do\":\"place\",\"part\":\"manifold-cap\",\"line\":\"cold\""_s,
            u"\"do\":\"fixture\",\"part\":\"kitchen-mixer\",\"x\":300"_s,
            u"\"do\":\"pipe\",\"from\":\"cold:manifold-2.outlet-1\","_s
                    + u"\"to\":\"fixture:kitchen-mixer.cold\",\"system\":\"ppr-20\""_s,
            u"\"do\":\"valve\",\"target\":\"cold:ball-valve\",\"on\":true"_s,
            u"\"do\":\"valve\",\"target\":\"cold:manifold-2\",\"outlet\":1,\"on\":true"_s,
        };
        QStringList bodies;
        for (const QString &body : items)
            bodies << action(body);
        const QString steps
                = step(bodies.join(u','), u"a"_s, u"\"title\": \"T\", \"text\": \"X\","_s, false)
                + u","_s + step(action(u"\"do\":\"mop\""_s), u"b"_s);
        Tutorial tutorial(loadSteps(steps), project, simulation);
        QVERIFY(tutorial.goTo(1));
        const QString key = tutorial.jointKey(u"cold:reducer"_s, u"cold:tee"_s);
        const std::optional<Joint> joint = project.joint(key);
        QVERIFY(joint);
        QCOMPARE(joint->way, FittingWay::Union);
        QCOMPARE(joint->seals.at(1).sealing, u"flax-paste"_s);
        QCOMPARE(project.pipes().size(), 1);
        QVERIFY(simulation.isOpen(tutorial.objectId(u"cold:ball-valve"_s), 0));
        QVERIFY(simulation.isOpen(tutorial.objectId(u"cold:manifold-2"_s), 1));
    }

    void goToReportsAFailedAction()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString bad = u"\"do\":\"place\",\"part\":\"tee\",\"after\":\"cold:ball-valve\""_s;
        const QString steps
                = step(action(bad), u"a"_s, u"\"title\": \"T\", \"text\": \"X\","_s, false) + u","_s
                + step(action(placeBall), u"b"_s);
        Tutorial tutorial(loadSteps(steps), project, simulation);
        QVERIFY(!tutorial.goTo(1));
        QCOMPARE(tutorial.step(), 1);
    }

    void goToStartsFromScratch()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial(loadSteps(step(action(placeBall))), project, simulation);
        const QString bv = addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        addPart(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
        simulation.setOpen(bv, 0, true);
        simulation.step(5);
        QVERIFY(tutorial.goTo(0));
        QVERIFY(project.lineParts(Line::Cold).isEmpty());
        QCOMPARE(simulation.elapsed(), 0.0);
        QVERIFY(tutorial.nextAction());
    }

    void waitRunsSimulatedTimeOnly()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString wait = u"\"do\":\"wait\",\"until\":\"seconds\",\"value\":60"_s;
        Tutorial tutorial(loadSteps(step(action(wait))), project, simulation);
        QVERIFY(tutorial.isWaiting());
        QVERIFY(tutorial.runWait(30));
        QVERIFY(tutorial.isWaiting());
        QCOMPARE(simulation.elapsed(), 30.0);
        QVERIFY(tutorial.runWait(30));
        QVERIFY(tutorial.isStepDone());
        QVERIFY(!tutorial.isWaiting());
        QCOMPARE(simulation.elapsed(), 60.0);
    }

    void waitInPartsEqualsWaitAtOnce()
    {
        struct Result
        {
            double litres = 0, elapsed = 0;
        };
        const auto run = [](bool inParts) {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            const QString bv
                    = addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
            const QString meter = addPart(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
            const QString m1
                    = addPart(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
            addPart(project, u"manifold-cap"_s, { .line = Line::Cold });
            const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 300 });
            addPipe(project, m1, 1, mixer, u"cold"_s);
            simulation.setOpen(bv, 0, true);
            simulation.setOpen(m1, 1, true);
            simulation.setOn(mixer, true);
            const QString wait = u"\"do\":\"wait\",\"until\":\"seconds\",\"value\":600"_s;
            Tutorial tutorial(loadSteps(step(action(wait))), project, simulation);
            if (inParts) {
                for (int i = 0; i < 10; ++i)
                    tutorial.runWait(60);
            } else {
                tutorial.runWait(TutorialMaxWait);
            }
            return Result{ simulation.meterLitres(meter), simulation.elapsed() };
        };
        const Result parts = run(true);
        const Result once = run(false);
        QVERIFY(parts.litres > 0);
        QVERIFY(std::abs(parts.litres - once.litres) < 1e-9);
        QVERIFY(std::abs(parts.elapsed - once.elapsed) < 1e-9);
        QCOMPARE(once.elapsed, 600.0);
    }

    void waitGivesUp()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString wait = u"\"do\":\"wait\",\"until\":\"controllerShut\""_s;
        Tutorial tutorial(loadSteps(step(action(wait))), project, simulation);
        QVERIFY(!tutorial.runWait(TutorialMaxWait));
        QCOMPARE(simulation.elapsed(), TutorialMaxWait);
        QVERIFY(tutorial.isWaiting());
    }

    void strokeRepeatsUntilTheNeedleHolds()
    {
        const QString stroke = u"\"do\":\"stroke\",\"value\":9"_s;
        const QString release = u"\"do\":\"release\",\"value\":6"_s;
        {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            readyTestUnit(project, simulation);
            Tutorial tutorial(loadSteps(step(action(stroke) + u","_s + action(release))), project,
                              simulation);
            QVERIFY(simulation.stroke());
            QVERIFY(simulation.stroke());
            QVERIFY(tutorial.nextAction());
            QCOMPARE(tutorial.nextAction()->kind, Kind::Stroke);
            for (int i = 0; i < 7; ++i)
                QVERIFY(simulation.stroke());
            QVERIFY(tutorial.nextAction());
            QCOMPARE(tutorial.nextAction()->kind, Kind::Release);
            for (int i = 0; i < 2; ++i)
                QVERIFY(simulation.release());
            QVERIFY(!tutorial.isStepDone());
            QVERIFY(simulation.release());
            QVERIFY(tutorial.isStepDone());
        }
        {
            Project project(embeddedCatalog());
            Simulation simulation(project);
            readyTestUnit(project, simulation);
            Tutorial tutorial(loadSteps(step(action(stroke))), project, simulation);
            QVERIFY(simulation.stroke());
            QVERIFY(simulation.stroke());
            QVERIFY(!tutorial.isStepDone());
            QVERIFY(tutorial.finishStep());
            QVERIFY(simulation.needle() >= 9.0);
            QVERIFY(tutorial.isStepDone());
        }
    }

    void jointItemTicksOnWayAndNutSealing()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        addPart(project, u"reducer"_s, { .line = Line::Cold, .index = 0 });
        addPart(project, u"tee"_s, { .line = Line::Cold, .index = 1 });
        const QString joint = u"\"do\":\"joint\",\"from\":\"cold:reducer\",\"to\":\"cold:tee\","_s
                + u"\"way\":\"union\",\"nutSealing\":\"gasket\""_s;
        Tutorial tutorial(loadSteps(step(action(joint))), project, simulation);
        const QString key = tutorial.jointKey(u"cold:reducer"_s, u"cold:tee"_s);
        QVERIFY(!key.isEmpty());
        const QString flax = u"flax-paste"_s, gasket = u"gasket"_s;
        QVERIFY(project.setJointChoice(key, { FittingWay::Union, { flax, flax, flax } }));
        QVERIFY(!tutorial.isStepDone());
        QVERIFY(project.setJointChoice(key, { FittingWay::Union, { flax, gasket, flax } }));
        QVERIFY(tutorial.isStepDone());
    }

    void removeTicksWhenTheReferenceIsGone()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString tee = addPart(project, u"tee"_s, { .line = Line::Cold, .index = 0 });
        const QString gauge = addPart(project, u"gauge-10"_s, { .host = tee });
        QVERIFY(!gauge.isEmpty());
        Tutorial tutorial(
                loadSteps(step(action(u"\"do\":\"remove\",\"target\":\"cold:tee#1/side\""_s))),
                project, simulation);
        QVERIFY(!tutorial.isStepDone());
        QVERIFY(project.removePart(gauge));
        QVERIFY(tutorial.isStepDone());
    }

    void lockedKinds_data()
    {
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("stepKind"); // the next item, a wait or none
        for (const auto &[name, kind] :
             { std::pair{ "undo", UserKind::Undo }, std::pair{ "redo", UserKind::Redo },
               std::pair{ "new", UserKind::New }, std::pair{ "open", UserKind::Open } }) {
            QTest::addRow("%s-learner", name) << static_cast<int>(kind) << u"learner"_s;
            QTest::addRow("%s-done", name) << static_cast<int>(kind) << u"done"_s;
            QTest::addRow("%s-wait", name) << static_cast<int>(kind) << u"wait"_s;
        }
    }

    void lockedKinds()
    {
        QFETCH(int, kind);
        QFETCH(QString, stepKind);
        const QString body = stepKind == u"wait"
                ? u"\"do\":\"wait\",\"until\":\"seconds\",\"value\":60"_s
                : u"\"do\":\"mop\""_s;
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial(loadSteps(step(action(body))), project, simulation);
        if (stepKind == u"done")
            QVERIFY(tutorial.finishStep());
        QCOMPARE(tutorial.check({ .kind = static_cast<UserKind>(kind) }).reason, Reason::Locked);
    }

    void speedIsTheTutorialsClock()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial(loadSteps(step(action(u"\"do\":\"mop\""_s))), project, simulation);
        QCOMPARE(tutorial.check({ .kind = UserKind::Speed }).reason, Reason::Clock);
    }

    void saveOnlyOnEndingSteps()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        const QString mop = action(u"\"do\":\"mop\""_s);
        const QString head = u"\"title\": \"T\", \"text\": \"X\","_s;
        Tutorial tutorial(loadSteps(step(mop, u"a"_s, head, false) + u","_s + step(mop, u"b"_s)),
                          project, simulation);
        QCOMPARE(tutorial.check({ .kind = UserKind::Save }).reason, Reason::Locked);
        QVERIFY(tutorial.goTo(1));
        QCOMPARE(tutorial.check({ .kind = UserKind::Save }).reason, Reason::None);
    }

    void otherKindsAreNotNow_data()
    {
        QTest::addColumn<int>("kind");
        for (const auto &[name, kind] : { std::pair{ "movePart", UserKind::MovePart },
                                          std::pair{ "flipPart", UserKind::FlipPart },
                                          std::pair{ "editPart", UserKind::EditPart },
                                          std::pair{ "moveFixture", UserKind::MoveFixture },
                                          std::pair{ "deleteFixture", UserKind::DeleteFixture },
                                          std::pair{ "deletePipe", UserKind::DeletePipe },
                                          std::pair{ "editPipe", UserKind::EditPipe },
                                          std::pair{ "cleanStrainer", UserKind::CleanStrainer } })
            QTest::newRow(name) << static_cast<int>(kind);
    }

    void otherKindsAreNotNow()
    {
        QFETCH(int, kind);
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial(loadSteps(step(action(u"\"do\":\"mop\""_s))), project, simulation);
        QCOMPARE(tutorial.check({ .kind = static_cast<UserKind>(kind) }).reason, Reason::NotNow);
    }

    void aDoneStepAllowsNothing()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial(loadSteps(step(action(u"\"do\":\"mop\""_s))), project, simulation);
        QVERIFY(tutorial.finishStep());
        QCOMPARE(tutorial.check({ .kind = UserKind::Mop }).reason, Reason::NotNow);
    }

    void aDifferentKindIsNotNow()
    {
        Project project(embeddedCatalog());
        Simulation simulation(project);
        Tutorial tutorial(loadSteps(step(action(u"\"do\":\"mop\""_s))), project, simulation);
        QCOMPARE(tutorial.check({ .kind = UserKind::Stroke }).reason, Reason::NotNow);
    }

    void eachKindMatchesItsTarget_data()
    {
        QTest::addColumn<QString>("item");
        QTest::addColumn<UserMaker>("right");
        QTest::addColumn<UserMaker>("wrong"); // empty: nothing to get wrong
        const auto row
                = [](const char *name, const QString &item, UserMaker right, UserMaker wrong = {}) {
                      QTest::newRow(name) << item << right << wrong;
                  };
        row(
                "placeOnLine", u"\"do\":\"place\",\"part\":\"tee\",\"after\":\"cold:reducer\""_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"tee"_s,
                                       .spot = { .line = Line::Cold, .index = 3 } };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"tee"_s,
                                       .spot = { .line = Line::Cold, .index = 4 } };
                });
        row(
                "placeWrongPart", u"\"do\":\"place\",\"part\":\"tee\",\"after\":\"cold:reducer\""_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"tee"_s,
                                       .spot = { .line = Line::Cold, .index = 3 } };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"reducer"_s,
                                       .spot = { .line = Line::Cold, .index = 3 } };
                });
        row(
                "placeOnManifold",
                u"\"do\":\"place\",\"part\":\"manifold-3\",\"after\":\"cold:manifold-3#1\""_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"manifold-3"_s,
                                       .spot = { .line = Line::Cold, .index = 1 } };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"manifold-3"_s,
                                       .spot = { .line = Line::Cold, .index = 2 } };
                });
        row(
                "placeSide", u"\"do\":\"place\",\"part\":\"gauge-10\",\"host\":\"cold:tee\""_s,
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"gauge-10"_s,
                                       .spot = { .line = Line::Hot, .index = 7, .host = u.tee } };
                },
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"gauge-10"_s,
                                       .spot = { .host = u.reducer } };
                });
        row(
                "placeManifoldEnd",
                u"\"do\":\"place\",\"part\":\"manifold-cap\",\"line\":\"cold\""_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"manifold-cap"_s,
                                       .spot = { .line = Line::Cold } };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"manifold-cap"_s,
                                       .spot = { .line = Line::Hot } };
                });
        row(
                "placeSensor", u"\"do\":\"place\",\"part\":\"floor-sensor\",\"x\":450"_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart,
                                       .type = u"floor-sensor"_s,
                                       .spot = { .x = 100 } };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlacePart, .type = u"leak-controller"_s };
                });
        row(
                "placeFixture", u"\"do\":\"fixture\",\"part\":\"kitchen-mixer\",\"x\":-250"_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlaceFixture,
                                       .type = u"kitchen-mixer"_s,
                                       .spot = { .x = -250 + TutorialFixtureMargin } };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PlaceFixture,
                                       .type = u"kitchen-mixer"_s,
                                       .spot = { .x = -250 + TutorialFixtureMargin + 1 } };
                });
        row(
                "remove", u"\"do\":\"remove\",\"target\":\"cold:reducer\""_s,
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::DeletePart, .id = u.reducer };
                },
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::DeletePart, .id = u.tee };
                });
        row(
                "pipe",
                u"\"do\":\"pipe\",\"from\":\"cold:manifold-3#1.outlet-1\","_s
                        + u"\"to\":\"fixture:kitchen-mixer.cold\",\"system\":\"ppr-20\""_s,
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::AddPipe,
                                       .type = u"ppr-20"_s,
                                       .outlet = { u.section, u"outlet-1"_s },
                                       .inlet = { u.mixer, u"cold"_s } };
                },
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::AddPipe,
                                       .type = u"ppr-20"_s,
                                       .outlet = { u.section, u"outlet-2"_s },
                                       .inlet = { u.mixer, u"cold"_s } };
                });
        row(
                "joint",
                u"\"do\":\"joint\",\"from\":\"cold:ball-valve\",\"to\":\"cold:tee\","_s
                        + u"\"way\":\"union\""_s,
                [](const FilterUnit &u) {
                    for (const Joint &j : u.project.joints()) {
                        if (j.a == u.ballValve && j.b == u.tee)
                            return UserAction{ .kind = UserKind::EditJoint, .joint = j.key };
                    }
                    return UserAction{};
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::EditJoint, .joint = u"nowhere"_s };
                });
        row(
                "valve",
                u"\"do\":\"valve\",\"target\":\"cold:manifold-3\",\"outlet\":1,\"on\":true"_s,
                [](const FilterUnit &u) {
                    return UserAction{
                        .kind = UserKind::SetValve, .id = u.section, .valveOutlet = 1, .on = true
                    };
                },
                [](const FilterUnit &u) {
                    return UserAction{
                        .kind = UserKind::SetValve, .id = u.section, .valveOutlet = 1, .on = false
                    };
                });
        row(
                "valveOutlet",
                u"\"do\":\"valve\",\"target\":\"cold:manifold-3\",\"outlet\":1,\"on\":true"_s,
                [](const FilterUnit &u) {
                    return UserAction{
                        .kind = UserKind::SetValve, .id = u.section, .valveOutlet = 1, .on = true
                    };
                },
                [](const FilterUnit &u) {
                    return UserAction{
                        .kind = UserKind::SetValve, .id = u.section, .valveOutlet = 2, .on = true
                    };
                });
        row(
                "switch", u"\"do\":\"switch\",\"target\":\"fixture:kitchen-mixer\",\"on\":true"_s,
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::SwitchFixture, .id = u.mixer, .on = true };
                },
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::SwitchFixture,
                                       .id = u.mixer,
                                       .on = false };
                });
        row(
                "fault",
                u"\"do\":\"fault\",\"target\":\"fixture:kitchen-mixer\",\"fault\":\"burstHose\""_s,
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::SetFault,
                                       .id = u.mixer,
                                       .fault = FixtureFault::BurstHose };
                },
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::SetFault,
                                       .id = u.mixer,
                                       .fault = FixtureFault::None };
                });
        row("mop", u"\"do\":\"mop\""_s, [](const FilterUnit &) {
            return UserAction{ .kind = UserKind::Mop, .id = u"anything"_s };
        });
        row(
                "reset", u"\"do\":\"reset\""_s,
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::ResetController, .id = u.controller };
                },
                [](const FilterUnit &u) {
                    return UserAction{ .kind = UserKind::ResetController, .id = u.tee };
                });
        row(
                "nightPressure", u"\"do\":\"nightPressure\",\"on\":true"_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::NightPressure, .on = true };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::NightPressure, .on = false };
                });
        row(
                "pressureDrop", u"\"do\":\"pressureDrop\",\"on\":false"_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PressureDrop, .on = false };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PressureDrop, .on = true };
                });
        row(
                "testMode", u"\"do\":\"testMode\",\"on\":true"_s,
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PressureTest, .on = true };
                },
                [](const FilterUnit &) {
                    return UserAction{ .kind = UserKind::PressureTest, .on = false };
                });
        row("plug", u"\"do\":\"plug\""_s,
            [](const FilterUnit &) { return UserAction{ .kind = UserKind::PlugOutlets }; });
        row("detachPump", u"\"do\":\"detachPump\""_s,
            [](const FilterUnit &) { return UserAction{ .kind = UserKind::DetachPump }; });
        row("stroke", u"\"do\":\"stroke\",\"value\":9"_s,
            [](const FilterUnit &) { return UserAction{ .kind = UserKind::Stroke }; });
        row("release", u"\"do\":\"release\",\"value\":6"_s,
            [](const FilterUnit &) { return UserAction{ .kind = UserKind::Release }; });
    }

    void eachKindMatchesItsTarget()
    {
        QFETCH(QString, item);
        QFETCH(UserMaker, right);
        QFETCH(UserMaker, wrong);
        FilterUnit unit;
        Tutorial tutorial(loadSteps(step(action(item))), unit.project, unit.simulation);
        QVERIFY(tutorial.nextAction());
        QCOMPARE(tutorial.check(right(unit)).reason, Reason::None);
        if (wrong)
            QCOMPARE(tutorial.check(wrong(unit)).reason, Reason::WrongPlace);
    }

    void pipeChecksItsSystem()
    {
        FilterUnit unit;
        const QString pipe = u"\"do\":\"pipe\",\"from\":\"cold:manifold-3#1.outlet-1\","_s
                + u"\"to\":\"fixture:kitchen-mixer.cold\",\"system\":\"ppr-20\""_s;
        Tutorial tutorial(loadSteps(step(action(pipe))), unit.project, unit.simulation);
        UserAction drawn{ .kind = UserKind::AddPipe,
                          .type = u"mp-16"_s,
                          .outlet = { unit.section, u"outlet-1"_s },
                          .inlet = { unit.mixer, u"cold"_s } };
        const Refusal refusal = tutorial.check(drawn);
        QCOMPARE(refusal.reason, Reason::WrongSystem);
        QCOMPARE(refusal.system, u"ppr-20"_s);
        drawn.type = u"ppr-20"_s;
        QCOMPARE(tutorial.check(drawn).reason, Reason::None);
    }

    void attachPumpIsAskedTwice()
    {
        FilterUnit unit;
        Tutorial tutorial(
                loadSteps(step(action(u"\"do\":\"attachPump\",\"target\":\"cold:tee.side\""_s))),
                unit.project, unit.simulation);
        QCOMPARE(tutorial.check({ .kind = UserKind::AttachPump }).reason, Reason::None);
        QCOMPARE(tutorial.check({ .kind = UserKind::AttachPump, .outlet = { unit.tee, u"side"_s } })
                         .reason,
                 Reason::None);
        QCOMPARE(tutorial.check({ .kind = UserKind::AttachPump,
                                  .outlet = { unit.reducer, u"side"_s } })
                         .reason,
                 Reason::WrongPlace);
    }

    void waitingRefusesEverything()
    {
        FilterUnit unit;
        const QString wait = u"\"do\":\"wait\",\"until\":\"seconds\",\"value\":60"_s;
        Tutorial tutorial(loadSteps(step(action(wait))), unit.project, unit.simulation);
        QVERIFY(tutorial.isWaiting());
        QCOMPARE(tutorial.check({ .kind = UserKind::Stroke }).reason, Reason::Waiting);
        QCOMPARE(tutorial.check({ .kind = UserKind::SetValve, .id = unit.section, .on = true })
                         .reason,
                 Reason::Waiting);
    }

    void wrongChoiceOnTheRightJointKeepsThePageOpen()
    {
        FilterUnit unit;
        const QString joint = u"\"do\":\"joint\",\"from\":\"cold:reducer\",\"to\":\"cold:tee\","_s
                + u"\"way\":\"union\",\"nutSealing\":\"gasket\""_s;
        Tutorial tutorial(loadSteps(step(action(joint))), unit.project, unit.simulation);
        const QString key = tutorial.jointKey(u"cold:reducer"_s, u"cold:tee"_s);
        QVERIFY(!key.isEmpty());
        const QString flax = u"flax-paste"_s, gasket = u"gasket"_s;
        // The gate sees only the key: a wrong sealing on this joint passes it ...
        QVERIFY(unit.project.setJointChoice(key, { FittingWay::Union, { flax, flax, flax } }));
        QCOMPARE(tutorial.check({ .kind = UserKind::EditJoint, .joint = key }).reason,
                 Reason::None);
        // ... and the item stays unticked until the choice is the scripted one.
        QVERIFY(!tutorial.isStepDone());
        QVERIFY(unit.project.setJointChoice(key, { FittingWay::Union, { flax, gasket, flax } }));
        QVERIFY(tutorial.isStepDone());
    }

    void embeddedScriptLoads()
    {
        QFile file(u":/tutorial/apartment.json"_s);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const TutorialLoad load = loadTutorial(file.readAll(), embeddedCatalog());
        QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
        QStringList ids;
        for (const TutorialStep &s : load.steps)
            ids << s.id;
        const QStringList mainPath = {
            u"cabinet"_s,        u"cold-ball-valve"_s, u"cold-motorized-valve"_s,
            u"cold-strainer"_s,  u"cold-meter"_s,      u"cold-check-valve"_s,
            u"cold-gauge-tee"_s, u"cold-reducer"_s,    u"cold-arrestor-tee"_s,
            u"cold-manifold"_s,  u"joints"_s,          u"hot-line"_s,
            u"kitchen-mixer"_s,  u"test-mode"_s,       u"test-pump"_s,
            u"test-spacer"_s,    u"test-plugs"_s,      u"test-outlets"_s,
            u"test-failed"_s,    u"test-fix"_s,        u"test-put-back"_s,
            u"water-on"_s,       u"water-running"_s,   u"stop"_s,
        };
        QCOMPARE(ids.mid(0, mainPath.size()), mainPath);
        QCOMPARE(pageOf(u"stop"_s), 23);
        QVERIFY(embeddedTutorial().at(pageOf(u"stop"_s)).ending);
    }

    void everyTextIsRegistered()
    {
        const QStringList registered = tutorialTranslationSources();
        for (const TutorialStep &s : embeddedTutorial()) {
            for (const QString &text : { s.title, s.text, s.result }) {
                if (!text.isEmpty())
                    QVERIFY2(registered.contains(text), qPrintable(text));
            }
        }
    }

    void everyPageReplays()
    {
        QVERIFY2(pageOf(u"stop"_s) > 0, "the script has no main path");
        Run run;
        for (int n = 0; n < embeddedTutorial().size(); ++n) {
            QVERIFY2(run.tutorial.goTo(n), qPrintable(embeddedTutorial().at(n).id));
            QCOMPARE(run.tutorial.step(), n);
        }
    }

    void mainPathBuildsTheUnit()
    {
        const int stop = pageOf(u"stop"_s);
        QVERIFY(stop > 0);
        Run run;
        Tutorial &t = run.tutorial;
        QVERIFY(t.goTo(0));
        for (;;) {
            const QString id = t.steps().at(t.step()).id;
            const QSet<QString> atStart = unresolved(t);
            QVERIFY2(t.finishStep(), qPrintable(id));
            // A reference names something when its page starts (a part to remove) or ends.
            const QSet<QString> never = atStart & unresolved(t);
            QVERIFY2(never.isEmpty(),
                     qPrintable(id + u": "_s + QStringList(never.values()).join(u", "_s)));
            if (t.step() == stop)
                break;
            QVERIFY2(t.goTo(t.step() + 1), qPrintable(id));
        }
        checkTutorialUnit(t, run.project, run.simulation);
    }

    void plantedJointLeaksNothingBeforeTheTest()
    {
        const int failed = pageOf(u"test-failed"_s);
        QVERIFY(failed > 0);
        Run run;
        for (int n = 0; n < failed; ++n) {
            const QString id = embeddedTutorial().at(n).id;
            QVERIFY2(run.tutorial.goTo(n), qPrintable(id));
            QVERIFY2(run.tutorial.finishStep(), qPrintable(id));
            QVERIFY2(run.simulation.leaks().isEmpty(), qPrintable(id));
            QVERIFY2(run.simulation.puddles().isEmpty(), qPrintable(id));
        }
        QVERIFY(run.tutorial.goTo(failed));
        QVERIFY(run.simulation.leaks().isEmpty());
        QVERIFY(run.simulation.puddles().isEmpty());
    }

    void failedTestNamesThePlantedJoint()
    {
        const int page = pageOf(u"test-failed"_s);
        QVERIFY(page >= 0);
        Run run;
        Tutorial &t = run.tutorial;
        QVERIFY(t.goTo(page));
        QVERIFY(t.finishStep());
        QCOMPARE(run.simulation.testStage(), TestStage::Done);
        const TestResult result = run.simulation.testResult();
        QVERIFY(!result.passed());
        QCOMPARE(result.line, Line::Hot);
        const QString planted = t.jointKey(u"hot:reducer"_s, u"hot:tee#2"_s);
        QVERIFY(!planted.isEmpty());
        QCOMPARE(result.leaks.size(), 1);
        QCOMPARE(result.leaks.first().kind, LeakKind::Joint);
        QCOMPARE(result.leaks.first().id, planted);
        QVERIFY(!run.simulation.puddles().isEmpty());
    }

    void passedTestPasses()
    {
        const int page = pageOf(u"test-fix"_s);
        QVERIFY(page >= 0);
        Run run;
        Tutorial &t = run.tutorial;
        QVERIFY(t.goTo(page));
        QVERIFY(t.finishStep());
        const TestResult result = run.simulation.testResult();
        QVERIFY(result.passed());
        const auto highest = [&](const QString &above) {
            for (const TestSection &section : result.sections) {
                if (section.above == t.objectId(above))
                    return section.highest;
            }
            return -1.0;
        };
        QVERIFY2(near(highest(u"hot:check-valve"_s), 9.0),
                 qPrintable(QString::number(highest(u"hot:check-valve"_s))));
        QVERIFY2(near(highest(u"hot:reducer"_s), 3.0),
                 qPrintable(QString::number(highest(u"hot:reducer"_s))));
        const QStringList untested
                = { t.objectId(u"hot:ball-valve"_s), t.objectId(u"hot:motorized-valve"_s),
                    t.objectId(u"hot:y-strainer"_s), t.objectId(u"hot:meter-spacer"_s) };
        QCOMPARE(result.untestedParts, untested);
        QVERIFY(result.untestedPipes.isEmpty());
    }

    void waterOnGaugesRead4And3()
    {
        const int page = pageOf(u"water-on"_s);
        QVERIFY(page >= 0);
        Run run;
        Tutorial &t = run.tutorial;
        QVERIFY(t.goTo(page));
        QVERIFY(t.finishStep());
        const QList<std::pair<QString, double>> gauges = { { u"cold:tee#1/side"_s, 4.0 },
                                                           { u"hot:tee#1/side"_s, 4.0 },
                                                           { u"cold:reducer/side"_s, 3.0 },
                                                           { u"hot:reducer/side"_s, 3.0 } };
        for (const auto &[gauge, bar] : gauges) {
            const double reading = run.simulation.gaugeReading(t.objectId(gauge));
            QVERIFY2(near(reading, bar), qPrintable(gauge + u": "_s + QString::number(reading)));
        }
    }

    void waterRunsAndTheMetersCount()
    {
        const int page = pageOf(u"water-running"_s);
        QVERIFY(page >= 0);
        Run run;
        Tutorial &t = run.tutorial;
        Simulation &s = run.simulation;
        QVERIFY(t.goTo(page));
        const QString kitchen = t.objectId(u"fixture:kitchen-mixer"_s);
        QVERIFY(s.setOpen(t.objectId(u"cold:manifold-3#1"_s), 1, true));
        QVERIFY(s.setOn(kitchen, true));
        QVERIFY(t.isWaiting());
        QVERIFY(t.runWait(60));
        QVERIFY(!t.isWaiting());
        QVERIFY(s.meterLitres(t.objectId(u"cold:meter"_s)) > 0);
        QVERIFY(s.meterLitres(t.objectId(u"hot:meter"_s)) > 0);
        const double alone = s.fixtureFlow(kitchen);
        QVERIFY(s.setOn(t.objectId(u"fixture:washbasin-mixer"_s), true));
        QVERIFY(s.setOn(t.objectId(u"fixture:bath-mixer"_s), true));
        QVERIFY2(s.fixtureFlow(kitchen) < alone,
                 qPrintable(u"%1 then %2"_s.arg(alone).arg(s.fixtureFlow(kitchen))));
    }
};

QTEST_GUILESS_MAIN(TestTutorial)
#include "tst_tutorial.moc"
