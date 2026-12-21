// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/canvasview.h"

#include "app/editorscene.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr qreal kZoomStep = 1.15; // per wheel notch
constexpr qreal kMinZoom = 0.1;
constexpr qreal kMaxZoom = 8;
constexpr qreal kFitMargin = 40; // scene units around the board
} // namespace

CanvasView::CanvasView(EditorScene *scene, QWidget *parent)
    : QGraphicsView(scene, parent)
{
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                   | QPainter::SmoothPixmapTransform);
    setResizeAnchor(AnchorViewCenter);
    // Moves without a button reach the scene, so that a move whose release went elsewhere ends.
    viewport()->setMouseTracking(true);
}

void CanvasView::fitToBoard()
{
    m_viewChanged = false;
    m_sizeWithoutBar = QSize();
    QRectF board = static_cast<EditorScene *>(scene())->boardRect();
    if (!m_kept.isEmpty())
        board |= m_kept;
    fitInView(board.adjusted(-kFitMargin, -kFitMargin, kFitMargin, kFitMargin),
              Qt::KeepAspectRatio);
}

void CanvasView::keepInView(const QRectF &rect)
{
    m_kept = rect;
    m_sizeWithoutBar = QSize();
    if (!rect.isEmpty() && isVisible() && !viewport()->size().isEmpty())
        bringIntoView(rect);
}

void CanvasView::bringIntoView(const QRectF &rect)
{
    const QRectF wanted = rect.adjusted(-kFitMargin, -kFitMargin, kFitMargin, kFitMargin);
    const qreal zoom = transform().m11();
    const qreal fit = std::min(viewport()->width() / wanted.width(),
                               viewport()->height() / wanted.height());
    if (fit < zoom) {
        const qreal factor = std::max(fit, kMinZoom) / zoom;
        scale(factor, factor);
    }
    ensureVisible(wanted, 0, 0);
}

void CanvasView::showEvent(QShowEvent *event)
{
    QGraphicsView::showEvent(event);
    fitUntilViewChanged();
}

void CanvasView::resizeEvent(QResizeEvent *event)
{
    QGraphicsView::resizeEvent(event);
    // A fit switches the scroll bars, and a bar resizes the viewport, which is fitted again. At
    // some sizes the fit without a bar needs it and the smaller fit beside the bar doesn't; there
    // the smaller one stays, or the two would take turns without end.
    const bool byScrollBar = size() == std::exchange(m_size, size());
    if (byScrollBar && event->size() == m_sizeWithoutBar)
        return;
    fitUntilViewChanged();
    if (byScrollBar && event->oldSize().boundedTo(event->size()) == event->size())
        m_sizeWithoutBar = event->oldSize();
}

// Small screens show the window at its default size and maximize it afterwards, so the board stays
// fitted until the user zooms or pans.
void CanvasView::fitUntilViewChanged()
{
    if (!m_viewChanged && isVisible() && !viewport()->size().isEmpty())
        fitToBoard();
}

void CanvasView::wheelEvent(QWheelEvent *event)
{
    m_viewChanged = true;
    const qreal zoom = transform().m11();
    const qreal notches = event->angleDelta().y() / qreal(QWheelEvent::DefaultDeltasPerStep);
    const qreal factor = std::clamp(std::pow(kZoomStep, notches), kMinZoom / zoom, kMaxZoom / zoom);
    const QPointF cursor = event->position();
    const QPointF anchor = mapToScene(cursor.toPoint());
    scale(factor, factor);
    // Scroll back so that the scene point under the cursor stays under it.
    const QPointF shift = mapFromScene(anchor) - cursor;
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + qRound(shift.x()));
    verticalScrollBar()->setValue(verticalScrollBar()->value() + qRound(shift.y()));
    event->accept();
}

void CanvasView::mousePressEvent(QMouseEvent *event)
{
    if (!panPress(event))
        QGraphicsView::mousePressEvent(event);
}

// The press of a quick second pan drag arrives as a double click.
void CanvasView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (!panPress(event))
        QGraphicsView::mouseDoubleClickEvent(event);
}

bool CanvasView::panPress(QMouseEvent *event)
{
    const bool panButton = event->button() == Qt::MiddleButton
            || (event->button() == Qt::LeftButton && m_spaceHeld);
    // With another button held, the press goes to the scene.
    const bool onlyButton = event->buttons() == event->button();
    if (m_panButton == Qt::NoButton && panButton && onlyButton) {
        m_viewChanged = true;
        m_panButton = event->button();
        m_panFrom = event->position().toPoint();
        updateCursor();
    }
    if (m_panButton == Qt::NoButton)
        return false;
    event->accept();
    return true;
}

void CanvasView::mouseMoveEvent(QMouseEvent *event)
{
    if (m_panButton == Qt::NoButton) {
        QGraphicsView::mouseMoveEvent(event);
        m_overSwitch = static_cast<EditorScene *>(scene())->switchAt(
                mapToScene(event->position().toPoint()));
        updateCursor();
        return;
    }
    const QPoint pos = event->position().toPoint();
    const QPoint delta = pos - m_panFrom;
    m_panFrom = pos;
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
    verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
    event->accept();
}

// Releases of other buttons reach the scene.
void CanvasView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != m_panButton) {
        QGraphicsView::mouseReleaseEvent(event);
        return;
    }
    m_panButton = Qt::NoButton;
    updateCursor();
    event->accept();
}

void CanvasView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() != Qt::Key_Space) {
        QGraphicsView::keyPressEvent(event);
        return;
    }
    m_spaceHeld = true;
    updateCursor();
    event->accept();
}

void CanvasView::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() != Qt::Key_Space) {
        QGraphicsView::keyReleaseEvent(event);
        return;
    }
    if (!event->isAutoRepeat()) {
        m_spaceHeld = false;
        updateCursor();
    }
    event->accept();
}

// The Space release may never arrive once focus is gone.
void CanvasView::focusOutEvent(QFocusEvent *event)
{
    m_spaceHeld = false;
    updateCursor();
    QGraphicsView::focusOutEvent(event);
}

void CanvasView::updateCursor()
{
    if (m_panButton != Qt::NoButton)
        viewport()->setCursor(Qt::ClosedHandCursor);
    else if (m_spaceHeld)
        viewport()->setCursor(Qt::OpenHandCursor);
    else if (m_overSwitch)
        viewport()->setCursor(Qt::PointingHandCursor);
    else
        viewport()->unsetCursor();
}
