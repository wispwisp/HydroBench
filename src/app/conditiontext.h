// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

class Project;
class Simulation;
struct Catalog;
struct Condition;
struct Knock;
struct Leak;

// The fixture's translated type name, with its number when it has one, as the properties panel
// names it.
[[nodiscard]] QString fixtureName(const Project &project, const QString &id);
// The fitting's translated name; the id if the catalog has none.
[[nodiscard]] QString fittingName(const Catalog &catalog, const QString &id);
// "M1", "joint WM1 – CV1" or "pipe to Kitchen mixer, cold", for a list or a hint; "" if the
// object is gone.
[[nodiscard]] QString objectName(const Project &project, const QString &object);
// What the status bar says of the leak, named from the leak itself (it may have stopped); "" for a
// pour.
[[nodiscard]] QString leakText(const Project &project, const Simulation &simulation,
                               const Leak &leak);
// What the status bar says, in the current language.
[[nodiscard]] QString conditionText(const Project &project, const Simulation &simulation,
                                    const Condition &condition);
// A reset's moment: "LC1 opened MV1, MV2", the valves it opened; "" without one.
[[nodiscard]] QString reopenedText(const Project &project, const QStringList &valves,
                                   const QString &controllerId);
// The same with every motorized valve of the project.
[[nodiscard]] QString reopenedText(const Project &project, const Simulation &simulation,
                                   const QString &controllerId);
// A click on a motorized valve the controller holds.
[[nodiscard]] QString holdText(const Project &project, const QString &controllerId,
                               const QString &valveId);
// A click on the controller while the sensor is wet.
[[nodiscard]] QString stillWetText(const Project &project, const QString &sensorId);
// What the status bar says when replacing left these broken again: one at its pressure, or a list.
[[nodiscard]] QString brokeAgainText(const Project &project, const Simulation &simulation,
                                     const QStringList &objects);
// A fast closer's knock, for the status bar; "" when no line knocked.
[[nodiscard]] QString knockText(const Project &project, const Knock &knock);
