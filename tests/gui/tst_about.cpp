// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/aboutdialog.h"
#include "app/appsetup.h"
#include "app/language.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/theme.h"
#include "core/version.h"
#include "menuclicks.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QAction>
#include <QApplication>
#include <QDeadlineTimer>
#include <QDialogButtonBox>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QTimer>
#include <QUndoStack>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <memory>

using namespace Qt::StringLiterals;

namespace {
constexpr int kModalTimeout = 5000; // ms

// Runs trigger(), which opens a modal dialog; callback(dialog) runs once it is up. After
// kModalTimeout, whatever modal is open is closed instead, so a failed check cannot hang the test.
// Only a modal of that object name counts.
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

template<typename T>
T *named(QWidget &parent, const char *name)
{
    return parent.findChild<T *>(QString::fromLatin1(name));
}

void clickTab(QTabWidget &tabs, int index)
{
    QTest::mouseClick(tabs.tabBar(), Qt::LeftButton, {}, tabs.tabBar()->tabRect(index).center());
}

void clickRow(QListWidget &list, int row)
{
    QTest::mouseClick(list.viewport(), Qt::LeftButton, {},
                      list.visualItemRect(list.item(row)).center());
}

void clickClose(QDialog &dialog)
{
    auto *buttons = named<QDialogButtonBox>(dialog, "aboutButtons");
    QVERIFY(buttons);
    QTest::mouseClick(buttons->button(QDialogButtonBox::Close), Qt::LeftButton);
}

QImage iconImage(const QIcon &icon, int size)
{
    return icon.pixmap(QSize(size, size), 1.0).toImage().convertToFormat(QImage::Format_ARGB32);
}

bool hasOpaquePixel(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) == 255)
                return true;
        }
    }
    return false;
}

// The small sizes and the largest side by side on the theme's window colour.
bool saveIconSheet(const QIcon &icon, Theme::Mode mode, const QString &step)
{
    Theme::apply(mode);
    const QList<int> shown{ 16, 24, 32, 48, 256 };
    constexpr int gap = 16;
    int width = gap;
    for (const int size : shown)
        width += size + gap;
    QPixmap sheet(width, *std::max_element(shown.cbegin(), shown.cend()) + 2 * gap);
    sheet.fill(QApplication::palette().color(QPalette::Window));
    QPainter painter(&sheet);
    int x = gap;
    for (const int size : shown) {
        painter.drawPixmap(x, gap, icon.pixmap(QSize(size, size), 1.0));
        x += size + gap;
    }
    painter.end();

    QLabel label;
    label.setPixmap(sheet);
    label.show();
    return saveScreenshot(label, QStringLiteral("about"), step);
}
} // namespace

class TestAbout : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void appIconHasEverySize();
    void appIconTileIsAccentBlue();
    void aboutShowsVersionAndLinks();
    void aboutShowsQtCopyright();
    void licensesShowEveryText();
    void aboutOpensAgainAfterClose();
    void aboutOpensDuringTheTutorial();
    void aboutInKazakh();

private:
    bool openAbout(const std::function<void(AboutDialog &)> &callback);
    std::unique_ptr<MainWindow> window;
};

void TestAbout::initTestCase()
{
    useTemporarySettings();
    Settings::saveLanguage(Language::English);
    setupApplication(*qApp);
}

void TestAbout::init()
{
    clearSettings();
    installLanguage(Language::English);
    Theme::apply(Theme::Mode::Dark);
    window = std::make_unique<MainWindow>();
    window->show();
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window.get()));
    // The offscreen platform drops a move to the cursor's previous global position, so the
    // menu would not highlight the About item the second time the same spot is clicked.
    QTest::mouseMove(window.get(), QPoint(1, 1));
}

void TestAbout::cleanup()
{
    window.reset();
    installLanguage(Language::English);
}

bool TestAbout::openAbout(const std::function<void(AboutDialog &)> &callback)
{
    auto *helpMenu = named<QMenu>(*window, "helpMenu");
    auto *aboutAction = named<QAction>(*window, "aboutAction");
    if (!helpMenu || !aboutAction)
        return false;
    return onModal<AboutDialog>(
            callback,
            [&] {
                clickMenuBarItem(*window, helpMenu);
                clickMenuItem(helpMenu, aboutAction);
            },
            "aboutDialog");
}

void TestAbout::appIconHasEverySize()
{
    const QIcon icon = QApplication::windowIcon();
    for (const int size : { 16, 24, 32, 48, 64, 128, 256 }) {
        QVERIFY2(icon.availableSizes().contains(QSize(size, size)),
                 qPrintable(QString::number(size)));
        QVERIFY2(hasOpaquePixel(iconImage(icon, size)), qPrintable(QString::number(size)));
    }

    QVERIFY(saveIconSheet(icon, Theme::Mode::Dark, QStringLiteral("icon-sizes-dark")));
    QVERIFY(saveIconSheet(icon, Theme::Mode::Light, QStringLiteral("icon-sizes-light")));
}

void TestAbout::appIconTileIsAccentBlue()
{
    const QImage image = iconImage(QApplication::windowIcon(), 16);
    const QRgb accent = qRgb(0x2a, 0x82, 0xda);
    int blue = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = image.pixel(x, y);
            if (std::abs(qRed(pixel) - qRed(accent)) <= 8
                && std::abs(qGreen(pixel) - qGreen(accent)) <= 8
                && std::abs(qBlue(pixel) - qBlue(accent)) <= 8)
                ++blue;
        }
    }
    QVERIFY2(blue * 10 >= 16 * 16 * 3, qPrintable(QString::number(blue)));
}

void TestAbout::aboutShowsVersionAndLinks()
{
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        auto *version = named<QLabel>(dialog, "aboutVersion");
        auto *icon = named<QLabel>(dialog, "aboutIcon");
        auto *text = named<QLabel>(dialog, "aboutText");
        QVERIFY(version && icon && text);
        QCOMPARE(version->text(), u"HydroBench "_s + appVersion());
        QVERIFY(!icon->pixmap().isNull());
        QVERIFY(text->openExternalLinks());
        const QString body = text->text();
        QVERIFY(body.contains(u"© 2026 the HydroBench contributors"_s));
        QVERIFY(body.contains(u"GNU GPL v3 or later"_s));
        QVERIFY(body.contains(u"https://github.com/wispwisp/HydroBench/tree/v"_s + appVersion()));
        const QString qt = QString::fromLatin1(qVersion());
        QVERIFY(body.contains(u"Uses Qt "_s + qt + u" under the GNU LGPL v3."_s));
        const QString source = u"https://download.qt.io/archive/qt/%1/%2/submodules/"_s;
        QVERIFY(body.contains(source.arg(qt.section(u'.', 0, 1), qt)));
        QVERIFY(body.contains(u"DejaVu Fonts License"_s));
        QVERIFY(saveScreenshot(dialog, u"about"_s, u"about-tab"_s));
    }));
}

void TestAbout::aboutShowsQtCopyright()
{
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        auto *text = named<QLabel>(dialog, "aboutText");
        QVERIFY(text);
        const QString copyright
                = u"Qt: Copyright (C) The Qt Company Ltd. and other contributors."_s;
        QVERIFY(text->text().contains(copyright));
    }));
}

void TestAbout::licensesShowEveryText()
{
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        auto *tabs = named<QTabWidget>(dialog, "aboutTabs");
        auto *list = named<QListWidget>(dialog, "licenseList");
        auto *text = named<QPlainTextEdit>(dialog, "licenseText");
        QVERIFY(tabs && list && text);
        clickTab(*tabs, 1);
        QCOMPARE(tabs->currentIndex(), 1);
        QCOMPARE(list->count(), 5);
        QCOMPARE(list->currentRow(), 0);
        QVERIFY(text->toPlainText().contains(u"GNU GENERAL PUBLIC LICENSE"_s));
        const QList<QStringList> expected{
            { u"GNU GENERAL PUBLIC LICENSE"_s },
            { u"GNU LESSER GENERAL PUBLIC LICENSE"_s },
            { u"Bitstream Vera"_s },
            { u"(BundledHarfbuzz)"_s, u"(Gui_Attribution_md4c)"_s },
            { u"libxcb-cursor"_s, u"GCC RUNTIME LIBRARY EXCEPTION"_s },
        };
        for (int row = 0; row < expected.size(); ++row) {
            clickRow(*list, row);
            QCOMPARE(list->currentRow(), row);
            for (const QString &needle : expected[row])
                QVERIFY2(text->toPlainText().contains(needle), qPrintable(needle));
        }
        clickRow(*list, 3);
        QVERIFY(saveScreenshot(dialog, u"about"_s, u"licenses-tab"_s));
        clickClose(dialog);
        QVERIFY(dialog.isHidden());
    }));
}

void TestAbout::aboutOpensAgainAfterClose()
{
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        auto *tabs = named<QTabWidget>(dialog, "aboutTabs");
        auto *list = named<QListWidget>(dialog, "licenseList");
        QVERIFY(tabs && list);
        clickTab(*tabs, 1);
        clickRow(*list, 2);
        QCOMPARE(list->currentRow(), 2);
        clickClose(dialog);
        QVERIFY(dialog.isHidden());
    }));
    QTest::mouseMove(window.get(), QPoint(1, 1));
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        auto *tabs = named<QTabWidget>(dialog, "aboutTabs");
        auto *list = named<QListWidget>(dialog, "licenseList");
        QVERIFY(tabs && list);
        QCOMPARE(tabs->currentIndex(), 0);
        clickTab(*tabs, 1);
        QCOMPARE(list->currentRow(), 0);
    }));
}

void TestAbout::aboutOpensDuringTheTutorial()
{
    window->startTutorial(0);
    QVERIFY(window->tutorialRunning());
    const auto step = Settings::savedTutorialStep();
    const int edits = window->undoStack().count();
    const bool modified = window->isWindowModified();
    QVERIFY(openAbout([](AboutDialog &dialog) { clickClose(dialog); }));
    QVERIFY(window->tutorialRunning());
    QCOMPARE(Settings::savedTutorialStep(), step);
    QCOMPARE(window->undoStack().count(), edits);
    QCOMPARE(window->isWindowModified(), modified);
    QVERIFY(!QApplication::activeModalWidget());
}

void TestAbout::aboutInKazakh()
{
    installLanguage(Language::Kazakh);
    QVERIFY(openAbout([&](AboutDialog &dialog) {
        QCOMPARE(dialog.windowTitle(), u"HydroBench туралы"_s);
        for (const char *name : { "aboutText", "aboutVersion" }) {
            auto *label = named<QLabel>(dialog, name);
            QVERIFY2(label, name);
            QVERIFY2(label->sizeHint().width() <= label->width(), name);
        }
        QCOMPARE(dialog.size(), QSize(720, 480));
        auto *aboutText = named<QLabel>(dialog, "aboutText");
        QVERIFY(aboutText->heightForWidth(aboutText->width()) <= aboutText->height());
        auto *tabs = named<QTabWidget>(dialog, "aboutTabs");
        auto *list = named<QListWidget>(dialog, "licenseList");
        QVERIFY(tabs && list);
        const QTabBar *bar = tabs->tabBar();
        for (int i = 0; i < tabs->count(); ++i)
            QVERIFY(bar->fontMetrics().horizontalAdvance(tabs->tabText(i))
                    <= bar->tabRect(i).width());
        QVERIFY(saveScreenshot(dialog, u"about"_s, u"kk"_s));
        clickTab(*tabs, 1);
        for (int row = 0; row < list->count(); ++row) {
            const QString name = list->item(row)->text();
            QVERIFY2(list->fontMetrics().horizontalAdvance(name) <= list->viewport()->width(),
                     qPrintable(name));
        }
    }));
}

QTEST_MAIN(TestAbout)
#include "tst_about.moc"
