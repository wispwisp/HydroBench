// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QtContainerFwd>

class MainWindow;
class QApplication;

// The saved theme, then the saved or default language.
void applySavedPreferences();
// Startup steps shared by the executable and the GUI tests.
void setupApplication(QApplication &app);
// On first launch (no saved language), asks for one; installs and saves the choice.
void askLanguageOnFirstLaunch();
// Opens arguments[1], when there is one, as File > Open... would; the rest are ignored. arguments
// is QApplication::arguments(), which Windows gives in Unicode; never argv.
void openFileOnLaunch(MainWindow &window, const QStringList &arguments);
// Starts the tutorial at the saved page, or the first, unless arguments name a file to open or the
// tutorial has ended.
void startTutorialOnLaunch(MainWindow &window, const QStringList &arguments);
