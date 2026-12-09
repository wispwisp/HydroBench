// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/project.h"

#include "core/board.h"

#include <QLineF>

#include <algorithm>
#include <numeric>

using namespace Qt::StringLiterals;

namespace {

double axisOf(Line line)
{
    return line == Line::Cold ? Board::ColdAxis : Board::HotAxis;
}

Line lineOf(std::size_t i)
{
    return i == 0 ? Line::Cold : Line::Hot;
}

double manifoldLimit(Line line)
{
    return line == Line::Cold ? Board::ColdManifoldLimit : Board::HotManifoldLimit;
}

QList<PlacedPart> without(const QList<PlacedPart> &parts, QStringView movingId)
{
    QList<PlacedPart> kept = parts;
    if (!movingId.isEmpty())
        kept.removeIf([&](const PlacedPart &p) { return p.id == movingId; });
    return kept;
}

// A port of a part whose picture is rect; a flipped part is mirrored top to bottom.
QPointF portAt(const PartType &type, bool flipped, const QRectF &rect, QStringView port)
{
    const PortSpec *spec = type.port(port);
    if (!spec)
        return {};
    const double y = flipped ? rect.height() - spec->position.y() : spec->position.y();
    return rect.topLeft() + QPointF(spec->position.x(), y);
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
    double controllerHeight = 0, portDepth = 0;
    for (const PartType &type : m_catalog.parts) {
        if (type.mount == Mount::Board)
            controllerHeight = std::max(controllerHeight, type.size.height());
        if (type.mount == Mount::Manifold || type.mount == Mount::ManifoldEnd)
            portDepth = std::max(portDepth, type.port(u"in"_s)->position.y());
    }
    m_hotManifoldPortTop = Board::ControllerY + controllerHeight + Board::JointGap + portDepth;
}

const Catalog &Project::catalog() const
{
    return m_catalog;
}

const QList<PlacedPart> &Project::lineParts(Line line) const
{
    return m_lines[static_cast<std::size_t>(line)];
}

const QList<PlacedPart> &Project::manifold(Line line) const
{
    return m_manifolds[static_cast<std::size_t>(line)];
}

const PlacedPart *Project::manifoldEnd(Line line) const
{
    const PlacedPart &end = m_ends[static_cast<std::size_t>(line)];
    return end.id.isEmpty() ? nullptr : &end;
}

const PlacedPart *Project::sidePart(QStringView hostId) const
{
    for (const auto &side : m_sides)
        if (side.first == hostId)
            return &side.second;
    return nullptr;
}

const PlacedPart *Project::controller() const
{
    return m_controller ? &*m_controller : nullptr;
}

const QList<PlacedPart> &Project::sensors() const
{
    return m_sensors;
}

const PlacedPart *Project::part(QStringView id) const
{
    if (id.isEmpty()) // an unused cap slot has an empty id
        return nullptr;
    const auto isIt = [&](const PlacedPart &part) { return part.id == id; };
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        for (const Parts *list : { &m_lines[i], &m_manifolds[i] })
            if (const auto it = std::ranges::find_if(*list, isIt); it != list->end())
                return &*it;
        if (isIt(m_ends[i]))
            return &m_ends[i];
    }
    for (const auto &side : m_sides)
        if (isIt(side.second))
            return &side.second;
    if (m_controller && isIt(*m_controller))
        return &*m_controller;
    const auto sensor = std::ranges::find_if(m_sensors, isIt);
    return sensor != m_sensors.end() ? &*sensor : nullptr;
}

std::optional<Spot> Project::spot(QStringView id) const
{
    if (id.isEmpty())
        return std::nullopt;
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        const Line line = lineOf(i);
        for (int n = 0; n < m_lines[i].size(); ++n)
            if (m_lines[i][n].id == id)
                return Spot{ .line = line, .index = n };
        for (int n = 0; n < m_manifolds[i].size(); ++n)
            if (m_manifolds[i][n].id == id)
                return Spot{ .line = line, .index = n };
        if (m_ends[i].id == id)
            return Spot{ .line = line };
    }
    for (const auto &side : m_sides)
        if (side.second.id == id)
            return Spot{ .host = side.first };
    if (m_controller && m_controller->id == id)
        return Spot{};
    for (int n = 0; n < m_sensors.size(); ++n)
        if (m_sensors[n].id == id)
            return Spot{ .index = n, .x = m_sensorX[n] };
    return std::nullopt;
}

QList<PlacedPart> Project::lineWithout(Line line, QStringView movingId) const
{
    return without(lineParts(line), movingId);
}

// The top of parts[index], or of the slot after the last part when index == size.
double Project::lineTop(const Parts &parts, int index) const
{
    double top = Board::RiserBottom + Board::JointGap;
    for (int i = 0; i < index; ++i)
        top += m_catalog.part(parts[i].type)->size.height() + Board::JointGap;
    return top;
}

double Project::lineBottom(const Parts &parts) const
{
    if (parts.isEmpty())
        return Board::RiserBottom;
    return lineTop(parts, static_cast<int>(parts.size()) - 1)
            + m_catalog.part(parts.last().type)->size.height();
}

double Project::sectionLeft(Line line, const Parts &sections, int index) const
{
    double left = axisOf(line) + Board::JointGap;
    for (int i = 0; i < index; ++i)
        left += m_catalog.part(sections[i].type)->size.width() + Board::JointGap;
    return left;
}

QRectF Project::sideRect(const PartType &side, const PlacedPart &host, const QRectF &hostRect) const
{
    const PortSpec *in = side.port(u"in");
    const PartType *hostType = m_catalog.part(host.type);
    if (!in || !hostType || !hostType->port(u"side"))
        return {};
    const QPointF port
            = portAt(*hostType, host.flipped, hostRect, u"side") + QPointF(Board::JointGap, 0);
    return { port - in->position, side.size };
}

double Project::manifoldPortY(Line line, const Parts &parts) const
{
    const double y = lineBottom(parts) + Board::JointGap;
    return line == Line::Hot ? std::max(y, m_hotManifoldPortTop) : y;
}

double Project::lowestPoint(Line line, const Parts &parts, QStringView movingId) const
{
    const auto index = static_cast<std::size_t>(line);
    const double bottom = lineBottom(parts);
    double lowest = bottom;
    const auto lower = [&](const PlacedPart &part, double top) {
        lowest = std::max(lowest, top + m_catalog.part(part.type)->size.height());
    };
    // Manifold pictures hang by their "in" port one gap below the line.
    const auto hangingTop = [&](const PartType &type) {
        return manifoldPortY(line, parts) - type.port(u"in"_s)->position.y();
    };
    for (const PlacedPart &section : without(m_manifolds[index], movingId))
        lower(section, hangingTop(*m_catalog.part(section.type)));
    if (const PlacedPart *end = manifoldEnd(line); end && end->id != movingId)
        lower(*end, hangingTop(*m_catalog.part(end->type)));
    for (const auto &[host, side] : m_sides) {
        const auto at
                = std::ranges::find_if(parts, [&](const PlacedPart &p) { return p.id == host; });
        if (at == parts.end() || side.id == movingId)
            continue;
        const PartType &hostType = *m_catalog.part(at->type);
        const QRectF hostRect({ 0, lineTop(parts, static_cast<int>(at - parts.begin())) },
                              hostType.size);
        lowest = std::max(lowest, sideRect(*m_catalog.part(side.type), *at, hostRect).bottom());
    }
    return lowest;
}

Placement Project::placement(const QString &type, const Spot &spot, QStringView movingId) const
{
    const PartType *pt = m_catalog.part(type);
    if (!pt)
        return Placement::Invalid;
    const auto index = static_cast<std::size_t>(spot.line);
    switch (pt->mount) {
    case Mount::Line: {
        Parts parts = lineWithout(spot.line, movingId);
        if (spot.index < 0 || spot.index > parts.size())
            return Placement::Invalid;
        // The candidate stands in for the moving part, so a host keeps its side part.
        PlacedPart candidate;
        candidate.type = type;
        candidate.id = movingId.toString();
        if (const PlacedPart *moving = part(movingId))
            candidate.flipped = moving->flipped;
        parts.insert(spot.index, std::move(candidate));
        return lowestPoint(spot.line, parts, movingId) > Board::BottomLimit
                ? Placement::PastBoardBottom
                : Placement::Fits;
    }
    case Mount::Manifold: {
        const Parts sections = without(m_manifolds[index], movingId);
        if (spot.index < 0 || spot.index > sections.size())
            return Placement::Invalid;
        double right = sectionLeft(spot.line, sections, static_cast<int>(sections.size()))
                + pt->size.width();
        if (const PlacedPart *end = manifoldEnd(spot.line); end && end->id != movingId)
            right += Board::JointGap + m_catalog.part(end->type)->size.width();
        if (right > manifoldLimit(spot.line))
            return Placement::ManifoldTooWide;
        return rectIfPlaced(type, spot, movingId).bottom() > Board::BottomLimit
                ? Placement::PastBoardBottom
                : Placement::Fits;
    }
    case Mount::ManifoldEnd: {
        const Parts sections = without(m_manifolds[index], movingId);
        if (sections.isEmpty())
            return Placement::NoManifold;
        if (const PlacedPart *end = manifoldEnd(spot.line); end && end->id != movingId)
            return Placement::EndClosed;
        if (sectionLeft(spot.line, sections, static_cast<int>(sections.size())) + pt->size.width()
            > manifoldLimit(spot.line))
            return Placement::ManifoldTooWide;
        return rectIfPlaced(type, spot, movingId).bottom() > Board::BottomLimit
                ? Placement::PastBoardBottom
                : Placement::Fits;
    }
    case Mount::Side: {
        const PlacedPart *host = part(spot.host);
        if (!host || !m_catalog.part(host->type)->port(u"side"))
            return Placement::NoSidePort;
        if (rectIfPlaced(type, spot, movingId).bottom() > Board::BottomLimit)
            return Placement::PastBoardBottom;
        const PlacedPart *held = sidePart(spot.host);
        return held && held->id != movingId ? Placement::PortTaken : Placement::Fits;
    }
    case Mount::Board:
        return m_controller && m_controller->id != movingId ? Placement::SecondController
                                                            : Placement::Fits;
    case Mount::Floor: {
        if (spot.x < Board::FloorLeft || spot.x + pt->size.width() > Board::FloorRight)
            return Placement::OffFloor;
        for (int i = 0; i < m_sensors.size(); ++i)
            if (m_sensors[i].id != movingId
                && spot.x < m_sensorX[i] + m_catalog.part(m_sensors[i].type)->size.width()
                && m_sensorX[i] < spot.x + pt->size.width())
                return Placement::OnSensor;
        return Placement::Fits;
    }
    }
    return Placement::Invalid;
}

void Project::insert(PlacedPart part, const Spot &spot)
{
    const auto index = static_cast<std::size_t>(spot.line);
    switch (m_catalog.part(part.type)->mount) {
    case Mount::Line:
        m_lines[index].insert(spot.index, std::move(part));
        break;
    case Mount::Manifold:
        m_manifolds[index].insert(spot.index, std::move(part));
        break;
    case Mount::ManifoldEnd:
        m_ends[index] = std::move(part);
        break;
    case Mount::Side:
        m_sides.append({ spot.host, std::move(part) });
        break;
    case Mount::Board:
        m_controller = std::move(part);
        break;
    case Mount::Floor:
        m_sensors.append(std::move(part));
        m_sensorX.append(spot.x);
        break;
    }
}

void Project::take(QStringView id, const Spot &from)
{
    const auto index = static_cast<std::size_t>(from.line);
    switch (m_catalog.part(part(id)->type)->mount) {
    case Mount::Line:
        m_lines[index].removeAt(from.index);
        break;
    case Mount::Manifold:
        m_manifolds[index].removeAt(from.index);
        break;
    case Mount::ManifoldEnd:
        m_ends[index] = {};
        break;
    case Mount::Side:
        m_sides.removeIf([&](const auto &side) { return side.second.id == id; });
        break;
    case Mount::Board:
        m_controller.reset();
        break;
    case Mount::Floor:
        m_sensorX.removeAt(from.index);
        m_sensors.removeAt(from.index);
        break;
    }
}

void Project::dropOrphanedEnds()
{
    for (std::size_t i = 0; i < m_lines.size(); ++i)
        if (m_manifolds[i].isEmpty())
            m_ends[i] = {};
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
    insert(std::move(part), spot);
    emit changed();
    return id;
}

bool Project::removePart(QStringView id)
{
    const auto at = spot(id);
    if (!at)
        return false;
    take(id, *at);
    m_sides.removeIf([&](const auto &side) { return side.first == id; });
    dropOrphanedEnds();
    emit changed();
    return true;
}

bool Project::movePart(QStringView id, const Spot &to)
{
    const auto from = spot(id);
    if (!from || placement(part(id)->type, to, id) != Placement::Fits)
        return false;
    // A sensor keeps its place in the order.
    if (m_catalog.part(part(id)->type)->mount == Mount::Floor) {
        m_sensorX[from->index] = to.x;
    } else {
        PlacedPart moved = *part(id);
        take(id, *from);
        insert(std::move(moved), to);
        dropOrphanedEnds();
    }
    emit changed();
    return true;
}

QRectF Project::rectIfPlaced(const QString &type, const Spot &spot, QStringView movingId) const
{
    const PartType *pt = m_catalog.part(type);
    if (!pt)
        return {};
    const auto index = static_cast<std::size_t>(spot.line);
    const PortSpec *in = pt->port(u"in");
    switch (pt->mount) {
    case Mount::Line: {
        const Parts parts = lineWithout(spot.line, movingId);
        if (!in || spot.index < 0 || spot.index > parts.size())
            return {};
        // A slot's top is the same whether or not a part already sits there.
        const double top = lineTop(parts, spot.index);
        return { QPointF(axisOf(spot.line) - in->position.x(), top), pt->size };
    }
    case Mount::Manifold:
    case Mount::ManifoldEnd: {
        const Parts sections = without(m_manifolds[index], movingId);
        const bool isEnd = pt->mount == Mount::ManifoldEnd;
        // A cap takes the slot after the last section.
        const int slot = isEnd ? static_cast<int>(sections.size()) : spot.index;
        if (!in || slot < 0 || slot > sections.size() || (isEnd && sections.isEmpty()))
            return {};
        const QPointF port(sectionLeft(spot.line, sections, slot),
                           manifoldPortY(spot.line, lineParts(spot.line)));
        return { port - in->position, pt->size };
    }
    case Mount::Side: {
        const PlacedPart *host = part(spot.host);
        return host ? sideRect(*pt, *host, partRect(host->id)) : QRectF();
    }
    case Mount::Board:
        return { QPointF(Board::ControllerX, Board::ControllerY), pt->size };
    case Mount::Floor:
        return { QPointF(spot.x, Board::FloorY - pt->size.height()), pt->size };
    }
    return {};
}

QRectF Project::partRect(QStringView id) const
{
    const auto at = spot(id);
    return at ? rectIfPlaced(part(id)->type, *at, id) : QRectF();
}

bool Project::canUpdate(const PlacedPart &update) const
{
    const PlacedPart *current = part(update.id);
    if (!current)
        return false;
    const PartType *type = m_catalog.part(current->type);
    if (update.flipped && !type->directional)
        return false;
    if (type->setPoint) {
        const bool inRange = update.setPoint >= MinSetPoint && update.setPoint <= MaxSetPoint;
        if (!inRange) // false for NaN too
            return false;
    } else if (update.setPoint != 0) {
        return false;
    }
    // A flip mirrors the host's side port, which can carry its side part past the bottom.
    const std::optional<Spot> at = spot(update.id);
    if (update.flipped != current->flipped && type->port(u"side") && at) {
        Parts parts = lineParts(at->line);
        parts[at->index].flipped = update.flipped;
        if (lowestPoint(at->line, parts, {}) > Board::BottomLimit)
            return false;
    }
    return true;
}

bool Project::updatePart(const PlacedPart &update)
{
    if (!canUpdate(update))
        return false;
    const PlacedPart *current = part(update.id);
    if (update.flipped == current->flipped && update.setPoint == current->setPoint)
        return true;
    auto *stored = const_cast<PlacedPart *>(current); // part() only finds what we own
    stored->flipped = update.flipped;
    stored->setPoint = update.setPoint;
    emit changed();
    return true;
}

QHash<QString, QRectF> Project::layoutIfAdded(const QString &type, const Spot &spot) const
{
    const PartType *partType = m_catalog.part(type);
    if (!partType)
        return {};
    Project scratch(m_catalog);
    scratch.copyStateFrom(*this);
    const QString id = scratch.addPart(partFromType(*partType), spot);
    if (id.isEmpty())
        return {};
    QHash<QString, QRectF> rects = scratch.layout();
    rects.insert(QString(), rects.take(id));
    return rects;
}

QHash<QString, QRectF> Project::layoutIfMoved(QStringView id, const Spot &to) const
{
    Project scratch(m_catalog);
    scratch.copyStateFrom(*this);
    return scratch.movePart(id, to) ? scratch.layout() : QHash<QString, QRectF>();
}

void Project::copyStateFrom(const Project &other)
{
    m_lines = other.m_lines;
    m_manifolds = other.m_manifolds;
    m_ends = other.m_ends;
    m_sides = other.m_sides;
    m_controller = other.m_controller;
    m_sensors = other.m_sensors;
    m_sensorX = other.m_sensorX;
    m_nextId = other.m_nextId;
}

QHash<QString, QRectF> Project::layout() const
{
    QHash<QString, QRectF> rects;
    for (const QString &id : partIds())
        rects.insert(id, partRect(id));
    return rects;
}

QStringList Project::partIds() const
{
    QStringList ids;
    for (const Line line : { Line::Cold, Line::Hot }) {
        for (const PlacedPart &part : lineParts(line)) {
            ids << part.id;
            if (const PlacedPart *side = sidePart(part.id))
                ids << side->id;
        }
        for (const PlacedPart &section : manifold(line))
            ids << section.id;
        if (const PlacedPart *end = manifoldEnd(line))
            ids << end->id;
    }
    if (m_controller)
        ids << m_controller->id;
    QList<int> order(m_sensors.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::stable_sort(order, {}, [&](int n) { return m_sensorX[n]; });
    for (const int n : order)
        ids << m_sensors[n].id;
    return ids;
}

QString Project::designation(QStringView id) const
{
    const PlacedPart *placed = part(id);
    if (!placed)
        return {};
    const auto prefixOf
            = [&](QStringView other) { return m_catalog.part(part(other)->type)->designation; };
    const QString prefix = prefixOf(id);
    int number = 0;
    for (const QString &other : partIds()) {
        if (prefixOf(other) == prefix)
            ++number;
        if (other == id)
            break;
    }
    return prefix + QString::number(number);
}

QPointF Project::portPosition(QStringView id, QStringView port) const
{
    const PlacedPart *placed = part(id);
    if (!placed)
        return {};
    return portAt(*m_catalog.part(placed->type), placed->flipped, partRect(id), port);
}

QStringList Project::sideHostsNear(QPointF point, QStringView movingId) const
{
    QList<std::pair<double, QString>> near;
    for (const Parts &line : m_lines) {
        for (const PlacedPart &host : line) {
            if (!m_catalog.part(host.type)->port(u"side"))
                continue;
            const PlacedPart *held = sidePart(host.id);
            const double distance = QLineF(portPosition(host.id, u"side"), point).length();
            if ((!held || held->id == movingId) && distance <= Board::SideHostReach)
                near.append({ distance, host.id });
        }
    }
    std::ranges::sort(near);
    QStringList hosts;
    for (const auto &entry : near)
        hosts << entry.second;
    return hosts;
}
