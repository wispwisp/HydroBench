// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/simulation.h"

#include <QList>
#include <QString>

#include <cstdint>
#include <optional>

class Project;

// What a row says about its object. The words are the app's.
struct ResultState
{
    // In the order a row lists them, worst first.
    enum class Kind : std::uint8_t {
        Broken,
        Leaks,
        BurstHose,
        Drips,
        Pours,
        NoWater,
        Weak,
        FlowsBack,
        Fouled,
        Clogged,
        MeshOpen,
        Open,
        Shut,
        OutletsOpen,
        On,
        Off,
        Filling,
        Plugged,
        NightPressure,
        PressureDrop
    };
    Kind kind = Kind::On;
    double value = 0; // Broken: bar it broke at; the leaks and Pours: L/min; MeshOpen: open share
    double rated = 0; // Broken: bar, its rating then
    QList<int> outlets{}; // OutletsOpen, from 1
    friend bool operator==(const ResultState &, const ResultState &) = default;
};

// A row of the results table: an object's pressures, what it loses, its limit and its flow, at the
// simulation's latest solve.
struct ResultRow
{
    enum class Group : std::uint8_t { Fixtures, Pipes, Cold, Hot };
    Group group = Group::Fixtures;
    QString object;                   // as Project::value() names it
    double pressure = 0;              // bar: the only one, or the upper, left or manifold end's
    std::optional<double> pressureTo; // bar: the other end's; a stopped mixer's hot inlet
    std::optional<double> lost;       // bar along the flow, never below 0; none while none flows
    std::optional<double> limit;      // bar: the rating, or a fixture's minimum
    std::optional<double> flow;       // L/min, below 0 towards the riser; a fixture's while it runs
    std::optional<double> designFlow; // L/min, a running fixture's
    QList<ResultState> states;        // worst first
};

enum class Mark : std::uint8_t { None, Warning, Fault };
// Fault: Broken to Pours; Warning: NoWater to Clogged.
[[nodiscard]] Mark mark(const ResultRow &row);

// The fixtures left to right, their pipes, then each line from its riser down. Gauges have no row;
// a joint has one only while it leaks.
[[nodiscard]] QList<ResultRow> resultRows(const Project &project, const Simulation &simulation);
