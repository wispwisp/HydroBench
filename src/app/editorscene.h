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
class JointItem;
class PartItem;
class PipeItem;
class QAction;
class QMenu;

// The cabinet: the board, one item per placed part with its designation, one per fixture standing
// on the floor, one per joint and one per pipe, kept in sync with the project. Scene units are
// millimetres, with the board's top-left at (0, 0). At most one part, fixture, joint or pipe is
// selected, by a click. Parts and fixtures dragged from the palette show a preview and are placed
// through the Editor; placed ones are moved by dragging them, also through the Editor. While a part
// is dragged over a spot where it fits, the other parts make room: they show where the drop would
// put them.
class EditorScene : public QGraphicsScene
{
    Q_OBJECT
public:
    EditorScene(Project &project, Editor &editor, QObject *parent = nullptr);
    // The board, the risers and the floor under it without its side overhang, with every fixture:
    // what Fit shows.
    [[nodiscard]] QRectF boardRect() const;
    [[nodiscard]] QString selectedPartId() const; // a part's or a fixture's id; "" if none
    void select(const QString &id); // "" clears; an id with no part or fixture is ignored
    [[nodiscard]] QString selectedJointKey() const; // "" if none
    // "" clears; a key with no joint is ignored. One thing is selected at a time: selecting a joint
    // clears the part, and selecting a part (select) clears the joint; the cleared one's signal
    // comes first, with "".
    void selectJoint(const QString &key);
    [[nodiscard]] QString selectedPipeId() const; // "" if none
    // "" clears; an id with no pipe is ignored. Like selectJoint: one thing is selected at a time.
    void selectPipe(const QString &id);
    void retranslate(); // riser labels
    // Right-clicking a part selects it and shows these.
    void setPartContextActions(const QList<QAction *> &actions);
    // Where a part of that type centred at the point would go; nullopt with the reason (NoSidePort,
    // OffFloor or Outside; Invalid for an unknown type) when there is no spot.
    [[nodiscard]] std::optional<Spot> spotAt(const QString &type, QPointF centre,
                                             QStringView movingId = {},
                                             Placement *whyNot = nullptr) const;
    // The left edge a fixture centred at the point gets, kept on the floor.
    [[nodiscard]] double fixtureXAt(const QString &type, QPointF centre) const;

signals:
    void selectionChangedTo(const QString &id);
    void jointSelectionChangedTo(const QString &key);
    void pipeSelectionChangedTo(const QString &id);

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
    // shown where the model has it when the layout is empty. The joints hide while a part is
    // dragged or lifted.
    void placeItems(const QHash<QString, QRectF> &layout = {});
    void showJoints(); // and the pipes, unless a part is dragged over the scene or lifted
    void removePreview();
    [[nodiscard]] QString partAt(QPointF scenePos) const;  // the part or fixture there; "" if none
    [[nodiscard]] QString jointAt(QPointF scenePos) const; // the joint there; "" if none
    [[nodiscard]] QString pipeAt(QPointF scenePos) const;  // the pipe there; "" if none
    void showContextMenu(QGraphicsSceneMouseEvent *event);
    // Shows the part being moved, with its side part, where a release with the part centred at the
    // point would put it, and the other parts making room; tinted where it can't go, with the
    // others where the model has them; where it has no place, under the cursor. A fixture shows on
    // the floor under the point, tinted where it can't stand.
    void liftTo(QPointF centre);
    void cancelMove(); // every item back where the model has it
    // A part's or a fixture's picture, where the model has it.
    [[nodiscard]] QRectF modelRect(QStringView id) const;

    Project &m_project;
    Editor &m_editor;
    BoardItem *m_board;
    QHash<QString, PartItem *> m_parts; // parts and fixtures, by id
    QString m_selectedId;
    QHash<QString, JointItem *> m_joints; // by key
    QString m_selectedJoint;
    QHash<QString, PipeItem *> m_pipes; // by id
    QString m_selectedPipe;
    PartItem *m_preview = nullptr; // while a part or fixture is dragged from the palette over it
    QList<QAction *> m_contextActions;
    QPointer<QMenu> m_contextMenu; // owned by the view it first showed on
    QString m_movingId;            // pressed with the left button, until the release
    bool m_lifted = false;         // dragged past the start distance
    QPoint m_pressScreenPos;
    QPointF m_grabOffset; // from the part's centre to the press
};
