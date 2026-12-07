// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPixmap>
#include <QString>

class QSvgRenderer;

QString partPicturePath(const QString &picture);    // ":/svg/parts/" + picture
QString fixturePicturePath(const QString &picture); // ":/svg/fixtures/" + picture
// The SVG at `height` logical pixels, keeping its aspect ratio, on transparency; null if the
// file is missing or invalid.
QPixmap svgPixmap(const QString &path, int height, qreal devicePixelRatio = 1.0);
// One renderer per path, created on first use and kept for the process.
QSvgRenderer &svgRenderer(const QString &path);
