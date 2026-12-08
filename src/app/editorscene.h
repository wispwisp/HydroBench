// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QGraphicsScene>
#include <QHash>
#include <QString>

#include <optional>

class BoardItem;
class Editor;
class PartItem;

// The cabinet: the board and one item per placed part with its designation, kept in sync with the
// project. Scene units are millimetres, with the board's top-left at (0, 0). At most one part is
// selected. Parts dragged from the palette show a preview and are placed through the Editor.
class EditorScene : public QGraphicsScene
{
    Q_OBJECT
public:
    EditorScene(Project &project, Editor &editor, QObject *parent = nullptr);
    [[nodiscard]] QRectF boardRect() const;       // board, risers and floor band: what Fit shows
    [[nodiscard]] QString selectedPartId() const; // "" if none
    void select(const QString &id);               // "" clears; an id with no part is ignored
    void retranslate();                           // riser labels
    // Where a part of that type centred at the point would go; nullopt with the reason (NoSidePort,
    // OffFloor or Outside; Invalid for an unknown type) when there is no spot.
    [[nodiscard]] std::optional<Spot> spotAt(const QString &type, QPointF centre,
                                             QStringView movingId = {},
                                             Placement *whyNot = nullptr) const;

signals:
    void selectionChangedTo(const QString &id);

protected:
    void dragEnterEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragMoveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragLeaveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dropEvent(QGraphicsSceneDragDropEvent *event) override;

private:
    // Every item from the model: one changed() may move, renumber or remove many parts.
    void sync();
    void removePreview();

    Project &m_project;
    Editor &m_editor;
    BoardItem *m_board;
    QHash<QString, PartItem *> m_parts;
    QString m_selectedId;
    PartItem *m_preview = nullptr; // while a part is dragged from the palette over the scene
};
