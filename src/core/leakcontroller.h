// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <limits>

enum class AlarmState : std::uint8_t { Watching, Closing, Shut };
enum class AlarmChange : std::uint8_t { None, Raised, Shut, Cleared };

// The leak controller's alarm (ADR 0025): what it does with its sensors and with time. Knows
// nothing of the network. Starts watching.
class LeakController
{
public:
    explicit LeakController(double driveTime = 0); // s
    void setDriveTime(double driveTime); // s from the alarm; a running drive ends by the new one
    AlarmChange see(bool wet);           // whether any sensor is wet now; acts at once
    AlarmChange advance(double seconds); // runs the drive; seconds <= timeLeft()
    // Cleared while closing or shut with no sensor wet: back to watching; None otherwise.
    AlarmChange reset(bool wet);
    [[nodiscard]] double timeLeft() const; // s until the valves are shut; infinity unless closing
    [[nodiscard]] double driven() const;   // s since the alarm was raised; 0 unless closing
    [[nodiscard]] AlarmState state() const;

private:
    static constexpr double Infinity = std::numeric_limits<double>::infinity();

    double m_driveTime;
    AlarmState m_state = AlarmState::Watching;
    double m_driven = 0;
};
