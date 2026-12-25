// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/svgpixmap.h"

#include <QFile>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>

#include <map>
#include <memory>

QString partPicturePath(const QString &picture)
{
    return QStringLiteral(":/svg/parts/") + picture;
}

QString fixturePicturePath(const QString &picture)
{
    return QStringLiteral(":/svg/fixtures/") + picture;
}

QPixmap svgPixmap(const QString &path, int height, qreal devicePixelRatio)
{
    // QSvgRenderer warns about a missing file; callers only need the null result.
    if (!QFile::exists(path))
        return {};
    QSvgRenderer renderer(path);
    if (!renderer.isValid())
        return {};

    const QRectF box = renderer.viewBoxF();
    const QSize size(qRound(height * box.width() / box.height()), height);
    QPixmap pixmap(size * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    renderer.render(&painter, QRectF(QPointF(0, 0), size));
    return pixmap;
}

QIcon appIcon()
{
    QIcon icon;
    for (const int size : { 16, 24, 32, 48, 64, 128, 256 })
        icon.addPixmap(svgPixmap(QStringLiteral(":/svg/ui/app-icon.svg"), size));
    return icon;
}

QSvgRenderer &svgRenderer(const QString &path)
{
    static std::map<QString, std::unique_ptr<QSvgRenderer>> renderers;
    std::unique_ptr<QSvgRenderer> &renderer = renderers[path];
    if (!renderer)
        renderer = std::make_unique<QSvgRenderer>(path);
    return *renderer;
}

QByteArray svgWithTransforms(const QString &path, const QHash<QString, QString> &transforms)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QString svg = QString::fromUtf8(file.readAll());
    for (auto it = transforms.cbegin(); it != transforms.cend(); ++it) {
        const QRegularExpression element(QStringLiteral(R"(<g id="%1"(\s+transform="[^"]*")?)")
                                                 .arg(QRegularExpression::escape(it.key())));
        svg.replace(element,
                    QStringLiteral("<g id=\"%1\" transform=\"%2\"").arg(it.key(), it.value()));
    }
    return svg.toUtf8();
}
