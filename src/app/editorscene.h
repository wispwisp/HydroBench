// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QGraphicsScene>
#include <QHash>
#include <QString>

class BoardItem;
class Editor;
class PartItem;
class Project;

// The cabinet: the board and one item per placed part with its designation, kept in sync with the
// project. Scene units are millimetres, with the board's top-left at (0, 0). At most one part is
// selected.
class EditorScene : public QGraphicsScene
{
    Q_OBJECT
public:
    EditorScene(Project &project, Editor &editor, QObject *parent = nullptr);
    [[nodiscard]] QRectF boardRect() const;       // board, risers and floor band: what Fit shows
    [[nodiscard]] QString selectedPartId() const; // "" if none
    void select(const QString &id);               // "" clears; an id with no part is ignored
    void retranslate();                           // riser labels

signals:
    void selectionChangedTo(const QString &id);

private:
    // Every item from the model: one changed() may move, renumber or remove many parts.
    void sync();

    Project &m_project;
    Editor &m_editor;
    BoardItem *m_board;
    QHash<QString, PartItem *> m_parts;
    QString m_selectedId;
};
