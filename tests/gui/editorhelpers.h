// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <Qt>

class PaletteWidget;
class QComboBox;
class QGraphicsItem;
class QGraphicsScene;
class QGraphicsView;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;

QPoint viewportPoint(QGraphicsView *view, QPointF scenePos);
// The first scene item whose data(0) is id, or nullptr.
QGraphicsItem *sceneItem(QGraphicsScene *scene, const QString &id);
// Press at from, five moves ending at to, release at to.
void mouseDrag(QWidget *viewport, QPoint from, QPoint to, Qt::MouseButton button = Qt::LeftButton,
               Qt::KeyboardModifiers modifiers = {});
void wheel(QWidget *viewport, QPoint pos, int angleDeltaY);
bool fullyVisible(QGraphicsView *view, const QRectF &sceneRect);
// The palette row of a part or fixture, or nullptr.
QTreeWidgetItem *paletteItem(QTreeWidget *tree, const QString &id);
// Offscreen drags end at once (ADR 0019), so these send the canvas viewport the events Qt delivers
// while a part is dragged from the palette: enter and move at viewportPos, with the palette's own
// drag data, the copy action and the left button.
void dragPartOver(QGraphicsView *view, PaletteWidget *palette, const QString &partId,
                  QPoint viewportPos);
// A move of the drag in progress to viewportPos.
void moveDrag(QGraphicsView *view, QPoint viewportPos);
void leaveDrag(QGraphicsView *view);
// Enter, move and drop at viewportPos.
void dropPart(QGraphicsView *view, PaletteWidget *palette, const QString &partId,
              QPoint viewportPos);
// Clicks the combo, waits for its popup view and clicks the item with that text.
void chooseComboItem(QComboBox *combo, const QString &text);
