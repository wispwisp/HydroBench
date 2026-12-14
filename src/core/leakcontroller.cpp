// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/leakcontroller.h"

namespace {
constexpr double Epsilon = 1e-9; // a drive with this much left has ended
}

LeakController::LeakController(double driveTime)
    : m_driveTime(driveTime)
{
}

AlarmChange LeakController::see(bool wet)
{
    if (!wet || m_state != AlarmState::Watching)
        return AlarmChange::None;
    m_state = AlarmState::Closing;
    m_left = m_driveTime;
    return AlarmChange::Raised;
}

AlarmChange LeakController::advance(double seconds)
{
    if (m_state != AlarmState::Closing)
        return AlarmChange::None;
    m_left -= seconds;
    if (m_left > Epsilon)
        return AlarmChange::None;
    m_state = AlarmState::Shut;
    m_left = Infinity;
    return AlarmChange::Shut;
}

AlarmChange LeakController::reset(bool wet)
{
    if (wet || m_state == AlarmState::Watching)
        return AlarmChange::None;
    m_state = AlarmState::Watching;
    m_left = Infinity;
    return AlarmChange::Cleared;
}

double LeakController::timeLeft() const
{
    return m_left;
}

AlarmState LeakController::state() const
{
    return m_state;
}
