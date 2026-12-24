// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/sceneitems.h"
#include "app/schematicprint.h"
#include "app/schematictext.h"
#include "app/schematicwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/schematic.h"
#include "core/simulation.h"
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
#include <QDeadlineTimer>
#include <QDebug>
#include <QFile>
#include <QFileDialog>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUndoStack>

#include <array>
#include <functional>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
// Runs trigger, and callback on the first modal T that shows meanwhile. Returns whether one showed.
// A modal left open is closed, and after 5 s whatever is modal, so a failed check can't hang.
template<typename T>
bool onModal(const std::function<void(T &)> &callback, const std::function<void()> &trigger)
{
    bool found = false;
    QTimer timer;
    const QDeadlineTimer deadline(5000);
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        QWidget *modal = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<T *>(modal);
        if (dialog) {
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

// Replaces the dialog's file name by path and presses Return, once the name field has the focus
// (docs/windows-ci.md). shown gets the name the dialog proposed.
void typeInFileDialog(QFileDialog &dialog, const QString &path, QString *shown = nullptr)
{
    QVERIFY(QTest::qWaitForWindowActive(&dialog));
    auto *edit = dialog.findChild<QLineEdit *>(u"fileNameEdit"_s);
    QVERIFY(edit && QTest::qWaitFor([&] { return edit->hasFocus(); }));
    if (shown)
        *shown = edit->text();
    QTest::keySequence(edit, QKeySequence::SelectAll);
    QTest::keyClicks(edit, path);
    QTest::keyClick(edit, Qt::Key_Return);
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The label's lines for the project's warnings.
QString warningList(const Project &project)
{
    QStringList lines;
    for (const SchematicWarning &warning : schematicWarnings(project))
        lines << u"⚠ "_s + warningText(project, warning);
    return lines.join(u'\n');
}

bool marksKnownObjects(const SchematicDrawing &drawing, const Project &project)
{
    QStringList known = project.partIds() + QStringList{ riserId(Line::Cold), riserId(Line::Hot) };
    for (const PlacedFixture &fixture : project.fixtures())
        known << fixture.id;
    for (const QString &id : drawing.marks().keys()) {
        if (!known.contains(id))
            return false;
    }
    return true;
}

// The empty rows above and below what is painted on the image's background.
std::pair<int, int> emptyRows(const QImage &image)
{
    const QRgb background = image.pixel(0, 0);
    const auto empty = [&](int y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixel(x, y) != background)
                return false;
        }
        return true;
    };
    int above = 0;
    while (above < image.height() && empty(above))
        ++above;
    int below = 0;
    while (below < image.height() && empty(image.height() - 1 - below))
        ++below;
    return { above, below };
}

QPointF middleOfLongest(const QList<QPointF> &route)
{
    QLineF best;
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QLineF segment(route[i - 1], route[i]);
        if (segment.length() > best.length())
            best = segment;
    }
    return best.center();
}

// The first /MediaBox's size in points; empty if there is none.
QSizeF mediaBox(const QString &path)
{
    static const QRegularExpression box(u"/MediaBox \\[0 0 ([0-9.]+) ([0-9.]+)\\]"_s);
    const auto match = box.match(QString::fromLatin1(readAll(path)));
    return match.hasMatch() ? QSizeF(match.captured(1).toDouble(), match.captured(2).toDouble())
                            : QSizeF();
}

// A symbol for every part of the unit whose type has one (line and side parts, manifold sections
// and ends), and a box for each of the six fixtures.
bool drawsTheWholeUnit(const SchematicDrawing &drawing, const Project &project)
{
    QStringList drawn;
    for (const SchematicSymbol &symbol : drawing.symbols())
        drawn << symbol.object;
    for (const QString &id : project.partIds()) {
        const PartType *type = project.catalog().part(project.part(id)->type);
        if (type->symbol != Symbol::None && !drawn.contains(id)) {
            qWarning() << "no symbol for" << project.designation(id);
            return false;
        }
    }
    return drawing.fixtures().size() == 6;
}

// Saves the page image as it is, as f18-<step>.png.
bool showPage(const QImage &page, const QString &step)
{
    QLabel label;
    label.setPixmap(QPixmap::fromImage(page));
    label.resize(page.size());
    return saveScreenshot(label, u"f18"_s, step);
}
} // namespace

class TestSchematicGui : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void viewMenuOpensTheWindow();
    void opensWideEnoughForTheLabels();
    void keepsTheSizeWhenReopened();
    void restoresAMinimisedWindow();
    void showsNoWarningsForTheTutorialUnit();
    void followsEditsAndUndo();
    void followsNewAndOpen();
    void followsTheLanguage();
    void followsTheTheme();
    void centresTheDrawing();
    void exportPdfByDialog();
    void exportPngByDialog();
    void suggestsTheProjectName();
    void failedExportShowsMessage();
    void worksDuringTutorial();
    void scenarioTutorialUnit();

private:
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return m_window->findChild<T *>(name);
    }
    void chooseFromMenu(const QString &menu, const QString &action);
    // Each leaves a failed check behind rather than returning a value.
    void activateMainWindow();
    void openSchematic();
    void deleteCheckValve();
    [[nodiscard]] SchematicWindow *schematic() const;
    [[nodiscard]] QString warnings() const;
    // Clicks the button and types path in its dialog; whether the dialog showed.
    [[nodiscard]] bool exportByDialog(const QString &button, const QString &path);
    // The name the PDF dialog proposes; the dialog is left with Escape.
    [[nodiscard]] QString suggestedName();

    std::unique_ptr<MainWindow> m_window;
};

void TestSchematicGui::initTestCase()
{
    setupApplication(*qApp); // the app's font, for the screenshots
    useTemporarySettings();
}

void TestSchematicGui::init()
{
    clearSettings();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
    m_window = std::make_unique<MainWindow>();
    m_window->project().replace(tutorialUnit());
    m_window->show();
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
}

void TestSchematicGui::cleanup()
{
    m_window.reset();
}

// The main window also counts as active while its transient schematic window is, so this waits for
// the main window itself.
void TestSchematicGui::activateMainWindow()
{
    m_window->activateWindow();
    QVERIFY(QTest::qWaitFor([this] { return QApplication::activeWindow() == m_window.get(); }));
}

void TestSchematicGui::chooseFromMenu(const QString &menuName, const QString &actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY(menu);
    QVERIFY(action && action->isVisible());
    activateMainWindow();
    // A menu ignores a click where the pointer already was, as after the last click there.
    QTest::mouseMove(m_window.get(), { 1, 1 });
    clickMenuBarItem(*m_window, menu);
    clickMenuItem(menu, action);
    QCoreApplication::processEvents();
}

SchematicWindow *TestSchematicGui::schematic() const
{
    return named<SchematicWindow>(u"schematicWindow"_s);
}

void TestSchematicGui::openSchematic()
{
    chooseFromMenu(u"viewMenu"_s, u"schematicAction"_s);
    QVERIFY(schematic() && schematic()->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(schematic()));
}

QString TestSchematicGui::warnings() const
{
    const auto *label = named<QLabel>(u"schematicWarnings"_s);
    return label ? label->text() : QString();
}

void TestSchematicGui::deleteCheckValve()
{
    auto *canvas = named<CanvasView>(u"canvasView"_s);
    QVERIFY(canvas);
    activateMainWindow();
    const QString valve = partNamed(m_window->project(), u"CV1"_s);
    const PartItem *item = m_window->findChild<EditorScene *>()->partItem(valve);
    QVERIFY(item);
    const QPoint point = viewportPoint(canvas, item->mapToScene(item->boundingRect().center()));
    QVERIFY(canvas->viewport()->rect().contains(point));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, point);
    QCOMPARE(m_window->findChild<EditorScene *>()->selectedPartId(), valve);
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!m_window->project().part(valve));
}

bool TestSchematicGui::exportByDialog(const QString &button, const QString &path)
{
    auto *clicked = named<QPushButton>(button);
    if (!clicked)
        return false;
    return onModal<QFileDialog>([&path](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                [&] { QTest::mouseClick(clicked, Qt::LeftButton); });
}

QString TestSchematicGui::suggestedName()
{
    QString name;
    auto *button = named<QPushButton>(u"schematicPdfButton"_s);
    if (!button)
        return name;
    onModal<QFileDialog>(
            [&](QFileDialog &dialog) {
                QVERIFY(QTest::qWaitForWindowActive(&dialog));
                auto *edit = dialog.findChild<QLineEdit *>(u"fileNameEdit"_s);
                QVERIFY(edit);
                name = edit->text();
                QTest::keyClick(edit, Qt::Key_Escape);
            },
            [&] { QTest::mouseClick(button, Qt::LeftButton); });
    return name;
}

void TestSchematicGui::viewMenuOpensTheWindow()
{
    auto *action = named<QAction>(u"schematicAction"_s);
    QVERIFY(action && schematic());
    QVERIFY(!schematic()->isVisible());
    const QList<QAction *> items = named<QMenu>(u"viewMenu"_s)->actions();
    QCOMPARE(items.indexOf(action), items.indexOf(named<QAction>(u"partsListAction"_s)) + 1);

    openSchematic();
    QVERIFY(action->isChecked());
    QCOMPARE(schematic()->windowTitle(), u"Unit schematic"_s);

    schematic()->close();
    QVERIFY(!action->isChecked());
    QVERIFY(!schematic()->isVisible());

    openSchematic();
    chooseFromMenu(u"viewMenu"_s, u"schematicAction"_s);
    QVERIFY(!action->isChecked());
    QVERIFY(!schematic()->isVisible());
}

void TestSchematicGui::opensWideEnoughForTheLabels()
{
    openSchematic();
    QVERIFY(schematic()->width() >= 700);
    QCOMPARE(schematic()->height(), 800); // the test screen is 1600 x 900 (offscreen.json)

    m_window.reset();
    init();
    chooseFromMenu(u"languageMenu"_s, u"languageAction_ru"_s);
    openSchematic();
    const auto *view = named<QWidget>(u"schematicView"_s);
    QVERIFY(view);
    const QSizeF size = schematic()->drawing().size(); // mm
    const double pixelsPerMm = qMin(view->width() / size.width(), view->height() / size.height());
    QVERIFY2(pixelsPerMm >= 4, qPrintable(QString::number(pixelsPerMm)));
    QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-ru-opening"_s));
}

void TestSchematicGui::keepsTheSizeWhenReopened()
{
    openSchematic();
    QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-en-opening"_s));
    schematic()->resize(600, 650);
    schematic()->close();
    openSchematic();
    QCOMPARE(schematic()->size(), QSize(600, 650));
}

void TestSchematicGui::restoresAMinimisedWindow()
{
    openSchematic();
    schematic()->setWindowState(Qt::WindowMinimized);
    chooseFromMenu(u"viewMenu"_s, u"schematicAction"_s);
    chooseFromMenu(u"viewMenu"_s, u"schematicAction"_s);
    QVERIFY(schematic()->isVisible());
    QVERIFY(!(schematic()->windowState() & Qt::WindowMinimized));
}

void TestSchematicGui::showsNoWarningsForTheTutorialUnit()
{
    openSchematic();
    QCOMPARE(warnings(), u"No warnings"_s);
    QVERIFY(!schematic()->drawing().symbols().isEmpty());
}

void TestSchematicGui::followsEditsAndUndo()
{
    openSchematic();
    deleteCheckValve();
    QCOMPARE(warnings(), warningList(m_window->project()));
    QCOMPARE(warnings().count(u"⚠ "_s), 2);
    QVERIFY(schematic()->drawing().marks().contains(partNamed(m_window->project(), u"WM1"_s)));
    QCoreApplication::processEvents(); // the label's new height is laid out on the event loop
    const auto *label = named<QLabel>(u"schematicWarnings"_s);
    QVERIFY(label->height() >= label->heightForWidth(label->width())); // no line is cut off
    QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-task5"_s));

    QTest::keySequence(named<CanvasView>(u"canvasView"_s), QKeySequence::Undo);
    QCOMPARE(warnings(), u"No warnings"_s);
    QVERIFY(schematic()->drawing().marks().isEmpty());
}

void TestSchematicGui::followsNewAndOpen()
{
    const QTemporaryDir folder;
    openSchematic();
    deleteCheckValve();
    const QString path = folder.filePath(u"unit.hydro"_s);
    QString error;
    QVERIFY(saveProject(path, m_window->project(), error));
    m_window->undoStack().setClean(); // so that New asks nothing

    chooseFromMenu(u"fileMenu"_s, u"newAction"_s);
    QVERIFY(m_window->project().partIds().isEmpty());
    QVERIFY(schematic()->drawing().symbols().isEmpty());
    QVERIFY(schematic()->drawing().marks().isEmpty());

    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                 [&] { chooseFromMenu(u"fileMenu"_s, u"openAction"_s); }));
    QVERIFY(!schematic()->drawing().symbols().isEmpty());
    QVERIFY(!schematic()->drawing().marks().isEmpty());
    QVERIFY(marksKnownObjects(schematic()->drawing(), m_window->project()));
    QCOMPARE(warnings(), warningList(m_window->project()));
}

void TestSchematicGui::followsTheLanguage()
{
    openSchematic();
    chooseFromMenu(u"languageMenu"_s, u"languageAction_ru"_s);
    QCOMPARE(schematic()->windowTitle(), u"Схема узла"_s);
    QCOMPARE(warnings(), u"Замечаний нет"_s);
    QCOMPARE(named<QAction>(u"schematicAction"_s)->text(), u"Схема узла"_s);
    QCOMPARE(named<QPushButton>(u"schematicPdfButton"_s)->text(), u"Сохранить в PDF…"_s);
    QCOMPARE(named<QPushButton>(u"schematicPngButton"_s)->text(), u"Сохранить в PNG…"_s);
}

void TestSchematicGui::followsTheTheme()
{
    openSchematic();
    deleteCheckValve();
    const auto *label = named<QLabel>(u"schematicWarnings"_s);
    auto *view = named<QWidget>(u"schematicView"_s);
    QVERIFY(label && view);
    QCOMPARE(label->palette().color(QPalette::WindowText), Theme::warningColor());
    const QImage dark = view->grab().toImage();

    Theme::apply(Theme::Mode::Light);
    QCoreApplication::processEvents();
    QCOMPARE(label->palette().color(QPalette::WindowText), Theme::warningColor());
    QVERIFY(view->grab().toImage() != dark);
    QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-task5-light"_s));
}

void TestSchematicGui::centresTheDrawing()
{
    openSchematic();
    schematic()->resize(500, 1400); // the width binds, so much height is spare
    QCoreApplication::processEvents();
    auto *view = named<QWidget>(u"schematicView"_s);
    QVERIFY(view);
    const auto [above, below] = emptyRows(view->grab().toImage());
    QVERIFY(above + below > 300);
    QVERIFY2(qAbs(above - below) <= 10, qPrintable(u"%1 above, %2 below"_s.arg(above).arg(below)));
}

void TestSchematicGui::exportPdfByDialog()
{
    const QTemporaryDir folder;
    openSchematic();
    deleteCheckValve(); // an unsaved edit on the stack
    const int index = m_window->undoStack().index();
    const bool clean = m_window->undoStack().isClean();

    const QString path = folder.filePath(u"unit.pdf"_s);
    QVERIFY(exportByDialog(u"schematicPdfButton"_s, path));
    QVERIFY(readAll(path).startsWith("%PDF"));
    QCOMPARE(m_window->undoStack().index(), index);
    QCOMPARE(m_window->undoStack().isClean(), clean);
    QCOMPARE(Settings::savedFileFolder(), folder.path());
}

void TestSchematicGui::exportPngByDialog()
{
    const QTemporaryDir folder;
    openSchematic();
    const int index = m_window->undoStack().index();

    const QString path = folder.filePath(u"unit.png"_s);
    QVERIFY(exportByDialog(u"schematicPngButton"_s, path));
    QCOMPARE(QImage(path).size(), QSize(1654, 2339));
    QCOMPARE(m_window->undoStack().index(), index);
    QVERIFY(m_window->undoStack().isClean());
    QCOMPARE(Settings::savedFileFolder(), folder.path());
}

void TestSchematicGui::suggestsTheProjectName()
{
    const QTemporaryDir folder;
    openSchematic();
    QCOMPARE(suggestedName(), u"Untitled - schematic.pdf"_s);

    const QString path = folder.filePath(u"Flat 12"_s);
    QVERIFY(onModal<QFileDialog>([&](QFileDialog &dialog) { typeInFileDialog(dialog, path); },
                                 [&] { chooseFromMenu(u"fileMenu"_s, u"saveAsAction"_s); }));
    QCOMPARE(suggestedName(), u"Flat 12 - schematic.pdf"_s);
}

void TestSchematicGui::failedExportShowsMessage()
{
    const QTemporaryDir folder;
    openSchematic();
    const QString missing = folder.filePath(u"missing/unit.pdf"_s);
    auto *window = schematic();
    QString text;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &box) {
                QCOMPARE(box.objectName(), u"exportErrorBox"_s);
                text = box.text();
            },
            [&] { QVERIFY(!window->savePdf(missing)); }));
    QVERIFY2(text.startsWith(u"Can't save unit.pdf: "_s), qPrintable(text));
    QVERIFY(!QFile::exists(missing));
}

void TestSchematicGui::worksDuringTutorial()
{
    const QTemporaryDir folder;
    m_window->startTutorial(pageOf(u"cold-manifold"_s));
    QCoreApplication::processEvents(); // the dock's layout is posted
    auto *controller = m_window->findChild<TutorialController *>();
    QVERIFY(controller);
    const int page = controller->tutorial().step();
    const QList<QRectF> rings = sceneRings(*m_window);
    QVERIFY(!rings.isEmpty());

    openSchematic();
    const QString path = folder.filePath(u"tutorial.png"_s);
    QVERIFY(exportByDialog(u"schematicPngButton"_s, path));
    QVERIFY(!QImage(path).isNull());
    QVERIFY(m_window->tutorialRunning());
    QCOMPARE(controller->tutorial().step(), page);
    QCOMPARE(sceneRings(*m_window), rings);
}

// The design's scenario: the roadmap's, on the tutorial's unit and its six fixtures.
void TestSchematicGui::scenarioTutorialUnit()
{
    const QTemporaryDir folder;
    const Project &project = m_window->project();
    auto *canvas = named<CanvasView>(u"canvasView"_s);
    const auto *scene = m_window->findChild<EditorScene *>();
    const QString valve = partNamed(project, u"CV1"_s);
    const QString meter = partNamed(project, u"WM1"_s);
    const QString noCheckValve = u"⚠ WM1: no check valve after the meter\n"_s;
    const QString backflow
            = u"⚠ Cold line: no check valve; water can flow back into the riser through fixtures 1, 2, 3"_s;
    const QString cv1Removed = noCheckValve + backflow;

    // 1. No warnings, the whole unit drawn.
    openSchematic();
    QCOMPARE(warnings(), u"No warnings"_s);
    QVERIFY(drawsTheWholeUnit(schematic()->drawing(), project));
    QVERIFY(schematic()->drawing().marks().isEmpty());
    QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-clean"_s));

    // 2. CV1 deleted on the canvas, then undone.
    deleteCheckValve();
    QCOMPARE(warnings(), cv1Removed);
    QStringList marked = schematic()->drawing().marks().keys();
    marked.sort();
    QStringList expected{ meter, riserId(Line::Cold) };
    expected.sort();
    QCOMPARE(marked, expected);
    QCoreApplication::processEvents(); // the label's new height is laid out on the event loop
    QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-cv1-removed"_s));
    QTest::keySequence(canvas, QKeySequence::Undo);
    QCOMPARE(warnings(), u"No warnings"_s);
    QVERIFY(project.part(valve));

    // 3. The toilet's pipe deleted on the canvas, then undone.
    const QString toilet = fixtureOf(project, u"toilet-cistern"_s);
    const Pipe *fed = project.pipeOn({ toilet, u"cold"_s });
    QVERIFY(fed);
    const QString pipe = fed->id;
    const QPointF onPipe = middleOfLongest(project.pipeRoutes().value(pipe));
    activateMainWindow();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {}, viewportPoint(canvas, onPipe));
    QCOMPARE(scene->selectedPipeId(), pipe);
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.pipeOn({ toilet, u"cold"_s }));
    QCOMPARE(warnings(), u"⚠ Toilet cistern (4): no feed"_s);
    QCOMPARE(schematic()->drawing().marks().keys(), QStringList{ toilet });
    QCoreApplication::processEvents();
    QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-no-feed"_s));
    QTest::keySequence(canvas, QKeySequence::Undo);
    QCOMPARE(warnings(), u"No warnings"_s);
    QVERIFY(project.pipeOn({ toilet, u"cold"_s }));

    // 4. Both exports, with an unsaved edit and water standing; nothing of either changes.
    deleteCheckValve();
    Simulation &simulation = m_window->simulation();
    const QString inlet = partNamed(project, u"BV1"_s);
    const QString mixer = fixtureOf(project, u"kitchen-mixer"_s);
    QVERIFY(simulation.setOpen(inlet, 0, !simulation.isOpen(inlet)));
    QVERIFY(simulation.setOn(mixer, true));
    auto *pause = named<QAction>(u"pauseAction"_s);
    QVERIFY(pause);
    pause->trigger(); // the clock stands, so that only an export could change the water
    QCoreApplication::processEvents();
    const bool open = simulation.isOpen(inlet);
    const double elapsed = simulation.elapsed();
    const double flow = simulation.fixtureFlow(mixer);
    const QString selected = scene->selectedPartId();
    const QImage board = canvas->grab().toImage();
    const int index = m_window->undoStack().index();
    const int commands = m_window->undoStack().count();
    QVERIFY(!m_window->undoStack().isClean());
    const QString title = m_window->windowTitle();
    QVERIFY(title.contains(u'*'));

    const QString pdf = folder.filePath(u"unit.pdf"_s);
    QVERIFY(exportByDialog(u"schematicPdfButton"_s, pdf));
    QVERIFY(readAll(pdf).startsWith("%PDF"));
    const QSizeF box = mediaBox(pdf);
    QVERIFY2(qAbs(box.width() - 595.28) <= 1 && qAbs(box.height() - 841.89) <= 1,
             qPrintable(u"%1 x %2"_s.arg(box.width()).arg(box.height())));
    const QString png = folder.filePath(u"unit.png"_s);
    QVERIFY(exportByDialog(u"schematicPngButton"_s, png));
    const QImage page(png);
    QCOMPARE(page.size(), QSize(1654, 2339));
    QCOMPARE(page.pixelColor(0, 0), QColor(Qt::white));
    QVERIFY(showPage(page, u"page-en"_s));

    QCOMPARE(simulation.isOpen(inlet), open);
    QVERIFY(simulation.isOn(mixer));
    QCOMPARE(simulation.elapsed(), elapsed);
    QCOMPARE(simulation.fixtureFlow(mixer), flow);
    QCOMPARE(scene->selectedPartId(), selected);
    QCOMPARE(canvas->grab().toImage(), board);
    QCOMPARE(m_window->undoStack().index(), index);
    QCOMPARE(m_window->undoStack().count(), commands);
    QVERIFY(!m_window->undoStack().isClean());
    QCOMPARE(m_window->windowTitle(), title);

    // 5. A folder that doesn't exist.
    const QString missing = folder.filePath(u"missing/unit.pdf"_s);
    QString message;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &error) {
                QCOMPARE(error.objectName(), u"exportErrorBox"_s);
                message = error.text();
            },
            [&] { QVERIFY(exportByDialog(u"schematicPdfButton"_s, missing)); }));
    QVERIFY2(message.startsWith(u"Can't save unit.pdf: "_s), qPrintable(message));
    QVERIFY(!QFile::exists(missing));

    // 6. Russian and Kazakh: the window and the page, with CV1 still removed. Both drawings are
    // wider than portrait A4 takes, so the pages are landscape.
    const std::array<std::pair<QString, QString>, 2> languages{ {
            { u"ru"_s, u"⚠ WM1: после счётчика нет обратного клапана"_s },
            { u"kk"_s, u"⚠ WM1: есептегіштен кейін кері клапан жоқ"_s },
    } };
    for (const auto &[code, first] : languages) {
        chooseFromMenu(u"languageMenu"_s, u"languageAction_"_s + code);
        QCOMPARE(warnings(), warningList(project));
        QVERIFY2(warnings().startsWith(first), qPrintable(warnings()));
        QCoreApplication::processEvents();
        QVERIFY(saveScreenshot(*schematic(), u"f18"_s, u"window-"_s + code));
        const QString path = folder.filePath(code + u".png"_s);
        QVERIFY(exportByDialog(u"schematicPngButton"_s, path));
        const QImage translated(path);
        QCOMPARE(translated.size(), QSize(2339, 1654));
        QVERIFY(showPage(translated, u"page-"_s + code));
    }
    chooseFromMenu(u"languageMenu"_s, u"languageAction_en"_s);

    // 7. During the tutorial the window opens and exports, and the page doesn't change.
    chooseFromMenu(u"viewMenu"_s, u"schematicAction"_s);
    QVERIFY(!schematic()->isVisible());
    m_window->undoStack().setClean();
    m_window->startTutorial(pageOf(u"cold-manifold"_s));
    QCoreApplication::processEvents(); // the dock's layout is posted
    auto *controller = m_window->findChild<TutorialController *>();
    QVERIFY(controller);
    const int step = controller->tutorial().step();
    const QList<QRectF> rings = sceneRings(*m_window);
    QVERIFY(!rings.isEmpty());
    openSchematic();
    const QString during = folder.filePath(u"tutorial.pdf"_s);
    QVERIFY(exportByDialog(u"schematicPdfButton"_s, during));
    QVERIFY(readAll(during).startsWith("%PDF"));
    QVERIFY(m_window->tutorialRunning());
    QCOMPARE(controller->tutorial().step(), step);
    QCOMPARE(sceneRings(*m_window), rings);
}

QTEST_MAIN(TestSchematicGui)
#include "tst_schematicgui.moc"
