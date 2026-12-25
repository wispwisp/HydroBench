// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMap>
#include <QStringView>

#include <cstdint>
#include <optional>

// The numbers a professional can change (ADR 0033), in the order of their rows.
enum class EngineeringValue : std::uint8_t {
    DayPressure,     // bar, a riser
    NightPressure,   // bar, a riser
    DropPressure,    // bar, the cold riser
    RatedPressure,   // bar, a part, a joint with fittings, a pipe
    Loss,            // ζ, a part
    OutletLoss,      // ζ, a manifold section
    ClogLitres,      // L, a part with a mesh
    FoulLitres,      // L, a part that fouls
    KnockShare,      // %, an arrestor
    DriveTime,       // s, a motorized valve
    InnerDiameter,   // mm, a pipe
    Friction,        // λ, a pipe
    Flow,            // L/min, a fixture
    MinPressure,     // bar, a fixture
    ClosingTime,     // s, a fast closing fixture
    TestPressure,    // bar, the pressure test
    WorkingPressure, // bar, the pressure test
    HoldMinutes      // min, the pressure test
};

// The defaults the catalog doesn't hold. They stay below the enum: above it, its TestPressure and
// WorkingPressure would shadow them (-Wshadow).
inline constexpr double RiserPressure = 4;          // bar, by day, each riser (ADR 0014)
inline constexpr double NightRiserPressure = 7.5;   // bar, both risers at night
inline constexpr double DroppedRiserPressure = 1.5; // bar, the cold riser in a pressure drop
inline constexpr double ArrestorShare = 0.25;       // what an arrestor leaves of a line's spike
inline constexpr double MeshStepLitres = 300;       // L whose dirt closes a mesh by one step
inline constexpr double FoulingLitres = 600;        // L whose dirt fouls a part that fouls
inline constexpr double TestPressure = 9;           // bar, 1.5 x the working pressure (ADR 0014)
inline constexpr double WorkingPressure = 6;        // bar (ADR 0014)
inline constexpr double HoldSeconds = 1800;         // s, each stage (SP 40-102-2000 cl. 8.5)

struct ValueSpec
{
    EngineeringValue value;
    const char *key; // its name in project files
    double min, max, step;
    int decimals; // a field shows
};

[[nodiscard]] const ValueSpec &valueSpec(EngineeringValue value);
[[nodiscard]] std::optional<EngineeringValue> valueFromKey(QStringView key);
// Whether a field with the value's decimals shows both as the same number.
[[nodiscard]] bool showsTheSame(EngineeringValue value, double a, double b);

using EngineeringValues = QMap<EngineeringValue, double>; // only those that differ from the default
