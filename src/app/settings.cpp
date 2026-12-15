// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/settings.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace Settings {

namespace {
QSettings open()
{
    return { QSettings::IniFormat, QSettings::UserScope, QStringLiteral("hydrobench"),
             QStringLiteral("hydrobench") };
}
} // namespace

std::optional<Language> savedLanguage()
{
    return languageFromCode(open().value(QStringLiteral("language")).toString());
}

void saveLanguage(Language language)
{
    open().setValue(QStringLiteral("language"), languageCode(language));
}

Theme::Mode savedTheme()
{
    return open().value(QStringLiteral("theme")).toString() == QStringLiteral("light")
            ? Theme::Mode::Light
            : Theme::Mode::Dark;
}

void saveTheme(Theme::Mode mode)
{
    open().setValue(QStringLiteral("theme"),
                    mode == Theme::Mode::Light ? QStringLiteral("light") : QStringLiteral("dark"));
}

bool savedFlowArrows()
{
    return open().value(QStringLiteral("flowArrows"), true).toBool();
}

void saveFlowArrows(bool shown)
{
    open().setValue(QStringLiteral("flowArrows"), shown);
}

QString savedFileFolder()
{
    const QString folder = open().value(QStringLiteral("fileFolder")).toString();
    if (QFileInfo(folder).isDir())
        return folder;
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QFileInfo(documents).isDir() ? documents : QDir::homePath();
}

void saveFileFolder(const QString &folder)
{
    open().setValue(QStringLiteral("fileFolder"), folder);
}

QStringList savedRecentFiles()
{
    return open().value(QStringLiteral("recentFiles")).toStringList();
}

void saveRecentFiles(const QStringList &files)
{
    open().setValue(QStringLiteral("recentFiles"), files);
}

} // namespace Settings
