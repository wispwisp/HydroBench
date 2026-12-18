// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/engineering.h"

#include <QString>

// The engineering values' texts (ADR 0033), in the current language.
[[nodiscard]] QString valueName(EngineeringValue value); // "Inner diameter"
// With the space before it, as a field's suffix; "" for ζ and λ.
[[nodiscard]] QString valueUnit(EngineeringValue value);           // " mm"
[[nodiscard]] QString valueText(EngineeringValue value, double x); // "14.4 mm", as a field shows it
