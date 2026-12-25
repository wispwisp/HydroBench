// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>

// Square ARGB32 premultiplied images on a transparent background; empty if the SVG is invalid.
QList<QImage> renderSquares(const QString &svgPath, const QList<int> &sizes);

// An ICO file with every image stored as PNG. Images are square and at most 256 px.
QByteArray icoFile(const QList<QImage> &images);
