// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <Qt>

class QGraphicsItem;
class QGraphicsScene;
class QGraphicsView;
class QWidget;

QPoint viewportPoint(QGraphicsView *view, QPointF scenePos);
// The first scene item whose data(0) is id, or nullptr.
QGraphicsItem *sceneItem(QGraphicsScene *scene, const QString &id);
// Press at from, five moves ending at to, release at to.
void mouseDrag(QWidget *viewport, QPoint from, QPoint to, Qt::MouseButton button = Qt::LeftButton,
               Qt::KeyboardModifiers modifiers = {});
void wheel(QWidget *viewport, QPoint pos, int angleDeltaY);
bool fullyVisible(QGraphicsView *view, const QRectF &sceneRect);
