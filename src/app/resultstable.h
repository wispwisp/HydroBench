// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTableWidget>
#include <QTimer>

class Project;
class Simulation;

// The results table of the unit as the simulation last solved it. An item's Qt::UserRole is its
// row's object; a group's heading has none. It is worked out only while it is visible.
class ResultsTable : public QTableWidget
{
    Q_OBJECT
public:
    ResultsTable(const Project &project, const Simulation &simulation, QWidget *parent = nullptr);

signals:
    void objectClicked(const QString &object); // a row, not a heading

protected:
    void showEvent(QShowEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    struct TableLine
    {
        QString key; // the object, or "group N" for a heading
        QStringList cells;
        int mark = 0; // a Mark
    };

    void markStale();
    void refresh();
    void retranslate();
    [[nodiscard]] QList<TableLine> lines() const;
    void insertLine(int row, const TableLine &line);
    // Sets only what differs; true if a text changed.
    bool updateLine(int row, const TableLine &line);
    [[nodiscard]] QString keyAt(int row) const;

    const Project &m_project;
    const Simulation &m_simulation;
    QTimer m_timer;
    bool m_stale = true;
};
