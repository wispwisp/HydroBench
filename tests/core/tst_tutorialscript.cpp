// SPDX-License-Identifier: GPL-3.0-or-later
// The embedded script, resources/tutorial/apartment.json, run on the real model. Its replays run
// the pressure test's simulated hours, so it is slower than tst_tutorial and labelled "script".
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "core/tutorialstrings.h"

#include <QFile>
#include <QSet>
#include <QTest>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

using Kind = TutorialAction::Kind;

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

// The references of the page's items that name nothing on the board now.
QSet<QString> unresolved(const Tutorial &t, int page)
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
    for (const TutorialAction &a : t.steps().at(page).actions) {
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
            if (!joint)
                QFAIL(qPrintable(u"no joint "_s + prefix + from + u'|' + to));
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
    if (!planted)
        QFAIL("no planted joint");
    QStringList nuts;
    for (const Seal &seal : planted->seals) {
        if (seal.kind == SealKind::Nut)
            nuts << seal.sealing;
    }
    QCOMPARE(nuts, QStringList{ u"gasket"_s });
    QVERIFY(!simulation.isTestMode());
    QVERIFY(!simulation.pump());
}

// What an optional page must leave as it found it, by type and board order, since a part taken out
// and put back gets a new id: the parts with their valves, the joints' ways, the fixtures and the
// events. The leak controller and its sensor are left out: burst-hose places them for good.
QStringList snapshot(const Project &project, const Simulation &simulation)
{
    const auto typeOf = [&](const QString &id) {
        const PlacedPart *part = project.part(id);
        return part ? part->type : id; // a riser is no part
    };
    const auto valve = [&](const QString &id, int outlet) {
        return simulation.isOpen(id, outlet) ? u" open"_s : u" shut"_s;
    };
    QStringList state;
    for (const QString &id : project.partIds()) {
        const QString type = typeOf(id);
        const Mount mount = project.catalog().part(type)->mount;
        if (mount == Mount::Board || mount == Mount::Floor)
            continue;
        QString entry = type;
        if (simulation.hasValve(id))
            entry += valve(id, 0);
        for (int outlet = 1; simulation.hasValve(id, outlet); ++outlet)
            entry += valve(id, outlet);
        state << entry;
    }
    for (const Joint &joint : project.joints())
        state << u"%1|%2 way %3"_s.arg(typeOf(joint.a), typeOf(joint.b)).arg(int(joint.way));
    for (const PlacedFixture &fixture : project.fixtures())
        state << u"%1 %2 fault %3"_s
                         .arg(fixture.type, simulation.isOn(fixture.id) ? u"on"_s : u"off"_s)
                         .arg(int(simulation.fault(fixture.id)));
    state << u"night %1 drop %2 test %3"_s.arg(int(simulation.isNightPressure()))
                     .arg(int(simulation.isPressureDrop()))
                     .arg(int(simulation.isTestMode()));
    return state;
}

// The cold line's peak in the latest knock; 0 if it didn't knock.
double coldPeak(const Simulation &simulation)
{
    for (const LineKnock &hit : simulation.lastKnock().lines) {
        if (hit.line == Line::Cold)
            return hit.peak;
    }
    return 0;
}

// Lets the tutorial do the rest of the page from the script, which replay chains on, and checks
// that it leaves the unit as the page found it.
void finishAsItBegan(Run &run, const QStringList &before)
{
    QVERIFY(run.tutorial.finishStep());
    QVERIFY(run.tutorial.isStepDone());
    QCOMPARE(snapshot(run.project, run.simulation), before);
}

} // namespace

class TestTutorialScript : public QObject
{
    Q_OBJECT

private slots:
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
            u"water-on"_s,       u"water-running"_s,   u"parts-list"_s,
            u"stop"_s,
        };
        QCOMPARE(ids.mid(0, mainPath.size()), mainPath);
        QCOMPARE(pageOf(u"stop"_s), 24);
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
        const QList<TutorialStep> &steps = embeddedTutorial();
        Run run;
        Tutorial &t = run.tutorial;
        // A reference must name something when its page starts (a part to remove) or once the
        // page is done, as the next page's replay has done it in full.
        QSet<QString> atStart;
        QStringList never;
        const auto atEnd = [&](int page) {
            for (const QString &ref : atStart &unresolved(t, page))
                never << steps.at(page).id + u": "_s + ref;
        };
        for (int n = 0; n < steps.size(); ++n) {
            QVERIFY2(t.goTo(n), qPrintable(steps.at(n).id));
            QCOMPARE(t.step(), n);
            if (n > 0)
                atEnd(n - 1);
            atStart = unresolved(t, n);
        }
        QVERIFY(t.finishStep());
        atEnd(int(steps.size()) - 1);
        QVERIFY2(never.isEmpty(), qPrintable(never.join(u", "_s)));
    }

    void mainPathBuildsTheUnit()
    {
        const int stop = pageOf(u"stop"_s);
        QVERIFY(stop > 0);
        Run run;
        QVERIFY(run.tutorial.goTo(stop));
        checkTutorialUnit(run.tutorial, run.project, run.simulation);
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

    // Each optional page below is one replay: the learner's items up to its readings, then the
    // rest of the page from the script.
    void nightPressureReducerHolds()
    {
        const int page = pageOf(u"night-pressure"_s);
        QVERIFY(page > 0);
        Run run;
        Tutorial &t = run.tutorial;
        Simulation &s = run.simulation;
        QVERIFY(t.goTo(page));
        const QStringList before = snapshot(run.project, s);
        QVERIFY(s.setNightPressure(true));
        const double riser = s.gaugeReading(t.objectId(u"cold:tee#1/side"_s));
        const double flat = s.gaugeReading(t.objectId(u"cold:reducer/side"_s));
        QVERIFY2(near(riser, 7.5), qPrintable(QString::number(riser)));
        QVERIFY2(near(flat, 3.0), qPrintable(QString::number(flat)));
        finishAsItBegan(run, before);
    }

    void hammerWithoutTheArrestorKnocksHarder()
    {
        const int hammer = pageOf(u"water-hammer"_s);
        const int bare = pageOf(u"no-arrestor"_s);
        QVERIFY(hammer > 0 && bare > 0);
        Run run;
        Tutorial &t = run.tutorial;
        Simulation &s = run.simulation;
        Project &p = run.project;
        const auto machine = [&] { return t.objectId(u"fixture:washing-machine"_s); };

        QVERIFY(t.goTo(hammer));
        QStringList before = snapshot(p, s);
        QVERIFY(s.setOn(machine(), true));
        QVERIFY(s.setOn(machine(), false));
        const double p1 = coldPeak(s);
        QVERIFY(p1 > 0);
        finishAsItBegan(run, before);
        if (QTest::currentTestFailed())
            return;

        QVERIFY(t.goTo(bare));
        before = snapshot(p, s);
        const QString inlet = t.objectId(u"cold:ball-valve"_s);
        const PartType *plug = p.catalog().part(u"plug-1-2"_s);
        QVERIFY(plug);
        QVERIFY(s.setOpen(inlet, 0, false));
        QVERIFY(p.removePart(t.objectId(u"cold:tee#2/side"_s)));
        QVERIFY(!p.addPart(partFromType(*plug), { .host = t.objectId(u"cold:tee#2"_s) }).isEmpty());
        QVERIFY(s.setOpen(inlet, 0, true));
        QVERIFY(s.setOn(machine(), true));
        QVERIFY(s.setOn(machine(), false));
        const double p2 = coldPeak(s);
        QVERIFY2(p2 > p1, qPrintable(u"%1 then %2"_s.arg(p1).arg(p2)));
        for (const QString &id : p.partIds()) {
            QVERIFY2(s.damagePressure(id) == 0,
                     qPrintable(p.designation(id) + u": "_s
                                + QString::number(s.damagePressure(id))));
        }
        finishAsItBegan(run, before);
    }

    void burstHoseShutsTheController()
    {
        const int page = pageOf(u"burst-hose"_s);
        QVERIFY(page > 0);
        Run run;
        Tutorial &t = run.tutorial;
        Simulation &s = run.simulation;
        QVERIFY(t.goTo(page));
        const QStringList before = snapshot(run.project, s);
        const QString machine = t.objectId(u"fixture:washing-machine"_s);
        const QStringList motorized
                = { t.objectId(u"cold:motorized-valve"_s), t.objectId(u"hot:motorized-valve"_s) };
        QVERIFY(s.setFault(machine, FixtureFault::BurstHose));
        QVERIFY(t.isWaiting());
        QVERIFY(t.runWait(TutorialMaxWait));
        QVERIFY(!t.isWaiting());
        QCOMPARE(s.alarmState(), AlarmState::Shut);
        for (const QString &valve : motorized)
            QVERIFY(!s.isOpen(valve));
        finishAsItBegan(run, before);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(s.alarmState(), AlarmState::Watching);
        for (const QString &valve : motorized)
            QVERIFY(s.isOpen(valve));
        QVERIFY(s.puddles().isEmpty());
        QCOMPARE(s.fault(machine), FixtureFault::None);
    }

    void pressureDropCountsTheMeterDown()
    {
        const int page = pageOf(u"pressure-drop"_s);
        QVERIFY(page > 0);
        Run run;
        Tutorial &t = run.tutorial;
        Simulation &s = run.simulation;
        QVERIFY(t.goTo(page));
        const QStringList before = snapshot(run.project, s);
        const QString inlet = t.objectId(u"cold:ball-valve"_s);
        const QString meter = t.objectId(u"cold:meter"_s);
        QVERIFY(s.setOpen(inlet, 0, false));
        QVERIFY(run.project.removePart(t.objectId(u"cold:check-valve"_s)));
        QVERIFY(s.setOpen(inlet, 0, true));
        QVERIFY(s.setPressureDrop(true));
        QVERIFY(s.setOn(t.objectId(u"fixture:kitchen-mixer"_s), true));
        const double counted = s.meterLitres(meter);
        QVERIFY(t.isWaiting());
        QVERIFY(t.runWait(60));
        QVERIFY(!t.isWaiting());
        QVERIFY2(s.meterLitres(meter) < counted,
                 qPrintable(u"%1 then %2"_s.arg(counted).arg(s.meterLitres(meter))));
        finishAsItBegan(run, before);
    }

    void finishingEveryPageBuildsTheUnit()
    {
        const int end = pageOf(u"end"_s);
        QCOMPARE(end, int(embeddedTutorial().size()) - 1);
        Run run;
        QVERIFY(run.tutorial.goTo(end));
        checkTutorialUnit(run.tutorial, run.project, run.simulation);
        if (QTest::currentTestFailed())
            return;
        const PlacedPart *controller = run.project.controller();
        QVERIFY(controller);
        QCOMPARE(controller->type, u"leak-controller"_s);
        QCOMPARE(types(run.project.sensors()), QStringList{ u"floor-sensor"_s });
    }
};

QTEST_GUILESS_MAIN(TestTutorialScript)
#include "tst_tutorialscript.moc"
