// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/hydraulics.h"
#include "core/leakcontroller.h"
#include "core/leaks.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/simulationevent.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

inline constexpr double MinShownFlow = 0.05; // L/min: a smaller flow shows as none
inline constexpr double WaveSpeed = 480;     // m/s, a knock's wave in the unit's pipes
inline constexpr double MeshStepShare = 0.1; // the open share one step takes away
inline constexpr double MinOpenShare = 0.1;  // a mesh never closes further (after 9 steps)
inline constexpr double CloggedShare = 0.5;  // from this open share down, a mesh is clogged

// bar: below it at both its ports, a part's water is off (Simulation::isWaterOff()).
inline constexpr double WaterOffPressure = 0.05;

// bar: Joukowsky's ρ·a·Δv, Δv the flow drop in L/min over the area of a bore of innerMm.
[[nodiscard]] double knockSpike(double flowDrop, double innerMm);
// What a close of that many s leaves of the spike in a pipe of that length: min(1, 2L/(a·t)),
// Michaud's estimate (ADR 0014); 1 at 0 s.
[[nodiscard]] double closingShare(double lengthM, double seconds);
[[nodiscard]] int outletNumber(QStringView port); // n of "outlet-<n>", else 0

// A running fixture against its minimum, both as shown, to two decimals.
enum class Supply : std::uint8_t { Off, Enough, Weak, NoWater };

struct Pour
{
    QString id;      // the part
    QString port;    // its open port, by catalog name
    double flow = 0; // L/min out of it
    friend bool operator==(const Pour &, const Pour &) = default;
};

struct Condition // something still going that the status bar names
{
    enum class Kind : std::uint8_t {
        Leak,
        WetSensor,
        Alarm,
        ValvesShut,
        NightPressure,
        PressureDrop,
        Backflow,
        Clogged,
        Fouled
    };
    Kind kind = Kind::Leak;
    QString key; // Leak: the leak's key; WetSensor: the sensor's id; Backflow: the riser's id;
                 // Clogged, Fouled: the part's id; NightPressure, PressureDrop: empty; else the
                 // controller's id
    friend bool operator==(const Condition &, const Condition &) = default;
};

// The live water of a project (ADR 0023, 0024): valve and fixture settings, fixture faults, the
// controllers' alarms, cistern tanks, meter counts, each mesh's dirt and each fouling part's dirty
// litres by object id, and what broke above its rating by how it is made, kept after the object is
// removed so that an undo brings them back, the latest solve, and the puddles on the floor. Solves
// after every Project::changed() and every setting that changes; meters, tanks, dirt and puddles
// grow only with step(), and only mop() takes puddles away. At Project::replaced() all of it is
// forgotten, so that the new unit starts whole.
class Simulation : public QObject
{
    Q_OBJECT
public:
    explicit Simulation(const Project &project, QObject *parent = nullptr);
    // What the network uses, the unit's value: the drop's, else the night's, else the day's.
    [[nodiscard]] double riserPressure(Line line) const;
    // Both risers at their night pressure; false if unchanged. Solves.
    bool setNightPressure(bool on);
    [[nodiscard]] bool isNightPressure() const;
    // The cold riser at its drop pressure, even over the night; false if unchanged. Solves.
    bool setPressureDrop(bool on);
    [[nodiscard]] bool isPressureDrop() const;
    // L/min from the riser into the unit; below 0 when water goes back into it; 0 without a part
    // on the riser.
    [[nodiscard]] double riserFlow(Line line) const;
    // Outlet 0 is the valve of a part whose type has one, n the valve on a manifold section's
    // outlet-<n>.
    [[nodiscard]] bool hasValve(QStringView id, int outlet = 0) const;
    [[nodiscard]] bool isOpen(QStringView id, int outlet = 0) const; // false without a valve
    // False if no such valve, unchanged, or a motorized valve while holdsValves().
    bool setOpen(const QString &id, int outlet, bool open);
    [[nodiscard]] bool isOn(QStringView fixtureId) const; // running; a cistern while it fills
    // On flushes a full cistern; a cistern refuses anything else. False if unchanged, or not a
    // fixture of the project. Off on a running fast closer knocks its lines (lastKnock()).
    bool setOn(const QString &fixtureId, bool on);
    [[nodiscard]] const Knock &lastKnock() const;
    [[nodiscard]] double
    tankLevel(QStringView fixtureId) const; // L, full until flushed; 0: no tank
    [[nodiscard]] double pressure(QStringView id, QStringView port) const; // bar; 0 if dry
    [[nodiscard]] double gaugeReading(QStringView gaugeId) const; // bar at its port; 0: not a gauge
    [[nodiscard]] double partFlow(QStringView id) const;          // L/min from "in" to "out"
    [[nodiscard]] double pipeFlow(QStringView pipeId) const;      // L/min from outlet to inlet
    [[nodiscard]] double fixtureFlow(QStringView fixtureId) const; // L/min out of it
    // Off while the fixture doesn't run.
    [[nodiscard]] Supply supply(QStringView fixtureId) const;
    // L/min into a manifold section at its left end: what goes on to the next section, out through
    // its outlets, and out of its own damage.
    [[nodiscard]] double sectionFlow(QStringView sectionId) const;
    [[nodiscard]] QList<Pour> pours() const; // at least MinShownFlow; partIds() order, then ports'
    // On a fixture of the project; false if not one or unchanged. Solves.
    bool setFault(const QString &fixtureId, FixtureFault fault);
    [[nodiscard]] FixtureFault fault(QStringView fixtureId) const; // None if never set
    // What broke the object (a part's or pipe's id, a joint's key) as it is made now; none: whole.
    [[nodiscard]] std::optional<Break> breakOf(const QString &object) const;
    // The unit's broken objects, flowing or not: joints in joints()' order, then pipes in pipes()'
    // order, then parts in partIds()' order.
    [[nodiscard]] QStringList broken() const;
    [[nodiscard]] double
    damagePressure(QStringView partId) const; // bar it was damaged at; 0: whole
    // Every leak with at least LeakingFlow: pours in pours()' order, then joints sealed wrong in
    // joints()' order, fixture faults in fixtures()' order, what is broken in broken()'s order.
    [[nodiscard]] QList<Leak> leaks() const;
    // Why it leaks, as things are now; nothing for a pour.
    [[nodiscard]] LeakCause causeOf(const Leak &leak) const;
    [[nodiscard]] const QList<Puddle> &puddles() const;   // in the order they formed
    [[nodiscard]] QList<Stretch> floor() const;           // stretches(puddles())
    [[nodiscard]] bool isWet(QStringView sensorId) const; // a puddle reaches its picture's width
    [[nodiscard]] QStringList wetSensors() const;         // in sensors()' order
    // Mops up every stretch overlapping [left, right], mm; false if none. Emits advanced() when
    // true.
    bool mop(double left, double right);
    [[nodiscard]] AlarmState alarmState() const; // Watching without a controller
    // s until the last motorized valve has shut, each in its own time from the alarm; without one,
    // until the catalog's drive time has passed. Infinity unless closing.
    [[nodiscard]] double driveTimeLeft() const;
    [[nodiscard]] bool holdsValves() const;               // a controller is placed and not watching
    [[nodiscard]] bool isMotorized(QStringView id) const; // a part whose type has a driveTime
    [[nodiscard]] QStringList motorizedValves() const;    // in partIds() order
    // The motorized valves a reset would open now: every one once the alarm is Shut, those it has
    // already shut during the drive, none while watching.
    [[nodiscard]] QStringList valvesToReopen() const;
    // Goes back to watching, opens valvesToReopen() and solves. A reset during the drive cancels
    // it. false without a controller, while watching, or with a sensor wet.
    bool resetController();
    // Oldest first, so the newest still going is last; pours are not conditions. Conditions that
    // start together keep this order: leaks in leaks()' order, wet sensors, the alarm, the valves
    // shut, night pressure, pressure drop, backflow cold then hot, clogged parts in partIds()'
    // order, then fouled parts in partIds()' order.
    [[nodiscard]] QList<Condition> conditions() const;
    [[nodiscard]] double meterLitres(QStringView meterId) const; // along its arrow
    // The first part from the riser down whose type has a mesh: it catches the riser's dirt; ""
    // if none.
    [[nodiscard]] QString catcher(Line line) const;
    [[nodiscard]] double caught(QStringView partId) const; // L of water whose dirt its mesh holds
    // 1 for a clean mesh or a part without one, down to MinOpenShare.
    [[nodiscard]] double openShare(QStringView partId) const;
    // A line part with no part whose type has a mesh above it on its line: the riser's dirt gets to
    // it.
    [[nodiscard]] bool dirtReaches(QStringView partId) const;
    [[nodiscard]] double fouling(QStringView partId) const; // L of dirty water down through it
    // Its type fouls and its fouling has reached its FoulLitres: it no longer holds its setting.
    [[nodiscard]] bool isFouled(QStringView partId) const;
    // Both its "in" and "out" below WaterOffPressure: shut off and drained, or dry.
    [[nodiscard]] bool isWaterOff(QStringView partId) const;
    // False unless a placed part's mesh holds dirt and is Flushable, or Cleanable with its water
    // off (isWaterOff()); then it is clean. Solves.
    bool cleanStrainer(const QString &id);
    // A new one is whole: a mesh or a fouled part clean, a meter at 0; valves stay. Drops the test,
    // solves. False unless the object is in broken().
    bool replaceBroken(const QString &object);
    bool replaceAllBroken(); // false if nothing is broken
    // The pressure test's mode (ADR 0028); false if unchanged. Turning it off takes the pump off
    // with its water, reconnects the fixtures (all off) and drops the test. Solves.
    bool setTestMode(bool on);
    [[nodiscard]] bool isTestMode() const;
    // In the mode: switches every running fixture off without a knock. Until the mode is left no
    // fixture runs, whether placed before or after, a fault on one adds no opening, a mixer joins
    // nothing and a cistern keeps its level. False outside the mode or when plugged. Solves.
    bool plugOutlets();
    [[nodiscard]] bool isPlugged() const;
    // Every port of a placed part that nothing is screwed onto, as build() finds pours: partIds()
    // order, then the type's ports. The pump's own port is included.
    [[nodiscard]] QList<PortRef> pumpPorts() const;
    // False outside the mode, with a pump on, or for a port not in pumpPorts(). Solves.
    bool attachPump(const PortRef &port);
    // False without a pump. Its water goes with it and the test is dropped. Solves.
    bool detachPump();
    [[nodiscard]] std::optional<PortRef> pump() const;
    // The line of the pump's part (a side part's host's); Cold without a pump.
    [[nodiscard]] Line pumpLine() const;
    // One stroke: the needle 1 bar up. False without a pump, while it doesn't feed its line (on,
    // the outlets plugged, the line's first valve shut and the pump below it) or with a check
    // unticked. At stage None or Done it clears the record and starts Pumping. Solves.
    bool stroke();
    // Lets 1 bar out; at 1e-9 or less lets everything out, the pipes' stretch too. False unless
    // holdsPressure(). Solves.
    bool release();
    // bar: what the pump holds while it feeds, else the latest pressure at its port; 0 without one.
    [[nodiscard]] double needle() const;
    [[nodiscard]] bool holdsPressure() const; // the pump feeds with the needle above 0
    // Dropped back to None, with the record, by a Project::changed(), a solve with a check
    // unticked, the pump attached or taken off, leaving the mode and reset().
    [[nodiscard]] TestStage testStage() const;
    [[nodiscard]] double stageTimeLeft() const; // s left in Holding or Working; else 0
    // What the running or finished test recorded on the pump's line; before a stroke every section
    // holds 0 and every part and pipe is untested. A default one without a pump.
    [[nodiscard]] TestResult testResult() const;
    // What the pump at that many bar would press strictly above its rating, joint keys, pipe ids
    // and part ids in broken()'s order, from a separate solve that damages nothing. Empty unless
    // the pump feeds.
    [[nodiscard]] QStringList ratedBelow(double bar) const;
    // With a pump attached the checks cover only its line (the plugged outlets stay global).
    [[nodiscard]] TestChecks testChecks() const;
    // Whether opening this valve would untick a check: a line's first valve from the riser, a valve
    // whose out is free, or a manifold outlet's valve with no pipe on it, the last two unless the
    // pump is on that port. With a pump attached, only on its line.
    [[nodiscard]] bool guardsTest(QStringView id, int outlet = 0) const;
    // Back to the starting state, as on launch (the test mode too): every valve, fixture, fault,
    // damage, tank, meter, mesh's dirt, fouling, puddle, controller alarm, condition and the last
    // knock forgotten, no event on, time 0. The unit's own pressures stay. Solves.
    void reset();
    [[nodiscard]] double elapsed() const;           // simulated s
    [[nodiscard]] bool isSettled() const;           // the latest solve's
    [[nodiscard]] const Network &network() const;   // the latest solve's
    [[nodiscard]] const Solution &solution() const; // the latest solve's
    void step(double seconds);                      // simulated s
signals:
    // Each thing that happened, in order, with its moment's time and numbers: an action before what
    // it causes, what ended before what started. Before the solved() or advanced() of the same
    // change.
    void logged(const SimulationEvent &event);
    void solved();   // after every solve
    void advanced(); // after a step that didn't solve, and after a mop
    void testDone(); // after the solve at which stage 2 ended, after its solved()

private:
    // A network built from the project and the settings, with where each port and object is in it.
    struct Built
    {
        struct Opening // where water can leave for the open air
        {
            Leak leak;       // its flow is the solution's
            int element = 0; // its element to the open air
        };
        struct Breakable // a joint with fittings, a pipe, or a part with a rating
        {
            LeakKind kind = LeakKind::Damage; // of its leak once it is broken
            QString object;                   // the joint's key, the pipe's or part's id
            QString made;                     // how the object is made now: its key in m_damage
            double rated = 0;                 // bar
            QList<int> nodes; // where water presses it; broken, it leaks at the first
        };
        Network network;
        QHash<QString, int> nodes;               // by "<id>/<port>"
        QHash<QString, int> elements;            // by part, pipe or fixture id
        QList<Opening> openings;                 // in leaks()' order
        QList<Breakable> breakables;             // in broken()'s order
        std::array<int, 2> riserNodes{ -1, -1 }; // each riser's source node, by Line; -1: none
        int pumpNode = -1; // the pump's source node while it feeds; -1 otherwise
    };
    struct Problem // something wrong now, for the log
    {
        SimulationEvent::Kind kind = SimulationEvent::Kind::LeakStarted; // the one of its start
        QString object;
        QString key{};  // LeakStarted, PourStarted: the leak's, as an object can have several
        int outlet = 0; // PourStarted: n of "outlet-<n>", else 0
        [[nodiscard]] bool isBreak() const; // the object is broken, or leaks because it is
        friend bool operator==(const Problem &, const Problem &) = default;
    };
    [[nodiscard]] Built build() const;
    void forget(); // everything live, as reset() says, without a solve
    // settle(), testWatch() and announce(), then testDone() if the test has just ended. Timed: at a
    // step's moment.
    void solve(bool timed = false);
    void settle();   // builds and solves until nothing whole goes above its rating
    void announce(); // warns if the latest solve didn't settle, watch() and emits solved()
    // The first valve from the riser of a line's parts; "" if none.
    [[nodiscard]] QString firstValve(Line line) const;
    // Whether the pump sits below the first valve of its line: on its out, after it in the line,
    // on a side part of such a part, or on the manifold.
    [[nodiscard]] bool isBelowFirstValve() const;
    // Whether the pump feeds its line: on it, the outlets plugged (or no fixture to plug), the
    // line's first valve shut and the pump below it.
    [[nodiscard]] bool feeds() const;
    // The nodes the latest network's elements link to the pump's node (either way, any state) at
    // above 1e-9 bar; empty while it doesn't feed.
    [[nodiscard]] QSet<int> pumpReach() const;
    // L/min out of the pump's node; 0 while it doesn't feed.
    [[nodiscard]] double pumpFlow() const;
    // The parts a test of the line covers: its line parts with their side parts, its manifold
    // sections and its end, in partIds() order.
    [[nodiscard]] QStringList testParts(Line line) const;
    // After a solve: drops the test if a check is unticked, else records what the pump's water
    // reached and moves the stages on. True when it has just reached Done. Time alone unticks no
    // check (in a step the controller only shuts valves), so a timed solve skips the checks.
    bool testWatch(bool timed);
    void dropTest(); // stage None, the record cleared; logged if the test hadn't ended
    void makeNew(const Built::Breakable &item); // forgets its damage, its litres and its dirt
    // Drops the test and takes the pump off if its port is gone, then solves.
    void onProjectChanged();
    // The parts a knock on the line reaches, from the manifold up, each with the port it comes in
    // by.
    [[nodiscard]] QList<std::pair<QString, QString>> knockReach(Line line) const;
    // bar, the latest solve's, at the item's most pressed node.
    [[nodiscard]] double highestPressure(const Built::Breakable &item) const;
    // Breaks the item if it is whole and that pressure is above its rating; true if it broke.
    bool press(const Built::Breakable &item, double bar);
    // Whether the knock reaches a joint (between two parts that felt it) or a pipe (of its line,
    // its outlet open).
    [[nodiscard]] bool knockReaches(const Built::Breakable &item, const LineKnock &hit) const;
    // Works out lastKnock() of the fast closer just shut from its pipes' flows before the shut, by
    // pipe id, and the latest solve's; damages what it breaks and settles again if any.
    void knock(const QString &fixtureId, const QHash<QString, double> &before);
    [[nodiscard]] const PartType *partType(QStringView id) const; // nullptr if not a part
    [[nodiscard]] double elementFlow(QStringView object) const;   // 0 without an element
    // The placed controller's alarm, made when first needed; nullptr without a controller.
    LeakController *placedController();
    // The placed controller's alarm; a watching one without a controller.
    [[nodiscard]] LeakController alarm() const;
    // s from the alarm until the last motorized valve has shut; the catalog's without one.
    [[nodiscard]] double driveTime() const;
    // Runs the placed controller's drive on by that many s, by the valves and their times as they
    // are now, and shuts those whose time has passed. True if one shut or the drive ended.
    bool drive(double seconds);
    // The placed controller sees whether any sensor is wet; then the conditions are worked out, the
    // problems that ended and started are logged, and what was logged is emitted.
    void watch();
    // simulationlog.cpp. Each stamps the time and queues the event for the next watch(). A problem
    // whose end the event's own line says is taken off m_problems, so that it has no other line,
    // and starts again if it is still there.
    void log(SimulationEvent event);
    void logRisers(SimulationEvent::Kind kind); // with the pressures the risers have now
    void logTest(SimulationEvent::Kind kind, double bar = 0); // on the test's line
    void emitLogged();                                        // empties the queue
    // Logs what differs from m_problems, first what ended, then what started, and keeps the new
    // ones. Takes the conditions going now.
    void logProblems(const QList<Condition> &going);
    // Leaks, pours, what is broken, wet sensors, the alarm, backflow, clogged meshes, fouled parts,
    // then weak and dry fixtures.
    [[nodiscard]] QList<Problem> problems(const QList<Condition> &going) const;
    [[nodiscard]] SimulationEvent startOf(const Problem &problem) const; // with its numbers now

    const Project &m_project;
    bool m_night = false;
    bool m_drop = false;
    // What was set, by object; a missing entry is the starting state.
    QHash<QString, bool> m_open;           // by "<id>#<outlet>"
    QHash<QString, bool> m_on;             // by fixture id
    QHash<QString, FixtureFault> m_faults; // by fixture id
    // What broke, by how it is made: a part's id, "<pipe id>/<system>" or "<joint key>/<fitting ids
    // joined by +>". Made another way, the object is whole.
    QHash<QString, Break> m_damage;
    QHash<QString, double> m_level;   // L, by cistern id
    QHash<QString, double> m_litres;  // by meter id
    QHash<QString, double> m_caught;  // L whose dirt each mesh holds, by part id
    QHash<QString, double> m_fouling; // L of dirty water down through each part that fouls, by id
    QList<Puddle> m_puddles;          // kept for the session; only a mop takes them
    // The alarms, by controller id.
    QHash<QString, LeakController> m_controllers;
    QSet<QString> m_shutByAlarm;   // the motorized valves the latest alarm's drive has shut
    QList<Condition> m_conditions; // going, oldest first
    Knock m_knock;
    bool m_testMode = false;
    bool m_plugged = false;
    std::optional<PortRef> m_pump;
    double m_needle = 0;  // bar, what the pump holds
    double m_stretch = 0; // needle bars the pipes' stretch holds
    // The needle's moment, from the latest solve: the flow out of the pump's node (L/min), the
    // needle bars the stretch moves toward, and the simulated s where the moment ends.
    double m_pumpFlow = 0;
    double m_stretchTarget = 0;
    double m_needleUntil = std::numeric_limits<double>::infinity();
    TestStage m_stage = TestStage::None;
    Line m_testLine = Line::Cold; // the latest test's, kept when its pump or its part is gone
    double m_stageEnd = 0;        // simulated s where the running stage ends
    // The test's record: the highest bar of the pump's water at each port of the pumped line's
    // parts, by "<id>/<port>", and at each of its pipes' outlets, by pipe id; and what it reached
    // that leaked, by key, as first seen.
    QHash<QString, double> m_held;
    QHash<QString, Leak> m_testLeaks;
    double m_elapsed = 0;
    QList<SimulationEvent> m_events; // logged, not yet emitted
    QList<Problem> m_problems;       // as of the latest watch()
    // The pipes' routes, asked for once a pipe is broken and kept until the project changes: they
    // cost more than the solve they are needed in.
    mutable QHash<QString, QList<QPointF>> m_routes;
    Built m_built; // the latest solve's network
    Solution m_solution;
};
