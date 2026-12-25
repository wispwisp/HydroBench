// SPDX-License-Identifier: GPL-3.0-or-later
#include "tools/icofile.h"

#include <QImage>
#include <QTest>

namespace {

quint16 u16(const QByteArray &data, int at)
{
    return static_cast<quint16>(static_cast<quint8>(data[at])
                                | (static_cast<quint8>(data[at + 1]) << 8));
}

quint32 u32(const QByteArray &data, int at)
{
    return u16(data, at) | (static_cast<quint32>(u16(data, at + 2)) << 16);
}

QImage filled(int size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::red);
    return image;
}

bool hasOpaquePixel(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (qAlpha(image.pixel(x, y)) == 255)
                return true;
    return false;
}

} // namespace

class TstIcoFile : public QObject
{
    Q_OBJECT
private slots:
    void icoHoldsEveryImageAsPng()
    {
        const QList<QImage> images{ filled(16), filled(256) };
        const QByteArray ico = icoFile(images);

        // The header and two directory entries, read below.
        QVERIFY(ico.size() > 6 + 2 * 16);
        QCOMPARE(u16(ico, 0), 0);
        QCOMPARE(u16(ico, 2), 1);
        QCOMPARE(u16(ico, 4), 2);
        QCOMPARE(static_cast<quint8>(ico[6]), 16);
        QCOMPARE(u16(ico, 6 + 4), 1);
        QCOMPARE(u16(ico, 6 + 6), 32);
        QCOMPARE(static_cast<quint8>(ico[6 + 16]), 0);
        for (int i = 0; i < 2; ++i) {
            const int entry = 6 + 16 * i;
            const quint32 size = u32(ico, entry + 8);
            const quint32 offset = u32(ico, entry + 12);
            QVERIFY(offset + size <= static_cast<quint32>(ico.size()));
            const QImage decoded = QImage::fromData(ico.mid(offset, size), "PNG");
            QCOMPARE(decoded.size(), images[i].size());
        }
    }

    void rendersTheAppIconAtEverySize()
    {
        const QList<int> sizes{ 16, 24, 32, 48, 64, 256 };
        const QList<QImage> images = renderSquares(APP_ICON_SVG, sizes);
        QCOMPARE(images.size(), 6);
        for (int i = 0; i < sizes.size(); ++i) {
            QCOMPARE(images[i].size(), QSize(sizes[i], sizes[i]));
            QVERIFY(hasOpaquePixel(images[i]));
        }
    }

    void rejectsAnInvalidSvg()
    {
        QVERIFY(renderSquares(QStringLiteral("/nonexistent/missing.svg"), { 16 }).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstIcoFile)
#include "tst_icofile.moc"
