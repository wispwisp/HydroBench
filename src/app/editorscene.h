// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QGraphicsScene>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QString>

#include <cstdint>
#include <optional>

class BoardItem;
class DropsItem;
class Editor;
class JointItem;
class PartItem;
class PipeItem;
class PuddleItem;
class QAction;
class QActionGroup;
class QGraphicsEllipseItem;
class QGraphicsLineItem;
class QGraphicsPathItem;
class QMenu;
class QTimer;
class Simulation;
class TextItem;

// Print: black on white in either theme, the design without its water, with a number under each
// fixture and the set point under each reducer (F17).
enum class SceneLook : std::uint8_t { Screen, Print };

// The cabinet: the board, one item per placed part with its designation, one per fixture standing
// on the floor, one per joint and one per pipe, kept in sync with the project. Scene units are
// millimetres, with the board's top-left at (0, 0). At most one part, fixture, joint or pipe is
// selected, by a click. Parts and fixtures dragged from the palette show a preview and are placed
// through the Editor; placed ones are moved by dragging them, also through the Editor. While a part
// is dragged over a spot where it fits, the other parts make room: they show where the drop would
// put them.
class EditorScene : public QGraphicsScene
{
    Q_OBJECT
public:
    static constexpr qreal PortRingRadius = 11; // mm, the pipe tool's and the pump pick's rings

    EditorScene(Project &project, Editor &editor, Simulation &simulation, QObject *parent = nullptr,
                SceneLook look = SceneLook::Screen);
    [[nodiscard]] SceneLook look() const;
    // The board, the risers and the floor under it without its side overhang, with every fixture:
    // what Fit shows.
    [[nodiscard]] QRectF boardRect() const;
    [[nodiscard]] QString selectedPartId() const; // a part's or a fixture's id; "" if none
    // A part's or a fixture's item; nullptr if there is none.
    [[nodiscard]] const PartItem *partItem(QStringView id) const;
    void select(const QString &id); // "" clears; an id with no part or fixture is ignored
    [[nodiscard]] QString selectedJointKey() const; // "" if none
    // "" clears; a key with no joint is ignored. One thing is selected at a time: selecting a joint
    // clears the part, and selecting a part (select) clears the joint; the cleared one's signal
    // comes first, with "".
    void selectJoint(const QString &key);
    [[nodiscard]] QString selectedPipeId() const; // "" if none
    // "" clears; an id with no pipe is ignored. Like selectJoint: one thing is selected at a time.
    void selectPipe(const QString &id);
    // Off at first: a riser takes no click. Turning it off lets a selected one go.
    void setRisersSelectable(bool on);
    [[nodiscard]] QString selectedRiserId() const; // "" if none
    // "" clears; anything but a riser's id is ignored. Like selectPipe: one thing is selected at a
    // time.
    void selectRiser(const QString &id);
    // Selects the part, fixture, pipe, joint or riser, a riser only while risers are selectable,
    // as a click on it on the board does: nothing while the pipe tool is on. Anything else changes
    // nothing.
    void selectObject(const QString &object);
    void retranslate(); // riser labels, and the readings, whose units are in the UI language
    void setFlowArrowsShown(bool shown);
    [[nodiscard]] bool flowArrowsShown() const; // true at first
    // Right-clicking a part selects it and shows these; a fixture's menu adds the Fault submenu.
    void setPartContextActions(const QList<QAction *> &actions);
    // Where a part of that type centred at the point would go; nullopt with the reason (NoSidePort,
    // OffFloor or Outside; Invalid for an unknown type) when there is no spot.
    [[nodiscard]] std::optional<Spot> spotAt(const QString &type, QPointF centre,
                                             QStringView movingId = {},
                                             Placement *whyNot = nullptr) const;
    // The left edge a fixture centred at the point gets, kept on the floor.
    [[nodiscard]] double fixtureXAt(const QString &type, QPointF centre) const;
    // With the pipe tool on, a left press on a port starts or ends a pipe and does nothing else.
    void setPipeTool(bool on); // off cancels a pipe in progress; a move in progress is cancelled
    [[nodiscard]] bool pipeTool() const;
    void setPipeSystem(const QString &system); // for new pipes
    [[nodiscard]] QString pipeSystem() const;
    [[nodiscard]] std::optional<PortRef> pipeStart() const; // the pipe in progress's first port
    // What the tool asks for next, for the status bar; "" with the tool off.
    [[nodiscard]] QString pipeInstruction() const;
    // Before the design is replaced: clears the selection and cancels a move and a pipe in
    // progress; the pipe tool stays as it is.
    void dropTransientState();
    void escapePipeTool(); // cancels the pipe in progress, or else turns the tool off
    // A click at the point would switch a valve or a fixture, mop a wet sensor or a puddle, or
    // reset the controller in alarm: false with the pipe tool on, while the pump's port is picked
    // and while a part is moved.
    [[nodiscard]] bool switchAt(QPointF scenePos) const;
    // "Attach the pump": a ring at every port that takes it. A left click on one asks the gate,
    // then attaches the pump there; any other press, leaving the mode, the pipe tool and
    // dropTransientState() cancel. Turns the pipe tool off.
    void startPumpPick();
    void cancelPumpPick(); // and Esc
    // What the pick asks for, for the status bar; "" with no pick on.
    [[nodiscard]] QString pumpPickInstruction() const;

signals:
    void selectionChangedTo(const QString &id);
    void jointSelectionChangedTo(const QString &key);
    void pipeSelectionChangedTo(const QString &id);
    void riserSelectionChangedTo(const QString &id);
    void pipeToolChanged(bool on);
    void hint(const QString &text); // refusals and the controller's hints, for the status bar
    void pipeInstructionChanged();  // not sent on a language change, which changes it too
    void pumpPickChanged(bool on);

protected:
    bool event(QEvent *event) override; // the cursor leaving the canvas puts the port ring out
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragMoveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dragLeaveEvent(QGraphicsSceneDragDropEvent *event) override;
    void dropEvent(QGraphicsSceneDragDropEvent *event) override;

private:
    // Every item from the model: one changed() may move, renumber or remove many parts.
    void sync();
    // Every placed part's item at its rect in the layout, hidden if the layout lacks it; every item
    // shown where the model has it when the layout is empty. The joints hide while a part is
    // dragged or lifted.
    void placeItems(const QHash<QString, QRectF> &layout = {});
    // And the pipes, the leaks' labels and drops and the pump, unless a part is dragged over the
    // scene or lifted.
    void showJoints();
    // The print look's own texts, made anew: a number under each fixture and the set point under
    // each reducer.
    void showPrintTexts();
    // The simulation's water: handles, needles, readings, buttons, the pipes' flow, the leaks, the
    // puddles with their litres, the wet sensors and the controller's alarm; in the pressure test,
    // the plugged fixtures dimmed and their pipes capped, a failed test's leaks flagged, and the
    // pump.
    void showWater();
    void removePreview();
    [[nodiscard]] QString partAt(QPointF scenePos) const;  // the part or fixture there; "" if none
    [[nodiscard]] QString jointAt(QPointF scenePos) const; // the joint there; "" if none
    [[nodiscard]] QString pipeAt(QPointF scenePos) const;  // the pipe there; "" if none
    [[nodiscard]] bool puddleAt(QPointF scenePos) const;   // a puddle's click area is there
    [[nodiscard]] std::optional<Line> riserAt(QPointF scenePos) const; // the riser or label there
    void showContextMenu(QGraphicsSceneMouseEvent *event);
    [[nodiscard]] QString brokenSelection() const; // the selected part, pipe or joint if broken
    // Shows the part being moved, with its side part, where a release with the part centred at the
    // point would put it, and the other parts making room; tinted where it can't go, with the
    // others where the model has them; where it has no place, under the cursor. A fixture shows on
    // the floor under the point, tinted where it can't stand.
    void liftTo(QPointF centre);
    // Every item back where the model has it, and the pending click dropped: a switch, a mop or a
    // reset.
    void cancelMove();
    // The handle of the part or fixture that a click at the point would switch, -1 for a fixture's
    // button; nullopt if none.
    [[nodiscard]] std::optional<int> switchHandleAt(const QString &id, QPointF scenePos) const;
    // A click's end on a handle or button: asks the gate, then switches the valve or fixture; a
    // motorized valve the controller holds only gets a hint.
    void switchPressed(const QString &id, int handle);
    // A click's end on a wet sensor (its id) or on a puddle (""): asks the gate with the middle's
    // x, then mops [left, right].
    void mopPressed(const QString &sensorId, double left, double right);
    // A click's end on the controller: while it holds the valves, a hint if a sensor is still wet,
    // else asks the gate and resets it.
    void controllerPressed(const QString &id);
    // A part's or a fixture's picture, where the model has it.
    [[nodiscard]] QRectF modelRect(QStringView id) const;
    // The pipe tool's part of a press: a left press on a port, or a right press with a pipe in
    // progress; true if the tool took it.
    bool pressPipeTool(QGraphicsSceneMouseEvent *event);
    void clickPort(const std::optional<PortRef> &port);
    void cancelPipe(); // the tool stays on
    // The ring on the port under the cursor, red if it has a pipe; the line from the pipe in
    // progress's start to the cursor.
    void updatePipeOverlays();
    void lightPumpPorts(); // a ring on each port of pumpPorts() while picking; none otherwise
    // Any press ends the pick; a left one on a lit port attaches the pump there, through the gate.
    void pressPumpPick(QGraphicsSceneMouseEvent *event);
    // While a pump is on: its picture beside its port, away from the other line, clear of the part
    // it is on and its labels and further out until it covers no part or joint, its needle and
    // reading, and its hose to the port.
    void showPump();

    Project &m_project;
    Editor &m_editor;
    Simulation &m_simulation;
    BoardItem *m_board;
    SceneLook m_look;
    QList<TextItem *> m_printTexts;     // the print look's numbers and set points
    QHash<QString, PartItem *> m_parts; // parts and fixtures, by id
    QString m_selectedId;
    QHash<QString, JointItem *> m_joints; // by key
    QString m_selectedJoint;
    QHash<QString, PipeItem *> m_pipes; // by id
    QString m_selectedPipe;
    QString m_selectedRiser;
    bool m_risersSelectable = false;
    QHash<QString, TextItem *> m_leakLabels; // by the leak's key
    QHash<QString, DropsItem *> m_drops;     // by the leak's key
    QList<PuddleItem *> m_puddles;           // one per stretch of the floor, left to right
    QList<TextItem *> m_litres;              // each puddle's litres
    bool m_arrowsShown = true;
    QHash<QString, double> m_gaugeJump; // bar, what each part felt in the last knock
    QTimer *m_gaugeJumpTimer;           // ends the jump
    PartItem *m_preview = nullptr; // while a part or fixture is dragged from the palette over it
    QList<QAction *> m_contextActions;
    QPointer<QMenu> m_contextMenu;  // owned by the view it first showed on
    QPointer<QMenu> m_faultMenu;    // a fixture's Fault submenu, made with the context menu
    QActionGroup *m_faultActions;   // None, Burst hose, Drip: in FixtureFault's order
    QAction *m_cleanStrainerAction; // in a strainer's menu, enabled while its mesh holds dirt
    QAction *m_flushStrainerAction; // the same for a self-cleaning strainer's flushable mesh
    QAction *m_replaceAction;       // in the menu of what is broken
    QAction *m_replaceAllAction;    // there too, when two or more things are broken
    QString m_movingId;             // pressed with the left button, until the release
    bool m_lifted = false;          // dragged past the start distance
    QString m_switchId;     // the part or fixture whose handle or button the press is on, until the
                            // release
    int m_switchHandle = 0; // that handle, 0 for the part's own; -1 for a fixture's button
    // A left press on the controller or a puddle, which don't move: a click at the release, unless
    // the mouse moves past the drag distance first.
    struct StillPress
    {
        QString controllerId; // "" for a puddle
        double x = 0;         // mm, where the press was
    };
    std::optional<StillPress> m_stillPress;
    QPoint m_pressScreenPos;
    QPointF m_grabOffset; // from the part's centre to the press
    bool m_pipeTool = false;
    QString m_pipeSystem;
    std::optional<PortRef> m_pipeStart;
    QPointF m_cursor; // the last cursor position the pipe tool saw
    bool m_cursorOnCanvas = false;
    QGraphicsEllipseItem *m_portRing = nullptr;
    QGraphicsLineItem *m_pipePreview = nullptr;
    bool m_pumpPick = false;
    QList<QGraphicsEllipseItem *> m_pumpRings;
    PartItem *m_pump = nullptr; // with its hose, while a pump is on
    QGraphicsPathItem *m_pumpHose = nullptr;
};
