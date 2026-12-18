// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/useraction.h"

#include <QObject>
#include <QString>

class ActionGate;
class QUndoStack;
class Simulation;

// Every edit goes through here: the gate, then the model's check, then the undo stack (ADR 0018).
class Editor : public QObject
{
    Q_OBJECT
public:
    Editor(Project &project, QUndoStack &undoStack, QObject *parent = nullptr);
    void setActionGate(ActionGate *gate); // nullptr lets everything through
    // Lets the pressure test refuse after the gate (ADR 0028); nullptr: it never does.
    void setSimulation(const Simulation *simulation);
    bool place(const QString &type, const Spot &spot);
    bool move(const QString &id, const Spot &to);
    bool remove(const QString &id);
    // These four return false without asking the gate when they would change nothing (ADR 0018).
    bool flip(const QString &id);                    // toggles flipped
    bool setSetPoint(const QString &id, double bar); // no command if unchanged
    // The joint's seals go back to their defaults.
    bool setJointWay(const QString &key, FittingWay way);
    bool setSealing(const QString &key, int seal, const QString &sealing);
    bool placeFixture(const QString &type, double x);
    bool moveFixture(const QString &id, double x);
    bool removeFixture(const QString &id); // with its pipes
    // With the inlet's fixture's default length.
    bool addPipe(const PortRef &outlet, const PortRef &inlet, const QString &system);
    bool removePipe(const QString &id);
    // These two return false without asking the gate when they would change nothing.
    bool setPipeSystem(const QString &id, const QString &system);
    bool setPipeLength(const QString &id, double metres);
    // Typing the default puts the object back on it. False, without asking the gate, when a field
    // would show the same number, or the project would refuse the value.
    bool setValue(const QString &object, EngineeringValue value, double x);
    bool undo();
    bool redo();
    void refuse(Placement reason); // emits hint(placementHint(reason))
    [[nodiscard]] static QString placementHint(Placement reason);
    [[nodiscard]] static QString pipeHint(PipeCheck reason); // OutletTaken, InletTaken; else ""
    [[nodiscard]] Project &project() const;
    // Asks the gate; on a refusal emits its text and returns false. The scene asks it for valve and
    // fixture clicks, which are not edits.
    bool allowed(const UserAction &action);
signals:
    void hint(const QString &text); // why an edit was refused

private:
    Project &m_project;
    QUndoStack &m_undoStack;
    ActionGate *m_gate = nullptr;
    const Simulation *m_simulation = nullptr;
};
