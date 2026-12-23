// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/language.h"
#include "app/theme.h"
#include "core/partslist.h"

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
bool savedEngineeringDetails(); // false when unset
void saveEngineeringDetails(bool shown);
bool savedResultsShown(); // true when unset
void saveResultsShown(bool shown);
// The last folder a file was opened from or saved to, if it still exists; else Documents, else
// the home folder.
QString savedFileFolder();
void saveFileFolder(const QString &folder);
// The tutorial's page, 0-based, to resume at; none when it was never started or has ended.
std::optional<int> savedTutorialStep();
void saveTutorialStep(std::optional<int> step); // none removes it
bool savedTutorialEnded();                      // false when unset
void saveTutorialEnded(bool ended);
QStringList savedRecentFiles(); // absolute paths, newest first
void saveRecentFiles(const QStringList &files);
// The brand chosen for one of the parts list's groups; "" (any brand) when unset.
QString savedBrand(BrandGroup group);
void saveBrand(BrandGroup group, const QString &brand);

} // namespace Settings
