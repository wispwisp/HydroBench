// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

// One decimal, the current language's number format, no group separators.
[[nodiscard]] QString pressureText(double bar);         // "3.0 bar"
[[nodiscard]] QString flowText(double litresPerMinute); // "8.9 L/min"
[[nodiscard]] QString litresText(double litres);        // "12.4 L"
