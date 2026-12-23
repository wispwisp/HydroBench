// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/actiongate.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>

class EditorScene;
class PaletteWidget;
class Project;
class QGraphicsEllipseItem;
class QMainWindow;
class QTimer;
class QUndoStack;
class QWidget;
class RingOverlay;
class Simulation;
class Tutorial;
class TutorialPanel;

// What the tutorial works with in the main window.
struct TutorialParts
{
    Project &project;
    Simulation &simulation;
    EditorScene &scene;
    QUndoStack &undoStack;
    TutorialPanel &panel;
    PaletteWidget &palette;
    QMainWindow &window;
};

// What the rings mark: the one thing to act on next.
struct RingTargets
{
    QList<QRectF> scene; // each ring's rect on the board
    QList<QWidget *> widgets;
    QString paletteId; // "" if none
};

// Runs the embedded tutorial in the window: shows its pages on the panel, answers Back and Next,
// plays its waits out on a timer, rings what to act on next, and is the gate that lets through
// only the next expected action (ADR 0029).
class TutorialController : public QObject, public ActionGate
{
    Q_OBJECT
public:
    explicit TutorialController(const TutorialParts &parts, QObject *parent = nullptr);
    ~TutorialController() override; // the rings go with it
    // rebuilding(), goTo, the undo history emptied, the page shown, stepChanged()
    void start(int step);
    [[nodiscard]] Tutorial &tutorial();
    [[nodiscard]] QString instruction() const; // as shown now
    [[nodiscard]] QString refusal(const UserAction &action) override;
    [[nodiscard]] RingTargets ringTargets() const;
    [[nodiscard]] bool savedHere() const; // saved since this page began
    void markSaved();
    // The tutorial ends: its wait timer stops, and nothing starts it again.
    void stopWaiting();

signals:
    // Right before the project and the simulation are rebuilt to a page's start.
    void rebuilding();
    void stepChanged(int step); // after start, Back or Next moved to it
    void skipRequested();
    void finishRequested();
    void saveRequested();
    void partsListRequested();      // the tutorial panel's Parts list button, or Next on its page
    void hint(const QString &text); // for the status bar

protected:
    bool eventFilter(QObject *watched, QEvent *event) override; // the panel's LanguageChange

private:
    [[nodiscard]] QString doneInstruction() const; // the page's result, or where to go on
    void progressed();
    void refresh();  // the panel's texts and the rings, after a language change too
    void layRings(); // replaces the rings with those of ringTargets()
    void keepInView(const QRectF &area); // CanvasView::keepInView on the scene's views
    void scrollTo(QWidget *widget);      // in the scroll area it sits in, if any
    [[nodiscard]] QWidget *toolButton(const QString &action) const; // nullptr if none
    void dropGestures();
    void next();
    void pipeToolSwitched(bool on);

    TutorialParts m_parts;
    Tutorial *m_tutorial;
    QTimer *m_waitTimer; // runs a wait visibly, a step at a time
    bool m_saved = false;
    bool m_pumpPick = false; // a port is being picked for the pump
    QList<QGraphicsEllipseItem *> m_rings;
    QList<QRectF> m_ringRects;         // the scene targets the rings were laid for
    QList<QWidget *> m_ringWidgets;    // the widgets they were laid for, only compared
    QPointer<EditorScene> m_ringScene; // null once the scene, and the rings with it, are gone
    QPointer<RingOverlay> m_overlay;
};
