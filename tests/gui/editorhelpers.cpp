// SPDX-License-Identifier: GPL-3.0-or-later
#include "editorhelpers.h"

#include <QApplication>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QMouseEvent>
#include <QTest>
#include <QWheelEvent>

#include <algorithm>

QPoint viewportPoint(QGraphicsView *view, QPointF scenePos)
{
    return view->mapFromScene(scenePos);
}

QGraphicsItem *sceneItem(QGraphicsScene *scene, const QString &id)
{
    const QList<QGraphicsItem *> items = scene->items();
    const auto it = std::ranges::find_if(
            items, [&](const QGraphicsItem *item) { return item->data(0).toString() == id; });
    return it == items.end() ? nullptr : *it;
}

void mouseDrag(QWidget *viewport, QPoint from, QPoint to, Qt::MouseButton button,
               Qt::KeyboardModifiers modifiers)
{
    QTest::mousePress(viewport, button, modifiers, from);
    constexpr int moves = 5;
    for (int i = 1; i <= moves; ++i) {
        const QPoint pos = from + (to - from) * i / moves;
        QMouseEvent move(QEvent::MouseMove, pos, viewport->mapToGlobal(pos), Qt::NoButton, button,
                         modifiers);
        QApplication::sendEvent(viewport, &move);
    }
    QTest::mouseRelease(viewport, button, modifiers, to);
}

void wheel(QWidget *viewport, QPoint pos, int angleDeltaY)
{
    QWheelEvent event(pos, viewport->mapToGlobal(pos), QPoint(), QPoint(0, angleDeltaY),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &event);
}

bool fullyVisible(QGraphicsView *view, const QRectF &sceneRect)
{
    return view->viewport()->rect().contains(view->mapFromScene(sceneRect).boundingRect());
}
