// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QWidget>

class Editor;
class Project;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QVBoxLayout;

// The selected part's picture, name, designation, ratings, for a reducer its set point and, for a
// line part, whether it comes out for service. Or the selected joint: its fittings, the way it is
// made and the sealing of each seal.
class PropertiesPanel : public QWidget
{
    Q_OBJECT
public:
    PropertiesPanel(Project &project, Editor &editor, QWidget *parent = nullptr);
    // Each "" shows the placeholder; showing a part clears the joint, and showing a joint the part.
    void showPart(const QString &id);
    void showJoint(const QString &key);

protected:
    void changeEvent(QEvent *event) override;

private:
    struct SealRow
    {
        QLabel *label = nullptr;
        QComboBox *combo = nullptr;
    };

    void refresh(); // shows m_id or m_jointKey again, in the current language
    void refreshPart();
    void refreshJoint();
    void addSealRow();
    [[nodiscard]] QString sideName(const QString &id) const; // the designation, or the riser

    Project &m_project;
    Editor &m_editor;
    QString m_id;
    QString m_jointKey;
    QLabel *m_picture = nullptr;
    QLabel *m_name = nullptr;
    QLabel *m_designation = nullptr;
    QLabel *m_rating = nullptr;
    QLabel *m_scale = nullptr;
    QLabel *m_direction = nullptr;
    QLabel *m_setPointLabel = nullptr;
    QDoubleSpinBox *m_setPoint = nullptr;
    QLabel *m_service = nullptr;
    QLabel *m_jointTitle = nullptr;
    QLabel *m_jointFittings = nullptr;
    QLabel *m_jointNoFit = nullptr;
    QLabel *m_jointWayLabel = nullptr;
    QComboBox *m_jointWay = nullptr;
    QLabel *m_jointSealsLabel = nullptr;
    QVBoxLayout *m_sealLayout = nullptr;
    // Made when first needed and then only hidden: a refresh runs inside a combo's own signal.
    QList<SealRow> m_sealRows;
    QLabel *m_empty = nullptr;
};
