// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QString>
#include <QUndoCommand>

// Callers check placement() first; each command asserts its model call succeeded.

class AddPartCommand : public QUndoCommand
{
public:
    AddPartCommand(Project &project, PlacedPart part, Spot spot);
    [[nodiscard]] QString partId() const; // set by the first redo
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    PlacedPart m_part; // gets its id on the first redo
    Spot m_spot;
};

class RemovePartCommand : public QUndoCommand
{
public:
    RemovePartCommand(Project &project, const QString &id);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    PlacedPart m_part;
    Spot m_spot;
    PlacedPart m_side; // the host's side part; an empty id: none
    PlacedPart m_cap;  // the cap that goes with the last section; an empty id: none
};

class MovePartCommand : public QUndoCommand
{
public:
    MovePartCommand(Project &project, const QString &id, Spot to);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    QString m_id;
    Spot m_from;
    Spot m_to;
    PlacedPart m_cap; // the cap of the line the part leaves; put back if the move dropped it
};

class UpdatePartCommand : public QUndoCommand
{
public:
    UpdatePartCommand(Project &project, PlacedPart after);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    PlacedPart m_before;
    PlacedPart m_after;
};
