// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QGraphicsScene>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QString>

#include <optional>

class BoardItem;
class Editor;
class PartItem;
class QAction;
class QMenu;

// The cabinet: the board and one item per placed part with its designation, kept in sync with the
// project. Scene units are millimetres, with the board's top-left at (0, 0). At most one part is
// selected, by a click. Parts dragged from the palette show a preview and are placed through the
// Editor; placed parts are moved by dragging them, also through the Editor. While a part is dragged
// over a spot where it fits, the other parts make room: they show where the drop would put them.
class EditorScene : public QGraphicsScene
{
    Q_OBJECT
public:
    EditorScene(Project &project, Editor &editor, QObject *parent = nullptr);
    [[nodiscard]] QRectF boardRect() const; // board, risers and the floor under it, without its
                                            // side overhang: what Fit shows
    [[nodiscard]] QString selectedPartId() const; // "" if none
    void select(const QString &id);               // "" clears; an id with no part is ignored
    void retranslate();                           // riser labels
    // Right-clicking a part selects it and shows these.
    void setPartContextActions(const QList<QAction *> &actions);
    // Where a part of that type centred at the point would go; nullopt with the reason (NoSidePort,
    // OffFloor or Outside; Invalid for an unknown type) when there is no spot.
    [[nodiscard]] std::optional<Spot> spotAt(const QString &type, QPointF centre,
                                             QStringView movingId = {},
                                             Placement *whyNot = nullptr) const;

signals:
    void selectionChangedTo(const QString &id);

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragMoveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragLeaveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dropEvent(QGraphicsSceneDragDropEvent *event) override;

private:
    // Every item from the model: one changed() may move, renumber or remove many parts.
    void sync();
    // Every placed part's item at its rect in the layout, hidden if the layout lacks it; every item
    // shown where the model has it when the layout is empty.
    void placeItems(const QHash<QString, QRectF> &layout = {});
    void removePreview();
    [[nodiscard]] QString partAt(QPointF scenePos) const; // the placed part there; "" if none
    void showContextMenu(QGraphicsSceneMouseEvent *event);
    // Shows the part being moved, with its side part, where a release with the part centred at the
    // point would put it, and the other parts making room; tinted where it can't go, with the
    // others where the model has them; where it has no place, under the cursor.
    void liftTo(QPointF centre);
    void cancelMove(); // every item back where the model has it

    Project &m_project;
    Editor &m_editor;
    BoardItem *m_board;
    QHash<QString, PartItem *> m_parts;
    QString m_selectedId;
    PartItem *m_preview = nullptr; // while a part is dragged from the palette over the scene
    QList<QAction *> m_contextActions;
    QPointer<QMenu> m_contextMenu; // owned by the view it first showed on
    QString m_movingId;            // pressed with the left button, until the release
    bool m_lifted = false;         // dragged past the start distance
    QPoint m_pressScreenPos;
    QPointF m_grabOffset; // from the part's centre to the press
};
