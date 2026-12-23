// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/propertiespanel.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "designcompare.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDeadlineTimer>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <array>
#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr int kModalTimeout = 5000; // ms

// Runs trigger, and callback on the first modal T that shows meanwhile (checked every 10 ms).
// Returns whether one showed. A modal the callback leaves open is closed; if none shows within
// kModalTimeout, whatever modal is open is closed instead, so a failed check cannot hang the test.
// With a name, only a modal of that object name counts, so that nested calls for different boxes
// don't take each other's.
template<typename T>
bool onModal(const std::function<void(T &)> &callback, const std::function<void()> &trigger,
             const char *name = nullptr)
{
    bool found = false;
    QTimer timer;
    const QDeadlineTimer deadline(kModalTimeout);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *modal = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<T *>(modal);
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

// Runs trigger, and clicks the button of that object name on the "Save changes?" question that
// shows meanwhile; text, if given, gets the question's text. Returns whether it showed.
bool answerQuestion(const char *button, const std::function<void()> &trigger,
                    QString *text = nullptr)
{
    return onModal<QMessageBox>(
            [&](QMessageBox &box) {
                if (text)
                    *text = box.text();
                if (auto *b = box.findChild<QAbstractButton *>(QString::fromLatin1(button)))
                    QTest::mouseClick(b, Qt::LeftButton);
            },
            trigger, "saveChangesBox");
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

// The file name field once the dialog is the active window and the field has the focus, as for a
// user; nullptr if that doesn't happen.
QLineEdit *fileNameField(QFileDialog &dialog)
{
    if (!QTest::qWaitForWindowActive(&dialog))
        return nullptr;
    auto *edit = dialog.findChild<QLineEdit *>(u"fileNameEdit"_s);
    return edit && QTest::qWaitFor([&] { return edit->hasFocus(); }) ? edit : nullptr;
}

// Types path into the file dialog's file name field and presses Return.
void typeInFileDialog(QFileDialog &dialog, const QString &path)
{
    QLineEdit *edit = fileNameField(dialog);
    QVERIFY(edit);
    typeText(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeAll(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// A cold line of a ball valve and a meter, and a manifold-2 with a cap and a washing machine on
// its outlet 1; with withSecond, a toilet cistern on outlet 2 too.
void buildUnit(Project &project, bool withSecond = false)
{
    addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
    addPart(project, u"meter"_s, { .line = Line::Cold, .index = 1 });
    const QString section = addPart(project, u"manifold-2"_s, { .line = Line::Cold, .index = 0 });
    addPart(project, u"manifold-cap"_s, { .line = Line::Cold });
    const QString machine = project.addFixture({ {}, u"washing-machine"_s, 610 });
    project.addPipe({ {}, { section, u"outlet-1"_s }, { machine, u"cold"_s }, u"ppr-20"_s, 8 });
    if (withSecond) {
        const QString cistern = project.addFixture({ {}, u"toilet-cistern"_s, 480 });
        project.addPipe(
                { {}, { section, u"outlet-2"_s }, { cistern, u"cold"_s }, u"ppr-20"_s, 1.5 });
    }
}

// A mouse move with the left button held, as during a drag.
void moveHeld(QWidget *viewport, QPoint pos)
{
    QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton,
                     Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
}

// Clicks Pause on the simulation toolbar, so that only the test's own steps move time.
bool pause(MainWindow &window)
{
    auto *bar = window.findChild<QToolBar *>(u"simulationToolBar"_s);
    auto *action = window.findChild<QAction *>(u"pauseAction"_s);
    if (!bar || !action)
        return false;
    QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton);
    return action->isChecked();
}
} // namespace

class TestFiles : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void fileMenuComesFirst();
    void saveAsWritesTheFileAndNamesTheWindow();
    void saveWritesToTheSameFile();
    void saveOnUntitledIsSaveAs();
    void saveAsAddsSuffixBeforeAskingToReplace();
    void saveAsAddsSuffixToNameWithDot();
    void saveAsAsksBeforeReplacingDottedName();
    void failedSaveKeepsUntitled();
    void saveWritesTypedValue();
    void undoBackToTheSavedPointClearsTheStar();
    void titleFollowsLanguage();
    void saveAsUsesTheLastFolder();
    void replacedIdGetsItsOwnPicture();
    void dropTransientStateClearsSelectionAndPipe();
    void closeWithoutEditsDoesNotAsk();
    void closeAsksAboutUnsavedChanges();
    void closeAsksWithTheFileName();
    void valveClickIsNotAChange();
    void saveFromQuestionOnUntitledOpensSaveAs();
    void saveFromQuestionSavesThenContinues();
    void cancelledSaveAsCancelsClose();
    void failedSaveCancelsClose();
    void closeAsksAboutTypedValue();
    void quitClosesTheWindow();
    void newStartsEmptyAndFresh();
    void openRestoresTheDesign();
    void openedPartsGetFreshIds();
    void openRefusesDamagedAndNewerFiles();
    void openNeverLoadsHalfAUnit();
    void newAndOpenDropSelectionAndPipe();
    void newAsksAboutUnsavedChanges();
    void failedOpenAfterDontSaveKeepsEdits();
    void dialogsStartInTheLastFolder();
    void undoAfterOpenDoesNothing();
    void fileMenuItemsInOrder();
    void recentMenuDisabledWhenEmpty();
    void recentListsOpenedAndSavedFiles();
    void recentShowsAnAmpersandInTheName();
    void openRecentOpensTheFile();
    void openRecentAsksAboutUnsavedChanges();
    void missingRecentFileIsRemoved();
    void damagedRecentFileStays();
    void launchOpensTheFile();
    void launchWithoutAFileStartsEmpty();
    void launchWithAMissingFileSaysSo();
    void launchWithADamagedFileSaysSo();
    void boxesShowFileNamesAsPlainText();
    void launchOpensOnlyTheFirstFile();
    void launchWithACyrillicPath();
    void launchWithARelativePathJoinsRecentOnce();
    void roadmapScenario();
    void newDropsAJointAPipeAndAMove();
    void saveWithAnUntouchedSetPointBoxIsNotAnEdit();
    void quitCancelledKeepsTheWindow();
    void quitThenCancelledSaveAsKeepsTheWindow();
    void openStartsTheWaterFresh();
    void newStartsWholeAfterAnOverpressuredUnit();
    void damagedOlderRecentFileFailsAndKeepsTheOrder();
    void cancelledPromptFromOpenRecentKeepsTheList();
    void recentMenuTitleFollowsTheLanguage();
    void launchWithAFolderSaysSo();
    void launchWithAnEmptyArgumentStartsEmpty();

private:
    // Opens the File menu and clicks the action.
    void clickFileAction(const char *name);
    // Clicks the action and types path into the file dialog it opens; whether the dialog showed.
    bool chooseFile(const char *action, const QString &path);
    [[nodiscard]] QString tempPath(const QString &name) const;
    // Saves a built unit to the temporary folder, bypassing the window; its design goes to
    // snapshot.
    [[nodiscard]] bool saveUnit(const QString &name, Project &snapshot) const;
    // Launches the window with the arguments after the program name; the error box's text, if one
    // showed.
    QString launch(const QStringList &files);
    // Reads the file at path into project; whether it opened.
    [[nodiscard]] bool reopen(const QString &path, Project &project) const;
    // Places the type through the editor, at the end of the cold line.
    void place(const QString &type);
    // Opens File > Open Recent and clicks the entry at index; the submenu stays open if keepOpen.
    bool clickRecent(int index, bool keepOpen = false);
    // Switches the language through the Language menu.
    void clickLanguage(const char *action);
    // The text of each Open Recent entry.
    [[nodiscard]] QStringList recentTexts() const;
    [[nodiscard]] QPoint at(QPointF scenePos) const { return viewportPoint(canvas, scenePos); }
    template<typename T>
    T *named(const char *name) const
    {
        return window->findChild<T *>(QString::fromLatin1(name));
    }

    std::unique_ptr<MainWindow> window;
    CanvasView *canvas = nullptr;
    EditorScene *scene = nullptr;
    std::unique_ptr<QTemporaryDir> folder; // a new one per test
    QTemporaryDir qtSettings;
};

void TestFiles::clickFileAction(const char *name)
{
    auto *menu = named<QMenu>("fileMenu");
    auto *action = named<QAction>(name);
    QVERIFY2(menu && action, name);
    // The pointer comes from the menu's title, as a menu ignores a click where the pointer was when
    // it opened: on the same item as last time, say.
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, action);
}

bool TestFiles::chooseFile(const char *action, const QString &path)
{
    return onModal<QFileDialog>([&path](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                [&] { clickFileAction(action); });
}

QString TestFiles::tempPath(const QString &name) const
{
    return folder->filePath(name);
}

bool TestFiles::saveUnit(const QString &name, Project &snapshot) const
{
    buildUnit(snapshot, true);
    QString error;
    return saveProject(tempPath(name), snapshot, error);
}

QString TestFiles::launch(const QStringList &files)
{
    QString text;
    onModal<QMessageBox>(
            [&](QMessageBox &box) {
                text = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] { openFileOnLaunch(*window, QStringList{ u"hydrobench"_s } + files); },
            "fileErrorBox");
    return text;
}

bool TestFiles::clickRecent(int index, bool keepOpen)
{
    auto *menu = named<QMenu>("fileMenu");
    auto *recent = named<QMenu>("recentMenu");
    if (!menu || !recent)
        return false;
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    openSubmenu(menu, recent);
    if (!keepOpen)
        clickMenuItem(recent, recent->actions().at(index));
    return true;
}

void TestFiles::clickLanguage(const char *action)
{
    auto *menu = named<QMenu>("languageMenu");
    auto *item = named<QAction>(action);
    QVERIFY2(menu && item, action);
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    clickMenuItem(menu, item);
    QVERIFY2(item->isChecked(), action);
}

QStringList TestFiles::recentTexts() const
{
    QStringList texts;
    for (QAction *action : named<QMenu>("recentMenu")->actions())
        texts << action->text();
    return texts;
}

void TestFiles::initTestCase()
{
    useTemporarySettings();
    // Qt's file dialog keeps its own state in the native settings, which stay out of the user's.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, qtSettings.path());
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestFiles::init()
{
    folder = std::make_unique<QTemporaryDir>();
    QVERIFY(folder->isValid());
    Settings::saveFileFolder(folder->path());
    Settings::saveRecentFiles({});
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    canvas = window->findChild<CanvasView *>(u"canvasView"_s);
    QVERIFY(canvas);
    scene = qobject_cast<EditorScene *>(canvas->scene());
    QVERIFY(scene);
}

// Also when a test fails midway, the next one starts in English and in the dark theme.
void TestFiles::cleanup()
{
    window.reset();
    folder.reset();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

bool TestFiles::reopen(const QString &path, Project &project) const
{
    return openProject(path, project).status == OpenResult::Status::Opened;
}

void TestFiles::place(const QString &type)
{
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    QVERIFY(editor->place(
            type,
            { .line = Line::Cold, .index = int(window->project().lineParts(Line::Cold).size()) }));
}

void TestFiles::fileMenuComesFirst()
{
    auto *menu = named<QMenu>("fileMenu");
    QVERIFY(menu);
    QVERIFY(!window->menuBar()->actions().isEmpty());
    QCOMPARE(window->menuBar()->actions().first(), menu->menuAction());
}

void TestFiles::saveAsWritesTheFileAndNamesTheWindow()
{
    place(u"ball-valve"_s);
    QCOMPARE(window->windowTitle(), u"Untitled* — HydroBench"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"kitchen"_s)));
    const QString path = tempPath(u"kitchen.hydro"_s);
    QVERIFY(QFile::exists(path));
    Project saved(window->project().catalog());
    QVERIFY(reopen(path, saved));
    compareDesigns(saved, window->project());
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->windowTitle(), u"kitchen.hydro — HydroBench"_s);
    QCOMPARE(window->filePath(), path);
    QVERIFY(window->undoStack().isClean());
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"saved"_s));
}

void TestFiles::saveWritesToTheSameFile()
{
    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"kitchen"_s)));
    place(u"meter"_s);
    QCOMPARE(window->windowTitle(), u"kitchen.hydro* — HydroBench"_s);
    // Any dialog that showed would be closed by onModal and reported.
    QVERIFY(!onModal<QWidget>([](QWidget &) {}, [this] { clickFileAction("saveAction"); }));
    Project saved(window->project().catalog());
    QVERIFY(reopen(tempPath(u"kitchen.hydro"_s), saved));
    QCOMPARE(saved.lineParts(Line::Cold).size(), 2);
    QCOMPARE(window->windowTitle(), u"kitchen.hydro — HydroBench"_s);
}

void TestFiles::saveOnUntitledIsSaveAs()
{
    QVERIFY(onModal<QFileDialog>(
            [](QFileDialog &dialog) { QCOMPARE(dialog.objectName(), u"saveDialog"_s); },
            [this] { clickFileAction("saveAction"); }, "saveDialog"));
    QCOMPARE(window->filePath(), QString());
}

void TestFiles::saveAsAddsSuffixBeforeAskingToReplace()
{
    const QString path = tempPath(u"a.hydro"_s);
    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    const QByteArray before = readAll(path);
    QVERIFY(!before.isEmpty());
    place(u"meter"_s);

    bool asked = false;
    QString question;
    const bool shown = onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                QLineEdit *edit = fileNameField(dialog);
                QVERIFY(edit);
                typeText(edit, tempPath(u"a"_s));
                asked = onModal<QMessageBox>(
                        [&](QMessageBox &box) {
                            question = box.text();
                            QTest::mouseClick(box.button(QMessageBox::No), Qt::LeftButton);
                        },
                        [&] { QTest::keyClick(edit, Qt::Key_Return); });
                QTest::keyClick(&dialog, Qt::Key_Escape);
            },
            [&] { clickFileAction("saveAsAction"); });
    QVERIFY(shown);
    QVERIFY(asked);
    QCOMPARE(question, u"a.hydro already exists.\nDo you want to replace it?"_s);
    QCOMPARE(readAll(path), before);
    QVERIFY(!QFile::exists(tempPath(u"a"_s)));
    QCOMPARE(window->filePath(), path);
}

// Qt's dialog adds the default suffix only to names without a dot; addresses often have one.
void TestFiles::saveAsAddsSuffixToNameWithDot()
{
    place(u"ball-valve"_s);
    const QString path = tempPath(u"ул. Абая 10.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"ул. Абая 10"_s)));
    QVERIFY(QFile::exists(path));
    QVERIFY(!QFile::exists(tempPath(u"ул. Абая 10"_s)));
    Project saved(window->project().catalog());
    QVERIFY(reopen(path, saved));
    compareDesigns(saved, window->project());
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->windowTitle(), u"ул. Абая 10.hydro — HydroBench"_s);
    QCOMPARE(window->filePath(), path);
}

void TestFiles::saveAsAsksBeforeReplacingDottedName()
{
    place(u"ball-valve"_s);
    const QString path = tempPath(u"flat.v2.hydro"_s);
    const QByteArray before = "someone else's project";
    QVERIFY(writeAll(path, before));
    // Save As typing the name without .hydro, answering the question with the button.
    const auto saveAs = [this](QMessageBox::StandardButton answer, QString &name, QString &title,
                               QString &text) {
        return onModal<QMessageBox>(
                [&](QMessageBox &box) {
                    name = box.objectName();
                    title = box.windowTitle();
                    text = box.text();
                    QTest::mouseClick(box.button(answer), Qt::LeftButton);
                },
                [&] { QVERIFY(chooseFile("saveAsAction", tempPath(u"flat.v2"_s))); });
    };

    QString name;
    QString title;
    QString text;
    QVERIFY(saveAs(QMessageBox::No, name, title, text));
    QCOMPARE(name, u"replaceBox"_s);
    QCOMPARE(title, u"HydroBench"_s);
    QVERIFY2(text.contains(u"flat.v2.hydro"_s), qPrintable(text));
    QCOMPARE(readAll(path), before);
    QVERIFY(!QFile::exists(tempPath(u"flat.v2"_s)));
    QCOMPARE(window->windowTitle(), u"Untitled* — HydroBench"_s);
    QCOMPARE(window->filePath(), QString());

    QVERIFY(saveAs(QMessageBox::Yes, name, title, text));
    QCOMPARE(name, u"replaceBox"_s);
    Project saved(window->project().catalog());
    QVERIFY(reopen(path, saved));
    compareDesigns(saved, window->project());
    QVERIFY(!QTest::currentTestFailed());
    QVERIFY(!QFile::exists(tempPath(u"flat.v2"_s)));
    QCOMPARE(window->windowTitle(), u"flat.v2.hydro — HydroBench"_s);
}

void TestFiles::failedSaveKeepsUntitled()
{
#ifdef Q_OS_WIN
    QSKIP("Folder permissions are not POSIX on Windows");
#else
    place(u"ball-valve"_s);
    const QString readOnly = tempPath(u"ro"_s);
    QVERIFY(QDir().mkpath(readOnly));
    QVERIFY(QFile::setPermissions(readOnly, QFile::ReadOwner | QFile::ExeOwner));
    const auto restore = qScopeGuard([&readOnly] {
        QFile::setPermissions(readOnly, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    });
    if (QFile probe(readOnly + u"/probe"_s); probe.open(QIODevice::WriteOnly)) {
        probe.remove();
        QSKIP("The folder stays writable (running as root)");
    }

    const QString path = readOnly + u"/p.hydro"_s;
    QString name;
    QString text;
    const bool shown = onModal<QMessageBox>(
            [&](QMessageBox &box) {
                name = box.objectName();
                text = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] { QVERIFY(chooseFile("saveAsAction", path)); });
    QVERIFY(shown);
    QCOMPARE(name, u"fileErrorBox"_s);
    QVERIFY2(text.startsWith(u"Can't save "_s), qPrintable(text));
    QVERIFY(!QFile::exists(path));
    QCOMPARE(window->windowTitle(), u"Untitled* — HydroBench"_s);
    QCOMPARE(window->filePath(), QString());
#endif
}

void TestFiles::saveWritesTypedValue()
{
    place(u"reducer"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"r"_s)));
    const QString reducer = window->project().lineParts(Line::Cold).first().id;
    scene->select(reducer);
    auto *spin = named<QDoubleSpinBox>("setPointSpin");
    QVERIFY(spin);
    spin->setFocus();
    spin->selectAll();
    QTest::keyClicks(spin, u"3.5"_s);
    window->activateWindow(); // the file dialog had it
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    QTest::keyClick(spin, Qt::Key_S, Qt::ControlModifier);
    Project saved(window->project().catalog());
    QVERIFY(reopen(tempPath(u"r.hydro"_s), saved));
    QVERIFY(saved.part(reducer));
    QCOMPARE(saved.part(reducer)->setPoint, 3.5);
    QVERIFY(window->undoStack().isClean());
}

void TestFiles::undoBackToTheSavedPointClearsTheStar()
{
    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"k"_s)));
    place(u"meter"_s);
    QCOMPARE(window->windowTitle(), u"k.hydro* — HydroBench"_s);
    named<QAction>("undoAction")->trigger();
    QCOMPARE(window->windowTitle(), u"k.hydro — HydroBench"_s);
}

void TestFiles::titleFollowsLanguage()
{
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
    clickLanguage("languageAction_ru");
    QCOMPARE(window->windowTitle(), u"Без имени — HydroBench"_s);
    clickLanguage("languageAction_kk");
    QCOMPARE(window->windowTitle(), u"Атаусыз — HydroBench"_s);
    clickLanguage("languageAction_en");
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
}

void TestFiles::saveAsUsesTheLastFolder()
{
    place(u"ball-valve"_s);
    const QString sub = tempPath(u"sub"_s);
    QVERIFY(QDir().mkpath(sub));
    const QString start = Settings::savedFileFolder();
    QString directory;
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                directory = dialog.directory().absolutePath();
                typeInFileDialog(dialog, sub + u"/x"_s);
            },
            [this] { clickFileAction("saveAsAction"); }, "saveDialog"));
    QCOMPARE(directory, start);
    QVERIFY(QFile::exists(sub + u"/x.hydro"_s));
    QCOMPARE(Settings::savedFileFolder(), sub);
}

void TestFiles::replacedIdGetsItsOwnPicture()
{
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    QVERIFY(editor->place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 }));
    const QString kitchen = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    QCOMPARE(project.partIds(), QStringList{ u"p1"_s });
    QCOMPARE(kitchen, u"f1"_s);
    auto *valve = dynamic_cast<PartItem *>(sceneItem(scene, u"p1"_s));
    QVERIFY(valve);
    QVERIFY(valve->handleTarget(0).isValid());

    Project other(project.catalog());
    QCOMPARE(addPart(other, u"meter"_s, { .line = Line::Cold, .index = 0 }), u"p1"_s);
    QCOMPARE(other.addFixture({ {}, u"washing-machine"_s, 20 }), u"f1"_s);
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"replaced-before"_s));

    project.replace(other);

    auto *meter = dynamic_cast<PartItem *>(sceneItem(scene, u"p1"_s));
    QVERIFY(meter);
    QCOMPARE(meter->path(), partPicturePath(u"meter.svg"_s));
    QVERIFY(meter->readingItem());
    QVERIFY2(meter->readingItem()->text().endsWith(u" L"_s),
             qPrintable(meter->readingItem()->text()));
    QVERIFY(meter->handleTarget(0).isEmpty());
    auto *machine = dynamic_cast<PartItem *>(sceneItem(scene, u"f1"_s));
    QVERIFY(machine);
    QCOMPARE(machine->path(), fixturePicturePath(u"washing-machine.svg"_s));
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"replaced-picture"_s));
}

void TestFiles::dropTransientStateClearsSelectionAndPipe()
{
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    QVERIFY(editor->place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-3"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-cap"_s, { .line = Line::Cold }));
    const QString valve = project.lineParts(Line::Cold).first().id;

    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, at(project.partRect(valve).center()));
    QCOMPARE(scene->selectedPartId(), valve);
    auto *panel = window->findChild<PropertiesPanel *>();
    QVERIFY(panel);
    QVERIFY(named<QLabel>("propertiesName")->isVisible());

    auto *pipeAction = named<QAction>("pipeAction");
    QVERIFY(pipeAction);
    QWidget *button = named<QToolBar>("mainToolBar")->widgetForAction(pipeAction);
    QVERIFY(button);
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY(scene->pipeTool());
    const QString first = scene->pipeInstruction();
    const PortRef outlet = project.outlets().first();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.portPosition(outlet.id, outlet.port)));
    QVERIFY(scene->pipeStart());
    QVERIFY(scene->pipeInstruction() != first);

    QSignalSpy spy(scene, &EditorScene::selectionChangedTo);
    scene->dropTransientState();
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"transient-dropped"_s));
    QCOMPARE(spy.size(), 1);
    QCOMPARE(spy.constFirst().constFirst().toString(), QString());
    QCOMPARE(scene->selectedPartId(), QString());
    QVERIFY(!named<QLabel>("propertiesName")->isVisible());
    QVERIFY(scene->pipeTool());
    QVERIFY(!scene->pipeStart());
    QCOMPARE(scene->pipeInstruction(), first);
}

void TestFiles::closeWithoutEditsDoesNotAsk()
{
    bool closed = false;
    QVERIFY(!onModal<QWidget>([](QWidget &) {}, [&] { closed = window->close(); }));
    QVERIFY(closed);
    QVERIFY(!window->isVisible());
}

void TestFiles::closeAsksAboutUnsavedChanges()
{
    place(u"ball-valve"_s);
    QString text;
    QString name;
    bool closed = true;
    bool screenshot = false;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) {
                name = box.objectName();
                text = box.text();
                screenshot = saveScreenshot(box, u"f10"_s, u"prompt"_s);
                QTest::mouseClick(box.findChild<QAbstractButton *>(u"saveChangesCancel"_s),
                                  Qt::LeftButton);
            },
            [&] { closed = window->close(); }));
    QCOMPARE(name, u"saveChangesBox"_s);
    QCOMPARE(text, u"Save changes to the new project?"_s);
    QVERIFY(screenshot);
    QVERIFY(!closed);
    QVERIFY(window->isVisible());

    closed = true;
    QVERIFY(onModal<QMessageBox>([](QMessageBox &box) { QTest::keyClick(&box, Qt::Key_Escape); },
                                 [&] { closed = window->close(); }, "saveChangesBox"));
    QVERIFY(!closed);
    QVERIFY(window->isVisible());

    QVERIFY(answerQuestion("saveChangesDiscard", [&] { closed = window->close(); }));
    QVERIFY(closed);
    QVERIFY(!window->isVisible());
    QVERIFY(QDir(folder->path()).isEmpty());
}

void TestFiles::closeAsksWithTheFileName()
{
    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"kitchen"_s)));
    place(u"meter"_s);
    QString text;
    QVERIFY(answerQuestion("saveChangesCancel", [&] { window->close(); }, &text));
    QCOMPARE(text, u"Save changes to kitchen.hydro?"_s);
}

// A click on a valve's handle is live state (ADR 0024), not an edit.
void TestFiles::valveClickIsNotAChange()
{
    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"v"_s)));
    const QString valve = window->project().lineParts(Line::Cold).first().id;
    auto *item = dynamic_cast<PartItem *>(sceneItem(scene, valve));
    QVERIFY(item);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(item->mapToScene(item->handleTarget(0).center())));
    QVERIFY(window->simulation().isOpen(valve, 0));
    QVERIFY(window->undoStack().isClean());
    QCOMPARE(window->windowTitle(), u"v.hydro — HydroBench"_s);
    bool closed = false;
    QVERIFY(!onModal<QWidget>([](QWidget &) {}, [&] { closed = window->close(); }));
    QVERIFY(closed);
}

void TestFiles::saveFromQuestionOnUntitledOpensSaveAs()
{
    place(u"ball-valve"_s);
    const QString path = tempPath(u"q"_s);
    bool closed = false;
    QVERIFY(answerQuestion("saveChangesSave", [&] {
        QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                     [&] { closed = window->close(); }, "saveDialog"));
    }));
    QVERIFY(QFile::exists(tempPath(u"q.hydro"_s)));
    QVERIFY(closed);
    QVERIFY(!window->isVisible());
}

void TestFiles::saveFromQuestionSavesThenContinues()
{
    place(u"ball-valve"_s);
    const QString path = tempPath(u"then.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    place(u"meter"_s);
    bool closed = false;
    QVERIFY(answerQuestion("saveChangesSave", [&] { closed = window->close(); }));
    QVERIFY(closed);
    Project saved(window->project().catalog());
    QVERIFY(reopen(path, saved));
    QCOMPARE(saved.lineParts(Line::Cold).size(), 2);
}

void TestFiles::cancelledSaveAsCancelsClose()
{
    place(u"ball-valve"_s);
    bool closed = true;
    QVERIFY(answerQuestion("saveChangesSave", [&] {
        QVERIFY(onModal<QFileDialog>(
                [](QFileDialog &dialog) {
                    QVERIFY(QTest::qWaitForWindowActive(&dialog));
                    QTest::keyClick(&dialog, Qt::Key_Escape);
                },
                [&] { closed = window->close(); }, "saveDialog"));
    }));
    QVERIFY(!closed);
    QVERIFY(window->isVisible());
    QVERIFY(!window->undoStack().isClean());
}

void TestFiles::failedSaveCancelsClose()
{
#ifdef Q_OS_WIN
    QSKIP("Folder permissions are not POSIX on Windows");
#else
    const QString readOnly = tempPath(u"ro"_s);
    QVERIFY(QDir().mkpath(readOnly));
    place(u"ball-valve"_s);
    const QString path = readOnly + u"/p.hydro"_s;
    QVERIFY(chooseFile("saveAsAction", path));
    place(u"meter"_s);
    QVERIFY(QFile::setPermissions(readOnly, QFile::ReadOwner | QFile::ExeOwner));
    const auto restore = qScopeGuard([&readOnly] {
        QFile::setPermissions(readOnly, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    });
    if (QFile probe(readOnly + u"/probe"_s); probe.open(QIODevice::WriteOnly)) {
        probe.remove();
        QSKIP("The folder stays writable (running as root)");
    }

    QString text;
    bool closed = true;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) {
                text = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] { QVERIFY(answerQuestion("saveChangesSave", [&] { closed = window->close(); })); },
            "fileErrorBox"));
    QVERIFY2(text.startsWith(u"Can't save p.hydro: "_s), qPrintable(text));
    QVERIFY(!closed);
    QVERIFY(window->isVisible());
    QVERIFY(!window->undoStack().isClean());
#endif
}

// A value typed in the properties panel reaches the model only on Enter or when the field loses
// the focus, which a shortcut doesn't take.
void TestFiles::closeAsksAboutTypedValue()
{
    place(u"reducer"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"r"_s)));
    scene->select(window->project().lineParts(Line::Cold).first().id);
    auto *spin = named<QDoubleSpinBox>("setPointSpin");
    QVERIFY(spin);
    spin->setFocus();
    spin->selectAll();
    QTest::keyClicks(spin, u"3.5"_s);
    QVERIFY(window->undoStack().isClean());
    bool closed = true;
    QVERIFY(answerQuestion("saveChangesCancel", [&] { closed = window->close(); }));
    QVERIFY(!closed);
}

void TestFiles::quitClosesTheWindow()
{
    place(u"ball-valve"_s);
    QVERIFY(answerQuestion("saveChangesDiscard", [&] { clickFileAction("quitAction"); }));
    QVERIFY(!window->isVisible());
}

void TestFiles::newStartsEmptyAndFresh()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    buildUnit(project);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"unit"_s)));
    QVERIFY(pause(*window));
    const QString valve = project.lineParts(Line::Cold).first().id;
    const QString section = project.manifold(Line::Cold).first().id;
    const QString machine = project.fixtures().first().id;
    QVERIFY(simulation.setOpen(valve, 0, true)); // a valve click is no change
    QVERIFY(simulation.setOpen(section, 1, true));
    QVERIFY(simulation.setOn(machine, true));
    QVERIFY(simulation.setFault(machine, FixtureFault::BurstHose));
    simulation.step(30);
    QVERIFY(simulation.elapsed() > 0);
    QVERIFY(!simulation.puddles().isEmpty());
    QVERIFY(window->undoStack().isClean());

    bool asked = false;
    QVERIFY(!onModal<QMessageBox>([&](QMessageBox &) { asked = true; },
                                  [this] { clickFileAction("newAction"); }));
    QVERIFY(!asked);
    QVERIFY(project.partIds().isEmpty());
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(project.pipes().isEmpty());
    QVERIFY(project.lineParts(Line::Cold).isEmpty());
    QVERIFY(project.lineParts(Line::Hot).isEmpty());
    QVERIFY(project.manifold(Line::Cold).isEmpty());
    QVERIFY(project.sensors().isEmpty());
    QVERIFY(!project.controller());
    QVERIFY(project.jointChoices().isEmpty());
    QCOMPARE(window->undoStack().count(), 0);
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
    QCOMPARE(window->filePath(), QString());
    QCOMPARE(simulation.elapsed(), 0.0);
    QVERIFY(simulation.puddles().isEmpty());
    QVERIFY(named<QAction>("pauseAction")->isChecked());
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"new"_s));
}

void TestFiles::openRestoresTheDesign()
{
    buildUnit(window->project(), true);
    const QString path = tempPath(u"unit.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    Project snapshot(window->project().catalog());
    snapshot.replace(window->project());
    clickFileAction("newAction");
    QVERIFY(window->project().partIds().isEmpty());

    QVERIFY(chooseFile("openAction", path));
    compareDesigns(window->project(), snapshot);
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->windowTitle(), u"unit.hydro — HydroBench"_s);
    QCOMPARE(window->filePath(), path);
    QCOMPARE(window->undoStack().count(), 0);
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"opened"_s));
}

void TestFiles::openedPartsGetFreshIds()
{
    buildUnit(window->project());
    const QString path = tempPath(u"unit.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    clickFileAction("newAction");
    QVERIFY(chooseFile("openAction", path));
    int highest = 0;
    for (const QString &id : window->project().partIds())
        highest = std::max(highest, id.mid(1).toInt());
    QVERIFY(highest > 0);
    place(u"ball-valve"_s);
    const QString added = window->project().lineParts(Line::Cold).last().id;
    QVERIFY(added.mid(1).toInt() > highest);
}

void TestFiles::openRefusesDamagedAndNewerFiles()
{
    buildUnit(window->project());
    place(u"ball-valve"_s); // modified
    const QString damaged = tempPath(u"damaged.hydro"_s);
    QVERIFY(writeAll(damaged, "{"));
    QJsonObject json = QJsonDocument::fromJson(writeProject(window->project())).object();
    json[u"version"_s] = ProjectFileVersion + 1;
    const QString newer = tempPath(u"newer.hydro"_s);
    QVERIFY(writeAll(newer, QJsonDocument(json).toJson()));
    Project before(window->project().catalog());
    before.replace(window->project());
    const int count = window->undoStack().count();
    const QString title = window->windowTitle();
    QVERIFY(title.contains(u'*'));

    // Unsplit literals: MSVC rejects u"…" "…"_s inside the braced list below (C3688).
    const QString newerText
            = u"newer.hydro was saved by a newer version of HydroBench. Update the app to open it."_s;
    const QString damagedText
            = u"damaged.hydro is not a HydroBench project file, or it is damaged."_s;
    struct Case
    {
        QString path, message, step;
    };
    for (const Case &c :
         { Case{ newer, newerText, u"newer"_s }, Case{ damaged, damagedText, u"damaged"_s } }) {
        QString text;
        QString boxTitle;
        bool screenshot = false;
        const bool shown = onModal<QMessageBox>(
                [&](QMessageBox &box) {
                    text = box.text();
                    boxTitle = box.windowTitle();
                    screenshot = saveScreenshot(box, u"f10"_s, c.step);
                    QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
                },
                [&] {
                    QVERIFY(answerQuestion("saveChangesDiscard",
                                           [&] { QVERIFY(chooseFile("openAction", c.path)); }));
                },
                "fileErrorBox");
        QVERIFY2(shown, qPrintable(c.step));
        QCOMPARE(text, c.message);
        QCOMPARE(boxTitle, u"HydroBench"_s);
        QVERIFY(screenshot);
        compareDesigns(window->project(), before);
        QVERIFY(!QTest::currentTestFailed());
        QCOMPARE(window->undoStack().count(), count);
        QCOMPARE(window->windowTitle(), title);
        QCOMPARE(window->filePath(), QString());
    }
}

// The model refuses the second pipe, whose outlet the first has taken, after taking everything
// before it.
void TestFiles::openNeverLoadsHalfAUnit()
{
    Project source(window->project().catalog());
    buildUnit(source, true);
    QJsonObject json = QJsonDocument::fromJson(writeProject(source)).object();
    QJsonArray pipes = json[u"pipes"_s].toArray();
    QJsonObject second = pipes[1].toObject();
    QJsonObject outlet = second[u"outlet"_s].toObject();
    outlet[u"port"_s] = pipes[0].toObject()[u"outlet"_s].toObject()[u"port"_s];
    second[u"outlet"_s] = outlet;
    pipes[1] = second;
    json[u"pipes"_s] = pipes;
    const QString path = tempPath(u"taken.hydro"_s);
    QVERIFY(writeAll(path, QJsonDocument(json).toJson()));
    Project check(window->project().catalog());
    const OpenResult result = openProject(path, check);
    QCOMPARE(result.status, OpenResult::Status::Refused);
    QVERIFY2(result.reason.startsWith(u"pipes[1]"_s), qPrintable(result.reason));

    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"mine"_s)));
    Project before(window->project().catalog());
    before.replace(window->project());
    const QString title = window->windowTitle();
    QString text;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) {
                text = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] { QVERIFY(chooseFile("openAction", path)); }, "fileErrorBox"));
    QCOMPARE(text, u"taken.hydro is not a HydroBench project file, or it is damaged."_s);
    compareDesigns(window->project(), before);
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->windowTitle(), title);
}

// Also where the new contents have a part of the same id.
void TestFiles::newAndOpenDropSelectionAndPipe()
{
    Project &project = window->project();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);
    QVERIFY(editor->place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-3"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-cap"_s, { .line = Line::Cold }));
    const QString valve = project.lineParts(Line::Cold).first().id;
    const QString path = tempPath(u"same.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    const PortRef outlet = project.outlets().first();

    QWidget *button = named<QToolBar>("mainToolBar")->widgetForAction(named<QAction>("pipeAction"));
    QVERIFY(button);
    QTest::mouseClick(button, Qt::LeftButton);
    QVERIFY(scene->pipeTool());
    const QString instruction = scene->pipeInstruction();
    const auto selectAndStart = [&] {
        scene->select(valve);
        QCOMPARE(scene->selectedPartId(), valve);
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                          at(project.portPosition(outlet.id, outlet.port)));
        QVERIFY(scene->pipeStart());
    };
    const auto verifyDropped = [&] {
        QVERIFY(scene->selectedPartId().isEmpty());
        QVERIFY(!named<QLabel>("propertiesName")->isVisible());
        QVERIFY(scene->pipeTool());
        QVERIFY(!scene->pipeStart());
        QCOMPARE(scene->pipeInstruction(), instruction);
    };

    selectAndStart();
    QVERIFY(chooseFile("openAction", path));
    verifyDropped();
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"opened-unselected"_s));

    selectAndStart();
    clickFileAction("newAction");
    verifyDropped();
}

void TestFiles::newAsksAboutUnsavedChanges()
{
    place(u"ball-valve"_s);
    const Project &project = window->project();
    QString text;
    QVERIFY(answerQuestion("saveChangesCancel", [&] { clickFileAction("newAction"); }, &text));
    QCOMPARE(text, u"Save changes to the new project?"_s);
    QCOMPARE(project.partIds().size(), 1);
    QCOMPARE(window->windowTitle(), u"Untitled* — HydroBench"_s);

    QVERIFY(answerQuestion("saveChangesDiscard", [&] { clickFileAction("newAction"); }));
    QVERIFY(project.partIds().isEmpty());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
}

void TestFiles::failedOpenAfterDontSaveKeepsEdits()
{
    const QString damaged = tempPath(u"bad.hydro"_s);
    QVERIFY(writeAll(damaged, "{"));
    place(u"ball-valve"_s);
    Project edited(window->project().catalog());
    edited.replace(window->project());

    QString error;
    const bool shown = onModal<QMessageBox>(
            [&](QMessageBox &box) {
                error = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] {
                QVERIFY(answerQuestion("saveChangesDiscard",
                                       [&] { QVERIFY(chooseFile("openAction", damaged)); }));
            },
            "fileErrorBox");
    QVERIFY(shown);
    QVERIFY(error.contains(u"bad.hydro"_s));
    compareDesigns(window->project(), edited);
    QVERIFY(!QTest::currentTestFailed());
    QVERIFY(!window->undoStack().isClean());
    QCOMPARE(window->windowTitle(), u"Untitled* — HydroBench"_s);
    auto *undo = named<QAction>("undoAction");
    QVERIFY(undo->isEnabled());
    undo->trigger();
    QVERIFY(window->project().partIds().isEmpty());
    QVERIFY(window->undoStack().isClean());
}

void TestFiles::dialogsStartInTheLastFolder()
{
    place(u"ball-valve"_s);
    const QString sub = tempPath(u"sub"_s);
    QVERIFY(QDir().mkpath(sub));
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) { typeInFileDialog(dialog, sub + u"/x"_s); },
            [this] { clickFileAction("saveAsAction"); }, "saveDialog"));
    QCOMPARE(Settings::savedFileFolder(), sub);

    QString directory;
    QVERIFY(onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                directory = dialog.directory().absolutePath();
                dialog.reject();
            },
            [this] { clickFileAction("openAction"); }, "openDialog"));
    QCOMPARE(directory, sub);

    QVERIFY(chooseFile("openAction", sub + u"/x.hydro"_s));
    QCOMPARE(Settings::savedFileFolder(), sub);
}

void TestFiles::undoAfterOpenDoesNothing()
{
    place(u"ball-valve"_s);
    place(u"meter"_s);
    const QString path = tempPath(u"u.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    Project snapshot(window->project().catalog());
    snapshot.replace(window->project());
    clickFileAction("newAction");
    QVERIFY(chooseFile("openAction", path));
    QVERIFY(!named<QAction>("undoAction")->isEnabled());
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    QTest::keyClick(window.get(), Qt::Key_Z, Qt::ControlModifier);
    compareDesigns(window->project(), snapshot);
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->undoStack().count(), 0);
}

void TestFiles::fileMenuItemsInOrder()
{
    QStringList titles;
    for (QAction *action : window->menuBar()->actions())
        titles << action->text();
    QCOMPARE(titles, (QStringList{ "File", "Edit", "View", "Settings", "Language", "Help" }));
    auto *menu = named<QMenu>("fileMenu");
    QVERIFY(menu);
    QStringList items;
    for (QAction *action : menu->actions()) {
        if (action->menu())
            items << action->menu()->objectName();
        else
            items << (action->isSeparator() ? u"-"_s : action->objectName());
    }
    QCOMPARE(items,
             (QStringList{ "newAction", "openAction", "recentMenu", "-", "saveAction",
                           "saveAsAction", "-", "exportPictureAction", "printAction", "-",
                           "quitAction" }));
    QCOMPARE(named<QMenu>("recentMenu")->title(), u"Open Recent"_s);
    struct Item
    {
        const char *name;
        QString text;
        QKeySequence shortcut;
    };
    for (const Item &item :
         { Item{ "newAction", u"New"_s, QKeySequence(Qt::CTRL | Qt::Key_N) },
           Item{ "openAction", u"Open…"_s, QKeySequence(Qt::CTRL | Qt::Key_O) },
           Item{ "saveAction", u"Save"_s, QKeySequence(Qt::CTRL | Qt::Key_S) },
           Item{ "saveAsAction", u"Save As…"_s, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S) },
           Item{ "exportPictureAction", u"Export cabinet picture…"_s, QKeySequence() },
           Item{ "printAction", u"Print…"_s, QKeySequence(Qt::CTRL | Qt::Key_P) },
           Item{ "quitAction", u"Quit"_s, QKeySequence(Qt::CTRL | Qt::Key_Q) } }) {
        auto *action = named<QAction>(item.name);
        QVERIFY2(action, item.name);
        QCOMPARE(action->text(), item.text);
        QCOMPARE(action->shortcut(), item.shortcut);
    }
    QMenuBar *bar = window->menuBar();
    QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
    clickMenuBarItem(*window, menu);
    QVERIFY(saveScreenshot(*menu, u"f10"_s, u"file-menu"_s));
    menu->close();
}

void TestFiles::recentMenuDisabledWhenEmpty()
{
    auto *recent = named<QMenu>("recentMenu");
    QVERIFY(recent);
    QVERIFY(recent->actions().isEmpty());
    QVERIFY(!recent->menuAction()->isEnabled());
}

void TestFiles::recentListsOpenedAndSavedFiles()
{
    auto *recent = named<QMenu>("recentMenu");
    QVERIFY(recent);
    place(u"ball-valve"_s);
    const QString a = tempPath(u"a.hydro"_s);
    const QString b = tempPath(u"b.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", a));
    QVERIFY(chooseFile("saveAsAction", b));
    QVERIFY(chooseFile("openAction", a));
    QVERIFY(recent->isEnabled());
    QCOMPARE(recentTexts(), (QStringList{ u"a.hydro"_s, u"b.hydro"_s }));
    QCOMPARE(recent->actions().at(0)->statusTip(), QDir::toNativeSeparators(a));
    QCOMPARE(recent->actions().at(1)->statusTip(), QDir::toNativeSeparators(b));

    QStringList expected;
    for (int i = 0; i < 10; ++i) {
        const QString name = u"p%1.hydro"_s.arg(i);
        QVERIFY(chooseFile("saveAsAction", tempPath(name)));
        expected.prepend(name);
    }
    expected.resize(8);
    QCOMPARE(recentTexts(), expected);

    MainWindow another;
    auto *anotherRecent = another.findChild<QMenu *>(u"recentMenu"_s);
    QVERIFY(anotherRecent);
    QStringList anotherTexts;
    for (QAction *action : anotherRecent->actions())
        anotherTexts << action->text();
    QCOMPARE(anotherTexts, expected);
}

void TestFiles::openRecentOpensTheFile()
{
    buildUnit(window->project(), true);
    const QString path = tempPath(u"unit.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    Project snapshot(window->project().catalog());
    snapshot.replace(window->project());
    clickFileAction("newAction");
    QVERIFY(window->project().partIds().isEmpty());

    QVERIFY(clickRecent(0, true));
    auto *recent = named<QMenu>("recentMenu");
    QVERIFY(saveScreenshot(*recent, u"f10"_s, u"recent"_s));
    clickMenuItem(recent, recent->actions().at(0));
    compareDesigns(window->project(), snapshot);
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->filePath(), path);
    QCOMPARE(window->undoStack().count(), 0);
}

void TestFiles::openRecentAsksAboutUnsavedChanges()
{
    QVERIFY(chooseFile("saveAsAction", tempPath(u"recent.hydro"_s)));
    clickFileAction("newAction");
    place(u"ball-valve"_s);
    const QStringList before = window->project().partIds();
    QVERIFY(!window->undoStack().isClean());

    QVERIFY(answerQuestion("saveChangesCancel", [&] { QVERIFY(clickRecent(0)); }));
    QCOMPARE(window->project().partIds(), before);
    QVERIFY(!window->undoStack().isClean());
    QCOMPARE(window->filePath(), QString());
}

void TestFiles::missingRecentFileIsRemoved()
{
    const QString path = tempPath(u"a.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    place(u"ball-valve"_s);
    QVERIFY(QFile::remove(path));
    const QStringList before = window->project().partIds();
    QString text;
    const bool shown = onModal<QMessageBox>(
            [&](QMessageBox &box) {
                text = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] { QVERIFY(clickRecent(0)); }, "fileErrorBox");
    QVERIFY(shown); // a prompt would have been the box that showed instead
    QCOMPARE(text, u"Can't find a.hydro; it was moved or deleted."_s);
    QVERIFY(recentTexts().isEmpty());
    QVERIFY(!named<QMenu>("recentMenu")->isEnabled());
    QCOMPARE(window->project().partIds(), before);
    QCOMPARE(window->filePath(), path);
}

void TestFiles::damagedRecentFileStays()
{
    const QString path = tempPath(u"d.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    clickFileAction("newAction");
    QVERIFY(writeAll(path, "{"));
    QString text;
    const bool shown = onModal<QMessageBox>(
            [&](QMessageBox &box) {
                text = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] { QVERIFY(clickRecent(0)); }, "fileErrorBox");
    QVERIFY(shown);
    QCOMPARE(text, u"d.hydro is not a HydroBench project file, or it is damaged."_s);
    QCOMPARE(recentTexts(), (QStringList{ u"d.hydro"_s }));
}

void TestFiles::recentShowsAnAmpersandInTheName()
{
    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"Kitchen & bath.hydro"_s)));
    const QList<QAction *> entries = named<QMenu>("recentMenu")->actions();
    QCOMPARE(entries.size(), 1);
    // iconText() is the text as shown, with a mnemonic's & taken out and && read as one &.
    QCOMPARE(entries.at(0)->iconText(), u"Kitchen & bath.hydro"_s);
}

void TestFiles::boxesShowFileNamesAsPlainText()
{
    // Plain names: Windows forbids "<" in a file name, and the text format decides, not the name.
    const QString name = u"x.hydro"_s;
    QVERIFY(writeAll(tempPath(name), "{"));
    Qt::TextFormat errorFormat = Qt::AutoText;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) { errorFormat = box.textFormat(); },
            [&] { openFileOnLaunch(*window, { u"hydrobench"_s, tempPath(name) }); },
            "fileErrorBox"));
    QCOMPARE(errorFormat, Qt::PlainText);

    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"y.hydro"_s)));
    place(u"ball-valve"_s);
    Qt::TextFormat saveFormat = Qt::AutoText;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) {
                saveFormat = box.textFormat();
                QTest::mouseClick(box.findChild<QAbstractButton *>(u"saveChangesCancel"_s),
                                  Qt::LeftButton);
            },
            [&] { window->close(); }, "saveChangesBox"));
    QCOMPARE(saveFormat, Qt::PlainText);
}

void TestFiles::launchOpensTheFile()
{
    Project saved(window->project().catalog());
    QVERIFY(saveUnit(u"kitchen.hydro"_s, saved));
    QVERIFY(launch({ tempPath(u"kitchen.hydro"_s) }).isEmpty());
    compareDesigns(window->project(), saved);
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->windowTitle(), u"kitchen.hydro — HydroBench"_s);
    QCOMPARE(recentTexts(), (QStringList{ u"kitchen.hydro"_s }));
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"launched"_s));
}

void TestFiles::launchWithoutAFileStartsEmpty()
{
    QVERIFY(launch({}).isEmpty());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
    QVERIFY(window->project().partIds().isEmpty());
}

void TestFiles::launchWithAMissingFileSaysSo()
{
    QCOMPARE(launch({ tempPath(u"gone.hydro"_s) }),
             u"Can't find gone.hydro; it was moved or deleted."_s);
    QVERIFY(window->project().partIds().isEmpty());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
}

void TestFiles::launchWithADamagedFileSaysSo()
{
    QVERIFY(writeAll(tempPath(u"d.hydro"_s), "{"));
    QCOMPARE(launch({ tempPath(u"d.hydro"_s) }),
             u"d.hydro is not a HydroBench project file, or it is damaged."_s);
    QVERIFY(window->project().partIds().isEmpty());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
}

void TestFiles::launchOpensOnlyTheFirstFile()
{
    Project saved(window->project().catalog());
    QVERIFY(saveUnit(u"first.hydro"_s, saved));
    QVERIFY(saveUnit(u"second.hydro"_s, saved));
    QVERIFY(launch({ tempPath(u"first.hydro"_s), tempPath(u"second.hydro"_s) }).isEmpty());
    QCOMPARE(window->windowTitle(), u"first.hydro — HydroBench"_s);
    QCOMPARE(recentTexts(), (QStringList{ u"first.hydro"_s }));
}

void TestFiles::launchWithACyrillicPath()
{
    Project saved(window->project().catalog());
    QVERIFY(saveUnit(u"ул. Абая 10.hydro"_s, saved));
    QVERIFY(launch({ tempPath(u"ул. Абая 10.hydro"_s) }).isEmpty());
    QCOMPARE(window->windowTitle(), u"ул. Абая 10.hydro — HydroBench"_s);
    QVERIFY(!window->project().partIds().isEmpty());
}

void TestFiles::launchWithARelativePathJoinsRecentOnce()
{
    Project saved(window->project().catalog());
    QVERIFY(saveUnit(u"kitchen.hydro"_s, saved));
    const QString before = QDir::currentPath();
    const auto restore = qScopeGuard([&] { QVERIFY(QDir::setCurrent(before)); });
    QVERIFY(QDir::setCurrent(folder->path()));
    QVERIFY(launch({ u"kitchen.hydro"_s }).isEmpty());
    QVERIFY(QDir::isAbsolutePath(window->filePath()));
    clickFileAction("saveAction");
    QVERIFY(QDir::isAbsolutePath(window->filePath()));
    QCOMPARE(window->filePath(), QFileInfo(tempPath(u"kitchen.hydro"_s)).absoluteFilePath());
    QCOMPARE(Settings::savedRecentFiles(),
             (QStringList{ QFileInfo(tempPath(u"kitchen.hydro"_s)).absoluteFilePath() }));
}

// F10's scenario from the roadmap: a unit with a set point, a flip, a union joint and a pipe is
// saved, the water is spent, New and Open bring the design back, an edit is saved from the close
// prompt, and the frozen v1 file opens.
void TestFiles::roadmapScenario()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    auto *editor = window->findChild<Editor *>();
    QVERIFY(editor);

    // The unit.
    place(u"ball-valve"_s);
    place(u"reducer"_s);
    place(u"check-valve"_s);
    QVERIFY(editor->place(u"manifold-2"_s, { .line = Line::Cold, .index = 0 }));
    QVERIFY(editor->place(u"manifold-cap"_s, { .line = Line::Cold }));
    QVERIFY(editor->placeFixture(u"kitchen-mixer"_s, 20));
    const QString valve = project.lineParts(Line::Cold).at(0).id;
    const QString reducer = project.lineParts(Line::Cold).at(1).id;
    const QString check = project.lineParts(Line::Cold).at(2).id;
    const QString section = project.manifold(Line::Cold).first().id;
    const QString kitchen = project.fixtures().first().id;

    scene->select(reducer);
    auto *spin = named<QDoubleSpinBox>("setPointSpin");
    QVERIFY(spin);
    spin->setFocus();
    spin->selectAll();
    QTest::keyClicks(spin, u"3.5"_s);
    QTest::keyClick(spin, Qt::Key_Return);
    QCOMPARE(project.part(reducer)->setPoint, 3.5);

    scene->select(check);
    named<QAction>("flipAction")->trigger();
    QVERIFY(project.part(check)->flipped);

    QString jointKey;
    for (const Joint &joint : project.joints()) {
        if (joint.kind == JointKind::Line && joint.ways.contains(FittingWay::Union)) {
            jointKey = joint.key;
            break;
        }
    }
    QVERIFY(!jointKey.isEmpty());
    scene->selectJoint(jointKey);
    auto *way = named<QComboBox>("jointWayCombo");
    QVERIFY(way && way->isVisible());
    chooseComboItem(way, u"With a union"_s);
    QVERIFY(project.joint(jointKey));
    QCOMPARE(project.joint(jointKey).value_or(Joint{}).way, FittingWay::Union);
    auto *seal = named<QComboBox>("sealCombo_1");
    QVERIFY(seal && seal->isVisible());
    const QString defaultSealing = seal->currentText();
    QString other;
    for (int i = 0; i < seal->count() && other.isEmpty(); ++i)
        if (seal->itemText(i) != defaultSealing)
            other = seal->itemText(i);
    QVERIFY(!other.isEmpty());
    chooseComboItem(seal, other);
    QVERIFY(project.jointChoices().contains(jointKey));
    QCOMPARE(project.jointChoices().value(jointKey).way, FittingWay::Union);

    const PortRef outlet{ section, u"outlet-1"_s };
    QWidget *pipeButton = window->findChild<QToolBar *>(u"mainToolBar"_s)
                                  ->widgetForAction(named<QAction>("pipeAction"));
    QVERIFY(pipeButton);
    QTest::mouseClick(pipeButton, Qt::LeftButton);
    QVERIFY(scene->pipeTool());
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.portPosition(outlet.id, outlet.port)));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(project.portPosition(kitchen, u"cold"_s)));
    QCOMPARE(project.pipes().size(), 1);
    const QString pipe = project.pipes().first().id;
    QCOMPARE(project.pipes().first().outlet, outlet);
    QTest::mouseClick(pipeButton, Qt::LeftButton);
    QVERIFY(!scene->pipeTool());
    scene->selectPipe(pipe);
    chooseComboItem(named<QComboBox>("pipeSystemCombo"), u"PEX pipe 16 (axial sleeve)"_s);
    auto *length = named<QDoubleSpinBox>("pipeLengthSpin");
    length->setFocus();
    length->selectAll();
    QTest::keyClicks(length, u"5"_s);
    QTest::keyClick(length, Qt::Key_Return);
    QCOMPARE(project.pipe(pipe)->system, u"pex-16"_s);
    QCOMPARE(project.pipe(pipe)->length, 5.0);

    // 1. Save As scenario.hydro: the title names the file.
    const QString path = tempPath(u"scenario.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"scenario"_s)));
    QVERIFY(QFile::exists(path));
    QCOMPARE(window->windowTitle(), u"scenario.hydro — HydroBench"_s);
    QVERIFY(window->undoStack().isClean());
    Project snapshot(project.catalog());
    snapshot.replace(project);
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"scenario-1-saved"_s));

    // 2. Water runs, then New starts everything fresh.
    QVERIFY(pause(*window));
    auto *item = dynamic_cast<PartItem *>(sceneItem(scene, valve));
    QVERIFY(item);
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      at(item->mapToScene(item->handleTarget(0).center())));
    QVERIFY(simulation.isOpen(valve, 0));
    simulation.step(5);
    QVERIFY(simulation.elapsed() >= 5);
    QVERIFY(window->undoStack().isClean());
    clickFileAction("newAction");
    QVERIFY(project.partIds().isEmpty());
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(project.pipes().isEmpty());
    QCOMPARE(simulation.elapsed(), 0.0);
    QVERIFY(simulation.puddles().isEmpty());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"scenario-2-new"_s));

    // 3. Open: the saved design is back, and the next id is past every id in the file.
    QVERIFY(chooseFile("openAction", path));
    compareDesigns(project, snapshot);
    QVERIFY(!QTest::currentTestFailed());
    QCOMPARE(window->windowTitle(), u"scenario.hydro — HydroBench"_s);
    QVERIFY(!simulation.isOpen(valve, 0));
    QCOMPARE(simulation.elapsed(), 0.0);
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"scenario-3-opened"_s));
    int highest = 0;
    for (const QString &id : project.partIds())
        highest = std::max(highest, id.mid(1).toInt());
    place(u"ball-valve"_s);
    QVERIFY(project.lineParts(Line::Cold).last().id.mid(1).toInt() > highest);
    named<QAction>("undoAction")->trigger();
    compareDesigns(project, snapshot);
    QVERIFY(!QTest::currentTestFailed());
    QVERIFY(window->undoStack().isClean());

    // 4. A moved part makes the title starred; close asks, Cancel keeps the window, Save saves.
    QVERIFY(editor->moveFixture(kitchen, 300));
    QCOMPARE(window->windowTitle(), u"scenario.hydro* — HydroBench"_s);
    QString text;
    bool closed = true;
    QVERIFY(answerQuestion("saveChangesCancel", [&] { closed = window->close(); }, &text));
    QVERIFY(!closed);
    QVERIFY(window->isVisible());
    QVERIFY2(text.contains(u"scenario.hydro"_s), qPrintable(text));
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) {
                QVERIFY(saveScreenshot(box, u"f10"_s, u"scenario-4-prompt"_s));
                QTest::mouseClick(box.findChild<QAbstractButton *>(u"saveChangesCancel"_s),
                                  Qt::LeftButton);
            },
            [&] { window->close(); }, "saveChangesBox"));

    // The File menu and the prompt in the other languages.
    const std::array<std::pair<const char *, QString>, 2> languages
            = { { { "languageAction_ru", u"ru"_s }, { "languageAction_kk", u"kk"_s } } };
    for (const auto &language : languages) {
        clickLanguage(language.first);
        auto *menu = named<QMenu>("fileMenu");
        QMenuBar *bar = window->menuBar();
        QTest::mouseMove(bar, bar->actionGeometry(menu->menuAction()).center());
        clickMenuBarItem(*window, menu);
        QVERIFY(saveScreenshot(*menu, u"f10"_s, u"scenario-menu-"_s + language.second));
        menu->close();
        QVERIFY(onModal<QMessageBox>(
                [&](QMessageBox &box) {
                    QVERIFY(box.text().contains(u"scenario.hydro"_s));
                    QVERIFY(saveScreenshot(box, u"f10"_s, u"scenario-prompt-"_s + language.second));
                    QTest::mouseClick(box.findChild<QAbstractButton *>(u"saveChangesCancel"_s),
                                      Qt::LeftButton);
                },
                [&] { window->close(); }, "saveChangesBox"));
        QVERIFY(window->isVisible());
    }
    clickLanguage("languageAction_en");

    QVERIFY(answerQuestion("saveChangesSave", [&] { closed = window->close(); }));
    QVERIFY(closed);
    QVERIFY(!window->isVisible());
    Project saved(project.catalog());
    QVERIFY(reopen(path, saved));
    QCOMPARE(saved.fixture(kitchen)->x, 300.0);

    // 5. The frozen v1 file opens.
    QVERIFY(window->openFile(QStringLiteral(TEST_DATA_DIR "/v1-unit.hydro")));
    QCOMPARE(window->windowTitle(), u"v1-unit.hydro — HydroBench"_s);
    QVERIFY(!project.partIds().isEmpty());
    QCOMPARE(project.partIds().size(), 14); // p1 to p14, the side parts and sensors among them
    QCOMPARE(project.fixtures().size(), 2);
}

void TestFiles::newDropsAJointAPipeAndAMove()
{
    Project &project = window->project();
    buildUnit(project);
    const QString path = tempPath(u"drop.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    const QString valve = project.lineParts(Line::Cold).first().id;
    QVERIFY(!project.joints().isEmpty());
    const QString joint = project.joints().first().key;
    const QString pipe = project.pipes().first().id;

    // Open brings the same ids back, so the selection could survive it; New does not.
    const std::array<std::function<void()>, 2> replacers
            = { [&] { QVERIFY(chooseFile("openAction", path)); },
                [&] { clickFileAction("newAction"); } };
    for (const auto &replace : replacers) {
        QVERIFY(chooseFile("openAction", path));
        scene->selectJoint(joint);
        QCOMPARE(scene->selectedJointKey(), joint);
        QVERIFY(named<QComboBox>("jointWayCombo")->isVisible());
        QSignalSpy jointSpy(scene, &EditorScene::jointSelectionChangedTo);
        replace();
        QCOMPARE(jointSpy.size(), 1);
        QCOMPARE(jointSpy.constFirst().constFirst().toString(), QString());
        QCOMPARE(scene->selectedJointKey(), QString());
        QVERIFY(!named<QComboBox>("jointWayCombo")->isVisible());

        QVERIFY(chooseFile("openAction", path));
        scene->selectPipe(pipe);
        QCOMPARE(scene->selectedPipeId(), pipe);
        QVERIFY(named<QComboBox>("pipeSystemCombo")->isVisible());
        QSignalSpy pipeSpy(scene, &EditorScene::pipeSelectionChangedTo);
        replace();
        QCOMPARE(pipeSpy.size(), 1);
        QCOMPARE(pipeSpy.constFirst().constFirst().toString(), QString());
        QCOMPARE(scene->selectedPipeId(), QString());
        QVERIFY(!named<QComboBox>("pipeSystemCombo")->isVisible());
    }

    // A part held in the air when the file is replaced goes back, and its release moves nothing.
    // Its id comes back with the file, so a move that survived would still find the part.
    QRectF home;
    const auto holdThenReplace = [&](const std::function<void()> &replace) {
        QVERIFY(chooseFile("openAction", path));
        const QString held = project.lineParts(Line::Cold).first().id;
        QCOMPARE(held, valve);
        window->activateWindow(); // the file dialog had it
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
        QGraphicsItem *item = sceneItem(scene, held);
        QVERIFY(item);
        home = item->sceneBoundingRect();
        const QPoint from = at(home.center());
        // Below the line's last part, where a release would move the valve to the end.
        const QRectF last = project.partRect(project.lineParts(Line::Cold).last().id);
        const QPoint far = at({ home.center().x(), last.bottom() + 20 });
        QTest::mousePress(canvas->viewport(), Qt::LeftButton, {}, from);
        for (int i = 1; i <= 5; ++i)
            moveHeld(canvas->viewport(), from + (far - from) * i / 5);
        QVERIFY(sceneItem(scene, held)->sceneBoundingRect() != home);
        replace();
        QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, {}, far);
        QCOMPARE(window->undoStack().count(), 0);
    };
    // Open Recent brings the same ids back, so a move that survived would still find the part.
    holdThenReplace([&] { QVERIFY(clickRecent(0)); });
    QVERIFY(sceneItem(scene, valve));
    QCOMPARE(sceneItem(scene, valve)->sceneBoundingRect(), home);
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"open-cancels-move"_s));
    holdThenReplace([&] { clickFileAction("newAction"); });
    QVERIFY(project.partIds().isEmpty());
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"new-cancels-move"_s));
}

void TestFiles::saveWithAnUntouchedSetPointBoxIsNotAnEdit()
{
    place(u"reducer"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"r"_s)));
    scene->select(window->project().lineParts(Line::Cold).first().id);
    auto *spin = named<QDoubleSpinBox>("setPointSpin");
    QVERIFY(spin && spin->isVisible());
    spin->setFocus();
    const int count = window->undoStack().count();
    clickFileAction("saveAction");
    QCOMPARE(window->undoStack().count(), count);
    QVERIFY(window->undoStack().isClean());
    QCOMPARE(window->windowTitle(), u"r.hydro — HydroBench"_s);
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"save-untouched-box"_s));
}

void TestFiles::quitCancelledKeepsTheWindow()
{
    place(u"ball-valve"_s);
    QVERIFY(answerQuestion("saveChangesCancel", [&] { clickFileAction("quitAction"); }));
    QVERIFY(window->isVisible());
    QVERIFY(!window->undoStack().isClean());
    QCOMPARE(window->project().partIds().size(), 1);
}

void TestFiles::quitThenCancelledSaveAsKeepsTheWindow()
{
    place(u"ball-valve"_s);
    QVERIFY(answerQuestion("saveChangesSave", [&] {
        QVERIFY(onModal<QFileDialog>(
                [](QFileDialog &dialog) {
                    QVERIFY(QTest::qWaitForWindowActive(&dialog));
                    QTest::keyClick(&dialog, Qt::Key_Escape);
                },
                [&] { clickFileAction("quitAction"); }, "saveDialog"));
    }));
    QVERIFY(window->isVisible());
    QVERIFY(!window->undoStack().isClean());
    QCOMPARE(window->windowTitle(), u"Untitled* — HydroBench"_s);
}

void TestFiles::openStartsTheWaterFresh()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    buildUnit(project);
    const QString path = tempPath(u"unit.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", path));
    QVERIFY(pause(*window));
    const QString valve = project.lineParts(Line::Cold).first().id;
    const QString section = project.manifold(Line::Cold).first().id;
    const QString machine = project.fixtures().first().id;
    QVERIFY(simulation.setOpen(valve, 0, true));
    QVERIFY(simulation.setOpen(section, 1, true));
    QVERIFY(simulation.setOn(machine, true));
    QVERIFY(simulation.setFault(machine, FixtureFault::BurstHose));
    simulation.step(30);
    QVERIFY(simulation.elapsed() > 0);
    QVERIFY(!simulation.puddles().isEmpty());

    QVERIFY(chooseFile("openAction", path));
    QVERIFY(!simulation.isOpen(valve, 0));
    QVERIFY(!simulation.isOpen(section, 1));
    QVERIFY(!simulation.isOn(machine));
    QCOMPARE(simulation.fault(machine), FixtureFault::None);
    QCOMPARE(simulation.elapsed(), 0.0);
    QVERIFY(simulation.puddles().isEmpty());
    QVERIFY(named<QAction>("pauseAction")->isChecked());
    QVERIFY(saveScreenshot(*window, u"f10"_s, u"open-fresh-water"_s));
}

// The check valve, rated 10, stands at the riser's pressure with every valve as it starts.
void TestFiles::newStartsWholeAfterAnOverpressuredUnit()
{
    Project &project = window->project();
    Simulation &simulation = window->simulation();
    const auto build = [&project] {
        addPart(project, u"y-strainer"_s, { .line = Line::Cold, .index = 0 });
        const QString check
                = addPart(project, u"check-valve"_s, { .line = Line::Cold, .index = 1 });
        addPart(project, u"ball-valve"_s, { .line = Line::Cold, .index = 2 });
        return check;
    };
    const QString check = build();
    QVERIFY(project.setValue(riserId(Line::Cold), EngineeringValue::DayPressure, 12));
    QVERIFY(simulation.broken().contains(check));
    QCoreApplication::processEvents(); // the toolbar lays out again on the event loop
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"new-before"_s));

    clickFileAction("newAction");
    QVERIFY(project.partIds().isEmpty());
    QCOMPARE(build(), check);
    QCOMPARE(simulation.riserPressure(Line::Cold), RiserPressure);
    QCOMPARE(simulation.broken(), QStringList());
    QVERIFY(saveScreenshot(*window, u"f14"_s, u"new-whole"_s));
}

void TestFiles::damagedOlderRecentFileFailsAndKeepsTheOrder()
{
    place(u"ball-valve"_s);
    const QString older = tempPath(u"older.hydro"_s);
    const QString newer = tempPath(u"newer.hydro"_s);
    QVERIFY(chooseFile("saveAsAction", older));
    QVERIFY(chooseFile("saveAsAction", newer));
    QCOMPARE(recentTexts(), (QStringList{ u"newer.hydro"_s, u"older.hydro"_s }));
    QVERIFY(writeAll(older, "{"));
    const QStringList before = window->project().partIds();

    QString text;
    const bool shown = onModal<QMessageBox>(
            [&](QMessageBox &box) {
                text = box.text();
                QTest::mouseClick(box.button(QMessageBox::Ok), Qt::LeftButton);
            },
            [&] { QVERIFY(clickRecent(1)); }, "fileErrorBox");
    QVERIFY(shown);
    QCOMPARE(text, u"older.hydro is not a HydroBench project file, or it is damaged."_s);
    QCOMPARE(recentTexts(), (QStringList{ u"newer.hydro"_s, u"older.hydro"_s }));
    QCOMPARE(window->project().partIds(), before);
    QCOMPARE(window->filePath(), newer);
}

void TestFiles::cancelledPromptFromOpenRecentKeepsTheList()
{
    place(u"ball-valve"_s);
    QVERIFY(chooseFile("saveAsAction", tempPath(u"one.hydro"_s)));
    QVERIFY(chooseFile("saveAsAction", tempPath(u"two.hydro"_s)));
    place(u"meter"_s);
    const QStringList before = recentTexts();
    QCOMPARE(before, (QStringList{ u"two.hydro"_s, u"one.hydro"_s }));
    const QStringList files = Settings::savedRecentFiles();

    QVERIFY(answerQuestion("saveChangesCancel", [&] { QVERIFY(clickRecent(1)); }));
    QCOMPARE(recentTexts(), before);
    QCOMPARE(Settings::savedRecentFiles(), files);
    QCOMPARE(window->project().lineParts(Line::Cold).size(), 2);
    QCOMPARE(window->filePath(), tempPath(u"two.hydro"_s));
}

void TestFiles::recentMenuTitleFollowsTheLanguage()
{
    auto *recent = named<QMenu>("recentMenu");
    QVERIFY(recent);
    QCOMPARE(recent->title(), u"Open Recent"_s);
    clickLanguage("languageAction_ru");
    QCOMPARE(recent->title(), u"Недавние файлы"_s);
    clickLanguage("languageAction_kk");
    QCOMPARE(recent->title(), u"Соңғы файлдар"_s);
    clickLanguage("languageAction_en");
    QCOMPARE(recent->title(), u"Open Recent"_s);
}

void TestFiles::launchWithAFolderSaysSo()
{
    const QString name = u"a folder"_s;
    QVERIFY(QDir(folder->path()).mkdir(name));
    QCOMPARE(launch({ tempPath(name) }),
             u"a folder is not a HydroBench project file, or it is damaged."_s);
    QVERIFY(window->project().partIds().isEmpty());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
    QVERIFY(recentTexts().isEmpty());
}

void TestFiles::launchWithAnEmptyArgumentStartsEmpty()
{
    const bool shown = onModal<QMessageBox>(
            [](QMessageBox &) {},
            [&] { openFileOnLaunch(*window, { u"hydrobench"_s, QString() }); }, "fileErrorBox");
    QVERIFY(!shown);
    QVERIFY(window->project().partIds().isEmpty());
    QCOMPARE(window->windowTitle(), u"Untitled — HydroBench"_s);
}

QTEST_MAIN(TestFiles)
#include "tst_files.moc"
