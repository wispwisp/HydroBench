// SPDX-License-Identifier: GPL-3.0-or-later
// The embedded script, resources/tutorial/apartment.json, run on the real model. Its replays run
// the pressure test's simulated hours, so it is slower than tst_tutorial and labelled "script".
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
};

QTEST_GUILESS_MAIN(TestTutorialScript)
#include "tst_tutorialscript.moc"
