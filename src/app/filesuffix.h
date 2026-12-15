// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class QWidget;

// The path with ".<suffix>" appended unless it ends with it (case-insensitively). When that names
// an existing file, asks Qt's own question (QFileDialog "%1 already exists.\nDo you want to
// replace it?", objectName "replaceBox") and returns "" unless the answer is Yes.
[[nodiscard]] QString withSuffix(QWidget *parent, const QString &path, const QString &suffix);
