// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/useraction.h"

#include <QString>

class Project;
class Simulation;
struct TestSection;

// The pressure test's own refusal of the action, asked after the gate: "Release the pressure
// first", "Not ready for the test: …", a disconnected fixture's hint or "Shut the water above F1
// first"; "" if none.
[[nodiscard]] QString testRefusal(const Project &project, const Simulation &simulation,
                                  const UserAction &action);
// "above CV1", "CV1 to PRV1", "below PRV1", or "the cold line" for a line with no cut.
[[nodiscard]] QString sectionName(const Project &project, const TestSection &section, Line line);
// "pipe to Washing machine".
[[nodiscard]] QString testPipeName(const Project &project, const QString &pipeId);
// The status bar's hint when the test ends: "Pressure test on the cold line: passed".
[[nodiscard]] QString testDoneText(Line line, bool passed);
