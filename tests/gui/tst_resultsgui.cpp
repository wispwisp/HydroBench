// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/conditiontext.h"
#include "app/eventtext.h"
#include "app/language.h"
#include "app/objectlabel.h"
#include "app/readings.h"
#include "app/settings.h"
#include "core/catalog.h"
#include "core/leaks.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/simulationevent.h"
#include "testsettings.h"
#include "tutorialunit.h"

#include <QApplication>
#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;
using Kind = SimulationEvent::Kind;
using LabelKind = ObjectLabel::Kind;

namespace {
// The objects of the log cases: a part's id is its designation in small letters.
QHash<QString, ObjectLabel> caseLabels()
{
    QHash<QString, ObjectLabel> labels{
        { u"dishwasher"_s, { .kind = LabelKind::Fixture, .name = u"dishwasher"_s } },
        { u"machine"_s, { .kind = LabelKind::Fixture, .name = u"washing-machine"_s } },
        { u"cistern"_s, { .kind = LabelKind::Fixture, .name = u"toilet-cistern"_s } },
        { u"mixer"_s, { .kind = LabelKind::Fixture, .name = u"kitchen-mixer"_s, .number = 2 } },
        { u"cold-pipe"_s, { .kind = LabelKind::Pipe, .name = u"dishwasher"_s } },
        { u"hot-pipe"_s,
          { .kind = LabelKind::Pipe, .name = u"kitchen-mixer"_s, .number = 2, .line = Line::Hot } },
        { u"joint"_s, { .kind = LabelKind::Joint, .name = u"WM1"_s, .other = u"CV1"_s } },
        { u"riser-joint"_s,
          { .kind = LabelKind::Joint, .name = riserId(Line::Cold), .other = u"BV1"_s } },
        { riserId(Line::Cold), { .kind = LabelKind::Riser } },
        { riserId(Line::Hot), { .kind = LabelKind::Riser, .line = Line::Hot } },
    };
    for (const QString &name : { u"BV1"_s, u"CV2"_s, u"F1"_s, u"LC1"_s, u"LS1"_s, u"M1"_s, u"MV1"_s,
                                 u"MV2"_s, u"T3"_s, u"WA1"_s, u"WA2"_s })
        labels.insert(name.toLower(), { .kind = LabelKind::Part, .name = name });
    return labels;
}

struct LogCase
{
    const char *name;
    SimulationEvent event;
    QString english;
};

QList<LogCase> logCases()
{
    const Knock knock{ u"machine"_s,
                       { { .line = Line::Cold, .arrestor = u"wa1"_s, .felt = {}, .peak = 8.3 },
                         { .line = Line::Hot, .arrestor = {}, .felt = {}, .peak = 4 } } };
    const QString knocked = u"Washing machine shut off: water hammer, "_s
            + u"cold line up to 8.3 bar, WA1 softened it; hot line up to 4.0 bar"_s;
    const Break broke{ 10.4, 10 };
    return {
        { "valve opened", { .kind = Kind::ValveOpened, .object = u"bv1"_s }, u"BV1 opened"_s },
        { "outlet opened",
          { .kind = Kind::ValveOpened, .object = u"m1"_s, .outlet = 1 },
          u"M1 outlet 1 opened"_s },
        { "valve shut", { .kind = Kind::ValveShut, .object = u"bv1"_s }, u"BV1 shut"_s },
        { "outlet shut",
          { .kind = Kind::ValveShut, .object = u"m1"_s, .outlet = 2 },
          u"M1 outlet 2 shut"_s },
        { "switched on",
          { .kind = Kind::SwitchedOn, .object = u"dishwasher"_s },
          u"Dishwasher switched on"_s },
        { "switched off",
          { .kind = Kind::SwitchedOff, .object = u"mixer"_s },
          u"Kitchen mixer 2 switched off"_s },
        { "knocked off",
          { .kind = Kind::KnockedOff, .object = u"machine"_s, .knock = knock },
          knocked },
        { "flushed",
          { .kind = Kind::Flushed, .object = u"cistern"_s },
          u"Toilet cistern flushed"_s },
        { "tank full",
          { .kind = Kind::TankFull, .object = u"cistern"_s },
          u"Toilet cistern is full"_s },
        { "hose burst",
          { .kind = Kind::FaultSet, .object = u"machine"_s, .fault = FixtureFault::BurstHose },
          u"Washing machine: burst hose set"_s },
        { "drip set",
          { .kind = Kind::FaultSet, .object = u"machine"_s, .fault = FixtureFault::Drip },
          u"Washing machine: drip set"_s },
        { "fault removed",
          { .kind = Kind::FaultRemoved, .object = u"machine"_s },
          u"Washing machine: fault removed"_s },
        { "mopped", { .kind = Kind::Mopped }, u"Floor mopped"_s },
        { "controller reset",
          { .kind = Kind::ControllerReset, .object = u"lc1"_s, .objects = { u"mv1"_s, u"mv2"_s } },
          u"LC1 opened MV1, MV2"_s },
        { "reset without a valve",
          { .kind = Kind::ControllerReset, .object = u"lc1"_s },
          u"LC1: alarm over"_s },
        { "strainer cleaned",
          { .kind = Kind::StrainerCleaned, .object = u"f1"_s },
          u"F1 cleaned"_s },
        { "part replaced", { .kind = Kind::Replaced, .object = u"m1"_s }, u"M1 replaced"_s },
        { "pipe replaced",
          { .kind = Kind::Replaced, .object = u"cold-pipe"_s },
          u"Pipe to Dishwasher, cold replaced"_s },
        { "night on",
          { .kind = Kind::NightOn, .bar = 7.5, .hotBar = 7.5 },
          u"Night pressure: the risers are at 7.5 bar"_s },
        { "night on during a drop",
          { .kind = Kind::NightOn, .bar = 1.5, .hotBar = 7.5 },
          u"Night pressure: the cold riser is at 1.5 bar, the hot one at 7.5 bar"_s },
        { "night off",
          { .kind = Kind::NightOff, .bar = 4, .hotBar = 4 },
          u"Night pressure over: the risers are at 4.0 bar"_s },
        { "night off during a drop",
          { .kind = Kind::NightOff, .bar = 1.5, .hotBar = 4 },
          u"Night pressure over: the cold riser is at 1.5 bar, the hot one at 4.0 bar"_s },
        { "drop on",
          { .kind = Kind::DropOn, .bar = 1.5, .hotBar = 4 },
          u"Pressure drop: the cold riser is at 1.5 bar"_s },
        { "drop off",
          { .kind = Kind::DropOff, .bar = 7.5, .hotBar = 4 },
          u"Pressure drop over: the cold riser is at 7.5 bar"_s },
        { "test mode on", { .kind = Kind::TestModeOn }, u"Pressure test mode on"_s },
        { "test mode off", { .kind = Kind::TestModeOff }, u"Pressure test mode off"_s },
        { "outlets plugged", { .kind = Kind::OutletsPlugged }, u"Fixture outlets plugged"_s },
        { "pump on a side port",
          { .kind = Kind::PumpAttached, .object = u"t3"_s },
          u"Hand pump attached to T3"_s },
        { "pump on an outlet",
          { .kind = Kind::PumpAttached, .object = u"m1"_s, .outlet = 2 },
          u"Hand pump attached to M1 outlet 2"_s },
        { "pump taken off", { .kind = Kind::PumpDetached }, u"Hand pump taken off"_s },
        { "valves shut",
          { .kind = Kind::ValvesShut, .object = u"lc1"_s, .objects = { u"mv1"_s, u"mv2"_s } },
          u"LC1 has shut MV1, MV2"_s },
        { "pumping", { .kind = Kind::TestPumping }, u"Pumping started"_s },
        { "holding",
          { .kind = Kind::TestHolding, .bar = 9 },
          u"Stage 1: 9.0 bar reached, the hold begins"_s },
        { "lowering",
          { .kind = Kind::TestLowering, .bar = 6 },
          u"Stage 1 over: lower the pressure to 6.0 bar"_s },
        { "working",
          { .kind = Kind::TestWorking, .bar = 5.9 },
          u"Stage 2: 5.9 bar, the hold begins"_s },
        { "passed",
          { .kind = Kind::TestPassed, .line = Line::Hot },
          u"Pressure test on the hot line: passed"_s },
        { "failed", { .kind = Kind::TestFailed }, u"Pressure test on the cold line: failed"_s },
        { "dropped", { .kind = Kind::TestDropped }, u"Pressure test dropped"_s },
        { "joint sealed wrong",
          { .kind = Kind::LeakStarted,
            .object = u"joint"_s,
            .leak = LeakKind::Joint,
            .cause = { .sealing = SealingFault::GasketOnThread } },
          u"Joint WM1 – CV1 leaks: a gasket on a thread"_s },
        { "riser's joint sealed wrong",
          { .kind = Kind::LeakStarted,
            .object = u"riser-joint"_s,
            .leak = LeakKind::Joint,
            .cause = { .sealing = SealingFault::PtfeOnThreeQuarter } },
          u"Joint cold riser – BV1 leaks: PTFE tape alone on ¾″"_s },
        { "hose leaks",
          { .kind = Kind::LeakStarted,
            .object = u"machine"_s,
            .leak = LeakKind::Fault,
            .cause = { .fault = FixtureFault::BurstHose } },
          u"Washing machine: burst hose"_s },
        { "drips",
          { .kind = Kind::LeakStarted,
            .object = u"machine"_s,
            .leak = LeakKind::Fault,
            .cause = { .fault = FixtureFault::Drip } },
          u"Washing machine drips"_s },
        { "joint damaged",
          { .kind = Kind::LeakStarted,
            .object = u"joint"_s,
            .leak = LeakKind::JointDamage,
            .cause = { .broke = broke, .fitting = u"union"_s } },
          u"Joint WM1 – CV1 leaks: Union damaged at 10.4 bar, rated 10.0 bar"_s },
        { "cold pipe damaged",
          { .kind = Kind::LeakStarted,
            .object = u"cold-pipe"_s,
            .leak = LeakKind::PipeDamage,
            .cause = { .broke = broke } },
          u"Pipe to Dishwasher, cold leaks: damaged at 10.4 bar, rated 10.0 bar"_s },
        { "hot pipe damaged",
          { .kind = Kind::LeakStarted,
            .object = u"hot-pipe"_s,
            .leak = LeakKind::PipeDamage,
            .cause = { .broke = broke } },
          u"Pipe to Kitchen mixer 2, hot leaks: damaged at 10.4 bar, rated 10.0 bar"_s },
        { "part damaged",
          { .kind = Kind::LeakStarted,
            .object = u"m1"_s,
            .leak = LeakKind::Damage,
            .cause = { .broke = broke } },
          u"M1 leaks: damaged at 10.4 bar, rated 10.0 bar"_s },
        { "joint tight again",
          { .kind = Kind::LeakEnded, .object = u"joint"_s },
          u"Joint WM1 – CV1 no longer leaks"_s },
        { "part tight again",
          { .kind = Kind::LeakEnded, .object = u"m1"_s },
          u"M1 no longer leaks"_s },
        { "pours",
          { .kind = Kind::PourStarted, .object = u"bv1"_s, .flow = 62.14 },
          u"Water pours from BV1: 62.1 L/min"_s },
        { "outlet pours",
          { .kind = Kind::PourStarted, .object = u"m1"_s, .outlet = 2, .flow = 12 },
          u"Water pours from M1 outlet 2: 12.0 L/min"_s },
        { "outlet pours no longer",
          { .kind = Kind::PourEnded, .object = u"m1"_s, .outlet = 2 },
          u"Water no longer pours from M1 outlet 2"_s },
        { "broke",
          { .kind = Kind::Broke, .object = u"cv2"_s, .bar = 10.7, .limit = 10 },
          u"CV2 broke at 10.7 bar, rated 10.0"_s },
        { "mended",
          { .kind = Kind::Mended, .object = u"joint"_s },
          u"Joint WM1 – CV1 is whole again"_s },
        { "sensor wet", { .kind = Kind::SensorWet, .object = u"ls1"_s }, u"LS1 is wet"_s },
        { "sensor dry", { .kind = Kind::SensorDry, .object = u"ls1"_s }, u"LS1 is dry"_s },
        { "alarm", { .kind = Kind::AlarmRaised, .object = u"lc1"_s }, u"LC1: leak alarm"_s },
        { "cold backflow",
          { .kind = Kind::BackflowStarted, .object = riserId(Line::Cold) },
          u"Water flows back into the cold riser"_s },
        { "hot backflow",
          { .kind = Kind::BackflowStarted, .object = riserId(Line::Hot) },
          u"Water flows back into the hot riser"_s },
        { "cold backflow over",
          { .kind = Kind::BackflowEnded, .object = riserId(Line::Cold) },
          u"Water no longer flows back into the cold riser"_s },
        { "hot backflow over",
          { .kind = Kind::BackflowEnded, .object = riserId(Line::Hot) },
          u"Water no longer flows back into the hot riser"_s },
        { "clogged", { .kind = Kind::Clogged, .object = u"f1"_s }, u"F1 is clogged"_s },
        { "unclogged",
          { .kind = Kind::Unclogged, .object = u"f1"_s },
          u"F1 is no longer clogged"_s },
        { "weak",
          { .kind = Kind::WeakSupply, .object = u"dishwasher"_s, .bar = 1.8888, .limit = 1.96 },
          u"Dishwasher is weak: 1.89 bar, needs 1.96"_s },
        { "no water",
          { .kind = Kind::NoWater, .object = u"dishwasher"_s },
          u"Dishwasher has no water"_s },
        { "enough pressure again",
          { .kind = Kind::SupplyBack, .object = u"dishwasher"_s, .bar = 2.2111 },
          u"Dishwasher has enough pressure again: 2.21 bar"_s },
        { "part removed", { .kind = Kind::Removed, .object = u"m1"_s }, u"M1 removed"_s },
        { "pipe removed",
          { .kind = Kind::Removed, .object = u"hot-pipe"_s },
          u"Pipe to Kitchen mixer 2, hot removed"_s },
    };
}

// With the labels of namedObjects() only, as the log keeps them.
LogEntry entryOf(const SimulationEvent &event)
{
    const QHash<QString, ObjectLabel> all = caseLabels();
    LogEntry entry{ .event = event };
    for (const QString &object : namedObjects(event))
        entry.labels.insert(object, all.value(object));
    return entry;
}
} // namespace

class TestResultsGui : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void exactNumbers();
    void labelsOutliveTheirObjects();
    void labelsNumberFixtures();
    void namesAreTheProjects();
    void namedObjectsAreAllOnce();
    void logTexts_data();
    void logTexts();
    void everyKindHasACase();
    void logTextsTranslate_data();
    void logTextsTranslate();
    void aMissingLabelLeavesTheNameEmpty();
    void aUnitsOwnLines();
    void logTimes_data();
    void logTimes();
};

void TestResultsGui::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestResultsGui::init()
{
    clearSettings();
    installLanguage(Language::English);
}

void TestResultsGui::exactNumbers()
{
    QCOMPARE(exactNumber(1.8888), u"1.89"_s);
    QCOMPARE(exactNumber(2), u"2.00"_s);
    QCOMPARE(exactNumber(2.675), u"2.68"_s); // a little less in binary
    QCOMPARE(exactNumber(-2.675), u"-2.68"_s);
    QCOMPARE(exactNumber(-0.004), u"0.00"_s);
    QCOMPARE(exactNumber(1234.5), u"1234.50"_s);
    QCOMPARE(exactPressureText(1.8888), u"1.89 bar"_s);
    installLanguage(Language::Russian);
    QCOMPARE(exactNumber(1.8888), u"1,89"_s);
    QCOMPARE(exactPressureText(1.8888), u"1,89 бар"_s);
    installLanguage(Language::Kazakh);
    QCOMPARE(exactPressureText(1.8888), u"1,89 бар"_s);
}

void TestResultsGui::labelsOutliveTheirObjects()
{
    Project project(embeddedCatalog());
    project.replace(tutorialUnit());
    const Catalog &catalog = project.catalog();
    const QString section = partNamed(project, u"M1"_s);
    const QString joint = partNamed(project, u"F1"_s) + u'|' + partNamed(project, u"WM1"_s);
    const QString riserJoint = riserId(Line::Hot) + u'|' + partNamed(project, u"BV2"_s);
    const QString dishwasher = fixtureOf(project, u"dishwasher"_s);
    const QString mixer = fixtureOf(project, u"kitchen-mixer"_s);
    const QString coldPipe = project.pipeOn({ dishwasher, u"cold"_s })->id;
    const QString hotPipe = project.pipeOn({ mixer, u"hot"_s })->id;
    const QStringList objects{ section, joint,    riserJoint, dishwasher,
                               mixer,   coldPipe, hotPipe,    riserId(Line::Hot) };
    QList<ObjectLabel> labels;
    for (const QString &object : objects)
        labels << objectLabel(project, object);
    QCOMPARE(labels,
             (QList<ObjectLabel>{
                     { .kind = LabelKind::Part, .name = u"M1"_s },
                     { .kind = LabelKind::Joint, .name = u"F1"_s, .other = u"WM1"_s },
                     { .kind = LabelKind::Joint, .name = riserId(Line::Hot), .other = u"BV2"_s },
                     { .kind = LabelKind::Fixture, .name = u"dishwasher"_s },
                     { .kind = LabelKind::Fixture, .name = u"kitchen-mixer"_s },
                     { .kind = LabelKind::Pipe, .name = u"dishwasher"_s },
                     { .kind = LabelKind::Pipe, .name = u"kitchen-mixer"_s, .line = Line::Hot },
                     { .kind = LabelKind::Riser, .line = Line::Hot },
             }));

    project.replace(Project(embeddedCatalog()));
    for (const QString &object : { section, joint, dishwasher, coldPipe, pressureTestId(), u""_s })
        QCOMPARE(objectLabel(project, object), ObjectLabel());
    const auto names = [&] {
        QStringList texts;
        for (const ObjectLabel &label : std::as_const(labels))
            texts << ::objectName(catalog, label);
        return texts;
    };
    QCOMPARE(names(),
             (QStringList{ u"M1"_s, u"joint F1 – WM1"_s, u"joint hot riser – BV2"_s,
                           u"Dishwasher"_s, u"Kitchen mixer"_s, u"pipe to Dishwasher, cold"_s,
                           u"pipe to Kitchen mixer, hot"_s, u"hot riser"_s }));
    installLanguage(Language::Russian);
    QCOMPARE(names(),
             (QStringList{ u"M1"_s, u"соединение F1 – WM1"_s, u"соединение горячий стояк – BV2"_s,
                           u"Посудомоечная машина"_s, u"Смеситель для кухни"_s,
                           u"подводка к прибору «Посудомоечная машина», холодная"_s,
                           u"подводка к прибору «Смеситель для кухни», горячая"_s,
                           u"горячий стояк"_s }));
    QCOMPARE(::objectName(catalog, {}), QString());
}

void TestResultsGui::labelsNumberFixtures()
{
    Project project(embeddedCatalog());
    const QString right = project.addFixture({ .id = {}, .type = u"dishwasher"_s, .x = 900 });
    const QString left = project.addFixture({ .id = {}, .type = u"dishwasher"_s, .x = 600 });
    QCOMPARE(objectLabel(project, left).number, 1);
    QCOMPARE(objectLabel(project, right).number, 2);
    QCOMPARE(::objectName(project.catalog(), objectLabel(project, right)), u"Dishwasher 2"_s);
}

// The status bar and the lists name what is there with the same words.
void TestResultsGui::namesAreTheProjects()
{
    const Project &project = tutorialUnit();
    const Catalog &catalog = project.catalog();
    for (const QString &part : project.partIds())
        QCOMPARE(::objectName(catalog, objectLabel(project, part)), project.designation(part));
    for (const PlacedFixture &fixture : project.fixtures())
        QCOMPARE(::objectName(catalog, objectLabel(project, fixture.id)),
                 fixtureName(project, fixture.id));
    for (const Pipe &pipe : project.pipes())
        QCOMPARE(::objectName(catalog, objectLabel(project, pipe.id)),
                 ::objectName(project, pipe.id));
    for (const Joint &joint : project.joints())
        QCOMPARE(::objectName(catalog, objectLabel(project, joint.key)),
                 ::objectName(project, joint.key));
}

void TestResultsGui::namedObjectsAreAllOnce()
{
    QCOMPARE(namedObjects({ .kind = Kind::Mopped }), QStringList());
    QCOMPARE(namedObjects({ .kind = Kind::ValveOpened, .object = u"bv1"_s }),
             QStringList{ u"bv1"_s });
    QCOMPARE(namedObjects({ .kind = Kind::ValvesShut,
                            .object = u"lc1"_s,
                            .objects = { u"mv1"_s, u"mv2"_s } }),
             (QStringList{ u"lc1"_s, u"mv1"_s, u"mv2"_s }));
    // An arrestor on each line, then the same one for both, then none.
    const auto knocked = [](const QString &cold, const QString &hot) {
        return namedObjects(
                { .kind = Kind::KnockedOff,
                  .object = u"mixer"_s,
                  .knock = { u"mixer"_s,
                             { { .line = Line::Cold, .arrestor = cold, .felt = {}, .peak = 8 },
                               { .line = Line::Hot, .arrestor = hot, .felt = {}, .peak = 8 } } } });
    };
    QCOMPARE(knocked(u"wa1"_s, u"wa2"_s), (QStringList{ u"mixer"_s, u"wa1"_s, u"wa2"_s }));
    QCOMPARE(knocked(u"wa1"_s, u"wa1"_s), (QStringList{ u"mixer"_s, u"wa1"_s }));
    QCOMPARE(knocked({}, {}), QStringList{ u"mixer"_s });
}

void TestResultsGui::logTexts_data()
{
    QTest::addColumn<int>("index");
    const QList<LogCase> cases = logCases();
    for (int index = 0; index < cases.size(); ++index)
        QTest::newRow(cases[index].name) << index;
}

void TestResultsGui::logTexts()
{
    QFETCH(int, index);
    const LogCase tested = logCases().at(index);
    QCOMPARE(logText(embeddedCatalog(), entryOf(tested.event)), tested.english);
}

void TestResultsGui::everyKindHasACase()
{
    const QList<LogCase> cases = logCases();
    for (int kind = 0; kind <= int(Kind::Removed); ++kind) {
        QVERIFY2(std::ranges::any_of(
                         cases,
                         [&](const LogCase &tested) { return int(tested.event.kind) == kind; }),
                 qPrintable(QString::number(kind)));
    }
}

void TestResultsGui::logTextsTranslate_data()
{
    QTest::addColumn<Language>("language");
    QTest::newRow("ru") << Language::Russian;
    QTest::newRow("kk") << Language::Kazakh;
}

void TestResultsGui::logTextsTranslate()
{
    QFETCH(Language, language);
    installLanguage(language);
    // Only designations, in capitals, are in Latin letters.
    static const QRegularExpression latinWord(u"[a-z]"_s);
    static const QRegularExpression pointedNumber(u"[0-9]\\.[0-9]"_s);
    for (const LogCase &tested : logCases()) {
        const QString text = logText(embeddedCatalog(), entryOf(tested.event));
        QVERIFY2(!text.isEmpty(), tested.name);
        QVERIFY2(text != tested.english, qPrintable(text));
        QVERIFY2(!text.contains(u'%'), qPrintable(text));
        QVERIFY2(!text.contains(latinWord), qPrintable(text));
        QVERIFY2(!text.contains(pointedNumber), qPrintable(text));
        const QChar first = text.front();
        QVERIFY2(first == first.toUpper(), qPrintable(text));
    }
}

void TestResultsGui::aMissingLabelLeavesTheNameEmpty()
{
    const Catalog &catalog = embeddedCatalog();
    QCOMPARE(logText(catalog, { .event = { .kind = Kind::ValveOpened, .object = u"bv1"_s } }),
             u" opened"_s);
    for (const LogCase &tested : logCases()) {
        const QString text = logText(catalog, { .event = tested.event });
        QVERIFY2(!text.isEmpty(), tested.name);
        QVERIFY2(!text.contains(u'%'), qPrintable(text));
    }
}

// The lines of a unit's own events, each named at its moment.
void TestResultsGui::aUnitsOwnLines()
{
    Project project(embeddedCatalog());
    project.replace(tutorialUnit());
    Simulation simulation(project);
    openEverything(project, simulation);
    QStringList lines;
    connect(&simulation, &Simulation::logged, this, [&](const SimulationEvent &event) {
        LogEntry entry{ .event = event };
        for (const QString &object : namedObjects(event))
            entry.labels.insert(object, objectLabel(project, object));
        lines << logText(project.catalog(), entry);
    });
    for (const QString &type : { u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s })
        QVERIFY(simulation.setOn(fixtureOf(project, type), true));
    QCOMPARE(lines,
             (QStringList{ u"Bath and shower mixer switched on"_s, u"Washing machine switched on"_s,
                           u"Dishwasher switched on"_s,
                           u"Dishwasher is weak: 1.89 bar, needs 1.96"_s }));

    lines.clear();
    QVERIFY(simulation.setOn(fixtureOf(project, u"dishwasher"_s), false));
    QCOMPARE(lines, QStringList{ knockText(project, simulation.lastKnock()) });
    QVERIFY(lines.first().startsWith(u"Dishwasher shut off: water hammer, cold line up to "_s));

    // Broken, it leaks: the status bar's words.
    lines.clear();
    QVERIFY(project.setValue(partNamed(project, u"M1"_s), EngineeringValue::RatedPressure, 1.5));
    const QList<Condition> conditions = simulation.conditions();
    QCOMPARE(conditions.last().kind, Condition::Kind::Leak);
    const QString leak = conditionText(project, simulation, conditions.last());
    QVERIFY2(leak.startsWith(u"M1 leaks: damaged at "_s), qPrintable(leak));
    QVERIFY2(lines.contains(leak), qPrintable(lines.join(u'\n')));
}

void TestResultsGui::logTimes_data()
{
    QTest::addColumn<double>("seconds");
    QTest::addColumn<QString>("expected");
    QTest::newRow("start") << 0.0 << u"0:00:00"_s;
    QTest::newRow("within a second") << 59.4 << u"0:00:59"_s;
    QTest::newRow("a hair before the minute") << 59.9999999 << u"0:01:00"_s;
    QTest::newRow("minutes") << 302.0 << u"0:05:02"_s;
    QTest::newRow("ten hours") << 36061.0 << u"10:01:01"_s;
}

void TestResultsGui::logTimes()
{
    QFETCH(double, seconds);
    QFETCH(QString, expected);
    QCOMPARE(logTime(seconds), expected);
}

QTEST_MAIN(TestResultsGui)
#include "tst_resultsgui.moc"
