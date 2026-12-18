// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QHash>
#include <QList>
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
    QHash<QString, JointChoice> m_choices; // the joints' choices before; undo puts them back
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
    PlacedPart m_side;   // the host's side part; an empty id: none
    PlacedPart m_cap;    // the cap that goes with the last section; an empty id: none
    QList<Pipe> m_pipes; // the pipes on the section's outlets
    QHash<QString, JointChoice> m_choices; // the joints' choices before; undo puts them back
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
    QHash<QString, JointChoice> m_choices; // the joints' choices before; undo puts them back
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

class JointChoiceCommand : public QUndoCommand
{
public:
    JointChoiceCommand(Project &project, QString key, JointChoice after);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    QString m_key;
    JointChoice m_after;
    QHash<QString, JointChoice> m_before; // every stored choice, even stale ones
};

class AddFixtureCommand : public QUndoCommand
{
public:
    AddFixtureCommand(Project &project, PlacedFixture fixture);
    [[nodiscard]] QString fixtureId() const; // set by the first redo
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    PlacedFixture m_fixture; // gets its id on the first redo
};

class MoveFixtureCommand : public QUndoCommand
{
public:
    MoveFixtureCommand(Project &project, const QString &id, double x);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    QString m_id;
    double m_from;
    double m_to;
};

class RemoveFixtureCommand : public QUndoCommand
{
public:
    RemoveFixtureCommand(Project &project, const QString &id);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    PlacedFixture m_fixture;
    QList<Pipe> m_pipes; // the fixture's pipes
};

class AddPipeCommand : public QUndoCommand
{
public:
    AddPipeCommand(Project &project, Pipe pipe);
    [[nodiscard]] QString pipeId() const; // set by the first redo
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    Pipe m_pipe; // gets its id on the first redo
};

class RemovePipeCommand : public QUndoCommand
{
public:
    RemovePipeCommand(Project &project, const QString &id);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    Pipe m_pipe;
};

class UpdatePipeCommand : public QUndoCommand
{
public:
    UpdatePipeCommand(Project &project, Pipe after);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    Pipe m_before;
    Pipe m_after;
};

class OwnValuesCommand : public QUndoCommand
{
public:
    OwnValuesCommand(Project &project, QString object, EngineeringValues after);
    void undo() override;
    void redo() override;

private:
    Project &m_project;
    QString m_object;
    EngineeringValues m_before;
    EngineeringValues m_after;
};
