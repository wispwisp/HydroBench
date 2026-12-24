// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/palettewidget.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QMenu>
#include <QTest>
#include <QToolTip>
#include <QTreeWidget>

namespace {
void hover(QTreeWidget *tree, QTreeWidgetItem *item)
{
    const QPoint center = tree->visualItemRect(item).center();
    QTest::mouseMove(tree->viewport(), center);
    QHelpEvent event(QEvent::ToolTip, center, tree->viewport()->mapToGlobal(center));
    QApplication::sendEvent(tree->viewport(), &event);
}

QWidget *tooltipLabel()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (widget->objectName() == QLatin1String("qtooltip_label") && widget->isVisible())
            return widget;
    }
    return nullptr;
}

void chooseLanguage(MainWindow &window, const QString &code)
{
    auto *menu = window.findChild<QMenu *>("languageMenu");
    clickMenuBarItem(window, menu);
    clickMenuItem(menu, window.findChild<QAction *>("languageAction_" + code));
}

void chooseTheme(MainWindow &window, const QString &mode)
{
    auto *settingsMenu = window.findChild<QMenu *>("settingsMenu");
    auto *themeMenu = window.findChild<QMenu *>("themeMenu");
    clickMenuBarItem(window, settingsMenu);
    openSubmenu(settingsMenu, themeMenu);
    clickMenuItem(themeMenu, window.findChild<QAction *>("themeAction_" + mode));
}

QTreeWidgetItem *entryItem(QTreeWidget *tree, const QString &id)
{
    for (int g = 0; g < tree->topLevelItemCount(); ++g) {
        for (int i = 0; i < tree->topLevelItem(g)->childCount(); ++i) {
            QTreeWidgetItem *item = tree->topLevelItem(g)->child(i);
            if (item->data(0, PaletteWidget::ItemIdRole).toString() == id)
                return item;
        }
    }
    return nullptr;
}

struct ExpectedGroup
{
    QString name;
    QStringList ids;
};

const QList<ExpectedGroup> &expectedGroups()
{
    static const QList<ExpectedGroup> groups{
        { "Valves", { "ball-valve", "ball-valve-union", "check-valve" } },
        { "Filter and meter", { "y-strainer", "meter", "meter-spacer" } },
        { "Pressure", { "reducer", "gauge-6", "gauge-10", "gauge-16", "arrestor" } },
        { "Tees and manifolds",
          { "tee", "manifold-2", "manifold-3", "manifold-4", "manifold-cap", "air-vent", "plug-1-2",
            "plug-1-4" } },
        { "Leak protection", { "motorized-valve", "leak-controller", "floor-sensor" } },
        { "Fixtures",
          { "kitchen-mixer", "washbasin-mixer", "bath-mixer", "toilet-cistern", "washing-machine",
            "dishwasher", "bidet", "shower" } },
    };
    return groups;
}

// The name and purpose of a palette entry, from the catalog in English.
QString catalogText(const QString &id)
{
    const Catalog &catalog = embeddedCatalog();
    for (const PaletteGroup &group : catalog.palette) {
        for (const PaletteEntry &entry : group.entries) {
            const QString name = entry.part.isEmpty() ? catalog.fixture(entry.fixture)->name
                                                      : catalog.part(entry.part)->name;
            if ((entry.part.isEmpty() ? entry.fixture : entry.part) == id)
                return name + "\n" + entry.purpose;
        }
    }
    return {};
}
} // namespace

class TestPalette : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void showsGroupsAndEntriesWithTooltips();
    void switchesLanguageAndTheme();
    void textFitsInEveryLanguage();
    void groupStaysExpandedOnDoubleClick();
};

void TestPalette::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestPalette::showsGroupsAndEntriesWithTooltips()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), int(expectedGroups().size()));
    for (int g = 0; g < expectedGroups().size(); ++g) {
        QTreeWidgetItem *group = tree->topLevelItem(g);
        QCOMPARE(group->text(0), expectedGroups()[g].name);
        QVERIFY(group->isExpanded());
        QCOMPARE(group->childCount(), int(expectedGroups()[g].ids.size()));
        for (int i = 0; i < group->childCount(); ++i) {
            QTreeWidgetItem *item = group->child(i);
            const QString id = expectedGroups()[g].ids[i];
            QCOMPARE(item->data(0, PaletteWidget::ItemIdRole).toString(), id);
            QCOMPARE(item->text(0), catalogText(id));
            QVERIFY(!item->icon(0).isNull());
            QCOMPARE(item->icon(0).actualSize(tree->iconSize()), QSize(40, 44));
        }
    }
    QTreeWidgetItem *ball = entryItem(tree, "ball-valve");
    QVERIFY(ball);
    QCOMPARE(ball->text(0), QStringLiteral("Ball valve\nshuts off the line"));
    const PartType *part = embeddedCatalog().part(QStringLiteral("ball-valve"));
    QVERIFY(ball->toolTip(0).contains("Ball valve"));
    QVERIFY(ball->toolTip(0).contains(part->description));
    hover(tree, ball);
    QTRY_VERIFY(QToolTip::isVisible());
    QCOMPARE(QToolTip::text(), ball->toolTip(0));
    QWidget *tipLabel = tooltipLabel();
    QVERIFY(tipLabel);
    QVERIFY(saveScreenshot(*tipLabel, "f04", "tooltip"));
    QToolTip::hideText();
    QVERIFY(saveScreenshot(window, "f04", "palette-en-dark"));
    tree->scrollToItem(entryItem(tree, "dishwasher"));
    QVERIFY(saveScreenshot(window, "f04", "palette-en-dark-end"));
}

void TestPalette::switchesLanguageAndTheme()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *ball = entryItem(tree, "ball-valve");
    QVERIFY(ball);

    const QStringList ru{ "Краны",
                          "Фильтр и счётчик",
                          "Давление",
                          "Тройники и коллекторы",
                          "Защита от протечек",
                          "Сантехприборы" };
    const QStringList kk{ "Крандар",       "Сүзгі және есептегіш",
                          "Қысым",         "Үштіктер мен коллекторлар",
                          "Ағудан қорғау", "Сантехникалық құралдар" };
    const auto checkGroups = [&](const QStringList &names) {
        QCOMPARE(tree->topLevelItemCount(), int(names.size()));
        for (int g = 0; g < names.size(); ++g)
            QCOMPARE(tree->topLevelItem(g)->text(0), names[g]);
    };

    chooseLanguage(window, "ru");
    checkGroups(ru);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Краны"));
    QCOMPARE(ball->text(0), QStringLiteral("Шаровой кран\nперекрывает линию"));
    QVERIFY(saveScreenshot(window, "f04", "palette-ru-dark"));

    chooseLanguage(window, "kk");
    checkGroups(kk);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Крандар"));
    QCOMPARE(ball->text(0), QStringLiteral("Шарлы кран\nжеліні жабады"));
    QVERIFY(saveScreenshot(window, "f04", "palette-kk-dark"));

    chooseTheme(window, "light");
    QCOMPARE(Theme::currentMode(), Theme::Mode::Light);
    QVERIFY(saveScreenshot(window, "f04", "palette-kk-light"));
    chooseLanguage(window, "ru");
    QVERIFY(saveScreenshot(window, "f04", "palette-ru-light"));
    chooseLanguage(window, "en");
    QVERIFY(saveScreenshot(window, "f04", "palette-en-light"));

    chooseTheme(window, "dark");
    QCOMPARE(Theme::currentMode(), Theme::Mode::Dark);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Valves"));
}

void TestPalette::textFitsInEveryLanguage()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    for (const QString &code : QStringList{ "ru", "kk", "en" }) {
        chooseLanguage(window, code);
        const QFontMetrics metrics(tree->font());
        QVERIFY(tree->topLevelItemCount() > 0);
        for (int g = 0; g < tree->topLevelItemCount(); ++g) {
            QTreeWidgetItem *group = tree->topLevelItem(g);
            for (int i = 0; i < group->childCount(); ++i) {
                QTreeWidgetItem *item = group->child(i);
                const int available
                        = tree->visualItemRect(item).width() - tree->iconSize().width() - 8;
                for (const QString &line : item->text(0).split('\n')) {
                    QVERIFY2(metrics.horizontalAdvance(line) <= available,
                             qPrintable(code + ": " + line));
                }
            }
        }
    }
}

void TestPalette::groupStaysExpandedOnDoubleClick()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *tree = window.findChild<QTreeWidget *>("paletteTree");
    QVERIFY(tree);
    QTreeWidgetItem *group = tree->topLevelItem(0);
    QVERIFY(group);
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier,
                       tree->visualItemRect(group).center());
    tree->setCurrentItem(group);
    QTest::keyClick(tree, Qt::Key_Left);
    QVERIFY(group->isExpanded());
    QVERIFY(group->childCount() > 0);
    for (int i = 0; i < group->childCount(); ++i)
        QVERIFY(!tree->visualItemRect(group->child(i)).isEmpty());
}

QTEST_MAIN(TestPalette)
#include "tst_palette.moc"
