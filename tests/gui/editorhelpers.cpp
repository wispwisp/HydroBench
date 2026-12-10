// SPDX-License-Identifier: GPL-3.0-or-later
#include "editorhelpers.h"

#include "app/palettewidget.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QGraphicsItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>
#include <QTest>
#include <QTreeWidget>
#include <QWheelEvent>

#include <algorithm>

namespace {
// The data of the drag in progress. Qt keeps it until the drag ends, and the view hands it to the
// scene again on leave; owned by the view, so it goes away with a window closed mid-drag.
QPointer<QMimeData> dragData;

void dropDragged(QGraphicsView *view, QPoint viewportPos)
{
    QDropEvent drop(viewportPos, Qt::CopyAction, dragData, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &drop);
    delete dragData;
}
} // namespace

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

QTreeWidgetItem *paletteItem(QTreeWidget *tree, const QString &id)
{
    for (int g = 0; g < tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = tree->topLevelItem(g);
        for (int i = 0; i < group->childCount(); ++i) {
            if (group->child(i)->data(0, PaletteWidget::ItemIdRole).toString() == id)
                return group->child(i);
        }
    }
    return nullptr;
}

void dragPartOver(QGraphicsView *view, PaletteWidget *palette, const QString &partId,
                  QPoint viewportPos)
{
    delete dragData;
    QTreeWidgetItem *item = paletteItem(palette, partId);
    QVERIFY2(item, "no such palette item");
    dragData = palette->mimeData({ item });
    QVERIFY2(dragData, "the item has no drag data");
    dragData->setParent(view);
    QDragEnterEvent enter(QPointF(viewportPos), Qt::CopyAction, dragData, Qt::LeftButton,
                          Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &enter);
    QDragMoveEvent move(QPointF(viewportPos), Qt::CopyAction, dragData, Qt::LeftButton,
                        Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &move);
}

void moveDrag(QGraphicsView *view, QPoint viewportPos)
{
    QVERIFY2(dragData, "no drag in progress");
    QDragMoveEvent move(QPointF(viewportPos), Qt::CopyAction, dragData, Qt::LeftButton,
                        Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &move);
}

void leaveDrag(QGraphicsView *view)
{
    QDragLeaveEvent leave;
    QApplication::sendEvent(view->viewport(), &leave);
    delete dragData;
}

void dropPart(QGraphicsView *view, PaletteWidget *palette, const QString &partId,
              QPoint viewportPos)
{
    dragPartOver(view, palette, partId, viewportPos);
    dropDragged(view, viewportPos);
}

void chooseComboItem(QComboBox *combo, const QString &text)
{
    QTest::mouseClick(combo, Qt::LeftButton);
    QAbstractItemView *view = combo->view();
    QTRY_VERIFY(view->isVisible());
    const int row = combo->findText(text);
    QVERIFY(row >= 0);
    const QPoint itemPos = view->visualRect(view->model()->index(row, 0)).center();
    // The popup only accepts a click after the pointer has moved onto the item, and a move to
    // where the pointer already is does nothing.
    QTest::mouseMove(view->viewport(), itemPos + QPoint(1, 0));
    QTest::mouseMove(view->viewport(), itemPos);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, itemPos);
}
