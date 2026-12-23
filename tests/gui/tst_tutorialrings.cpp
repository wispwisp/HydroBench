// SPDX-License-Identifier: GPL-3.0-or-later
// The tutorial's rings: on every page the one thing to do next is ringed, on the board, in the
// palette or on a widget; clicks go through them, and a ringed target comes into view.
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "core/board.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "editorhelpers.h"
#include "screenshot.h"
#include "testsettings.h"
#include "tutorialhelpers.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QImage>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QTabBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidgetItem>

#include <algorithm>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>

using namespace Qt::StringLiterals;

namespace {
// A tabbed dock behind another stays visible, covered: seen is what shows on the screen.
bool seen(const QWidget *widget)
{
    return widget->isVisible() && !widget->visibleRegion().isEmpty();
}

constexpr int kModalTimeout = 5000; // ms
constexpr int kWaitTimeout = 60000; // ms: a wait plays out on the controller's timer
constexpr int kRingReach = 8;       // px, from a ringed widget's edge past its ring

using Kind = TutorialAction::Kind;

// Runs trigger, and clicks Yes on the "Skip the tutorial?" box that shows meanwhile; whether it
// showed. If none shows within kModalTimeout, whatever modal is open is closed.
bool answerSkipYes(const std::function<void()> &trigger)
{
    bool found = false;
    QTimer timer;
    const QDeadlineTimer deadline(kModalTimeout);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *modal = QApplication::activeModalWidget();
        auto *box = qobject_cast<QMessageBox *>(modal);
        if (box && box->objectName() == u"skipTutorialBox") {
            timer.stop();
            found = true;
            QTest::mouseClick(box->button(QMessageBox::Yes), Qt::LeftButton);
        } else if (deadline.hasExpired()) {
            timer.stop();
            if (modal)
                modal->close();
        }
    });
    timer.start(10);
    trigger();
    return found;
}
} // namespace

class TestTutorialRings : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void ringsMarkEachKind_data();
    void ringsMarkEachKind();
    void waitHasNoRing();
    void overlayLetsClicksThrough();
    void overlayRingsFollowTheirTargets();
    void ringsGoWithTheTutorial();
    void ringedTargetIsInView();
    void sameRingsLeaveThePanAlone();
    void ringedWidgetBringsItsDockToTheFront();

private:
    // What the next item's ring marks: a point on the board inside its one ring, which for a port
    // is the scene's port ring, or the one ringed widget; and the palette entry of a part to place.
    struct Expected
    {
        std::optional<QPointF> point;
        bool port = false;
        QWidget *widget = nullptr;
        QString paletteId;
    };

    // startTutorial(page), 0-based; false if no controller came of it.
    [[nodiscard]] bool start(int page);
    [[nodiscard]] Tutorial &tutorial() const { return controller->tutorial(); }
    [[nodiscard]] Expected expected() const;
    // The rings mark what expected() says, and a ring on the board is in view.
    void checkRing();
    [[nodiscard]] QWidget *toolButton(const char *toolBar, const char *action) const;
    [[nodiscard]] QRect inWindow(const QWidget *widget) const;
    // The overlay's rows, at column x, painted in the ring's colour; none if x is outside it.
    [[nodiscard]] QList<int> ringRows(int x) const;
    // Whether the overlay paints a ring just above and just below the rect, in window coordinates.
    [[nodiscard]] bool ringedAt(const QRect &rect) const;
    [[nodiscard]] QPoint scrolled() const;
    void screenshot(const QString &step);
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    PaletteWidget *palette = nullptr;
    TutorialController *controller = nullptr;
};

bool TestTutorialRings::start(int page)
{
    window->startTutorial(page);
    QCoreApplication::processEvents(); // the dock's layout is posted
    controller = window->findChild<TutorialController *>();
    return controller != nullptr;
}

TestTutorialRings::Expected TestTutorialRings::expected() const
{
    const Project &project = window->project();
    const Tutorial &t = tutorial();
    const TutorialAction *item = t.nextAction();
    Expected want;
    if (!item) {
        const bool last = t.step() == t.steps().size() - 1;
        want.widget = named<QWidget>(last ? "tutorialFinishButton" : "tutorialNextButton");
        return want;
    }
    const auto port = [&](const QString &reference) -> std::optional<QPointF> {
        const std::optional<PortRef> ref = t.portRef(reference);
        if (!ref)
            return std::nullopt;
        return project.portPosition(ref->id, ref->port);
    };
    const auto partItem = [&](const QString &reference) {
        return static_cast<const PartItem *>(sceneItem(scene, t.objectId(reference)));
    };
    switch (item->kind) {
    case Kind::Place:
        want.paletteId = item->part;
        if (const std::optional<Spot> spot = t.spot(*item))
            want.point = project.rectIfPlaced(item->part, *spot).center();
        break;
    case Kind::PlaceFixture:
        want.paletteId = item->part;
        want.point = project.fixtureRectIfPlaced(item->part, item->x).center();
        break;
    case Kind::Remove:
        want.point = project.partRect(t.objectId(item->target)).center();
        break;
    case Kind::Reset:
        want.point = project.partRect(t.objectId(u"controller"_s)).center();
        break;
    case Kind::Fault:
        want.point = project.fixtureRect(t.objectId(item->target)).center();
        break;
    case Kind::Pipe:
        if (!scene->pipeTool()) {
            want.widget = toolButton("mainToolBar", "pipeAction");
        } else {
            const bool started = scene->pipeStart() && scene->pipeStart() == t.portRef(item->from);
            want.port = true;
            want.point = port(started ? item->to : item->from);
        }
        break;
    case Kind::Joint: {
        const QString key = t.jointKey(item->from, item->to);
        const std::optional<Joint> joint = project.joint(key);
        if (!joint)
            break;
        if (scene->selectedJointKey() != key) {
            want.point = (joint->from + joint->to) / 2;
        } else if (item->way && joint->way != *item->way) {
            want.widget = named<QWidget>("jointWayCombo");
        } else {
            for (qsizetype n = 0; n < joint->seals.size() && !want.widget; ++n) {
                const Seal &seal = joint->seals.at(n);
                if (seal.kind == SealKind::Nut && seal.sealing != item->nutSealing)
                    want.widget = window->findChild<QWidget *>(u"sealCombo_%1"_s.arg(n));
            }
        }
        break;
    }
    case Kind::Valve:
        if (const PartItem *valve = partItem(item->target))
            want.point = valve->mapToScene(valve->handleTarget(item->outlet).center());
        break;
    case Kind::Switch:
        if (const PartItem *fixture = partItem(item->target))
            want.point = fixture->mapToScene(fixture->buttonTarget().center());
        break;
    case Kind::Mop: {
        const QList<Stretch> floor = window->simulation().floor();
        if (!floor.isEmpty())
            want.point = QPointF((floor.first().left + floor.first().right) / 2,
                                 Board::FloorY - PuddleItem::Height);
        break;
    }
    case Kind::NightPressure:
        want.widget = toolButton("riserToolBar", "nightPressureAction");
        break;
    case Kind::PressureDrop:
        want.widget = toolButton("riserToolBar", "pressureDropAction");
        break;
    case Kind::TestMode:
        want.widget = toolButton("pressureTestToolBar", "pressureTestAction");
        break;
    case Kind::Plug:
        want.widget = named<QWidget>("plugOutletsButton");
        break;
    case Kind::AttachPump:
        if (scene->pumpPickInstruction().isEmpty()) {
            want.widget = named<QWidget>("attachPumpButton");
        } else {
            want.port = true;
            want.point = port(item->target);
        }
        break;
    case Kind::DetachPump:
        want.widget = named<QWidget>("detachPumpButton");
        break;
    case Kind::Stroke:
        want.widget = named<QWidget>("pumpButton");
        break;
    case Kind::Release:
        want.widget = named<QWidget>("releaseButton");
        break;
    case Kind::OpenPartsList:
        want.widget = named<QWidget>("tutorialPartsListButton");
        break;
    case Kind::Wait:
        break;
    }
    return want;
}

void TestTutorialRings::checkRing()
{
    const Expected want = expected();
    const RingTargets got = controller->ringTargets();
    QCOMPARE(sceneRings(*window), got.scene); // laid as worked out
    QCOMPARE(got.paletteId, want.paletteId);
    if (want.widget) {
        QCOMPARE(got.widgets, QList<QWidget *>{ want.widget });
        QVERIFY(got.scene.isEmpty());
        QVERIFY2(seen(want.widget), qPrintable(want.widget->objectName()));
        QTRY_VERIFY2(ringedAt(inWindow(want.widget)), qPrintable(want.widget->objectName()));
        return;
    }
    if (!want.point)
        QFAIL("the item has no target");
    QVERIFY(got.widgets.isEmpty());
    QCOMPARE(got.scene.size(), 1);
    const QRectF ring = got.scene.first();
    QVERIFY2(ring.contains(*want.point),
             qPrintable(
                     u"(%1, %2) is outside the ring"_s.arg(want.point->x()).arg(want.point->y())));
    if (want.port) {
        const qreal radius = EditorScene::PortRingRadius;
        QCOMPARE(ring, QRectF(*want.point - QPointF(radius, radius), QSizeF(2, 2) * radius));
    }
    QVERIFY(fullyVisible(canvas, ring));
}

QWidget *TestTutorialRings::toolButton(const char *toolBar, const char *action) const
{
    auto *bar = named<QToolBar>(toolBar);
    auto *act = named<QAction>(action);
    return bar && act ? bar->widgetForAction(act) : nullptr;
}

QRect TestTutorialRings::inWindow(const QWidget *widget) const
{
    return { widget->mapTo(window.get(), QPoint()), widget->size() };
}

QList<int> TestTutorialRings::ringRows(int x) const
{
    QList<int> rows;
    auto *overlay = named<QWidget>("tutorialRingOverlay");
    if (!overlay)
        return rows;
    const QImage image = overlay->grab().toImage();
    if (x < 0 || x >= image.width())
        return rows;
    for (int y = 0; y < image.height(); ++y) {
        if (image.pixelColor(x, y) == Theme::ringColor())
            rows << y;
    }
    return rows;
}

bool TestTutorialRings::ringedAt(const QRect &rect) const
{
    const QList<int> rows = ringRows(rect.center().x());
    const auto near = [&rows](int from, int to) {
        return std::ranges::any_of(rows, [&](int y) { return y >= from && y <= to; });
    };
    return near(rect.top() - kRingReach, rect.top() - 1)
            && near(rect.bottom() + 1, rect.bottom() + kRingReach);
}

QPoint TestTutorialRings::scrolled() const
{
    return { canvas->horizontalScrollBar()->value(), canvas->verticalScrollBar()->value() };
}

void TestTutorialRings::screenshot(const QString &step)
{
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"tst_tutorialrings"_s, step));
}

void TestTutorialRings::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestTutorialRings::init()
{
    clearSettings();
    Settings::saveLanguage(Language::English);
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = named<CanvasView>("canvasView");
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
    palette = named<PaletteWidget>("paletteTree");
    QVERIFY(palette);
}

void TestTutorialRings::cleanup()
{
    window.reset();
    controller = nullptr;
}

// Each kind on the first page where it is the next learner item, after the items before it on the
// page are done through their rings. A pipe, a joint and the pump's attaching are checked again
// after each gesture: the ring moves on to what the gesture leaves to do.
void TestTutorialRings::ringsMarkEachKind_data()
{
    QTest::addColumn<QString>("page");
    QTest::addColumn<int>("items");                // done first
    QTest::addColumn<int>("gestures");             // within the item, each followed by a check
    QTest::addColumn<std::optional<Kind>>("kind"); // the item checked; nullopt on a done page

    QTest::newRow("next") << u"cabinet"_s << 0 << 0 << std::optional<Kind>();
    QTest::newRow("place") << u"cold-ball-valve"_s << 0 << 0 << std::optional(Kind::Place);
    QTest::newRow("joint") << u"joints"_s << 0 << 1 << std::optional(Kind::Joint);
    QTest::newRow("fixture") << u"kitchen-mixer"_s << 0 << 0 << std::optional(Kind::PlaceFixture);
    QTest::newRow("pipe") << u"kitchen-mixer"_s << 1 << 2 << std::optional(Kind::Pipe);
    QTest::newRow("test-mode") << u"test-mode"_s << 0 << 0 << std::optional(Kind::TestMode);
    QTest::newRow("remove") << u"test-pump"_s << 0 << 0 << std::optional(Kind::Remove);
    QTest::newRow("attach-pump") << u"test-pump"_s << 1 << 1 << std::optional(Kind::AttachPump);
    QTest::newRow("valve") << u"test-outlets"_s << 0 << 0 << std::optional(Kind::Valve);
    QTest::newRow("plug") << u"test-outlets"_s << 3 << 0 << std::optional(Kind::Plug);
    QTest::newRow("stroke") << u"test-failed"_s << 0 << 0 << std::optional(Kind::Stroke);
    QTest::newRow("mop") << u"test-fix"_s << 1 << 0 << std::optional(Kind::Mop);
    QTest::newRow("release") << u"test-fix"_s << 3 << 0 << std::optional(Kind::Release);
    QTest::newRow("detach-pump") << u"test-put-back"_s << 1 << 0 << std::optional(Kind::DetachPump);
    QTest::newRow("switch") << u"water-running"_s << 1 << 0 << std::optional(Kind::Switch);
    QTest::newRow("night-pressure")
            << u"night-pressure"_s << 0 << 0 << std::optional(Kind::NightPressure);
    QTest::newRow("fault") << u"burst-hose"_s << 0 << 0 << std::optional(Kind::Fault);
    QTest::newRow("reset") << u"burst-hose"_s << 3 << 0 << std::optional(Kind::Reset);
    QTest::newRow("pressure-drop")
            << u"pressure-drop"_s << 3 << 0 << std::optional(Kind::PressureDrop);
}

void TestTutorialRings::ringsMarkEachKind()
{
    QFETCH(QString, page);
    QFETCH(int, items);
    QFETCH(int, gestures);
    QFETCH(std::optional<Kind>, kind);
    QVERIFY(start(pageOf(page)));
    for (int i = 0; i < items; ++i) {
        actOnRing(*window);
        if (QTest::currentTestFailed())
            return;
    }
    QTRY_VERIFY_WITH_TIMEOUT(!tutorial().isWaiting(), kWaitTimeout);
    if (kind) {
        QVERIFY(tutorial().nextAction());
        QCOMPARE(tutorial().nextAction()->kind, *kind);
    } else {
        QVERIFY(tutorial().isStepDone());
    }
    const QString tag = QString::fromLatin1(QTest::currentDataTag());
    for (int gesture = 0;; ++gesture) {
        checkRing();
        if (QTest::currentTestFailed())
            return;
        screenshot(gesture == 0 ? tag : u"%1-%2"_s.arg(tag).arg(gesture));
        if (gesture == gestures)
            break;
        gestureOnRing(*window);
        if (QTest::currentTestFailed())
            return;
    }
}

void TestTutorialRings::waitHasNoRing()
{
    QVERIFY(start(pageOf(u"test-failed"_s)));
    actOnRing(*window); // the strokes up to 9 bar: the test's half hour begins
    if (QTest::currentTestFailed())
        return;
    QVERIFY(tutorial().isWaiting());
    const RingTargets rings = controller->ringTargets();
    QVERIFY(rings.scene.isEmpty());
    QVERIFY(rings.widgets.isEmpty());
    QVERIFY(rings.paletteId.isEmpty());
    QVERIFY(sceneRings(*window).isEmpty());
    auto *overlay = named<QWidget>("tutorialRingOverlay");
    QVERIFY(overlay);
    const QImage image = overlay->grab().toImage();
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y) == Theme::ringColor())
                QFAIL(qPrintable(u"a ring shows at (%1, %2)"_s.arg(x).arg(y)));
        }
    }
}

// A click where the overlay covers the ringed button reaches the button.
void TestTutorialRings::overlayLetsClicksThrough()
{
    QVERIFY(start(pageOf(u"test-mode"_s)));
    QWidget *button = toolButton("pressureTestToolBar", "pressureTestAction");
    QVERIFY(button);
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ button });
    auto *overlay = named<QWidget>("tutorialRingOverlay");
    QVERIFY(overlay);
    QVERIFY(overlay->isVisible());
    QWidget *top = nullptr; // the last visible child: painted over the others
    for (QObject *child : window->children()) {
        if (auto *widget = qobject_cast<QWidget *>(child);
            widget && !widget->isWindow() && widget->isVisible())
            top = widget;
    }
    QCOMPARE(top, overlay);
    const QPoint at = button->mapTo(window.get(), button->rect().center());
    QVERIFY(overlay->geometry().contains(at));
    QVERIFY(!window->simulation().isTestMode());
    QTest::mouseClick(window->windowHandle(), Qt::LeftButton, {}, at);
    QVERIFY(window->simulation().isTestMode());
}

// The palette entry's ring follows the palette's scrolling, and Next's the window's size.
void TestTutorialRings::overlayRingsFollowTheirTargets()
{
    QVERIFY(start(pageOf(u"cold-meter"_s)));
    QCOMPARE(controller->ringTargets().paletteId, u"meter"_s);
    const QTreeWidgetItem *meter = paletteItem(palette, u"meter"_s);
    QVERIFY(meter);
    const auto entry = [this, meter] {
        return palette->visualItemRect(meter).translated(
                palette->viewport()->mapTo(window.get(), QPoint()));
    };
    const QRect before = entry();
    QTRY_VERIFY(ringedAt(before));
    wheel(palette->viewport(), palette->viewport()->rect().center(), -120);
    QCoreApplication::processEvents();
    QVERIFY(entry() != before);
    QTRY_VERIFY(ringedAt(entry()));
    QVERIFY(!ringedAt(before));

    QVERIFY(start(pageOf(u"cabinet"_s)));
    auto *next = named<QPushButton>("tutorialNextButton");
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ next });
    const QRect shown = inWindow(next);
    QTRY_VERIFY(ringedAt(shown));
    auto *overlay = named<QWidget>("tutorialRingOverlay");
    QVERIFY(overlay);
    window->resize(window->width() + 160, window->height() + 80);
    QTRY_VERIFY(inWindow(next) != shown);
    QTRY_VERIFY(overlay->geometry().contains(inWindow(next)));
    QTRY_VERIFY(ringedAt(inWindow(next)));
    screenshot(u"next-resized"_s);
}

void TestTutorialRings::ringsGoWithTheTutorial()
{
    QVERIFY(start(pageOf(u"cold-ball-valve"_s)));
    QCOMPARE(sceneRings(*window).size(), 1);
    QVERIFY(named<QWidget>("tutorialRingOverlay"));
    QVERIFY(answerSkipYes([this] {
        QTest::mouseClick(named<QPushButton>("tutorialSkipButton"), Qt::LeftButton);
    }));
    QTRY_VERIFY(!named<QWidget>("tutorialRingOverlay"));
    QVERIFY(!window->tutorialRunning());
    QVERIFY(sceneRings(*window).isEmpty());
}

// The kitchen mixer's spot lies left of the board; its outlet's ring comes into view after the
// learner zoomed in on the top of the board.
void TestTutorialRings::ringedTargetIsInView()
{
    QVERIFY(start(pageOf(u"kitchen-mixer"_s)));
    QCOMPARE(sceneRings(*window).size(), 1);
    QVERIFY(fullyVisible(canvas, sceneRings(*window).first()));
    actOnRing(*window); // the mixer
    if (QTest::currentTestFailed())
        return;
    const TutorialAction *pipe = tutorial().nextAction();
    QVERIFY(pipe && pipe->kind == Kind::Pipe);
    const std::optional<PortRef> outlet = tutorial().portRef(pipe->from);
    if (!outlet)
        QFAIL("the pipe has no outlet");
    const QPointF at = window->project().portPosition(outlet->id, outlet->port);
    const QPoint top = viewportPoint(canvas, QPointF(Board::Width / 2, 0));
    for (int i = 0; i < 5; ++i)
        wheel(canvas->viewport(), top, 120);
    QVERIFY(!fullyVisible(canvas, QRectF(at, QSizeF()).adjusted(-20, -20, 20, 20)));

    gestureOnRing(*window); // the pipe tool
    if (QTest::currentTestFailed())
        return;
    QVERIFY(scene->pipeTool());
    const QList<QRectF> rings = sceneRings(*window);
    QCOMPARE(rings.size(), 1);
    QVERIFY(rings.first().contains(at));
    QVERIFY(fullyVisible(canvas, rings.first()));
    screenshot(u"port"_s);
}

// The pipe tool, refused on this page, re-lays the same rings: the learner's pan stays.
void TestTutorialRings::sameRingsLeaveThePanAlone()
{
    QVERIFY(start(pageOf(u"cold-ball-valve"_s)));
    const QList<QRectF> rings = sceneRings(*window);
    QCOMPARE(rings.size(), 1);
    QVERIFY(fullyVisible(canvas, rings.first()));
    const QPoint from = canvas->viewport()->rect().center();
    mouseDrag(canvas->viewport(), from, from - QPoint(300, 300), Qt::MiddleButton);
    QVERIFY(!fullyVisible(canvas, rings.first()));
    const QPoint panned = scrolled();

    QTest::mouseClick(toolButton("mainToolBar", "pipeAction"), Qt::LeftButton);
    QVERIFY(!scene->pipeTool());
    QCOMPARE(sceneRings(*window), rings);
    QCOMPARE(scrolled(), panned);
}

// Properties and the test's dock share one place. The seal to change is in Properties while the
// test's dock is in front, and the pump's button in the test's dock after.
void TestTutorialRings::ringedWidgetBringsItsDockToTheFront()
{
    const Project &project = window->project();
    QVERIFY(start(pageOf(u"test-fix"_s)));
    auto *testDock = named<QDockWidget>("pressureTestDock");
    auto *properties = named<QDockWidget>("propertiesDock");
    QVERIFY(testDock && properties);
    QVERIFY(window->tabifiedDockWidgets(testDock).contains(properties));
    QVERIFY(seen(testDock));
    QVERIFY(!seen(properties));
    const TutorialAction *seal = tutorial().nextAction();
    QVERIFY(seal && seal->kind == Kind::Joint);

    gestureOnRing(*window); // the planted joint
    if (QTest::currentTestFailed())
        return;
    const QString key = tutorial().jointKey(seal->from, seal->to);
    QCOMPARE(scene->selectedJointKey(), key);
    const std::optional<Joint> joint = project.joint(key);
    if (!joint)
        QFAIL("no such joint");
    const auto nut = std::ranges::find(joint->seals, SealKind::Nut, &Seal::kind);
    QVERIFY(nut != joint->seals.end());
    auto *combo = window->findChild<QComboBox *>(
            u"sealCombo_%1"_s.arg(std::distance(joint->seals.begin(), nut)));
    QVERIFY(combo);
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ combo });
    QVERIFY(seen(properties));
    QVERIFY(!seen(testDock));
    QVERIFY(seen(combo));
    QTRY_VERIFY(ringedAt(inWindow(combo)));
    screenshot(u"seal"_s);

    actOnRing(*window); // the gasket
    if (QTest::currentTestFailed())
        return;
    actOnRing(*window); // the mop
    if (QTest::currentTestFailed())
        return;
    QVERIFY(tutorial().nextAction() && tutorial().nextAction()->kind == Kind::Stroke);
    auto *pump = named<QWidget>("pumpButton");
    QCOMPARE(controller->ringTargets().widgets, QList<QWidget *>{ pump });
    QVERIFY(seen(testDock));
    QVERIFY(seen(pump));
    QTRY_VERIFY(ringedAt(inWindow(pump)));
    screenshot(u"pump"_s);

    // The learner picks the Properties tab: the pump's ring goes with its dock, and comes back.
    QTabBar *tabs = nullptr;
    for (QTabBar *bar : window->findChildren<QTabBar *>()) {
        if (bar->count() == 2 && bar->tabText(0) == properties->windowTitle())
            tabs = bar;
    }
    QVERIFY(tabs);
    const QRect before = inWindow(pump);
    QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(0).center());
    QTRY_VERIFY(!seen(pump));
    QTRY_VERIFY(!ringedAt(before)); // no ring stays where the button was
    QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(1).center());
    QTRY_VERIFY(seen(pump));
    QTRY_VERIFY(ringedAt(inWindow(pump)));
}

QTEST_MAIN(TestTutorialRings)
#include "tst_tutorialrings.moc"
