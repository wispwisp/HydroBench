// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QGraphicsView>

class EditorScene;

// The editor canvas: wheel zoom about the cursor, middle-button or Space+left-button pan, and
// fitting the board into the view, which it redoes on resizes until the user zooms or pans, and
// again after the next fit. The pointer is a pointing hand where a click would switch a valve or a
// fixture.
class CanvasView : public QGraphicsView
{
    Q_OBJECT
public:
    explicit CanvasView(EditorScene *scene, QWidget *parent = nullptr);
    // fits the scene's board rect and the rect kept in view with a margin, keeping the aspect
    // ratio; resizes refit again
    void fitToBoard();
    // Brings the rect into view now and keeps it in every fit after; an empty rect keeps nothing.
    void keepInView(const QRectF &rect);

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void fitUntilViewChanged();
    // Zooms out if the rect with a margin doesn't fit, then scrolls as little as it takes.
    void bringIntoView(const QRectF &rect);
    // Starts a pan or takes part in one; true if the press belongs to a pan.
    bool panPress(QMouseEvent *event);
    void updateCursor();

    QRectF m_kept;
    QSize m_size; // the view's own, at the viewport's last resize
    // The viewport's size just before a scroll bar came; empty again after any other fit.
    QSize m_sizeWithoutBar;
    bool m_viewChanged = false; // the user zoomed or panned
    bool m_spaceHeld = false;
    bool m_overSwitch = false; // the last move without a pan was where a click would switch
    Qt::MouseButton m_panButton = Qt::NoButton; // NoButton while not panning
    QPoint m_panFrom;
};
