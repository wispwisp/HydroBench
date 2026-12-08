// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editorscene.h"

#include "app/editor.h"
#include "app/palettewidget.h"
#include "app/sceneitems.h"
#include "app/svgpixmap.h"
#include "core/board.h"

#include <QGraphicsSceneDragDropEvent>
#include <QLineF>
#include <QMimeData>

#include <algorithm>
#include <utility>

namespace {
constexpr qreal kSceneMargin = 1000; // room to pan around the board
constexpr qreal kPreviewOpacity = 0.6;

Line lineAt(double x)
{
    return x < Board::ColdManifoldLimit ? Line::Cold : Line::Hot;
}

// The part type a palette drag carries, or nullptr.
const PartType *draggedPart(const Catalog &catalog, const QMimeData *data)
{
    const QString format = QString::fromLatin1(PaletteWidget::PartMimeType);
    if (!data || !data->hasFormat(format))
        return nullptr;
    return catalog.part(QString::fromUtf8(data->data(format)));
}

// The host of the nearest taken side port within reach, so that the model can say the port is
// taken; "" if none.
QString takenSideHostNear(const Project &project, QPointF point)
{
    QString nearest;
    double reach = Board::SideHostReach;
    for (const Line line : { Line::Cold, Line::Hot }) {
        for (const PlacedPart &host : project.lineParts(line)) {
            if (!project.sidePart(host.id))
                continue;
            const double distance = QLineF(project.portPosition(host.id, u"side"), point).length();
            if (distance <= reach) {
                reach = distance;
                nearest = host.id;
            }
        }
    }
    return nearest;
}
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

std::optional<Spot> EditorScene::spotAt(const QString &type, QPointF centre, QStringView movingId,
                                        Placement *whyNot) const
{
    const auto noSpot = [whyNot](Placement reason) -> std::optional<Spot> {
        if (whyNot)
            *whyNot = reason;
        return std::nullopt;
    };
    const PartType *part = m_project.catalog().part(type);
    if (!part)
        return noSpot(Placement::Invalid);
    const bool onBoard = QRectF(0, 0, Board::Width, Board::Height).contains(centre);
    const Line line = lineAt(centre.x());
    switch (part->mount) {
    case Mount::Line:
    case Mount::Manifold: {
        if (!onBoard)
            return noSpot(Placement::Outside);
        // The parts above the point, or the sections left of it, come before the new one.
        const bool isLine = part->mount == Mount::Line;
        int index = 0;
        for (const PlacedPart &other :
             isLine ? m_project.lineParts(line) : m_project.manifold(line)) {
            const QPointF middle = m_project.partRect(other.id).center();
            if (other.id != movingId
                && (isLine ? middle.y() < centre.y() : middle.x() < centre.x()))
                ++index;
        }
        return Spot{ .line = line, .index = index };
    }
    case Mount::ManifoldEnd:
        if (!onBoard)
            return noSpot(Placement::Outside);
        return Spot{ .line = line };
    case Mount::Side: {
        const QStringList hosts = m_project.sideHostsNear(centre, movingId);
        if (!hosts.isEmpty())
            return Spot{ .host = hosts.first() };
        if (const QString taken = takenSideHostNear(m_project, centre); !taken.isEmpty())
            return Spot{ .host = taken };
        return noSpot(onBoard ? Placement::NoSidePort : Placement::Outside);
    }
    case Mount::Board:
        if (!onBoard)
            return noSpot(Placement::Outside);
        return Spot{};
    case Mount::Floor: {
        const QRectF band(Board::FloorLeft, Board::FloorBandTop,
                          Board::FloorRight - Board::FloorLeft,
                          Board::FloorBandBottom - Board::FloorBandTop);
        if (!band.contains(centre))
            return noSpot(Placement::OffFloor);
        const double width = part->size.width();
        return Spot{ .x = std::clamp(centre.x() - width / 2, Board::FloorLeft,
                                     Board::FloorRight - width) };
    }
    }
    return noSpot(Placement::Invalid);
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

void EditorScene::dragEnterEvent(QGraphicsSceneDragDropEvent *event)
{
    removePreview();
    dragMoveEvent(event);
}

// Every part drag is accepted, even where the part can't go, so that the drop arrives and can say
// why.
void EditorScene::dragMoveEvent(QGraphicsSceneDragDropEvent *event)
{
    const PartType *type = draggedPart(m_project.catalog(), event->mimeData());
    if (!type) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    if (!m_preview) {
        m_preview = new PartItem(partPicturePath(type->picture), QString());
        m_preview->setOpacity(kPreviewOpacity);
        m_preview->setZValue(PartItem::LiftedZ);
        addItem(m_preview);
    }
    const std::optional<Spot> spot = spotAt(type->id, event->scenePos());
    // Some spots have no rect, such as a cap's on a line without a manifold.
    const QRectF rect = spot ? m_project.rectIfPlaced(type->id, *spot) : QRectF();
    m_preview->setVisible(!rect.isNull());
    if (!spot || rect.isNull())
        return;
    m_preview->setPos(rect.topLeft());
    m_preview->setRefused(m_project.placement(type->id, *spot) != Placement::Fits);
}

void EditorScene::dragLeaveEvent(QGraphicsSceneDragDropEvent *)
{
    removePreview();
}

void EditorScene::dropEvent(QGraphicsSceneDragDropEvent *event)
{
    removePreview();
    const PartType *type = draggedPart(m_project.catalog(), event->mimeData());
    if (!type) {
        event->ignore();
        return;
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
    Placement whyNot = Placement::Invalid;
    if (const std::optional<Spot> spot = spotAt(type->id, event->scenePos(), {}, &whyNot))
        m_editor.place(type->id, *spot);
    else
        m_editor.refuse(whyNot);
}

void EditorScene::removePreview()
{
    delete std::exchange(m_preview, nullptr);
}
