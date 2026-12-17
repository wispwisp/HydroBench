// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QRectF>
#include <QWidget>

class PaletteWidget;

// The tutorial's rings around widgets and a palette entry, drawn over the whole window. Clicks go
// through to the widgets under it. It stays on top of the window's other children and follows its
// widgets' geometry and the palette's scrolling (ported from Electricity, ADR 0007).
class RingOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit RingOverlay(QWidget *window); // objectName tutorialRingOverlay
    // paletteId "" for none; the entry is scrolled into view
    void setRings(const QList<QWidget *> &widgets, PaletteWidget *palette,
                  const QString &paletteId);
    // How far a ring reaches past its widget's edges, in pixels.
    static int ringReach();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    // Where the rings are now; repaints what changed.
    void relayout();
    // Watches the widget and its ancestors below the window for moves, resizes and visibility.
    void watch(QWidget *widget);

    QList<QPointer<QWidget>> m_widgets;
    QPointer<PaletteWidget> m_palette;
    QPersistentModelIndex m_entry;
    QList<QPointer<QWidget>> m_watched;
    QList<QRectF> m_rings; // the middle of each ring's stroke
};
