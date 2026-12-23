// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QString>
#include <QStringList>

#include <cstdint>

struct Catalog;

// What it takes to name an object in any language, also once it is gone.
struct ObjectLabel
{
    enum class Kind : std::uint8_t { None, Part, Fixture, Pipe, Joint, Riser };
    Kind kind = Kind::None;
    QString name{};  // Part: designation; Fixture, Pipe: the fixture's catalog id; Joint: side a
    QString other{}; // Joint: side b; a side is a designation or a riser's id
    int number = 0;  // Fixture, Pipe: Project::fixtureNumber()
    Line line = Line::Cold; // Pipe, Riser
    friend bool operator==(const ObjectLabel &, const ObjectLabel &) = default;
};

// Placed fixtures' ids by floor x, left to right (fixtures never overlap there).
[[nodiscard]] QStringList fixturesLeftToRight(const Project &project);
// The label of a joint the project has, without working the joint out again.
[[nodiscard]] ObjectLabel jointLabel(const Project &project, const Joint &joint);
// Kind::None if the project has no such object.
[[nodiscard]] ObjectLabel objectLabel(const Project &project, const QString &object);
// A joint's side in the current language: the designation, or "cold riser", as the properties panel
// names it.
[[nodiscard]] QString sideName(const QString &side);
// In the current language: "M1", "Kitchen mixer 2", "pipe to Kitchen mixer, cold", "joint WM1 –
// CV1" or "cold riser"; "" for Kind::None.
[[nodiscard]] QString objectName(const Catalog &catalog, const ObjectLabel &label);
// The name of the fixture a Kind::Pipe label's pipe runs to.
[[nodiscard]] QString pipeFixtureName(const Catalog &catalog, const ObjectLabel &pipe);
