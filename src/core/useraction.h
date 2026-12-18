// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/leaks.h"
#include "core/project.h"

#include <QString>

#include <cstdint>

// What the user tries, as the action gate sees it. Selecting, viewing, language and theme never
// ask, nor does Quit.
struct UserAction
{
    enum class Kind : std::uint8_t {
        PlacePart,
        MovePart,
        DeletePart,
        FlipPart,
        EditPart,
        EditJoint,
        PlaceFixture,
        MoveFixture,
        DeleteFixture,
        AddPipe,
        DeletePipe,
        EditPipe,
        EditValue, // id: the object, as Project::value() names it
        SetValve,
        SwitchFixture,
        SetFault,        // id: the fixture; fault
        Mop,             // id: the sensor clicked, "" for a puddle; spot.x: the click's x, or the
                         // sensor picture's centre for a sensor (it mops every stretch the
                         // picture touches)
        ResetController, // id: the controller
        NightPressure,   // on: to turn it on
        PressureDrop,    // on: to turn it on
        CleanStrainer,   // id: the strainer
        Replace,         // id: the broken object; "" for everything broken
        PressureTest,    // on: to turn the mode on
        PlugOutlets,
        AttachPump, // outlet: the port
        DetachPump,
        Stroke,
        Release,
        Undo,
        Redo,
        New,  // File > New
        Open, // File > Open… and Open Recent
        Save, // File > Save and Save As…
        Speed // a clock speed button (×1, ×10, ×60); pause never asks
    };
    Kind kind = Kind::PlacePart;
    QString type{};  // PlacePart, PlaceFixture: the catalog id; AddPipe: the pipe's system
    QString id{};    // MovePart, DeletePart, FlipPart, EditPart, MoveFixture, DeleteFixture,
                     // DeletePipe, EditPipe, SetValve, SwitchFixture, SetFault, Mop,
                     // ResetController, CleanStrainer, Replace
    Spot spot{};     // PlacePart, MovePart; PlaceFixture, MoveFixture and Mop use spot.x
    QString joint{}; // EditJoint: the joint's key
    PortRef outlet{}, inlet{}; // AddPipe; AttachPump: outlet is the port
    int valveOutlet = 0; // SetValve: 0 the part's own valve, n a manifold section's outlet-<n>
    // SetValve: to open it; SwitchFixture, NightPressure, PressureDrop, PressureTest: to turn it on
    bool on = false;
    FixtureFault fault = FixtureFault::None; // SetFault
};
