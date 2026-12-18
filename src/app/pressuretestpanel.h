// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>
#include <QWidget>

class Editor;
class Project;
class QCheckBox;
class QLabel;
class QPushButton;
class Simulation;

// The pressure test's checklist, the pump's controls, the stage and the result. It follows the
// simulation, the project and the language.
class PressureTestPanel : public QWidget
{
    Q_OBJECT
public:
    PressureTestPanel(Project &project, Simulation &simulation, Editor &editor,
                      QWidget *parent = nullptr);
signals:
    void attachPumpPressed(); // the gate let Attach the pump through: a port is picked next

protected:
    void changeEvent(QEvent *event) override;

private:
    struct Check
    {
        QCheckBox *box = nullptr;
        QLabel *text = nullptr;
        QLabel *detail = nullptr; // what is left, shown while unticked; none for the outlets
    };

    void refresh(); // everything again, from the simulation, in the current language
    void refreshChecks();
    void refreshPump();
    void refreshStage();
    [[nodiscard]] QString resultText() const;
    // The objects' names (a part's designation), each once, joined by ", ".
    [[nodiscard]] QString designations(const QStringList &ids) const;

    Project &m_project;
    Simulation &m_simulation;
    Editor &m_editor;
    QLabel *m_title = nullptr;
    Check m_meterCheck;
    Check m_portsCheck;
    Check m_inletsCheck;
    Check m_outletsCheck;
    QPushButton *m_plugOutlets = nullptr;
    QLabel *m_ratedBelow = nullptr;
    QPushButton *m_attachPump = nullptr;
    QLabel *m_pumpLabel = nullptr;
    QLabel *m_needle = nullptr;
    QPushButton *m_pump = nullptr;
    QPushButton *m_release = nullptr;
    QPushButton *m_detachPump = nullptr;
    QLabel *m_stage = nullptr;
    QLabel *m_timeLeft = nullptr;
    QLabel *m_result = nullptr;
};
