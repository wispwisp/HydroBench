// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"
#include "core/joints.h"
#include "core/leaks.h"
#include "core/project.h"
#include "core/simulation.h"
#include "core/useraction.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>

inline constexpr double TutorialWaitStep = 10;      // simulated s between checks of a wait
inline constexpr double TutorialMaxWait = 7200;     // simulated s; a wait still running gives up
inline constexpr double TutorialFixtureMargin = 60; // mm either side of a fixture's scripted x
inline constexpr int TutorialMaxRepeats = 30;       // strokes or releases one item may take

struct TutorialAction
{
    enum class Kind : std::uint8_t {
        Place,
        Remove,
        PlaceFixture,
        Pipe,
        Joint,
        Valve,
        Switch,
        Fault,
        Mop,
        Reset,
        NightPressure,
        PressureDrop,
        TestMode,
        Plug,
        AttachPump,
        DetachPump,
        Stroke,
        Release,
        OpenPartsList,
        Wait
    };
    enum class Until : std::uint8_t { None, Seconds, FirstHoldOver, TestDone, ControllerShut };
    Kind kind = Kind::Wait;
    bool automatic = false;        // the tutorial does it when reached; a Wait always is
    QString part;                  // Place: part id; PlaceFixture: fixture id
    std::optional<Line> line;      // Place: top of a line, first section, an end
    QString after;                 // Place: the part or section right above / left of it
    QString host;                  // Place: a side part's host
    double x = 0;                  // PlaceFixture; Place of a floor part
    QString target;                // Remove, Valve, Switch, Fault: object; AttachPump: port
    QString from, to;              // Pipe: outlet and inlet ports; Joint: its two objects
    QString system;                // Pipe: pipe id
    std::optional<FittingWay> way; // Joint
    QString nutSealing;            // Joint: sealing id for every nut seal; "" keeps them
    int outlet = 0;                // Valve: 0 the part's own, n a section's outlet-n
    bool on = true;                // Valve (open), Switch, NightPressure, PressureDrop, TestMode
    FixtureFault fault = FixtureFault::None; // Fault
    Until until = Until::None;               // Wait
    double value = 0; // Wait Seconds: s; Stroke: bar, at least; Release: bar, at most
};

struct TutorialStep
{
    QString id, title, text, result; // English, translated in context "Tutorial"; result may be ""
    bool ending = false;
    QList<TutorialAction> actions;
};

struct TutorialLoad
{
    QList<TutorialStep> steps;
    QStringList errors;
};

[[nodiscard]] TutorialLoad loadTutorial(const QByteArray &json, const Catalog &catalog);
// :/tutorial/apartment.json, loaded once; a broken script is fatal, with every error listed
[[nodiscard]] const QList<TutorialStep> &embeddedTutorial();

// What the filter says about an action: None lets it through.
struct Refusal
{
    enum class Reason : std::uint8_t {
        None,
        NotNow,
        Locked,
        Clock,
        Waiting,
        WrongPlace,
        WrongSystem
    };
    Reason reason = Reason::None;
    QString system{}; // WrongSystem: the pipe id to choose
};

// Runs a tutorial script on a project and its simulation (ADR 0007, ported from Electricity).
class Tutorial : public QObject
{
    Q_OBJECT
public:
    Tutorial(QList<TutorialStep> steps, Project &project, Simulation &simulation,
             QObject *parent = nullptr);
    [[nodiscard]] const QList<TutorialStep> &steps() const;
    // "cold:tee#2" → its part id; "cold:tee#1/side" → the side part on it;
    // "fixture:kitchen-mixer" → the fixture's id; "controller"; "" if there is none
    [[nodiscard]] QString objectId(const QString &reference) const;
    // "cold:manifold-3#1.outlet-2" → {section id, "outlet-2"}; "fixture:kitchen-mixer.hot"
    [[nodiscard]] std::optional<PortRef> portRef(const QString &reference) const;
    // the key of the joint between two objects, in either order; "" if they don't meet
    [[nodiscard]] QString jointKey(const QString &from, const QString &to) const;
    // a Place action's spot; nullopt for another kind or when a reference doesn't resolve
    [[nodiscard]] std::optional<Spot> spot(const TutorialAction &action) const;

    [[nodiscard]] int step() const; // 0-based
    // The first action of the step not yet ticked off; nullptr when the step is done.
    [[nodiscard]] const TutorialAction *nextAction() const;
    [[nodiscard]] bool isStepDone() const;
    [[nodiscard]] bool isWaiting() const; // the next action is a Wait
    // Empties the project and the simulation, replays the steps before it, runs the leading
    // automatic actions of this one. False if an action failed or a wait gave up.
    bool goTo(int step);
    bool finishStep(); // performs the rest of the step, waits included, at once
    // Runs the next action, a Wait, for up to that many simulated s in TutorialWaitStep steps;
    // false only if it gave up (TutorialMaxWait from where the wait began).
    bool runWait(double seconds);
    // Ticks off the next action when it is OpenPartsList, which only the app sees happen; true if
    // it did.
    bool partsListOpened();
    // Whether the attempt is the next action (ADR 0029).
    [[nodiscard]] Refusal check(const UserAction &action) const;
signals:
    void progressed(); // the step, its next action or its done state changed

private:
    void tick(); // ticks off what the model now shows; muted while the tutorial itself edits it
    bool tickOff();
    [[nodiscard]] bool happened(const TutorialAction &action) const;
    bool perform(const TutorialAction &action);
    bool waitFor(const TutorialAction &wait, double seconds);
    void noteWait(); // a Wait that has just become next starts counting from now
    [[nodiscard]] bool placed(const TutorialAction &action) const;
    bool performJoint(const TutorialAction &action);
    QList<TutorialStep> m_steps;
    Project &m_project;
    Simulation &m_simulation;
    int m_step = 0;
    int m_done = 0;         // actions of the step ticked off
    double m_waitStart = 0; // simulated s when the next action, a Wait, became next
    bool m_busy = false;    // the tutorial is editing the model: ticking is muted
};
