// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/engineering.h"

#include <QString>

#include <algorithm>
#include <array>
#include <cstddef>

namespace {

// In the enum's order: valueSpec() finds a value by its number.
constexpr std::array<ValueSpec, 18> Specs{ {
        { EngineeringValue::DayPressure, "dayPressure", 0, 16, 0.1, 1 },
        { EngineeringValue::NightPressure, "nightPressure", 0, 16, 0.1, 1 },
        { EngineeringValue::DropPressure, "dropPressure", 0, 16, 0.1, 1 },
        { EngineeringValue::RatedPressure, "ratedPressure", 1, 100, 1, 1 },
        { EngineeringValue::Loss, "loss", 0.01, 1000, 0.1, 2 },
        { EngineeringValue::OutletLoss, "outletLoss", 0.01, 1000, 0.1, 2 },
        { EngineeringValue::ClogLitres, "clogLitres", 10, 100000, 10, 0 },
        { EngineeringValue::FoulLitres, "foulLitres", 10, 100000, 10, 0 },
        { EngineeringValue::KnockShare, "knockShare", 0, 100, 5, 0 },
        { EngineeringValue::DriveTime, "driveTime", 1, 120, 1, 0 },
        { EngineeringValue::InnerDiameter, "innerDiameter", 4, 50, 0.1, 1 },
        { EngineeringValue::Friction, "friction", 0.005, 0.2, 0.001, 3 },
        { EngineeringValue::Flow, "flow", 0.5, 60, 0.1, 1 },
        { EngineeringValue::MinPressure, "minPressure", 0.1, 6, 0.01, 2 },
        { EngineeringValue::ClosingTime, "closingTime", 0, 5, 0.01, 2 },
        { EngineeringValue::TestPressure, "testPressure", 1, 25, 0.5, 1 },
        { EngineeringValue::WorkingPressure, "workingPressure", 1, 16, 0.5, 1 },
        { EngineeringValue::HoldMinutes, "holdMinutes", 1, 240, 5, 0 },
} };

} // namespace

const ValueSpec &valueSpec(EngineeringValue value)
{
    return Specs[static_cast<std::size_t>(value)];
}

std::optional<EngineeringValue> valueFromKey(QStringView key)
{
    const auto found = std::ranges::find_if(
            Specs, [&](const ValueSpec &spec) { return key == QLatin1StringView(spec.key); });
    return found != Specs.end() ? std::optional(found->value) : std::nullopt;
}

bool showsTheSame(EngineeringValue value, double a, double b)
{
    const int decimals = valueSpec(value).decimals;
    return QString::number(a, 'f', decimals) == QString::number(b, 'f', decimals);
}
