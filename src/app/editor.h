// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/useraction.h"

#include <QObject>
#include <QString>

class ActionGate;
class QUndoStack;

// Every edit goes through here: the gate, then the model's check, then the undo stack (ADR 0018).
class Editor : public QObject
{
    Q_OBJECT
public:
    Editor(Project &project, QUndoStack &undoStack, QObject *parent = nullptr);
    void setActionGate(ActionGate *gate); // nullptr lets everything through
    bool place(const QString &type, const Spot &spot);
    bool move(const QString &id, const Spot &to);
    bool remove(const QString &id);
    // These two return false without asking the gate when they would change nothing (ADR 0018).
    bool flip(const QString &id);                    // toggles flipped
    bool setSetPoint(const QString &id, double bar); // no command if unchanged
    bool setJointWay(const QString &key,
                     FittingWay way); // the joint's seals go back to their defaults
    bool setSealing(const QString &key, int seal, const QString &sealing);
    bool undo();
    bool redo();
    void refuse(Placement reason); // emits hint(placementHint(reason))
    [[nodiscard]] static QString placementHint(Placement reason);
    [[nodiscard]] Project &project() const;
signals:
    void hint(const QString &text); // why an edit was refused

private:
    // Asks the gate; on a refusal emits its text and returns false.
    bool allowed(const UserAction &action);

    Project &m_project;
    QUndoStack &m_undoStack;
    ActionGate *m_gate = nullptr;
};
