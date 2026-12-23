// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/partslistpanel.h"
#include "app/partslisttext.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "core/partslist.h"
#include "core/project.h"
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
#include <QComboBox>
#include <QDate>
#include <QDeadlineTimer>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStyle>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>

#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
enum Column : std::uint8_t {
    ItemColumn,
    DesignationColumn,
    QtyColumn,
    UnitColumn,
    BrandColumn,
    ModelColumn,
    ArticleColumn
};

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

// The CSV's lines without the BOM; empty if there is no BOM.
QStringList csvRead(const QString &path)
{
    const QByteArray bytes = readAll(path);
    if (!bytes.startsWith("\xEF\xBB\xBF"))
        return {};
    return QString::fromUtf8(bytes.mid(3)).split(u"\r\n"_s);
}

int pdfPages(const QByteArray &pdf)
{
    static const QRegularExpression page(u"/Type /Page\\b"_s);
    return static_cast<int>(QString::fromLatin1(pdf).count(page));
}

// The document's pages one below another, at twice their size.
bool savePages(QTextDocument &document, const QString &step)
{
    const QSize all(document.pageSize().toSize().width(), document.size().toSize().height());
    QImage image(all * 2, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.scale(2, 2);
    document.drawContents(&painter, QRectF(QPointF(), all));
    painter.end();
    QLabel preview;
    preview.setPixmap(QPixmap::fromImage(image));
    preview.resize(image.size());
    return saveScreenshot(preview, u"f16"_s, step);
}

QString today(Language language)
{
    return languageLocale(language).toString(QDate::currentDate(), QLocale::ShortFormat);
}
} // namespace

class TestPartsListGui : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void notOpenAtLaunch();
    void menuOpensAndClosesIt();
    void tabbedWithResults();
    void spansTheWindowWhileShown();
    void rowsFollowTheBoard();
    void selectorsListTheirBrands();
    void brandFillsItsRows();
    void brandsAreRemembered();
    void unknownSavedBrandFallsBack();
    void languageSwitchKeepsBrands();
    void kazakhAndRussianFit();
    void csvHasHeadingThenTable();
    void noProductColumnsWithAnyBrand();
    void sealingAmountsRoundUp();
    void pdfIsA4();
    void longListBreaksOntoPages();
    void quotedNameAndAddedSuffix();
    void emptyBoardExports();
    void savesByTheDialogs();
    void missingFolderShowsTheError();
    void tutorialButtonOpensTheList();
    void viewMenuTicksTheTutorialPage();
    void tutorialButtonTicksWithTheListAlreadyOpen();
    void tutorialNextOpensTheList();
    void scenario();

private:
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return m_window->findChild<T *>(name);
    }
    void openWindow();
    void chooseFromMenu(const QString &menu, const QString &action);
    void openPartsList();
    void startPartsListPage();
    [[nodiscard]] Tutorial &tutorial() const;
    void closeDock(const QString &dockName);
    void chooseBrand(const QString &combo, const QString &brand);
    [[nodiscard]] bool shown(const QString &dockName) const;
    [[nodiscard]] bool inFront(const QString &dockName) const;
    [[nodiscard]] QStringList header() const;
    // The cells of the first row with that item; empty if there is none.
    [[nodiscard]] QStringList row(const QString &item) const;
    [[nodiscard]] QStringList items(const QString &combo) const;
    void checkNothingElided();
    [[nodiscard]] PartsListPanel *panel() const;
    void click(const QString &button);

    std::unique_ptr<MainWindow> m_window;
};

void TestPartsListGui::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPartsListGui::init()
{
    clearSettings();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
}

void TestPartsListGui::cleanup()
{
    m_window.reset();
}

void TestPartsListGui::openWindow()
{
    m_window = std::make_unique<MainWindow>();
    m_window->project().replace(tutorialUnit());
    m_window->show();
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
}

void TestPartsListGui::chooseFromMenu(const QString &menuName, const QString &actionName)
{
    auto *menu = named<QMenu>(menuName);
    auto *action = named<QAction>(actionName);
    QVERIFY(menu);
    QVERIFY(action && action->isVisible());
    // A menu ignores a click where the pointer already was, as after the last click there.
    QTest::mouseMove(m_window.get(), { 1, 1 });
    clickMenuBarItem(*m_window, menu);
    clickMenuItem(menu, action);
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    QCoreApplication::processEvents(); // the docks are laid out on the event loop
}

void TestPartsListGui::openPartsList()
{
    chooseFromMenu(u"viewMenu"_s, u"partsListAction"_s);
    QVERIFY(shown(u"partsListDock"_s));
}

void TestPartsListGui::startPartsListPage()
{
    m_window->startTutorial(pageOf(u"parts-list"_s));
    QCoreApplication::processEvents(); // the dock's layout is posted
}

Tutorial &TestPartsListGui::tutorial() const
{
    return m_window->findChild<TutorialController *>()->tutorial();
}

void TestPartsListGui::closeDock(const QString &dockName)
{
    auto *dock = named<QDockWidget>(dockName);
    QVERIFY(dock);
    auto *button = dock->findChild<QAbstractButton *>(u"qt_dockwidget_closebutton"_s);
    QVERIFY(button && button->isVisible());
    QTest::mouseClick(button, Qt::LeftButton);
    QCoreApplication::processEvents();
}

void TestPartsListGui::chooseBrand(const QString &combo, const QString &brand)
{
    auto *box = named<QComboBox>(combo);
    QVERIFY(box && box->isVisible());
    chooseComboItem(box, brand);
    QCOMPARE(box->currentText(), brand);
}

bool TestPartsListGui::shown(const QString &dockName) const
{
    const auto *dock = named<QDockWidget>(dockName);
    return dock && !dock->isHidden();
}

// A tab behind another has nothing of itself on screen.
bool TestPartsListGui::inFront(const QString &dockName) const
{
    const auto *dock = named<QDockWidget>(dockName);
    return dock && dock->isVisible() && !dock->widget()->visibleRegion().isEmpty();
}

QStringList TestPartsListGui::header() const
{
    QStringList texts;
    const auto *table = named<QTableWidget>(u"partsTable"_s);
    for (int column = 0; table && column < table->columnCount(); ++column)
        texts << table->horizontalHeaderItem(column)->text();
    return texts;
}

QStringList TestPartsListGui::row(const QString &item) const
{
    QStringList cells;
    const auto *table = named<QTableWidget>(u"partsTable"_s);
    for (int r = 0; table && r < table->rowCount(); ++r) {
        if (table->item(r, ItemColumn)->text() != item)
            continue;
        for (int column = 0; column < table->columnCount(); ++column)
            cells << table->item(r, column)->text();
        break;
    }
    return cells;
}

QStringList TestPartsListGui::items(const QString &combo) const
{
    QStringList texts;
    const auto *box = named<QComboBox>(combo);
    for (int i = 0; box && i < box->count(); ++i)
        texts << box->itemText(i);
    return texts;
}

void TestPartsListGui::checkNothingElided()
{
    const auto *table = named<QTableWidget>(u"partsTable"_s);
    QVERIFY(table && table->rowCount() > 0);
    const int margin
            = table->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, table) + 1;
    const QFontMetrics metrics = table->fontMetrics();
    for (int column = 0; column < table->columnCount(); ++column) {
        const QHeaderView *head = table->horizontalHeader();
        const QString title = table->horizontalHeaderItem(column)->text();
        QVERIFY2(metrics.horizontalAdvance(title) <= head->sectionSize(column), qPrintable(title));
        for (int r = 0; r < table->rowCount(); ++r) {
            const QString text = table->item(r, column)->text();
            const int width = table->columnWidth(column) - 2 * margin;
            const QRect needed
                    = metrics.boundingRect(QRect(0, 0, width, 10000), Qt::TextWordWrap, text);
            QVERIFY2(needed.width() <= width && needed.height() <= table->rowHeight(r),
                     qPrintable(text));
        }
    }
}

void TestPartsListGui::notOpenAtLaunch()
{
    openWindow();
    auto *action = named<QAction>(u"partsListAction"_s);
    QVERIFY(action);
    QVERIFY(action->isCheckable() && !action->isChecked() && action->isVisible());
    QVERIFY(named<QDockWidget>(u"partsListDock"_s));
    QVERIFY(!shown(u"partsListDock"_s));

    // Its open state isn't remembered.
    openPartsList();
    m_window.reset();
    openWindow();
    QVERIFY(!shown(u"partsListDock"_s));
    QVERIFY(!named<QAction>(u"partsListAction"_s)->isChecked());
}

void TestPartsListGui::menuOpensAndClosesIt()
{
    openWindow();
    auto *action = named<QAction>(u"partsListAction"_s);
    QVERIFY(action);
    for (const bool details : { false, true }) {
        if (details)
            chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
        openPartsList();
        QVERIFY(action->isChecked());
        QVERIFY(inFront(u"partsListDock"_s));
        QCOMPARE(named<QDockWidget>(u"partsListDock"_s)->windowTitle(), u"Parts list"_s);
        QCOMPARE(m_window->dockWidgetArea(named<QDockWidget>(u"partsListDock"_s)),
                 Qt::BottomDockWidgetArea);
        chooseFromMenu(u"viewMenu"_s, u"partsListAction"_s);
        QVERIFY(!shown(u"partsListDock"_s));
        openPartsList();
        closeDock(u"partsListDock"_s);
        QVERIFY(!shown(u"partsListDock"_s));
        QVERIFY(!action->isChecked());
    }
    // View → Parts list is the only way in.
    QVERIFY(!named<QDockWidget>(u"partsListDock"_s)->toggleViewAction()->isVisible());
}

void TestPartsListGui::tabbedWithResults()
{
    openWindow();
    openPartsList();
    chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
    auto *parts = named<QDockWidget>(u"partsListDock"_s);
    auto *results = named<QDockWidget>(u"resultsDock"_s);
    QVERIFY(results && shown(u"resultsDock"_s));
    QVERIFY(m_window->tabifiedDockWidgets(parts).contains(results));
    QVERIFY(inFront(u"resultsDock"_s));
    chooseFromMenu(u"viewMenu"_s, u"partsListAction"_s);
    openPartsList();
    QVERIFY(inFront(u"partsListDock"_s));
    QVERIFY(!inFront(u"resultsDock"_s));
    QVERIFY(saveScreenshot(*m_window, u"f16"_s, u"tabbed-with-results"_s));

    closeDock(u"partsListDock"_s);
    QVERIFY(!shown(u"partsListDock"_s));
    QVERIFY(!named<QAction>(u"partsListAction"_s)->isChecked());
    QVERIFY(inFront(u"resultsDock"_s));
    QVERIFY(named<QAction>(u"resultsAction"_s)->isChecked());
}

// While the list shows, the bottom area is the window's width; without it Results is under the
// board.
void TestPartsListGui::spansTheWindowWhileShown()
{
    openWindow();
    chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
    const auto *results = named<QDockWidget>(u"resultsDock"_s);
    const auto *parts = named<QDockWidget>(u"partsListDock"_s);
    QVERIFY(results && parts && shown(u"resultsDock"_s));
    QVERIFY(results->width() < m_window->width());

    openPartsList();
    QCOMPARE(parts->width(), m_window->width());
    closeDock(u"partsListDock"_s);
    QVERIFY(results->width() < m_window->width());
    QCOMPARE(m_window->corner(Qt::BottomLeftCorner), Qt::LeftDockWidgetArea);
    QCOMPARE(m_window->corner(Qt::BottomRightCorner), Qt::RightDockWidgetArea);

    // Results coming while the list shows leaves the list its width.
    chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
    openPartsList();
    chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
    QVERIFY(shown(u"resultsDock"_s));
    QCOMPARE(results->width(), m_window->width());
    chooseFromMenu(u"viewMenu"_s, u"resultsAction"_s);
    QVERIFY(!shown(u"resultsDock"_s));
    QCOMPARE(parts->width(), m_window->width());
    chooseFromMenu(u"viewMenu"_s, u"partsListAction"_s);
    QCOMPARE(m_window->corner(Qt::BottomLeftCorner), Qt::BottomDockWidgetArea);
    QCOMPARE(m_window->corner(Qt::BottomRightCorner), Qt::BottomDockWidgetArea);
}

void TestPartsListGui::rowsFollowTheBoard()
{
    openWindow();
    openPartsList();
    QCOMPARE(header(),
             (QStringList{ u"Item"_s, u"Designation"_s, u"Qty"_s, u"Unit"_s, u"Brand"_s, u"Model"_s,
                           u"Article"_s }));
    QCOMPARE(row(u"Ball valve ½″"_s),
             (QStringList{ u"Ball valve ½″"_s, u"BV1, BV2"_s, u"2"_s, u"pcs"_s, {}, {}, {} }));
    QCOMPARE(row(u"Water meter ¾″"_s).value(QtyColumn), u"2"_s);
    QCOMPARE(row(u"Nipple ½″"_s).value(QtyColumn), u"10"_s);
    QCOMPARE(row(u"Gasket ¾″"_s).value(QtyColumn), u"4"_s);
    QCOMPARE(row(u"PPR pipe 20 (welded)"_s).mid(QtyColumn, 2), (QStringList{ u"38.5"_s, u"m"_s }));
    QCOMPARE(row(u"PPR 20 × ½″ F"_s).value(QtyColumn), u"9"_s);
    QCOMPARE(row(u"PPR 20 × ½″ M"_s).value(QtyColumn), u"9"_s);
    QCOMPARE(row(u"Flax"_s).value(UnitColumn), u"g"_s);

    Project &project = m_window->project();
    const QString machine = fixtureOf(project, u"washing-machine"_s);
    const Pipe *pipe = project.pipeOn({ machine, u"cold"_s });
    QVERIFY(pipe);
    const double left = 38.5 - pipe->length;
    chooseFromMenu(u"viewMenu"_s, u"fitAction"_s);
    auto *canvas = named<CanvasView>(u"canvasView"_s);
    const PartItem *item = m_window->findChild<EditorScene *>()->partItem(machine);
    QVERIFY(item);
    const QRectF rect = item->sceneBoundingRect();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, { rect.left() + 15, rect.center().y() }));
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.fixture(machine));
    QCOMPARE(row(u"PPR pipe 20 (welded)"_s).value(QtyColumn), QString::number(left, 'f', 1));
    QCOMPARE(row(u"PPR 20 × ½″ F"_s).value(QtyColumn).toInt()
                     + row(u"PPR 20 × ½″ M"_s).value(QtyColumn).toInt(),
             16);
}

void TestPartsListGui::selectorsListTheirBrands()
{
    openWindow();
    openPartsList();
    const Catalog &catalog = m_window->project().catalog();
    QCOMPARE(items(u"plumbingBrandCombo"_s),
             QStringList{ u"Any brand"_s } + productBrands(catalog, BrandGroup::Plumbing));
    QCOMPARE(items(u"leakProtectionBrandCombo"_s),
             (QStringList{ u"Any brand"_s, u"Gidrolock"_s, u"Neptun"_s, u"Аквасторож"_s }));
    QCOMPARE(items(u"sealingBrandCombo"_s),
             (QStringList{ u"Any brand"_s, u"Loctite"_s, u"Tangit"_s, u"Unipak"_s }));
}

void TestPartsListGui::brandFillsItsRows()
{
    openWindow();
    openPartsList();
    chooseBrand(u"plumbingBrandCombo"_s, u"Valtec"_s);
    const QStringList valve = row(u"Ball valve ½″"_s);
    QCOMPARE(valve.value(BrandColumn), u"Valtec"_s);
    QVERIFY(!valve.value(ModelColumn).isEmpty() && !valve.value(ArticleColumn).isEmpty());
    QCOMPARE(row(u"Union ½″"_s).mid(BrandColumn), (QStringList{ {}, {}, {} }));
    QCOMPARE(row(u"Flax"_s).value(BrandColumn), QString());

    chooseBrand(u"sealingBrandCombo"_s, u"Unipak"_s);
    const QStringList flax = row(u"Flax"_s);
    QCOMPARE(flax.mid(QtyColumn, 3), (QStringList{ u"1"_s, u"pack"_s, u"Unipak"_s }));
    QCOMPARE(row(u"Ball valve ½″"_s), valve);
}

void TestPartsListGui::brandsAreRemembered()
{
    openWindow();
    openPartsList();
    chooseBrand(u"plumbingBrandCombo"_s, u"Valtec"_s);
    chooseBrand(u"leakProtectionBrandCombo"_s, u"Neptun"_s);
    chooseBrand(u"sealingBrandCombo"_s, u"Tangit"_s);
    m_window.reset();
    openWindow();
    openPartsList();
    QCOMPARE(named<QComboBox>(u"plumbingBrandCombo"_s)->currentText(), u"Valtec"_s);
    QCOMPARE(named<QComboBox>(u"leakProtectionBrandCombo"_s)->currentText(), u"Neptun"_s);
    QCOMPARE(named<QComboBox>(u"sealingBrandCombo"_s)->currentText(), u"Tangit"_s);
    QCOMPARE(row(u"Ball valve ½″"_s).value(BrandColumn), u"Valtec"_s);
}

void TestPartsListGui::unknownSavedBrandFallsBack()
{
    Settings::saveBrand(BrandGroup::Plumbing, u"Gone"_s);
    openWindow();
    openPartsList();
    auto *combo = named<QComboBox>(u"plumbingBrandCombo"_s);
    QVERIFY(combo);
    QCOMPARE(combo->currentIndex(), 0);
    QCOMPARE(combo->currentText(), u"Any brand"_s);
    QCOMPARE(row(u"Ball valve ½″"_s).value(BrandColumn), QString());
}

void TestPartsListGui::languageSwitchKeepsBrands()
{
    openWindow();
    openPartsList();
    chooseBrand(u"plumbingBrandCombo"_s, u"Valtec"_s);
    chooseFromMenu(u"languageMenu"_s, u"languageAction_ru"_s);
    QCOMPARE(named<QDockWidget>(u"partsListDock"_s)->windowTitle(), u"Список деталей"_s);
    QCOMPARE(header(),
             (QStringList{ u"Наименование"_s, u"Обозначение"_s, u"Кол-во"_s, u"Ед."_s, u"Бренд"_s,
                           u"Модель"_s, u"Артикул"_s }));
    QCOMPARE(row(u"Шаровой кран ½″"_s).mid(UnitColumn, 2), (QStringList{ u"шт."_s, u"Valtec"_s }));
    QCOMPARE(row(u"Труба PPR 20 (сварка)"_s).mid(QtyColumn, 2), (QStringList{ u"38,5"_s, u"м"_s }));
    QCOMPARE(named<QComboBox>(u"plumbingBrandCombo"_s)->currentText(), u"Valtec"_s);
    QCOMPARE(named<QComboBox>(u"sealingBrandCombo"_s)->currentText(), u"Любой бренд"_s);
}

void TestPartsListGui::kazakhAndRussianFit()
{
    openWindow();
    m_window->resize(1280, 800);
    openPartsList();
    chooseBrand(u"plumbingBrandCombo"_s, u"Valtec"_s);
    chooseBrand(u"leakProtectionBrandCombo"_s, u"Gidrolock"_s);
    chooseBrand(u"sealingBrandCombo"_s, u"Unipak"_s);
    for (const bool tabbed : { false, true }) {
        if (tabbed) {
            chooseFromMenu(u"settingsMenu"_s, u"engineeringDetailsAction"_s);
            chooseFromMenu(u"viewMenu"_s, u"partsListAction"_s);
            openPartsList(); // in front of Results' tab
            QVERIFY(shown(u"resultsDock"_s) && inFront(u"partsListDock"_s));
        }
        for (const Language language : { Language::English, Language::Russian, Language::Kazakh }) {
            chooseFromMenu(u"languageMenu"_s, u"languageAction_"_s + languageCode(language));
            QCOMPARE(m_window->size(), QSize(1280, 800));
            const QString name = (tabbed ? u"tabbed-"_s : u"panel-"_s) + languageCode(language);
            QVERIFY(saveScreenshot(*m_window, u"f16"_s, name));
            checkNothingElided();
            auto *table = named<QTableWidget>(u"partsTable"_s);
            QVERIFY2(!table->horizontalScrollBar()->isVisible(), qPrintable(name));
            table->scrollToBottom();
            QVERIFY(saveScreenshot(*m_window, u"f16"_s, name + u"-end"_s));
            table->scrollToTop();
        }
    }
}

PartsListPanel *TestPartsListGui::panel() const
{
    return m_window->findChild<PartsListPanel *>();
}

void TestPartsListGui::click(const QString &button)
{
    auto *box = named<QPushButton>(button);
    QVERIFY(box && box->isVisible());
    QTest::mouseClick(box, Qt::LeftButton);
}

void TestPartsListGui::csvHasHeadingThenTable()
{
    openWindow();
    openPartsList();
    chooseBrand(u"sealingBrandCombo"_s, u"Unipak"_s);
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"list.csv"_s);
    QVERIFY(panel()->saveCsv(path));
    QStringList lines = csvRead(path);
    QCOMPARE(lines.mid(0, 8),
             (QStringList{ u"Parts list"_s, u"Project;Untitled"_s,
                           u"Date;"_s + today(Language::English), u"Plumbing;Any brand"_s,
                           u"Leak protection;Any brand"_s, u"Sealing;Unipak"_s, QString(),
                           u"Item;Designation;Qty;Unit;Brand;Model;Article"_s }));
    const auto *table = named<QTableWidget>(u"partsTable"_s);
    QCOMPARE(lines.size(), 8 + table->rowCount() + 1); // the last CRLF
    QVERIFY(lines.contains(u"Ball valve ½″;BV1, BV2;2;pcs;;;"_s));
    QVERIFY(lines.contains(u"PPR pipe 20 (welded);;38.5;m;;;"_s));

    chooseFromMenu(u"languageMenu"_s, u"languageAction_ru"_s);
    QVERIFY(panel()->saveCsv(path));
    lines = csvRead(path);
    QCOMPARE(lines.mid(0, 4),
             (QStringList{ u"Список деталей"_s, u"Проект;Без имени"_s,
                           u"Дата;"_s + today(Language::Russian), u"Сантехника;Любой бренд"_s }));
    QVERIFY(lines.contains(u"Труба PPR 20 (сварка);;38,5;м;;;"_s));
}

void TestPartsListGui::noProductColumnsWithAnyBrand()
{
    openWindow();
    openPartsList();
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"list.csv"_s);
    QVERIFY(panel()->saveCsv(path));
    QStringList lines = csvRead(path);
    QCOMPARE(lines.value(7), u"Item;Designation;Qty;Unit"_s);
    QVERIFY(lines.contains(u"Ball valve ½″;BV1, BV2;2;pcs"_s));

    chooseBrand(u"leakProtectionBrandCombo"_s, u"Neptun"_s);
    QVERIFY(panel()->saveCsv(path));
    lines = csvRead(path);
    QCOMPARE(lines.value(7), u"Item;Designation;Qty;Unit;Brand;Model;Article"_s);
    QVERIFY(lines.contains(u"Ball valve ½″;BV1, BV2;2;pcs;;;"_s));
}

void TestPartsListGui::sealingAmountsRoundUp()
{
    openWindow();
    // One 1/4" seal of anaerobic gel: 0.1 ml would be less than it takes.
    const PartsRow gel{ .kind = PartsRow::Kind::Sealing,
                        .item = u"anaerobic-gel"_s,
                        .material = u"anaerobic-gel"_s,
                        .amount = 0.15 };
    const PartsTable table = partsTable(m_window->project(), { gel }, false);
    QCOMPARE(table.rows.value(0).value(QtyColumn), u"0.2"_s);
}

void TestPartsListGui::pdfIsA4()
{
    Theme::apply(Theme::Mode::Dark);
    openWindow();
    openPartsList();
    chooseBrand(u"plumbingBrandCombo"_s, u"Valtec"_s);
    chooseBrand(u"leakProtectionBrandCombo"_s, u"Gidrolock"_s);
    chooseBrand(u"sealingBrandCombo"_s, u"Unipak"_s);
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"list.pdf"_s);
    QVERIFY(panel()->savePdf(path));
    const QByteArray pdf = readAll(path);
    QVERIFY(pdf.startsWith("%PDF"));
    static const QRegularExpression box(uR"(/MediaBox \[0 0 ([\d.]+) ([\d.]+)\])"_s);
    const auto match = box.match(QString::fromLatin1(pdf));
    QVERIFY(match.hasMatch());
    QVERIFY(qAbs(match.captured(1).toDouble() - 595) <= 1);
    QVERIFY(qAbs(match.captured(2).toDouble() - 842) <= 1);

    const Project &project = m_window->project();
    const Brands brands = panel()->brands();
    const auto document = partsListDocument(u"Flat 12"_s, brands,
                                            partsTable(project, partsList(project, brands), true));
    const QString text = document->toPlainText();
    for (const QString &part :
         { u"Parts list"_s, u"Project: Flat 12"_s, u"Date: "_s + today(Language::English),
           u"Plumbing: Valtec"_s, u"Leak protection: Gidrolock"_s, u"Sealing: Unipak"_s,
           u"Article"_s, u"Ball valve ½″"_s })
        QVERIFY2(text.contains(part), qPrintable(part));

    QCOMPARE(pdfPages(pdf), 1);

    // Each language's page as laid out, to look at.
    for (const Language language : { Language::English, Language::Russian, Language::Kazakh }) {
        chooseFromMenu(u"languageMenu"_s, u"languageAction_"_s + languageCode(language));
        const auto page = partsListDocument(u"Flat 12"_s, brands,
                                            partsTable(project, partsList(project, brands), true));
        QVERIFY(writePartsListPdf(path, *page).isEmpty());
        QCOMPARE(pdfPages(readAll(path)), 1);
        QVERIFY(savePages(*page, u"pdf-page-"_s + languageCode(language)));
    }
}

void TestPartsListGui::longListBreaksOntoPages()
{
    PartsTable table{ .header = { u"Item"_s, u"Qty"_s }, .rows = {} };
    for (int i = 1; i <= 60; ++i)
        table.rows.append({ u"Row %1"_s.arg(i), u"1"_s });
    const auto document = partsListDocument(u"Long"_s, {}, table);
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"long.pdf"_s);
    QCOMPARE(writePartsListPdf(path, *document), QString());
    QCOMPARE(document->pageCount(), 2);
    QCOMPARE(pdfPages(readAll(path)), 2);
    QVERIFY(document->toPlainText().contains(u"Row 60"_s));
}

void TestPartsListGui::quotedNameAndAddedSuffix()
{
    openWindow();
    openPartsList();
    panel()->setProjectName(u"Flat; \"A\""_s);
    const QTemporaryDir folder;
    Settings::saveFileFolder(folder.path());
    for (const auto &[button, typed, file] :
         { std::tuple{ u"saveCsvButton"_s, u"list.v2"_s, u"list.v2.csv"_s },
           std::tuple{ u"savePdfButton"_s, u"list"_s, u"list.pdf"_s } }) {
        QVERIFY(onModal<QFileDialog>(
                [&](QFileDialog &dialog) { typeInFileDialog(dialog, folder.filePath(typed)); },
                [&] { click(button); }));
        QVERIFY2(QFile::exists(folder.filePath(file)), qPrintable(file));
    }
    QCOMPARE(csvRead(folder.filePath(u"list.v2.csv"_s)).value(1), u"Project;\"Flat; \"\"A\"\"\""_s);
}

void TestPartsListGui::emptyBoardExports()
{
    openWindow();
    openPartsList();
    chooseFromMenu(u"fileMenu"_s, u"newAction"_s);
    QCOMPARE(named<QTableWidget>(u"partsTable"_s)->rowCount(), 0);
    const QTemporaryDir folder;
    QVERIFY(panel()->saveCsv(folder.filePath(u"empty.csv"_s)));
    const QStringList lines = csvRead(folder.filePath(u"empty.csv"_s));
    QCOMPARE(lines.size(), 9);
    QCOMPARE(lines.value(7), u"Item;Designation;Qty;Unit"_s);
    QVERIFY(panel()->savePdf(folder.filePath(u"empty.pdf"_s)));
    QCOMPARE(pdfPages(readAll(folder.filePath(u"empty.pdf"_s))), 1);
}

void TestPartsListGui::savesByTheDialogs()
{
    openWindow();
    openPartsList();
    const auto *stack = m_window->findChild<QUndoStack *>();
    QVERIFY(stack);
    const int commands = stack->count();
    const bool clean = stack->isClean();
    const QString title = m_window->windowTitle();
    const QTemporaryDir start;
    const QTemporaryDir target;

    for (const auto &[button, name, proposed] :
         { std::tuple{ u"saveCsvButton"_s, u"exportCsvDialog"_s, u"Untitled - parts list.csv"_s },
           std::tuple{ u"savePdfButton"_s, u"exportPdfDialog"_s,
                       u"Untitled - parts list.pdf"_s } }) {
        Settings::saveFileFolder(start.path());
        QString objectName;
        QString directory;
        QString offered;
        QVERIFY(onModal<QFileDialog>(
                [&](QFileDialog &dialog) {
                    objectName = dialog.objectName();
                    directory = dialog.directory().absolutePath();
                    typeInFileDialog(dialog, target.filePath(proposed), &offered);
                },
                [&] { click(button); }));
        QCOMPARE(objectName, name);
        QCOMPARE(directory, QDir(start.path()).absolutePath());
        QCOMPARE(offered, proposed);
        QVERIFY(QFile::exists(target.filePath(proposed)));
        QCOMPARE(Settings::savedFileFolder(), QDir(target.path()).absolutePath());
    }
    QCOMPARE(csvRead(target.filePath(u"Untitled - parts list.csv"_s)).value(0), u"Parts list"_s);
    QVERIFY(readAll(target.filePath(u"Untitled - parts list.pdf"_s)).startsWith("%PDF"));
    QCOMPARE(stack->count(), commands);
    QCOMPARE(stack->isClean(), clean);
    QCOMPARE(m_window->windowTitle(), title);
}

void TestPartsListGui::missingFolderShowsTheError()
{
    openWindow();
    openPartsList();
    const QTemporaryDir folder;
    for (const bool pdf : { false, true }) {
        const QString name = pdf ? u"list.pdf"_s : u"list.csv"_s;
        const QString path = folder.filePath(u"missing/"_s + name);
        bool saved = true;
        QString box;
        QString text;
        QVERIFY(onModal<QMessageBox>(
                [&](QMessageBox &message) {
                    box = message.objectName();
                    text = message.text();
                    QTest::keyClick(&message, Qt::Key_Return);
                },
                [&] { saved = pdf ? panel()->savePdf(path) : panel()->saveCsv(path); }));
        QVERIFY(!saved);
        QCOMPARE(box, u"exportErrorBox"_s);
        const QString start = u"Can't save "_s + name + u": "_s;
        QVERIFY2(text.startsWith(start) && text.size() > start.size(), qPrintable(text));
    }
}

// The page's ringed button opens the list, in each language.
void TestPartsListGui::tutorialButtonOpensTheList()
{
    openWindow();
    const int page = pageOf(u"parts-list"_s);
    QVERIFY(page >= 0);
    for (const Language language : { Language::Russian, Language::Kazakh, Language::English }) {
        installLanguage(language);
        startPartsListPage();
        auto *button = named<QPushButton>(u"tutorialPartsListButton"_s);
        QVERIFY(button && button->isVisible());
        QCOMPARE(m_window->findChild<TutorialController *>()->ringTargets().widgets,
                 QList<QWidget *>{ button });
        QVERIFY(!shown(u"partsListDock"_s));
        checkWidgetRingsShow(*m_window);
        const QString code = languageCode(language);
        QVERIFY(saveScreenshot(*m_window, u"f16"_s, u"tutorial-"_s + code));

        gestureOnRing(*m_window);
        QCoreApplication::processEvents();
        QVERIFY(shown(u"partsListDock"_s));
        QVERIFY(named<QAction>(u"partsListAction"_s)->isChecked());
        QVERIFY(tutorial().isStepDone());
        QVERIFY(!button->isVisible());
        QVERIFY(saveScreenshot(*m_window, u"f16"_s, u"tutorial-done-"_s + code));
        closeDock(u"partsListDock"_s);
    }
    QCOMPARE(named<QLabel>(u"tutorialTitleLabel"_s)->text(), u"The parts list"_s);
    goOn(*m_window, page);
    QCOMPARE(tutorial().steps().at(tutorial().step()).id, u"stop"_s);
}

void TestPartsListGui::viewMenuTicksTheTutorialPage()
{
    openWindow();
    startPartsListPage();
    QCOMPARE(named<QLabel>(u"tutorialInstructionLabel"_s)->text(), u"Open the parts list."_s);
    openPartsList();
    QVERIFY(tutorial().isStepDone());
    auto *button = named<QPushButton>(u"tutorialPartsListButton"_s);
    QVERIFY(button && !button->isVisible());
}

// Back to the page with the list left open: the button still ticks it off.
void TestPartsListGui::tutorialButtonTicksWithTheListAlreadyOpen()
{
    openWindow();
    openPartsList();
    startPartsListPage();
    QVERIFY(!tutorial().isStepDone());
    gestureOnRing(*m_window);
    QVERIFY(shown(u"partsListDock"_s));
    QVERIFY(tutorial().isStepDone());
}

// Next does what is left of a page: here it opens the list.
void TestPartsListGui::tutorialNextOpensTheList()
{
    openWindow();
    startPartsListPage();
    const int page = tutorial().step();
    click(u"tutorialNextButton"_s);
    QCOMPARE(tutorial().step(), page);
    QVERIFY(tutorial().isStepDone());
    QVERIFY(shown(u"partsListDock"_s));
}

// The design's scenario, its five steps in order.
void TestPartsListGui::scenario()
{
    openWindow();
    openPartsList();
    const auto *table = named<QTableWidget>(u"partsTable"_s);
    QVERIFY(table);

    // 1. The unit's list, any brand.
    QStringList parts;
    for (int r = 0; r < qMin(table->rowCount(), 13); ++r) {
        QStringList cells;
        for (int column = 0; column < table->columnCount(); ++column)
            cells << table->item(r, column)->text();
        parts << cells.join(u'|');
    }
    QCOMPARE(
            parts,
            (QStringList{
                    u"Ball valve ½″|BV1, BV2|2|pcs|||"_s, u"Motorized valve ½″|MV1, MV2|2|pcs|||"_s,
                    u"Y-strainer ½″|F1, F2|2|pcs|||"_s, u"Water meter ¾″|WM1, WM2|2|pcs|||"_s,
                    u"Check valve ½″|CV1, CV2|2|pcs|||"_s, u"Tee ½″|T1, T2, T3, T4|4|pcs|||"_s,
                    u"Pressure gauge 0–10 bar ¼″|PG1, PG2, PG3, PG4|4|pcs|||"_s,
                    u"Pressure reducer ½″|PRV1, PRV2|2|pcs|||"_s,
                    u"Water-hammer arrestor ½″|WA1, WA2|2|pcs|||"_s,
                    u"Manifold, 3 outlets ¾″|M1, M2|2|pcs|||"_s,
                    u"Manifold, 3 outlets ¾″|M3|1|pcs|||"_s, u"Manifold cap ¾″|C1, C2|2|pcs|||"_s,
                    u"Nipple ½″||10|pcs|||"_s }));
    QCOMPARE(row(u"Union ½″"_s).value(QtyColumn), u"8"_s);
    QCOMPARE(row(u"Meter nut connector ¾″"_s).value(QtyColumn), u"4"_s);
    QCOMPARE(row(u"Gasket ¾″"_s).value(QtyColumn), u"4"_s);
    QCOMPARE(row(u"Gasket ½″"_s), QStringList());
    QCOMPARE(row(u"PPR 20 × ½″ F"_s).value(QtyColumn), u"9"_s);
    QCOMPARE(row(u"PPR 20 × ½″ M"_s).value(QtyColumn), u"9"_s);
    QCOMPARE(row(u"PPR pipe 20 (welded)"_s).mid(QtyColumn, 2), (QStringList{ u"38.5"_s, u"m"_s }));
    QCOMPARE(row(u"Flax"_s).mid(QtyColumn, 2), (QStringList{ u"62.5"_s, u"g"_s }));
    QCOMPARE(row(u"Sealing paste"_s).mid(QtyColumn, 2), (QStringList{ u"62.5"_s, u"g"_s }));

    // 2. Two brands.
    chooseBrand(u"plumbingBrandCombo"_s, u"Valtec"_s);
    chooseBrand(u"sealingBrandCombo"_s, u"Unipak"_s);
    QCOMPARE(row(u"Ball valve ½″"_s).mid(BrandColumn),
             (QStringList{ u"Valtec"_s, u"VT.123.N"_s, u"VT.123.N.04"_s }));
    QCOMPARE(row(u"Union ½″"_s).mid(BrandColumn), (QStringList{ {}, {}, {} }));
    QCOMPARE(row(u"PPR pipe 20 (welded)"_s).mid(BrandColumn),
             (QStringList{ u"Valtec"_s, u"VTp.700.FB20"_s, u"VTp.700.FB20.20"_s }));
    QCOMPARE(row(u"Flax"_s).mid(QtyColumn),
             (QStringList{ u"1"_s, u"pack"_s, u"Unipak"_s, u"Unigarn 100 g"_s, u"1500950"_s }));
    QCOMPARE(row(u"Sealing paste"_s).mid(QtyColumn),
             (QStringList{ u"2"_s, u"packs"_s, u"Unipak"_s, u"Multipak 50 g tube"_s,
                           u"5520005"_s }));

    // 3. A fixture goes, and its pipe's metres and end fittings with it.
    Project &project = m_window->project();
    const QString machine = fixtureOf(project, u"washing-machine"_s);
    const Pipe *pipe = project.pipeOn({ machine, u"cold"_s });
    QVERIFY(pipe);
    const QString left = QString::number(38.5 - pipe->length, 'f', 1);
    chooseFromMenu(u"viewMenu"_s, u"fitAction"_s);
    auto *canvas = named<CanvasView>(u"canvasView"_s);
    const PartItem *item = m_window->findChild<EditorScene *>()->partItem(machine);
    QVERIFY(item);
    const QRectF rect = item->sceneBoundingRect();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, {},
                      viewportPoint(canvas, { rect.left() + 15, rect.center().y() }));
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(!project.fixture(machine));
    QCOMPARE(row(u"PPR pipe 20 (welded)"_s).value(QtyColumn), left);
    QCOMPARE(row(u"PPR 20 × ½″ F"_s).value(QtyColumn).toInt()
                     + row(u"PPR 20 × ½″ M"_s).value(QtyColumn).toInt(),
             16);
    QVERIFY(saveScreenshot(*m_window, u"f16"_s, u"scenario-deleted"_s));

    // 4. Both files by the dialogs, then a folder that isn't there.
    const QTemporaryDir folder;
    Settings::saveFileFolder(folder.path());
    for (const auto &[button, file] : { std::pair{ u"saveCsvButton"_s, u"unit.csv"_s },
                                        std::pair{ u"savePdfButton"_s, u"unit.pdf"_s } }) {
        QVERIFY(onModal<QFileDialog>(
                [&](QFileDialog &dialog) { typeInFileDialog(dialog, folder.filePath(file)); },
                [&] { click(button); }));
    }
    const QStringList lines = csvRead(folder.filePath(u"unit.csv"_s));
    QCOMPARE(lines.mid(0, 8),
             (QStringList{ u"Parts list"_s, u"Project;Untitled"_s,
                           u"Date;"_s + today(Language::English), u"Plumbing;Valtec"_s,
                           u"Leak protection;Any brand"_s, u"Sealing;Unipak"_s, QString(),
                           u"Item;Designation;Qty;Unit;Brand;Model;Article"_s }));
    QCOMPARE(lines.size(), 8 + table->rowCount() + 1); // the last CRLF
    QVERIFY(lines.contains(u"Ball valve ½″;BV1, BV2;2;pcs;Valtec;VT.123.N;VT.123.N.04"_s));
    QVERIFY(lines.contains(u"Union ½″;;8;pcs;;;"_s));
    QVERIFY(lines.contains(u"PPR pipe 20 (welded);;"_s + left
                           + u";m;Valtec;VTp.700.FB20;VTp.700.FB20.20"_s));
    const QByteArray pdf = readAll(folder.filePath(u"unit.pdf"_s));
    QVERIFY(pdf.startsWith("%PDF"));
    QVERIFY(pdf.contains("/MediaBox [0 0 595"));
    QCOMPARE(pdfPages(pdf), 1);
    // The PDF's text is stored as glyphs, so its title is read from the document it is made from.
    const Brands brands = panel()->brands();
    const auto document = partsListDocument(u"Untitled"_s, brands,
                                            partsTable(project, partsList(project, brands), true));
    QVERIFY(document->toPlainText().startsWith(u"Parts list"_s));

    bool saved = true;
    QString error;
    QVERIFY(onModal<QMessageBox>(
            [&](QMessageBox &message) {
                error = message.text();
                QTest::keyClick(&message, Qt::Key_Return);
            },
            [&] { saved = panel()->saveCsv(folder.filePath(u"missing/unit.csv"_s)); }));
    QVERIFY(!saved);
    QVERIFY2(error.startsWith(u"Can't save unit.csv: "_s), qPrintable(error));

    // 5. The panel in each language, and the tutorial's page with its ring.
    for (const Language language : { Language::Russian, Language::Kazakh, Language::English }) {
        chooseFromMenu(u"languageMenu"_s, u"languageAction_"_s + languageCode(language));
        QVERIFY(saveScreenshot(*m_window, u"f16"_s, u"scenario-"_s + languageCode(language)));
    }
    closeDock(u"partsListDock"_s);
    startPartsListPage();
    auto *button = named<QPushButton>(u"tutorialPartsListButton"_s);
    QVERIFY(button && button->isVisible());
    QCOMPARE(m_window->findChild<TutorialController *>()->ringTargets().widgets,
             QList<QWidget *>{ button });
    checkWidgetRingsShow(*m_window);
    QVERIFY(saveScreenshot(*m_window, u"f16"_s, u"scenario-tutorial"_s));
}

QTEST_MAIN(TestPartsListGui)
#include "tst_partslistgui.moc"
