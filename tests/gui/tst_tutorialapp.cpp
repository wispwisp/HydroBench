// SPDX-License-Identifier: GPL-3.0-or-later
// The tutorial in the window: its dock, its controller as the gate, Back, Next, Skip, Finish, Save,
// the paused clock and its waits, Help → Tutorial, quitting and the languages.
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
#include "app/tutorialtext.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr int kModalTimeout = 5000; // ms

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

// Runs trigger, and callback on the first modal T of that object name that shows meanwhile
// (checked every 10 ms). Returns whether one showed. A modal the callback leaves open is closed;
// if none shows within kModalTimeout, whatever modal is open is closed instead, so a failed check
// cannot hang the test. As in tst_files.
template<typename T>
bool onModal(const std::function<void(T &)> &callback, const std::function<void()> &trigger,
             const char *name)
{
    bool found = false;
    QTimer timer;
    const QDeadlineTimer deadline(kModalTimeout);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *modal = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<T *>(modal);
        if (dialog && dialog->objectName() == QLatin1String(name)) {
            timer.stop();
            found = true;
            callback(*dialog);
            if (dialog->isVisible())
                dialog->close();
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

// Runs trigger, closing every modal dialog that shows meanwhile; whether one showed.
bool opensDialog(const std::function<void()> &trigger)
{
    bool shown = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&shown] {
        if (QWidget *modal = QApplication::activeModalWidget()) {
            shown = true;
            modal->close();
        }
    });
    timer.start(10);
    trigger();
    return shown;
}

// Runs trigger, and clicks the button of that object name on the "Save changes?" question that
// shows meanwhile. Returns whether it showed.
bool answerSaveQuestion(const char *button, const std::function<void()> &trigger)
{
    return onModal<QMessageBox>(
            [&](QMessageBox &box) {
                if (auto *b = box.findChild<QAbstractButton *>(QString::fromLatin1(button)))
                    QTest::mouseClick(b, Qt::LeftButton);
            },
            trigger, "saveChangesBox");
}

// Runs trigger, and clicks the button on the "Skip the tutorial?" question that shows meanwhile,
// once it has checked that No is the default. Returns whether it showed.
bool answerSkipQuestion(QMessageBox::StandardButton button, const std::function<void()> &trigger)
{
    return onModal<QMessageBox>(
            [&](QMessageBox &box) {
                QCOMPARE(box.defaultButton(), box.button(QMessageBox::No));
                if (QAbstractButton *b = box.button(button))
                    QTest::mouseClick(b, Qt::LeftButton);
            },
            trigger, "skipTutorialBox");
}

// QTest::keyClicks handles ASCII; other characters go as key events carrying their text.
void typeText(QWidget *widget, const QString &text)
{
    for (const QChar c : text) {
        if (c.unicode() < 0x80)
            QTest::keyClicks(widget, QString(c));
        else
            QTest::sendKeyEvent(QTest::Click, widget, Qt::Key_unknown, QString(c), Qt::NoModifier);
    }
}

// Types the path into the file dialog's file name field and presses Return, as a user does.
void typeInFileDialog(QFileDialog &dialog, const QString &path)
{
    QVERIFY(QTest::qWaitForWindowActive(&dialog));
    auto *edit = dialog.findChild<QLineEdit *>(u"fileNameEdit"_s);
    QVERIFY(edit && QTest::qWaitFor([edit] { return edit->hasFocus(); }));
    typeText(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

// Whether the label shows all its text: as tall as its wrapped lines, and no word wider than it.
bool showsWhole(const QLabel *label)
{
    if (label->height() < label->heightForWidth(label->width()))
        return false;
    const QFontMetrics metrics(label->font());
    static const QRegularExpression space(u"\\s+"_s);
    const QStringList words = label->text().split(space, Qt::SkipEmptyParts);
    return std::ranges::all_of(words, [&](const QString &word) {
        return metrics.horizontalAdvance(word) <= label->contentsRect().width();
    });
}

QStringList types(const QList<PlacedPart> &parts)
{
    QStringList list;
    for (const PlacedPart &part : parts)
        list << part.type;
    return list;
}
} // namespace

class TestTutorialApp : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void startShowsPageOne();
    void refusalsSayWhy();
    void nextDoesThePageThenGoesOn();
    void backRebuildsThePage();
    void waitPlaysOutAndNextStillWorks();
    void skipAsksAndEnds();
    void skipNoKeepsGoing();
    void skipDuringAWaitStopsTheTimer();
    void finishOnTheStoppingPage();
    void saveOnTheStoppingPageThenFinish();
    void saveRefusedElsewhere();
    void helpTutorialAsksFirst();
    void helpTutorialRestartsWhileRunning();
    void quitDuringTutorialDoesNotAsk();
    void languageSwitchKeepsThePage();
    void nextCancelsAPipeInProgress();
    void backCancelsThePumpPick();
    void pipeToolGoesOffOffThePipes();
    void textsShowWholeInEveryLanguage();

private:
    // startTutorial(page), 0-based; false if no controller came of it.
    [[nodiscard]] bool start(int page);
    [[nodiscard]] Tutorial &tutorial() const { return controller->tutorial(); }
    [[nodiscard]] QString text(const char *label) const;
    [[nodiscard]] QString message() const { return window->statusBar()->currentMessage(); }
    [[nodiscard]] QTimer *waitTimer() const
    {
        return window->findChild<QTimer *>(u"tutorialWaitTimer"_s);
    }
    void click(const char *button);
    void clickToolButton(const char *toolBar, const char *action);
    void clickAt(QPointF scenePos);
    [[nodiscard]] QPointF handleOf(const QString &valve, int outlet) const;
    [[nodiscard]] QPointF buttonOf(const QString &fixture) const;
    // Drags the part from the palette onto the spot, at the centre it would get there.
    void drop(const QString &type, const Spot &spot);
    // Drops the next item's part, which must be a Place, on its spot.
    void dropNext();
    void chooseFromMenu(QMenu *menu, QAction *action);
    void chooseTutorial(); // Help → Tutorial
    void chooseLanguage(const QString &code);
    // Every label of the panel shows whole, and every button the page shows is in the window and
    // as wide as its text.
    void checkTextsShowWhole(bool ending);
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
    QTemporaryDir qtSettings;
};

bool TestTutorialApp::start(int page)
{
    window->startTutorial(page);
    QCoreApplication::processEvents(); // the dock's layout is posted
    controller = window->findChild<TutorialController *>();
    return controller != nullptr;
}

QString TestTutorialApp::text(const char *label) const
{
    const auto *widget = named<QLabel>(label);
    return widget ? widget->text() : QString();
}

void TestTutorialApp::click(const char *button)
{
    auto *widget = named<QPushButton>(button);
    QVERIFY2(widget, button);
    QTest::mouseClick(widget, Qt::LeftButton);
}

void TestTutorialApp::clickToolButton(const char *toolBar, const char *action)
{
    auto *bar = named<QToolBar>(toolBar);
    auto *act = named<QAction>(action);
    QVERIFY(bar && act);
    QTest::mouseClick(bar->widgetForAction(act), Qt::LeftButton);
}

void TestTutorialApp::clickAt(QPointF scenePos)
{
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, scenePos));
}

QPointF TestTutorialApp::handleOf(const QString &valve, int outlet) const
{
    const auto *item = static_cast<const PartItem *>(sceneItem(scene, valve));
    return item ? item->mapToScene(item->handleTarget(outlet).center()) : QPointF();
}

QPointF TestTutorialApp::buttonOf(const QString &fixture) const
{
    const auto *item = static_cast<const PartItem *>(sceneItem(scene, fixture));
    return item ? item->mapToScene(item->buttonTarget().center()) : QPointF();
}

void TestTutorialApp::drop(const QString &type, const Spot &spot)
{
    const QPointF centre = window->project().rectIfPlaced(type, spot).center();
    dropPart(canvas, palette, type, viewportPoint(canvas, centre));
}

void TestTutorialApp::dropNext()
{
    const TutorialAction *action = tutorial().nextAction();
    QVERIFY(action && action->kind == Kind::Place);
    const std::optional<Spot> spot = tutorial().spot(*action);
    if (!spot)
        QFAIL("the next item has no spot");
    drop(action->part, *spot);
}

void TestTutorialApp::chooseFromMenu(QMenu *menu, QAction *action)
{
    QVERIFY(menu && action);
    // A menu that opens under the pointer ignores a click until the pointer has moved well away
    // from where it opened, and the pointer may still rest on the item from an earlier choice.
    QTest::mouseMove(window.get(), window->rect().center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
}

void TestTutorialApp::chooseTutorial()
{
    chooseFromMenu(named<QMenu>("helpMenu"), named<QAction>("tutorialAction"));
}

void TestTutorialApp::chooseLanguage(const QString &code)
{
    chooseFromMenu(named<QMenu>("languageMenu"),
                   window->findChild<QAction *>(u"languageAction_"_s + code));
}

void TestTutorialApp::checkTextsShowWhole(bool ending)
{
    for (const char *name : { "tutorialStepLabel", "tutorialTitleLabel", "tutorialTextLabel",
                              "tutorialInstructionLabel" }) {
        const auto *label = named<QLabel>(name);
        QVERIFY2(label, name);
        // The relayouts after new texts are posted, and a scroll bar that comes narrows them again.
        QTRY_VERIFY2(showsWhole(label), name);
    }
    QList<const char *> shown{ "tutorialBackButton", "tutorialNextButton", "tutorialSkipButton" };
    if (ending)
        shown << "tutorialFinishButton" << "tutorialSaveButton";
    for (const char *name : shown) {
        const auto *button = named<QPushButton>(name);
        QVERIFY2(button && button->isVisible(), name);
        QVERIFY2(button->width() >= button->sizeHint().width(), name);
        const QRect inWindow(button->mapTo(window.get(), QPoint()), button->size());
        QVERIFY2(window->rect().contains(inWindow), name);
    }
}

void TestTutorialApp::screenshot(const QString &step)
{
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"tst_tutorialapp"_s, step));
}

void TestTutorialApp::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestTutorialApp::init()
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

// Also when a test fails midway, the next one starts in English and in the dark theme.
void TestTutorialApp::cleanup()
{
    window.reset();
    controller = nullptr;
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestTutorialApp::startShowsPageOne()
{
    QVERIFY(!window->tutorialRunning());
    QVERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(start(0));
    QVERIFY(window->tutorialRunning());
    auto *dock = named<QDockWidget>("tutorialDock");
    QVERIFY(dock && dock->isVisible());
    QCOMPARE(dock->windowTitle(), u"Tutorial"_s);
    QVERIFY(!(dock->features() & QDockWidget::DockWidgetClosable));
    QCOMPARE(window->dockWidgetArea(dock), Qt::RightDockWidgetArea);
    QVERIFY(dock->geometry().bottom() <= named<QDockWidget>("propertiesDock")->geometry().top());
    QCOMPARE(text("tutorialStepLabel"), u"Page 1 of 24"_s);
    QCOMPARE(text("tutorialTitleLabel"), embeddedTutorial().at(0).title);
    QCOMPARE(text("tutorialTextLabel"), embeddedTutorial().at(0).text);
    QCOMPARE(text("tutorialInstructionLabel"), u"Done. Press Next to go on."_s);
    QVERIFY(named<QLabel>("tutorialInstructionLabel")->font().bold());
    QVERIFY(!named<QPushButton>("tutorialBackButton")->isEnabled());
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), u"Next"_s);
    QVERIFY(named<QPushButton>("tutorialNextButton")->isVisible());
    QVERIFY(!named<QPushButton>("tutorialFinishButton")->isVisible());
    QVERIFY(!named<QPushButton>("tutorialSaveButton")->isVisible());
    QVERIFY(named<QPushButton>("tutorialSkipButton")->isFlat());
    QVERIFY(named<QAction>("pauseAction")->isChecked());
    QVERIFY(!named<QTimer>("simulationTimer")->isActive());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
    screenshot(u"page1"_s);
}

void TestTutorialApp::refusalsSayWhy()
{
    Project &project = window->project();
    const Catalog &catalog = project.catalog();
    QVERIFY(start(pageOf(u"cold-ball-valve"_s)));
    const TutorialAction *next = tutorial().nextAction();
    QVERIFY(next);
    const std::optional<Spot> spot = tutorial().spot(*next);
    if (!spot)
        QFAIL("the ball valve has no spot");
    const QString instruction = controller->instruction();
    QVERIFY(!instruction.isEmpty());

    // A check valve where the ball valve goes: the wrong part (ruling R7).
    drop(u"check-valve"_s, *spot);
    QVERIFY(project.partIds().isEmpty());
    QCOMPARE(message(), refusalText({ Refusal::Reason::WrongPlace }, instruction, catalog));
    QCOMPARE(message(), u"Not there, or not that part: "_s + instruction);
    screenshot(u"refusal"_s);

    // Something to undo: the learner places the valve.
    drop(u"ball-valve"_s, *spot);
    QCOMPARE(project.partIds().size(), 1);
    QVERIFY(named<QAction>("undoAction")->isEnabled());
    const QString locked = refusalText({ Refusal::Reason::Locked }, {}, catalog);
    QCOMPARE(locked, u"Not during the tutorial: finish or skip it first."_s);
    for (const Qt::Key key : { Qt::Key_Z, Qt::Key_N, Qt::Key_O }) {
        window->statusBar()->clearMessage();
        QVERIFY(!opensDialog([&] { QTest::keyClick(window.get(), key, Qt::ControlModifier); }));
        QCOMPARE(message(), locked);
        QCOMPARE(project.partIds().size(), 1);
        QVERIFY(window->tutorialRunning());
    }

    // The tutorial runs the clock.
    clickToolButton("simulationToolBar", "speed10Action");
    QCOMPARE(message(), refusalText({ Refusal::Reason::Clock }, {}, catalog));
    QCOMPARE(message(),
             u"The tutorial runs the clock itself: time moves only while a page waits."_s);
    QVERIFY(named<QAction>("pauseAction")->isChecked());
    QVERIFY(!named<QAction>("speed10Action")->isChecked());
}

void TestTutorialApp::nextDoesThePageThenGoesOn()
{
    Project &project = window->project();
    const int page = pageOf(u"cold-ball-valve"_s);
    QVERIFY(start(page));
    QVERIFY(project.partIds().isEmpty());
    QVERIFY(!tutorial().isStepDone());
    QCOMPARE(text("tutorialStepLabel"), u"Page 2 of 24"_s);
    QVERIFY(named<QPushButton>("tutorialBackButton")->isEnabled());

    click("tutorialNextButton");
    QCOMPARE(tutorial().step(), page);
    QVERIFY(tutorial().isStepDone());
    QCOMPARE(project.partIds().size(), 1);
    QCOMPARE(project.designation(project.partIds().first()), u"BV1"_s);
    QCOMPARE(text("tutorialInstructionLabel"), u"Done. Press Next to go on."_s);

    click("tutorialNextButton");
    QCOMPARE(tutorial().step(), pageOf(u"cold-motorized-valve"_s));
    QCOMPARE(text("tutorialStepLabel"), u"Page 3 of 24"_s);
    QCOMPARE(text("tutorialTitleLabel"), embeddedTutorial().at(page + 1).title);
    QVERIFY(text("tutorialInstructionLabel").contains(u"BV1"_s)); // below it
}

void TestTutorialApp::backRebuildsThePage()
{
    Project &project = window->project();
    QVERIFY(start(pageOf(u"cold-meter"_s)));
    dropNext();
    QVERIFY(tutorial().isStepDone());
    QCOMPARE(types(project.lineParts(Line::Cold)),
             (QStringList{ u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s }));
    QCOMPARE(window->undoStack().count(), 1);

    click("tutorialBackButton");
    QCOMPARE(tutorial().step(), pageOf(u"cold-strainer"_s));
    QCOMPARE(types(project.lineParts(Line::Cold)),
             (QStringList{ u"ball-valve"_s, u"motorized-valve"_s }));
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(!tutorial().isStepDone());
}

void TestTutorialApp::waitPlaysOutAndNextStillWorks()
{
    Simulation &simulation = window->simulation();
    const int page = pageOf(u"water-running"_s);
    QVERIFY(start(page));
    const QString section = tutorial().objectId(u"cold:manifold-3#1"_s);
    const QString mixer = tutorial().objectId(u"fixture:kitchen-mixer"_s);
    clickAt(handleOf(section, 1));
    QVERIFY(simulation.isOpen(section, 1));
    QVERIFY(!waitTimer() || !waitTimer()->isActive());
    clickAt(buttonOf(mixer));
    QVERIFY(simulation.isOn(mixer));
    QVERIFY(tutorial().isWaiting());
    QVERIFY(waitTimer() && waitTimer()->isActive());
    const double before = simulation.elapsed();
    screenshot(u"wait"_s);

    // The wait plays out on its own, a minute of simulated time.
    QTRY_VERIFY_WITH_TIMEOUT(!tutorial().isWaiting(), 5000);
    QCOMPARE(simulation.elapsed() - before, 60.0);
    QVERIFY(!waitTimer()->isActive());
    QVERIFY(simulation.isOpen(section, 2)); // the items after it ran

    // Next during the wait does the rest of the page at once. An earlier page with a wait
    // replays faster than this one.
    QVERIFY(start(pageOf(u"test-failed"_s)));
    auto *pump = named<QPushButton>("pumpButton");
    QVERIFY(pump && pump->isVisible());
    for (int i = 0; i < TutorialMaxRepeats && !tutorial().isWaiting(); ++i)
        QTest::mouseClick(pump, Qt::LeftButton);
    QVERIFY(tutorial().isWaiting());
    QVERIFY(waitTimer()->isActive());
    QVERIFY(simulation.testStage() != TestStage::Done);
    click("tutorialNextButton");
    QVERIFY(tutorial().isStepDone());
    QVERIFY(!waitTimer()->isActive());
    QCOMPARE(simulation.testStage(), TestStage::Done);
    // A stray stroke on the done page, which has a result: the refusal points at Next.
    window->statusBar()->clearMessage();
    QTest::mouseClick(pump, Qt::LeftButton);
    QCOMPARE(message(), u"Not now: Done. Press Next to go on."_s);
}

void TestTutorialApp::skipAsksAndEnds()
{
    Project &project = window->project();
    QVERIFY(start(pageOf(u"cold-meter"_s)));
    QCOMPARE(project.lineParts(Line::Cold).size(), 3);
    QVERIFY(answerSkipQuestion(QMessageBox::Yes, [this] { click("tutorialSkipButton"); }));
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(!window->tutorialRunning());
    QVERIFY(!window->findChild<TutorialController *>());
    QVERIFY(named<QAction>("speed1Action")->isChecked());
    QVERIFY(named<QTimer>("simulationTimer")->isActive());
    QCOMPARE(project.lineParts(Line::Cold).size(), 3); // the unit stays
    QVERIFY(!window->undoStack().isClean());
    QCOMPARE(window->undoStack().count(), 0);
    // No gate: a part the tutorial didn't expect goes in.
    drop(u"check-valve"_s, { .line = Line::Cold, .index = 3 });
    QCOMPARE(project.lineParts(Line::Cold).size(), 4);
}

void TestTutorialApp::skipNoKeepsGoing()
{
    const int page = pageOf(u"cold-meter"_s);
    QVERIFY(start(page));
    QVERIFY(answerSkipQuestion(QMessageBox::No, [this] { click("tutorialSkipButton"); }));
    QCoreApplication::processEvents();
    QVERIFY(window->tutorialRunning());
    QVERIFY(named<QDockWidget>("tutorialDock"));
    QCOMPARE(tutorial().step(), page);
    QVERIFY(named<QAction>("pauseAction")->isChecked());
}

// Simulated time moves only while the tutorial runs a wait; once it ends, no wait steps it.
void TestTutorialApp::skipDuringAWaitStopsTheTimer()
{
    Simulation &simulation = window->simulation();
    QVERIFY(start(pageOf(u"test-failed"_s)));
    auto *pump = named<QPushButton>("pumpButton");
    QVERIFY(pump && pump->isVisible());
    for (int i = 0; i < TutorialMaxRepeats && !tutorial().isWaiting(); ++i)
        QTest::mouseClick(pump, Qt::LeftButton);
    QVERIFY(tutorial().isWaiting());
    QVERIFY(waitTimer() && waitTimer()->isActive());

    QVERIFY(answerSkipQuestion(QMessageBox::Yes, [this] { click("tutorialSkipButton"); }));
    QTRY_VERIFY(!waitTimer());
    QVERIFY(!window->tutorialRunning());
    // The end starts the clock at ×1; paused, nothing may move time.
    clickToolButton("simulationToolBar", "pauseAction");
    const double elapsed = simulation.elapsed();
    QTest::qWait(200);
    QCOMPARE(simulation.elapsed(), elapsed);
}

void TestTutorialApp::finishOnTheStoppingPage()
{
    Project &project = window->project();
    QVERIFY(start(pageOf(u"stop"_s)));
    QCOMPARE(text("tutorialStepLabel"), u"Page 24 of 24"_s);
    // The replay showed the test's dock and hid it again; the tutorial's dock keeps the most room.
    QVERIFY(named<QDockWidget>("tutorialDock")->height()
            > named<QDockWidget>("propertiesDock")->height());
    auto *finish = named<QPushButton>("tutorialFinishButton");
    QVERIFY(finish && finish->isVisible());
    QCOMPARE(finish->text(), u"Finish"_s);
    QVERIFY(named<QPushButton>("tutorialSaveButton")->isVisible());
    QCOMPARE(named<QPushButton>("tutorialSaveButton")->text(), u"Save…"_s);
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), u"See what can go wrong"_s);
    const QStringList parts = project.partIds();
    QVERIFY(!parts.isEmpty());
    QCOMPARE(project.fixtures().size(), 6);
    screenshot(u"stop"_s);

    QTest::mouseClick(finish, Qt::LeftButton);
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(!window->tutorialRunning());
    QCOMPARE(project.partIds(), parts);
    QCOMPARE(project.fixtures().size(), 6);
    QVERIFY(!window->undoStack().isClean());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(window->windowTitle(), u"Untitled* — HydroBench"_s);
    QVERIFY(named<QAction>("speed1Action")->isChecked());
    screenshot(u"finished"_s);
}

void TestTutorialApp::saveOnTheStoppingPageThenFinish()
{
    QVERIFY(start(pageOf(u"stop"_s)));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"unit.hydro"_s);
    const bool opened = onModal<QFileDialog>([&](QFileDialog &d) { typeInFileDialog(d, path); },
                                             [this] { click("tutorialSaveButton"); }, "saveDialog");
    QVERIFY(opened);
    QVERIFY(QFileInfo::exists(path));
    QVERIFY(window->tutorialRunning()); // saving doesn't end it
    QVERIFY(controller->savedHere());

    click("tutorialFinishButton");
    QTRY_VERIFY(!named<QDockWidget>("tutorialDock"));
    QVERIFY(window->undoStack().isClean());
    QCOMPARE(window->filePath(), path);
    QCOMPARE(window->windowTitle(), u"unit.hydro — HydroBench"_s);
}

void TestTutorialApp::saveRefusedElsewhere()
{
    QVERIFY(start(pageOf(u"cold-meter"_s)));
    window->statusBar()->clearMessage();
    QVERIFY(!opensDialog([&] { QTest::keyClick(window.get(), Qt::Key_S, Qt::ControlModifier); }));
    QCOMPARE(message(), u"Not during the tutorial: finish or skip it first."_s);
    QVERIFY(window->filePath().isEmpty());
    QVERIFY(window->tutorialRunning());
}

void TestTutorialApp::helpTutorialAsksFirst()
{
    Project &project = window->project();
    drop(u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    QCOMPARE(project.partIds().size(), 1);
    QVERIFY(!window->undoStack().isClean());
    QVERIFY(!window->tutorialRunning());

    QVERIFY(answerSaveQuestion("saveChangesCancel", [this] { chooseTutorial(); }));
    QVERIFY(!window->tutorialRunning());
    QCOMPARE(project.partIds().size(), 1);

    QVERIFY(answerSaveQuestion("saveChangesDiscard", [this] { chooseTutorial(); }));
    QVERIFY(window->tutorialRunning());
    controller = window->findChild<TutorialController *>();
    QVERIFY(controller);
    QCOMPARE(tutorial().step(), 0);
    QCOMPARE(text("tutorialStepLabel"), u"Page 1 of 24"_s);
    QVERIFY(project.partIds().isEmpty());
}

void TestTutorialApp::helpTutorialRestartsWhileRunning()
{
    Project &project = window->project();
    QVERIFY(start(pageOf(u"cold-meter"_s)));
    dropNext();
    QVERIFY(!window->undoStack().isClean());
    QVERIFY(!opensDialog([this] { chooseTutorial(); }));
    QVERIFY(window->tutorialRunning());
    QCOMPARE(tutorial().step(), 0);
    QCOMPARE(text("tutorialStepLabel"), u"Page 1 of 24"_s);
    QVERIFY(project.partIds().isEmpty());
}

void TestTutorialApp::quitDuringTutorialDoesNotAsk()
{
    QVERIFY(start(pageOf(u"cold-ball-valve"_s)));
    dropNext();
    QCOMPARE(window->project().partIds().size(), 1);
    QVERIFY(!window->undoStack().isClean());
    bool closed = false;
    const bool asked = onModal<QMessageBox>([](QMessageBox &) {}, [&] { closed = window->close(); },
                                            "saveChangesBox");
    QVERIFY(!asked);
    QVERIFY(closed);
}

void TestTutorialApp::languageSwitchKeepsThePage()
{
    const int page = pageOf(u"cold-meter"_s);
    QVERIFY(start(page));
    chooseLanguage(u"ru"_s);
    QCOMPARE(currentLanguage(), Language::Russian);
    QCOMPARE(tutorial().step(), page);
    const TutorialStep &step = embeddedTutorial().at(page);
    QCOMPARE(text("tutorialTitleLabel"), tutorialText(step.title));
    QCOMPARE(text("tutorialTitleLabel"),
             QCoreApplication::translate("Tutorial", step.title.toUtf8().constData()));
    QVERIFY(text("tutorialTitleLabel") != step.title);
    QCOMPARE(text("tutorialStepLabel"), u"Страница 5 из 24"_s);
    QCOMPARE(named<QPushButton>("tutorialNextButton")->text(), u"Далее"_s);
    QVERIFY2(text("tutorialInstructionLabel").startsWith(u"Перетащите"_s),
             qPrintable(text("tutorialInstructionLabel")));
    QCOMPARE(named<QDockWidget>("tutorialDock")->windowTitle(), u"Обучение"_s);
    QCOMPARE(named<QAction>("tutorialAction")->text(), u"Обучение"_s);
    screenshot(u"ru"_s);
}

void TestTutorialApp::nextCancelsAPipeInProgress()
{
    Project &project = window->project();
    QVERIFY(start(pageOf(u"kitchen-mixer"_s)));
    const TutorialAction *next = tutorial().nextAction();
    QVERIFY(next && next->kind == Kind::PlaceFixture);
    const QPointF centre = project.fixtureRectIfPlaced(next->part, next->x).center();
    dropPart(canvas, palette, next->part, viewportPoint(canvas, centre));
    QCOMPARE(project.fixtures().size(), 1);
    next = tutorial().nextAction();
    QVERIFY(next && next->kind == Kind::Pipe);

    clickToolButton("mainToolBar", "pipeAction");
    QVERIFY(scene->pipeTool());
    const std::optional<PortRef> outlet = tutorial().portRef(next->from);
    if (!outlet)
        QFAIL("the pipe has no outlet");
    clickAt(project.portPosition(outlet->id, outlet->port));
    QCOMPARE(scene->pipeStart(), outlet);

    click("tutorialNextButton");
    QVERIFY(!scene->pipeStart());
    QVERIFY(tutorial().isStepDone());
    QCOMPARE(project.pipes().size(), 9);
}

void TestTutorialApp::backCancelsThePumpPick()
{
    Project &project = window->project();
    QVERIFY(start(pageOf(u"test-pump"_s)));
    auto *testDock = named<QDockWidget>("pressureTestDock");
    QVERIFY(testDock && testDock->isVisible());
    QVERIFY(named<QDockWidget>("tutorialDock")->geometry().bottom() <= testDock->geometry().top());
    QVERIFY(window->tabifiedDockWidgets(testDock).contains(named<QDockWidget>("propertiesDock")));
    // The learner takes the gauge off its tee: a click selects it, Delete removes it.
    const QString gauge = tutorial().objectId(u"hot:tee#1/side"_s);
    QVERIFY(!gauge.isEmpty());
    clickAt(project.partRect(gauge).center());
    QCOMPARE(scene->selectedPartId(), gauge);
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.part(gauge));
    QVERIFY(tutorial().nextAction() && tutorial().nextAction()->kind == Kind::AttachPump);

    QSignalSpy pick(scene, &EditorScene::pumpPickChanged);
    click("attachPumpButton");
    QCOMPARE(pick.size(), 1);
    QCOMPARE(pick.last().first().toBool(), true);

    click("tutorialBackButton");
    QCOMPARE(pick.size(), 2);
    QCOMPARE(pick.last().first().toBool(), false);
    QCOMPARE(tutorial().step(), pageOf(u"test-mode"_s));
    QVERIFY(!window->simulation().pump());
}

// With the tool on, a click on a valve or a fixture switches nothing: it goes off where the next
// item isn't a pipe, and the status bar says what to do instead.
void TestTutorialApp::pipeToolGoesOffOffThePipes()
{
    QVERIFY(start(pageOf(u"kitchen-mixer"_s)));
    clickToolButton("mainToolBar", "pipeAction");
    QVERIFY(!scene->pipeTool());
    QVERIFY(!named<QAction>("pipeAction")->isChecked());
    QCOMPARE(message(),
             refusalText({ Refusal::Reason::NotNow }, controller->instruction(),
                         window->project().catalog()));
    QVERIFY(message().startsWith(u"Not now: "_s));

    // The page done, the tool may stay on; the next page turns it off.
    click("tutorialNextButton");
    QVERIFY(tutorial().isStepDone());
    clickToolButton("mainToolBar", "pipeAction");
    QVERIFY(scene->pipeTool());
    click("tutorialNextButton");
    QCOMPARE(tutorial().step(), pageOf(u"test-mode"_s));
    QVERIFY(!scene->pipeTool());
}

void TestTutorialApp::textsShowWholeInEveryLanguage()
{
    window->resize(1024, 700);
    for (const QString &id : { u"cabinet"_s, u"test-fix"_s, u"stop"_s }) {
        const int page = pageOf(id);
        QVERIFY(start(page));
        for (const QString &code : { u"ru"_s, u"kk"_s, u"en"_s }) {
            chooseLanguage(code);
            QCOMPARE(window->size(), QSize(1024, 700));
            checkTextsShowWhole(embeddedTutorial().at(page).ending);
            if (QTest::currentTestFailed())
                return;
            screenshot(u"%1-%2"_s.arg(id, code));
        }
    }
}

QTEST_MAIN(TestTutorialApp)
#include "tst_tutorialapp.moc"
