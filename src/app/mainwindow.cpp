// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mainwindow.h"

#include "app/aboutdialog.h"
#include "app/cabinetprint.h"
#include "app/canvasview.h"
#include "app/conditiontext.h"
#include "app/editor.h"
#include "app/editorscene.h"
#include "app/eventlog.h"
#include "app/filesuffix.h"
#include "app/language.h"
#include "app/palettewidget.h"
#include "app/partslistpanel.h"
#include "app/pressuretestpanel.h"
#include "app/pressuretesttext.h"
#include "app/propertiespanel.h"
#include "app/readings.h"
#include "app/resultspanel.h"
#include "app/schematicwindow.h"
#include "app/settings.h"
#include "app/svgpixmap.h"
#include "app/theme.h"
#include "app/tutorialcontroller.h"
#include "app/tutorialpanel.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "core/tutorial.h"
#include "core/useraction.h"

#include <QActionGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QDate>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

namespace {
constexpr QSize kDefaultSize(1280, 800);
constexpr QSize kFrameAllowance(20, 60);
constexpr int kPaletteWidth = 300;
constexpr int kPropertiesWidth = 220;
constexpr int kHintTimeout = 6000; // ms
constexpr int kTickInterval = 50;  // ms of real time between steps
constexpr int kMaxRecentFiles = 8;
constexpr int kIconSize = 20; // the toolbar's, small enough to keep the default view's scale
constexpr int kTutorialWidth = 300;
constexpr int kTutorialHeight = 420;
constexpr int kTutorialPropertiesHeight = 200;

// A panel's dock scrolls it up and down when the dock is too short for it, rather than squeezing
// its rows over each other. The dock is never narrower than the panel and its scroll bar.
class PanelScroll : public QScrollArea
{
public:
    explicit PanelScroll(QWidget *panel)
    {
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidgetResizable(true);
        setWidget(panel);
    }
    [[nodiscard]] QSize minimumSizeHint() const override
    {
        return { widget()->minimumSizeHint().width() + verticalScrollBar()->sizeHint().width(),
                 QScrollArea::minimumSizeHint().height() };
    }

protected:
    // When the panel fits again, QScrollArea gives it the bar's width at once but hides the bar
    // only back in the event loop. Until then the bar would lie over the panel's right edge, so
    // hide it now: setting the policy, even the same one, lays out the bar and the viewport.
    bool event(QEvent *event) override
    {
        const bool handled = QScrollArea::event(event);
        if (verticalScrollBar()->isVisible() && verticalScrollBar()->maximum() == 0)
            setVerticalScrollBarPolicy(verticalScrollBarPolicy());
        return handled;
    }
    // The panel's texts change its minimum width.
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == widget() && event->type() == QEvent::LayoutRequest)
            updateGeometry();
        return QScrollArea::eventFilter(watched, event);
    }
};
} // namespace

bool startsMaximized(const QSize &availableScreenSize)
{
    const QSize needed = kDefaultSize + kFrameAllowance;
    return availableScreenSize.width() < needed.width()
            || availableScreenSize.height() < needed.height();
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(QStringLiteral("HydroBench"));

    m_project = new Project(embeddedCatalog(), this);
    m_simulation = new Simulation(*m_project, this); // before the scene: it solves first
    m_undoStack = new QUndoStack(this);
    m_editor = new Editor(*m_project, *m_undoStack, this);
    m_editor->setSimulation(m_simulation);
    m_scene = new EditorScene(*m_project, *m_editor, *m_simulation, this);
    auto *canvas = new CanvasView(m_scene, this);
    canvas->setObjectName(QStringLiteral("canvasView"));
    setCentralWidget(canvas);

    m_palette = new QDockWidget(this);
    m_palette->setObjectName(QStringLiteral("paletteDock"));
    m_palette->setFeatures(QDockWidget::DockWidgetMovable);
    m_palette->setWidget(new PaletteWidget(embeddedCatalog(), m_palette));
    addDockWidget(Qt::LeftDockWidgetArea, m_palette);
    resizeDocks({ m_palette }, { kPaletteWidth }, Qt::Horizontal);

    m_panel = new PropertiesPanel(*m_project, *m_editor);
    m_properties = new QDockWidget(this);
    m_properties->setObjectName(QStringLiteral("propertiesDock"));
    m_properties->setFeatures(QDockWidget::DockWidgetMovable);
    m_properties->setWidget(new PanelScroll(m_panel));
    addDockWidget(Qt::RightDockWidgetArea, m_properties);
    resizeDocks({ m_properties }, { kPropertiesWidth }, Qt::Horizontal);
    connect(m_scene, &EditorScene::selectionChangedTo, m_panel, &PropertiesPanel::showPart);
    connect(m_scene, &EditorScene::jointSelectionChangedTo, m_panel, &PropertiesPanel::showJoint);
    connect(m_scene, &EditorScene::pipeSelectionChangedTo, m_panel, &PropertiesPanel::showPipe);
    connect(m_scene, &EditorScene::riserSelectionChangedTo, m_panel, &PropertiesPanel::showRiser);

    m_testDock = new QDockWidget(this);
    m_testDock->setObjectName(QStringLiteral("pressureTestDock"));
    m_testDock->setFeatures(QDockWidget::DockWidgetMovable);
    m_testPanel = new PressureTestPanel(*m_project, *m_simulation, *m_editor);
    m_testDock->setWidget(new PanelScroll(m_testPanel));
    connect(m_testPanel, &PressureTestPanel::attachPumpPressed, m_scene,
            &EditorScene::startPumpPick);
    addDockWidget(Qt::RightDockWidgetArea, m_testDock);
    tabifyDockWidget(m_properties, m_testDock);
    m_testDock->hide();

    m_resultsDock = new QDockWidget(this);
    m_resultsDock->setObjectName(QStringLiteral("resultsDock"));
    m_resultsDock->setFeatures(QDockWidget::DockWidgetClosable);
    m_resultsDock->setAllowedAreas(Qt::BottomDockWidgetArea);
    // Out of the window's right-click menu: View → Results is the only way in.
    m_resultsDock->toggleViewAction()->setVisible(false);
    m_results = new ResultsPanel(*m_project, *m_simulation);
    m_resultsDock->setWidget(m_results);
    m_resultsDock->installEventFilter(this);
    addDockWidget(Qt::BottomDockWidgetArea, m_resultsDock);
    m_resultsDock->hide();
    connect(m_results, &ResultsPanel::objectClicked, m_scene, &EditorScene::selectObject);

    m_partsListDock = new QDockWidget(this);
    m_partsListDock->setObjectName(QStringLiteral("partsListDock"));
    m_partsListDock->setFeatures(QDockWidget::DockWidgetClosable);
    m_partsListDock->setAllowedAreas(Qt::BottomDockWidgetArea);
    m_partsListDock->toggleViewAction()->setVisible(false);
    m_partsList = new PartsListPanel(*m_project);
    m_partsListDock->setWidget(m_partsList);
    m_partsListDock->installEventFilter(this);
    addDockWidget(Qt::BottomDockWidgetArea, m_partsListDock);
    tabifyDockWidget(m_resultsDock, m_partsListDock);
    m_partsListDock->hide();

    m_undoAction = new QAction(this);
    m_undoAction->setObjectName(QStringLiteral("undoAction"));
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setEnabled(false);
    connect(m_undoStack, &QUndoStack::canUndoChanged, m_undoAction, &QAction::setEnabled);
    connect(m_undoAction, &QAction::triggered, m_editor, &Editor::undo);
    m_redoAction = new QAction(this);
    m_redoAction->setObjectName(QStringLiteral("redoAction"));
    m_redoAction->setShortcuts(
            { QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), QKeySequence(Qt::CTRL | Qt::Key_Y) });
    m_redoAction->setEnabled(false);
    connect(m_undoStack, &QUndoStack::canRedoChanged, m_redoAction, &QAction::setEnabled);
    connect(m_redoAction, &QAction::triggered, m_editor, &Editor::redo);

    m_flipAction = new QAction(this);
    m_flipAction->setObjectName(QStringLiteral("flipAction"));
    m_flipAction->setEnabled(false);
    connect(m_flipAction, &QAction::triggered, this,
            [this] { m_editor->flip(m_scene->selectedPartId()); });
    // A canvas shortcut, so that Delete in a text field never deletes a part (ADR 0017).
    m_deleteAction = new QAction(this);
    m_deleteAction->setObjectName(QStringLiteral("deleteAction"));
    m_deleteAction->setShortcut(QKeySequence::Delete);
    m_deleteAction->setShortcutContext(Qt::WidgetShortcut);
    m_deleteAction->setEnabled(false);
    canvas->addAction(m_deleteAction);
    connect(m_deleteAction, &QAction::triggered, this, [this] {
        if (const QString pipe = m_scene->selectedPipeId(); !pipe.isEmpty()) {
            m_editor->removePipe(pipe);
            return;
        }
        const QString id = m_scene->selectedPartId();
        if (m_project->fixture(id))
            m_editor->removeFixture(id);
        else
            m_editor->remove(id);
    });
    connect(m_scene, &EditorScene::selectionChangedTo, this, [this](const QString &id) {
        const PlacedPart *part = m_project->part(id);
        m_deleteAction->setEnabled(part || m_project->fixture(id));
        m_flipAction->setEnabled(part && m_project->catalog().part(part->type)->directional);
    });
    connect(m_scene, &EditorScene::pipeSelectionChangedTo, this, [this](const QString &id) {
        m_deleteAction->setEnabled(!id.isEmpty());
        m_flipAction->setEnabled(false);
    });
    // A riser can't be deleted or flipped.
    connect(m_scene, &EditorScene::riserSelectionChangedTo, this, [this] {
        m_deleteAction->setEnabled(false);
        m_flipAction->setEnabled(false);
    });
    m_scene->setPartContextActions({ m_flipAction, m_deleteAction });

    m_fileMenu = menuBar()->addMenu(QString());
    m_fileMenu->setObjectName(QStringLiteral("fileMenu"));
    // A shortcut set explicitly, as Windows has no standard Save As key.
    const auto addFileAction = [this](const QString &name, const QKeySequence &shortcut) {
        auto *action = m_fileMenu->addAction(QString());
        action->setObjectName(name);
        action->setShortcut(shortcut);
        return action;
    };
    m_newAction = addFileAction(QStringLiteral("newAction"), QKeySequence(Qt::CTRL | Qt::Key_N));
    m_openAction = addFileAction(QStringLiteral("openAction"), QKeySequence(Qt::CTRL | Qt::Key_O));
    m_recentMenu = m_fileMenu->addMenu(QString());
    m_recentMenu->setObjectName(QStringLiteral("recentMenu"));
    rebuildRecentMenu();
    m_fileMenu->addSeparator();
    connect(m_newAction, &QAction::triggered, this, [this] {
        if (m_editor->allowed({ .kind = UserAction::Kind::New }) && maybeSave())
            takeOver(Project(m_project->catalog()), QString());
    });
    connect(m_openAction, &QAction::triggered, this, [this] {
        if (!m_editor->allowed({ .kind = UserAction::Kind::Open }) || !maybeSave())
            return;
        const QString path = chooseFile(false);
        if (!path.isEmpty())
            openFile(path);
    });
    m_saveAction = addFileAction(QStringLiteral("saveAction"), QKeySequence(Qt::CTRL | Qt::Key_S));
    connect(m_saveAction, &QAction::triggered, this, [this] {
        if (m_editor->allowed({ .kind = UserAction::Kind::Save }))
            save();
    });
    m_saveAsAction = addFileAction(QStringLiteral("saveAsAction"),
                                   QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    connect(m_saveAsAction, &QAction::triggered, this, [this] {
        if (m_editor->allowed({ .kind = UserAction::Kind::Save }))
            saveAs();
    });
    m_fileMenu->addSeparator();
    // Neither changes the design, so neither asks the gate.
    m_exportPictureAction = addFileAction(QStringLiteral("exportPictureAction"), QKeySequence());
    connect(m_exportPictureAction, &QAction::triggered, this, &MainWindow::chooseAndExportPicture);
    m_printAction
            = addFileAction(QStringLiteral("printAction"), QKeySequence(Qt::CTRL | Qt::Key_P));
    connect(m_printAction, &QAction::triggered, this, &MainWindow::printCabinet);
    m_fileMenu->addSeparator();
    m_quitAction = addFileAction(QStringLiteral("quitAction"), QKeySequence(Qt::CTRL | Qt::Key_Q));
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);
    connect(m_undoStack, &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);

    m_editMenu = menuBar()->addMenu(QString());
    m_editMenu->setObjectName(QStringLiteral("editMenu"));
    m_editMenu->addActions({ m_undoAction, m_redoAction });
    m_editMenu->addSeparator();
    m_editMenu->addActions({ m_flipAction, m_deleteAction });

    m_fitAction = new QAction(this);
    m_fitAction->setObjectName(QStringLiteral("fitAction"));
    m_fitAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    connect(m_fitAction, &QAction::triggered, canvas, &CanvasView::fitToBoard);
    m_viewMenu = menuBar()->addMenu(QString());
    m_viewMenu->setObjectName(QStringLiteral("viewMenu"));
    m_viewMenu->addAction(m_fitAction);
    m_flowArrowsAction = new QAction(this);
    m_flowArrowsAction->setObjectName(QStringLiteral("flowArrowsAction"));
    m_flowArrowsAction->setCheckable(true);
    m_flowArrowsAction->setChecked(Settings::savedFlowArrows());
    m_scene->setFlowArrowsShown(m_flowArrowsAction->isChecked());
    connect(m_flowArrowsAction, &QAction::toggled, this, [this](bool shown) {
        m_scene->setFlowArrowsShown(shown);
        Settings::saveFlowArrows(shown);
    });
    m_viewMenu->addAction(m_flowArrowsAction);
    m_resultsAction = new QAction(this);
    m_resultsAction->setObjectName(QStringLiteral("resultsAction"));
    m_resultsAction->setCheckable(true);
    m_resultsAction->setChecked(Settings::savedResultsShown());
    connect(m_resultsAction, &QAction::toggled, this, [this](bool shown) {
        Settings::saveResultsShown(shown);
        updateResults();
    });
    m_viewMenu->addAction(m_resultsAction);
    m_partsListAction = new QAction(this);
    m_partsListAction->setObjectName(QStringLiteral("partsListAction"));
    m_partsListAction->setCheckable(true);
    connect(m_partsListAction, &QAction::toggled, this, [this](bool shown) {
        updateBottomCorners(!m_resultsDock->isHidden(), shown);
        m_partsListDock->setVisible(shown);
        if (shown) {
            m_partsListDock->raise();
            if (m_tutorial)
                m_tutorial->tutorial().partsListOpened();
        }
    });
    m_viewMenu->addAction(m_partsListAction);
    m_schematic = new SchematicWindow(*m_project, this);
    m_schematicAction = new QAction(this);
    m_schematicAction->setObjectName(QStringLiteral("schematicAction"));
    m_schematicAction->setCheckable(true);
    connect(m_schematicAction, &QAction::toggled, this, [this](bool shown) {
        if (shown) // showing alone leaves a minimised window minimised
            m_schematic->setWindowState(m_schematic->windowState() & ~Qt::WindowMinimized);
        m_schematic->setVisible(shown);
        if (shown) {
            m_schematic->raise();
            m_schematic->activateWindow();
        }
    });
    m_schematic->installEventFilter(this);
    m_viewMenu->addAction(m_schematicAction);

    m_settingsMenu = menuBar()->addMenu(QString());
    m_settingsMenu->setObjectName(QStringLiteral("settingsMenu"));
    m_themeMenu = m_settingsMenu->addMenu(QString());
    m_themeMenu->setObjectName(QStringLiteral("themeMenu"));
    auto *themeGroup = new QActionGroup(this);
    const auto addThemeAction = [&](const QString &name, Theme::Mode mode) {
        auto *action = m_themeMenu->addAction(QString());
        action->setObjectName(QStringLiteral("themeAction_%1").arg(name));
        action->setCheckable(true);
        action->setChecked(Theme::currentMode() == mode);
        themeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [mode] {
            Theme::apply(mode);
            Settings::saveTheme(mode);
        });
        return action;
    };
    m_darkAction = addThemeAction(QStringLiteral("dark"), Theme::Mode::Dark);
    m_lightAction = addThemeAction(QStringLiteral("light"), Theme::Mode::Light);
    m_engineeringDetailsAction = m_settingsMenu->addAction(QString());
    m_engineeringDetailsAction->setObjectName(QStringLiteral("engineeringDetailsAction"));
    m_engineeringDetailsAction->setCheckable(true);
    m_engineeringDetailsAction->setChecked(Settings::savedEngineeringDetails());
    m_panel->setEngineeringDetails(m_engineeringDetailsAction->isChecked());
    m_testPanel->setEngineeringDetails(m_engineeringDetailsAction->isChecked());
    m_scene->setRisersSelectable(m_engineeringDetailsAction->isChecked());
    auto *paletteTree = qobject_cast<PaletteWidget *>(m_palette->widget());
    paletteTree->setEngineeringDetails(m_engineeringDetailsAction->isChecked());
    updateResults();
    connect(m_engineeringDetailsAction, &QAction::toggled, this, [this, paletteTree](bool shown) {
        m_panel->setEngineeringDetails(shown);
        m_testPanel->setEngineeringDetails(shown);
        m_scene->setRisersSelectable(shown);
        paletteTree->setEngineeringDetails(shown);
        updateResults();
        Settings::saveEngineeringDetails(shown);
    });

    m_languageMenu = menuBar()->addMenu(QString());
    m_languageMenu->setObjectName(QStringLiteral("languageMenu"));
    auto *languageGroup = new QActionGroup(this);
    for (Language language : kAllLanguages) {
        auto *action = m_languageMenu->addAction(nativeLanguageName(language));
        action->setObjectName(QStringLiteral("languageAction_%1").arg(languageCode(language)));
        action->setCheckable(true);
        action->setChecked(currentLanguage() == language);
        languageGroup->addAction(action);
        connect(action, &QAction::triggered, this, [language] {
            installLanguage(language);
            Settings::saveLanguage(language);
        });
    }

    m_helpMenu = menuBar()->addMenu(QString());
    m_helpMenu->setObjectName(QStringLiteral("helpMenu"));
    m_tutorialAction = m_helpMenu->addAction(QString());
    m_tutorialAction->setObjectName(QStringLiteral("tutorialAction"));
    // While the tutorial runs it starts over without asking: its page is all there is to lose.
    connect(m_tutorialAction, &QAction::triggered, this, [this] {
        if (m_tutorial || maybeSave())
            startTutorial(0);
    });
    m_helpMenu->addSeparator();
    m_aboutAction = m_helpMenu->addAction(QString());
    m_aboutAction->setObjectName(QStringLiteral("aboutAction"));
    connect(m_aboutAction, &QAction::triggered, this, [this] { AboutDialog(this).exec(); });

    m_pipeAction = new QAction(this);
    m_pipeAction->setObjectName(QStringLiteral("pipeAction"));
    QIcon pipeIcon;
    for (const qreal ratio : { 1.0, 2.0 })
        pipeIcon.addPixmap(svgPixmap(QStringLiteral(":/svg/ui/pipe.svg"), kIconSize, ratio));
    m_pipeAction->setIcon(pipeIcon);
    m_pipeAction->setCheckable(true);
    connect(m_pipeAction, &QAction::toggled, m_scene, &EditorScene::setPipeTool);
    connect(m_scene, &EditorScene::pipeToolChanged, m_pipeAction, &QAction::setChecked);
    // A window shortcut, so that Esc reaches the tool wherever the focus is, on the system
    // drop-down say. Only while the tool is on, so that otherwise Esc still cancels a move.
    auto *pipeEscapeAction = new QAction(this);
    pipeEscapeAction->setObjectName(QStringLiteral("pipeEscapeAction"));
    pipeEscapeAction->setShortcut(Qt::Key_Escape);
    pipeEscapeAction->setEnabled(false);
    addAction(pipeEscapeAction);
    connect(m_scene, &EditorScene::pipeToolChanged, pipeEscapeAction, &QAction::setEnabled);
    connect(pipeEscapeAction, &QAction::triggered, m_scene, &EditorScene::escapePipeTool);
    // The same for picking the pump's port, which turns the tool off.
    auto *pumpPickEscapeAction = new QAction(this);
    pumpPickEscapeAction->setObjectName(QStringLiteral("pumpPickEscapeAction"));
    pumpPickEscapeAction->setShortcut(Qt::Key_Escape);
    pumpPickEscapeAction->setEnabled(false);
    addAction(pumpPickEscapeAction);
    connect(m_scene, &EditorScene::pumpPickChanged, pumpPickEscapeAction, &QAction::setEnabled);
    connect(pumpPickEscapeAction, &QAction::triggered, m_scene, &EditorScene::cancelPumpPick);
    m_newPipeSystemCombo = new QComboBox(this);
    m_newPipeSystemCombo->setObjectName(QStringLiteral("newPipeSystemCombo"));
    m_newPipeSystemCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    for (const PipeType &pipe : m_project->catalog().pipes)
        m_newPipeSystemCombo->addItem(QString(), pipe.id);
    m_newPipeSystemCombo->setCurrentIndex(m_newPipeSystemCombo->findData(m_scene->pipeSystem()));
    connect(m_newPipeSystemCombo, &QComboBox::activated, this, [this](int index) {
        m_scene->setPipeSystem(m_newPipeSystemCombo->itemData(index).toString());
    });
    m_toolBar = addToolBar(QString());
    m_toolBar->setObjectName(QStringLiteral("mainToolBar"));
    m_toolBar->setMovable(false);
    m_toolBar->setIconSize(QSize(kIconSize, kIconSize));
    m_toolBar->addAction(m_pipeAction);
    qobject_cast<QToolButton *>(m_toolBar->widgetForAction(m_pipeAction))
            ->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toolBar->addWidget(m_newPipeSystemCombo);

    m_simulationToolBar = addToolBar(QString());
    m_simulationToolBar->setObjectName(QStringLiteral("simulationToolBar"));
    m_simulationToolBar->setMovable(false);
    m_simulationToolBar->setIconSize(QSize(kIconSize, kIconSize));
    m_timeLabel = new QLabel(this);
    m_timeLabel->setObjectName(QStringLiteral("timeLabel"));
    m_simulationToolBar->addWidget(m_timeLabel);
    m_simulationTimer = new QTimer(this);
    m_simulationTimer->setObjectName(QStringLiteral("simulationTimer"));
    m_simulationTimer->setInterval(kTickInterval);
    connect(m_simulationTimer, &QTimer::timeout, this,
            [this] { m_simulation->step(kTickInterval / 1000.0 * m_speed); });
    auto *speedGroup = new QActionGroup(this);
    const auto addSpeedAction = [&](const QString &name, int speed) {
        auto *action = m_simulationToolBar->addAction(QString());
        action->setObjectName(name);
        action->setCheckable(true);
        speedGroup->addAction(action);
        connect(action, &QAction::toggled, this, [this, action, speed](bool checked) {
            if (!checked || action == m_speedAction) // putting back a refused change lands here
                return;
            if (speed > 0 && !m_editor->allowed({ .kind = UserAction::Kind::Speed })) {
                m_speedAction->setChecked(true);
                return;
            }
            m_speedAction = action;
            m_speed = speed;
            if (speed > 0)
                m_simulationTimer->start();
            else
                m_simulationTimer->stop();
        });
        return action;
    };
    m_pauseAction = addSpeedAction(QStringLiteral("pauseAction"), 0);
    QIcon pauseIcon;
    for (const qreal ratio : { 1.0, 2.0 })
        pauseIcon.addPixmap(svgPixmap(QStringLiteral(":/svg/ui/pause.svg"), kIconSize, ratio));
    m_pauseAction->setIcon(pauseIcon);
    for (const int speed : { 1, 10, 60 }) {
        QAction *action = addSpeedAction(QStringLiteral("speed%1Action").arg(speed), speed);
        action->setText(QStringLiteral("×%1").arg(speed)); // not translated
        action->setChecked(speed == 1);
        if (speed == 1)
            m_speed1Action = action;
    }

    m_riserToolBar = addToolBar(QString());
    m_riserToolBar->setObjectName(QStringLiteral("riserToolBar"));
    m_riserToolBar->setMovable(false);
    m_riserToolBar->setIconSize(QSize(kIconSize, kIconSize));
    const auto addRiserLabel = [&](const QString &name, const QColor &color = QColor()) {
        auto *label = new QLabel(this);
        label->setObjectName(name);
        label->setForegroundRole(QPalette::WindowText); // a toolbar's labels use ButtonText
        label->setContentsMargins(4, 0, 4, 0); // the readout's three labels run together otherwise
        if (color.isValid()) {
            QPalette palette = label->palette();
            palette.setColor(QPalette::WindowText, color);
            label->setPalette(palette);
        }
        m_riserToolBar->addWidget(label);
        return label;
    };
    m_risersLabel = addRiserLabel(QStringLiteral("risersLabel"));
    m_coldRiserLabel = addRiserLabel(QStringLiteral("coldRiserLabel"), Theme::coldWaterColor());
    m_hotRiserLabel = addRiserLabel(QStringLiteral("hotRiserLabel"), Theme::hotWaterColor());
    const auto addEventAction = [&](const QString &name, const QString &icon) {
        auto *action = m_riserToolBar->addAction(QString());
        action->setObjectName(name);
        action->setCheckable(true);
        QIcon eventIcon;
        for (const qreal ratio : { 1.0, 2.0 })
            eventIcon.addPixmap(svgPixmap(icon, kIconSize, ratio));
        action->setIcon(eventIcon);
        qobject_cast<QToolButton *>(m_riserToolBar->widgetForAction(action))
                ->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        return action;
    };
    m_nightPressureAction = addEventAction(QStringLiteral("nightPressureAction"),
                                           QStringLiteral(":/svg/ui/night-pressure.svg"));
    m_pressureDropAction = addEventAction(QStringLiteral("pressureDropAction"),
                                          QStringLiteral(":/svg/ui/pressure-drop.svg"));

    // updateRisers() sets each button to the simulation, so a refused event leaves it unchecked.
    connect(m_nightPressureAction, &QAction::triggered, this, [this] {
        const bool on = !m_simulation->isNightPressure();
        if (m_editor->allowed({ .kind = UserAction::Kind::NightPressure, .on = on }))
            m_simulation->setNightPressure(on);
        updateRisers();
    });
    connect(m_pressureDropAction, &QAction::triggered, this, [this] {
        const bool on = !m_simulation->isPressureDrop();
        if (m_editor->allowed({ .kind = UserAction::Kind::PressureDrop, .on = on }))
            m_simulation->setPressureDrop(on);
        updateRisers();
    });
    connect(m_simulation, &Simulation::solved, this, &MainWindow::updateRisers);
    connect(m_project, &Project::changed, this, &MainWindow::updatePressureToolTips);

    m_testToolBar = addToolBar(QString());
    m_testToolBar->setObjectName(QStringLiteral("pressureTestToolBar"));
    m_testToolBar->setMovable(false);
    m_testToolBar->setIconSize(QSize(kIconSize, kIconSize));
    // Its text doesn't fit the row in Kazakh beside the Risers toolbar; the tooltip names it.
    m_testToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_testAction = m_testToolBar->addAction(QString());
    m_testAction->setObjectName(QStringLiteral("pressureTestAction"));
    m_testAction->setCheckable(true);
    QIcon testIcon;
    for (const qreal ratio : { 1.0, 2.0 })
        testIcon.addPixmap(
                svgPixmap(QStringLiteral(":/svg/ui/pressure-test.svg"), kIconSize, ratio));
    m_testAction->setIcon(testIcon);
    // updateTestMode() sets the button to the simulation, so a refusal puts its check back.
    connect(m_testAction, &QAction::triggered, this, [this](bool on) {
        if (m_editor->allowed({ .kind = UserAction::Kind::PressureTest, .on = on }))
            m_simulation->setTestMode(on);
        updateTestMode();
    });
    // New and Open reset the simulation, which leaves the mode.
    connect(m_simulation, &Simulation::solved, this, &MainWindow::updateTestMode);
    connect(m_simulation, &Simulation::testDone, this, [this] {
        const TestResult result = m_simulation->testResult();
        statusBar()->showMessage(testDoneText(result.line, result.passed()), kHintTimeout);
    });

    // Hovering a menu item or a hint's timeout clears the status bar; it falls back to the idle
    // text.
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString &message) {
        if (message.isEmpty())
            showIdleMessage();
    });
    connect(m_editor, &Editor::hint, this,
            [this](const QString &text) { statusBar()->showMessage(text, kHintTimeout); });
    connect(m_scene, &EditorScene::hint, this,
            [this](const QString &text) { statusBar()->showMessage(text, kHintTimeout); });
    connect(m_scene, &EditorScene::pipeInstructionChanged, this, &MainWindow::showIdleMessage);
    connect(m_scene, &EditorScene::pumpPickChanged, this, &MainWindow::showIdleMessage);
    connect(m_simulation, &Simulation::solved, this, &MainWindow::refreshIdleMessage);
    connect(m_simulation, &Simulation::advanced, this, &MainWindow::refreshIdleMessage);
    // A hint explains the last refusal; an edit that went through makes it stale.
    connect(m_undoStack, &QUndoStack::indexChanged, statusBar(), &QStatusBar::clearMessage);

    retranslateUi();

    resize(kDefaultSize);
    if (startsMaximized(screen()->availableGeometry().size()))
        setWindowState(Qt::WindowMaximized);
}

// The commands, the editor and the scene refer to the project, which as the older child would
// otherwise be deleted first. The properties panel holds the editor and reacts to focus loss, so
// it goes before them, as do the pressure test panel, which holds the editor and the simulation,
// the results panel, which holds the project and the simulation, and the parts list and the
// schematic window, which hold the project.
MainWindow::~MainWindow()
{
    // Clearing the undo stack clears the status bar, whose idle text reads what is deleted first.
    statusBar()->disconnect(this);
    delete m_properties;
    delete m_testDock;
    delete m_resultsDock;
    delete m_partsListDock;
    delete m_schematic;
    delete m_scene;
    delete m_simulation;
    delete m_editor;
    delete m_undoStack;
}

Project &MainWindow::project()
{
    return *m_project;
}

Simulation &MainWindow::simulation()
{
    return *m_simulation;
}

QUndoStack &MainWindow::undoStack()
{
    return *m_undoStack;
}

void MainWindow::setActionGate(ActionGate *gate)
{
    m_editor->setActionGate(gate);
}

QString MainWindow::filePath() const
{
    return m_filePath;
}

// The tutorial remembers its page, so quitting it loses nothing.
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_tutorial || maybeSave())
        event->accept();
    else
        event->ignore();
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QMainWindow::changeEvent(event);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    // Only the close button closes it: details going off or the window minimised only hide it.
    if (watched == m_resultsDock && event->type() == QEvent::Close)
        m_resultsAction->setChecked(false);
    if (watched == m_partsListDock && event->type() == QEvent::Close)
        m_partsListAction->setChecked(false);
    if (watched == m_schematic && event->type() == QEvent::Close)
        m_schematicAction->setChecked(false);
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::updateRisers()
{
    m_risersLabel->setText(tr("Risers:"));
    m_coldRiserLabel->setText(
            tr("cold %1").arg(pressureText(m_simulation->riserPressure(Line::Cold))));
    m_hotRiserLabel->setText(
            tr("hot %1").arg(pressureText(m_simulation->riserPressure(Line::Hot))));
    m_nightPressureAction->setChecked(m_simulation->isNightPressure());
    m_pressureDropAction->setChecked(m_simulation->isPressureDrop());
}

void MainWindow::updatePressureToolTips()
{
    const auto pressure = [this](const QString &object, EngineeringValue value) {
        return pressureText(m_project->value(object, value));
    };
    const QString cold = pressure(riserId(Line::Cold), EngineeringValue::NightPressure);
    const QString hot = pressure(riserId(Line::Hot), EngineeringValue::NightPressure);
    m_nightPressureAction->setToolTip(
            cold == hot
                    ? tr("Raises both risers to %1, as at night when the building uses little "
                         "water.")
                              .arg(cold)
                    : tr("Raises the cold riser to %1 and the hot one to %2, as at night when the "
                         "building uses little water.")
                              .arg(cold, hot));
    m_pressureDropAction->setToolTip(
            tr("Lowers the cold riser to %1, as when the building draws a lot of cold water.")
                    .arg(pressure(riserId(Line::Cold), EngineeringValue::DropPressure)));
    m_testAction->setToolTip(QStringLiteral("%1\n%2").arg(
            m_testAction->text(),
            tr("Prepares the unit and tests it with a hand pump at %1, as plumbers do before the "
               "water goes on.")
                    .arg(pressure(pressureTestId(), EngineeringValue::TestPressure))));
}

void MainWindow::updateTestMode()
{
    const bool on = m_simulation->isTestMode();
    m_testAction->setChecked(on);
    const bool wasHidden = m_testDock->isHidden();
    // Raised only as the mode comes on, so that the Properties tab can still be picked in it.
    if (on && wasHidden) {
        m_testDock->show();
        m_testDock->raise();
    } else if (!on) {
        m_testDock->hide(); // it sends a number half-typed there, as leaving the field does
    }
    // The test's dock took its room from the tutorial's, or gave it back; a split the learner
    // dragged stays while the dock stays.
    if (m_tutorialDock && m_testDock->isHidden() != wasHidden)
        splitTutorialDocks();
}

void MainWindow::retranslateUi()
{
    m_fileMenu->setTitle(tr("File"));
    m_newAction->setText(tr("New"));
    m_openAction->setText(tr("Open…"));
    m_recentMenu->setTitle(tr("Open Recent"));
    m_saveAction->setText(tr("Save"));
    m_saveAsAction->setText(tr("Save As…"));
    m_exportPictureAction->setText(tr("Export cabinet picture…"));
    m_printAction->setText(tr("Print…"));
    m_quitAction->setText(tr("Quit"));
    updateTitle();
    m_editMenu->setTitle(tr("Edit"));
    m_undoAction->setText(tr("Undo"));
    m_redoAction->setText(tr("Redo"));
    m_flipAction->setText(tr("Flip"));
    m_deleteAction->setText(tr("Delete"));
    m_viewMenu->setTitle(tr("View"));
    m_fitAction->setText(tr("Fit to window"));
    m_flowArrowsAction->setText(tr("Show flow arrows"));
    m_resultsAction->setText(tr("Results"));
    m_partsListAction->setText(tr("Parts list"));
    m_schematicAction->setText(tr("Unit schematic"));
    m_settingsMenu->setTitle(tr("Settings"));
    m_themeMenu->setTitle(tr("Theme"));
    m_darkAction->setText(tr("Dark"));
    m_lightAction->setText(tr("Light"));
    m_engineeringDetailsAction->setText(tr("Show engineering details"));
    m_languageMenu->setTitle(tr("Language"));
    m_helpMenu->setTitle(tr("Help"));
    m_tutorialAction->setText(tr("Tutorial"));
    if (m_tutorialDock)
        m_tutorialDock->setWindowTitle(tr("Tutorial"));
    m_aboutAction->setText(tr("About HydroBench"));
    m_toolBar->setWindowTitle(tr("Tools"));
    m_simulationToolBar->setWindowTitle(tr("Simulation"));
    m_timeLabel->setText(tr("Time"));
    m_pauseAction->setText(tr("Pause"));
    m_riserToolBar->setWindowTitle(tr("Risers"));
    m_nightPressureAction->setText(tr("Night pressure"));
    m_pressureDropAction->setText(tr("Pressure drop"));
    updateRisers();
    m_testToolBar->setWindowTitle(tr("Pressure test"));
    m_testAction->setText(tr("Pressure test"));
    updatePressureToolTips();
    m_pipeAction->setText(tr("Pipe"));
    m_pipeAction->setToolTip(tr("Run pipes: click a manifold outlet, then a fixture inlet."));
    m_newPipeSystemCombo->setToolTip(tr("The system of new pipes"));
    // The combo lists the catalog's pipes in catalog order.
    const QList<PipeType> &pipes = m_project->catalog().pipes;
    for (int i = 0; i < m_newPipeSystemCombo->count(); ++i)
        m_newPipeSystemCombo->setItemText(
                i, QCoreApplication::translate("Catalog", pipes.at(i).name.toUtf8().constData()));
    m_palette->setWindowTitle(tr("Components"));
    m_properties->setWindowTitle(tr("Properties"));
    m_testDock->setWindowTitle(tr("Pressure test"));
    m_resultsDock->setWindowTitle(tr("Results"));
    m_partsListDock->setWindowTitle(tr("Parts list"));
    m_scene->retranslate();
    refreshIdleMessage();
}

QString MainWindow::idleText() const
{
    QString instruction = m_scene->pipeInstruction();
    if (instruction.isEmpty())
        instruction = m_scene->pumpPickInstruction(); // the two are never on together
    if (!instruction.isEmpty())
        return instruction;
    const QList<Condition> conditions = m_simulation->conditions();
    if (!conditions.isEmpty())
        return conditionText(*m_project, *m_simulation, conditions.last());
    return tr("Ready");
}

void MainWindow::showIdleMessage()
{
    m_idleText = idleText();
    statusBar()->showMessage(m_idleText);
}

void MainWindow::refreshIdleMessage()
{
    // A hint showing keeps its time; the idle text comes back when it ends.
    const bool idleShowing = statusBar()->currentMessage() == m_idleText;
    m_idleText = idleText();
    if (idleShowing)
        statusBar()->showMessage(m_idleText);
}

bool MainWindow::save()
{
    return m_filePath.isEmpty() ? saveAs() : saveTo(m_filePath);
}

bool MainWindow::saveAs()
{
    QString path = chooseFile(true);
    if (path.isEmpty())
        return false;
    path = withSuffix(this, path, QStringLiteral("hydro"));
    if (path.isEmpty())
        return false;
    return saveTo(path);
}

bool MainWindow::saveTo(const QString &path)
{
    m_panel->sendTypedValues(); // a value typed but not confirmed belongs in the file
    m_testPanel->sendTypedValues();
    QString error;
    if (!saveProject(path, *m_project, error)) {
        showFileError(tr("Can't save %1: %2").arg(QFileInfo(path).fileName(), error));
        return false;
    }
    m_undoStack->setClean();
    Settings::saveFileFolder(QFileInfo(path).absolutePath());
    setFilePath(path);
    addRecentFile(path);
    if (m_tutorial)
        m_tutorial->markSaved();
    return true;
}

bool MainWindow::maybeSave()
{
    // A shortcut leaves the focus in the field where a value may still be typed; it counts.
    m_panel->sendTypedValues();
    m_testPanel->sendTypedValues();
    if (m_undoStack->isClean())
        return true;
    const QString text = m_filePath.isEmpty()
            ? tr("Save changes to the new project?")
            : tr("Save changes to %1?").arg(QFileInfo(m_filePath).fileName());
    QMessageBox box(QMessageBox::Question, QStringLiteral("HydroBench"), text,
                    QMessageBox::NoButton, this);
    box.setObjectName(QStringLiteral("saveChangesBox"));
    box.setTextFormat(Qt::PlainText); // the text holds a file name
    QAbstractButton *saveButton = box.addButton(tr("Save"), QMessageBox::AcceptRole);
    saveButton->setObjectName(QStringLiteral("saveChangesSave"));
    QAbstractButton *discardButton = box.addButton(tr("Don't Save"), QMessageBox::DestructiveRole);
    discardButton->setObjectName(QStringLiteral("saveChangesDiscard"));
    QAbstractButton *cancelButton = box.addButton(tr("Cancel"), QMessageBox::RejectRole);
    cancelButton->setObjectName(QStringLiteral("saveChangesCancel"));
    box.setDefaultButton(qobject_cast<QPushButton *>(saveButton));
    box.setEscapeButton(cancelButton);
    box.exec();
    if (box.clickedButton() == saveButton)
        return save();
    return box.clickedButton() == discardButton;
}

bool MainWindow::exportCabinetPicture(const QString &path)
{
    CabinetPrint print(*m_project, projectName(), QDate::currentDate());
    const QString error = path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)
            ? print.writePng(path)
            : print.writePdf(path);
    if (!error.isEmpty())
        showFileError(tr("Can't save %1: %2").arg(QFileInfo(path).fileName(), error));
    return error.isEmpty();
}

void MainWindow::chooseAndExportPicture()
{
    const QString pdfFilter = tr("PDF files (*.pdf)");
    const QString pngFilter = tr("PNG images (*.png)");
    QFileDialog dialog(this, tr("Export cabinet picture"),
                       Settings::savedFileFolder() + QLatin1Char('/')
                               + tr("%1 - cabinet").arg(projectName()) + QStringLiteral(".pdf"));
    dialog.setObjectName(QStringLiteral("exportPictureDialog"));
    dialog.setNameFilters({ pdfFilter, pngFilter });
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    // No default suffix: it is settled below, from the typed name and the selected filter.
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString typed = dialog.selectedFiles().value(0);
    // A typed .pdf or .png decides; anything else takes the selected filter's.
    const QString typedSuffix = QFileInfo(typed).suffix().toLower();
    const QString suffix
            = typedSuffix == QStringLiteral("pdf") || typedSuffix == QStringLiteral("png")
            ? typedSuffix
            : (dialog.selectedNameFilter() == pngFilter ? QStringLiteral("png")
                                                        : QStringLiteral("pdf"));
    const QString path = withSuffix(this, typed, suffix);
    if (path.isEmpty())
        return;
    if (exportCabinetPicture(path))
        Settings::saveFileFolder(QFileInfo(path).absolutePath());
}

void MainWindow::printCabinet()
{
    CabinetPrint print(*m_project, projectName(), QDate::currentDate());
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), print.orientation(),
                                      QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter));
    printer.setDocName(tr("%1 - cabinet").arg(projectName()));
    QPrintDialog dialog(&printer, this);
    dialog.setObjectName(QStringLiteral("printDialog"));
    if (dialog.exec() == QDialog::Accepted && !print.print(printer))
        showFileError(tr("Couldn't print the cabinet."));
}

QString MainWindow::projectName() const
{
    return m_filePath.isEmpty() ? tr("Untitled") : QFileInfo(m_filePath).completeBaseName();
}

void MainWindow::setFilePath(const QString &path)
{
    m_filePath = path;
    // Not in updateTitle: that runs during teardown too, after these two are deleted.
    m_partsList->setProjectName(QFileInfo(path).completeBaseName());
    m_schematic->setProjectName(QFileInfo(path).completeBaseName());
    updateTitle();
}

// Built by hand: Qt's [*] placeholder warns when a title lacks it.
void MainWindow::updateTitle()
{
    const QString name = m_filePath.isEmpty() ? tr("Untitled") : QFileInfo(m_filePath).fileName();
    const QString star = m_undoStack->isClean() ? QString() : QStringLiteral("*");
    setWindowTitle(name + star + QStringLiteral(" — HydroBench"));
}

// The system's dialog where there is one; with the default suffix the dialog itself adds .hydro
// before it asks whether to replace a file.
QString MainWindow::chooseFile(bool save)
{
    QFileDialog dialog(this, save ? tr("Save As") : tr("Open"), Settings::savedFileFolder(),
                       tr("HydroBench projects (*.hydro)"));
    if (save) {
        dialog.setObjectName(QStringLiteral("saveDialog"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix(QStringLiteral("hydro"));
    } else {
        dialog.setObjectName(QStringLiteral("openDialog"));
        dialog.setFileMode(QFileDialog::ExistingFile);
    }
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.selectedFiles().value(0);
}

// A file that can't be opened leaves the window as it was.
bool MainWindow::openFile(const QString &path)
{
    const QString name = QFileInfo(path).fileName();
    if (!QFileInfo::exists(path)) {
        showFileError(tr("Can't find %1; it was moved or deleted.").arg(name));
        return false;
    }
    Project opened(m_project->catalog());
    switch (openProject(path, opened).status) {
    case OpenResult::Status::Opened:
        break;
    case OpenResult::Status::NewerVersion:
        showFileError(
                tr("%1 was saved by a newer version of HydroBench. Update the app to open it.")
                        .arg(name));
        return false;
    case OpenResult::Status::NotProjectFile:
    case OpenResult::Status::Refused:
        showFileError(tr("%1 is not a HydroBench project file, or it is damaged.").arg(name));
        return false;
    }
    Settings::saveFileFolder(QFileInfo(path).absolutePath());
    takeOver(opened, path);
    addRecentFile(path);
    return true;
}

// The clock is paused before the tutorial becomes the gate, which refuses the speed buttons.
void MainWindow::startTutorial(int step)
{
    m_pauseAction->setChecked(true);
    if (!m_tutorial) {
        m_tutorialDock = new QDockWidget(this);
        m_tutorialDock->setObjectName(QStringLiteral("tutorialDock"));
        m_tutorialDock->setFeatures(QDockWidget::DockWidgetMovable);
        m_tutorialDock->setWindowTitle(tr("Tutorial"));
        auto *panel = new TutorialPanel(m_tutorialDock);
        m_tutorialDock->setWidget(panel);
        addDockWidget(Qt::RightDockWidgetArea, m_tutorialDock);
        // Above Properties and the pressure test's dock. The split takes Properties out of its
        // tabs, so the test's dock goes back onto it, in front while the mode is on.
        splitDockWidget(m_tutorialDock, m_properties, Qt::Vertical);
        tabifyDockWidget(m_properties, m_testDock);
        if (m_testDock->isVisible())
            m_testDock->raise();
        m_tutorialDock->show();
        resizeDocks({ m_tutorialDock }, { kTutorialWidth }, Qt::Horizontal);
        m_tutorial = new TutorialController(
                { .project = *m_project,
                  .simulation = *m_simulation,
                  .scene = *m_scene,
                  .undoStack = *m_undoStack,
                  .panel = *panel,
                  .palette = *qobject_cast<PaletteWidget *>(m_palette->widget()),
                  .window = *this },
                this);
        // Events of the replay that follows still show in the status bar, not in the log.
        connect(m_tutorial, &TutorialController::rebuilding, this, [this] {
            m_scene->dropTransientState();
            showIdleMessage();
            m_results->log().setReplaying(true);
        });
        connect(m_tutorial, &TutorialController::skipRequested, this, [this] {
            QMessageBox box(QMessageBox::Question, QStringLiteral("HydroBench"),
                            tr("Skip the tutorial? You can start it again from Help → Tutorial."),
                            QMessageBox::Yes | QMessageBox::No, this);
            box.setObjectName(QStringLiteral("skipTutorialBox"));
            box.setDefaultButton(QMessageBox::No);
            if (box.exec() == QMessageBox::Yes)
                endTutorial();
        });
        connect(m_tutorial, &TutorialController::finishRequested, this, &MainWindow::endTutorial);
        connect(m_tutorial, &TutorialController::stepChanged, this, [this](int page) {
            Settings::saveTutorialStep(page);
            splitTutorialDocks();
            m_results->log().setReplaying(false);
        });
        // As File > Save: through the gate, which lets it through on an ending page.
        connect(m_tutorial, &TutorialController::saveRequested, m_saveAction, &QAction::trigger);
        // The list may be open already, so the toggle alone doesn't tick the page off.
        connect(m_tutorial, &TutorialController::partsListRequested, this, [this] {
            m_partsListAction->setChecked(true);
            m_partsListDock->raise();
            m_tutorial->tutorial().partsListOpened();
        });
        connect(m_tutorial, &TutorialController::hint, this,
                [this](const QString &text) { statusBar()->showMessage(text, kHintTimeout); });
    }
    Settings::saveTutorialEnded(false);
    setActionGate(m_tutorial);
    setFilePath(QString());
    m_tutorial->start(step);
}

void MainWindow::updateResults()
{
    const bool details = m_engineeringDetailsAction->isChecked();
    m_resultsAction->setVisible(details);
    const bool shown = details && m_resultsAction->isChecked();
    if (shown != m_resultsDock->isHidden())
        return;
    updateBottomCorners(shown, !m_partsListDock->isHidden());
    // Sized first: showing it lays the window out at once, at the height it had before.
    if (shown)
        resizeDocks({ m_resultsDock }, { m_resultsDock->sizeHint().height() }, Qt::Vertical);
    m_resultsDock->setVisible(shown);
    if (shown)
        m_resultsDock->raise(); // in front of the parts list's tab
}

// Results alone sits under the board only, so the side docks keep their full height. The parts
// list's columns need the window's width; without either dock the corners are Qt's own.
void MainWindow::updateBottomCorners(bool results, bool partsList)
{
    const bool underBoard = results && !partsList;
    setCorner(Qt::BottomLeftCorner, underBoard ? Qt::LeftDockWidgetArea : Qt::BottomDockWidgetArea);
    setCorner(Qt::BottomRightCorner,
              underBoard ? Qt::RightDockWidgetArea : Qt::BottomDockWidgetArea);
}

// Each page starts with the tutorial's dock at its height, above Properties and the test's dock.
void MainWindow::splitTutorialDocks()
{
    resizeDocks({ m_tutorialDock, m_properties }, { kTutorialHeight, kTutorialPropertiesHeight },
                Qt::Vertical);
}

// Called from the panel's own signals, so the controller and the dock go when control returns to
// the event loop.
void MainWindow::endTutorial()
{
    if (!m_tutorial)
        return;
    const bool saved = m_tutorial->savedHere();
    m_tutorial->stopWaiting();
    setActionGate(nullptr);
    m_tutorial->deleteLater();
    m_tutorial = nullptr;
    m_tutorialDock->deleteLater();
    m_tutorialDock = nullptr;
    m_undoStack->clear();
    const bool empty = m_project->partIds().isEmpty() && m_project->fixtures().isEmpty()
            && m_project->pipes().isEmpty();
    if (!saved && !empty)
        m_undoStack->resetClean();
    m_speed1Action->setChecked(true); // the clock runs as at launch
    Settings::saveTutorialStep(std::nullopt);
    Settings::saveTutorialEnded(true);
}

bool MainWindow::tutorialRunning() const
{
    return m_tutorial != nullptr;
}

// The selection goes first: the scene keeps items whose ids come back, and a pipe started at a port
// whose id comes back. The old water goes at Project::replaced().
void MainWindow::takeOver(const Project &source, const QString &path)
{
    m_scene->dropTransientState();
    m_project->replace(source);
    m_undoStack->clear();
    setFilePath(path);
    statusBar()->clearMessage();
}

void MainWindow::showFileError(const QString &text)
{
    QMessageBox box(QMessageBox::Warning, QStringLiteral("HydroBench"), text, QMessageBox::Ok,
                    this);
    box.setObjectName(QStringLiteral("fileErrorBox"));
    box.setTextFormat(Qt::PlainText); // the text holds a file name
    box.exec();
}

void MainWindow::addRecentFile(const QString &path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    QStringList files = Settings::savedRecentFiles();
    files.removeAll(absolute);
    files.prepend(absolute);
    while (files.size() > kMaxRecentFiles)
        files.removeLast();
    Settings::saveRecentFiles(files);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    const QStringList files = Settings::savedRecentFiles();
    for (const QString &path : files) {
        QAction *action = m_recentMenu->addAction(
                QFileInfo(path).fileName().replace(QLatin1Char('&'), QStringLiteral("&&")));
        action->setStatusTip(QDir::toNativeSeparators(path));
        connect(action, &QAction::triggered, this, [this, path] {
            if (!m_editor->allowed({ .kind = UserAction::Kind::Open }))
                return;
            // A missing file is reported and dropped from the list before any unsaved prompt.
            if (!QFileInfo::exists(path)) {
                showFileError(tr("Can't find %1; it was moved or deleted.")
                                      .arg(QFileInfo(path).fileName()));
                QStringList left = Settings::savedRecentFiles();
                left.removeAll(path);
                Settings::saveRecentFiles(left);
                rebuildRecentMenu();
                return;
            }
            if (maybeSave())
                openFile(path);
        });
    }
    m_recentMenu->setEnabled(!files.isEmpty());
}
