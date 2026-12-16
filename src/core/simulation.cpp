// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/simulation.h"

#include <QSet>
#include <QtLogging>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>

using namespace Qt::StringLiterals;

namespace {

QString portKey(QStringView id, QStringView port)
{
    return id.toString().append(u'/').append(port);
}

QString valveKey(QStringView id, int outlet)
{
    return id.toString().append(u'#').append(QString::number(outlet));
}

QString outletPort(int outlet)
{
    return u"outlet-%1"_s.arg(outlet);
}

double pourResistance(QStringView thread) // an open port of that thread
{
    return lossResistance(1 / (PourDischarge * PourDischarge), threadBore(thread));
}

// The steps a mesh has closed by with the dirt of that many litres, past its floor too. The 1e-9
// lets a step cut at its exact moment count, as a cistern's does.
double meshSteps(double litres)
{
    return std::floor((litres + 1e-9) / MeshStepLitres);
}

double largestDriveTime(const Catalog &catalog)
{
    double largest = 0;
    for (const PartType &type : catalog.parts)
        largest = std::max(largest, type.driveTime);
    return largest;
}

} // namespace

double knockSpike(double flowDrop, double innerMm)
{
    const double area = std::numbers::pi * (innerMm / 2000) * (innerMm / 2000); // m²
    const double speedDrop = flowDrop / 60000 / area;                           // m/s
    return 1000 * WaveSpeed * speedDrop / 100000; // ρ·a·Δv in Pa, as bar
}

Simulation::Simulation(const Project &project, QObject *parent)
    : QObject(parent)
    , m_project(project)
{
    connect(&m_project, &Project::changed, this, &Simulation::onProjectChanged);
    solve();
}

double Simulation::riserPressure(Line line) const
{
    if (line == Line::Cold && m_drop)
        return DroppedRiserPressure;
    return m_night ? NightRiserPressure : m_riserPressures[static_cast<std::size_t>(line)];
}

void Simulation::setRiserPressure(Line line, double bar)
{
    double &riser = m_riserPressures[static_cast<std::size_t>(line)];
    if (riser == bar)
        return;
    riser = bar;
    solve();
}

bool Simulation::setNightPressure(bool on)
{
    if (m_night == on)
        return false;
    m_night = on;
    solve();
    return true;
}

bool Simulation::isNightPressure() const
{
    return m_night;
}

bool Simulation::setPressureDrop(bool on)
{
    if (m_drop == on)
        return false;
    m_drop = on;
    solve();
    return true;
}

bool Simulation::isPressureDrop() const
{
    return m_drop;
}

double Simulation::riserFlow(Line line) const
{
    const int source = m_built.riserNodes[static_cast<std::size_t>(line)];
    if (source < 0)
        return 0;
    double flow = 0;
    for (qsizetype element = 0; element < m_built.network.elements.size(); ++element) {
        const Element &edge = m_built.network.elements[element];
        if (edge.from == source)
            flow += m_solution.flows[element];
        if (edge.to == source)
            flow -= m_solution.flows[element];
    }
    return flow;
}

void Simulation::reset()
{
    m_riserPressures = { RiserPressure, RiserPressure };
    m_night = false;
    m_drop = false;
    m_open.clear();
    m_on.clear();
    m_faults.clear();
    m_damage.clear();
    m_level.clear();
    m_litres.clear();
    m_caught.clear();
    m_puddles.clear();
    m_controllers.clear();
    m_conditions.clear();
    m_knock = {};
    m_testMode = false;
    m_plugged = false;
    m_pump.reset();
    m_needle = 0;
    m_stretch = 0;
    m_elapsed = 0;
    solve();
}

bool Simulation::setTestMode(bool on)
{
    if (m_testMode == on)
        return false;
    m_testMode = on;
    if (!on) {
        m_pump.reset();
        m_needle = 0;
        m_stretch = 0;
        m_plugged = false; // the fixtures were switched off when plugged
    }
    solve();
    return true;
}

bool Simulation::isTestMode() const
{
    return m_testMode;
}

bool Simulation::plugOutlets()
{
    if (!m_testMode || m_plugged)
        return false;
    m_plugged = true;
    m_on.clear();
    solve();
    return true;
}

bool Simulation::isPlugged() const
{
    return m_plugged;
}

QList<PortRef> Simulation::pumpPorts() const
{
    QSet<QString> joined; // as build() finds them
    for (const Joint &joint : m_project.joints()) {
        if (joint.fits)
            joined << portKey(joint.a, joint.aPort) << portKey(joint.b, joint.bPort);
    }
    for (const Pipe &pipe : m_project.pipes())
        joined << portKey(pipe.outlet.id, pipe.outlet.port);
    QList<PortRef> ports;
    for (const QString &id : m_project.partIds()) {
        for (const PortSpec &port : partType(id)->ports) {
            if (!joined.contains(portKey(id, port.name)))
                ports.append({ id, port.name });
        }
    }
    return ports;
}

bool Simulation::attachPump(const PortRef &port)
{
    if (!m_testMode || m_pump || !pumpPorts().contains(port))
        return false;
    m_pump = port;
    m_needle = 0;
    m_stretch = 0;
    solve();
    return true;
}

bool Simulation::detachPump()
{
    if (!m_pump)
        return false;
    m_pump.reset();
    m_needle = 0;
    m_stretch = 0;
    solve();
    return true;
}

std::optional<PortRef> Simulation::pump() const
{
    return m_pump;
}

Line Simulation::pumpLine() const
{
    if (!m_pump)
        return Line::Cold;
    std::optional<Spot> spot = m_project.spot(m_pump->id);
    if (spot && !spot->host.isEmpty())
        spot = m_project.spot(spot->host);
    return spot ? spot->line : Line::Cold;
}

bool Simulation::stroke()
{
    if (!feeds() || !testChecks().ready())
        return false;
    m_needle += 1; // the unit takes a stroke's StrokeLitres per bar
    solve();
    return true;
}

bool Simulation::release()
{
    if (!holdsPressure())
        return false;
    m_needle -= 1;
    solve(); // at 1e-9 or less it lets everything out
    return true;
}

double Simulation::needle() const
{
    if (!m_pump)
        return 0;
    return feeds() ? m_needle : pressure(m_pump->id, m_pump->port);
}

bool Simulation::holdsPressure() const
{
    return feeds() && m_needle > 0;
}

TestChecks Simulation::testChecks() const
{
    TestChecks checks;
    for (const QString &id : m_project.partIds()) {
        const PartType &type = *partType(id);
        if (type.counts)
            checks.meters << id;
        if (type.scale || type.softensKnock)
            checks.fitted << id;
    }
    for (const PortRef &port : pumpPorts()) {
        if (port == m_pump)
            continue;
        const PartType &type = *partType(port.id);
        const bool shutOutlet = type.mount == Mount::Manifold && port.port.startsWith(u"outlet-")
                && hasValve(port.id, port.port.mid(7).toInt())
                && !isOpen(port.id, port.port.mid(7).toInt());
        const bool shutOut = port.port == u"out" && hasValve(port.id) && !isOpen(port.id);
        if (!shutOutlet && !shutOut)
            checks.open.append(port);
    }
    for (const Line line : { Line::Cold, Line::Hot }) {
        if (m_project.lineParts(line).isEmpty() && m_project.manifold(line).isEmpty())
            continue;
        const QString valve = firstValve(line);
        if (valve.isEmpty() || isOpen(valve)
            || (m_pump && pumpLine() == line && !isBelowFirstValve()))
            checks.openLines.append(line);
    }
    checks.plugged = m_plugged || m_project.fixtures().isEmpty();
    return checks;
}

bool Simulation::guardsTest(QStringView id, int outlet) const
{
    if (outlet == 0)
        return firstValve(Line::Cold) == id || firstValve(Line::Hot) == id;
    if (!hasValve(id, outlet))
        return false;
    const QString port = outletPort(outlet);
    if (m_pump && m_pump->id == id && m_pump->port == port)
        return false;
    return std::ranges::none_of(m_project.pipes(), [&](const Pipe &pipe) {
        return pipe.outlet.id == id && pipe.outlet.port == port;
    });
}

QString Simulation::firstValve(Line line) const
{
    for (const PlacedPart &part : m_project.lineParts(line)) {
        if (partType(part.id)->valve != Valve::None)
            return part.id;
    }
    return {};
}

bool Simulation::isBelowFirstValve() const
{
    if (!m_pump)
        return false;
    const Line line = pumpLine();
    const QString valve = firstValve(line);
    if (valve.isEmpty())
        return false;
    QString part = m_pump->id;
    if (const std::optional<Spot> spot = m_project.spot(part); spot && !spot->host.isEmpty())
        part = spot->host;
    if (part == valve)
        return m_pump->port == u"out";
    const QList<PlacedPart> &parts = m_project.lineParts(line);
    const auto position = [&](const QString &id) {
        return std::ranges::find(parts, id, &PlacedPart::id) - parts.begin();
    };
    // A part not in the line's list is a manifold section or its end, below every valve.
    return position(part) > position(valve);
}

bool Simulation::feeds() const
{
    return m_plugged && isBelowFirstValve() && !isOpen(firstValve(pumpLine()));
}

QSet<int> Simulation::pumpReach() const
{
    QSet<int> linked;
    if (m_built.pumpNode < 0)
        return linked;
    linked << m_built.pumpNode;
    for (bool grew = true; grew;) {
        grew = false;
        for (const Element &element : m_built.network.elements) {
            if (element.from == OpenAir || element.to == OpenAir
                || linked.contains(element.from) == linked.contains(element.to))
                continue;
            linked << element.from << element.to;
            grew = true;
        }
    }
    linked.removeIf([this](int node) { return m_solution.pressures[node] <= 1e-9; });
    return linked;
}

double Simulation::pumpFlow() const
{
    // The water leaving for the open air from the nodes in reach is the net flow out of the
    // pump's node, without the rounding noise the solve leaves on elements where no water runs.
    const QSet<int> reach = pumpReach();
    double flow = 0;
    for (qsizetype element = 0; element < m_built.network.elements.size(); ++element) {
        const Element &edge = m_built.network.elements[element];
        if (edge.to == OpenAir && reach.contains(edge.from))
            flow += m_solution.flows[element];
    }
    return flow;
}

void Simulation::onProjectChanged()
{
    if (m_pump && !pumpPorts().contains(*m_pump)) {
        m_pump.reset();
        m_needle = 0;
        m_stretch = 0;
    }
    solve();
}

bool Simulation::hasValve(QStringView id, int outlet) const
{
    const PartType *type = partType(id);
    if (!type || type->valve == Valve::None)
        return false;
    if (type->mount == Mount::Manifold) // a section's valves are on its outlets
        return outlet > 0 && type->port(outletPort(outlet));
    return outlet == 0;
}

bool Simulation::isOpen(QStringView id, int outlet) const
{
    return hasValve(id, outlet)
            && m_open.value(valveKey(id, outlet), partType(id)->valve == Valve::StartsOpen);
}

bool Simulation::setOpen(const QString &id, int outlet, bool open)
{
    if (!hasValve(id, outlet) || isOpen(id, outlet) == open || (isMotorized(id) && holdsValves()))
        return false;
    m_open.insert(valveKey(id, outlet), open);
    solve();
    return true;
}

bool Simulation::isOn(QStringView fixtureId) const
{
    return m_on.value(fixtureId);
}

bool Simulation::setOn(const QString &fixtureId, bool on)
{
    const PlacedFixture *fixture = m_project.fixture(fixtureId);
    if (!fixture || m_plugged || isOn(fixtureId) == on)
        return false;
    if (m_project.catalog().fixture(fixture->type)->tank > 0) {
        if (!on) // a cistern's float valve shuts it when full
            return false;
        m_level.insert(fixtureId, 0);
    }
    const bool knocks = !on && m_project.catalog().fixture(fixture->type)->fastClosing;
    QHash<QString, double> before; // L/min, by each pipe on the fixture
    if (knocks) {
        for (const Pipe &pipe : m_project.pipes()) {
            if (pipe.inlet.id == fixtureId)
                before.insert(pipe.id, pipeFlow(pipe.id));
        }
    }
    m_on.insert(fixtureId, on);
    settle();
    if (knocks)
        knock(fixtureId, before);
    announce();
    return true;
}

const Knock &Simulation::lastKnock() const
{
    return m_knock;
}

double Simulation::tankLevel(QStringView fixtureId) const
{
    const PlacedFixture *fixture = m_project.fixture(fixtureId);
    return fixture ? m_level.value(fixtureId, m_project.catalog().fixture(fixture->type)->tank) : 0;
}

double Simulation::pressure(QStringView id, QStringView port) const
{
    const auto node = m_built.nodes.constFind(portKey(id, port));
    return node == m_built.nodes.cend() ? 0 : std::max(m_solution.pressures[*node], 0.0);
}

double Simulation::gaugeReading(QStringView gaugeId) const
{
    const PartType *type = partType(gaugeId);
    return type && type->scale ? pressure(gaugeId, u"in"_s) : 0;
}

double Simulation::partFlow(QStringView id) const
{
    return elementFlow(id);
}

double Simulation::pipeFlow(QStringView pipeId) const
{
    return elementFlow(pipeId);
}

double Simulation::fixtureFlow(QStringView fixtureId) const
{
    return elementFlow(fixtureId);
}

QList<Pour> Simulation::pours() const
{
    QList<Pour> shown;
    for (const Built::Opening &opening : m_built.openings) {
        const double flow = m_solution.flows[opening.element];
        if (opening.leak.kind == LeakKind::Pour && flow >= MinShownFlow)
            shown.append({ opening.leak.id, opening.leak.port, flow });
    }
    return shown;
}

bool Simulation::setFault(const QString &fixtureId, FixtureFault fault)
{
    if (!m_project.fixture(fixtureId) || this->fault(fixtureId) == fault)
        return false;
    m_faults.insert(fixtureId, fault);
    solve();
    return true;
}

FixtureFault Simulation::fault(QStringView fixtureId) const
{
    return m_faults.value(fixtureId, FixtureFault::None);
}

double Simulation::damagePressure(QStringView partId) const
{
    return m_damage.value(partId);
}

QList<Leak> Simulation::leaks() const
{
    QList<Leak> leaking;
    for (const Built::Opening &opening : m_built.openings) {
        Leak leak = opening.leak;
        leak.flow = m_solution.flows[opening.element];
        if (leak.flow >= LeakingFlow)
            leaking.append(leak);
    }
    return leaking;
}

const QList<Puddle> &Simulation::puddles() const
{
    return m_puddles;
}

QList<Stretch> Simulation::floor() const
{
    return stretches(m_puddles);
}

bool Simulation::isWet(QStringView sensorId) const
{
    const PartType *type = partType(sensorId);
    if (!type || type->mount != Mount::Floor)
        return false;
    const QRectF picture = m_project.partRect(sensorId);
    return std::ranges::any_of(m_puddles, [&](const Puddle &puddle) {
        return reaches(puddle, picture.left(), picture.right());
    });
}

QStringList Simulation::wetSensors() const
{
    QStringList wet;
    for (const PlacedPart &sensor : m_project.sensors()) {
        if (isWet(sensor.id))
            wet << sensor.id;
    }
    return wet;
}

bool Simulation::mop(double left, double right)
{
    // A puddle is on the span where it overlaps it or reaches() it: a step cut at the moment it
    // wets a sensor may leave its edge a rounding short of the sensor's picture.
    const auto onSpan = [&](const Puddle &puddle) {
        const double half = puddleWidth(puddle.litres) / 2;
        return (puddle.x - half <= right && left <= puddle.x + half)
                || reaches(puddle, left, right);
    };
    const auto holds = [](const Stretch &stretch, const Puddle &puddle) {
        return stretch.left <= puddle.x && puddle.x <= stretch.right;
    };
    QList<Stretch> mopped;
    for (const Stretch &stretch : floor()) {
        if (std::ranges::any_of(m_puddles, [&](const Puddle &puddle) {
                return holds(stretch, puddle) && onSpan(puddle);
            }))
            mopped.append(stretch);
    }
    if (mopped.isEmpty())
        return false;
    m_puddles.removeIf([&](const Puddle &puddle) {
        return std::ranges::any_of(mopped,
                                   [&](const Stretch &stretch) { return holds(stretch, puddle); });
    });
    watch();
    emit advanced();
    return true;
}

AlarmState Simulation::alarmState() const
{
    return alarm().state();
}

double Simulation::driveTimeLeft() const
{
    return alarm().timeLeft();
}

bool Simulation::holdsValves() const
{
    return alarmState() != AlarmState::Watching;
}

bool Simulation::isMotorized(QStringView id) const
{
    const PartType *type = partType(id);
    return type && type->driveTime > 0;
}

bool Simulation::resetController()
{
    LeakController *controller = placedController();
    if (!controller)
        return false;
    const bool shut = controller->state() == AlarmState::Shut;
    if (controller->reset(!wetSensors().isEmpty()) != AlarmChange::Cleared)
        return false;
    if (shut) // a reset during the drive leaves the valves as they are
        setMotorizedOpen(true);
    solve();
    return true;
}

QList<Condition> Simulation::conditions() const
{
    return m_conditions;
}

double Simulation::meterLitres(QStringView meterId) const
{
    return m_litres.value(meterId);
}

QString Simulation::catcher(Line line) const
{
    for (const PlacedPart &part : m_project.lineParts(line)) {
        if (m_project.catalog().part(part.type)->mesh != Mesh::None)
            return part.id;
    }
    return {};
}

double Simulation::caught(QStringView partId) const
{
    return m_caught.value(partId);
}

double Simulation::openShare(QStringView partId) const
{
    return std::max(MinOpenShare, 1 - MeshStepShare * meshSteps(caught(partId)));
}

bool Simulation::cleanStrainer(const QString &id)
{
    const PartType *type = partType(id);
    if (!type || type->mesh != Mesh::Cleanable || caught(id) <= 0)
        return false;
    m_caught.remove(id);
    solve();
    return true;
}

double Simulation::elapsed() const
{
    return m_elapsed;
}

bool Simulation::isSettled() const
{
    return m_solution.settled;
}

const Network &Simulation::network() const
{
    return m_built.network;
}

const Solution &Simulation::solution() const
{
    return m_solution;
}

void Simulation::step(double seconds)
{
    const auto puddleOf = [this](const Leak &leak) {
        return std::ranges::find_if(m_puddles, [&](const Puddle &puddle) {
            return puddle.source == leak.key && puddle.x == leak.point.x();
        });
    };
    bool solvedAny = false;
    while (seconds > 0) {
        // A moment ends where the first filling cistern gets full, as the flows change there.
        double moment = seconds;
        QStringList filling;
        for (const PlacedFixture &fixture : m_project.fixtures()) {
            const double tank = m_project.catalog().fixture(fixture.type)->tank;
            const double flow = fixtureFlow(fixture.id);
            if (tank > 0 && isOn(fixture.id) && flow > 0) {
                filling << fixture.id;
                moment = std::min(moment, (tank - tankLevel(fixture.id)) / flow * 60);
            }
        }
        // It also ends where the first dry sensor gets wet: where a leak's puddle, growing by the
        // leak's flow, has the litres to reach the sensor's picture.
        const QList<Leak> leaking = leaks();
        for (const PlacedPart &sensor : m_project.sensors()) {
            if (isWet(sensor.id))
                continue;
            const QRectF picture = m_project.partRect(sensor.id);
            for (const Leak &leak : leaking) {
                const auto puddle = puddleOf(leak);
                const double held = puddle == m_puddles.end() ? 0 : puddle->litres;
                const double needed
                        = litresToReach(leak.point.x(), picture.left(), picture.right());
                moment = std::min(moment, (needed - held) / leak.flow * 60);
            }
        }
        // And where a line's catcher reaches its mesh's next step, as its loss changes there. Only
        // water going down the line through it brings dirt.
        QList<std::pair<QString, double>> catching; // by catcher, L/min down through it
        for (const Line line : { Line::Cold, Line::Hot }) {
            const QString id = catcher(line);
            if (id.isEmpty())
                continue;
            const double flow = m_project.part(id)->flipped ? -partFlow(id) : partFlow(id);
            if (flow <= 0)
                continue;
            catching.append({ id, flow });
            if (openShare(id) > MinOpenShare) {
                const double next = (meshSteps(caught(id)) + 1) * MeshStepLitres;
                moment = std::min(moment, (next - caught(id)) / flow * 60);
            }
        }
        // And where the controller's drive ends, as the motorized valves shut there.
        moment = std::min(moment, driveTimeLeft());
        // And where the needle has moved by NeedleStep, as the pump's pressure changes there.
        const double needleLeft = m_needleUntil - m_elapsed;
        moment = std::min(moment, needleLeft);
        for (const Leak &leak : leaking) {
            const double litres = leak.flow * moment / 60;
            const auto puddle = puddleOf(leak);
            if (puddle == m_puddles.end())
                m_puddles.append({ leak.key, leak.point.x(), litres });
            else
                puddle->litres += litres;
        }
        for (const QString &id : m_project.partIds()) {
            if (partType(id)->counts)
                m_litres[id] += partFlow(id) * moment / 60;
        }
        bool stepped = false;
        for (const auto &[id, flow] : catching) {
            const double share = openShare(id);
            m_caught[id] += flow * moment / 60;
            stepped = stepped || openShare(id) != share;
        }
        bool full = false;
        for (const QString &id : filling) {
            const double tank = m_project.catalog().fixture(m_project.fixture(id)->type)->tank;
            const double level = tankLevel(id) + fixtureFlow(id) * moment / 60;
            // The moment was cut at the first full cistern; others are full when they match it.
            if (level >= tank - 1e-9) {
                m_level.insert(id, tank);
                m_on.insert(id, false);
                full = true;
            } else {
                m_level.insert(id, level);
            }
        }
        // The water leaving the pump's node and the pipes' stretch lower the needle, never below 0.
        const double stretch = m_stretchTarget
                + (m_stretch - m_stretchTarget) * std::exp(-moment / StretchSeconds);
        const double fall = m_pumpFlow * moment / (60 * StrokeLitres) + (stretch - m_stretch);
        m_needle = std::max(0.0, m_needle - fall);
        m_stretch = stretch;
        const bool moved = moment >= needleLeft;
        // The 1e-9 keeps a needle that lands on NeedleStep, as exact moments would.
        if (moved && m_needle < NeedleStep - 1e-9) {
            m_needle = 0;
            m_stretch = 0;
        }
        m_elapsed += moment;
        seconds -= moment;
        LeakController *controller = placedController();
        const bool shut = controller && controller->advance(moment) == AlarmChange::Shut;
        if (shut)
            setMotorizedOpen(false);
        if (full || shut || stepped || moved) {
            solve();
            solvedAny = true;
        } else {
            watch();
        }
    }
    if (!solvedAny)
        emit advanced();
}

Simulation::Built Simulation::build() const
{
    const Catalog &catalog = m_project.catalog();
    const QStringList partIds = m_project.partIds();
    const QList<Joint> joints = m_project.joints();
    Built built;

    // Nodes: each port of a part or a fixture starts as its own; the ports water passes between
    // freely are then merged, and each merged group becomes one node.
    QList<int> parent; // by port, in the order added; a port that is its own parent is a root
    const auto addPorts = [&](const QString &id, const QList<PortSpec> &ports) {
        for (const PortSpec &port : ports) {
            built.nodes.insert(portKey(id, port.name), int(parent.size()));
            parent.append(int(parent.size()));
        }
    };
    const auto root = [&](int port) {
        while (parent[port] != port)
            port = parent[port];
        return port;
    };
    const auto merge = [&](const QString &idA, const QString &portA, const QString &idB,
                           const QString &portB) {
        parent[root(built.nodes.value(portKey(idA, portA)))]
                = root(built.nodes.value(portKey(idB, portB)));
    };
    for (const QString &id : partIds)
        addPorts(id, partType(id)->ports);
    for (const PlacedFixture &fixture : m_project.fixtures())
        addPorts(fixture.id, catalog.fixture(fixture.type)->ports);
    for (const Joint &joint : joints) {
        if (joint.fits && joint.a != riserId(joint.line)) // fittings add no loss
            merge(joint.a, joint.aPort, joint.b, joint.bPort);
    }
    for (const QString &id : partIds) {
        // A reducer's gauge port opens behind its seat, so it reads after it; other side ports
        // open where water comes in.
        const PartType &type = *partType(id);
        if (type.port(u"side"_s))
            merge(id, u"side"_s, id, type.setPoint ? u"out"_s : u"in"_s);
    }
    for (const PlacedFixture &fixture : m_project.fixtures()) {
        const QList<PortSpec> &inlets = catalog.fixture(fixture.type)->ports;
        if (isOn(fixture.id) && inlets.size() == 2) // a running mixer joins cold and hot inside
            merge(fixture.id, inlets[0].name, fixture.id, inlets[1].name);
    }
    QList<int> nodeOfRoot(parent.size(), -1);
    for (int port = 0; port < parent.size(); ++port) {
        if (root(port) == port)
            nodeOfRoot[port] = built.network.nodes++;
    }
    for (int &index : built.nodes)
        index = nodeOfRoot[root(index)];
    const auto node = [&](const QString &id, const QString &port) {
        return built.nodes.value(portKey(id, port));
    };

    // A riser is a source only where a part is screwed onto it, so a bare riser never pours.
    for (const Joint &joint : joints) {
        if (joint.fits && joint.a == riserId(joint.line)) {
            const int source = node(joint.b, joint.bPort);
            built.network.sources.insert(source, riserPressure(joint.line));
            built.riserNodes[static_cast<std::size_t>(joint.line)] = source;
        }
    }
    // While the pump feeds its line, its port holds the needle's pressure.
    if (feeds()) {
        built.pumpNode = node(m_pump->id, m_pump->port);
        built.network.sources.insert(built.pumpNode, m_needle);
    }

    const auto addElement = [&](const QString &object, const Element &element) {
        if (!object.isEmpty())
            built.elements.insert(object, int(built.network.elements.size()));
        built.network.elements.append(element);
    };
    for (const Line line : { Line::Cold, Line::Hot }) {
        for (const PlacedPart &part : m_project.lineParts(line)) {
            const PartType &type = *partType(part.id);
            if (type.valve != Valve::None && !isOpen(part.id))
                continue;
            const ElementKind kind = type.oneWay ? ElementKind::OneWay
                    : type.setPoint              ? ElementKind::Reducer
                                                 : ElementKind::Loss;
            const double share = openShare(part.id);
            addElement(part.id,
                       { kind, node(part.id, u"in"_s), node(part.id, u"out"_s),
                         lossResistance(type.loss / (share * share), PartBore), part.setPoint });
        }
        for (const PlacedPart &section : m_project.manifold(line)) {
            const PartType &type = *partType(section.id);
            const int in = node(section.id, u"in"_s);
            addElement(section.id,
                       { ElementKind::Loss, in, node(section.id, u"out"_s),
                         lossResistance(type.loss, PartBore) });
            for (int outlet = 1; type.port(outletPort(outlet)); ++outlet) {
                if (isOpen(section.id, outlet))
                    addElement({},
                               { ElementKind::Loss, in, node(section.id, outletPort(outlet)),
                                 lossResistance(type.outletLoss, PartBore) });
            }
        }
    }
    for (const Pipe &pipe : m_project.pipes()) {
        const PipeType &system = *std::ranges::find(catalog.pipes, pipe.system, &PipeType::id);
        addElement(pipe.id,
                   { ElementKind::Loss, node(pipe.outlet.id, pipe.outlet.port),
                     node(pipe.inlet.id, pipe.inlet.port),
                     pipeResistance(pipe.length, system.outerDiameter - 2 * system.wall) });
    }
    for (const PlacedFixture &fixture : m_project.fixtures()) {
        const FixtureType &type = *catalog.fixture(fixture.type);
        if (isOn(fixture.id))
            addElement(fixture.id,
                       { ElementKind::Loss, node(fixture.id, type.ports.first().name), OpenAir,
                         type.minPressure / (type.flow * type.flow) });
    }

    // Every port of a part that nothing is screwed onto pours; one that no water reaches
    // carries nothing.
    QSet<QString> joined;
    for (const Joint &joint : joints) {
        if (joint.fits)
            joined << portKey(joint.a, joint.aPort) << portKey(joint.b, joint.bPort);
    }
    for (const Pipe &pipe : m_project.pipes())
        joined << portKey(pipe.outlet.id, pipe.outlet.port);
    const auto addOpening = [&](const Leak &leak, int from, double resistance) {
        built.openings.append({ leak, int(built.network.elements.size()) });
        addElement({}, { ElementKind::Loss, from, OpenAir, resistance });
    };
    for (const QString &id : partIds) {
        for (const PortSpec &port : partType(id)->ports) {
            if (joined.contains(portKey(id, port.name))
                || (m_pump && m_pump->id == id && m_pump->port == port.name))
                continue;
            addOpening({ LeakKind::Pour, u"pour:"_s + portKey(id, port.name), id, port.name, 0,
                         m_project.portPosition(id, port.name) },
                       node(id, port.name), pourResistance(port.end.thread));
        }
    }

    // The leaks: a joint sealed wrong seeps from its node (on the riser joint, the riser's), a
    // fixture's faulty cold hose pours or drips, a damaged part seeps from its first port.
    const auto wrong = [](const Seal &seal) { return sealingFault(seal) != SealingFault::None; };
    for (const Joint &joint : joints) {
        if (joint.fits && std::ranges::any_of(joint.seals, wrong))
            addOpening({ LeakKind::Joint, u"joint:"_s + joint.key, joint.key, QString(), 0,
                         (joint.from + joint.to) / 2 },
                       node(joint.b, joint.bPort), SeepResistance);
    }
    for (const PlacedFixture &fixture : m_project.fixtures()) {
        const FixtureFault hoseFault = fault(fixture.id);
        if (hoseFault == FixtureFault::None || m_plugged)
            continue;
        const QList<PortSpec> &ports = catalog.fixture(fixture.type)->ports;
        const PortSpec &cold = *std::ranges::find(ports, u"cold"_s, &PortSpec::name);
        addOpening({ LeakKind::Fault, u"fault:"_s + fixture.id, fixture.id, QString(), 0,
                     m_project.portPosition(fixture.id, cold.name) },
                   node(fixture.id, cold.name),
                   hoseFault == FixtureFault::BurstHose ? pourResistance(cold.end.thread)
                                                        : SeepResistance);
    }
    for (const QString &id : partIds) {
        if (m_damage.contains(id))
            addOpening({ LeakKind::Damage, u"damage:"_s + id, id, QString(), 0,
                         m_project.partRect(id).center() },
                       node(id, partType(id)->ports.first().name), SeepResistance);
    }
    return built;
}

void Simulation::solve()
{
    settle();
    announce();
}

void Simulation::settle()
{
    // The pump holds no water of its own, or none is left: everything goes, the stretch too.
    if (!feeds() || m_needle <= 1e-9) {
        m_needle = 0;
        m_stretch = 0;
    }
    // A part that goes above its rating is damaged and leaks from the next round on; damage only
    // grows, so the rounds end within one per part.
    bool damaged = true;
    while (damaged) {
        m_built = build();
        m_solution = solveNetwork(m_built.network);
        damaged = false;
        for (const QString &id : m_project.partIds()) {
            const PartType &type = *partType(id);
            if (!type.ratedPressure || m_damage.contains(id))
                continue;
            const double rated = *type.ratedPressure;
            double highest = 0;
            for (const PortSpec &port : type.ports)
                highest = std::max(highest, pressure(id, port.name));
            // The 1e-9 keeps the solve's rounding from taking a part held at its rating above it.
            if (highest > rated + 1e-9) {
                m_damage.insert(id, highest);
                damaged = true;
            }
        }
    }

    // The needle's moment: the water leaving the pump's node, and the stretch moving toward its
    // share of the highest pressure at the outlet of a pipe in reach.
    m_pumpFlow = pumpFlow();
    const QSet<int> reach = pumpReach();
    double piped = 0; // bar
    for (const Pipe &pipe : m_project.pipes()) {
        const int node = m_built.nodes.value(portKey(pipe.outlet.id, pipe.outlet.port), -1);
        if (reach.contains(node))
            piped = std::max(piped, m_solution.pressures[node]);
    }
    m_stretchTarget = StretchShare * piped;
    const double rate = m_pumpFlow / (60 * StrokeLitres)
            + std::abs(m_stretchTarget - m_stretch) / StretchSeconds; // bar/s
    m_needleUntil
            = rate > 0 ? m_elapsed + NeedleStep / rate : std::numeric_limits<double>::infinity();
}

void Simulation::announce()
{
    if (!m_solution.settled)
        qWarning("The hydraulic solve did not settle; the readings show its last round");
    watch();
    emit solved();
}

QList<std::pair<QString, QString>> Simulation::knockReach(Line line) const
{
    QList<std::pair<QString, QString>> reach;
    for (const PlacedPart &section : m_project.manifold(line))
        reach.append({ section.id, u"in"_s });
    if (const PlacedPart *end = m_project.manifoldEnd(line))
        reach.append({ end->id, u"in"_s });
    const QList<PlacedPart> &parts = m_project.lineParts(line);
    for (const PlacedPart &part : std::views::reverse(parts)) {
        reach.append({ part.id, part.flipped ? u"in"_s : u"out"_s }); // the port facing down
        if (const PlacedPart *side = m_project.sidePart(part.id))
            reach.append({ side->id, u"in"_s });
        const PartType &type = *partType(part.id);
        if (type.oneWay || type.setPoint) // it shuts against the knock
            break;
    }
    return reach;
}

void Simulation::knock(const QString &fixtureId, const QHash<QString, double> &before)
{
    // Each pipe knocks its outlet's line by how much its flow dropped; a line takes the largest.
    std::array<double, 2> spikes{}; // bar, by Line; 0: no knock
    for (const auto &[pipeId, flow] : before.asKeyValueRange()) {
        const double drop = std::abs(flow - pipeFlow(pipeId));
        if (drop < MinShownFlow)
            continue;
        const PipeType &system = *std::ranges::find(m_project.catalog().pipes,
                                                    m_project.pipe(pipeId)->system, &PipeType::id);
        double &spike = spikes[static_cast<std::size_t>(m_project.pipeLine(pipeId))];
        spike = std::max(spike, knockSpike(drop, system.outerDiameter - 2 * system.wall));
    }
    m_knock = { fixtureId, {} };
    bool damaged = false;
    for (const Line line : { Line::Cold, Line::Hot }) {
        LineKnock hit;
        hit.line = line;
        hit.spike = spikes[static_cast<std::size_t>(line)];
        if (hit.spike == 0)
            continue;
        const QList<std::pair<QString, QString>> reach = knockReach(line);
        const auto arrestor = std::ranges::find_if(
                reach, [this](const auto &part) { return partType(part.first)->softensKnock; });
        if (arrestor != reach.end()) {
            hit.arrestor = arrestor->first;
            hit.spike *= ArrestorShare;
        }
        for (const auto &[id, port] : reach) {
            const double felt = pressure(id, port) + hit.spike;
            hit.felt.insert(id, felt);
            hit.peak = std::max(hit.peak, felt);
            const std::optional<double> rated = partType(id)->ratedPressure;
            if (rated && felt > *rated && !m_damage.contains(id)) {
                m_damage.insert(id, felt);
                damaged = true;
            }
        }
        m_knock.lines.append(hit);
    }
    if (damaged)
        settle();
}

const PartType *Simulation::partType(QStringView id) const
{
    const PlacedPart *part = m_project.part(id);
    return part ? m_project.catalog().part(part->type) : nullptr;
}

double Simulation::elementFlow(QStringView object) const
{
    const auto element = m_built.elements.constFind(object);
    return element == m_built.elements.cend() ? 0 : m_solution.flows[*element];
}

LeakController *Simulation::placedController()
{
    const PlacedPart *placed = m_project.controller();
    if (!placed)
        return nullptr;
    auto controller = m_controllers.find(placed->id);
    if (controller == m_controllers.end())
        controller = m_controllers.insert(placed->id,
                                          LeakController(largestDriveTime(m_project.catalog())));
    return &*controller;
}

LeakController Simulation::alarm() const
{
    const PlacedPart *placed = m_project.controller();
    return placed ? m_controllers.value(placed->id) : LeakController();
}

void Simulation::setMotorizedOpen(bool open)
{
    for (const QString &id : m_project.partIds()) {
        if (isMotorized(id))
            m_open.insert(valveKey(id, 0), open);
    }
}

void Simulation::watch()
{
    const QStringList wet = wetSensors();
    if (LeakController *controller = placedController())
        controller->see(!wet.isEmpty());

    QList<Condition> going;
    for (const Leak &leak : leaks()) {
        if (leak.kind != LeakKind::Pour)
            going.append({ Condition::Kind::Leak, leak.key });
    }
    for (const QString &sensor : wet)
        going.append({ Condition::Kind::WetSensor, sensor });
    if (const PlacedPart *placed = m_project.controller()) {
        if (alarmState() != AlarmState::Watching)
            going.append({ Condition::Kind::Alarm, placed->id });
        if (alarmState() == AlarmState::Shut)
            going.append({ Condition::Kind::ValvesShut, placed->id });
    }
    if (m_night)
        going.append({ Condition::Kind::NightPressure, QString() });
    if (m_drop)
        going.append({ Condition::Kind::PressureDrop, QString() });
    for (const Line line : { Line::Cold, Line::Hot }) {
        if (riserFlow(line) <= -MinShownFlow)
            going.append({ Condition::Kind::Backflow, riserId(line) });
    }
    for (const QString &id : m_project.partIds()) {
        if (openShare(id) <= CloggedShare)
            going.append({ Condition::Kind::Clogged, id });
    }
    m_conditions.removeIf([&](const Condition &condition) { return !going.contains(condition); });
    for (const Condition &condition : going) {
        if (!m_conditions.contains(condition))
            m_conditions.append(condition);
    }
}
