// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/leakcontroller.h"

#include <algorithm>

namespace {
constexpr double Epsilon = 1e-9; // a drive with this much left has ended
}

LeakController::LeakController(double driveTime)
    : m_driveTime(driveTime)
{
}

void LeakController::setDriveTime(double driveTime)
{
    m_driveTime = driveTime;
}

AlarmChange LeakController::see(bool wet)
{
    if (!wet || m_state != AlarmState::Watching)
        return AlarmChange::None;
    m_state = AlarmState::Closing;
    return AlarmChange::Raised;
}

AlarmChange LeakController::advance(double seconds)
{
    if (m_state != AlarmState::Closing)
        return AlarmChange::None;
    m_driven += seconds;
    if (timeLeft() > Epsilon)
        return AlarmChange::None;
    m_state = AlarmState::Shut;
    m_driven = 0;
    return AlarmChange::Shut;
}

AlarmChange LeakController::reset(bool wet)
{
    if (wet || m_state == AlarmState::Watching)
        return AlarmChange::None;
    m_state = AlarmState::Watching;
    m_driven = 0;
    return AlarmChange::Cleared;
}

double LeakController::timeLeft() const
{
    return m_state == AlarmState::Closing ? std::max(0.0, m_driveTime - m_driven) : Infinity;
}

double LeakController::driven() const
{
    return m_driven;
}

AlarmState LeakController::state() const
{
    return m_state;
}
