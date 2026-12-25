// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/aboutdialog.h"

#include "app/svgpixmap.h"
#include "core/version.h"

#include <QDialogButtonBox>
#include <QFile>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QVBoxLayout>

#include <array>

namespace {

constexpr int kIconSize = 64;

QString link(const QString &url)
{
    return QStringLiteral("<a href=\"%1\">%1</a>").arg(url);
}

QString paragraph(const QString &html)
{
    return QStringLiteral("<p>%1</p>").arg(html);
}

QString readResource(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll());
}

} // namespace

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("aboutDialog"));
    setWindowTitle(tr("About HydroBench"));

    auto *icon = new QLabel(this);
    icon->setObjectName(QStringLiteral("aboutIcon"));
    icon->setPixmap(appIcon().pixmap(kIconSize, kIconSize));
    icon->setAlignment(Qt::AlignTop);
    auto *version = new QLabel(QStringLiteral("HydroBench ") + appVersion(), this);
    version->setObjectName(QStringLiteral("aboutVersion"));
    QFont bold = version->font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.4);
    version->setFont(bold);

    const QString qt = QString::fromLatin1(qVersion());
    const QString qtSource = QStringLiteral("https://download.qt.io/archive/qt/%1/%2/submodules/")
                                     .arg(qt.section(u'.', 0, 1), qt);
    const QString source
            = QStringLiteral("https://github.com/wispwisp/HydroBench/tree/v") + appVersion();
    auto *text = new QLabel(this);
    text->setObjectName(QStringLiteral("aboutText"));
    text->setTextFormat(Qt::RichText);
    text->setOpenExternalLinks(true);
    text->setWordWrap(true);
    text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    text->setText(paragraph(tr("Design and test an apartment's water unit"))
                  + paragraph(QStringLiteral("© 2026 the HydroBench contributors"))
                  + paragraph(tr("Free software under the GNU GPL v3 or later. It comes with "
                                 "ABSOLUTELY NO WARRANTY."))
                  + paragraph(tr("Source code: %1").arg(link(source)))
                  + paragraph(tr("Uses Qt %1 under the GNU LGPL v3.").arg(qt)
                              + QStringLiteral("<br>")
                              + tr("Qt source code: %1").arg(link(qtSource))
                              + QStringLiteral("<br>Qt: Copyright (C) The Qt Company Ltd. and "
                                               "other contributors."))
                  + paragraph(tr("Font: DejaVu Sans, DejaVu Fonts License")));

    auto *head = new QVBoxLayout;
    head->addWidget(version);
    head->addWidget(text, 1);
    auto *aboutPage = new QWidget(this);
    auto *aboutLayout = new QHBoxLayout(aboutPage);
    aboutLayout->addWidget(icon);
    aboutLayout->addLayout(head, 1);

    auto *list = new QListWidget(this);
    list->setObjectName(QStringLiteral("licenseList"));
    auto *licenseText = new QPlainTextEdit(this);
    licenseText->setObjectName(QStringLiteral("licenseText"));
    licenseText->setReadOnly(true);
    licenseText->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    licenseText->setFont(mono);
    struct License
    {
        QString name;
        const char *resource;
    };
    const std::array<License, 5> licenses = { {
            { QStringLiteral("GNU General Public License v3"), ":/licenses/GPL-3.0.txt" },
            { QStringLiteral("GNU Lesser General Public License v3"), ":/licenses/LGPL-3.0.txt" },
            { QStringLiteral("DejaVu Fonts License"), ":/licenses/DejaVu.txt" },
            { tr("Third-party code in Qt"), ":/licenses/qt-third-party.txt" },
            { tr("Libraries linked on Linux"), ":/licenses/linux-libraries.txt" },
    } };
    for (const auto &license : licenses) {
        auto *item = new QListWidgetItem(license.name, list);
        item->setData(Qt::UserRole, QString::fromLatin1(license.resource));
    }
    connect(list, &QListWidget::currentItemChanged, this, [licenseText](QListWidgetItem *current) {
        if (current)
            licenseText->setPlainText(readResource(current->data(Qt::UserRole).toString()));
    });
    list->setCurrentRow(0);

    auto *licensesPage = new QWidget(this);
    auto *licensesLayout = new QHBoxLayout(licensesPage);
    licensesLayout->addWidget(list);
    licensesLayout->addWidget(licenseText, 1);
    list->setFixedWidth(list->sizeHintForColumn(0) + 2 * list->frameWidth() + 16);

    auto *tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("aboutTabs"));
    tabs->addTab(aboutPage, tr("About"));
    tabs->addTab(licensesPage, tr("Licenses"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->setObjectName(QStringLiteral("aboutButtons"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addWidget(buttons);
    resize(720, 480);
}
