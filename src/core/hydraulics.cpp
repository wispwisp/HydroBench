// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/hydraulics.h"

#include "core/nodalsolver.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;

namespace {

constexpr double MinFlow = 1e-3;       // L/min: keeps a still element's conductance finite
constexpr double FlowTolerance = 1e-6; // L/min: a round that moves no flow more than this settles

// A shut OneWay or Reducer passes nothing; a holding Reducer feeds `to` from its set point.
enum class State : std::uint8_t { Open, Holding, Shut };

// An element's end in a round: an unknown node, or a known pressure at the reference.
struct End
{
    int unknown = ReferenceNode; // index among the unknown nodes
    double pressure = 0;         // bar, when known; 0 otherwise
};

double lawFlow(double drop, double resistance) // Δp = R·Q·|Q| solved for Q
{
    return std::copysign(std::sqrt(std::abs(drop) / resistance), drop);
}

// pFrom and pTo: the pressures at the element's ends.
State nextState(const Element &element, State state, double flow, double pFrom, double pTo)
{
    // Where no water runs, the flow is rounding noise of either sign: it must not switch a state.
    const bool runsBack = flow < -FlowTolerance;
    switch (element.kind) {
    case ElementKind::Loss:
        return state;
    case ElementKind::OneWay:
        if (state == State::Open && runsBack)
            return State::Shut;
        if (state == State::Shut && pFrom > pTo)
            return State::Open;
        return state;
    case ElementKind::Reducer:
        // Holding while its inlet is above the set point and water runs along it; shut when its
        // outlet is above the set point and water would run back.
        if (state == State::Open && !runsBack && pFrom > element.setPoint)
            return State::Holding;
        if (state == State::Open && runsBack && pTo > element.setPoint)
            return State::Shut;
        if (state == State::Holding && runsBack)
            return State::Shut;
        if (state == State::Holding && pFrom < element.setPoint)
            return State::Open;
        if (state == State::Shut && pTo < element.setPoint)
            return State::Open;
        return state;
    }
    return state;
}

} // namespace

// Newton on the node equations: each round linearises every conducting element around its last
// flow, solves the unknown pressures, and settles each one-way element's and reducer's state.
Solution solveNetwork(const Network &network)
{
    QList<int> unknownOf(network.nodes, ReferenceNode);
    int unknowns = 0;
    for (int node = 0; node < network.nodes; ++node) {
        if (!network.sources.contains(node))
            unknownOf[node] = unknowns++;
    }
    const auto endAt = [&](int node) -> End {
        if (node == OpenAir)
            return {};
        if (unknownOf[node] == ReferenceNode)
            return { ReferenceNode, network.sources.value(node) };
        return { unknownOf[node], 0 };
    };

    const qsizetype count = network.elements.size();
    QList<State> states(count, State::Open);
    QList<double> flows(count, 0.0);
    // A holding reducer's upstream end is a virtual source at its set point.
    const auto upstream = [&](qsizetype i) {
        const Element &element = network.elements[i];
        return states[i] == State::Holding ? End{ ReferenceNode, element.setPoint }
                                           : endAt(element.from);
    };
    Solution solution{ QList<double>(network.nodes), QList<double>(count), false };
    for (int round = 0; round < MaxSolveRounds && !solution.settled; ++round) {
        // Gmin alone doesn't hold a cut-off stretch at 0 once conductances dwarf it, so only the
        // unknown nodes that conducting elements link to a known pressure are solved. The rest get
        // no branch and read 0, and the elements among them carry nothing.
        QList<bool> anchored(unknowns, false);
        const auto isAnchored = [&](const End &end) {
            return end.unknown == ReferenceNode || anchored[end.unknown];
        };
        for (bool grew = true; grew;) {
            grew = false;
            for (qsizetype i = 0; i < count; ++i) {
                const End up = upstream(i);
                const End down = endAt(network.elements[i].to);
                if (states[i] != State::Shut && isAnchored(up) != isAnchored(down)) {
                    anchored[isAnchored(up) ? down.unknown : up.unknown] = true;
                    grew = true;
                }
            }
        }
        const auto conducts
                = [&](qsizetype i) { return states[i] != State::Shut && isAnchored(upstream(i)); };

        QList<Conductance> branches;
        QList<double> injected(unknowns);
        QList<double> g(count);
        for (qsizetype i = 0; i < count; ++i) {
            if (!conducts(i))
                continue;
            const Element &element = network.elements[i];
            const End up = upstream(i);
            const End down = endAt(element.to);
            // Q ≈ g·(p_up − p_down) + c around the last flow: g between the ends, the current c
            // from up to down, and a known end's pressure through g into the other end. Two known
            // ends meet at the reference, where solveNodes ignores the branch.
            g[i] = 1 / (2 * element.resistance * std::max(std::abs(flows[i]), MinFlow));
            const double c = flows[i] / 2;
            branches.append({ up.unknown, down.unknown, g[i] });
            if (up.unknown != ReferenceNode)
                injected[up.unknown] += g[i] * down.pressure - c;
            if (down.unknown != ReferenceNode)
                injected[down.unknown] += g[i] * up.pressure + c;
            const End from = endAt(element.from);
            if (states[i] == State::Holding && from.unknown != ReferenceNode && isAnchored(from))
                injected[from.unknown] -= flows[i];
        }
        const QList<double> solved = solveNodes(branches, injected);
        const auto pressure = [&](const End &end) {
            return end.unknown == ReferenceNode ? end.pressure : solved[end.unknown];
        };

        bool settled = true;
        for (qsizetype i = 0; i < count; ++i) {
            const Element &element = network.elements[i];
            const End up = upstream(i);
            const End down = endAt(element.to);
            double flow = 0;
            if (conducts(i)) {
                flow = up.unknown == ReferenceNode && down.unknown == ReferenceNode
                        ? lawFlow(up.pressure - down.pressure, element.resistance)
                        : g[i] * (pressure(up) - pressure(down)) + flows[i] / 2;
            }
            const State state = nextState(element, states[i], flow, pressure(endAt(element.from)),
                                          pressure(down));
            settled = settled && state == states[i] && std::abs(flow - flows[i]) <= FlowTolerance;
            states[i] = state;
            flows[i] = flow;
        }
        for (int node = 0; node < network.nodes; ++node)
            solution.pressures[node] = pressure(endAt(node));
        solution.flows = flows;
        solution.settled = settled;
    }
    return solution;
}

double lossResistance(double zeta, double boreMm)
{
    const double area = std::numbers::pi * (boreMm / 2000) * (boreMm / 2000);
    return zeta * 500 / (3.6e14 * area * area);
}

double pipeResistance(double lengthM, double innerMm)
{
    return PipeFriction * (lengthM / (innerMm / 1000)) * lossResistance(1, innerMm);
}

double threadBore(QStringView thread)
{
    if (thread == u"1/4"_s)
        return 8;
    if (thread == u"3/4"_s)
        return 20;
    return 15;
}
