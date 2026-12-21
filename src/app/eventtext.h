// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/objectlabel.h"
#include "core/simulationevent.h"

#include <QHash>
#include <QString>
#include <QStringList>

struct Catalog;

// An event with what names its objects, so that its line can be written once they are gone.
struct LogEntry
{
    SimulationEvent event{};
    QHash<QString, ObjectLabel> labels{}; // by object
};

// Every object the event's line names, once: valves and arrestors too.
[[nodiscard]] QStringList namedObjects(const SimulationEvent &event);
// The event's line in the current language. An object without a label has an empty name.
[[nodiscard]] QString logText(const Catalog &catalog, const LogEntry &entry);
// "0:05:02": the whole seconds passed.
[[nodiscard]] QString logTime(double seconds);
