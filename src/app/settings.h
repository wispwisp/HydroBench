// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/language.h"
#include "app/theme.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace Settings {

// Unknown or missing values count as not saved.
std::optional<Language> savedLanguage();
void saveLanguage(Language language);
// Dark when unset or unknown.
Theme::Mode savedTheme();
void saveTheme(Theme::Mode mode);
bool savedFlowArrows(); // true when unset
void saveFlowArrows(bool shown);
// The last folder a file was opened from or saved to, if it still exists; else Documents, else
// the home folder.
QString savedFileFolder();
void saveFileFolder(const QString &folder);
QStringList savedRecentFiles(); // absolute paths, newest first
void saveRecentFiles(const QStringList &files);

} // namespace Settings
