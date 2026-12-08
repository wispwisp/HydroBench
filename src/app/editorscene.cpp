// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editorscene.h"

#include "app/sceneitems.h"
#include "app/svgpixmap.h"
#include "core/project.h"

#include <utility>

namespace {
constexpr qreal kSceneMargin = 1000; // room to pan around the board
} // namespace

EditorScene::EditorScene(Project &project, Editor &editor, QObject *parent)
    : QGraphicsScene(parent)
    , m_project(project)
    , m_editor(editor)
    , m_board(new BoardItem)
{
    m_board->setZValue(-1);
    addItem(m_board);
    setSceneRect(boardRect().adjusted(-kSceneMargin, -kSceneMargin, kSceneMargin, kSceneMargin));
    connect(&m_project, &Project::changed, this, &EditorScene::sync);
    retranslate();
    sync();
}

QRectF EditorScene::boardRect() const
{
    return m_board->sceneBoundingRect();
}

QString EditorScene::selectedPartId() const
{
    return m_selectedId;
}

void EditorScene::select(const QString &id)
{
    if (id == m_selectedId || (!id.isEmpty() && !m_parts.contains(id)))
        return;
    if (PartItem *previous = m_parts.value(m_selectedId))
        previous->setSelectedLook(false);
    m_selectedId = id;
    if (PartItem *item = m_parts.value(id))
        item->setSelectedLook(true);
    emit selectionChangedTo(id);
}

void EditorScene::retranslate()
{
    m_board->setRiserLabels(tr("Cold"), tr("Hot"));
}

void EditorScene::sync()
{
    QHash<QString, PartItem *> previous = std::exchange(m_parts, {});
    for (const QString &id : m_project.partIds()) {
        const PlacedPart *part = m_project.part(id);
        const PartType *type = m_project.catalog().part(part->type);
        PartItem *item = previous.take(id);
        if (!item) {
            item = new PartItem(partPicturePath(type->picture), id);
            addItem(item);
        }
        item->setPos(m_project.partRect(id).topLeft());
        item->setFlipped(part->flipped);
        item->setDesignation(m_project.designation(id), type->mount == Mount::Line);
        m_parts.insert(id, item);
    }
    qDeleteAll(previous);
    m_board->setEmptyLines(m_project.lineParts(Line::Cold).isEmpty(),
                           m_project.lineParts(Line::Hot).isEmpty());
    if (!m_selectedId.isEmpty() && !m_parts.contains(m_selectedId)) {
        m_selectedId.clear();
        emit selectionChangedTo(m_selectedId);
    }
}
