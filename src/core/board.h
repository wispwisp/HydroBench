// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The cabinet board's geometry, in millimetres (ADR 0015).
namespace Board {
inline constexpr double Width = 1160, Height = 1080;
inline constexpr double ColdAxis = 130, HotAxis = 710; // x of each line's axis
inline constexpr double RiserBottom = 40;              // risers run from y 0 to here
// Between neighbours: riser to first part, line to manifold, sections, section to cap, side port to
// side part.
inline constexpr double JointGap = 30;
inline constexpr double BottomLimit = 1060; // nothing of a line may go below it
// Right edge of a manifold with its cap; the cold one is also where the board's cold half ends.
inline constexpr double ColdManifoldLimit = 590, HotManifoldLimit = 1140;
inline constexpr double ControllerX = 920, ControllerY = 70; // the leak controller's top-left
// A sensor's or a fixture's bottom edge lies on it; the tallest fixture stands one JointGap under
// the board.
inline constexpr double FloorY = 1240;
inline constexpr double FloorLeft = -300, FloorRight = 1460;
inline constexpr double FloorBandTop = 1080,
                        FloorBandBottom = 1270; // a drop counts as "on the floor"
// How close a side-part drop (the part's centre) must be to a free side port.
inline constexpr double SideHostReach = 100;
} // namespace Board
