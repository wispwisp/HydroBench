// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QList>
#include <QStringList>

inline constexpr double TestPressure = 9;     // bar, 1.5 x the working pressure (ADR 0014)
inline constexpr double WorkingPressure = 6;  // bar (ADR 0014)
inline constexpr double HoldSeconds = 1800;   // s, each stage (SP 40-102-2000 cl. 8.5)
inline constexpr double StrokeLitres = 0.045; // L a stroke pumps; the unit takes this much per bar
inline constexpr double StretchShare = 0.1; // needle bars the pipes in reach hold per bar of theirs
inline constexpr double StretchSeconds = 120; // s, the stretch's time constant
inline constexpr double NeedleStep = 0.01;    // bar, the most the needle moves in one moment

// What the unit still needs before the pump can be used; each member is one check.
struct TestChecks
{
    QStringList meters;    // 1: meters still fitted (parts that count), partIds() order
    QStringList fitted;    // 2: gauges (a scale) and arrestors (softensKnock), partIds() order
    QList<PortRef> open;   // 2: ports open to the air, pumpPorts() order
    QList<Line> openLines; // 3: lines with parts not shut off from their riser, cold first
    bool plugged = false;  // 4: the outlets are plugged, or there is no fixture
    [[nodiscard]] bool ready() const
    {
        return meters.isEmpty() && fitted.isEmpty() && open.isEmpty() && openLines.isEmpty()
                && plugged;
    }
};
