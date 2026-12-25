// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>

class ActionGate;
class Editor;
class EditorScene;
class PartsListPanel;
class PressureTestPanel;
class Project;
class PropertiesPanel;
class QComboBox;
class QLabel;
class QDockWidget;
class QMenu;
class QTimer;
class QToolBar;
class QUndoStack;
class ResultsPanel;
class SchematicWindow;
class Simulation;
class TutorialController;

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
    void setActionGate(ActionGate *gate);   // nullptr lets every edit through
    [[nodiscard]] QString filePath() const; // "" until the unit is saved or opened
    // Opens the file as File > Open… does, without asking about unsaved changes; false, after a
    // message, if it is missing, newer or damaged, with everything left as it was.
    bool openFile(const QString &path);
    // Starts the tutorial at the page, 0-based, on an untitled project rebuilt to that page's
    // start, with the clock paused; the tutorial is the gate until it ends.
    void startTutorial(int step);
    // The dock and the gate go; the unit stays, marked unsaved unless it was saved on the page.
    void endTutorial();
    [[nodiscard]] bool tutorialRunning() const;
    // PNG when the path ends ".png" (any case), else PDF; the file error box on failure.
    bool exportCabinetPicture(const QString &path);

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched,
                     QEvent *event) override; // the bottom docks' and schematic's close

private:
    // The file handling: saving, the title and the file's dialogs.
    bool save();   // Save As when the unit has no file yet; whether it was saved
    bool saveAs(); // asks for a file; whether it was saved
    bool saveTo(const QString &path);
    [[nodiscard]] QString projectName() const; // the file's completeBaseName(), or tr("Untitled")
    void chooseAndExportPicture(); // the dialog, then exportCabinetPicture; remembers the folder
    void printCabinet();           // QPrinter(HighResolution), A4, the orientation, QPrintDialog
    void addRecentFile(const QString &path); // puts the file at the top of Open Recent
    void rebuildRecentMenu();
    bool maybeSave(); // false if the user cancelled, or chose Save and it didn't happen
    void setFilePath(const QString &path);
    void updateTitle();
    [[nodiscard]] QString chooseFile(bool save); // "" when cancelled
    void showFileError(const QString &text);
    // The window's project, the water and the undo stack all start again from source and path.
    void takeOver(const Project &source, const QString &path);

    void retranslateUi();
    // The risers' readout and the two buttons' checked state, from the simulation.
    void updateRisers();
    // The tooltips of the Risers buttons and the pressure test's, which name the unit's pressures.
    void updatePressureToolTips();
    // The mode's button checked, and its dock shown and raised, while the simulation is in the
    // pressure test mode; the dock hidden outside it.
    void updateTestMode();
    void splitTutorialDocks(); // the tutorial's dock back to its height
    // View → Results shown while details are on; its dock shown while it is checked too, opening at
    // its own height each time.
    void updateResults();
    // Who owns the bottom corners, from which of the bottom docks are to show.
    void updateBottomCorners(bool results, bool partsList);
    // The pipe tool's instruction while it is on, else the newest condition still going, else
    // "Ready".
    [[nodiscard]] QString idleText() const;
    // Shows the idle text, with no timeout.
    void showIdleMessage();
    // Brings the idle text up to date, unless a hint is showing.
    void refreshIdleMessage();

    Project *m_project = nullptr;
    Simulation *m_simulation = nullptr;
    QUndoStack *m_undoStack = nullptr;
    Editor *m_editor = nullptr;
    EditorScene *m_scene = nullptr;
    QDockWidget *m_palette = nullptr;
    QDockWidget *m_properties = nullptr;
    PropertiesPanel *m_panel = nullptr;
    QString m_filePath;
    QMenu *m_fileMenu = nullptr;
    QAction *m_newAction = nullptr;
    QAction *m_openAction = nullptr;
    QMenu *m_recentMenu = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_saveAsAction = nullptr;
    QAction *m_exportPictureAction = nullptr;
    QAction *m_printAction = nullptr;
    QAction *m_quitAction = nullptr;
    QMenu *m_editMenu = nullptr;
    QAction *m_undoAction = nullptr;
    QAction *m_redoAction = nullptr;
    QAction *m_flipAction = nullptr;
    QAction *m_deleteAction = nullptr;
    QMenu *m_viewMenu = nullptr;
    QAction *m_fitAction = nullptr;
    QMenu *m_settingsMenu = nullptr;
    QMenu *m_themeMenu = nullptr;
    QAction *m_engineeringDetailsAction = nullptr;
    QMenu *m_languageMenu = nullptr;
    QMenu *m_helpMenu = nullptr;
    QAction *m_tutorialAction = nullptr;
    QAction *m_aboutAction = nullptr;
    QAction *m_darkAction = nullptr;
    QAction *m_lightAction = nullptr;
    QToolBar *m_toolBar = nullptr;
    QAction *m_pipeAction = nullptr;
    QComboBox *m_newPipeSystemCombo = nullptr;
    QAction *m_flowArrowsAction = nullptr;
    QToolBar *m_simulationToolBar = nullptr;
    QLabel *m_timeLabel = nullptr;
    QAction *m_pauseAction = nullptr;
    QAction *m_speed1Action = nullptr;
    QToolBar *m_riserToolBar = nullptr;
    QLabel *m_risersLabel = nullptr;
    QLabel *m_coldRiserLabel = nullptr;
    QLabel *m_hotRiserLabel = nullptr;
    QAction *m_nightPressureAction = nullptr;
    QAction *m_pressureDropAction = nullptr;
    QToolBar *m_testToolBar = nullptr;
    QAction *m_testAction = nullptr;
    QDockWidget *m_testDock = nullptr;
    PressureTestPanel *m_testPanel = nullptr;
    QDockWidget *m_resultsDock = nullptr;
    ResultsPanel *m_results = nullptr;
    QAction *m_resultsAction = nullptr;
    QDockWidget *m_partsListDock = nullptr;
    PartsListPanel *m_partsList = nullptr;
    QAction *m_partsListAction = nullptr;
    SchematicWindow *m_schematic = nullptr;
    QAction *m_schematicAction = nullptr;
    QTimer *m_simulationTimer = nullptr;
    QString m_idleText;               // what showIdleMessage() last showed
    int m_speed = 1;                  // simulated seconds per second
    QAction *m_speedAction = nullptr; // the checked speed action, or pause
    QDockWidget *m_tutorialDock = nullptr;
    TutorialController *m_tutorial = nullptr; // while the tutorial runs
};
