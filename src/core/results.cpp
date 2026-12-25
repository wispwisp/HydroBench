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
        m_leaks = m_simulation.leaks();
        m_pours = m_simulation.pours();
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

    void add(ResultRow row)
    {
        row.states = statesOf(row);
        std::ranges::stable_sort(row.states, {}, &ResultState::kind);
        m_rows.append(row);
    }

    // The L/min that leave the object for the floor, by what lets them out.
    [[nodiscard]] double leaked(const QString &object, LeakKind kind) const
    {
        double flow = 0;
        for (const Leak &leak : m_leaks) {
            if (leak.id == object && leak.kind == kind)
                flow += leak.flow;
        }
        return flow;
    }

    [[nodiscard]] QList<ResultState> statesOf(const ResultRow &row) const
    {
        using Kind = ResultState::Kind;
        QList<ResultState> states;
        const QString &object = row.object;
        if (const std::optional<Break> broken = m_simulation.breakOf(object))
            states.append({ Kind::Broken, broken->at, broken->rated });
        double leaks = 0;
        for (const LeakKind kind :
             { LeakKind::Joint, LeakKind::JointDamage, LeakKind::PipeDamage, LeakKind::Damage })
            leaks += leaked(object, kind);
        if (leaks > 0)
            states.append({ Kind::Leaks, leaks });
        if (const double fault = leaked(object, LeakKind::Fault); fault > 0) {
            states.append({ m_simulation.fault(object) == FixtureFault::BurstHose ? Kind::BurstHose
                                                                                  : Kind::Drips,
                            fault });
        }
        double pours = 0;
        for (const Pour &pour : m_pours) {
            if (pour.id == object)
                pours += pour.flow;
        }
        if (pours > 0)
            states.append({ Kind::Pours, pours });
        if (row.flow && *row.flow <= -MinShownFlow)
            states.append({ Kind::FlowsBack });

        if (row.group == Group::Fixtures)
            addFixtureStates(object, states);
        else if (m_project.part(object))
            addPartStates(object, states);
        else if (object == riserId(Line::Cold) || object == riserId(Line::Hot))
            addRiserStates(object, states);
        return states;
    }

    void addFixtureStates(const QString &fixture, QList<ResultState> &states) const
    {
        using Kind = ResultState::Kind;
        const Supply supply = m_simulation.supply(fixture);
        if (supply == Supply::NoWater)
            states.append({ Kind::NoWater });
        else if (supply == Supply::Weak)
            states.append({ Kind::Weak });
        if (m_simulation.isPlugged())
            states.append({ Kind::Plugged });
        else if (!m_simulation.isOn(fixture))
            states.append({ Kind::Off });
        else if (m_project.catalog().fixture(m_project.fixture(fixture)->type)->tank > 0)
            states.append({ Kind::Filling });
        else if (supply == Supply::Enough)
            states.append({ Kind::On });
    }

    void addPartStates(const QString &id, QList<ResultState> &states) const
    {
        using Kind = ResultState::Kind;
        if (m_simulation.isFouled(id))
            states.append({ Kind::Fouled });
        const double share = m_simulation.openShare(id);
        if (share <= CloggedShare)
            states.append({ Kind::Clogged });
        if (share < 1)
            states.append({ Kind::MeshOpen, share });
        if (m_simulation.hasValve(id)) {
            states.append({ m_simulation.isOpen(id) ? Kind::Open : Kind::Shut });
            return;
        }
        QList<int> outlets;
        bool hasOutlets = false;
        for (int outlet = 1; m_simulation.hasValve(id, outlet); ++outlet) {
            hasOutlets = true;
            if (m_simulation.isOpen(id, outlet))
                outlets.append(outlet);
        }
        if (!hasOutlets)
            return;
        if (outlets.isEmpty())
            states.append({ Kind::Shut });
        else
            states.append({ Kind::OutletsOpen, 0, 0, outlets });
    }

    void addRiserStates(const QString &riser, QList<ResultState> &states) const
    {
        using Kind = ResultState::Kind;
        // The drop is the cold riser's alone and replaces the night's pressure there.
        if (riser == riserId(Line::Cold) && m_simulation.isPressureDrop())
            states.append({ Kind::PressureDrop });
        else if (m_simulation.isNightPressure())
            states.append({ Kind::NightPressure });
    }

    void addFixtures()
    {
        for (const PlacedFixture &fixture : m_project.fixtures())
            m_fixtures.append(&fixture);
        std::ranges::stable_sort(m_fixtures, {}, &PlacedFixture::x); // as they stand on the floor
        for (const PlacedFixture *fixture : m_fixtures) {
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
            add(row);
        }
    }

    void addPipes()
    {
        for (const PlacedFixture *fixture : m_fixtures) {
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
                add(row);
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
        add(riser);

        // A leaking joint stands just above the part it feeds.
        QHash<QString, double> jointLeaks; // L/min, by joint key
        for (const Leak &leak : m_leaks) {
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
        add(row);
    }

    void addPart(Group group, const QString &id)
    {
        const PlacedPart &part = *m_project.part(id);
        const PartType &type = *m_project.catalog().part(part.type);
        if (type.scale && type.mount == Mount::Side) // a gauge carries nothing and has no rating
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
        add(row);
    }

    const Project &m_project;
    const Simulation &m_simulation;
    QList<const PlacedFixture *> m_fixtures;
    QList<Leak> m_leaks;
    QList<Pour> m_pours;
    QList<ResultRow> m_rows;
};

} // namespace

Mark mark(const ResultRow &row)
{
    using Kind = ResultState::Kind;
    Mark worst = Mark::None;
    for (const ResultState &state : row.states) {
        if (state.kind <= Kind::Pours)
            return Mark::Fault;
        if (state.kind <= Kind::Clogged)
            worst = Mark::Warning;
    }
    return worst;
}

QList<ResultRow> resultRows(const Project &project, const Simulation &simulation)
{
    return Rows(project, simulation).all();
}
