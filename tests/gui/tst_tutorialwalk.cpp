// SPDX-License-Identifier: GPL-3.0-or-later
// F13's scenario: a learner walks the whole tutorial in Russian, every item done by a gesture on
// its ring, and the model is checked after the pages that build, test and run the unit; then
// pages in Kazakh and English.
#include "app/appsetup.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "screenshot.h"
#include "testsettings.h"
#include "tutorialhelpers.h"

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QComboBox>
#include <QDebug>
#include <QDockWidget>
#include <QImage>
#include <QLabel>
#include <QSignalSpy>
#include <QTabBar>
#include <QTest>

#include <cmath>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
constexpr int kWaitTimeout = 60000; // ms: a wait plays out on the controller's timer
constexpr int kRingReach = 8;       // px, from a ringed widget's edge past its ring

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

// What stays on the board when the tutorial ends: the parts by type in board order, the fixtures
// and the pipes' two ends.
QStringList board(const Project &project)
{
    QStringList state;
    for (const QString &id : project.partIds()) {
        const PlacedPart *part = project.part(id);
        state << (part ? part->type : id);
    }
    for (const PlacedFixture &fixture : project.fixtures())
        state << fixture.type;
    for (const Pipe &pipe : project.pipes())
        state << pipe.outlet.id + u'.' + pipe.outlet.port + u'|' + pipe.inlet.id + u'.'
                        + pipe.inlet.port;
    return state;
}
} // namespace

class TestTutorialWalk : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void walkTheWholeTutorial();
    void walkSpotChecksKazakhAndEnglish();

private:
    void makeWindow(Language language);
    [[nodiscard]] Tutorial &tutorial() const;
    // Up to that many of the page's learner items (all if -1), each through its ring; with all,
    // the page's trailing wait too. A wait plays out after a screenshot, <name>-wait<n>, of how
    // it begins.
    void act(const QString &name, int items = -1);
    // The page's items, with a screenshot of its first ring and one of the page done.
    void walkPage(const QString &language);
    // The model after the page, as the script's tests read it.
    void checkAfter(const QString &id);
    void checkColdLine();
    void checkNightPressure();
    // The bold line that says what to do now is seen whole, in the window.
    void checkInstructionInView();
    // In the Properties and the pressure test's panels, whichever show, no two texts, boxes,
    // buttons or drop-downs overlap, and none is cut short of the height it needs.
    void checkPanelsReadWhole();
    // Each ringed widget's ring shows in the window, as the learner sees it, on all four sides.
    void checkWidgetRingsShow();
    // Drags the separator under the tutorial's dock by dy, as the learner would.
    void dragTutorialSplit(int dy);
    // On test-fix with the ring on Pump and Properties picked: Back brings the test's dock to the
    // front with the ring on Pump; then Next twice back to test-fix's start.
    void backFromPumpRing();
    // A late start at test-fix: once the joint is picked, Properties shows its ringed seal whole.
    void checkSealInView(Language language);
    [[nodiscard]] QString shotName(const QString &language) const;
    void screenshot(const QString &step);

    std::unique_ptr<MainWindow> window;
};

void TestTutorialWalk::makeWindow(Language language)
{
    Settings::saveLanguage(language);
    applySavedPreferences();
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

Tutorial &TestTutorialWalk::tutorial() const
{
    return window->findChild<TutorialController *>()->tutorial();
}

void TestTutorialWalk::act(const QString &name, int items)
{
    int waits = 0;
    for (int done = 0; done != items && !tutorial().isStepDone();) {
        if (tutorial().isWaiting()) {
            screenshot(u"%1-wait%2"_s.arg(name).arg(++waits));
            QTRY_VERIFY_WITH_TIMEOUT(!tutorial().isWaiting(), kWaitTimeout);
            continue;
        }
        actOnRing(*window, [this] { checkWidgetRingsShow(); });
        if (QTest::currentTestFailed())
            return;
        ++done;
    }
}

void TestTutorialWalk::walkPage(const QString &language)
{
    const QString name = shotName(language);
    if (!tutorial().isStepDone())
        screenshot(name + u"-start"_s);
    checkInstructionInView();
    if (QTest::currentTestFailed())
        return;
    checkPanelsReadWhole();
    if (QTest::currentTestFailed())
        return;
    act(name);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(tutorial().isStepDone());
    screenshot(name);
    checkInstructionInView();
    if (QTest::currentTestFailed())
        return;
    checkPanelsReadWhole();
}

void TestTutorialWalk::checkAfter(const QString &id)
{
    const Project &project = window->project();
    const Simulation &simulation = window->simulation();
    const Tutorial &t = tutorial();
    if (id == u"cold-manifold") {
        checkColdLine();
    } else if (id == u"kitchen-mixer") {
        QCOMPARE(project.fixtures().size(), 6);
        QCOMPARE(project.pipes().size(), 9);
    } else if (id == u"test-failed") {
        QCOMPARE(simulation.testStage(), TestStage::Done);
        const TestResult result = simulation.testResult();
        QVERIFY(!result.passed());
        QCOMPARE(result.line, Line::Hot);
        const QString planted = t.jointKey(u"hot:reducer"_s, u"hot:tee#2"_s);
        QVERIFY(!planted.isEmpty());
        QCOMPARE(result.leaks.size(), 1);
        QCOMPARE(result.leaks.first().kind, LeakKind::Joint);
        QCOMPARE(result.leaks.first().id, planted);
        QVERIFY(!simulation.puddles().isEmpty()); // the drip under it
    } else if (id == u"test-fix") {
        QCOMPARE(simulation.testStage(), TestStage::Done);
        const TestResult result = simulation.testResult();
        QVERIFY(result.passed());
        // 9.0 bar below the check valve, where the pump is, and 3.0 below the reducer.
        const QList<std::pair<QString, double>> held
                = { { u"hot:check-valve"_s, 9.0 }, { u"hot:reducer"_s, 3.0 } };
        for (const auto &[above, bar] : held) {
            double highest = -1.0;
            for (const TestSection &section : result.sections) {
                if (section.above == t.objectId(above))
                    highest = section.highest;
            }
            QVERIFY2(near(highest, bar), qPrintable(above + u": "_s + QString::number(highest)));
        }
    } else if (id == u"water-on") {
        const QList<std::pair<QString, double>> gauges = { { u"cold:tee#1/side"_s, 4.0 },
                                                           { u"hot:tee#1/side"_s, 4.0 },
                                                           { u"cold:reducer/side"_s, 3.0 },
                                                           { u"hot:reducer/side"_s, 3.0 } };
        for (const auto &[gauge, bar] : gauges) {
            const double reading = simulation.gaugeReading(t.objectId(gauge));
            QVERIFY2(near(reading, bar), qPrintable(gauge + u": "_s + QString::number(reading)));
        }
    } else if (id == u"burst-hose") {
        QCOMPARE(simulation.alarmState(), AlarmState::Watching);
        for (const QString &valve : { u"cold:motorized-valve"_s, u"hot:motorized-valve"_s })
            QVERIFY2(simulation.isOpen(t.objectId(valve)), qPrintable(valve));
        QVERIFY(simulation.puddles().isEmpty());
        QCOMPARE(simulation.fault(t.objectId(u"fixture:washing-machine"_s)), FixtureFault::None);
    }
}

void TestTutorialWalk::checkColdLine()
{
    const Project &project = window->project();
    const Tutorial &t = tutorial();
    const QStringList lineTypes = { u"ball-valve"_s,  u"motorized-valve"_s,
                                    u"y-strainer"_s,  u"meter"_s,
                                    u"check-valve"_s, u"tee"_s,
                                    u"reducer"_s,     u"tee"_s };
    QCOMPARE(types(project.lineParts(Line::Cold)), lineTypes);
    QStringList sides;
    for (const QString &host : { u"cold:tee#1"_s, u"cold:reducer"_s, u"cold:tee#2"_s }) {
        const PlacedPart *side = project.part(t.objectId(host + u"/side"_s));
        sides << (side ? side->type : QString());
    }
    QCOMPARE(sides, (QStringList{ u"gauge-10"_s, u"gauge-10"_s, u"arrestor"_s }));
    QCOMPARE(types(project.manifold(Line::Cold)),
             (QStringList{ u"manifold-3"_s, u"manifold-3"_s }));
    const PlacedPart *end = project.manifoldEnd(Line::Cold);
    QVERIFY(end);
    QCOMPARE(end->type, u"manifold-cap"_s);
    QVERIFY(project.lineParts(Line::Hot).isEmpty());
}

// Night pressure on: the gauge before the reducer reads the riser's 7.5 bar, the one after holds 3.
void TestTutorialWalk::checkNightPressure()
{
    const Simulation &simulation = window->simulation();
    const Tutorial &t = tutorial();
    QVERIFY(simulation.isNightPressure());
    const double riser = simulation.gaugeReading(t.objectId(u"cold:tee#1/side"_s));
    const double flat = simulation.gaugeReading(t.objectId(u"cold:reducer/side"_s));
    QVERIFY2(near(riser, 7.5), qPrintable(QString::number(riser)));
    QVERIFY2(near(flat, 3.0), qPrintable(QString::number(flat)));
}

void TestTutorialWalk::checkInstructionInView()
{
    QCoreApplication::processEvents();
    const auto *label = window->findChild<QLabel *>(u"tutorialInstructionLabel"_s);
    QVERIFY(label && label->isVisible());
    const QString page = tutorial().steps().at(tutorial().step()).id;
    QVERIFY2(label->visibleRegion() == QRegion(label->rect()), qPrintable(page));
    QVERIFY2(label->height() >= label->heightForWidth(label->width()), qPrintable(page));
    const QRect inWindow(label->mapTo(window.get(), QPoint()), label->size());
    QVERIFY2(window->rect().contains(inWindow), qPrintable(page));
}

void TestTutorialWalk::checkPanelsReadWhole()
{
    QCoreApplication::processEvents();
    const QString page = tutorial().steps().at(tutorial().step()).id;
    for (const QString &name : { u"propertiesPanel"_s, u"pressureTestPanel"_s }) {
        auto *panel = window->findChild<QWidget *>(name);
        QVERIFY2(panel, qPrintable(name));
        if (!panel->isVisible())
            continue;
        QList<const QWidget *> shown;
        for (const QWidget *widget : panel->findChildren<QWidget *>()) {
            if (widget->isVisible()
                && (qobject_cast<const QLabel *>(widget)
                    || qobject_cast<const QAbstractButton *>(widget)
                    || qobject_cast<const QComboBox *>(widget)))
                shown << widget;
        }
        const auto inPanel = [panel](const QWidget *widget) {
            return QRect(widget->mapTo(panel, QPoint()), widget->size());
        };
        // Its name, or a nameless label's text.
        const auto said = [](const QWidget *widget) {
            const auto *label = qobject_cast<const QLabel *>(widget);
            return widget->objectName().isEmpty() && label ? label->text() : widget->objectName();
        };
        // A label squeezed below its wrapped text's height cuts its lines, which read as text
        // over text.
        for (const QWidget *widget : std::as_const(shown)) {
            const int needed = qobject_cast<const QLabel *>(widget)
                    ? widget->heightForWidth(widget->width())
                    : widget->minimumSizeHint().height();
            QVERIFY2(widget->height() >= needed,
                     qPrintable(u"%1, %2: %3 is %4 px of %5"_s.arg(page, name, said(widget))
                                        .arg(widget->height())
                                        .arg(needed)));
        }
        for (qsizetype i = 0; i < shown.size(); ++i) {
            for (qsizetype j = i + 1; j < shown.size(); ++j) {
                QVERIFY2(!inPanel(shown.at(i)).intersects(inPanel(shown.at(j))),
                         qPrintable(u"%1, %2: %3 / %4"_s.arg(page, name, said(shown.at(i)),
                                                             said(shown.at(j)))));
            }
        }
    }
}

void TestTutorialWalk::checkWidgetRingsShow()
{
    const RingTargets targets = window->findChild<TutorialController *>()->ringTargets();
    if (targets.widgets.isEmpty())
        return;
    QCoreApplication::processEvents();
    const QString page = tutorial().steps().at(tutorial().step()).id;
    for (const QWidget *widget : targets.widgets) {
        const QRect rect(widget->mapTo(window.get(), QPoint()), widget->size());
        const QRect around
                = rect.adjusted(-kRingReach, -kRingReach, kRingReach, kRingReach) & window->rect();
        // The window's own rendering, the overlay included, docks and all in their order.
        const QImage shot = window->grab(around).toImage();
        const auto ringIn = [&](const QRect &band) {
            const QRect inShot = band.translated(-around.topLeft()) & shot.rect();
            for (int y = inShot.top(); y <= inShot.bottom(); ++y) {
                for (int x = inShot.left(); x <= inShot.right(); ++x) {
                    if (shot.pixelColor(x, y) == Theme::ringColor())
                        return true;
                }
            }
            return false;
        };
        const QList<std::pair<const char *, QRect>> sides = {
            { "above",
              QRect(QPoint(rect.left(), around.top()), QPoint(rect.right(), rect.top() - 1)) },
            { "below",
              QRect(QPoint(rect.left(), rect.bottom() + 1),
                    QPoint(rect.right(), around.bottom())) },
            { "left",
              QRect(QPoint(around.left(), rect.top()), QPoint(rect.left() - 1, rect.bottom())) },
            { "right",
              QRect(QPoint(rect.right() + 1, rect.top()), QPoint(around.right(), rect.bottom())) },
        };
        for (const auto &[side, band] : sides) {
            QVERIFY2(ringIn(band),
                     qPrintable(u"%1: no ring %2 %3"_s.arg(page, QLatin1StringView(side),
                                                           widget->objectName())));
        }
    }
}

void TestTutorialWalk::dragTutorialSplit(int dy)
{
    auto *tutorialDock = window->findChild<QDockWidget *>(u"tutorialDock"_s);
    QVERIFY(tutorialDock);
    QCoreApplication::processEvents(); // the page's split is laid out on the event loop
    const int height = tutorialDock->height();
    // The separator's grip is the row just under the dock.
    const QPoint from(tutorialDock->geometry().center().x(), tutorialDock->geometry().bottom() + 1);
    QTest::mousePress(window.get(), Qt::LeftButton, {}, from);
    QTest::mouseMove(window.get(), from + QPoint(0, dy));
    // The window moves the separator on its timer, while the button is down.
    QTRY_COMPARE(tutorialDock->height(), height + dy);
    QTest::mouseRelease(window.get(), Qt::LeftButton, {}, from + QPoint(0, dy));
}

void TestTutorialWalk::backFromPumpRing()
{
    const int page = tutorial().step();
    act(shotName(u"ru"_s), 2); // the seal, the mop
    if (QTest::currentTestFailed())
        return;
    const TutorialController *controller = window->findChild<TutorialController *>();
    auto *pump = window->findChild<QAbstractButton *>(u"pumpButton"_s);
    const auto *testDock = window->findChild<QDockWidget *>(u"pressureTestDock"_s);
    const auto *propertiesDock = window->findChild<QDockWidget *>(u"propertiesDock"_s);
    QVERIFY(pump && testDock && propertiesDock);
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ pump });
    // The tabs the test's dock is in, and the title on the front one.
    const auto tabs = [this, testDock]() -> QTabBar * {
        for (QTabBar *bar : window->findChildren<QTabBar *>(Qt::FindDirectChildrenOnly)) {
            for (int i = 0; bar->isVisible() && i < bar->count(); ++i) {
                if (bar->tabText(i) == testDock->windowTitle())
                    return bar;
            }
        }
        return nullptr;
    };
    const auto front = [&tabs] {
        const QTabBar *bar = tabs();
        return bar ? bar->tabText(bar->currentIndex()) : QString();
    };
    // The learner looks at the joint in Properties, then goes back a page.
    QTabBar *bar = tabs();
    QVERIFY(bar);
    for (int i = 0; i < bar->count(); ++i) {
        if (bar->tabText(i) == propertiesDock->windowTitle())
            QTest::mouseClick(bar, Qt::LeftButton, {}, bar->tabRect(i).center());
    }
    QCOMPARE(front(), propertiesDock->windowTitle());
    QTest::mouseClick(window->findChild<QAbstractButton *>(u"tutorialBackButton"_s),
                      Qt::LeftButton);
    QCOMPARE(tutorial().step(), page - 1);
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ pump });
    QCoreApplication::processEvents();
    screenshot(shotName(u"ru"_s) + u"-back"_s);
    // The replay hid the test's dock and showed it again: it is in front, ring and all.
    QCOMPARE(front(), testDock->windowTitle());
    checkWidgetRingsShow();
    if (QTest::currentTestFailed())
        return;
    // Next does the rest of the page, Next again goes on to test-fix's start.
    QTest::mouseClick(window->findChild<QAbstractButton *>(u"tutorialNextButton"_s),
                      Qt::LeftButton);
    QVERIFY(tutorial().isStepDone());
    goOn(*window, page - 1);
}

void TestTutorialWalk::checkSealInView(Language language)
{
    window->startTutorial(pageOf(u"test-fix"_s));
    gestureOnRing(*window); // the joint
    if (QTest::currentTestFailed())
        return;
    auto *seal = window->findChild<QWidget *>(u"sealCombo_1"_s);
    QVERIFY(seal);
    QCOMPARE(window->findChild<TutorialController *>()->ringTargets().widgets,
             QList<QWidget *>{ seal });
    QCoreApplication::processEvents();
    screenshot(shotName(languageCode(language)) + u"-seal"_s);
    const QWidget *viewport = window->findChild<QDockWidget *>(u"propertiesDock"_s)
                                      ->findChild<QAbstractScrollArea *>()
                                      ->viewport();
    const QRect inViewport(seal->mapTo(viewport, QPoint()), seal->size());
    QVERIFY2(viewport->rect().contains(inViewport),
             qPrintable(u"%1 in %2"_s.arg(QDebug::toString(inViewport),
                                          QDebug::toString(viewport->rect()))));
    checkWidgetRingsShow();
}

// walk-<language>-<page number>-<page id>
QString TestTutorialWalk::shotName(const QString &language) const
{
    const int step = tutorial().step();
    return u"walk-%1-%2-%3"_s.arg(language)
            .arg(step + 1, 2, 10, QChar(u'0'))
            .arg(tutorial().steps().at(step).id);
}

void TestTutorialWalk::screenshot(const QString &step)
{
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"tst_tutorialwalk"_s, step));
}

void TestTutorialWalk::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestTutorialWalk::init()
{
    clearSettings();
}

void TestTutorialWalk::cleanup()
{
    window.reset();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestTutorialWalk::walkTheWholeTutorial()
{
    makeWindow(Language::Russian);
    if (QTest::currentTestFailed())
        return;
    startTutorialOnLaunch(*window, { u"hydrobench"_s });
    QVERIFY(window->tutorialRunning());
    QCOMPARE(tutorial().step(), 0);
    const QList<TutorialStep> &steps = embeddedTutorial();
    const int last = static_cast<int>(steps.size()) - 1;
    for (int page = 0; page <= last; ++page) {
        QCOMPARE(tutorial().step(), page);
        const QString id = steps.at(page).id;
        if (id == u"night-pressure") {
            const QString name = shotName(u"ru"_s);
            screenshot(name + u"-start"_s);
            checkInstructionInView();
            if (QTest::currentTestFailed())
                return;
            act(name, 1);
            if (QTest::currentTestFailed())
                return;
            checkNightPressure();
            screenshot(name + u"-on"_s);
        }
        if (id == u"test-fix") {
            backFromPumpRing();
            if (QTest::currentTestFailed())
                return;
        }
        // A split the learner drags stays while the page's drop solves the unit again.
        const auto *tutorialDock = window->findChild<QDockWidget *>(u"tutorialDock"_s);
        int dragged = -1;
        QSignalSpy solved(&window->simulation(), &Simulation::solved);
        if (id == u"cold-ball-valve") {
            dragTutorialSplit(-100);
            if (QTest::currentTestFailed())
                return;
            dragged = tutorialDock->height();
            solved.clear();
        }
        walkPage(u"ru"_s);
        if (QTest::currentTestFailed())
            return;
        if (dragged >= 0) {
            QVERIFY(!solved.isEmpty());
            QCOMPARE(tutorialDock->height(), dragged);
        }
        checkAfter(id);
        if (QTest::currentTestFailed())
            return;
        if (page == last)
            break;
        goOn(*window, page);
        if (QTest::currentTestFailed())
            return;
    }

    // Finish on the last page ends the tutorial and leaves the unit on the board.
    const QStringList built = board(window->project());
    goOn(*window, last);
    if (QTest::currentTestFailed())
        return;
    QVERIFY(!window->tutorialRunning());
    QVERIFY(Settings::savedTutorialEnded());
    QTRY_VERIFY(!window->findChild<QDockWidget *>(u"tutorialDock"_s));
    QCOMPARE(board(window->project()), built);
    QCOMPARE(window->project().fixtures().size(), 6);
    QCOMPARE(window->project().pipes().size(), 9);
    QVERIFY(window->project().controller());
    screenshot(u"walk-ru-%1-end-finished"_s.arg(last + 1));
}

void TestTutorialWalk::walkSpotChecksKazakhAndEnglish()
{
    for (const Language language : { Language::Kazakh, Language::English }) {
        makeWindow(language);
        if (QTest::currentTestFailed())
            return;
        for (const QString &id : { u"cabinet"_s, u"test-pump"_s, u"test-failed"_s, u"stop"_s }) {
            const int page = pageOf(id);
            QVERIFY2(page >= 0, qPrintable(id));
            window->startTutorial(page);
            QCoreApplication::processEvents(); // the dock's layout is posted
            QCOMPARE(tutorial().step(), page);
            walkPage(languageCode(language));
            if (QTest::currentTestFailed())
                return;
        }
        if (language == Language::Kazakh) {
            checkSealInView(language);
            if (QTest::currentTestFailed())
                return;
        }
        window.reset();
    }
}

QTEST_MAIN(TestTutorialWalk)
#include "tst_tutorialwalk.moc"
