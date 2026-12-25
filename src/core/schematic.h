// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>

struct SchematicWarning
{
    enum class Kind : std::uint8_t {
        NoStrainer,
        NoCheckValve,
        Reversed,
        NoReducer,
        NoFeed,
        Backflow,
        CrossedFeed,
        DirtReachesReducer
    };
    Kind kind = Kind::NoFeed;
    // the meter (NoStrainer, NoCheckValve), the part (Reversed, DirtReachesReducer), riserId(line)
    // (NoReducer, Backflow), the fixture (NoFeed, CrossedFeed)
    QString object;
    // NoFeed: the empty inlet, "" when none of the fixture's inlets has a pipe; CrossedFeed: the
    // inlet fed from the other line
    QString port{};
    QStringList fixtures{}; // Backflow: the fixtures fed from both lines, left to right
    friend bool operator==(const SchematicWarning &, const SchematicWarning &) = default;
};
// The design's mistakes (ADR 0037), in the drawing's order. The water plays no part.
[[nodiscard]] QList<SchematicWarning> schematicWarnings(const Project &project);
