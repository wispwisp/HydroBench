// SPDX-License-Identifier: GPL-3.0-or-later
// The tutorial at launch: where it starts, what it remembers and when it stays out of the way.
#include "app/appsetup.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/tutorial.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDeadlineTimer>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr int kModalTimeout = 5000; // ms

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

// Runs trigger, and callback on the first modal of that object name (any, if name is null) that
// shows meanwhile. A modal
// the callback leaves open is closed; if none shows in time, whatever modal is open is closed, so
// a failed check cannot hang the test. Returns whether one showed.
bool onModal(const std::function<void(QDialog &)> &callback, const std::function<void()> &trigger,
             const char *name)
{
    bool found = false;
    QTimer timer;
    const QDeadlineTimer deadline(kModalTimeout);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *modal = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<QDialog *>(modal);
        if (dialog && (!name || dialog->objectName() == QLatin1String(name))) {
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
} // namespace

class TestTutorialLaunch : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void progressIsSaved();
    void launchResumesAtTheSavedPage();
    void resumeOutOfRangeStartsOver();
    void launchStartsWhenNeverEnded();
    void launchDoesNothingWhenEnded();
    void launchWithAFileWaits();
    void anEmptyArgumentIsNoFile();
    void firstLaunchOpensTheTutorial();
    void helpTutorialClearsEnded();
    void quitKeepsThePage();
    void endingTwiceIsHarmless();

private:
    void makeWindow();
    [[nodiscard]] QString text(const char *label) const;
    [[nodiscard]] QStringList launchArguments() const { return { u"hydrobench"_s }; }
    void screenshot(const QString &step);

    std::unique_ptr<MainWindow> window;
    QTemporaryDir folder;
};

void TestTutorialLaunch::makeWindow()
{
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
}

QString TestTutorialLaunch::text(const char *label) const
{
    const auto *widget = window->findChild<QLabel *>(QString::fromLatin1(label));
    return widget ? widget->text() : QString();
}

void TestTutorialLaunch::screenshot(const QString &step)
{
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*window, u"tst_tutoriallaunch"_s, step));
}

void TestTutorialLaunch::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestTutorialLaunch::init()
{
    clearSettings();
    Settings::saveLanguage(Language::English);
}

void TestTutorialLaunch::cleanup()
{
    window.reset();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestTutorialLaunch::progressIsSaved()
{
    makeWindow();
    window->startTutorial(0);
    QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(0));
    auto *next = window->findChild<QPushButton *>(u"tutorialNextButton"_s);
    QVERIFY(next);
    QTest::mouseClick(next, Qt::LeftButton);
    QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(1));

    auto *skip = window->findChild<QPushButton *>(u"tutorialSkipButton"_s);
    QVERIFY(skip);
    QVERIFY(onModal(
            [](QDialog &box) {
                auto *yes = qobject_cast<QMessageBox *>(&box)->button(QMessageBox::Yes);
                QTest::mouseClick(yes, Qt::LeftButton);
            },
            [&] { QTest::mouseClick(skip, Qt::LeftButton); }, "skipTutorialBox"));
    QVERIFY(!window->tutorialRunning());
    QCOMPARE(Settings::savedTutorialStep(), std::nullopt);
    QVERIFY(Settings::savedTutorialEnded());
}

void TestTutorialLaunch::launchResumesAtTheSavedPage()
{
    const int page = pageOf(u"cold-meter"_s);
    QCOMPARE(page, 4);
    Settings::saveTutorialStep(page);
    makeWindow();
    startTutorialOnLaunch(*window, launchArguments());
    QVERIFY(window->tutorialRunning());
    QCOMPARE(window->findChild<TutorialController *>()->tutorial().step(), page);
    QCOMPARE(text("tutorialStepLabel"), u"Page 5 of 24"_s);
    screenshot(u"resume"_s);
}

void TestTutorialLaunch::resumeOutOfRangeStartsOver()
{
    for (const int step : { 999, -3 }) {
        Settings::saveTutorialStep(step);
        makeWindow();
        startTutorialOnLaunch(*window, launchArguments());
        QVERIFY(window->tutorialRunning());
        QCOMPARE(window->findChild<TutorialController *>()->tutorial().step(), 0);
        QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(0));
        window.reset();
    }
}

void TestTutorialLaunch::launchStartsWhenNeverEnded()
{
    makeWindow();
    startTutorialOnLaunch(*window, launchArguments());
    QVERIFY(window->tutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), u"Page 1 of 24"_s);
}

void TestTutorialLaunch::launchDoesNothingWhenEnded()
{
    Settings::saveTutorialEnded(true);
    QVERIFY(Settings::savedTutorialEnded());
    makeWindow();
    startTutorialOnLaunch(*window, launchArguments());
    QVERIFY(!window->tutorialRunning());
}

void TestTutorialLaunch::launchWithAFileWaits()
{
    Settings::saveTutorialStep(3);
    makeWindow();
    Project snapshot(window->project().catalog());
    snapshot.addPart(partFromType(*snapshot.catalog().part(u"ball-valve"_s)), {});
    const QString path = folder.filePath(u"unit.hydro"_s);
    QString error;
    QVERIFY2(saveProject(path, snapshot, error), qPrintable(error));

    const QStringList arguments = launchArguments() << path;
    openFileOnLaunch(*window, arguments);
    startTutorialOnLaunch(*window, arguments);
    QVERIFY(!window->tutorialRunning());
    QCOMPARE(window->project().partIds().size(), 1);
    QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(3));
    QVERIFY(!Settings::savedTutorialEnded());
    screenshot(u"file"_s);
}

// As a plain launch: nothing to open, so the tutorial starts.
void TestTutorialLaunch::anEmptyArgumentIsNoFile()
{
    makeWindow();
    const QStringList arguments = launchArguments() << QString();
    openFileOnLaunch(*window, arguments);
    startTutorialOnLaunch(*window, arguments);
    QVERIFY(window->tutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), u"Page 1 of 24"_s);
}

void TestTutorialLaunch::firstLaunchOpensTheTutorial()
{
    clearSettings();
    QVERIFY(!Settings::savedLanguage());
    QVERIFY(onModal(
            [](QDialog &dialog) {
                auto *english = dialog.findChild<QAbstractButton *>(u"languageButton_en"_s);
                QVERIFY(english);
                QTest::mouseClick(english, Qt::LeftButton);
            },
            [] { askLanguageOnFirstLaunch(); }, nullptr));
    QCOMPARE(Settings::savedLanguage(), std::optional<Language>(Language::English));
    makeWindow();
    startTutorialOnLaunch(*window, launchArguments());
    QVERIFY(window->tutorialRunning());
    QCOMPARE(text("tutorialStepLabel"), u"Page 1 of 24"_s);
    screenshot(u"first-launch"_s);
}

void TestTutorialLaunch::helpTutorialClearsEnded()
{
    Settings::saveTutorialEnded(true);
    QVERIFY(Settings::savedTutorialEnded());
    makeWindow();
    auto *menu = window->findChild<QMenu *>(u"helpMenu"_s);
    auto *action = window->findChild<QAction *>(u"tutorialAction"_s);
    QVERIFY(menu && action);
    QTest::mouseMove(window.get(), window->rect().center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
    QVERIFY(window->tutorialRunning());
    QVERIFY(!Settings::savedTutorialEnded());
}

void TestTutorialLaunch::quitKeepsThePage()
{
    makeWindow();
    window->startTutorial(2);
    QVERIFY(window->close());
    window.reset();
    QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(2));
    QVERIFY(!Settings::savedTutorialEnded());
}

void TestTutorialLaunch::endingTwiceIsHarmless()
{
    makeWindow();
    window->startTutorial(2);
    window->endTutorial();
    QVERIFY(!window->tutorialRunning());
    // A second end, as a queued Finish after a Skip would give.
    Settings::saveTutorialStep(7);
    Settings::saveTutorialEnded(false);
    window->endTutorial();
    QVERIFY(!window->tutorialRunning());
    QCOMPARE(Settings::savedTutorialStep(), std::optional<int>(7));
    QVERIFY(!Settings::savedTutorialEnded());
}

QTEST_MAIN(TestTutorialLaunch)
#include "tst_tutoriallaunch.moc"
