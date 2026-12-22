// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/eventtext.h"

#include <QHash>
#include <QList>
#include <QTimer>
#include <QWidget>

class Project;
class QPushButton;
class QTableWidget;
class Simulation;

// The log's list ("logTable": time, text) and its Clear button ("clearLogButton"). It records every
// event the simulation reports, also while it is hidden.
class EventLog : public QWidget
{
    Q_OBJECT
public:
    EventLog(const Project &project, const Simulation &simulation, QWidget *parent = nullptr);
    void clear();
    void setReplaying(bool on); // on: records nothing; off: empties the log and records again

signals:
    void objectClicked(const QString &object); // only for an object the project still has

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void append(const SimulationEvent &event);
    void relabel();
    void setLine(int row);
    void follow();

    const Project &m_project;
    QTableWidget *m_table;
    QPushButton *m_clearButton;
    QList<LogEntry> m_entries; // one per row
    // Every object's label as of the last Project::changed(), also of what is gone since: the
    // simulation hears that signal first, and Clear keeps it.
    QHash<QString, ObjectLabel> m_labels;
    QTimer m_followTimer;
    bool m_following = false; // the user was at the end when the first of the latest lines came
    bool m_wasAtEnd = true;   // when it was hidden last
    bool m_replaying = false;
};
