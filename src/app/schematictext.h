// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/schematic.h"

#include <QString>

// The unit schematic's words, all in the current language.
[[nodiscard]] QString riserName(Line line); // "Cold riser"
[[nodiscard]] QString lineName(Line line);  // "Cold line"
// The catalog name; with a set point, the part's own too: "Pressure reducer, 3.0 bar". "" for an
// unknown id.
[[nodiscard]] QString partName(const Project &project, const QString &id);
// "Toilet cistern (4)": the catalog name and the 1-based place in fixturesLeftToRight().
[[nodiscard]] QString schematicFixtureName(const Project &project, const QString &id);
[[nodiscard]] QString warningText(const Project &project, const SchematicWarning &warning);
[[nodiscard]] QString noWarningsText(); // "No warnings"
