// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/filesuffix.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QMessageBox>

// The file dialog adds the default suffix only to a name without a dot, so not to "ул. Абая 10";
// then the question whether to replace the file is ours, in the words of Qt's dialog.
QString withSuffix(QWidget *parent, const QString &path, const QString &suffix)
{
    const QString ending = QLatin1Char('.') + suffix;
    if (path.endsWith(ending, Qt::CaseInsensitive))
        return path;
    QString result = path + ending;
    if (QFileInfo::exists(result)) {
        QMessageBox box(QMessageBox::Warning, QStringLiteral("HydroBench"),
                        QCoreApplication::translate(
                                "QFileDialog", "%1 already exists.\nDo you want to replace it?")
                                .arg(QFileInfo(result).fileName()),
                        QMessageBox::Yes | QMessageBox::No, parent);
        box.setObjectName(QStringLiteral("replaceBox"));
        box.setTextFormat(Qt::PlainText); // the text holds a file name
        box.setDefaultButton(QMessageBox::No);
        if (box.exec() != QMessageBox::Yes)
            return {};
    }
    return result;
}
