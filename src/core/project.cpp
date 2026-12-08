// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/project.h"

#include "core/board.h"

using namespace Qt::StringLiterals;

namespace {

double axisOf(Line line)
{
    return line == Line::Cold ? Board::ColdAxis : Board::HotAxis;
}

} // namespace

PlacedPart partFromType(const PartType &type)
{
    PlacedPart part;
    part.type = type.id;
    part.setPoint = type.setPoint.value_or(0);
    return part;
}

Project::Project(const Catalog &catalog, QObject *parent)
    : QObject(parent)
    , m_catalog(catalog)
{
}

const Catalog &Project::catalog() const
{
    return m_catalog;
}

const QList<PlacedPart> &Project::lineParts(Line line) const
{
    return m_lines[static_cast<std::size_t>(line)];
}

const PlacedPart *Project::part(QStringView id) const
{
    for (const Parts &line : m_lines)
        for (const PlacedPart &part : line)
            if (part.id == id)
                return &part;
    return nullptr;
}

std::optional<Spot> Project::spot(QStringView id) const
{
    for (Line line : { Line::Cold, Line::Hot }) {
        const Parts &parts = lineParts(line);
        for (int i = 0; i < parts.size(); ++i)
            if (parts[i].id == id)
                return Spot{ .line = line, .index = i };
    }
    return std::nullopt;
}

QList<PlacedPart> Project::lineWithout(Line line, QStringView movingId) const
{
    Parts parts = lineParts(line);
    if (!movingId.isEmpty())
        parts.removeIf([&](const PlacedPart &p) { return p.id == movingId; });
    return parts;
}

// The top of parts[index], or of the slot after the last part when index == size.
double Project::lineTop(const Parts &parts, int index) const
{
    double top = Board::RiserBottom + Board::JointGap;
    for (int i = 0; i < index; ++i)
        top += m_catalog.part(parts[i].type)->size.height() + Board::JointGap;
    return top;
}

Placement Project::placement(const QString &type, const Spot &spot, QStringView movingId) const
{
    const PartType *pt = m_catalog.part(type);
    if (!pt || pt->mount != Mount::Line)
        return Placement::Invalid;
    const Parts parts = lineWithout(spot.line, movingId);
    if (spot.index < 0 || spot.index > parts.size())
        return Placement::Invalid;
    double bottom = Board::RiserBottom;
    if (!parts.isEmpty())
        bottom = lineTop(parts, static_cast<int>(parts.size()) - 1)
                + m_catalog.part(parts.last().type)->size.height();
    if (bottom + Board::JointGap + pt->size.height() > Board::BottomLimit)
        return Placement::PastBoardBottom;
    return Placement::Fits;
}

QString Project::addPart(PlacedPart part, const Spot &spot)
{
    if (placement(part.type, spot) != Placement::Fits)
        return {};
    if (part.id.isEmpty()) {
        part.id = u"p%1"_s.arg(m_nextId++);
    } else {
        if (this->part(part.id))
            return {};
        bool ok = false;
        const int n = QStringView(part.id).mid(1).toInt(&ok);
        if (ok)
            m_nextId = std::max(m_nextId, n + 1);
    }
    const QString id = part.id;
    m_lines[static_cast<std::size_t>(spot.line)].insert(spot.index, std::move(part));
    emit changed();
    return id;
}

bool Project::removePart(QStringView id)
{
    const auto at = spot(id);
    if (!at)
        return false;
    m_lines[static_cast<std::size_t>(at->line)].removeAt(at->index);
    emit changed();
    return true;
}

bool Project::movePart(QStringView id, const Spot &to)
{
    const auto from = spot(id);
    if (!from || placement(part(id)->type, to, id) != Placement::Fits)
        return false;
    PlacedPart moved = lineParts(from->line)[from->index];
    m_lines[static_cast<std::size_t>(from->line)].removeAt(from->index);
    m_lines[static_cast<std::size_t>(to.line)].insert(to.index, std::move(moved));
    emit changed();
    return true;
}

QRectF Project::rectIfPlaced(const QString &type, const Spot &spot, QStringView movingId) const
{
    const PartType *pt = m_catalog.part(type);
    const PortSpec *in = pt ? pt->port(u"in") : nullptr;
    if (!in || pt->mount != Mount::Line)
        return {};
    const Parts parts = lineWithout(spot.line, movingId);
    if (spot.index < 0 || spot.index > parts.size())
        return {};
    // A slot's top is the same whether or not a part already sits there.
    const double top = lineTop(parts, spot.index);
    return { QPointF(axisOf(spot.line) - in->position.x(), top), pt->size };
}

QRectF Project::partRect(QStringView id) const
{
    const auto at = spot(id);
    return at ? rectIfPlaced(part(id)->type, *at, id) : QRectF();
}

QPointF Project::portPosition(QStringView id, QStringView port) const
{
    const PlacedPart *placed = part(id);
    const PortSpec *spec = placed ? m_catalog.part(placed->type)->port(port) : nullptr;
    if (!spec)
        return {};
    const QRectF rect = partRect(id);
    const double y = placed->flipped ? rect.height() - spec->position.y() : spec->position.y();
    return rect.topLeft() + QPointF(spec->position.x(), y);
}
