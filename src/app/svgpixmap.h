// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QIcon>
#include <QPixmap>
#include <QString>

class QSvgRenderer;

QString partPicturePath(const QString &picture);    // ":/svg/parts/" + picture
QString fixturePicturePath(const QString &picture); // ":/svg/fixtures/" + picture
// The SVG at `height` logical pixels, keeping its aspect ratio, on transparency; null if the
// file is missing or invalid.
QPixmap svgPixmap(const QString &path, int height, qreal devicePixelRatio = 1.0);
// The application icon, at every size from 16 to 256 px.
QIcon appIcon();
// One renderer per path, created on first use and kept for the process.
QSvgRenderer &svgRenderer(const QString &path);
// The picture's SVG with the transform of each named element set as given (its own is replaced);
// empty if the file can't be read.
[[nodiscard]] QByteArray svgWithTransforms(const QString &path,
                                           const QHash<QString, QString> &transforms);
