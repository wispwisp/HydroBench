// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/results.h"

#include "core/project.h"

#include <QHash>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

using Group = ResultRow::Group;

// The fall in pressure along the flow, whichever way it runs; none while no water flows.
std::optional<double> lostAlong(double flow, double from, double to)
{
    if (std::abs(flow) < MinShownFlow)
        return std::nullopt;
    return std::max(0.0, flow >= 0 ? from - to : to - from);
}

ResultRow rowOf(Group group, const QString &object, double pressure)
{
    ResultRow row;
    row.group = group;
    row.object = object;
    row.pressure = pressure;
    return row;
}

class Rows
{
public:
    Rows(const Project &project, const Simulation &simulation)
        : m_project(project)
        , m_simulation(simulation)
    {
    }

    QList<ResultRow> all()
    {
        addFixtures();
        addPipes();
        for (const Line line : { Line::Cold, Line::Hot })
            addLine(line);
        return m_rows;
    }

private:
    [[nodiscard]] std::optional<double> ratingOf(const QString &object) const
    {
        if (!m_project.valuesOf(object).contains(EngineeringValue::RatedPressure))
            return std::nullopt;
        return m_project.value(object, EngineeringValue::RatedPressure);
    }

    void addFixtures()
    {
        QList<const PlacedFixture *> byX; // as they stand on the floor
        for (const PlacedFixture &fixture : m_project.fixtures())
            byX.append(&fixture);
        std::ranges::stable_sort(byX, {}, &PlacedFixture::x);
        for (const PlacedFixture *fixture : byX) {
            m_fixtureOrder.append(fixture);
            const bool running = m_simulation.isOn(fixture->id);
            ResultRow row = rowOf(Group::Fixtures, fixture->id,
                                  m_simulation.pressure(fixture->id, u"cold"_s));
            // A running mixer joins its inlets inside; a stopped one has two pressures.
            if (m_project.catalog().fixture(fixture->type)->ports.size() == 2 && !running)
                row.pressureTo = m_simulation.pressure(fixture->id, u"hot"_s);
            row.limit = m_project.value(fixture->id, EngineeringValue::MinPressure);
            if (running) {
                row.flow = m_simulation.fixtureFlow(fixture->id);
                row.designFlow = m_project.value(fixture->id, EngineeringValue::Flow);
            }
            m_rows.append(row);
        }
    }

    void addPipes()
    {
        for (const PlacedFixture *fixture : m_fixtureOrder) {
            for (const QString &port : { u"cold"_s, u"hot"_s }) {
                const Pipe *pipe = m_project.pipeOn({ fixture->id, port });
                if (!pipe)
                    continue;
                const double from = m_simulation.pressure(pipe->outlet.id, pipe->outlet.port);
                const double to = m_simulation.pressure(pipe->inlet.id, pipe->inlet.port);
                const double flow = m_simulation.pipeFlow(pipe->id);
                ResultRow row = rowOf(Group::Pipes, pipe->id, from);
                row.pressureTo = to;
                row.lost = lostAlong(flow, from, to);
                row.limit = ratingOf(pipe->id);
                row.flow = flow;
                m_rows.append(row);
            }
        }
    }

    void addLine(Line line)
    {
        const Group group = line == Line::Cold ? Group::Cold : Group::Hot;
        QStringList ids; // top down
        for (const PlacedPart &part : m_project.lineParts(line)) {
            ids << part.id;
            if (const PlacedPart *side = m_project.sidePart(part.id))
                ids << side->id;
        }
        for (const PlacedPart &section : m_project.manifold(line))
            ids << section.id;
        if (const PlacedPart *end = m_project.manifoldEnd(line))
            ids << end->id;
        if (ids.isEmpty())
            return;

        ResultRow riser = rowOf(group, riserId(line), m_simulation.riserPressure(line));
        riser.flow = m_simulation.riserFlow(line);
        m_rows.append(riser);

        // A leaking joint stands just above the part it feeds.
        QHash<QString, double> jointLeaks; // L/min, by joint key
        for (const Leak &leak : m_simulation.leaks()) {
            if (leak.kind == LeakKind::Joint || leak.kind == LeakKind::JointDamage)
                jointLeaks[leak.id] += leak.flow;
        }
        const QList<Joint> joints = m_project.joints();
        for (const QString &id : ids) {
            for (const Joint &joint : joints) {
                if (joint.b == id && jointLeaks.contains(joint.key))
                    addJoint(group, joint, jointLeaks.value(joint.key));
            }
            addPart(group, id);
        }
    }

    void addJoint(Group group, const Joint &joint, double leak)
    {
        ResultRow row = rowOf(group, joint.key, m_simulation.pressure(joint.b, joint.bPort));
        row.limit = ratingOf(joint.key);
        row.flow = leak;
        m_rows.append(row);
    }

    void addPart(Group group, const QString &id)
    {
        const PlacedPart &part = *m_project.part(id);
        const PartType &type = *m_project.catalog().part(part.type);
        if (type.scale) // a gauge carries nothing and has no rating
            return;
        ResultRow row = rowOf(group, id, 0);
        row.limit = ratingOf(id);
        switch (type.mount) {
        case Mount::Line: {
            // A part fitted against the flow reads from its top port down.
            const QString top = part.flipped ? u"out"_s : u"in"_s;
            const QString bottom = part.flipped ? u"in"_s : u"out"_s;
            const double flow = m_simulation.partFlow(id) * (part.flipped ? -1 : 1);
            row.pressure = m_simulation.pressure(id, top);
            row.pressureTo = m_simulation.pressure(id, bottom);
            row.lost = lostAlong(flow, row.pressure, *row.pressureTo);
            row.flow = flow;
            break;
        }
        case Mount::Manifold: {
            const double flow = m_simulation.sectionFlow(id);
            row.pressure = m_simulation.pressure(id, u"in"_s);
            row.pressureTo = m_simulation.pressure(id, u"out"_s);
            row.lost = lostAlong(flow, row.pressure, *row.pressureTo);
            row.flow = flow;
            break;
        }
        default:
            row.pressure = m_simulation.pressure(id, type.ports.first().name);
            break;
        }
        m_rows.append(row);
    }

    const Project &m_project;
    const Simulation &m_simulation;
    QList<const PlacedFixture *> m_fixtureOrder;
    QList<ResultRow> m_rows;
};

} // namespace

QList<ResultRow> resultRows(const Project &project, const Simulation &simulation)
{
    return Rows(project, simulation).all();
}
