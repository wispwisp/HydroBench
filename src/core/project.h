// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"
#include "core/engineering.h"
#include "core/joints.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>

#include <array>
#include <cstdint>
#include <optional>

enum class Line : std::uint8_t { Cold, Hot };

// Where a part goes; each kind of part reads only its own fields.
struct Spot
{
    Line line = Line::Cold; // line parts, manifold sections, caps and vents
    int index = 0;          // line parts and sections: position in the list, counted without
                            // the part being moved
    QString host{};         // side parts: the tee's or reducer's id
    double x = 0;           // floor sensors: the picture's left edge
    friend bool operator==(const Spot &, const Spot &) = default;
};

struct PlacedPart
{
    QString id;           // stable "p<n>"; empty until added
    QString type;         // catalog part id
    bool flipped = false; // fitted against the flow; arrowed parts only
    double setPoint = 0;  // bar; a part type with a set point, else 0
    EngineeringValues values{};
    friend bool operator==(const PlacedPart &, const PlacedPart &) = default;
};
[[nodiscard]] PlacedPart partFromType(const PartType &type); // not flipped, the type's set point

enum class Placement : std::uint8_t {
    Fits,
    PastBoardBottom,
    ManifoldTooWide,
    NoSidePort,
    PortTaken,
    NoManifold,
    EndClosed,
    SecondController,
    OffFloor,
    OnSensor,
    FloorTaken, // a fixture on a fixture or a sensor, or a sensor on a fixture
    Outside,    // set by the scene: dropped away from the board and the floor
    Invalid     // unknown type, a fixture, or an index outside the list
};

struct PlacedFixture
{
    QString id;   // stable "f<n>"; empty until added
    QString type; // catalog fixture id
    double x = 0; // the picture's left edge; it stands on the floor
    EngineeringValues values{};
    friend bool operator==(const PlacedFixture &, const PlacedFixture &) = default;
};

struct PortRef
{
    QString id;   // a manifold section's or a fixture's id
    QString port; // "outlet-<n>", or a fixture's "cold" or "hot"
    friend bool operator==(const PortRef &, const PortRef &) = default;
};

inline constexpr int MaxIdNumber = 999'999'999; // the largest n in an id "p<n>", "f<n>", "pipe<n>"
inline constexpr double MinPipeLength = 0.5, MaxPipeLength = 50; // m

struct Pipe
{
    QString id;        // stable "pipe<n>"; empty until added
    PortRef outlet;    // a manifold section's outlet
    PortRef inlet;     // a fixture's inlet
    QString system;    // catalog pipe id
    double length = 0; // m, MinPipeLength..MaxPipeLength
    EngineeringValues values{};
    friend bool operator==(const Pipe &, const Pipe &) = default;
};

enum class PipeCheck : std::uint8_t { Fits, OutletTaken, InletTaken, Invalid };

enum class JointKind : std::uint8_t { Riser, Line, Drop, Section, End, Side };

// Where two things on the board screw together, worked out from the parts around it.
struct Joint
{
    QString key; // a + "|" + b
    JointKind kind = JointKind::Line;
    Line line = Line::Cold;
    QString a, b;           // part ids, a above or left of b; a riser is riserId(line)
    QString aPort, bPort;   // the ports facing each other, by catalog name; a riser's is ""
    EndSpec endA, endB;     // the threads facing each other
    QPointF from, to;       // a's and b's port, mm; the drop turns at (from.x(), to.y())
    bool fits = false;      // a plain way exists
    QList<FittingWay> ways; // the ways offered, Plain first; empty when it doesn't fit
    FittingWay way = FittingWay::Plain;
    QList<LinkedFitting> fittings; // from a to b
    QList<Seal> seals;             // from a to b, with their sealings
    bool comesApart = false;
    bool fittingComesApart = false; // a fitting in it has a separable end: drawn as a hex nut
    double ratedPressure = 0;       // bar, its own, else the lowest of its fittings'; 0 without any
};

struct JointChoice
{
    FittingWay way = FittingWay::Plain;
    QStringList sealings; // one sealing id per seal of that way, from a to b; empty: the defaults
    EngineeringValues values{};
    friend bool operator==(const JointChoice &, const JointChoice &) = default;
};

[[nodiscard]] QString riserId(Line line); // "cold-riser" or "hot-riser"
[[nodiscard]] QString pressureTestId();   // "pressure-test"

class Project : public QObject
{
    Q_OBJECT
public:
    explicit Project(const Catalog &catalog, QObject *parent = nullptr);
    [[nodiscard]] const Catalog &catalog() const;
    [[nodiscard]] const QList<PlacedPart> &lineParts(Line line) const; // top to bottom
    [[nodiscard]] const QList<PlacedPart> &manifold(Line line) const;  // sections, left to right
    [[nodiscard]] const PlacedPart *manifoldEnd(Line line) const; // cap or vent; nullptr if none
    [[nodiscard]] const PlacedPart *
    sidePart(QStringView hostId) const;                         // nullptr if the port is free
    [[nodiscard]] const PlacedPart *controller() const;         // nullptr if none
    [[nodiscard]] const QList<PlacedPart> &sensors() const;     // in the order placed
    [[nodiscard]] const PlacedPart *part(QStringView id) const; // nullptr if absent
    [[nodiscard]] std::optional<Spot> spot(QStringView id) const;
    // Whether the type fits at the spot, with movingId (and what it carries) taken off first.
    [[nodiscard]] Placement placement(const QString &type, const Spot &spot,
                                      QStringView movingId = {}) const;
    [[nodiscard]] bool canMakePartId() const { return m_nextId <= MaxIdNumber; }
    QString addPart(PlacedPart part, const Spot &spot); // keeps a non-empty id; "" if refused
    // A manifold section takes the pipes on its outlets with it, in the same changed().
    bool removePart(QStringView id);
    bool movePart(QStringView id, const Spot &to);
    // Replaces flipped and setPoint of the part with that id; false if it is unknown, flipped
    // without an arrow, or has a set point outside [MinSetPoint, MaxSetPoint] (non-zero on a type
    // without one). One changed() if anything differs.
    bool updatePart(const PlacedPart &update);
    // Whether updatePart would accept the update (a no-op counts), without changing anything.
    [[nodiscard]] bool canUpdate(const PlacedPart &update) const;
    [[nodiscard]] QStringList partIds() const; // every part, in board order
    // "BV1": the type's prefix and its number among that prefix's parts in board order; "" if
    // the id is absent.
    [[nodiscard]] QString designation(QStringView id) const;
    [[nodiscard]] QRectF partRect(QStringView id) const; // the picture, mm; empty if absent
    [[nodiscard]] QPointF portPosition(QStringView id, QStringView port) const;
    // The picture rect the type would get at the spot, with movingId taken off first.
    [[nodiscard]] QRectF rectIfPlaced(const QString &type, const Spot &spot,
                                      QStringView movingId = {}) const;
    // Hosts whose free side port lies within SideHostReach of the point, nearest first; a side
    // port held by movingId counts as free.
    [[nodiscard]] QStringList sideHostsNear(QPointF point, QStringView movingId = {}) const;
    // Every part's picture rect as it would be after adding a part of that type at the spot, the
    // new part under the key ""; empty if it doesn't fit there. Changes nothing.
    [[nodiscard]] QHash<QString, QRectF> layoutIfAdded(const QString &type, const Spot &spot) const;
    // Every part's picture rect as it would be after moving the part there; empty if the move is
    // refused. Changes nothing.
    [[nodiscard]] QHash<QString, QRectF> layoutIfMoved(QStringView id, const Spot &to) const;
    [[nodiscard]] const QList<PlacedFixture> &fixtures() const;       // in the order placed
    [[nodiscard]] const PlacedFixture *fixture(QStringView id) const; // nullptr if absent
    // Fits, OffFloor, FloorTaken or Invalid (an unknown fixture type), with movingId taken off
    // first.
    [[nodiscard]] Placement fixturePlacement(const QString &type, double x,
                                             QStringView movingId = {}) const;
    [[nodiscard]] bool canMakeFixtureId() const { return m_nextFixtureId <= MaxIdNumber; }
    QString addFixture(PlacedFixture fixture); // keeps a non-empty id; "" if refused
    bool removeFixture(QStringView id); // takes the fixture's pipes with it, in one changed()
    bool moveFixture(QStringView id, double x);
    [[nodiscard]] QRectF fixtureRect(QStringView id) const; // empty if absent
    [[nodiscard]] QRectF fixtureRectIfPlaced(const QString &type, double x) const;
    // 0 when it is the only fixture of its type, else its place among them from left to right,
    // from 1.
    [[nodiscard]] int fixtureNumber(QStringView id) const;
    [[nodiscard]] const QList<Pipe> &pipes() const;              // in the order added
    [[nodiscard]] const Pipe *pipe(QStringView id) const;        // nullptr if absent
    [[nodiscard]] const Pipe *pipeOn(const PortRef &port) const; // nullptr if free
    // Invalid: not an outlet and an inlet, an unknown system, or a length out of range (NaN too).
    [[nodiscard]] PipeCheck pipeCheck(const Pipe &pipe) const;
    [[nodiscard]] bool canMakePipeId() const { return m_nextPipeId <= MaxIdNumber; }
    QString addPipe(Pipe pipe); // keeps a non-empty id; "" unless pipeCheck is Fits
    bool removePipe(QStringView id);
    // Replaces system, length and values; false if the pipe is unknown, its ends differ, or
    // pipeCheck of the result isn't Fits apart from its own ports. One changed() if anything
    // differs.
    bool updatePipe(const Pipe &update);
    [[nodiscard]] QList<PortRef> outlets() const; // board order: cold sections, then hot, 1..n
    [[nodiscard]] QList<PortRef> inlets() const;  // fixtures in the order placed, catalog ports
    [[nodiscard]] bool isOutlet(const PortRef &port) const;
    [[nodiscard]] bool isInlet(const PortRef &port) const;
    // The outlet or inlet nearest the point within reach; nullopt if none.
    [[nodiscard]] std::optional<PortRef> portNear(QPointF point, double reach) const;
    [[nodiscard]] Line pipeLine(QStringView id) const;               // its outlet's manifold line
    [[nodiscard]] QStringList pipeEndFittings(QStringView id) const; // outlet end, inlet end
    [[nodiscard]] QList<Joint> joints() const;                       // board order
    // Every pipe's route by id, from its outlet to its inlet.
    [[nodiscard]] QHash<QString, QList<QPointF>> pipeRoutes() const;
    [[nodiscard]] std::optional<Joint> joint(QStringView key) const;
    // Whether a line part can come out for service: the joint above or below it comes apart, or
    // nothing is screwed onto its bottom end. False for other parts and unknown ids.
    [[nodiscard]] bool canComeOutForService(QStringView id) const;
    // The choices of the joints the user changed, by key.
    [[nodiscard]] const QHash<QString, JointChoice> &jointChoices() const;
    // False if the joint is unknown, the way isn't offered, the sealings aren't one known sealing
    // id per seal of that way (empty means the defaults), or setOwnValues() would refuse the values
    // for that way's fittings. A choice equal to the plain defaults is not stored; a stored one
    // always lists every sealing, and no value equal to its default. One changed() if anything
    // differs.
    bool setJointChoice(const QString &key, const JointChoice &choice);
    // Puts back the stored choices as they were, for undo; one changed() if anything differs.
    void restoreJointChoices(const QHash<QString, JointChoice> &choices);
    // The engineering values (ADR 0033) of an object: a part's, pipe's or fixture's id, a joint's
    // key, a riser's id or pressureTestId(). Those it has, in row order.
    [[nodiscard]] QList<EngineeringValue> valuesOf(const QString &object) const;
    [[nodiscard]] double value(const QString &object, EngineeringValue value) const; // in use
    // 0 for a value the object doesn't have.
    [[nodiscard]] double defaultValue(const QString &object, EngineeringValue value) const;
    [[nodiscard]] EngineeringValues ownValues(const QString &object) const;
    // Replaces all of the object's own values; one equal to its default is not kept. False,
    // changing nothing, for an unknown object, a value the object doesn't have, one out of range
    // (NaN too), or a working pressure above the test pressure. One changed() if anything differs.
    // Only this and setJointChoice() check values: the add functions and updatePipe() take them as
    // they are, for undo.
    bool setOwnValues(const QString &object, const EngineeringValues &values);
    // Whether setOwnValues() would accept them, changing nothing.
    [[nodiscard]] bool canSetOwnValues(const QString &object,
                                       const EngineeringValues &values) const;
    bool setValue(const QString &object, EngineeringValue value, double x); // the others stay
    // Takes the other project's design and id counters, as they are; it must use the same
    // catalog. One replaced(), then one changed().
    void replace(const Project &other);
signals:
    void changed();  // after every successful mutation
    void replaced(); // in replace(), before its changed(): every object is another one now

private:
    friend class ChangeBatch;
    void notifyChanged(); // changed(), or a note of it while a ChangeBatch is open
    using Parts = QList<PlacedPart>;
    [[nodiscard]] Parts lineWithout(Line line, QStringView movingId) const;
    [[nodiscard]] double lineTop(const Parts &parts, int index) const;
    [[nodiscard]] double lineBottom(const Parts &parts) const;
    // The y of the line's manifold "in" port for the parts given: one gap below them, and on the
    // hot line never above m_hotManifoldPortTop.
    [[nodiscard]] double manifoldPortY(Line line, const Parts &parts) const;
    // The left edge of the manifold slot at index, counted over the sections given.
    [[nodiscard]] double sectionLeft(Line line, const Parts &sections, int index) const;
    // The side part's picture, hanging on a host whose picture is hostRect.
    [[nodiscard]] QRectF sideRect(const PartType &side, const PlacedPart &host,
                                  const QRectF &hostRect) const;
    // The lowest point of a line's parts as given, with its manifold, cap and side parts.
    [[nodiscard]] double lowestPoint(Line line, const Parts &parts, QStringView movingId) const;
    void insert(PlacedPart part, const Spot &spot);
    void take(QStringView id, const Spot &from); // removes without cascades
    void copyStateFrom(const Project &other);    // for the scratch copies of the layoutIf functions
    // part(), fixture() and pipe() only find what we own, but after copyStateFrom() another
    // project may share the lists: call this, then find what to write through.
    void unshare();
    [[nodiscard]] QHash<QString, QRectF> layout() const; // partRect of every part
    void dropOrphanedEnds();                             // a cap goes with its line's last section
    // Forgets the choices of joints whose two sides are no longer neighbours.
    void dropEndedChoices();

    const Catalog &m_catalog;
    // Keeps the hot manifold under the controller's place, even when no controller is placed.
    double m_hotManifoldPortTop = 0;
    std::array<Parts, 2> m_lines;                  // by Line
    std::array<Parts, 2> m_manifolds;              // by Line
    std::array<PlacedPart, 2> m_ends;              // by Line; an empty id: none
    QList<std::pair<QString, PlacedPart>> m_sides; // host id, side part
    std::optional<PlacedPart> m_controller;
    Parts m_sensors;
    QList<double> m_sensorX; // parallel to m_sensors
    int m_nextId = 1;        // only grows, so an id is never reused
    QList<PlacedFixture> m_fixtures;
    int m_nextFixtureId = 1; // only grows too
    QList<Pipe> m_pipes;
    int m_nextPipeId = 1; // only grows too
    int m_batchDepth = 0;
    bool m_changedInBatch = false;
    // By joint key; never the plain defaults.
    QHash<QString, JointChoice> m_jointChoices;
    QHash<QString, EngineeringValues> m_unitValues; // the risers' and the pressure test's, by id
};

// Placed fixtures' ids by floor x, left to right (fixtures never overlap there).
[[nodiscard]] QStringList fixturesLeftToRight(const Project &project);

// Holds back Project::changed() until the outermost batch on the project ends, then emits it once
// if anything changed meanwhile.
class ChangeBatch
{
public:
    explicit ChangeBatch(Project &project);
    ~ChangeBatch();
    ChangeBatch(const ChangeBatch &) = delete;
    ChangeBatch &operator=(const ChangeBatch &) = delete;

private:
    Project &m_project;
};
