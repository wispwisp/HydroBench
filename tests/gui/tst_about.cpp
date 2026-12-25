// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"
#include "app/settings.h"
#include "app/theme.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QApplication>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QTest>

#include <algorithm>
#include <cstdlib>

namespace {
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
    void appIconHasEverySize();
    void appIconTileIsAccentBlue();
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

QTEST_MAIN(TestAbout)
#include "tst_about.moc"
