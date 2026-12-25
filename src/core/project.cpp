// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/project.h"

#include "core/board.h"
#include "core/hydraulics.h"
#include "core/piperouter.h"

#include <QLineF>
#include <QSet>

#include <algorithm>
#include <array>
#include <numeric>
#include <utility>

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
        for (const PlacedFixture &f : m_fixtures)
            if (spot.x < f.x + m_catalog.fixture(f.type)->size.width()
                && f.x < spot.x + pt->size.width())
                return Placement::FloorTaken;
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
        if (m_nextId > MaxIdNumber)
            return {};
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
    dropEndedChoices();
    notifyChanged();
    return id;
}

bool Project::removePart(QStringView id)
{
    const auto at = spot(id);
    if (!at)
        return false;
    take(id, *at);
    m_pipes.removeIf([&](const Pipe &p) { return p.outlet.id == id; });
    m_sides.removeIf([&](const auto &side) { return side.first == id; });
    dropOrphanedEnds();
    dropEndedChoices();
    notifyChanged();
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
        dropEndedChoices();
    }
    notifyChanged();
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
    unshare();
    auto *stored = const_cast<PlacedPart *>(part(update.id)); // part() only finds what we own
    stored->flipped = update.flipped;
    stored->setPoint = update.setPoint;
    notifyChanged();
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
    m_fixtures = other.m_fixtures;
    m_nextFixtureId = other.m_nextFixtureId;
    m_pipes = other.m_pipes;
    m_nextPipeId = other.m_nextPipeId;
    m_jointChoices = other.m_jointChoices;
    m_unitValues = other.m_unitValues;
}

void Project::unshare()
{
    for (Parts *parts : { &m_lines[0], &m_lines[1], &m_manifolds[0], &m_manifolds[1], &m_sensors })
        parts->detach();
    m_sides.detach();
    m_fixtures.detach();
    m_pipes.detach();
}

void Project::replace(const Project &other)
{
    copyStateFrom(other);
    emit replaced();
    notifyChanged();
}

QHash<QString, QRectF> Project::layout() const
{
    QHash<QString, QRectF> rects;
    for (const QString &id : partIds())
        rects.insert(id, partRect(id));
    for (const PlacedFixture &f : m_fixtures)
        rects.insert(f.id, fixtureRect(f.id));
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
    if (const PlacedFixture *placedFixture = fixture(id)) {
        const FixtureType &type = *m_catalog.fixture(placedFixture->type);
        const auto spec = std::ranges::find_if(type.ports,
                                               [&](const PortSpec &p) { return p.name == port; });
        return spec != type.ports.end() ? fixtureRect(id).topLeft() + spec->position : QPointF();
    }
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

// Joints are worked out on demand from the parts around them; only the user's choices are stored.

namespace {

// Where a joint sits: its two sides and the ports facing each other; a riser's port is "".
struct JointPlace
{
    JointKind kind;
    Line line;
    QString a, aPort, b, bPort;
    [[nodiscard]] QString key() const { return a + u'|' + b; }
};

QString topPort(const PlacedPart &part)
{
    return part.flipped ? u"out"_s : u"in"_s;
}

QString bottomPort(const PlacedPart &part)
{
    return part.flipped ? u"in"_s : u"out"_s;
}

// Every joint's place, in board order; no fitting search, so it is cheap.
QList<JointPlace> jointPlaces(const Project &project)
{
    QList<JointPlace> places;
    for (const Line line : { Line::Cold, Line::Hot }) {
        // What the next part screws onto: the riser, then each part's bottom port.
        QString above = riserId(line), abovePort;
        JointKind kind = JointKind::Riser;
        for (const PlacedPart &part : project.lineParts(line)) {
            places.append({ kind, line, above, abovePort, part.id, topPort(part) });
            if (const PlacedPart *side = project.sidePart(part.id))
                places.append({ JointKind::Side, line, part.id, u"side"_s, side->id, u"in"_s });
            above = part.id;
            abovePort = bottomPort(part);
            kind = JointKind::Line;
        }
        const QList<PlacedPart> &sections = project.manifold(line);
        if (sections.isEmpty())
            continue;
        places.append({ JointKind::Drop, line, above, abovePort, sections.first().id, u"in"_s });
        for (qsizetype i = 1; i < sections.size(); ++i)
            places.append({ JointKind::Section, line, sections[i - 1].id, u"out"_s, sections[i].id,
                            u"in"_s });
        if (const PlacedPart *end = project.manifoldEnd(line))
            places.append({ JointKind::End, line, sections.last().id, u"out"_s, end->id, u"in"_s });
    }
    return places;
}

std::optional<JointPlace> jointPlace(const Project &project, QStringView key)
{
    for (const JointPlace &place : jointPlaces(project))
        if (place.key() == key)
            return place;
    return std::nullopt;
}

JointSide jointSide(const Project &project, const QString &id, const QString &port)
{
    if (port.isEmpty())
        return { .end = riserEnd() };
    const PartType &type = *project.catalog().part(project.part(id)->type);
    const PortSpec *spec = type.port(port);
    const EndSpec end = spec ? spec->end : EndSpec{};
    const bool takesNutConnector // the meter's kit goes on a line part's ¾″ male end
            = type.mount == Mount::Line && end.thread == u"3/4"_s && end.gender == Gender::Male;
    return { end, takesNutConnector };
}

QPointF jointEnd(const Project &project, Line line, const QString &id, const QString &port)
{
    return port.isEmpty() ? QPointF(axisOf(line), Board::RiserBottom)
                          : project.portPosition(id, port);
}

double weakestRating(const Catalog &catalog, const QList<LinkedFitting> &fittings) // 0: no fittings
{
    double weakest = 0;
    for (const LinkedFitting &linked : fittings) {
        const double rated = std::ranges::find(catalog.fittings, linked.fitting, &FittingType::id)
                                     ->ratedPressure;
        weakest = weakest == 0 ? rated : std::min(weakest, rated);
    }
    return weakest;
}

// The joint at the place, made the chosen way with its rating if that way is offered and the
// sealings, when given, are one per seal; otherwise plain with the default sealings and rating.
Joint makeJoint(const Project &project, const JointPlace &place, const JointChoice &choice)
{
    const Catalog &catalog = project.catalog();
    const JointSide a = jointSide(project, place.a, place.aPort);
    const JointSide b = jointSide(project, place.b, place.bPort);
    Joint joint;
    joint.key = place.key();
    joint.kind = place.kind;
    joint.line = place.line;
    joint.a = place.a;
    joint.b = place.b;
    joint.aPort = place.aPort;
    joint.bPort = place.bPort;
    joint.endA = a.end;
    joint.endB = b.end;
    joint.from = jointEnd(project, place.line, place.a, place.aPort);
    joint.to = jointEnd(project, place.line, place.b, place.bPort);

    const bool elbow = place.kind == JointKind::Drop;
    std::array<std::optional<QList<LinkedFitting>>, 3> chains; // by FittingWay
    for (const FittingWay way : { FittingWay::Plain, FittingWay::Union, FittingWay::Extension }) {
        std::optional<QList<LinkedFitting>> &chain = chains[static_cast<std::size_t>(way)];
        chain = findFittings(catalog, a, b, way, elbow);
        if (chain)
            joint.ways << way;
    }
    joint.fits = chains[0].has_value();
    if (!joint.fits)
        return joint;

    const std::optional<QList<LinkedFitting>> &chosen
            = chains[static_cast<std::size_t>(choice.way)];
    QList<Seal> seals = chosen ? sealsOf(catalog, a, b, *chosen) : QList<Seal>();
    if (chosen && (choice.sealings.isEmpty() || choice.sealings.size() == seals.size())) {
        joint.way = choice.way;
        joint.fittings = *chosen;
        for (qsizetype i = 0; i < choice.sealings.size(); ++i)
            seals[i].sealing = choice.sealings[i];
        joint.seals = seals;
        joint.ratedPressure = choice.values.value(EngineeringValue::RatedPressure,
                                                  weakestRating(catalog, joint.fittings));
    } else {
        joint.fittings = chains[0].value_or(QList<LinkedFitting>());
        joint.seals = sealsOf(catalog, a, b, joint.fittings);
        joint.ratedPressure = weakestRating(catalog, joint.fittings);
    }
    joint.comesApart = comesApart(catalog, a, b, joint.fittings);
    joint.fittingComesApart = fittingsComeApart(catalog, joint.fittings);
    return joint;
}

using Defaults = QMap<EngineeringValue, double>; // every value an object has

Defaults jointDefaults(const Catalog &catalog, const QList<LinkedFitting> &fittings)
{
    if (fittings.isEmpty())
        return {};
    return { { EngineeringValue::RatedPressure, weakestRating(catalog, fittings) } };
}

Defaults partDefaults(const PartType &type)
{
    Defaults defaults;
    if (type.ratedPressure)
        defaults[EngineeringValue::RatedPressure] = *type.ratedPressure;
    if (type.loss > 0)
        defaults[EngineeringValue::Loss] = type.loss;
    if (type.outletLoss > 0)
        defaults[EngineeringValue::OutletLoss] = type.outletLoss;
    if (type.mesh != Mesh::None)
        defaults[EngineeringValue::ClogLitres] = MeshStepLitres;
    if (type.fouls)
        defaults[EngineeringValue::FoulLitres] = FoulingLitres;
    if (type.softensKnock)
        defaults[EngineeringValue::KnockShare] = 100 * ArrestorShare;
    if (type.driveTime > 0)
        defaults[EngineeringValue::DriveTime] = type.driveTime;
    return defaults;
}

Defaults fixtureDefaults(const FixtureType &type)
{
    Defaults defaults{ { EngineeringValue::Flow, type.flow },
                       { EngineeringValue::MinPressure, type.minPressure } };
    if (type.fastClosing)
        defaults[EngineeringValue::ClosingTime] = 0;
    return defaults;
}

Defaults pipeDefaults(const PipeType &system)
{
    return { { EngineeringValue::RatedPressure, system.ratedPressure },
             { EngineeringValue::InnerDiameter, system.outerDiameter - 2 * system.wall },
             { EngineeringValue::Friction, PipeFriction } };
}

std::optional<Defaults> defaultsOf(const Project &project, const QString &object) // none: unknown
{
    const Catalog &catalog = project.catalog();
    if (object == riserId(Line::Cold))
        return Defaults{ { EngineeringValue::DayPressure, RiserPressure },
                         { EngineeringValue::NightPressure, NightRiserPressure },
                         { EngineeringValue::DropPressure, DroppedRiserPressure } };
    if (object == riserId(Line::Hot))
        return Defaults{ { EngineeringValue::DayPressure, RiserPressure },
                         { EngineeringValue::NightPressure, NightRiserPressure } };
    if (object == pressureTestId())
        return Defaults{ { EngineeringValue::TestPressure, TestPressure },
                         { EngineeringValue::WorkingPressure, WorkingPressure },
                         { EngineeringValue::HoldMinutes, HoldSeconds / 60 } };
    if (const PlacedPart *part = project.part(object))
        return partDefaults(*catalog.part(part->type));
    if (const PlacedFixture *fixture = project.fixture(object))
        return fixtureDefaults(*catalog.fixture(fixture->type));
    if (const Pipe *pipe = project.pipe(object))
        return pipeDefaults(*std::ranges::find(catalog.pipes, pipe->system, &PipeType::id));
    if (const std::optional<Joint> joint = project.joint(object))
        return jointDefaults(catalog, joint->fittings);
    return std::nullopt;
}

// The values without those equal to their default; none if one has no default or is out of range.
std::optional<EngineeringValues> checked(const EngineeringValues &values, const Defaults &defaults)
{
    EngineeringValues own;
    for (const auto &[value, number] : values.asKeyValueRange()) {
        const ValueSpec &spec = valueSpec(value);
        const bool inRange = number >= spec.min && number <= spec.max; // false for NaN
        if (!defaults.contains(value) || !inRange)
            return std::nullopt;
        if (number != defaults[value])
            own[value] = number;
    }
    return own;
}

} // namespace

QStringList fixturesLeftToRight(const Project &project)
{
    QList<PlacedFixture> fixtures = project.fixtures();
    std::ranges::sort(fixtures, {}, &PlacedFixture::x);
    QStringList ids;
    for (const PlacedFixture &fixture : std::as_const(fixtures))
        ids << fixture.id;
    return ids;
}

QString riserId(Line line)
{
    return line == Line::Cold ? u"cold-riser"_s : u"hot-riser"_s;
}

QString pressureTestId()
{
    return u"pressure-test"_s;
}

QList<Joint> Project::joints() const
{
    QList<Joint> all;
    for (const JointPlace &place : jointPlaces(*this))
        all << makeJoint(*this, place, m_jointChoices.value(place.key()));
    return all;
}

std::optional<Joint> Project::joint(QStringView key) const
{
    const std::optional<JointPlace> place = jointPlace(*this, key);
    if (!place)
        return std::nullopt;
    return makeJoint(*this, *place, m_jointChoices.value(place->key()));
}

bool Project::canComeOutForService(QStringView id) const
{
    bool onLine = false;
    bool hasBelow = false;
    for (const Joint &joint : joints()) {
        const bool above = joint.b == id
                && (joint.kind == JointKind::Riser || joint.kind == JointKind::Line);
        const bool below
                = joint.a == id && (joint.kind == JointKind::Line || joint.kind == JointKind::Drop);
        onLine = onLine || above;
        hasBelow = hasBelow || below;
        if ((above || below) && joint.comesApart)
            return true;
    }
    return onLine && !hasBelow;
}

const QHash<QString, JointChoice> &Project::jointChoices() const
{
    return m_jointChoices;
}

bool Project::setJointChoice(const QString &key, const JointChoice &choice)
{
    const std::optional<JointPlace> place = jointPlace(*this, key);
    if (!place)
        return false;
    // The way with its default sealings, to check the choice against.
    const Joint made = makeJoint(*this, *place, { choice.way, {} });
    if (!made.ways.contains(choice.way))
        return false;
    QStringList defaults;
    for (const Seal &seal : made.seals)
        defaults << seal.sealing;
    const QStringList sealings = choice.sealings.isEmpty() ? defaults : choice.sealings;
    const auto known = [this](const QString &id) {
        return std::ranges::find(m_catalog.sealings, id, &SealingType::id)
                != m_catalog.sealings.end();
    };
    const std::optional<EngineeringValues> values
            = checked(choice.values, jointDefaults(m_catalog, made.fittings));
    if (sealings.size() != defaults.size() || !std::ranges::all_of(sealings, known) || !values)
        return false;
    QHash<QString, JointChoice> choices = m_jointChoices;
    if (choice.way == FittingWay::Plain && sealings == defaults && values->isEmpty())
        choices.remove(key);
    else
        choices.insert(key, { choice.way, sealings, *values });
    restoreJointChoices(choices);
    return true;
}

void Project::restoreJointChoices(const QHash<QString, JointChoice> &choices)
{
    if (choices == m_jointChoices)
        return;
    m_jointChoices = choices;
    notifyChanged();
}

void Project::dropEndedChoices()
{
    if (m_jointChoices.isEmpty())
        return;
    QSet<QString> keys;
    for (const JointPlace &place : jointPlaces(*this))
        keys.insert(place.key());
    m_jointChoices.removeIf(
            [&](QHash<QString, JointChoice>::iterator it) { return !keys.contains(it.key()); });
}

QList<EngineeringValue> Project::valuesOf(const QString &object) const
{
    return defaultsOf(*this, object).value_or(Defaults{}).keys();
}

double Project::value(const QString &object, EngineeringValue value) const
{
    return ownValues(object).value(value, defaultValue(object, value));
}

double Project::defaultValue(const QString &object, EngineeringValue value) const
{
    return defaultsOf(*this, object).value_or(Defaults{}).value(value);
}

EngineeringValues Project::ownValues(const QString &object) const
{
    if (const PlacedPart *found = part(object))
        return found->values;
    if (const PlacedFixture *found = fixture(object))
        return found->values;
    if (const Pipe *found = pipe(object))
        return found->values;
    if (const std::optional<Joint> found = joint(object)) {
        // Not from the stored choice, which may be one that can't be used.
        if (found->ratedPressure != weakestRating(m_catalog, found->fittings))
            return { { EngineeringValue::RatedPressure, found->ratedPressure } };
        return {};
    }
    return m_unitValues.value(object);
}

namespace {
// The values to keep, or none if setOwnValues() would refuse them.
std::optional<EngineeringValues> acceptedValues(const Project &project, const QString &object,
                                                const EngineeringValues &values)
{
    const std::optional<Defaults> defaults = defaultsOf(project, object);
    std::optional<EngineeringValues> own = defaults ? checked(values, *defaults) : std::nullopt;
    if (own && object == pressureTestId()
        && own->value(EngineeringValue::WorkingPressure, WorkingPressure)
                > own->value(EngineeringValue::TestPressure, TestPressure))
        return std::nullopt;
    return own;
}
} // namespace

bool Project::canSetOwnValues(const QString &object, const EngineeringValues &values) const
{
    return acceptedValues(*this, object, values).has_value();
}

bool Project::setOwnValues(const QString &object, const EngineeringValues &values)
{
    const std::optional<EngineeringValues> own = acceptedValues(*this, object, values);
    if (!own)
        return false;
    if (*own == ownValues(object))
        return true;
    unshare();
    if (const PlacedPart *foundPart = part(object)) {
        const_cast<PlacedPart *>(foundPart)->values = *own;
    } else if (const PlacedFixture *foundFixture = fixture(object)) {
        const_cast<PlacedFixture *>(foundFixture)->values = *own;
    } else if (const Pipe *foundPipe = pipe(object)) {
        const_cast<Pipe *>(foundPipe)->values = *own;
    } else if (const std::optional<Joint> foundJoint = joint(object)) {
        JointChoice choice{ foundJoint->way, {}, *own };
        for (const Seal &seal : foundJoint->seals)
            choice.sealings << seal.sealing;
        return setJointChoice(object, choice);
    } else {
        m_unitValues[object] = *own;
    }
    notifyChanged();
    return true;
}

bool Project::setValue(const QString &object, EngineeringValue value, double x)
{
    EngineeringValues values = ownValues(object);
    values[value] = x;
    return setOwnValues(object, values);
}

const QList<PlacedFixture> &Project::fixtures() const
{
    return m_fixtures;
}

const PlacedFixture *Project::fixture(QStringView id) const
{
    const auto found
            = std::ranges::find_if(m_fixtures, [&](const PlacedFixture &f) { return f.id == id; });
    return found != m_fixtures.end() ? &*found : nullptr;
}

Placement Project::fixturePlacement(const QString &type, double x, QStringView movingId) const
{
    const FixtureType *ft = m_catalog.fixture(type);
    if (!ft)
        return Placement::Invalid;
    const double width = ft->size.width();
    if (x < Board::FloorLeft || x + width > Board::FloorRight)
        return Placement::OffFloor;
    for (const PlacedFixture &other : m_fixtures)
        if (other.id != movingId && x < other.x + m_catalog.fixture(other.type)->size.width()
            && other.x < x + width)
            return Placement::FloorTaken;
    for (int i = 0; i < m_sensors.size(); ++i)
        if (x < m_sensorX[i] + m_catalog.part(m_sensors[i].type)->size.width()
            && m_sensorX[i] < x + width)
            return Placement::FloorTaken;
    return Placement::Fits;
}

QString Project::addFixture(PlacedFixture fixture)
{
    if (fixturePlacement(fixture.type, fixture.x) != Placement::Fits)
        return {};
    if (fixture.id.isEmpty()) {
        if (m_nextFixtureId > MaxIdNumber)
            return {};
        fixture.id = u"f%1"_s.arg(m_nextFixtureId++);
    } else {
        if (this->fixture(fixture.id))
            return {};
        bool ok = false;
        const int n = QStringView(fixture.id).mid(1).toInt(&ok);
        if (ok)
            m_nextFixtureId = std::max(m_nextFixtureId, n + 1);
    }
    const QString id = fixture.id;
    m_fixtures.append(std::move(fixture));
    notifyChanged();
    return id;
}

bool Project::removeFixture(QStringView id)
{
    if (!m_fixtures.removeIf([&](const PlacedFixture &f) { return f.id == id; }))
        return false;
    m_pipes.removeIf([&](const Pipe &p) { return p.inlet.id == id; });
    notifyChanged();
    return true;
}

bool Project::moveFixture(QStringView id, double x)
{
    const PlacedFixture *found = fixture(id);
    if (!found || fixturePlacement(found->type, x, id) != Placement::Fits)
        return false;
    unshare();
    const_cast<PlacedFixture *>(fixture(id))->x = x; // fixture() only finds what we own
    notifyChanged();
    return true;
}

QRectF Project::fixtureRect(QStringView id) const
{
    const PlacedFixture *found = fixture(id);
    return found ? fixtureRectIfPlaced(found->type, found->x) : QRectF();
}

QRectF Project::fixtureRectIfPlaced(const QString &type, double x) const
{
    const FixtureType *ft = m_catalog.fixture(type);
    if (!ft)
        return {};
    return { QPointF(x, Board::FloorY - ft->size.height()), ft->size };
}

int Project::fixtureNumber(QStringView id) const
{
    const PlacedFixture *found = fixture(id);
    if (!found)
        return 0;
    int count = 0, before = 0;
    for (const PlacedFixture &other : m_fixtures) {
        if (other.type != found->type)
            continue;
        ++count;
        if (other.x <= found->x)
            ++before;
    }
    return count > 1 ? before : 0;
}

const QList<Pipe> &Project::pipes() const
{
    return m_pipes;
}

const Pipe *Project::pipe(QStringView id) const
{
    const auto found = std::ranges::find_if(m_pipes, [&](const Pipe &p) { return p.id == id; });
    return found != m_pipes.end() ? &*found : nullptr;
}

const Pipe *Project::pipeOn(const PortRef &port) const
{
    const auto found = std::ranges::find_if(
            m_pipes, [&](const Pipe &p) { return p.outlet == port || p.inlet == port; });
    return found != m_pipes.end() ? &*found : nullptr;
}

PipeCheck Project::pipeCheck(const Pipe &pipe) const
{
    const bool lengthOk
            = pipe.length >= MinPipeLength && pipe.length <= MaxPipeLength; // false for NaN
    if (!isOutlet(pipe.outlet) || !isInlet(pipe.inlet) || !lengthOk
        || std::ranges::none_of(m_catalog.pipes,
                                [&](const PipeType &t) { return t.id == pipe.system; }))
        return PipeCheck::Invalid;
    // A pipe with the id of a stored one is that pipe, which doesn't block its own ports.
    const auto taken = [&](const PortRef &port) {
        const Pipe *on = pipeOn(port);
        return on && on->id != pipe.id;
    };
    if (taken(pipe.outlet))
        return PipeCheck::OutletTaken;
    return taken(pipe.inlet) ? PipeCheck::InletTaken : PipeCheck::Fits;
}

QString Project::addPipe(Pipe pipe)
{
    if (pipeCheck(pipe) != PipeCheck::Fits)
        return {};
    if (pipe.id.isEmpty()) {
        if (m_nextPipeId > MaxIdNumber)
            return {};
        pipe.id = u"pipe%1"_s.arg(m_nextPipeId++);
    } else {
        if (this->pipe(pipe.id))
            return {};
        bool ok = false;
        const int n = QStringView(pipe.id).mid(4).toInt(&ok);
        if (ok)
            m_nextPipeId = std::max(m_nextPipeId, n + 1);
    }
    const QString id = pipe.id;
    m_pipes.append(std::move(pipe));
    notifyChanged();
    return id;
}

bool Project::removePipe(QStringView id)
{
    if (!m_pipes.removeIf([&](const Pipe &p) { return p.id == id; }))
        return false;
    notifyChanged();
    return true;
}

bool Project::updatePipe(const Pipe &update)
{
    const Pipe *found = pipe(update.id);
    if (!found || found->outlet != update.outlet || found->inlet != update.inlet
        || pipeCheck(update) != PipeCheck::Fits)
        return false;
    if (*found == update)
        return true;
    unshare();
    *const_cast<Pipe *>(pipe(update.id)) = update; // pipe() only finds what we own
    notifyChanged();
    return true;
}

QList<PortRef> Project::outlets() const
{
    QList<PortRef> result;
    for (const Parts &sections : m_manifolds)
        for (const PlacedPart &section : sections)
            for (const PortSpec &port : m_catalog.part(section.type)->ports)
                if (port.name.startsWith(u"outlet-"))
                    result.append({ section.id, port.name });
    return result;
}

QList<PortRef> Project::inlets() const
{
    QList<PortRef> result;
    for (const PlacedFixture &placed : m_fixtures)
        for (const PortSpec &port : m_catalog.fixture(placed.type)->ports)
            result.append({ placed.id, port.name });
    return result;
}

bool Project::isOutlet(const PortRef &port) const
{
    return outlets().contains(port);
}

bool Project::isInlet(const PortRef &port) const
{
    return inlets().contains(port);
}

std::optional<PortRef> Project::portNear(QPointF point, double reach) const
{
    std::optional<PortRef> nearest;
    double best = reach;
    for (const QList<PortRef> &ports : { outlets(), inlets() })
        for (const PortRef &port : ports) {
            const double distance = QLineF(portPosition(port.id, port.port), point).length();
            if (distance <= best) {
                best = distance;
                nearest = port;
            }
        }
    return nearest;
}

QHash<QString, QList<QPointF>> Project::pipeRoutes() const
{
    constexpr double JointWidth = 8; // as the scene draws a joint's piece
    QList<QRectF> obstacles;
    for (const QRectF &rect : layout())
        obstacles.append(rect);
    for (const Joint &joint : joints()) {
        QList<QPointF> turns = { joint.from };
        if (joint.kind == JointKind::Drop)
            turns.append(QPointF(joint.from.x(), joint.to.y()));
        turns.append(joint.to);
        for (qsizetype i = 1; i < turns.size(); ++i)
            if (turns[i] != turns[i - 1])
                obstacles.append(QRectF(turns[i - 1], turns[i])
                                         .normalized()
                                         .adjusted(-JointWidth / 2, -JointWidth / 2, JointWidth / 2,
                                                   JointWidth / 2));
    }

    // Ordered by outlet, so the order the pipes were drawn in never matters.
    QList<const Pipe *> ordered;
    for (const PortRef &outlet : outlets())
        if (const Pipe *found = pipeOn(outlet))
            ordered.append(found);
    QList<RouteRequest> requests;
    for (const Pipe *found : ordered)
        requests.append(
                RouteRequest{ { portPosition(found->outlet.id, found->outlet.port), Exit::Down },
                              { portPosition(found->inlet.id, found->inlet.port), Exit::Up } });

    QList<RouteEnd> freePorts;
    for (const PortRef &outlet : outlets())
        if (!pipeOn(outlet))
            freePorts.append({ portPosition(outlet.id, outlet.port), Exit::Down });
    for (const PortRef &inlet : inlets())
        if (!pipeOn(inlet))
            freePorts.append({ portPosition(inlet.id, inlet.port), Exit::Up });
    const QList<QList<QPointF>> routes = routePipes(obstacles, requests, Board::FloorY, freePorts);
    QHash<QString, QList<QPointF>> result;
    for (qsizetype i = 0; i < ordered.size(); ++i)
        result.insert(ordered[i]->id, routes[i]);
    return result;
}

Line Project::pipeLine(QStringView id) const
{
    const Pipe *found = pipe(id);
    const auto at = found ? spot(found->outlet.id) : std::nullopt;
    return at ? at->line : Line::Cold;
}

QStringList Project::pipeEndFittings(QStringView id) const
{
    const Pipe *found = pipe(id);
    if (!found)
        return {};
    const PlacedPart *section = part(found->outlet.id);
    const PlacedFixture *placed = fixture(found->inlet.id);
    if (!section || !placed)
        return {};
    const PortSpec *outlet = m_catalog.part(section->type)->port(found->outlet.port);
    const auto inlet
            = std::ranges::find_if(m_catalog.fixture(placed->type)->ports,
                                   [&](const PortSpec &p) { return p.name == found->inlet.port; });
    if (!outlet || inlet == m_catalog.fixture(placed->type)->ports.end())
        return {};
    return { pipeFitting(m_catalog, found->system, outlet->end),
             pipeFitting(m_catalog, found->system, inlet->end) };
}

void Project::notifyChanged()
{
    if (m_batchDepth > 0)
        m_changedInBatch = true;
    else
        emit changed();
}

ChangeBatch::ChangeBatch(Project &project)
    : m_project(project)
{
    ++m_project.m_batchDepth;
}

ChangeBatch::~ChangeBatch()
{
    if (--m_project.m_batchDepth == 0 && std::exchange(m_project.m_changedInBatch, false))
        emit m_project.changed();
}
