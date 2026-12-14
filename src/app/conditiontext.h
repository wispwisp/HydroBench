// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class Project;
class Simulation;
struct Condition;

// What the status bar says, in the current language.
[[nodiscard]] QString conditionText(const Project &project, const Simulation &simulation,
                                    const Condition &condition);
// A reset's moment: "LC1 opened MV1, MV2", every motorized valve of the project; "" without one.
[[nodiscard]] QString reopenedText(const Project &project, const Simulation &simulation,
                                   const QString &controllerId);
// A click on a motorized valve the controller holds.
[[nodiscard]] QString holdText(const Project &project, const QString &controllerId,
                               const QString &valveId);
// A click on the controller while the sensor is wet.
[[nodiscard]] QString stillWetText(const Project &project, const QString &sensorId);
