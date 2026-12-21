// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

// The current language's number format, no group separators. One decimal, or two where a pressure
// is held against its limit.
[[nodiscard]] QString oneDecimal(double value);         // "3.0"
[[nodiscard]] QString pressureText(double bar);         // "3.0 bar"
[[nodiscard]] QString flowText(double litresPerMinute); // "8.9 L/min"
[[nodiscard]] QString litresText(double litres);        // "12.4 L"
[[nodiscard]] QString exactNumber(double value);        // "1.89"
[[nodiscard]] QString exactPressureText(double bar);    // "1.89 bar"
