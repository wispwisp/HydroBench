// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/schematicdrawing.h"

#include <QString>
#include <QWidget>

class Project;
class QLabel;
class QPushButton;

// The Unit schematic window (ADR 0037): Save as PDF… and Save as PNG…, the warnings, the drawing
// fitted at most twice its true size. A top-level window owned by the main window; follows every
// project change, the language and the theme.
class SchematicWindow : public QWidget
{
    Q_OBJECT
public:
    explicit SchematicWindow(const Project &project, QWidget *parent = nullptr);
    void setProjectName(const QString &name); // "" while untitled
    [[nodiscard]] const SchematicDrawing &drawing() const;
    bool savePdf(const QString &path); // false: exportErrorBox was shown
    bool savePng(const QString &path);

protected:
    void changeEvent(QEvent *event) override; // LanguageChange, PaletteChange
    void showEvent(QShowEvent *event) override;

private:
    class View;
    void widenForDrawing();
    void retranslateUi();
    void rebuild();
    void colourWarnings();
    void chooseAndSave(bool pdf);
    [[nodiscard]] QString exportName() const; // the project's, or "Untitled"
    void showError(const QString &path, const QString &error);

    const Project &m_project;
    QString m_name;
    SchematicDrawing m_drawing;
    QPushButton *m_savePdf = nullptr;
    QPushButton *m_savePng = nullptr;
    QLabel *m_warnings = nullptr;
    View *m_view = nullptr;
    bool m_sized = false; // the opening size is set once; then it is the user's
};
