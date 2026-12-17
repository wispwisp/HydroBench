// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPalette>

#include <cstdint>

namespace Theme {

enum class Mode : std::uint8_t { Dark, Light };

QPalette darkPalette();
QPalette lightPalette();

// Sets the Fusion style first, then the mode's palette (setStyle resets the palette).
void apply(Mode mode);
// The mode last passed to apply().
Mode currentMode();

// The same in both themes.
QColor coldWaterColor();
QColor hotWaterColor();
QColor refusedColor(); // a part shown where it can't go
// The tutorial's rings: amber, with a dark edge around the widgets' rings.
QColor ringColor();
QColor ringEdgeColor();

} // namespace Theme
