// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QApplication;

// The saved theme, then the saved or default language.
void applySavedPreferences();
// Startup steps shared by the executable and the GUI tests.
void setupApplication(QApplication &app);
