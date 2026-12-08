// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "screenshot.h"
#include "testsettings.h"

#include <QApplication>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QTest>

#include <array>
#include <cstdlib>

using namespace Qt::StringLiterals;

class TestCatalogArt : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void everyPictureFollowsArtRules();
    void picturesMatchCatalog();
    void rendersAtDevicePixelRatio();
    void rendersEveryPictureAt32px();
    void everyPictureStandsOutOnBothThemes();
};

namespace {

// Each part picture once, in catalog order (gauges share theirs).
QStringList pictures()
{
    QStringList result;
    for (const PartType &part : embeddedCatalog().parts) {
        if (!result.contains(part.picture))
            result << part.picture;
    }
    return result;
}

// Each fixture picture once, in catalog order.
QStringList fixturePictures()
{
    QStringList result;
    for (const FixtureType &fixture : embeddedCatalog().fixtures) {
        if (!result.contains(fixture.picture))
            result << fixture.picture;
    }
    return result;
}

QStringList partPaths()
{
    QStringList result;
    for (const QString &picture : pictures())
        result << partPicturePath(picture);
    return result;
}

QStringList fixturePaths()
{
    QStringList result;
    for (const QString &picture : fixturePictures())
        result << fixturePicturePath(picture);
    return result;
}

// Every part and fixture picture.
QStringList allPaths()
{
    return partPaths() + fixturePaths();
}

QRectF mappedBounds(const QSvgRenderer &renderer, const QString &id)
{
    return renderer.transformForElement(id).mapRect(renderer.boundsOnElement(id));
}

QImage argb(const QPixmap &pixmap)
{
    return pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
}

bool hasOpaquePixel(const QPixmap &pixmap)
{
    const QImage image = argb(pixmap);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) == 255)
                return true;
        }
    }
    return false;
}

// The pictures at `height`, in a row 8 px apart on the background.
QPixmap sheet(const QStringList &paths, const QColor &background, int height)
{
    const int gap = 8;
    QList<QPixmap> items;
    int width = gap;
    for (const QString &path : paths) {
        items << svgPixmap(path, height);
        width += items.last().width() + gap;
    }
    QPixmap result(width, height + 2 * gap);
    result.fill(background);
    QPainter painter(&result);
    int x = gap;
    for (const QPixmap &item : std::as_const(items)) {
        painter.drawPixmap(x, gap, item);
        x += item.width() + gap;
    }
    return result;
}

bool saveSheet(const QPixmap &pixmap, const QString &step)
{
    QLabel label;
    label.setPixmap(pixmap);
    label.resize(pixmap.size());
    return saveScreenshot(label, u"f04"_s, step);
}

} // namespace

void TestCatalogArt::initTestCase()
{
    useTemporarySettings();
    setupApplication(*qApp);
}

void TestCatalogArt::everyPictureFollowsArtRules()
{
    QTest::failOnWarning(QRegularExpression(u".*"_s));
    const std::array forbidden
            = { "<text", "<style", "style=", "<image", "<filter", "<script", "<foreignObject" };
    QCOMPARE(pictures().size(), 20);
    QCOMPARE(fixturePictures().size(), 6);
    for (const QString &path : allPaths()) {
        QVERIFY2(QFile::exists(path), qPrintable(path));
        QVERIFY2(QSvgRenderer(path).isValid(), qPrintable(path));

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        QVERIFY2(text.contains("SPDX-License-Identifier: GPL-3.0-or-later"), qPrintable(path));
        for (const char *word : forbidden)
            QVERIFY2(!text.contains(word), qPrintable(path + u": "_s + QLatin1StringView(word)));
    }
}

void TestCatalogArt::picturesMatchCatalog()
{
    QVERIFY(!embeddedCatalog().parts.isEmpty());
    for (const PartType &part : embeddedCatalog().parts) {
        const QString path = partPicturePath(part.picture);
        const QSvgRenderer &r = svgRenderer(path);
        QVERIFY(&svgRenderer(path) == &r);
        const auto where = [&](const QString &what) { return (part.id + u": "_s + what).toUtf8(); };
        QVERIFY2(r.viewBoxF() == QRectF(QPointF(0, 0), part.size), where(u"viewBox"_s));
        for (const PortSpec &port : part.ports) {
            const QString id = u"port-"_s + port.name;
            QVERIFY2(r.elementExists(id), where(id));
            QVERIFY2(mappedBounds(r, id).contains(port.position), where(id));
        }
        // Elements later features move.
        if (part.directional)
            QVERIFY2(r.elementExists(u"arrow"_s), where(u"arrow"_s));
        if (part.scale)
            QVERIFY2(r.elementExists(u"needle"_s), where(u"needle"_s));
        if (part.id == u"ball-valve" || part.id == u"ball-valve-union"
            || part.id == u"motorized-valve")
            QVERIFY2(r.elementExists(u"handle"_s), where(u"handle"_s));
        // A manifold section has a ball valve on each outlet.
        for (const PortSpec &port : part.ports) {
            if (port.name.startsWith(u"outlet-"_s)) {
                const QString id = u"handle-"_s + port.name.mid(qsizetype(7));
                QVERIFY2(r.elementExists(id), where(id));
            }
        }
    }

    QVERIFY(!embeddedCatalog().fixtures.isEmpty());
    for (const FixtureType &fixture : embeddedCatalog().fixtures) {
        const QString path = fixturePicturePath(fixture.picture);
        const QSvgRenderer &r = svgRenderer(path);
        const auto where
                = [&](const QString &what) { return (fixture.id + u": "_s + what).toUtf8(); };
        QVERIFY2(r.viewBoxF() == QRectF(QPointF(0, 0), fixture.size), where(u"viewBox"_s));
        for (const PortSpec &port : fixture.ports) {
            const QString id = u"port-"_s + port.name;
            QVERIFY2(r.elementExists(id), where(id));
            QVERIFY2(mappedBounds(r, id).contains(port.position), where(id));
        }
    }
}

void TestCatalogArt::rendersAtDevicePixelRatio()
{
    const QPixmap pixmap = svgPixmap(partPicturePath(u"meter.svg"_s), 44, 2.0);
    QCOMPARE(pixmap.devicePixelRatio(), 2.0);
    QCOMPARE(pixmap.height(), 88);
    const QSizeF meter = embeddedCatalog().part(u"meter"_s)->size;
    QCOMPARE(pixmap.deviceIndependentSize().width(), qRound(44 * meter.width() / meter.height()));
    QVERIFY(svgPixmap(partPicturePath(u"nope.svg"_s), 44).isNull());
}

void TestCatalogArt::rendersEveryPictureAt32px()
{
    QVERIFY(!pictures().isEmpty());
    QVERIFY(!fixturePictures().isEmpty());
    for (const QString &path : allPaths()) {
        const QPixmap pixmap = svgPixmap(path, 32);
        QVERIFY2(pixmap.height() == 32, qPrintable(path));
        QVERIFY2(hasOpaquePixel(pixmap), qPrintable(path));
    }
    const QColor dark = Theme::darkPalette().color(QPalette::Window);
    const QColor light = Theme::lightPalette().color(QPalette::Window);
    QVERIFY(saveSheet(sheet(partPaths(), dark, 32), u"parts-32px-dark"_s));
    QVERIFY(saveSheet(sheet(partPaths(), light, 32), u"parts-32px-light"_s));
    QVERIFY(saveSheet(sheet(partPaths(), dark, 180), u"parts-large-dark"_s));
    QVERIFY(saveSheet(sheet(fixturePaths(), dark, 32), u"fixtures-32px-dark"_s));
    QVERIFY(saveSheet(sheet(fixturePaths(), light, 32), u"fixtures-32px-light"_s));
    QVERIFY(saveSheet(sheet(fixturePaths(), dark, 180), u"fixtures-large-dark"_s));
}

void TestCatalogArt::everyPictureStandsOutOnBothThemes()
{
    QVERIFY(!pictures().isEmpty());
    QVERIFY(!fixturePictures().isEmpty());
    for (const QPalette &palette : { Theme::darkPalette(), Theme::lightPalette() }) {
        const QColor background = palette.color(QPalette::Window);
        for (const QString &path : allPaths()) {
            const QImage art = argb(svgPixmap(path, 32));
            QImage onTheme(art.size(), QImage::Format_ARGB32);
            onTheme.fill(background);
            {
                QPainter painter(&onTheme);
                painter.drawImage(0, 0, art);
            }
            int opaque = 0;
            int distinct = 0;
            for (int y = 0; y < art.height(); ++y) {
                for (int x = 0; x < art.width(); ++x) {
                    if (qAlpha(art.pixel(x, y)) != 255)
                        continue;
                    ++opaque;
                    const int lightness = QColor(onTheme.pixel(x, y)).lightness();
                    if (std::abs(lightness - background.lightness()) >= 96)
                        ++distinct;
                }
            }
            QVERIFY2(opaque > 0 && distinct * 10 >= opaque,
                     qPrintable(u"%1 on %2: %3 of %4 opaque pixels stand out"_s
                                        .arg(path, background.name())
                                        .arg(distinct)
                                        .arg(opaque)));
        }
    }
}

QTEST_MAIN(TestCatalogArt)
#include "tst_catalogart.moc"
