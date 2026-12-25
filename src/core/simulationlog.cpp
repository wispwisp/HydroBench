// SPDX-License-Identifier: GPL-3.0-or-later
// The members of Simulation that keep its log.
#include "core/simulation.h"

#include <algorithm>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

using Kind = SimulationEvent::Kind;

bool isSupply(Kind kind)
{
    return kind == Kind::WeakSupply || kind == Kind::NoWater;
}

// The kind that logs the end of what the kind started.
Kind endOf(Kind start)
{
    switch (start) {
    case Kind::LeakStarted:
        return Kind::LeakEnded;
    case Kind::PourStarted:
        return Kind::PourEnded;
    case Kind::Broke:
        return Kind::Mended;
    case Kind::SensorWet:
        return Kind::SensorDry;
    case Kind::AlarmRaised: // only a reset ends it, and logs itself
        return Kind::ControllerReset;
    case Kind::BackflowStarted:
        return Kind::BackflowEnded;
    case Kind::Clogged:
        return Kind::Unclogged;
    case Kind::Fouled:
        return Kind::Unfouled;
    default: // WeakSupply, NoWater
        return Kind::SupplyBack;
    }
}

bool isInUnit(const Project &project, const QString &object)
{
    return object == riserId(Line::Cold) || object == riserId(Line::Hot) || project.part(object)
            || project.fixture(object) || project.pipe(object) || project.joint(object);
}

} // namespace

bool Simulation::Problem::isBreak() const
{
    return kind == Kind::Broke || key.startsWith(u"damage:"_s);
}

void Simulation::log(SimulationEvent event)
{
    event.time = m_elapsed;
    m_problems.removeIf([&](const Problem &problem) {
        const bool same = problem.object == event.object;
        switch (event.kind) {
        case Kind::SwitchedOff:
        case Kind::KnockedOff:
        case Kind::TankFull:
            return same && isSupply(problem.kind);
        case Kind::OutletsPlugged:
            return isSupply(problem.kind);
        case Kind::FaultSet:
        case Kind::FaultRemoved:
            return same && problem.kind == Kind::LeakStarted; // a fixture has no other leak
        case Kind::StrainerCleaned:
            return same && problem.kind == Kind::Clogged;
        case Kind::Replaced: // a joint sealed wrong leaks on
            return same
                    && (problem.isBreak() || problem.kind == Kind::Clogged
                        || problem.kind == Kind::Fouled);
        case Kind::ControllerReset:
            return same && problem.kind == Kind::AlarmRaised;
        default:
            return false;
        }
    });
    m_events.append(std::move(event));
}

void Simulation::logRisers(SimulationEvent::Kind kind)
{
    log({ .kind = kind, .bar = riserPressure(Line::Cold), .hotBar = riserPressure(Line::Hot) });
}

void Simulation::logTest(SimulationEvent::Kind kind, double bar)
{
    log({ .kind = kind, .line = m_testLine, .bar = bar });
}

void Simulation::emitLogged()
{
    // Emptied first, so that a slot that changes the unit doesn't emit them again.
    const QList<SimulationEvent> events = std::exchange(m_events, {});
    for (const SimulationEvent &event : events)
        emit logged(event);
}

void Simulation::logProblems(const QList<Condition> &going)
{
    const QList<Problem> now = problems(going);
    if (now == m_problems)
        return;
    const QList<Problem> before = std::exchange(m_problems, now);
    const qsizetype first = m_events.size();
    // Whether this call has logged it.
    const auto said = [&](Kind kind, const QString &object, int outlet = 0) {
        return std::any_of(
                m_events.cbegin() + first, m_events.cend(), [&](const SimulationEvent &event) {
                    return event.kind == kind && event.object == object && event.outlet == outlet;
                });
    };
    const auto endAlike = [](const Problem &a, const Problem &b) { // with the same words
        return a.object == b.object && a.outlet == b.outlet && endOf(a.kind) == endOf(b.kind);
    };

    for (const Problem &was : before) {
        if (now.contains(was))
            continue;
        if (!isInUnit(m_project, was.object)) {
            if (!said(Kind::Removed, was.object))
                log({ .kind = Kind::Removed, .object = was.object });
            continue;
        }
        // "No longer leaks" isn't true yet of a joint with another leak, nor "no longer pours" of a
        // part with another open port; and a weak fixture that ran dry has no supply back.
        const bool goesOn = std::ranges::any_of(
                now, [&](const Problem &problem) { return endAlike(problem, was); });
        const bool leakSaysIt = was.kind == Kind::Broke && said(Kind::LeakEnded, was.object);
        const Kind end = endOf(was.kind);
        if (goesOn || leakSaysIt || said(end, was.object, was.outlet))
            continue;
        log({ .kind = end,
              .object = was.object,
              .outlet = was.outlet,
              .bar = end == Kind::SupplyBack ? pressure(was.object, u"cold"_s) : 0 });
    }
    for (const Problem &problem : now) {
        if (before.contains(problem))
            continue;
        // A part that is flipped pours on, from its other end.
        const bool poursOn = problem.kind == Kind::PourStarted
                && std::ranges::any_of(before, [&](const Problem &was) {
                                 return endAlike(was, problem) && !now.contains(was);
                             });
        const bool leakSaysIt
                = problem.kind == Kind::Broke && said(Kind::LeakStarted, problem.object);
        if (!poursOn && !leakSaysIt)
            this->log(startOf(problem)); // cppcheck takes log(x) for the logarithm
    }
}

QList<Simulation::Problem> Simulation::problems(const QList<Condition> &going) const
{
    QList<Problem> found;
    const QList<Leak> leaking = leaks();
    for (const Leak &leak : leaking) {
        if (leak.kind != LeakKind::Pour)
            found.append({ Kind::LeakStarted, leak.id, leak.key });
    }
    for (const Leak &leak : leaking) {
        if (leak.kind == LeakKind::Pour && leak.flow >= MinShownFlow)
            found.append({ Kind::PourStarted, leak.id, leak.key, outletNumber(leak.port) });
    }
    for (const QString &object : broken())
        found.append({ Kind::Broke, object });
    for (const Condition &condition : going) {
        switch (condition.kind) {
        case Condition::Kind::WetSensor:
            found.append({ Kind::SensorWet, condition.key });
            break;
        case Condition::Kind::Alarm:
            found.append({ Kind::AlarmRaised, condition.key });
            break;
        case Condition::Kind::Backflow:
            found.append({ Kind::BackflowStarted, condition.key });
            break;
        case Condition::Kind::Clogged:
            found.append({ Kind::Clogged, condition.key });
            break;
        case Condition::Kind::Fouled:
            found.append({ Kind::Fouled, condition.key });
            break;
        case Condition::Kind::Leak: // above
        case Condition::Kind::ValvesShut:
        case Condition::Kind::NightPressure:
        case Condition::Kind::PressureDrop: // logged as they are done
            break;
        }
    }
    for (const PlacedFixture &fixture : m_project.fixtures()) {
        const Supply state = supply(fixture.id);
        if (state == Supply::Weak)
            found.append({ Kind::WeakSupply, fixture.id });
        else if (state == Supply::NoWater)
            found.append({ Kind::NoWater, fixture.id });
    }
    return found;
}

SimulationEvent Simulation::startOf(const Problem &problem) const
{
    SimulationEvent event{ .kind = problem.kind,
                           .object = problem.object,
                           .outlet = problem.outlet };
    if (!problem.key.isEmpty()) {
        const QList<Leak> leaking = leaks();
        const Leak &leak = *std::ranges::find(leaking, problem.key, &Leak::key);
        if (leak.kind == LeakKind::Pour) {
            event.flow = leak.flow;
        } else {
            event.leak = leak.kind;
            event.cause = causeOf(leak);
        }
    } else if (problem.kind == Kind::Broke) {
        const Break broke = breakOf(problem.object).value_or(Break{});
        event.bar = broke.at;
        event.limit = broke.rated;
    } else if (problem.kind == Kind::WeakSupply) {
        event.bar = pressure(problem.object, u"cold"_s);
        event.limit = m_project.value(problem.object, EngineeringValue::MinPressure);
    }
    return event;
}

LeakCause Simulation::causeOf(const Leak &leak) const
{
    LeakCause cause;
    switch (leak.kind) {
    case LeakKind::Pour:
        break;
    case LeakKind::Joint:
        if (const std::optional<Joint> joint = m_project.joint(leak.id)) {
            const auto wrong = std::ranges::find_if(joint->seals, [](const Seal &seal) {
                return sealingFault(seal) != SealingFault::None;
            });
            if (wrong != joint->seals.end())
                cause.sealing = sealingFault(*wrong);
        }
        break;
    case LeakKind::Fault:
        cause.fault = fault(leak.id);
        break;
    case LeakKind::JointDamage:
        cause.broke = breakOf(leak.id);
        if (const std::optional<Joint> joint = m_project.joint(leak.id)) {
            const QList<FittingType> &types = m_project.catalog().fittings;
            const auto rating = [&](const LinkedFitting &linked) {
                return std::ranges::find(types, linked.fitting, &FittingType::id)->ratedPressure;
            };
            const auto weakest = std::ranges::min_element(joint->fittings, {}, rating);
            if (weakest != joint->fittings.end())
                cause.fitting = weakest->fitting;
        }
        break;
    case LeakKind::PipeDamage:
    case LeakKind::Damage:
        cause.broke = breakOf(leak.id);
        break;
    }
    return cause;
}
