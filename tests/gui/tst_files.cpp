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
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>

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
[[maybe_unused]] bool answerQuestion(const char *button, const std::function<void()> &trigger,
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
    return edit && edit->hasFocus() ? edit : nullptr;
}

// Types path into the file dialog's file name field and presses Return.
void typeInFileDialog(QFileDialog &dialog, const QString &path)
{
    QLineEdit *edit = fileNameField(dialog);
    QVERIFY(edit);
    typeText(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

[[maybe_unused]] QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

[[maybe_unused]] bool writeAll(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}
} // namespace

class TestFiles : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void replacedIdGetsItsOwnPicture();
    void dropTransientStateClearsSelectionAndPipe();

private:
    // Opens the File menu and clicks the action.
    [[maybe_unused]] void clickFileAction(const char *name);
    // Clicks the action and types path into the file dialog it opens; whether the dialog showed.
    [[maybe_unused]] bool chooseFile(const char *action, const QString &path);
    [[nodiscard]] QString tempPath(const QString &name) const;
    // Opens File > Open Recent and clicks the entry at index; the submenu stays open if keepOpen.
    [[maybe_unused]] bool clickRecent(int index, bool keepOpen = false);
    // Switches the language through the Language menu.
    [[maybe_unused]] void clickLanguage(const char *action);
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
    // Later tasks: Settings::saveRecentFiles({}) and Settings::saveFileFolder(folder->path()).
    folder = std::make_unique<QTemporaryDir>();
    QVERIFY(folder->isValid());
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

QTEST_MAIN(TestFiles)
#include "tst_files.moc"
