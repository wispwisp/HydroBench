// SPDX-License-Identifier: GPL-3.0-or-later
// The members of Simulation that keep its log.
#include "core/simulation.h"

#include <utility>

void Simulation::log(SimulationEvent event)
{
    event.time = m_elapsed;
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
