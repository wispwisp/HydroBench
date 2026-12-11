// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>

class ActionGate;
class Editor;
class EditorScene;
class Project;
class QComboBox;
class QLabel;
class QDockWidget;
class QMenu;
class QTimer;
class QToolBar;
class QUndoStack;
class Simulation;

// True when the default window plus a frame allowance does not fit the available screen area.
bool startsMaximized(const QSize &availableScreenSize);

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    [[nodiscard]] Project &project();
    [[nodiscard]] Simulation &simulation();
    [[nodiscard]] QUndoStack &undoStack();
    void setActionGate(ActionGate *gate); // nullptr lets every edit through

protected:
    void changeEvent(QEvent *event) override;

private:
    void retranslateUi();
    // The pipe tool's instruction while it is on, else "Ready", with no timeout.
    void showIdleMessage();

    Project *m_project = nullptr;
    Simulation *m_simulation = nullptr;
    QUndoStack *m_undoStack = nullptr;
    Editor *m_editor = nullptr;
    EditorScene *m_scene = nullptr;
    QDockWidget *m_palette = nullptr;
    QDockWidget *m_properties = nullptr;
    QMenu *m_editMenu = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QAction *m_flipAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QMenu *m_viewMenu = nullptr;
    QAction *m_fitAction = nullptr;
    QMenu *m_settingsMenu = nullptr;
    QMenu *m_themeMenu = nullptr;
    QMenu *m_languageMenu = nullptr;
    QAction *m_darkAction = nullptr;
    QAction *m_lightAction = nullptr;
    QToolBar *m_toolBar = nullptr;
    QAction *m_pipeAction = nullptr;
    QComboBox *m_newPipeSystemCombo = nullptr;
    QAction *m_flowArrowsAction = nullptr;
    QToolBar *m_simulationToolBar = nullptr;
    QLabel *m_timeLabel = nullptr;
    QAction *m_pauseAction = nullptr;
    QTimer *m_simulationTimer = nullptr;
    int m_speed = 1; // simulated seconds per second
};
