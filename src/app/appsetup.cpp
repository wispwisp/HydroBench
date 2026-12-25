// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"

#include "app/language.h"
#include "app/languagedialog.h"
#include "app/mainwindow.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "core/tutorial.h"
#include "core/version.h"

#include <QApplication>
#include <QDebug>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QLocale>

namespace {
// The file named at launch; "" if none, as an empty argument names none.
QString launchFile(const QStringList &arguments)
{
    return arguments.size() > 1 ? arguments.at(1) : QString();
}
} // namespace

void applySavedPreferences()
{
    Theme::apply(Settings::savedTheme());
    installLanguage(Settings::savedLanguage().value_or(defaultLanguage(QLocale::system())));
}

void setupApplication(QApplication &app)
{
    for (const QString &path : { QStringLiteral(":/fonts/DejaVuSans.ttf"),
                                 QStringLiteral(":/fonts/DejaVuSans-Bold.ttf") }) {
        if (QFontDatabase::addApplicationFont(path) == -1)
            qWarning() << "Cannot load embedded font" << path;
    }
    QFont font = QApplication::font();
    font.setFamily(QStringLiteral("DejaVu Sans"));
    QApplication::setFont(font);

    applySavedPreferences();
    QApplication::setWindowIcon(appIcon());
    app.setApplicationVersion(appVersion());
}

void askLanguageOnFirstLaunch()
{
    if (Settings::savedLanguage())
        return;
    LanguageDialog dialog(defaultLanguage(QLocale::system()));
    dialog.exec();
    installLanguage(dialog.chosenLanguage());
    Settings::saveLanguage(dialog.chosenLanguage());
}

void openFileOnLaunch(MainWindow &window, const QStringList &arguments)
{
    // Absolute, so that the file path, Save and Open Recent don't depend on the working directory.
    if (const QString file = launchFile(arguments); !file.isEmpty())
        window.openFile(QFileInfo(file).absoluteFilePath());
}

void startTutorialOnLaunch(MainWindow &window, const QStringList &arguments)
{
    if (!launchFile(arguments).isEmpty() || Settings::savedTutorialEnded())
        return;
    const int pages = static_cast<int>(embeddedTutorial().size());
    const int step = Settings::savedTutorialStep().value_or(0);
    window.startTutorial(step >= 0 && step < pages ? step : 0);
}
