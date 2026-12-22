// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class EventLog;
class Project;
class QTabWidget;
class ResultsTable;
class Simulation;

// The results table and the log in tabs ("resultsTabs"), the table in front.
class ResultsPanel : public QWidget
{
    Q_OBJECT
public:
    ResultsPanel(const Project &project, const Simulation &simulation, QWidget *parent = nullptr);
    [[nodiscard]] EventLog &log() { return *m_log; }
    // The tabs, the table's header, seven rows and its sideways scroll bar.
    [[nodiscard]] QSize sizeHint() const override;

signals:
    void objectClicked(const QString &object); // from either tab

protected:
    void changeEvent(QEvent *event) override;

private:
    void retranslate();

    QTabWidget *m_tabs;
    ResultsTable *m_table;
    EventLog *m_log;
};
