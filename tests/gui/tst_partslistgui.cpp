// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/canvasview.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/sceneitems.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/partslist.h"
#include "core/project.h"
#include "editorhelpers.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"
#include "tutorialunit.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QHeaderView>
#include <QMenu>
#include <QScrollBar>
#include <QStyle>
#include <QTableWidget>
#include <QTest>
#include <QToolBar>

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

private:
    template<typename T>
    [[nodiscard]] T *named(const QString &name) const
    {
        return m_window->findChild<T *>(name);
    }
    void openWindow();
    void chooseFromMenu(const QString &menu, const QString &action);
    void openPartsList();
    void closeDock(const QString &dockName);
    void chooseBrand(const QString &combo, const QString &brand);
    [[nodiscard]] bool shown(const QString &dockName) const;
    [[nodiscard]] bool inFront(const QString &dockName) const;
    [[nodiscard]] QStringList header() const;
    // The cells of the first row with that item; empty if there is none.
    [[nodiscard]] QStringList row(const QString &item) const;
    [[nodiscard]] QStringList items(const QString &combo) const;
    void checkNothingElided();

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

QTEST_MAIN(TestPartsListGui)
#include "tst_partslistgui.moc"
