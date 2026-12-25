// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/conditiontext.h"
#include "app/editorscene.h"
#include "app/eventlog.h"
#include "app/eventtext.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/objectlabel.h"
#include "app/readings.h"
#include "app/resultspanel.h"
#include "app/resultstable.h"
#include "app/resultstext.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "core/board.h"
#include "core/catalog.h"
#include "core/leaks.h"
#include "core/project.h"
#include "core/results.h"
#include "core/simulation.h"
#include "core/simulationevent.h"
#include "core/tutorial.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"
#include "tutorialhelpers.h"
#include "tutorialunit.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QList>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QToolBar>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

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
                                 u"MV2"_s, u"PRV1"_s, u"T3"_s, u"WA1"_s, u"WA2"_s })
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
        { "fouled",
          { .kind = Kind::Fouled, .object = u"prv1"_s },
          u"PRV1 no longer holds its setting: dirt from the riser got into it"_s },
        { "unfouled",
          { .kind = Kind::Unfouled, .object = u"prv1"_s },
          u"PRV1 holds its setting again"_s },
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

// The heights a widget is resized to, in order.
class Heights : public QObject
{
public:
    explicit Heights(QWidget *widget) { widget->installEventFilter(this); }
    QList<int> take() { return std::exchange(m_heights, {}); }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            m_heights << static_cast<QResizeEvent *>(event)->size().height();
        return QObject::eventFilter(watched, event);
    }

private:
    QList<int> m_heights;
};

// The paint events a widget gets.
class Paints : public QObject
{
public:
    explicit Paints(QWidget *widget) { widget->installEventFilter(this); }
    [[nodiscard]] int count() const { return m_paints; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint)
            ++m_paints;
        return QObject::eventFilter(watched, event);
    }

private:
    int m_paints = 0;
};
} // namespace

class TestResultsGui : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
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
    void tableCells();
    void aStoppedMixerShowsBothInlets();
    void smallFlowsReadZero();
    void stateTexts_data();
    void stateTexts();
    void fouledTexts();
    void numbersFollowTheLanguage();
    void tableShowsTheRows();
    void longStatesAreNotCutShort();
    void marksColourTheRow();
    void keepsRowAndScroll();
    void aVanishedCurrentRowLeavesNone();
    void aMovedRowKeepsItsHighlight_data();
    void aMovedRowKeepsItsHighlight();
    void hiddenTableStandsStill();
    void changesAreCoalesced();
    void aStepWithoutASolveLeavesIt();
    void marksReadOnBothThemes();
    void marksFollowTheTheme();
    void clicksNameTheObject();
    void screenshots();
    void linesArriveInOrder();
    void linesFollowDesignations();
    void clearedLogStillNamesWhatIsDeleted();
    void deletedFixtureIsRenamedByLanguage();
    void scrolledUpStaysPut();
    void followsTheEnd();
    void clearLeavesTheTime();
    void goneObjectsClickNothing();
    void liveObjectsClickTheirObject();
    void aNewProjectEmptiesTheLog();
    void replayingRecordsNothing();
    void panelHasTwoTabs();
    void panelFitsSevenRows();
    void logScreenshots();
    void panelFollowsTheSetting();
    void closesAndComesBack();
    void closedStaysClosed();
    void onlyViewResultsOpensIt();
    void cornersFollowThePanel();
    void opensHighEnough();
    void aRowSelectsItsObject();
    void aLineSelectsItsObject();
    void thePipeToolOwnsAClick();
    void otherIdsSelectNothing();
    void recordsWhileHidden();
    void newEmptiesTheLog();
    void aTutorialPageStartsEmpty();
    void statusBarSaysNoMore();
    void fitsASmallWindow();
    void scenario();

private:
    void threeOn();
    // "time text" of each line of the log, oldest first.
    [[nodiscard]] static QStringList linesOf(const EventLog &log);
    [[nodiscard]] static QTableWidget &logTable(const EventLog &log);
    [[nodiscard]] QStringList cellsOf(const QString &object) const;
    [[nodiscard]] QString pipeOf(const QString &type, const QString &port) const;
    // The row of the item whose object it is; -1 if there is none.
    [[nodiscard]] static int rowOf(const QTableWidget &table, const QString &object);
    [[nodiscard]] static QString textAt(const QTableWidget &table, const QString &object,
                                        int column);

    // The window, with the tutorial's unit and the clock paused, shown and active.
    void openWindow();
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return m_window->findChild<T *>(name);
    }
    void chooseFromMenu(const QString &menu, const QString &action); // a click on each
    void toggleDetails(); // Settings → Show engineering details
    void chooseResults(); // View → Results
    void chooseLanguage(Language language);
    void closeResults(); // the dock's close button
    void clickTab(int index);
    void clickAt(QPointF scenePos);
    void clickHandle(const QString &id, int outlet = 0); // a valve's or an outlet's handle
    void clickButton(const QString &fixture);            // a fixture's own button
    void clickRiserButton(const QString &action);        // on the Risers toolbar
    void chooseFault(const QString &fixture, const QString &action); // its menu's Fault ▸ item
    void chooseTheme(Theme::Mode mode);                              // Settings → Theme
    // Scrolls the table to the object's row and clicks it.
    void clickRow(QTableWidget &table, const QString &object);
    void clickLine(const QString &start);        // the first line of the log that starts with it
    [[nodiscard]] QStringList windowLog() const; // linesOf() the window's log
    [[nodiscard]] bool resultsShown() const;
    [[nodiscard]] int boardHeight() const; // the canvas viewport's
    // Every fixture's row in the window's table is whole in view.
    void checkFixturesShow();
    // No cell of the window's table is cut short, and every fixture's State is in view without
    // scrolling sideways.
    void checkTableFits();
    [[nodiscard]] QString shownText(const QString &label) const; // "" while it is hidden
    // Each item of the window's right-click menu (on the menu bar or a toolbar) leaves the panel
    // as it is: shown or not.
    void checkWindowMenu(bool shown);

    Project m_project{ embeddedCatalog() };
    Simulation m_simulation{ m_project };
    std::unique_ptr<MainWindow> m_window;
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
    Theme::apply(Theme::Mode::Dark);
    m_project.replace(tutorialUnit());
    m_simulation.reset();
}

void TestResultsGui::cleanup()
{
    m_window.reset();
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

void TestResultsGui::threeOn()
{
    openEverything(m_project, m_simulation);
    for (const QString &type : { u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s })
        QVERIFY(m_simulation.setOn(fixtureOf(m_project, type), true));
}

QStringList TestResultsGui::cellsOf(const QString &object) const
{
    for (const ResultRow &row : resultRows(m_project, m_simulation)) {
        if (row.object == object)
            return resultCells(m_project, row);
    }
    return { u"no such row"_s };
}

QString TestResultsGui::pipeOf(const QString &type, const QString &port) const
{
    return m_project.pipeOn({ fixtureOf(m_project, type), port })->id;
}

int TestResultsGui::rowOf(const QTableWidget &table, const QString &object)
{
    for (int row = 0; row < table.rowCount(); ++row) {
        if (table.item(row, 0) && table.item(row, 0)->data(Qt::UserRole).toString() == object)
            return row;
    }
    return -1;
}

QString TestResultsGui::textAt(const QTableWidget &table, const QString &object, int column)
{
    const int row = rowOf(table, object);
    return row < 0 || !table.item(row, column) ? u"no such row"_s : table.item(row, column)->text();
}

void TestResultsGui::tableCells()
{
    threeOn();
    QCOMPARE(cellsOf(fixtureOf(m_project, u"dishwasher"_s)),
             (QStringList{ u"Dishwasher"_s,
                           u"1.89 bar"_s,
                           {},
                           u"min 1.96"_s,
                           u"11.8 of 12 L/min"_s,
                           u"weak"_s }));
    QCOMPARE(cellsOf(partNamed(m_project, u"PRV1"_s)),
             (QStringList{ u"PRV1"_s, u"3.55 → 2.09"_s, u"1.46"_s, u"16"_s, u"21.3 L/min"_s, {} }));
    QCOMPARE(cellsOf(pipeOf(u"dishwasher"_s, u"cold"_s)).first(), u"to Dishwasher"_s);
    QCOMPARE(cellsOf(pipeOf(u"bath-mixer"_s, u"cold"_s)).first(),
             u"to Bath and shower mixer, cold"_s);
    QCOMPARE(cellsOf(pipeOf(u"bath-mixer"_s, u"hot"_s)).first(),
             u"to Bath and shower mixer, hot"_s);
    QCOMPARE(cellsOf(pipeOf(u"dishwasher"_s, u"cold"_s)).mid(1, 4),
             (QStringList{ u"2.01 → 1.89"_s, u"0.12"_s, u"20"_s, u"11.8 L/min"_s }));
    QCOMPARE(cellsOf(riserId(Line::Cold)).first(), u"Cold riser"_s);
    // A switched off fixture has no flow.
    QCOMPARE(cellsOf(fixtureOf(m_project, u"toilet-cistern"_s)).mid(3, 3),
             (QStringList{ u"min 1.96"_s, {}, u"off"_s }));
}

void TestResultsGui::aStoppedMixerShowsBothInlets()
{
    openEverything(m_project, m_simulation);
    QVERIFY(m_simulation.setOpen(partNamed(m_project, u"M1"_s), 3, false));
    // Nothing flows from the cold inlet to the hot one: a slash, not an arrow.
    QCOMPARE(cellsOf(fixtureOf(m_project, u"bath-mixer"_s)).at(1), u"0.00 / 3.00"_s);
}

void TestResultsGui::smallFlowsReadZero()
{
    ResultRow row;
    row.object = riserId(Line::Cold);
    row.flow = -0.04;
    QCOMPARE(resultCells(m_project, row).at(4), u"0.0 L/min"_s);
    row.flow = -1.26;
    QCOMPARE(resultCells(m_project, row).at(4), u"-1.3 L/min"_s);
    row.group = ResultRow::Group::Pipes;
    row.limit = 1.5;
    QCOMPARE(resultCells(m_project, row).at(3), u"1.5"_s);
}

void TestResultsGui::stateTexts_data()
{
    using StateKind = ResultState::Kind;
    QTest::addColumn<QList<ResultState>>("states");
    QTest::addColumn<QString>("text");
    const auto add = [](const char *name, const QList<ResultState> &states, const QString &text) {
        QTest::newRow(name) << states << text;
    };
    add("broken", { { StateKind::Broken, 3.0, 2.5 } }, u"broken at 3.0 bar, rated 2.5"_s);
    add("leaks", { { StateKind::Leaks, 0.1 } }, u"leaks 0.1 L/min"_s);
    add("tiny leak", { { StateKind::Leaks, 0.04 } }, u"leaks"_s);
    add("burst hose", { { StateKind::BurstHose, 31.67 } }, u"burst hose 31.7 L/min"_s);
    add("drips", { { StateKind::Drips, 0.3 } }, u"drips 0.3 L/min"_s);
    add("pours", { { StateKind::Pours, 62.1 } }, u"pours 62.1 L/min"_s);
    add("no water", { { StateKind::NoWater } }, u"no water"_s);
    add("weak", { { StateKind::Weak } }, u"weak"_s);
    add("flows back", { { StateKind::FlowsBack } }, u"flows back"_s);
    add("clogged", { { StateKind::Clogged }, { StateKind::MeshOpen, 0.4 } },
        u"clogged, mesh 40% open"_s);
    add("mesh", { { StateKind::MeshOpen, 0.9 } }, u"mesh 90% open"_s);
    add("open", { { StateKind::Open } }, u"open"_s);
    add("shut", { { StateKind::Shut } }, u"shut"_s);
    add("outlets", { { StateKind::OutletsOpen, 0, 0, { 1, 3 } } }, u"open: 1, 3"_s);
    add("on", { { StateKind::On } }, u"on"_s);
    add("off", { { StateKind::Off } }, u"off"_s);
    add("filling", { { StateKind::Filling } }, u"filling"_s);
    add("plugged", { { StateKind::Plugged } }, u"plugged"_s);
    add("night", { { StateKind::NightPressure } }, u"night pressure"_s);
    add("drop", { { StateKind::PressureDrop } }, u"pressure drop"_s);
    add("several", { { StateKind::Leaks, 2 }, { StateKind::Weak }, { StateKind::Open } },
        u"leaks 2.0 L/min, weak, open"_s);
    add("none", {}, QString());
}

void TestResultsGui::stateTexts()
{
    QFETCH(QList<ResultState>, states);
    QFETCH(QString, text);
    ResultRow row;
    row.object = fixtureOf(m_project, u"dishwasher"_s);
    row.states = states;
    QCOMPARE(resultCells(m_project, row).at(5), text);
}

// The status bar's, the log's and the table's words for a piston reducer that dirt got into.
void TestResultsGui::fouledTexts()
{
    Project project(embeddedCatalog());
    Simulation simulation(project);
    const QString prv = project.addPart(partFromType(*project.catalog().part(u"piston-reducer"_s)),
                                        { .line = Line::Cold });
    QCOMPARE(project.designation(prv), u"PRV1"_s);
    LogEntry entry{ .event = { .kind = Kind::Fouled, .object = prv } };
    entry.labels.insert(prv, { .kind = LabelKind::Part, .name = u"PRV1"_s });
    ResultRow row;
    row.object = prv;
    row.states = { { ResultState::Kind::Fouled } };
    const auto texts = [&] {
        LogEntry unfouled = entry;
        unfouled.event.kind = Kind::Unfouled;
        return QStringList{ conditionText(project, simulation, { Condition::Kind::Fouled, prv }),
                            logText(project.catalog(), entry), logText(project.catalog(), unfouled),
                            resultCells(project, row).at(5) };
    };
    const QStringList english = texts();
    QCOMPARE(english,
             (QStringList{ u"PRV1 no longer holds its setting: dirt from the riser got into it"_s,
                           u"PRV1 no longer holds its setting: dirt from the riser got into it"_s,
                           u"PRV1 holds its setting again"_s, u"no longer holds its setting"_s }));
    for (const Language language : { Language::Russian, Language::Kazakh }) {
        installLanguage(language);
        const QStringList translated = texts();
        for (qsizetype i = 0; i < translated.size(); ++i)
            QVERIFY2(translated[i] != english[i], qPrintable(translated[i]));
    }
}

void TestResultsGui::numbersFollowTheLanguage()
{
    threeOn();
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    const QString pipe = pipeOf(u"dishwasher"_s, u"cold"_s);
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 400);
    table.show();
    QTRY_COMPARE(textAt(table, dishwasher, 1), u"1.89 bar"_s);
    QCOMPARE(textAt(table, dishwasher, 5), u"weak"_s);
    QCOMPARE(table.horizontalHeaderItem(0)->text(), u"Object"_s);

    installLanguage(Language::Russian);
    QTRY_COMPARE(textAt(table, dishwasher, 1), u"1,89 бар"_s);
    QCOMPARE(textAt(table, dishwasher, 3), u"мин. 1,96"_s);
    QCOMPARE(textAt(table, dishwasher, 4), u"11,8 из 12 л/мин"_s);
    QCOMPARE(textAt(table, dishwasher, 5), u"слабый напор"_s);
    QCOMPARE(textAt(table, pipe, 0), u"к «Посудомоечная машина»"_s);
    QCOMPARE(table.horizontalHeaderItem(1)->text(), u"Давление"_s);
    QCOMPARE(table.item(0, 0)->text(), u"Сантехприборы"_s);

    installLanguage(Language::Kazakh);
    QTRY_COMPARE(textAt(table, dishwasher, 1), u"1,89 бар"_s);
    QVERIFY(textAt(table, dishwasher, 5) != u"weak"_s);
    QVERIFY(table.horizontalHeaderItem(1)->text() != u"Pressure"_s);
    QVERIFY(table.item(0, 0)->text() != u"Fixtures"_s);
}

void TestResultsGui::tableShowsTheRows()
{
    threeOn();
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 400);
    table.show();
    const QList<ResultRow> rows = resultRows(m_project, m_simulation);
    QTRY_VERIFY(table.rowCount() > rows.size());
    int objects = 0;
    QStringList headings;
    for (int row = 0; row < table.rowCount(); ++row) {
        const QTableWidgetItem *item = table.item(row, 0);
        if (item->data(Qt::UserRole).toString().isEmpty()) {
            headings << item->text();
            QVERIFY(item->font().bold());
            QVERIFY(!(item->flags() & Qt::ItemIsSelectable));
            QCOMPARE(table.columnSpan(row, 0), 6);
        } else {
            QCOMPARE(item->data(Qt::UserRole).toString(), rows[objects].object);
            ++objects;
        }
    }
    QCOMPARE(objects, rows.size());
    QCOMPARE(headings, (QStringList{ u"Fixtures"_s, u"Pipes"_s, u"Cold line"_s, u"Hot line"_s }));
    QVERIFY(!table.verticalHeader()->isVisible());
    QCOMPARE(table.selectionBehavior(), QAbstractItemView::SelectRows);
    QCOMPARE(table.selectionMode(), QAbstractItemView::SingleSelection);
    QCOMPARE(table.editTriggers(), QAbstractItemView::NoEditTriggers);
    QVERIFY(!table.isSortingEnabled());
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    const int row = rowOf(table, dishwasher);
    QVERIFY(table.item(row, 0)->textAlignment() & Qt::AlignLeft);
    QVERIFY(table.item(row, 1)->textAlignment() & Qt::AlignRight);
    QVERIFY(table.item(row, 4)->textAlignment() & Qt::AlignRight);
    QVERIFY(table.item(row, 5)->textAlignment() & Qt::AlignLeft);
}

// A State wider than the room the other columns leave is scrolled to, not cut short.
void TestResultsGui::longStatesAreNotCutShort()
{
    openEverything(m_project, m_simulation);
    const QString m1 = partNamed(m_project, u"M1"_s);
    QVERIFY(m_project.setValue(m1, EngineeringValue::RatedPressure, 1.5));
    QVERIFY(m_simulation.breakOf(m1));
    ResultsTable table(m_project, m_simulation);
    table.resize(500, 300);
    table.show();
    QTRY_VERIFY(textAt(table, m1, 5).startsWith(u"broken at "_s));
    table.resize(520, 300);                // the header lays its sections out again
    QTest::qWait(30);                      // on the event loop
    const QAbstractItemView &view = table; // the widest cell's width is protected in a table
    QVERIFY2(
            table.columnWidth(5) >= view.sizeHintForColumn(5),
            qPrintable(u"%1 px for %2"_s.arg(table.columnWidth(5)).arg(view.sizeHintForColumn(5))));
    QVERIFY(table.horizontalScrollBar()->maximum() > 0);
}

void TestResultsGui::marksColourTheRow()
{
    threeOn();
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 400);
    table.show();
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QTRY_VERIFY(rowOf(table, dishwasher) >= 0);
    const int row = rowOf(table, dishwasher);
    const auto colour = [&](int column) { return table.item(row, column)->foreground().color(); };
    QCOMPARE(colour(0), Theme::warningColor());
    QCOMPARE(colour(5), Theme::warningColor());
    QVERIFY(table.item(row, 1)->foreground().style() == Qt::NoBrush);

    QVERIFY(m_simulation.setFault(dishwasher, FixtureFault::BurstHose));
    QTRY_COMPARE(colour(0), Theme::faultColor());
    QCOMPARE(colour(5), Theme::faultColor());
    // A row without a mark has no colour of its own.
    const int plain = rowOf(table, fixtureOf(m_project, u"toilet-cistern"_s));
    QVERIFY(table.item(plain, 0)->foreground().style() == Qt::NoBrush);
    QVERIFY(table.item(plain, 5)->foreground().style() == Qt::NoBrush);
}

void TestResultsGui::keepsRowAndScroll()
{
    openEverything(m_project, m_simulation);
    ResultsTable table(m_project, m_simulation);
    table.resize(700, 230);
    table.show();
    const QString reducer = partNamed(m_project, u"PRV1"_s);
    QTRY_VERIFY(rowOf(table, reducer) > 0);
    QTest::qWait(30); // the scroll bar's range follows the layout
    QVERIFY(table.verticalScrollBar()->maximum() > 10);

    table.setCurrentCell(rowOf(table, reducer), 0);
    table.verticalScrollBar()->setValue(rowOf(table, reducer) - 2);
    const auto topObject
            = [&] { return table.item(table.rowAt(0), 0)->data(Qt::UserRole).toString(); };
    const QString top = topObject();
    const int topRow = table.rowAt(0);
    const auto currentObject = [&] {
        return table.currentItem() ? table.currentItem()->data(Qt::UserRole).toString() : QString();
    };
    QCOMPARE(currentObject(), reducer);

    // A fixture is switched on, and a joint above the reducer starts to leak: a row comes above.
    QVERIFY(m_simulation.setOn(fixtureOf(m_project, u"toilet-cistern"_s), true));
    const QString key = partNamed(m_project, u"WM1"_s) + u'|' + partNamed(m_project, u"CV1"_s);
    QVERIFY(m_project.joint(key));
    const Joint joint = m_project.joint(key).value_or(Joint{});
    QStringList sealings;
    for (const Seal &seal : joint.seals)
        sealings << (seal.kind == SealKind::Nut ? u"flax-paste"_s : seal.sealing);
    QVERIFY(m_project.setJointChoice(key, { joint.way, sealings }));
    QTRY_VERIFY(rowOf(table, key) >= 0);
    QVERIFY(rowOf(table, key) < rowOf(table, reducer));
    QCOMPARE(textAt(table, fixtureOf(m_project, u"toilet-cistern"_s), 5), u"filling"_s);

    QCOMPARE(currentObject(), reducer);
    QCOMPARE(table.currentRow(), rowOf(table, reducer));
    QCOMPARE(table.selectedItems().first()->data(Qt::UserRole).toString(), reducer);
    QCOMPARE(topObject(), top);
    QCOMPARE(table.rowAt(0), topRow + 1);
}

void TestResultsGui::aVanishedCurrentRowLeavesNone()
{
    openEverything(m_project, m_simulation);
    const QString key = partNamed(m_project, u"WM1"_s) + u'|' + partNamed(m_project, u"CV1"_s);
    QVERIFY(m_project.joint(key));
    const Joint joint = m_project.joint(key).value_or(Joint{});
    QStringList leaking, sound;
    for (const Seal &seal : joint.seals) {
        leaking << (seal.kind == SealKind::Nut ? u"flax-paste"_s : seal.sealing);
        sound << (seal.kind == SealKind::Nut ? u"gasket"_s : seal.sealing);
    }
    QVERIFY(m_project.setJointChoice(key, { joint.way, leaking }));
    ResultsTable table(m_project, m_simulation);
    table.resize(700, 600);
    table.show();
    QTRY_VERIFY(rowOf(table, key) >= 0);
    table.setCurrentCell(rowOf(table, key), 0);
    QVERIFY(m_project.setJointChoice(key, { joint.way, sound }));
    QTRY_COMPARE(rowOf(table, key), -1);
    QCOMPARE(table.currentRow(), -1);
    QVERIFY(table.selectedItems().isEmpty());
}

void TestResultsGui::aMovedRowKeepsItsHighlight_data()
{
    QTest::addColumn<bool>("towardsTheFront");
    QTest::newRow("up") << true;
    QTest::newRow("down") << false;
}

void TestResultsGui::aMovedRowKeepsItsHighlight()
{
    QFETCH(bool, towardsTheFront);
    openEverything(m_project, m_simulation);
    // The kitchen mixer stands first at x -250, and the floor beyond the dishwasher is free.
    const QString moving = fixtureOf(m_project, u"kitchen-mixer"_s);
    if (towardsTheFront)
        QVERIFY(m_project.moveFixture(moving, 850));
    ResultsTable table(m_project, m_simulation);
    table.resize(700, 230);
    table.show();
    QTest::qWait(30);
    const auto objectAt
            = [&](int row) { return table.item(row, 0)->data(Qt::UserRole).toString(); };
    table.setCurrentCell(rowOf(table, moving), 0);
    const int before = rowOf(table, moving);
    table.verticalScrollBar()->setValue(2);
    const QString top = objectAt(table.rowAt(0));

    QVERIFY(m_project.moveFixture(moving, towardsTheFront ? -250 : 850));
    QTRY_VERIFY(rowOf(table, moving) != before);
    QCOMPARE(rowOf(table, moving) < before, towardsTheFront);

    QVERIFY(table.currentItem());
    QCOMPARE(objectAt(table.currentRow()), moving);
    QVERIFY(!table.selectedItems().isEmpty());
    QCOMPARE(table.selectedItems().first()->data(Qt::UserRole).toString(), moving);
    QCOMPARE(objectAt(table.rowAt(0)), top);
}

void TestResultsGui::hiddenTableStandsStill()
{
    openEverything(m_project, m_simulation);
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 400);
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QVERIFY(m_simulation.setOn(dishwasher, true));
    QTest::qWait(30);
    QCOMPARE(table.rowCount(), 0); // never shown, never worked out

    table.show();
    QCOMPARE(textAt(table, dishwasher, 5), u"on"_s); // up to date as it appears
    table.hide();
    QVERIFY(m_simulation.setOn(dishwasher, false));
    QTest::qWait(30);
    QCOMPARE(textAt(table, dishwasher, 5), u"on"_s);
    table.show();
    QCOMPARE(textAt(table, dishwasher, 5), u"off"_s);
}

void TestResultsGui::changesAreCoalesced()
{
    openEverything(m_project, m_simulation);
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 400);
    table.show();
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QCOMPARE(textAt(table, dishwasher, 5), u"off"_s);
    QVERIFY(m_simulation.setOn(dishwasher, true));
    QCOMPARE(textAt(table, dishwasher, 5), u"off"_s); // not before the event loop
    QTRY_COMPARE(textAt(table, dishwasher, 5), u"on"_s);
}

// A step that solves nothing changes nothing the table shows, so the table isn't worked out again:
// it isn't even repainted.
void TestResultsGui::aStepWithoutASolveLeavesIt()
{
    threeOn();
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 400);
    table.show();
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QTRY_VERIFY(rowOf(table, dishwasher) >= 0);
    QTest::qWait(50);
    Paints paints(table.viewport());
    QSignalSpy solved(&m_simulation, &Simulation::solved);
    QSignalSpy advanced(&m_simulation, &Simulation::advanced);
    m_simulation.step(3);
    QCOMPARE(solved.count(), 0);
    QCOMPARE(advanced.count(), 1);
    QTest::qWait(100);
    QCOMPARE(paints.count(), 0);

    QVERIFY(m_simulation.setOn(dishwasher, false));
    QTRY_COMPARE(textAt(table, dishwasher, 5), u"off"_s);
    QTRY_VERIFY(paints.count() > 0); // a change is painted, on the event loop
}

void TestResultsGui::marksReadOnBothThemes()
{
    const auto luminance = [](const QColor &colour) {
        const auto channel = [](double value) {
            return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(colour.redF()) + 0.7152 * channel(colour.greenF())
                + 0.0722 * channel(colour.blueF());
    };
    for (const Theme::Mode mode : { Theme::Mode::Dark, Theme::Mode::Light }) {
        Theme::apply(mode);
        const double base = luminance(QApplication::palette().color(QPalette::Base));
        for (const QColor &mark : { Theme::warningColor(), Theme::faultColor() }) {
            QVERIFY(mark.isValid());
            const double mine = luminance(mark);
            const double contrast = (std::max(mine, base) + 0.05) / (std::min(mine, base) + 0.05);
            QVERIFY2(contrast >= 4.5, qPrintable(u"contrast %1"_s.arg(contrast)));
        }
    }
    QVERIFY(Theme::warningColor() != Theme::faultColor());
}

void TestResultsGui::marksFollowTheTheme()
{
    threeOn();
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 400);
    table.show();
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QTRY_VERIFY(rowOf(table, dishwasher) >= 0);
    const QColor dark = Theme::warningColor();
    Theme::apply(Theme::Mode::Light);
    QVERIFY(Theme::warningColor() != dark);
    QTRY_COMPARE(table.item(rowOf(table, dishwasher), 0)->foreground().color(),
                 Theme::warningColor());
}

void TestResultsGui::clicksNameTheObject()
{
    threeOn();
    ResultsTable table(m_project, m_simulation);
    table.resize(900, 600);
    table.show();
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QTRY_VERIFY(rowOf(table, dishwasher) >= 0);
    QSignalSpy spy(&table, &ResultsTable::objectClicked);
    const auto click = [&](int row, int column) {
        QTest::mouseClick(table.viewport(), Qt::LeftButton, {},
                          table.visualItemRect(table.item(row, column)).center());
    };
    click(rowOf(table, dishwasher), 2);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), dishwasher);
    QCOMPARE(table.currentRow(), rowOf(table, dishwasher));
    click(0, 0); // the "Fixtures" heading
    QCOMPARE(spy.count(), 0);
    QCOMPARE(table.currentRow(), rowOf(table, dishwasher)); // a heading doesn't take the row
}

void TestResultsGui::screenshots()
{
    threeOn();
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QVERIFY(m_simulation.setFault(fixtureOf(m_project, u"washing-machine"_s),
                                  FixtureFault::BurstHose));
    ResultsTable table(m_project, m_simulation);
    table.resize(820, 430);
    table.show();
    QTRY_VERIFY(rowOf(table, dishwasher) >= 0);
    table.setCurrentCell(rowOf(table, dishwasher), 0);
    for (const auto &[mode, name] : { std::pair{ Theme::Mode::Dark, u"table-dark"_s },
                                      std::pair{ Theme::Mode::Light, u"table-light"_s } }) {
        Theme::apply(mode);
        QTest::qWait(50);
        QVERIFY(saveScreenshot(table, u"f15"_s, name));
    }
    Theme::apply(Theme::Mode::Dark);
    table.scrollToItem(table.item(rowOf(table, partNamed(m_project, u"PRV1"_s)), 0),
                       QAbstractItemView::PositionAtCenter);
    QTest::qWait(50);
    QVERIFY(saveScreenshot(table, u"f15"_s, u"table-cold-line"_s));
    installLanguage(Language::Russian);
    QTest::qWait(50);
    QVERIFY(saveScreenshot(table, u"f15"_s, u"table-ru"_s));
    installLanguage(Language::Kazakh);
    QTest::qWait(50);
    QVERIFY(saveScreenshot(table, u"f15"_s, u"table-kk"_s));
}

QTableWidget &TestResultsGui::logTable(const EventLog &log)
{
    auto *table = log.findChild<QTableWidget *>(u"logTable"_s);
    if (!table)
        qFatal("the log has no logTable");
    return *table;
}

QStringList TestResultsGui::linesOf(const EventLog &log)
{
    const QTableWidget &table = logTable(log);
    QStringList lines;
    for (int row = 0; row < table.rowCount(); ++row)
        lines << table.item(row, 0)->text() + u' ' + table.item(row, 1)->text();
    return lines;
}

void TestResultsGui::linesArriveInOrder()
{
    EventLog log(m_project, m_simulation);
    QVERIFY(m_simulation.setOpen(partNamed(m_project, u"BV1"_s), 0, true));
    m_simulation.step(65);
    QVERIFY(m_simulation.setOn(fixtureOf(m_project, u"dishwasher"_s), true));
    const QStringList lines = linesOf(log);
    QVERIFY2(lines.size() >= 2, qPrintable(lines.join(u'\n')));
    QCOMPARE(lines.first(), u"0:00:00 BV1 opened"_s);
    QVERIFY2(lines.at(1).startsWith(u"0:01:05 Dishwasher switched on"_s),
             qPrintable(lines.join(u'\n')));
    QCOMPARE(logTable(log).item(0, 1)->toolTip(), u"BV1 opened"_s);
}

void TestResultsGui::linesFollowDesignations()
{
    EventLog log(m_project, m_simulation);
    const QString bv1 = partNamed(m_project, u"BV1"_s);
    const QString bv2 = partNamed(m_project, u"BV2"_s);
    QVERIFY(!bv2.isEmpty());
    QVERIFY(m_simulation.setOpen(bv1, 0, true));
    QVERIFY(m_simulation.setOpen(bv2, 0, true));
    QVERIFY(m_simulation.setOpen(bv2, 0, false));
    QCOMPARE(linesOf(log),
             (QStringList{ u"0:00:00 BV1 opened"_s, u"0:00:00 BV2 opened"_s,
                           u"0:00:00 BV2 shut"_s }));
    QVERIFY(m_project.removePart(bv1));
    QCOMPARE(linesOf(log),
             (QStringList{ u"0:00:00 BV1 opened"_s, u"0:00:00 BV1 opened"_s,
                           u"0:00:00 BV1 shut"_s }));
    QCOMPARE(logTable(log).item(0, 1)->toolTip(), u"BV1 opened"_s);
}

// Review Focus 1.
void TestResultsGui::clearedLogStillNamesWhatIsDeleted()
{
    openEverything(m_project, m_simulation);
    EventLog log(m_project, m_simulation);
    const QString m1 = partNamed(m_project, u"M1"_s);
    QVERIFY(m_project.setValue(m1, EngineeringValue::RatedPressure, 1.5));
    QVERIFY2(linesOf(log).filter(u"M1 leaks"_s).size() == 1, qPrintable(linesOf(log).join(u'\n')));
    auto *clear = log.findChild<QPushButton *>(u"clearLogButton"_s);
    QVERIFY(clear);
    QTest::mouseClick(clear, Qt::LeftButton);
    QCOMPARE(logTable(log).rowCount(), 0);
    QVERIFY(m_project.removePart(m1));
    const QStringList lines = linesOf(log);
    QVERIFY2(!lines.isEmpty(), "nothing was logged");
    QVERIFY2(lines.contains(u"0:00:00 M1 removed"_s), qPrintable(lines.join(u'\n')));
}

// Review Focus 3.
void TestResultsGui::deletedFixtureIsRenamedByLanguage()
{
    EventLog log(m_project, m_simulation);
    openEverything(m_project, m_simulation);
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QVERIFY(m_simulation.setOn(dishwasher, true));
    QVERIFY(linesOf(log).filter(u"Dishwasher switched on"_s).size() == 1);
    QVERIFY(m_project.removeFixture(dishwasher));
    installLanguage(Language::Russian);
    const QString russian = ::objectName(m_project.catalog(),
                                         { .kind = LabelKind::Fixture, .name = u"dishwasher"_s });
    QVERIFY(russian != u"Dishwasher"_s);
    QTRY_VERIFY(!linesOf(log).filter(russian).isEmpty());
    const QStringList lines = linesOf(log);
    QVERIFY2(lines.filter(u"Dishwasher"_s).isEmpty(), qPrintable(lines.join(u'\n')));
}

// Review Focus 4.
void TestResultsGui::scrolledUpStaysPut()
{
    EventLog log(m_project, m_simulation);
    log.resize(600, 150);
    log.show();
    const QString bv1 = partNamed(m_project, u"BV1"_s);
    for (int i = 0; i < 50; ++i) {
        QVERIFY(m_simulation.setOpen(bv1, 0, true));
        QVERIFY(m_simulation.setOpen(bv1, 0, false));
    }
    QTRY_COMPARE(logTable(log).rowCount(), 100);
    QScrollBar *bar = logTable(log).verticalScrollBar();
    QTRY_VERIFY(bar->maximum() > 0);
    QTRY_COMPARE(bar->value(), bar->maximum());
    bar->setValue(0);
    QVERIFY(m_simulation.setOpen(bv1, 0, true));
    QTest::qWait(50);
    QCOMPARE(logTable(log).rowCount(), 101);
    QCOMPARE(bar->value(), 0);
}

void TestResultsGui::followsTheEnd()
{
    EventLog log(m_project, m_simulation);
    log.resize(600, 150);
    log.show();
    const QString bv1 = partNamed(m_project, u"BV1"_s);
    for (int i = 0; i < 50; ++i) {
        QVERIFY(m_simulation.setOpen(bv1, 0, true));
        QVERIFY(m_simulation.setOpen(bv1, 0, false));
    }
    QScrollBar *bar = logTable(log).verticalScrollBar();
    QTRY_VERIFY(bar->maximum() > 0);
    QTRY_COMPARE(bar->value(), bar->maximum());
    QVERIFY(m_simulation.setOpen(bv1, 0, true));
    QVERIFY(m_simulation.setOpen(bv1, 0, false)); // two arrive at once
    QTRY_COMPARE(logTable(log).rowCount(), 102);
    const QTableWidget &table = logTable(log);
    QTRY_VERIFY(
            table.viewport()->rect().contains(table.visualItemRect(table.item(101, 1)).center()));
}

void TestResultsGui::clearLeavesTheTime()
{
    EventLog log(m_project, m_simulation);
    const QString bv1 = partNamed(m_project, u"BV1"_s);
    m_simulation.step(90);
    QVERIFY(m_simulation.setOpen(bv1, 0, true));
    QCOMPARE(logTable(log).rowCount(), 1);
    QTest::mouseClick(log.findChild<QPushButton *>(u"clearLogButton"_s), Qt::LeftButton);
    QCOMPARE(logTable(log).rowCount(), 0);
    m_simulation.step(30);
    QVERIFY(m_simulation.setOpen(bv1, 0, false));
    QCOMPARE(linesOf(log), QStringList{ u"0:02:00 BV1 shut"_s });
}

void TestResultsGui::goneObjectsClickNothing()
{
    openEverything(m_project, m_simulation);
    EventLog log(m_project, m_simulation);
    const QString m1 = partNamed(m_project, u"M1"_s);
    QVERIFY(m_project.setValue(m1, EngineeringValue::RatedPressure, 1.5));
    QVERIFY(m_project.removePart(m1));
    log.resize(600, 200);
    log.show();
    QTableWidget &table = logTable(log);
    QSignalSpy spy(&log, &EventLog::objectClicked);
    int clicked = 0;
    for (int row = 0; row < table.rowCount(); ++row) {
        if (!table.item(row, 1)->text().startsWith(u"M1"_s))
            continue;
        QTest::mouseClick(table.viewport(), Qt::LeftButton, {},
                          table.visualItemRect(table.item(row, 1)).center());
        ++clicked;
    }
    QVERIFY(clicked > 0);
    QCOMPARE(spy.count(), 0);
}

void TestResultsGui::liveObjectsClickTheirObject()
{
    EventLog log(m_project, m_simulation);
    const QString bv1 = partNamed(m_project, u"BV1"_s);
    QVERIFY(m_simulation.setOpen(bv1, 0, true));
    log.resize(600, 200);
    log.show();
    QTableWidget &table = logTable(log);
    QSignalSpy spy(&log, &EventLog::objectClicked);
    QTest::mouseClick(table.viewport(), Qt::LeftButton, {},
                      table.visualItemRect(table.item(0, 1)).center());
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), bv1);
    QCOMPARE(table.selectionModel()->selectedRows().size(), 1);
}

void TestResultsGui::aNewProjectEmptiesTheLog()
{
    EventLog log(m_project, m_simulation);
    QVERIFY(m_simulation.setOpen(partNamed(m_project, u"BV1"_s), 0, true));
    QCOMPARE(logTable(log).rowCount(), 1);
    m_project.replace(Project(embeddedCatalog()));
    QCOMPARE(logTable(log).rowCount(), 0);
}

void TestResultsGui::replayingRecordsNothing()
{
    EventLog log(m_project, m_simulation);
    const QString bv1 = partNamed(m_project, u"BV1"_s);
    QVERIFY(m_simulation.setOpen(bv1, 0, true));
    log.setReplaying(true);
    QVERIFY(m_simulation.setOpen(bv1, 0, false));
    QCOMPARE(logTable(log).rowCount(), 1);
    log.setReplaying(false);
    QCOMPARE(logTable(log).rowCount(), 0);
    QVERIFY(m_simulation.setOpen(bv1, 0, true));
    QCOMPARE(linesOf(log), QStringList{ u"0:00:00 BV1 opened"_s });
}

void TestResultsGui::panelHasTwoTabs()
{
    threeOn();
    ResultsPanel panel(m_project, m_simulation);
    panel.resize(900, 300);
    panel.show();
    auto *tabs = panel.findChild<QTabWidget *>(u"resultsTabs"_s);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->tabText(0), u"Table"_s);
    QCOMPARE(tabs->tabText(1), u"Log"_s);
    QCOMPARE(tabs->currentIndex(), 0);
    auto *table = panel.findChild<ResultsTable *>(u"resultsTable"_s);
    QVERIFY(table);
    QVERIFY(tabs->widget(0)->isAncestorOf(table));
    QVERIFY(tabs->widget(1)->isAncestorOf(&panel.log()));
    const QString dishwasher = fixtureOf(m_project, u"dishwasher"_s);
    QTRY_VERIFY(rowOf(*table, dishwasher) >= 0);
    QSignalSpy spy(&panel, &ResultsPanel::objectClicked);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, {},
                      table->visualItemRect(table->item(rowOf(*table, dishwasher), 2)).center());
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), dishwasher);
    QTest::mouseClick(tabs->tabBar(), Qt::LeftButton, {}, tabs->tabBar()->tabRect(1).center());
    QCOMPARE(tabs->currentIndex(), 1);
    QTableWidget &logList = logTable(panel.log());
    QTRY_VERIFY(logList.rowCount() == 0); // threeOn() came before the log
    QVERIFY(m_simulation.setOn(dishwasher, false));
    QTRY_VERIFY(logList.rowCount() > 0);
    QTest::mouseClick(logList.viewport(), Qt::LeftButton, {},
                      logList.visualItemRect(logList.item(0, 1)).center());
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), dishwasher);
    installLanguage(Language::Russian);
    QTRY_COMPARE(tabs->tabText(0), u"Таблица"_s);
    QCOMPARE(tabs->tabText(1), u"Журнал"_s);
}

void TestResultsGui::panelFitsSevenRows()
{
    ResultsPanel panel(m_project, m_simulation);
    auto *table = panel.findChild<ResultsTable *>(u"resultsTable"_s);
    QVERIFY(table);
    const int tableHeight = table->horizontalHeader()->sizeHint().height()
            + 7 * table->verticalHeader()->defaultSectionSize();
    QVERIFY(panel.sizeHint().height() > tableHeight);
    QVERIFY(panel.sizeHint().height() < tableHeight + 60);
}

void TestResultsGui::logScreenshots()
{
    ResultsPanel panel(m_project, m_simulation);
    panel.resize(900, 220);
    panel.show();
    openEverything(m_project, m_simulation);
    m_simulation.step(12);
    for (const QString &type : { u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s })
        QVERIFY(m_simulation.setOn(fixtureOf(m_project, type), true));
    m_simulation.step(270);
    QVERIFY(m_simulation.setOn(fixtureOf(m_project, u"dishwasher"_s), false));
    QVERIFY(m_project.setValue(partNamed(m_project, u"M1"_s), EngineeringValue::RatedPressure,
                               1.5));
    auto *tabs = panel.findChild<QTabWidget *>(u"resultsTabs"_s);
    QVERIFY(tabs);
    tabs->setCurrentIndex(1);
    QTest::qWait(100);
    QVERIFY(saveScreenshot(panel, u"f15"_s, u"log"_s));
    installLanguage(Language::Russian);
    QTest::qWait(100);
    QVERIFY(saveScreenshot(panel, u"f15"_s, u"log-ru"_s));
    installLanguage(Language::Kazakh);
    QTest::qWait(100);
    QVERIFY(saveScreenshot(panel, u"f15"_s, u"log-kk"_s));
    tabs->setCurrentIndex(0);
    QTest::qWait(100);
    QVERIFY(saveScreenshot(panel, u"f15"_s, u"panel-table"_s));
}

void TestResultsGui::openWindow()
{
    m_window = std::make_unique<MainWindow>();
    m_window->project().replace(tutorialUnit());
    m_window->show();
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    auto *pause = named<QAction>(u"pauseAction"_s);
    QTest::mouseClick(named<QToolBar>(u"simulationToolBar"_s)->widgetForAction(pause),
                      Qt::LeftButton);
    QVERIFY(pause->isChecked());
}

void TestResultsGui::chooseFromMenu(const QString &menuName, const QString &actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY(menu && action && action->isVisible());
    // A menu ignores a click where the pointer already was, as after the last click there.
    QTest::mouseMove(m_window.get(), { 1, 1 });
    clickMenuBarItem(*m_window, menu);
    clickMenuItem(menu, action);
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    QCoreApplication::processEvents(); // the docks are laid out on the event loop
}

void TestResultsGui::toggleDetails()
{
    const bool on = named<QAction>(u"engineeringDetailsAction"_s)->isChecked();
    chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
    QCOMPARE(named<QAction>(u"engineeringDetailsAction"_s)->isChecked(), !on);
}

void TestResultsGui::chooseResults()
{
    chooseFromMenu(u"viewMenu"_s, u"resultsAction"_s);
}

void TestResultsGui::chooseLanguage(Language language)
{
    chooseFromMenu(u"languageMenu"_s, u"languageAction_"_s + languageCode(language));
    QCOMPARE(currentLanguage(), language);
}

void TestResultsGui::closeResults()
{
    auto *dock = named<QDockWidget>(u"resultsDock"_s);
    QVERIFY(dock);
    auto *button = dock->findChild<QAbstractButton *>(u"qt_dockwidget_closebutton"_s);
    QVERIFY(button && button->isVisible());
    QTest::mouseClick(button, Qt::LeftButton);
    QCoreApplication::processEvents();
}

void TestResultsGui::clickTab(int index)
{
    auto *tabs = named<QTabWidget>(u"resultsTabs"_s);
    QVERIFY(tabs && tabs->isVisible());
    QTest::mouseClick(tabs->tabBar(), Qt::LeftButton, {}, tabs->tabBar()->tabRect(index).center());
    QCOMPARE(tabs->currentIndex(), index);
}

void TestResultsGui::clickAt(QPointF scenePos)
{
    auto *canvas = named<CanvasView>(u"canvasView"_s);
    const QPoint point = viewportPoint(canvas, scenePos);
    QVERIFY(canvas->viewport()->rect().contains(point));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, point);
}

void TestResultsGui::clickHandle(const QString &id, int outlet)
{
    const PartItem *item = m_window->findChild<EditorScene *>()->partItem(id);
    QVERIFY(item);
    clickAt(item->mapToScene(item->handleTarget(outlet).center()));
}

void TestResultsGui::clickButton(const QString &fixture)
{
    const PartItem *item = m_window->findChild<EditorScene *>()->partItem(fixture);
    QVERIFY(item);
    clickAt(item->mapToScene(item->buttonTarget().center()));
}

void TestResultsGui::clickRiserButton(const QString &action)
{
    auto *bar = named<QToolBar>(u"riserToolBar"_s);
    QVERIFY(bar && named<QAction>(action));
    QTest::mouseClick(bar->widgetForAction(named<QAction>(action)), Qt::LeftButton);
}

void TestResultsGui::chooseFault(const QString &fixture, const QString &action)
{
    // The pointer goes there first: a menu ignores a click where the pointer was when it opened.
    auto *canvas = named<CanvasView>(u"canvasView"_s);
    const QPoint point = viewportPoint(canvas, m_window->project().fixtureRect(fixture).center());
    QTest::mouseMove(canvas->viewport(), point);
    QTest::mouseClick(canvas->viewport(), Qt::RightButton, {}, point);
    auto *menu = named<QMenu>(u"partContextMenu"_s);
    auto *faults = named<QMenu>(u"faultMenu"_s);
    QVERIFY(menu && faults);
    QTRY_VERIFY(menu->isVisible());
    openSubmenu(menu, faults);
    QVERIFY(faults->isVisible());
    auto *item = named<QAction>(action);
    QVERIFY(item && faults->actions().contains(item));
    clickMenuItem(faults, item);
}

void TestResultsGui::chooseTheme(Theme::Mode mode)
{
    auto *settings = named<QMenu>(u"settingsMenu"_s);
    auto *themes = named<QMenu>(u"themeMenu"_s);
    auto *action = named<QAction>(mode == Theme::Mode::Dark ? u"themeAction_dark"_s
                                                            : u"themeAction_light"_s);
    QVERIFY(settings && themes && action);
    QTest::mouseMove(m_window.get(), { 1, 1 });
    clickMenuBarItem(*m_window, settings);
    openSubmenu(settings, themes);
    clickMenuItem(themes, action);
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    QCOMPARE(Theme::currentMode(), mode);
}

void TestResultsGui::clickRow(QTableWidget &table, const QString &object)
{
    const int row = rowOf(table, object);
    QVERIFY2(row >= 0, qPrintable(object));
    table.scrollToItem(table.item(row, 0));
    QTest::mouseClick(table.viewport(), Qt::LeftButton, {},
                      table.visualItemRect(table.item(row, 2)).center());
}

void TestResultsGui::clickLine(const QString &start)
{
    auto *log = m_window->findChild<EventLog *>();
    QVERIFY(log);
    QTableWidget &table = logTable(*log);
    for (int row = 0; row < table.rowCount(); ++row) {
        if (!table.item(row, 1)->text().startsWith(start))
            continue;
        table.scrollToItem(table.item(row, 1));
        QTest::mouseClick(table.viewport(), Qt::LeftButton, {},
                          table.visualItemRect(table.item(row, 1)).center());
        return;
    }
    QFAIL(qPrintable(u"no line starts with "_s + start));
}

QStringList TestResultsGui::windowLog() const
{
    const auto *log = m_window->findChild<EventLog *>();
    return log ? linesOf(*log) : QStringList{ u"no log"_s };
}

bool TestResultsGui::resultsShown() const
{
    const auto *dock = named<QDockWidget>(u"resultsDock"_s);
    return dock && dock->isVisible();
}

int TestResultsGui::boardHeight() const
{
    return named<CanvasView>(u"canvasView"_s)->viewport()->height();
}

void TestResultsGui::checkFixturesShow()
{
    auto *table = named<ResultsTable>(u"resultsTable"_s);
    QVERIFY(table && table->isVisible());
    const QList<PlacedFixture> fixtures = m_window->project().fixtures();
    QCOMPARE(fixtures.size(), 6);
    QTRY_VERIFY(rowOf(*table, fixtures.first().id) >= 0);
    for (const PlacedFixture &fixture : fixtures) {
        const int row = rowOf(*table, fixture.id);
        QVERIFY2(row >= 0, qPrintable(fixture.type));
        const int top = table->rowViewportPosition(row);
        QVERIFY2(top >= 0 && top + table->rowHeight(row) <= table->viewport()->height(),
                 qPrintable(u"%1: rows %2 to %3 of %4 px"_s.arg(fixture.type)
                                    .arg(top)
                                    .arg(top + table->rowHeight(row))
                                    .arg(table->viewport()->height())));
    }
}

void TestResultsGui::checkTableFits()
{
    auto *table = named<ResultsTable>(u"resultsTable"_s);
    QVERIFY(table && table->isVisible());
    const QAbstractItemView &view = *table; // the widest cell's width is protected in a table
    for (int column = 0; column < table->columnCount(); ++column) {
        const int width = table->columnWidth(column);
        const int cells = view.sizeHintForColumn(column);
        const int header = table->horizontalHeader()->sectionSizeHint(column);
        QVERIFY2(cells <= width && header <= width,
                 qPrintable(u"column %1 is %2 px for cells of %3 and a header of %4"_s.arg(column)
                                    .arg(width)
                                    .arg(cells)
                                    .arg(header)));
    }
    QCOMPARE(table->horizontalScrollBar()->value(), 0);
    for (const PlacedFixture &fixture : m_window->project().fixtures()) {
        const QTableWidgetItem *state = table->item(rowOf(*table, fixture.id), 5);
        QVERIFY(state);
        const QRect rect = table->visualItemRect(state);
        QVERIFY2(table->viewport()->rect().contains(rect),
                 qPrintable(u"%1: State from %2 to %3 of %4 px"_s.arg(fixture.type)
                                    .arg(rect.left())
                                    .arg(rect.right())
                                    .arg(table->viewport()->width())));
    }
}

QString TestResultsGui::shownText(const QString &label) const
{
    const auto *widget = named<QLabel>(label);
    return widget && widget->isVisible() ? widget->text() : QString();
}

void TestResultsGui::panelFollowsTheSetting()
{
    openWindow();
    auto *action = named<QAction>(u"resultsAction"_s);
    QVERIFY(!resultsShown());
    QVERIFY(action && !action->isVisible());
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"window-details-off"_s));

    toggleDetails();
    QVERIFY(resultsShown());
    QVERIFY(action->isVisible() && action->isChecked());
    auto *dock = named<QDockWidget>(u"resultsDock"_s);
    QCOMPARE(m_window->dockWidgetArea(dock), Qt::BottomDockWidgetArea);
    QCOMPARE(dock->windowTitle(), u"Results"_s);
    QCOMPARE(named<QTabWidget>(u"resultsTabs"_s)->currentIndex(), 0);
    // Under the board only: the component list and Properties keep their full height.
    const QRect board = named<CanvasView>(u"canvasView"_s)->geometry();
    QCOMPARE(dock->geometry().left(), board.left());
    QCOMPARE(dock->geometry().right(), board.right());
    QVERIFY(dock->geometry().top() > board.bottom());
    for (const QString &side : { u"paletteDock"_s, u"propertiesDock"_s }) {
        const QRect rect = named<QDockWidget>(side)->geometry();
        QVERIFY2(rect.top() <= board.top() && rect.bottom() >= dock->geometry().bottom(),
                 qPrintable(side));
    }
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"window-details-on"_s));

    // Hidden with the details and back with them: that isn't closing it.
    toggleDetails();
    QVERIFY(!resultsShown());
    QVERIFY(!action->isVisible() && action->isChecked());
    QVERIFY(Settings::savedResultsShown());
    toggleDetails();
    QVERIFY(resultsShown());
    // Nor is the window going down to the taskbar and back.
    m_window->showMinimized();
    QTest::qWait(50);
    m_window->showNormal();
    QTest::qWait(50);
    QVERIFY(action->isChecked());
    QVERIFY(resultsShown());
}

void TestResultsGui::closesAndComesBack()
{
    openWindow();
    const int full = boardHeight();
    Heights heights(named<CanvasView>(u"canvasView"_s)->viewport());
    toggleDetails();
    QVERIFY(resultsShown());
    const int open = boardHeight();
    QVERIFY(open < full);
    QCOMPARE(heights.take(), QList<int>{ open }); // straight to its height, no jump on the way

    closeResults();
    QVERIFY(!resultsShown());
    QVERIFY(!named<QAction>(u"resultsAction"_s)->isChecked());
    QVERIFY(!Settings::savedResultsShown());
    QCOMPARE(boardHeight(), full);
    QCOMPARE(heights.take(), QList<int>{ full });

    chooseResults();
    QVERIFY(resultsShown());
    QVERIFY(named<QAction>(u"resultsAction"_s)->isChecked());
    QVERIFY(Settings::savedResultsShown());
    QCOMPARE(boardHeight(), open);
    QCOMPARE(heights.take(), QList<int>{ open });

    // Dragged higher, it still opens at its own height next time.
    auto *dock = named<QDockWidget>(u"resultsDock"_s);
    const QPoint border((dock->geometry().left() + dock->geometry().right()) / 2,
                        dock->geometry().top() - 2);
    // The window moves its border on the event loop.
    QTest::mousePress(m_window.get(), Qt::LeftButton, {}, border);
    for (int step = 1; step <= 5; ++step) {
        const QPoint pos = border - QPoint(0, 30 * step);
        QMouseEvent move(QEvent::MouseMove, pos, m_window->mapToGlobal(pos), Qt::NoButton,
                         Qt::LeftButton, {});
        QApplication::sendEvent(m_window.get(), &move);
        QCoreApplication::processEvents();
    }
    QTest::mouseRelease(m_window.get(), Qt::LeftButton, {}, border - QPoint(0, 150));
    QCoreApplication::processEvents();
    QVERIFY2(boardHeight() < open - 100, qPrintable(QString::number(boardHeight())));
    closeResults();
    heights.take();
    chooseResults();
    QCOMPARE(boardHeight(), open);
    QCOMPARE(heights.take(), QList<int>{ open });
}

void TestResultsGui::closedStaysClosed()
{
    openWindow();
    auto *action = named<QAction>(u"resultsAction"_s);
    QVERIFY(action);
    toggleDetails();
    closeResults();
    toggleDetails();
    toggleDetails();
    QVERIFY(!resultsShown());
    QVERIFY(action->isVisible() && !action->isChecked());

    m_window.reset();
    openWindow();
    QVERIFY(named<QAction>(u"engineeringDetailsAction"_s)->isChecked());
    QVERIFY(!resultsShown());
    action = named<QAction>(u"resultsAction"_s);
    QVERIFY(action && action->isVisible() && !action->isChecked());
}

void TestResultsGui::checkWindowMenu(bool shown)
{
    QCOMPARE(resultsShown(), shown);
    const std::unique_ptr<QMenu> menu(m_window->createPopupMenu());
    QVERIFY(menu);
    for (QAction *action : menu->actions()) {
        if (action->isSeparator() || !action->isVisible() || !action->isEnabled())
            continue;
        action->trigger();
        QCoreApplication::processEvents();
        QVERIFY2(resultsShown() == shown, qPrintable(action->text()));
        if (action->isCheckable()) // a toolbar's item: the toolbar back
            action->trigger();
    }
}

// View → Results is the only way in, so with details off the window is as it was before.
void TestResultsGui::onlyViewResultsOpensIt()
{
    openWindow();
    checkWindowMenu(false);
    toggleDetails();
    checkWindowMenu(true);
    closeResults();
    checkWindowMenu(false);
    QVERIFY(!named<QAction>(u"resultsAction"_s)->isChecked());
}

// The side docks own the bottom corners only while the panel shows; otherwise the corners are Qt's,
// as they were before.
void TestResultsGui::cornersFollowThePanel()
{
    const auto checkCorners = [this](Qt::DockWidgetArea left, Qt::DockWidgetArea right) {
        QCOMPARE(m_window->corner(Qt::BottomLeftCorner), left);
        QCOMPARE(m_window->corner(Qt::BottomRightCorner), right);
    };
    openWindow();
    checkCorners(Qt::BottomDockWidgetArea, Qt::BottomDockWidgetArea);
    toggleDetails();
    QVERIFY(resultsShown());
    checkCorners(Qt::LeftDockWidgetArea, Qt::RightDockWidgetArea);
    closeResults();
    checkCorners(Qt::BottomDockWidgetArea, Qt::BottomDockWidgetArea);
    chooseResults();
    QVERIFY(resultsShown());
    checkCorners(Qt::LeftDockWidgetArea, Qt::RightDockWidgetArea);
    toggleDetails();
    QVERIFY(!resultsShown());
    checkCorners(Qt::BottomDockWidgetArea, Qt::BottomDockWidgetArea);
}

void TestResultsGui::opensHighEnough()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    QCOMPARE(m_window->size(), QSize(1280, 800));
    QVERIFY(resultsShown());
    Simulation &simulation = m_window->simulation();
    openEverything(m_window->project(), simulation);
    for (const QString &type : { u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s })
        QVERIFY(simulation.setOn(fixtureOf(m_window->project(), type), true));
    checkFixturesShow();
    const int open = boardHeight();
    for (const Language language : { Language::English, Language::Russian, Language::Kazakh }) {
        chooseLanguage(language);
        for (const auto &[mode, theme] : { std::pair{ Theme::Mode::Dark, u"dark"_s },
                                           std::pair{ Theme::Mode::Light, u"light"_s } }) {
            Theme::apply(mode);
            QTest::qWait(50);
            checkFixturesShow();
            QVERIFY(saveScreenshot(*m_window, u"f15"_s,
                                   u"window-%1-%2"_s.arg(languageCode(language), theme)));
        }
    }
    // Turned on later, it opens as high as at launch.
    Theme::apply(Theme::Mode::Dark);
    chooseLanguage(Language::English);
    toggleDetails();
    toggleDetails();
    QCOMPARE(boardHeight(), open);
    checkFixturesShow();
}

void TestResultsGui::aRowSelectsItsObject()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    Project &project = m_window->project();
    openEverything(project, m_window->simulation());
    const QString dishwasher = fixtureOf(project, u"dishwasher"_s);
    QVERIFY(m_window->simulation().setOn(dishwasher, true));
    const QString key = partNamed(project, u"WM1"_s) + u'|' + partNamed(project, u"CV1"_s);
    QVERIFY(project.joint(key));
    const Joint joint = project.joint(key).value_or(Joint{});
    QStringList sealings;
    for (const Seal &seal : joint.seals)
        sealings << (seal.kind == SealKind::Nut ? u"flax-paste"_s : seal.sealing);
    QVERIFY(project.setJointChoice(key, { joint.way, sealings }));
    auto *table = named<ResultsTable>(u"resultsTable"_s);
    QVERIFY(table);
    QTRY_VERIFY(rowOf(*table, key) >= 0);
    const auto *scene = m_window->findChild<EditorScene *>();

    clickRow(*table, dishwasher);
    QCOMPARE(scene->selectedPartId(), dishwasher);
    QCOMPARE(shownText(u"propertiesName"_s), u"Dishwasher"_s);
    const QString pipe = project.pipeOn({ dishwasher, u"cold"_s })->id;
    clickRow(*table, pipe);
    QCOMPARE(scene->selectedPipeId(), pipe);
    QCOMPARE(shownText(u"pipeTitle"_s), u"Pipe"_s);
    const QString reducer = partNamed(project, u"PRV1"_s);
    clickRow(*table, reducer);
    QCOMPARE(scene->selectedPartId(), reducer);
    QCOMPARE(shownText(u"propertiesDesignation"_s), u"PRV1"_s);
    clickRow(*table, riserId(Line::Hot));
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Hot));
    QCOMPARE(shownText(u"riserTitle"_s), u"Hot riser"_s);
    clickRow(*table, key);
    QCOMPARE(scene->selectedJointKey(), key);
    QCOMPARE(shownText(u"jointTitle"_s), u"Joint WM1 – CV1"_s);
    QCOMPARE(scene->selectedRiserId(), QString());
}

void TestResultsGui::aLineSelectsItsObject()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    Project &project = m_window->project();
    Simulation &simulation = m_window->simulation();
    openEverything(project, simulation);
    const QString key = partNamed(project, u"WM1"_s) + u'|' + partNamed(project, u"CV1"_s);
    QVERIFY(project.joint(key));
    const Joint joint = project.joint(key).value_or(Joint{});
    QStringList sealings;
    for (const Seal &seal : joint.seals)
        sealings << (seal.kind == SealKind::Nut ? u"flax-paste"_s : seal.sealing);
    QVERIFY(project.setJointChoice(key, { joint.way, sealings }));
    simulation.step(30);
    QVERIFY(simulation.mop(Board::FloorLeft, Board::FloorRight));
    clickTab(1);
    const auto *scene = m_window->findChild<EditorScene *>();

    clickLine(u"Joint WM1 – CV1 leaks"_s);
    QCOMPARE(scene->selectedJointKey(), key);
    QCOMPARE(shownText(u"jointTitle"_s), u"Joint WM1 – CV1"_s);
    clickLine(u"Floor mopped"_s);
    QCOMPARE(scene->selectedJointKey(), key);
    QCOMPARE(shownText(u"jointTitle"_s), u"Joint WM1 – CV1"_s);
}

// With the pipe tool on, a click on an object on the board is the tool's: it selects nothing and
// leaves a pipe in progress as it is. A click on the object's row or line does the same (R27).
void TestResultsGui::thePipeToolOwnsAClick()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    Project &project = m_window->project();
    auto *scene = m_window->findChild<EditorScene *>();
    auto *table = named<ResultsTable>(u"resultsTable"_s);
    QVERIFY(table);
    const QString dishwasher = fixtureOf(project, u"dishwasher"_s);
    const QString machine = fixtureOf(project, u"washing-machine"_s);
    const QString machinePipe = project.pipeOn({ machine, u"cold"_s })->id;
    const QString reducer = partNamed(project, u"PRV1"_s);
    const QString bv1 = partNamed(project, u"BV1"_s);
    // The dishwasher's inlet is freed, for a pipe to start from.
    QVERIFY(project.removePipe(project.pipeOn({ dishwasher, u"cold"_s })->id));
    const QList<QPointF> route = project.pipeRoutes().value(machinePipe);
    QVERIFY(route.size() >= 2);
    qsizetype longest = 0;
    for (qsizetype i = 1; i + 1 < route.size(); ++i) {
        if (QLineF(route[i], route[i + 1]).length()
            > QLineF(route[longest], route[longest + 1]).length())
            longest = i;
    }
    const QRectF machineRect = project.fixtureRect(machine);
    // Where a click selects each object while no tool is on, away from every port.
    const QList<std::pair<QString, QPointF>> targets{
        { machine, { machineRect.center().x(), machineRect.bottom() - 10 } },
        { machinePipe, (route[longest] + route[longest + 1]) / 2 },
        { reducer, project.partRect(reducer).center() },
        { riserId(Line::Hot), { Board::HotAxis, Board::RiserBottom / 2 } },
    };
    for (const auto &[object, point] : targets) {
        QVERIFY2(!project.portNear(point, 20), qPrintable(object));
        clickAt(point);
        QCOMPARE(scene->selectedPartId() + scene->selectedPipeId() + scene->selectedRiserId(),
                 object);
    }
    clickHandle(bv1); // a line for the log
    QTRY_VERIFY(!windowLog().isEmpty());
    const QString cv1 = partNamed(project, u"CV1"_s);
    clickAt(project.partRect(cv1).center());
    // Selecting one thing clears the others.
    const auto unchanged = [&](const std::optional<PortRef> &start) {
        return scene->selectedPartId() == cv1 && shownText(u"propertiesDesignation"_s) == u"CV1"_s
                && scene->pipeStart() == start && scene->pipeTool();
    };
    QCOMPARE(scene->selectedPartId(), cv1);

    auto *pipe = named<QAction>(u"pipeAction"_s);
    QTest::mouseClick(named<QToolBar>(u"mainToolBar"_s)->widgetForAction(pipe), Qt::LeftButton);
    QVERIFY(scene->pipeTool());
    for (const bool inProgress : { false, true }) {
        std::optional<PortRef> start;
        if (inProgress) {
            start = PortRef{ dishwasher, u"cold"_s };
            clickAt(project.portPosition(start->id, start->port));
            QCOMPARE(scene->pipeStart(), start);
        }
        for (const auto &[object, point] : targets) {
            clickAt(point);
            QVERIFY2(unchanged(start), qPrintable(u"board "_s + object));
            clickRow(*table, object);
            QVERIFY2(unchanged(start), qPrintable(u"row "_s + object));
        }
        clickTab(1);
        clickLine(u"BV1"_s);
        QVERIFY(unchanged(start));
        clickTab(0);
    }
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"pipe-tool-row-click"_s));
}

// A riser is selected only while details are on, and anything that isn't an object changes
// nothing.
void TestResultsGui::otherIdsSelectNothing()
{
    openWindow();
    auto *scene = m_window->findChild<EditorScene *>();
    const QString bv1 = partNamed(m_window->project(), u"BV1"_s);
    scene->selectObject(bv1);
    QCOMPARE(scene->selectedPartId(), bv1);
    for (const QString &other : { QString(), pressureTestId(), u"p999"_s, riserId(Line::Cold) }) {
        scene->selectObject(other);
        QCOMPARE(scene->selectedPartId(), bv1);
        QCOMPARE(scene->selectedRiserId(), QString());
    }
    toggleDetails();
    scene->selectObject(riserId(Line::Cold));
    QCOMPARE(scene->selectedRiserId(), riserId(Line::Cold));
    QCOMPARE(scene->selectedPartId(), QString());
}

void TestResultsGui::recordsWhileHidden()
{
    openWindow();
    const QString bv1 = partNamed(m_window->project(), u"BV1"_s);
    clickHandle(bv1);
    QVERIFY(m_window->simulation().isOpen(bv1));
    toggleDetails();
    clickTab(1);
    QVERIFY2(windowLog().contains(u"0:00:00 BV1 opened"_s), qPrintable(windowLog().join(u'\n')));
}

void TestResultsGui::newEmptiesTheLog()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    m_window->simulation().step(65);
    clickHandle(partNamed(m_window->project(), u"BV1"_s));
    clickTab(1);
    QVERIFY2(windowLog().contains(u"0:01:05 BV1 opened"_s), qPrintable(windowLog().join(u'\n')));

    chooseFromMenu(u"fileMenu"_s, u"newAction"_s);
    QCOMPARE(windowLog(), QStringList());
    // A valve before a manifold whose outlets are shut, so that opening it is all that happens.
    Project &project = m_window->project();
    const auto add = [&](const QString &type, int index) {
        return project.addPart(partFromType(*project.catalog().part(type)),
                               { .line = Line::Cold, .index = index });
    };
    const QString valve = add(u"ball-valve"_s, 0);
    add(u"manifold-3"_s, 0);
    QVERIFY(!project.addPart(partFromType(*project.catalog().part(u"manifold-cap"_s)),
                             { .line = Line::Cold })
                     .isEmpty());
    QCOMPARE(windowLog(), QStringList());
    clickHandle(valve);
    QCOMPARE(windowLog(), QStringList{ u"0:00:00 BV1 opened"_s });
}

void TestResultsGui::aTutorialPageStartsEmpty()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    m_window->startTutorial(pageOf(u"water-running"_s));
    QCoreApplication::processEvents(); // the dock's layout is posted
    auto *controller = m_window->findChild<TutorialController *>();
    QVERIFY(controller);
    clickTab(1);
    QCOMPARE(windowLog(), QStringList());
    auto *back = named<QPushButton>(u"tutorialBackButton"_s);
    QVERIFY(back);
    QTest::mouseClick(back, Qt::LeftButton);
    QCOMPARE(controller->tutorial().step(), pageOf(u"water-on"_s));
    QCOMPARE(windowLog(), QStringList());
    actOnRing(*m_window);
    const QStringList lines = windowLog();
    QCOMPARE(lines.size(), 1);
    QVERIFY2(lines.first().endsWith(u" BV1 opened"_s), qPrintable(lines.first()));
}

// A weak fixture gets a line and a row; the status bar names only what it named before.
void TestResultsGui::statusBarSaysNoMore()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    Simulation &simulation = m_window->simulation();
    openEverything(m_window->project(), simulation);
    for (const QString &type : { u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s })
        QVERIFY(simulation.setOn(fixtureOf(m_window->project(), type), true));
    QVERIFY(simulation.conditions().isEmpty());
    clickTab(1);
    const QStringList lines = windowLog();
    QVERIFY2(!lines.isEmpty()
                     && lines.last().endsWith(u"Dishwasher is weak: 1.89 bar, needs 1.96"_s),
             qPrintable(lines.join(u'\n')));
    QCOMPARE(m_window->statusBar()->currentMessage(), u"Ready"_s);
}

void TestResultsGui::fitsASmallWindow()
{
    Settings::saveEngineeringDetails(true);
    openWindow();
    m_window->resize(1024, 700);
    QCoreApplication::processEvents();
    auto *testAction = named<QAction>(u"pressureTestAction"_s);
    QTest::mouseClick(named<QToolBar>(u"pressureTestToolBar"_s)->widgetForAction(testAction),
                      Qt::LeftButton);
    QVERIFY(m_window->simulation().isTestMode());
    QCoreApplication::processEvents();
    QVERIFY(resultsShown());
    QVERIFY(named<QDockWidget>(u"pressureTestDock"_s)->isVisible());
    QVERIFY(boardHeight() > 0);
    for (const Language language : { Language::Russian, Language::Kazakh, Language::English }) {
        chooseLanguage(language);
        QCOMPARE(m_window->size(), QSize(1024, 700));
        QVERIFY(resultsShown());
        QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"small-"_s + languageCode(language)));
    }
    Theme::apply(Theme::Mode::Light);
    QTest::qWait(50);
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"small-en-light"_s));
}

// The spec's scenario, by clicks: the tutorial's finished unit with a leak controller and a sensor
// by the washing machine, the clock paused and stepped by hand so that the times are exact.
void TestResultsGui::scenario()
{
    openWindow();
    Project &project = m_window->project();
    Simulation &simulation = m_window->simulation();
    const auto place = [&](const QString &type, const Spot &spot) {
        return project.addPart(partFromType(*project.catalog().part(type)), spot);
    };
    QVERIFY(!place(u"leak-controller"_s, {}).isEmpty());
    QVERIFY(!place(u"floor-sensor"_s, { .x = 510 }).isEmpty());
    const QString controller = partNamed(project, u"LC1"_s);
    const QString sensor = partNamed(project, u"LS1"_s);
    QVERIFY(!controller.isEmpty() && !sensor.isEmpty());
    const QString dishwasher = fixtureOf(project, u"dishwasher"_s);
    const QString machine = fixtureOf(project, u"washing-machine"_s);
    const QString reducer = partNamed(project, u"PRV1"_s);
    const QString dishwasherPipe = project.pipeOn({ dishwasher, u"cold"_s })->id;
    const QString coldRiser = riserId(Line::Cold);
    const auto *scene = m_window->findChild<EditorScene *>();
    QVERIFY(scene);

    // 1. Details off: no panel, and no View → Results.
    QVERIFY(!resultsShown());
    QVERIFY(!named<QAction>(u"resultsAction"_s)->isVisible());
    const int fullBoard = boardHeight();
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-1-details-off"_s));

    // 2. Settings → Show engineering details: the panel, with the Table in front.
    toggleDetails();
    QVERIFY(resultsShown());
    QVERIFY(named<QAction>(u"resultsAction"_s)->isVisible());
    auto *tabs = named<QTabWidget>(u"resultsTabs"_s);
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->tabText(0), u"Table"_s);
    QCOMPARE(tabs->tabText(1), u"Log"_s);
    QCOMPARE(tabs->currentIndex(), 0);
    const int panelBoard = boardHeight();
    QVERIFY(panelBoard < fullBoard);
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-2-details-on"_s));
    QTableWidget &logList = logTable(*m_window->findChild<EventLog *>());
    // Lines that came while the Table was in front: the list still follows its newest line.
    const auto newestShows = [&] {
        const QTableWidgetItem *newest = logList.item(logList.rowCount() - 1, 1);
        return newest
                && logList.viewport()->rect().contains(logList.visualItemRect(newest).center());
    };

    // 3. The water on by the valves' handles, then three fixtures by their buttons.
    QStringList lines;
    for (const Line line : { Line::Cold, Line::Hot }) {
        for (const PlacedPart &part : project.lineParts(line)) {
            if (!simulation.hasValve(part.id) || simulation.isOpen(part.id))
                continue;
            clickHandle(part.id);
            QVERIFY(simulation.isOpen(part.id));
            lines << u"0:00:00 %1 opened"_s.arg(project.designation(part.id));
        }
    }
    for (const Pipe &pipe : project.pipes()) {
        const int outlet = pipe.outlet.port.last(1).toInt(); // "outlet-<n>"
        if (simulation.isOpen(pipe.outlet.id, outlet))
            continue;
        clickHandle(pipe.outlet.id, outlet);
        QVERIFY(simulation.isOpen(pipe.outlet.id, outlet));
        lines << u"0:00:00 %1 outlet %2 opened"_s.arg(project.designation(pipe.outlet.id))
                         .arg(outlet);
    }
    QVERIFY(!lines.isEmpty());
    simulation.step(12);
    for (const auto &[type, name] : { std::pair{ u"bath-mixer"_s, u"Bath and shower mixer"_s },
                                      std::pair{ u"washing-machine"_s, u"Washing machine"_s },
                                      std::pair{ u"dishwasher"_s, u"Dishwasher"_s } }) {
        clickButton(fixtureOf(project, type));
        QVERIFY(simulation.isOn(fixtureOf(project, type)));
        lines << u"0:00:12 %1 switched on"_s.arg(name);
    }
    auto *table = named<ResultsTable>(u"resultsTable"_s);
    QVERIFY(table);
    const auto cells = [&](const QString &object) {
        QStringList texts;
        for (int column = 0; column < table->columnCount(); ++column)
            texts << textAt(*table, object, column);
        return texts;
    };
    QTRY_COMPARE(cells(dishwasher),
                 (QStringList{ u"Dishwasher"_s,
                               u"1.89 bar"_s,
                               {},
                               u"min 1.96"_s,
                               u"11.8 of 12 L/min"_s,
                               u"weak"_s }));
    const int dishwasherRow = rowOf(*table, dishwasher);
    QCOMPARE(table->item(dishwasherRow, 0)->foreground().color(), Theme::warningColor());
    QCOMPARE(table->item(dishwasherRow, 5)->foreground().color(), Theme::warningColor());
    checkFixturesShow();
    checkTableFits();
    // The reducer loses more than the dishwasher's own 8 m pipe.
    QCOMPARE(textAt(*table, reducer, 2), u"1.46"_s);
    QCOMPARE(textAt(*table, dishwasherPipe, 2), u"0.12"_s);
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-3-weak"_s));

    // 4. The log: the openings in the order clicked, then the weak fixture.
    lines << u"0:00:12 Dishwasher is weak: 1.89 bar, needs 1.96"_s;
    clickTab(1);
    QCOMPARE(windowLog(), lines);
    QTRY_VERIFY(newestShows());
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-4-log"_s));

    // 5. Night pressure: its line, and the rows follow. The reducer holds the dishwasher's 1.89.
    simulation.step(258);
    clickRiserButton(u"nightPressureAction"_s);
    QVERIFY(simulation.isNightPressure());
    lines << u"0:04:30 Night pressure: the risers are at 7.5 bar"_s;
    QCOMPARE(windowLog(), lines);
    clickTab(0);
    QTRY_COMPARE(textAt(*table, reducer, 1), u"7.05 → 2.09"_s);
    QCOMPARE(textAt(*table, dishwasher, 1), u"1.89 bar"_s);
    QCOMPARE(textAt(*table, coldRiser, 1), u"7.50 bar"_s);
    QCOMPARE(textAt(*table, coldRiser, 5), u"night pressure"_s);
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-5-night"_s));
    simulation.step(10);
    clickRiserButton(u"nightPressureAction"_s);
    QVERIFY(!simulation.isNightPressure());
    lines << u"0:04:40 Night pressure over: the risers are at 4.0 bar"_s;
    QTRY_COMPARE(textAt(*table, reducer, 1), u"3.55 → 2.09"_s);

    // 6. The washing machine's hose bursts: the fault, the leak and what it weakens, the wet
    // sensor, the alarm, and 10 s later the shut valves and what they leave dry.
    simulation.step(22);
    chooseFault(machine, u"burstHoseAction"_s);
    QCOMPARE(simulation.fault(machine), FixtureFault::BurstHose);
    simulation.step(20);
    QCOMPARE(simulation.alarmState(), AlarmState::Shut);
    clickTab(1);
    lines << u"0:05:02 Washing machine: burst hose set"_s
          << u"0:05:02 Washing machine: burst hose"_s
          << u"0:05:02 Bath and shower mixer is weak: 1.25 bar, needs 1.96"_s
          << u"0:05:02 Washing machine is weak: 0.12 bar, needs 1.96"_s << u"0:05:02 LS1 is wet"_s
          << u"0:05:02 LC1: leak alarm"_s << u"0:05:12 LC1 has shut MV1, MV2"_s
          << u"0:05:12 Washing machine no longer leaks"_s
          << u"0:05:12 Bath and shower mixer has no water"_s
          << u"0:05:12 Washing machine has no water"_s << u"0:05:12 Dishwasher has no water"_s;
    QCOMPARE(windowLog(), lines);
    QTRY_VERIFY(newestShows());
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-6-burst"_s));

    // The hose mended, the floor mopped by a click on the sensor, the controller reset by a click:
    // the water is back, and the dishwasher is weak again.
    chooseFault(machine, u"noFaultAction"_s);
    QCOMPARE(simulation.fault(machine), FixtureFault::None);
    clickAt(project.partRect(sensor).center());
    QVERIFY(!simulation.isWet(sensor));
    clickAt(project.partRect(controller).center());
    QCOMPARE(simulation.alarmState(), AlarmState::Watching);
    const QString weakAgain = u"0:05:22 Dishwasher is weak: 1.89 bar, needs 1.96"_s;
    lines << u"0:05:22 Washing machine: fault removed"_s << u"0:05:22 Floor mopped"_s
          << u"0:05:22 LS1 is dry"_s << u"0:05:22 LC1 opened MV1, MV2"_s
          << u"0:05:22 Bath and shower mixer has enough pressure again: 2.09 bar"_s
          << u"0:05:22 Washing machine has enough pressure again: 1.96 bar"_s << weakAgain;
    QCOMPARE(windowLog(), lines);

    // 7. A click on the dishwasher's row, on the leak's line and on the cold riser's row: each is
    // selected on the board and in Properties.
    clickTab(0);
    clickRow(*table, dishwasher);
    QCOMPARE(scene->selectedPartId(), dishwasher);
    QCOMPARE(shownText(u"propertiesName"_s), u"Dishwasher"_s);
    clickTab(1);
    QTRY_VERIFY(newestShows());
    const int leakLine = static_cast<int>(lines.indexOf(u"0:05:02 Washing machine: burst hose"_s));
    logList.scrollToItem(logList.item(leakLine, 1));
    QTest::mouseClick(logList.viewport(), Qt::LeftButton, {},
                      logList.visualItemRect(logList.item(leakLine, 1)).center());
    QCOMPARE(scene->selectedPartId(), machine);
    QCOMPARE(shownText(u"propertiesName"_s), u"Washing machine"_s);
    clickTab(0);
    clickRow(*table, coldRiser);
    QCOMPARE(scene->selectedRiserId(), coldRiser);
    QCOMPARE(scene->selectedPartId(), QString());
    QCOMPARE(shownText(u"riserTitle"_s), u"Cold riser"_s);
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-7-riser"_s));

    // 8. Closed, the board gets its height back, and View → Results brings the panel back.
    // Closed, it stays closed after a restart, and after details go off and on.
    closeResults();
    QVERIFY(!resultsShown());
    QCOMPARE(boardHeight(), fullBoard);
    chooseResults();
    QVERIFY(resultsShown());
    QCOMPARE(boardHeight(), panelBoard);
    closeResults();
    {
        MainWindow restarted; // reads the settings as the next launch does
        restarted.show();
        QVERIFY(QTest::qWaitForWindowExposed(&restarted));
        const auto *details = restarted.findChild<QAction *>(u"engineeringDetailsAction"_s);
        const auto *results = restarted.findChild<QAction *>(u"resultsAction"_s);
        const auto *dock = restarted.findChild<QDockWidget *>(u"resultsDock"_s);
        QVERIFY(details && results && dock);
        QVERIFY(details->isChecked());
        QVERIFY(results->isVisible() && !results->isChecked());
        QVERIFY(!dock->isVisible());
    }
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    toggleDetails();
    toggleDetails();
    QVERIFY(!resultsShown());
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-8-closed"_s));
    chooseResults();
    QVERIFY(resultsShown());
    QCOMPARE(boardHeight(), panelBoard);

    // 9. Russian and Kazakh, on both themes: nothing in the table cut off and every fixture's
    // State in view at the window's default size, and every line of the log rewritten.
    QCOMPARE(m_window->size(), QSize(1280, 800));
    const qsizetype weakLine = lines.indexOf(weakAgain);
    for (const auto &[language, weak] :
         { std::pair{ Language::Russian,
                      u"0:05:22 Посудомоечная машина: слабый напор — 1,89 бар, нужно 1,96"_s },
           std::pair{ Language::Kazakh,
                      u"0:05:22 Ыдыс жуғыш машина: қысым әлсіз — 1,89 бар, керегі 1,96"_s } }) {
        chooseLanguage(language);
        for (const Theme::Mode mode : { Theme::Mode::Dark, Theme::Mode::Light }) {
            chooseTheme(mode);
            clickTab(0);
            table->verticalScrollBar()->setValue(0);
            QTRY_COMPARE(textAt(*table, dishwasher, 1), u"1,89 бар"_s);
            QTRY_COMPARE(table->item(rowOf(*table, dishwasher), 5)->foreground().color(),
                         Theme::warningColor());
            checkFixturesShow();
            checkTableFits();
            const QString name = u"scenario-9-%1-%2"_s.arg(
                    languageCode(language), mode == Theme::Mode::Dark ? u"dark"_s : u"light"_s);
            QVERIFY(saveScreenshot(*m_window, u"f15"_s, name + u"-table"_s));
            clickTab(1);
            QTest::qWait(30); // the list follows its end, if at all, on the event loop
            // Where step 7 left it: a reader who scrolled up keeps the place.
            QVERIFY(logList.viewport()->rect().contains(
                    logList.visualItemRect(logList.item(leakLine, 1)).center()));
            QVERIFY(!newestShows());
            QVERIFY(saveScreenshot(*m_window, u"f15"_s, name + u"-log"_s));
        }
        const QStringList rewritten = windowLog();
        QCOMPARE(rewritten.size(), lines.size());
        for (qsizetype i = 0; i < lines.size(); ++i)
            QVERIFY2(rewritten[i] != lines[i], qPrintable(rewritten[i]));
        QCOMPARE(rewritten.at(weakLine), weak);
    }
    chooseLanguage(Language::English);
    chooseTheme(Theme::Mode::Dark);

    // 10. Clear empties the log, and the time goes on. New empties it, and the time starts over.
    clickTab(1);
    QTest::mouseClick(named<QPushButton>(u"clearLogButton"_s), Qt::LeftButton);
    QCOMPARE(windowLog(), QStringList());
    simulation.step(8);
    clickRiserButton(u"nightPressureAction"_s);
    QCOMPARE(windowLog(), QStringList{ u"0:05:30 Night pressure: the risers are at 7.5 bar"_s });
    chooseFromMenu(u"fileMenu"_s, u"newAction"_s);
    QCOMPARE(windowLog(), QStringList());
    QCOMPARE(simulation.elapsed(), 0.0);
    // A valve before a manifold whose outlets are shut, so that opening it is all that happens.
    const auto add = [&](const QString &type, int index) {
        return project.addPart(partFromType(*project.catalog().part(type)),
                               { .line = Line::Cold, .index = index });
    };
    const QString valve = add(u"ball-valve"_s, 0);
    QVERIFY(!add(u"manifold-3"_s, 0).isEmpty());
    QVERIFY(!project.addPart(partFromType(*project.catalog().part(u"manifold-cap"_s)),
                             { .line = Line::Cold })
                     .isEmpty());
    clickHandle(valve);
    QCOMPARE(windowLog(), QStringList{ u"0:00:00 BV1 opened"_s });

    // 11. Details off: the panel and View → Results are gone.
    toggleDetails();
    QVERIFY(!resultsShown());
    QVERIFY(!named<QAction>(u"resultsAction"_s)->isVisible());
    QCOMPARE(boardHeight(), fullBoard);
    QVERIFY(saveScreenshot(*m_window, u"f15"_s, u"scenario-11-details-off"_s));
}

QTEST_MAIN(TestResultsGui)
#include "tst_resultsgui.moc"
