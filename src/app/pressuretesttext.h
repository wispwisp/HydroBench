// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/useraction.h"

#include <QString>

class Project;
class Simulation;

// The pressure test's own refusal of the action, asked after the gate: "Release the pressure
// first", "Not ready for the test: …" or a disconnected fixture's hint; "" if none.
[[nodiscard]] QString testRefusal(const Project &project, const Simulation &simulation,
                                  const UserAction &action);
