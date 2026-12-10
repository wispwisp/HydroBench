// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QString>

#include <cstdint>

// What the user tries, as the action gate sees it. Selecting, viewing, language and theme never
// ask.
struct UserAction
{
    enum class Kind : std::uint8_t {
        PlacePart,
        MovePart,
        DeletePart,
        FlipPart,
        EditPart,
        EditJoint,
        Undo,
        Redo
    };
    Kind kind = Kind::PlacePart;
    QString type{};  // PlacePart: the catalog part id
    QString id{};    // MovePart, DeletePart, FlipPart, EditPart
    Spot spot{};     // PlacePart, MovePart
    QString joint{}; // EditJoint: the joint's key
};
