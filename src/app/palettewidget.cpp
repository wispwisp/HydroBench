// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/palettewidget.h"

#include "app/svgpixmap.h"
#include "core/catalog.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDrag>
#include <QEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QSvgRenderer>
#include <QtMath>

#include <utility>

namespace {
constexpr QSize kIconCell(40, 44);
constexpr QSize kDragIcon(28, 31);  // the row's icon at 0.7
constexpr int kDragIconOffset = 20; // px right of and below the cursor
constexpr qreal kDragIconOpacity = 0.75;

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

// The cursor marks the part's centre, where the canvas shows the preview, so the drag icon hangs to
// the lower right of the cursor, small and translucent, and never hides the preview.
QPixmap dragPixmap(const QIcon &icon, qreal ratio)
{
    QPixmap result((kDragIcon + QSize(kDragIconOffset, kDragIconOffset)) * ratio);
    result.setDevicePixelRatio(ratio);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setOpacity(kDragIconOpacity);
    painter.drawPixmap(QPoint(kDragIconOffset, kDragIconOffset), icon.pixmap(kDragIcon, ratio));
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
    setWordWrap(true); // a long name, as the pulse meter's in Russian, wraps

    for (const PaletteGroup &entries : m_catalog.palette) {
        if (!entries.engineering)
            insertGroup(topLevelItemCount(), entries);
    }
    retranslate();
}

void PaletteWidget::insertGroup(int index, const PaletteGroup &entries)
{
    QFont bold = font();
    bold.setBold(true);
    auto *group = new QTreeWidgetItem;
    group->setFlags(Qt::ItemIsEnabled);
    group->setFont(0, bold);
    group->setData(0, Qt::UserRole + 1, entries.name);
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
    insertTopLevelItem(index, group);
    group->setExpanded(true); // only takes effect once the group is in the tree
}

// A hidden group would still be a top-level item, so an engineering group is built and removed.
void PaletteWidget::setEngineeringDetails(bool shown)
{
    if (shown == m_engineeringDetails)
        return;
    m_engineeringDetails = shown;
    m_pressedItem = nullptr; // it may be a row of a removed group
    int index = 0;           // the group's place among those listed
    for (const PaletteGroup &entries : m_catalog.palette) {
        if (entries.engineering) {
            if (shown)
                insertGroup(index, entries);
            else
                delete takeTopLevelItem(index);
        }
        if (shown || !entries.engineering)
            ++index;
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

QStringList PaletteWidget::mimeTypes() const
{
    return { QString::fromLatin1(PartMimeType), QString::fromLatin1(FixtureMimeType) };
}

QMimeData *PaletteWidget::mimeData(const QList<QTreeWidgetItem *> &items) const
{
    for (const QTreeWidgetItem *item : items) {
        const QString id = item->data(0, ItemIdRole).toString();
        const char *format = m_catalog.part(id) ? PartMimeType
                : m_catalog.fixture(id)         ? FixtureMimeType
                                                : nullptr;
        if (!format)
            continue;
        auto *mime = new QMimeData;
        mime->setData(QString::fromLatin1(format), id.toUtf8());
        return mime;
    }
    return nullptr;
}

// Rows aren't selectable and QAbstractItemView only drags selected items, so the palette starts
// the drag itself (ADR 0019).
void PaletteWidget::mousePressEvent(QMouseEvent *event)
{
    m_pressedItem = nullptr;
    if (event->button() == Qt::LeftButton) {
        m_pressPos = event->position().toPoint();
        QTreeWidgetItem *item = itemAt(m_pressPos);
        const QString id = item ? item->data(0, ItemIdRole).toString() : QString();
        if (m_catalog.part(id) || m_catalog.fixture(id))
            m_pressedItem = item;
    }
    QTreeWidget::mousePressEvent(event);
}

void PaletteWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pressedItem && (event->buttons() & Qt::LeftButton)
        && (event->position().toPoint() - m_pressPos).manhattanLength()
                >= QApplication::startDragDistance()) {
        dragItem(std::exchange(m_pressedItem, nullptr));
        event->accept();
        return;
    }
    QTreeWidget::mouseMoveEvent(event);
}

void PaletteWidget::dragItem(QTreeWidgetItem *item)
{
    auto *drag = new QDrag(this);
    drag->setMimeData(mimeData({ item }));
    drag->setPixmap(dragPixmap(item->icon(0), devicePixelRatioF()));
    drag->setHotSpot(QPoint(0, 0));
    drag->exec(Qt::CopyAction);
}
