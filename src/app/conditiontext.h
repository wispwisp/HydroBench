// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <cstdint>

class Project;
class Simulation;
struct Catalog;
struct Condition;
struct Knock;
struct Leak;
struct LeakCause;
struct ObjectLabel;
enum class LeakKind : std::uint8_t;
enum class Line : std::uint8_t;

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
// The same from the object's label and what the leak's cause was, so that it can be said later.
[[nodiscard]] QString leakText(const Catalog &catalog, const ObjectLabel &label, LeakKind kind,
                               const LeakCause &cause);
// What the status bar says, in the current language.
[[nodiscard]] QString conditionText(const Project &project, const Simulation &simulation,
                                    const Condition &condition);
// Its sentences that the log says too; parts by their designations.
[[nodiscard]] QString wetText(const QString &sensor);
[[nodiscard]] QString alarmText(const QString &controller);
[[nodiscard]] QString valvesShutText(const QString &controller, const QStringList &valves);
[[nodiscard]] QString nightText(double coldBar, double hotBar);
[[nodiscard]] QString dropText(double coldBar);
[[nodiscard]] QString backflowText(Line line);
[[nodiscard]] QString cloggedText(const QString &part);
[[nodiscard]] QString fouledText(const QString &part);
// A reset's moment: "LC1 opened MV1, MV2", the valves it opened; "" without one.
[[nodiscard]] QString reopenedText(const Project &project, const QStringList &valves,
                                   const QString &controllerId);
// The same from the designations.
[[nodiscard]] QString reopenedText(const QString &controller, const QStringList &valves);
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
// The same from the labels of the fixture and the arrestors, by object.
[[nodiscard]] QString knockText(const Catalog &catalog, const QHash<QString, ObjectLabel> &labels,
                                const Knock &knock);
