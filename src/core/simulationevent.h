// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/joints.h"
#include "core/leaks.h"
#include "core/project.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

struct Break // what broke something
{
    double at = 0;    // bar it broke at
    double rated = 0; // bar, its rating then
    friend bool operator==(const Break &, const Break &) = default;
};

struct LineKnock // what one line felt when a fast closer shut
{
    Line line = Line::Cold;
    double spike = 0; // bar, after the arrestor's share
    // The arrestor in reach that lets the least through, of equals the first from the manifold up;
    // "" if none.
    QString arrestor;
    QHash<QString, double> felt; // bar, by every part in reach: its pressure after the shut + spike
    double peak = 0;             // bar, the highest felt
    friend bool operator==(const LineKnock &, const LineKnock &) = default;
};

struct Knock
{
    QString fixture;        // the fast closer that shut last; "" before any, and after reset()
    QList<LineKnock> lines; // the lines that knocked, cold before hot; empty if none did
    friend bool operator==(const Knock &, const Knock &) = default;
};

// Why something leaks, as it was at that moment, so that a text stays true after an edit.
struct LeakCause
{
    SealingFault sealing = SealingFault::None; // LeakKind::Joint: its first wrong seal's
    FixtureFault fault = FixtureFault::None;   // LeakKind::Fault
    std::optional<Break> broke{};              // the three kinds of damage
    QString fitting{};                         // LeakKind::JointDamage: the weakest, by catalog id
};

// One thing that happened in the running unit, for its log.
struct SimulationEvent
{
    enum class Kind : std::uint8_t {
        // what the user did
        ValveOpened,
        ValveShut,
        SwitchedOn,
        SwitchedOff,
        KnockedOff, // switched off with a knock
        Flushed,
        FaultSet,
        FaultRemoved,
        Mopped,
        ControllerReset,
        StrainerCleaned,
        Replaced,
        NightOn,
        NightOff,
        DropOn,
        DropOff,
        TestModeOn,
        TestModeOff,
        OutletsPlugged,
        PumpAttached,
        PumpDetached, // taken off, or gone with its port in an edit
        // what the unit did
        TankFull,
        ValvesShut,
        TestPumping,
        TestHolding,
        TestLowering,
        TestWorking,
        TestPassed,
        TestFailed,
        TestDropped,
        // problems
        LeakStarted,
        LeakEnded,
        PourStarted,
        PourEnded,
        Broke,
        Mended,
        SensorWet,
        SensorDry,
        AlarmRaised,
        BackflowStarted,
        BackflowEnded,
        Clogged,
        Unclogged,
        Fouled,
        Unfouled,
        WeakSupply,
        NoWater,
        SupplyBack,
        Removed
    };
    Kind kind = Kind::ValveOpened;
    double time = 0;        // simulated s
    QString object{};       // as Project names it; a riser's id for Backflow…; "" for none
    int outlet = 0;         // Valve…, PumpAttached, Pour…: n of "outlet-<n>", else 0
    QStringList objects{};  // ValvesShut, ControllerReset: the valves
    Line line = Line::Cold; // the test's stages: the pumped line
    double bar = 0;         // the one the text names; Night…, Drop…: the cold riser's now
    double hotBar = 0;      // Night…, Drop…: the hot riser's now
    double limit = 0;       // bar: Broke: the rating; WeakSupply: the minimum
    double flow = 0;        // L/min: PourStarted
    FixtureFault fault = FixtureFault::None; // FaultSet
    LeakKind leak = LeakKind::Joint;         // LeakStarted
    LeakCause cause{};                       // LeakStarted
    Knock knock{};                           // KnockedOff
    Mesh mesh = Mesh::None;                  // StrainerCleaned: the part's
};
