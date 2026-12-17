// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ringoverlay.h"

#include "app/palettewidget.h"
#include "app/theme.h"

#include <QChildEvent>
#include <QPainter>
#include <QRegion>
#include <QScrollArea>
#include <QScrollBar>
#include <QTreeWidgetItemIterator>

#include <cmath>

namespace {
// Pixels, as the scene's rings.
constexpr qreal kRingGap = 1;
constexpr qreal kRingWidth = 3;
constexpr qreal kRingEdgeWidth = 1;
constexpr qreal kRingRadius = 4;
// From the middle of the stroke to its outer edge, and from a marked rect to that middle.
constexpr qreal kRingHalf = kRingEdgeWidth + kRingWidth / 2;
constexpr qreal kRingGrow = kRingGap + kRingHalf;

// The viewport of the scroll area the widget scrolls in, in the window's coordinates; null if none.
QRect scrollRoom(const QWidget *widget, const QWidget *window)
{
    for (const QWidget *parent = widget->parentWidget(); parent && parent != window;
         parent = parent->parentWidget()) {
        if (const auto *scroll = qobject_cast<const QScrollArea *>(parent)) {
            const QWidget *viewport = scroll->viewport();
            return { viewport->mapTo(window, QPoint()), viewport->size() };
        }
    }
    return {};
}
} // namespace

RingOverlay::RingOverlay(QWidget *window)
    : QWidget(window)
{
    setObjectName(QStringLiteral("tutorialRingOverlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setGeometry(window->rect());
    window->installEventFilter(this);
    show();
}

void RingOverlay::setRings(const QList<QWidget *> &widgets, PaletteWidget *palette,
                           const QString &paletteId)
{
    for (const QPointer<QWidget> &watched : std::as_const(m_watched)) {
        if (watched)
            watched->removeEventFilter(this);
    }
    m_watched.clear();
    m_widgets.clear();
    for (QWidget *widget : widgets) {
        m_widgets << widget;
        watch(widget);
    }
    m_palette = palette;
    m_entry = QPersistentModelIndex();
    if (palette && !paletteId.isEmpty()) {
        for (QTreeWidgetItemIterator it(palette); *it; ++it) {
            if ((*it)->data(0, PaletteWidget::ItemIdRole).toString() == paletteId) {
                palette->scrollToItem(*it);
                m_entry = palette->indexFromItem(*it);
                break;
            }
        }
        watch(palette->viewport());
        for (const QScrollBar *bar :
             { palette->verticalScrollBar(), palette->horizontalScrollBar() })
            connect(bar, &QScrollBar::valueChanged, this, &RingOverlay::relayout,
                    Qt::UniqueConnection);
    }
    raise(); // above a dock just brought to the front of its tabs
    relayout();
}

int RingOverlay::ringReach()
{
    return static_cast<int>(std::ceil(kRingGrow + kRingHalf));
}

bool RingOverlay::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Resize:
        if (watched == parentWidget())
            setGeometry(parentWidget()->rect());
        relayout();
        break;
    case QEvent::Move:
    case QEvent::Show:
    case QEvent::Hide:
        relayout();
        break;
    case QEvent::ZOrderChange:
        // A raised dock would cover the rings of the widgets in it. Raised after the dock's own
        // handling: a tabbed dock comes to the front of its tabs only as the window's last child.
        QMetaObject::invokeMethod(this, &QWidget::raise, Qt::QueuedConnection);
        break;
    case QEvent::ChildAdded: {
        // A widget added to the window later would cover the rings. A dialog is a window of its
        // own, and moving the overlay past an open one took the activation from it.
        const QObject *child = static_cast<QChildEvent *>(event)->child();
        if (watched == parentWidget() && child->isWidgetType()
            && !static_cast<const QWidget *>(child)->isWindow())
            raise();
        break;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void RingOverlay::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    for (const QRectF &ring : std::as_const(m_rings)) {
        painter.setPen(QPen(Theme::ringEdgeColor(), kRingWidth + 2 * kRingEdgeWidth));
        painter.drawRoundedRect(ring, kRingRadius, kRingRadius);
        painter.setPen(QPen(Theme::ringColor(), kRingWidth));
        painter.drawRoundedRect(ring, kRingRadius, kRingRadius);
    }
}

// A palette entry spans the viewport's width, so its ring keeps inside the viewport, clear of the
// scroll bar; above and below, it lies on the neighbouring entries. A widget in a scroll area keeps
// its ring inside the area's viewport too, and has none while scrolled out of it.
void RingOverlay::relayout()
{
    QWidget *window = parentWidget();
    const auto shown = [window](const QWidget *widget) {
        return widget && widget->isVisible() && widget->window() == window;
    };
    const auto grown = [](const QRectF &rect) {
        return rect.adjusted(-kRingGrow, -kRingGrow, kRingGrow, kRingGrow);
    };
    QList<QRectF> rings;
    // The ring around rect, kept inside room; none if rect is out of it.
    const auto ringIn = [&](const QRect &rect, const QRect &room) {
        if (rect.intersects(room)) {
            rings << grown(rect).intersected(
                    QRectF(room).adjusted(kRingHalf, kRingHalf, -kRingHalf, -kRingHalf));
        }
    };
    for (const QPointer<QWidget> &widget : std::as_const(m_widgets)) {
        if (!shown(widget))
            continue;
        const QRect rect(widget->mapTo(window, QPoint()), widget->size());
        if (const QRect room = scrollRoom(widget, window); !room.isNull())
            ringIn(rect, room);
        else
            rings << grown(rect);
    }
    if (shown(m_palette) && m_entry.isValid()) {
        const QWidget *viewport = m_palette->viewport();
        const QRect room(viewport->mapTo(window, QPoint()), viewport->size());
        ringIn(m_palette->visualRect(m_entry).translated(room.topLeft()), room);
    }
    if (rings == m_rings)
        return;
    QRegion dirty;
    for (const QRectF &ring : m_rings + rings)
        dirty += grown(ring).toAlignedRect();
    m_rings = rings;
    update(dirty);
}

void RingOverlay::watch(QWidget *widget)
{
    for (QWidget *w = widget; w && w != parentWidget(); w = w->parentWidget()) {
        w->installEventFilter(this);
        m_watched << w;
    }
}
