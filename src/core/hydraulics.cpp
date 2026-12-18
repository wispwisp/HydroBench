// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/hydraulics.h"

#include "core/nodalsolver.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;

namespace {

constexpr double MinFlow = 1e-3;       // L/min: keeps a still element's conductance finite
constexpr double FlowTolerance = 1e-6; // L/min: a round that moves no flow more than this converged
constexpr double PressureTolerance = 1e-6; // bar: a state switches on a pressure only past this
// L/min: no state switches on a flow back below this; looser than FlowTolerance, which a still
// element's rounding can exceed at high pressure.
constexpr double StillFlow = 1e-5;
// (L/min)/bar: above it the rounding of a still element's two pressures would read as a flow past
// FlowTolerance, and the rounds would never converge. Only a resistance under 5e-6 gets there
// (ζ 0.11, lower than any in the catalog), and the cap moves its pressure drop by less than 1e-8
// bar.
constexpr double MaxConductance = 1e8;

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

// The state the element's law asks for at a converged answer, its own where that fits. pFrom and
// pTo: the pressures at the element's ends.
State nextState(const Element &element, State state, double flow, double pFrom, double pTo)
{
    // Where no water runs, the flow is rounding noise of either sign: it must not switch a state.
    const bool runsBack = flow < -StillFlow;
    const double set = element.setPoint;
    switch (element.kind) {
    case ElementKind::Loss:
        return state;
    case ElementKind::OneWay:
        if (state == State::Open && runsBack)
            return State::Shut;
        if (state == State::Shut && pFrom > pTo + PressureTolerance)
            return State::Open;
        return state;
    case ElementKind::Reducer:
        // Holding while its inlet is above the set point and water runs along it; shut when its
        // outlet is above the set point and water would run back.
        if (state == State::Open && !runsBack && pFrom > set + PressureTolerance)
            return State::Holding;
        if (state == State::Open && runsBack && pTo > set + PressureTolerance)
            return State::Shut;
        if (state == State::Holding && runsBack)
            return State::Shut;
        if (state == State::Holding && pFrom < set - PressureTolerance)
            return State::Open;
        if (state == State::Shut && pTo < set - PressureTolerance)
            return State::Open;
        return state;
    }
    return state;
}

// Newton on the node equations with every element's state held: from the given flows, each round
// linearises every conducting element around its last flow and solves the unknown pressures, until
// no flow moves by more than FlowTolerance (true) or `rounds` reaches MaxSolveRounds (false).
bool converge(const Network &network, const QList<State> &states, QList<double> &flows,
              QList<double> &pressures, int &rounds)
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
    // A holding reducer's upstream end is a virtual source at its set point.
    const auto upstream = [&](qsizetype i) {
        const Element &element = network.elements[i];
        return states[i] == State::Holding ? End{ ReferenceNode, element.setPoint }
                                           : endAt(element.from);
    };

    // Gmin alone doesn't hold a cut-off stretch at 0 once conductances dwarf it, so only the
    // unknown nodes that conducting elements link to a known pressure are solved. The rest get no
    // branch and read 0, and the elements among them carry nothing.
    QList<bool> anchored(unknowns, false);
    const auto isAnchored
            = [&](const End &end) { return end.unknown == ReferenceNode || anchored[end.unknown]; };
    for (bool grew = true; grew;) {
        grew = false;
        for (qsizetype i = 0; i < count; ++i) {
            const End up = upstream(i);
            const End down = endAt(network.elements[i].to);
            // A check valve passes no pressure backwards, even with no water running.
            const bool oneWay = network.elements[i].kind == ElementKind::OneWay;
            if (states[i] != State::Shut && isAnchored(up) != isAnchored(down)
                && (isAnchored(up) || !oneWay)) {
                anchored[isAnchored(up) ? down.unknown : up.unknown] = true;
                grew = true;
            }
        }
    }
    const auto conducts
            = [&](qsizetype i) { return states[i] != State::Shut && isAnchored(upstream(i)); };

    for (bool converged = false; !converged; ++rounds) {
        if (rounds == MaxSolveRounds)
            return false;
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
            g[i] = std::min(1 / (2 * element.resistance * std::max(std::abs(flows[i]), MinFlow)),
                            MaxConductance);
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

        converged = true;
        for (qsizetype i = 0; i < count; ++i) {
            const End up = upstream(i);
            const End down = endAt(network.elements[i].to);
            double flow = 0;
            if (conducts(i)) {
                flow = up.unknown == ReferenceNode && down.unknown == ReferenceNode
                        ? lawFlow(up.pressure - down.pressure, network.elements[i].resistance)
                        : g[i] * (pressure(up) - pressure(down)) + flows[i] / 2;
            }
            converged = converged && std::abs(flow - flows[i]) <= FlowTolerance;
            flows[i] = flow;
        }
        for (int node = 0; node < network.nodes; ++node)
            pressures[node] = pressure(endAt(node));
    }
    return true;
}

} // namespace

// Newton converges with every check valve's and reducer's state held; then the first element the
// answer contradicts switches (one at a time: one wrong state can make another look wrong), and
// Newton goes on from there. A switch back to states already solved gives way to the next one.
Solution solveNetwork(const Network &network)
{
    const qsizetype count = network.elements.size();
    QList<State> states(count, State::Open);
    Solution solution{ QList<double>(network.nodes), QList<double>(count), false };
    const auto pressure
            = [&](int node) { return node == OpenAir ? 0.0 : solution.pressures[node]; };
    QList<QList<State>> solved; // the sets of states Newton converged with
    int rounds = 0;
    while (converge(network, states, solution.flows, solution.pressures, rounds)) {
        solved.append(states);
        QList<QList<State>> switches; // each with one element switched, in element order
        for (qsizetype i = 0; i < count; ++i) {
            const Element &element = network.elements[i];
            const State next = nextState(element, states[i], solution.flows[i],
                                         pressure(element.from), pressure(element.to));
            if (next != states[i]) {
                switches.append(states);
                switches.last()[i] = next;
            }
        }
        if (switches.isEmpty()) {
            solution.settled = true;
            break;
        }
        const auto next = std::ranges::find_if(
                switches, [&](const QList<State> &set) { return !solved.contains(set); });
        if (next == switches.end())
            break;
        states = *next;
    }
    return solution;
}

double lossResistance(double zeta, double boreMm)
{
    const double area = std::numbers::pi * (boreMm / 2000) * (boreMm / 2000);
    return zeta * 500 / (3.6e14 * area * area);
}

double pipeResistance(double lengthM, double innerMm, double friction)
{
    return friction * (lengthM / (innerMm / 1000)) * lossResistance(1, innerMm);
}

double threadBore(QStringView thread)
{
    if (thread == u"1/4"_s)
        return 8;
    if (thread == u"3/4"_s)
        return 20;
    return 15;
}
