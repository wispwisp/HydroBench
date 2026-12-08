// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/palettewidget.h"

#include "app/svgpixmap.h"
#include "core/catalog.h"

#include <QCoreApplication>
#include <QEvent>
#include <QPainter>
#include <QSvgRenderer>
#include <QtMath>

namespace {
constexpr QSize kIconCell(40, 44);

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

// Every picture sits centred in the same cell, so the text of all rows starts at the same x. A
// picture wider than the cell shrinks to its width.
QPixmap iconCell(const QString &path, qreal ratio)
{
    const QSizeF box = svgRenderer(path).viewBoxF().size();
    const int height = box.isEmpty()
            ? kIconCell.height()
            : qMin(kIconCell.height(), qFloor(kIconCell.width() * box.height() / box.width()));
    const QPixmap picture = svgPixmap(path, height, ratio);
    QPixmap result(kIconCell * ratio);
    result.setDevicePixelRatio(ratio);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.drawPixmap(QPointF((kIconCell.width() - picture.width() / ratio) / 2,
                               (kIconCell.height() - picture.height() / ratio) / 2),
                       picture);
    return result;
}
} // namespace

PaletteWidget::PaletteWidget(const Catalog &catalog, QWidget *parent)
    : QTreeWidget(parent)
    , m_catalog(catalog)
{
    setObjectName(QStringLiteral("paletteTree"));
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setItemsExpandable(false);
    setIconSize(kIconCell);
    setIndentation(8);

    QFont bold = font();
    bold.setBold(true);
    for (const PaletteGroup &entries : m_catalog.palette) {
        auto *group = new QTreeWidgetItem(this);
        group->setFlags(Qt::ItemIsEnabled);
        group->setFont(0, bold);
        group->setData(0, Qt::UserRole + 1, entries.name);
        group->setExpanded(true);
        for (const PaletteEntry &entry : entries.entries) {
            const bool isPart = !entry.part.isEmpty();
            const QString id = isPart ? entry.part : entry.fixture;
            const QString picture = isPart ? partPicturePath(m_catalog.part(id)->picture)
                                           : fixturePicturePath(m_catalog.fixture(id)->picture);
            auto *item = new QTreeWidgetItem(group);
            item->setFlags(Qt::ItemIsEnabled);
            item->setData(0, ItemIdRole, id);
            item->setData(0, Qt::UserRole + 2, entry.purpose);
            item->setIcon(0, QIcon(iconCell(picture, devicePixelRatioF())));
        }
    }
    retranslate();
}

void PaletteWidget::retranslate()
{
    for (int g = 0; g < topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = topLevelItem(g);
        group->setText(0, catalogText(group->data(0, Qt::UserRole + 1).toString()));
        for (int i = 0; i < group->childCount(); ++i) {
            QTreeWidgetItem *item = group->child(i);
            const QString id = item->data(0, ItemIdRole).toString();
            const PartType *part = m_catalog.part(id);
            const QString name = part ? part->name : m_catalog.fixture(id)->name;
            const QString description
                    = part ? part->description : m_catalog.fixture(id)->description;
            item->setText(0,
                          catalogText(name) + QLatin1Char('\n')
                                  + catalogText(item->data(0, Qt::UserRole + 2).toString()));
            item->setToolTip(0,
                             QStringLiteral("<b>") + catalogText(name).toHtmlEscaped()
                                     + QStringLiteral("</b><br>")
                                     + catalogText(description).toHtmlEscaped());
        }
    }
}

void PaletteWidget::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QTreeWidget::changeEvent(event);
}
