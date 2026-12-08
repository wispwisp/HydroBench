// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QWidget>

class Editor;
class Project;
class QDoubleSpinBox;
class QLabel;

// The selected part's picture, name, designation, ratings and, for a reducer, its set point.
class PropertiesPanel : public QWidget
{
    Q_OBJECT
public:
    PropertiesPanel(Project &project, Editor &editor, QWidget *parent = nullptr);
    void showPart(const QString &id); // "" shows the placeholder

protected:
    void changeEvent(QEvent *event) override;

private:
    void refresh(); // shows m_id again, in the current language

    Project &m_project;
    Editor &m_editor;
    QString m_id;
    QLabel *m_picture = nullptr;
    QLabel *m_name = nullptr;
    QLabel *m_designation = nullptr;
    QLabel *m_rating = nullptr;
    QLabel *m_scale = nullptr;
    QLabel *m_direction = nullptr;
    QLabel *m_setPointLabel = nullptr;
    QDoubleSpinBox *m_setPoint = nullptr;
    QLabel *m_empty = nullptr;
};
