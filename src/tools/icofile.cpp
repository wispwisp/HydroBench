// SPDX-License-Identifier: GPL-3.0-or-later
#include "tools/icofile.h"

#include <QBuffer>
#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

namespace {

void appendLe(QByteArray &out, quint32 value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out.append(static_cast<char>((value >> (8 * i)) & 0xff));
}

QByteArray png(const QImage &image)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return data;
}

} // namespace

QList<QImage> renderSquares(const QString &svgPath, const QList<int> &sizes)
{
    // QSvgRenderer warns about a missing file; callers only need the empty result.
    if (!QFile::exists(svgPath))
        return {};
    QSvgRenderer renderer(svgPath);
    if (!renderer.isValid())
        return {};

    QList<QImage> images;
    for (const int size : sizes) {
        QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.end();
        images.append(image);
    }
    return images;
}

QByteArray icoFile(const QList<QImage> &images)
{
    QList<QByteArray> pngs;
    for (const QImage &image : images)
        pngs.append(png(image));

    QByteArray out;
    appendLe(out, 0, 2);
    appendLe(out, 1, 2);
    appendLe(out, static_cast<quint32>(images.size()), 2);
    quint32 offset = 6 + 16 * static_cast<quint32>(images.size());
    for (int i = 0; i < images.size(); ++i) {
        // A width or height byte of 0 means 256.
        out.append(static_cast<char>(images[i].width() % 256));
        out.append(static_cast<char>(images[i].height() % 256));
        out.append('\0');
        out.append('\0');
        appendLe(out, 1, 2);
        appendLe(out, 32, 2);
        appendLe(out, static_cast<quint32>(pngs[i].size()), 4);
        appendLe(out, offset, 4);
        offset += static_cast<quint32>(pngs[i].size());
    }
    for (const QByteArray &data : pngs)
        out.append(data);
    return out;
}
