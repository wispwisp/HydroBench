// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/simulation.h"

#include <QLineF>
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

// The steps of stepLitres a mesh has closed by with the dirt of that many litres, past its floor
// too. The 1e-9 lets a step cut at its exact moment count, as a cistern's does.
double meshSteps(double litres, double stepLitres)
{
    return std::floor((litres + 1e-9) / stepLitres);
}

// The nodes the network's elements link to that node (either way, any state) at above 1e-9 bar.
QSet<int> linkedTo(const Network &network, const Solution &solution, int node)
{
    QSet<int> linked{ node };
    for (bool grew = true; grew;) {
        grew = false;
        for (const Element &element : network.elements) {
            if (element.from == OpenAir || element.to == OpenAir
                || linked.contains(element.from) == linked.contains(element.to))
                continue;
            linked << element.from << element.to;
            grew = true;
        }
    }
    linked.removeIf([&](int linkedNode) { return solution.pressures[linkedNode] <= 1e-9; });
    return linked;
}

// Whether something rated that many bar breaks at the pressure: strictly above its rating. The 1e-9
// keeps the solve's rounding from taking something held at its rating above it.
bool breaksAt(double bar, double rated)
{
    return bar > rated + 1e-9;
}

// The point half of the route's length along it.
QPointF halfway(const QList<QPointF> &route)
{
    double left = 0;
    for (qsizetype i = 1; i < route.size(); ++i)
        left += QLineF(route[i - 1], route[i]).length() / 2;
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QLineF leg(route[i - 1], route[i]);
        if (left < leg.length())
            return leg.pointAt(left / leg.length());
        left -= leg.length();
    }
    return route.value(0);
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

double closingShare(double lengthM, double seconds)
{
    const double reflection = 2 * lengthM / WaveSpeed; // s, the wave's way there and back
    return seconds <= reflection ? 1 : reflection / seconds;
}

int outletNumber(QStringView port)
{
    return port.startsWith(u"outlet-"_s) ? port.mid(7).toInt() : 0;
}

Simulation::Simulation(const Project &project, QObject *parent)
    : QObject(parent)
    , m_project(project)
{
    connect(&m_project, &Project::changed, this, &Simulation::onProjectChanged);
    connect(&m_project, &Project::replaced, this, &Simulation::forget);
    solve();
}

double Simulation::riserPressure(Line line) const
{
    const QString riser = riserId(line);
    if (line == Line::Cold && m_drop)
        return m_project.value(riser, EngineeringValue::DropPressure);
    return m_project.value(
            riser, m_night ? EngineeringValue::NightPressure : EngineeringValue::DayPressure);
}

bool Simulation::setNightPressure(bool on)
{
    if (m_night == on)
        return false;
    m_night = on;
    logRisers(on ? SimulationEvent::Kind::NightOn : SimulationEvent::Kind::NightOff);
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
    logRisers(on ? SimulationEvent::Kind::DropOn : SimulationEvent::Kind::DropOff);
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
    forget();
    solve();
}

void Simulation::forget()
{
    m_night = false;
    m_drop = false;
    m_open.clear();
    m_on.clear();
    m_faults.clear();
    m_damage.clear();
    m_level.clear();
    m_litres.clear();
    m_caught.clear();
    m_fouling.clear();
    m_puddles.clear();
    m_controllers.clear();
    m_shutByAlarm.clear();
    m_conditions.clear();
    m_knock = {};
    m_testMode = false;
    m_plugged = false;
    m_pump.reset();
    m_needle = 0;
    m_stretch = 0;
    dropTest();
    m_elapsed = 0;
    m_events.clear();
    m_problems.clear();
}

bool Simulation::setTestMode(bool on)
{
    if (m_testMode == on)
        return false;
    m_testMode = on;
    log({ .kind = on ? SimulationEvent::Kind::TestModeOn : SimulationEvent::Kind::TestModeOff });
    if (!on) {
        m_pump.reset();
        m_needle = 0;
        m_stretch = 0;
        m_plugged = false; // the fixtures were switched off when plugged
        dropTest();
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
    log({ .kind = SimulationEvent::Kind::OutletsPlugged });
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
    log({ .kind = SimulationEvent::Kind::PumpAttached,
          .object = port.id,
          .outlet = outletNumber(port.port) });
    dropTest();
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
    log({ .kind = SimulationEvent::Kind::PumpDetached });
    dropTest();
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
    if (m_stage == TestStage::None || m_stage == TestStage::Done) {
        dropTest();
        m_stage = TestStage::Pumping;
        m_testLine = pumpLine();
        logTest(SimulationEvent::Kind::TestPumping);
    }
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

TestStage Simulation::testStage() const
{
    return m_stage;
}

double Simulation::stageTimeLeft() const
{
    const bool running = m_stage == TestStage::Holding || m_stage == TestStage::Working;
    return running ? m_stageEnd - m_elapsed : 0;
}

TestResult Simulation::testResult() const
{
    TestResult result;
    if (!m_pump)
        return result;
    result.line = pumpLine();
    for (const Built::Opening &opening : m_built.openings) {
        if (m_testLeaks.contains(opening.leak.key))
            result.leaks.append(m_testLeaks.value(opening.leak.key));
    }

    const auto held = [this](const QString &id, QStringView port) {
        return m_held.value(portKey(id, port));
    };
    const auto holdAll = [&](TestSection &section, const QString &id) {
        for (const PortSpec &port : partType(id)->ports)
            section.highest = std::max(section.highest, held(id, port.name));
    };
    TestSection section;
    for (const PlacedPart &part : m_project.lineParts(result.line)) {
        const PartType &type = *partType(part.id);
        const PlacedPart *side = m_project.sidePart(part.id);
        if (!type.oneWay && !type.setPoint) {
            holdAll(section, part.id);
            if (side)
                holdAll(section, side->id);
            continue;
        }
        // A cut: its upper port closes the section above, its lower port opens the next. A side
        // port, and the part on it, go with the port build() merges it with.
        const QString upper = part.flipped ? u"out"_s : u"in"_s;
        const QString sideWith = type.setPoint ? u"out"_s : u"in"_s;
        TestSection next{ part.id, QString(), 0 };
        for (const PortSpec &port : type.ports) {
            const bool up = (port.name == u"side"_s ? sideWith : port.name) == upper;
            TestSection &into = up ? section : next;
            into.highest = std::max(into.highest, held(part.id, port.name));
        }
        if (side)
            holdAll(sideWith == upper ? section : next, side->id);
        section.below = part.id;
        result.sections.append(section);
        section = next;
    }
    for (const PlacedPart &manifoldPart : m_project.manifold(result.line))
        holdAll(section, manifoldPart.id);
    if (const PlacedPart *end = m_project.manifoldEnd(result.line))
        holdAll(section, end->id);
    result.sections.append(section);

    for (const QString &id : testParts(result.line)) {
        if (std::ranges::none_of(partType(id)->ports,
                                 [&](const PortSpec &port) { return held(id, port.name) > 0; }))
            result.untestedParts << id;
    }
    for (const Pipe &pipe : m_project.pipes()) {
        if (m_project.pipeLine(pipe.id) == result.line && m_held.value(pipe.id) <= 0)
            result.untestedPipes << pipe.id;
    }
    return result;
}

QStringList Simulation::ratedBelow(double bar) const
{
    QStringList pressed;
    if (!feeds())
        return pressed;
    Built built = build();
    built.network.sources.insert(built.pumpNode, bar);
    const Solution solution = solveNetwork(built.network);
    const QSet<int> reach = linkedTo(built.network, solution, built.pumpNode);
    for (const Built::Breakable &item : built.breakables) {
        const auto above = [&](int node) {
            return reach.contains(node) && breaksAt(solution.pressures[node], item.rated);
        };
        if (std::ranges::any_of(item.nodes, above))
            pressed << item.object;
    }
    return pressed;
}

TestChecks Simulation::testChecks() const
{
    TestChecks checks;
    // With a pump on, only its line is tested; the other one is not touched.
    const QStringList pumpParts = m_pump ? testParts(pumpLine()) : QStringList();
    const auto tested = [&](const QString &id) { return !m_pump || pumpParts.contains(id); };
    for (const QString &id : m_project.partIds()) {
        if (!tested(id))
            continue;
        const PartType &type = *partType(id);
        if (type.counts)
            checks.meters << id;
        if ((type.scale && type.mount == Mount::Side) || type.softensKnock)
            checks.fitted << id;
    }
    for (const PortRef &port : pumpPorts()) {
        if (port == m_pump || !tested(port.id))
            continue;
        const PartType &type = *partType(port.id);
        const bool shutOutlet = type.mount == Mount::Manifold && port.port.startsWith(u"outlet-"_s)
                && hasValve(port.id, port.port.mid(7).toInt())
                && !isOpen(port.id, port.port.mid(7).toInt());
        const bool shutOut = port.port == u"out"_s && hasValve(port.id) && !isOpen(port.id);
        if (!shutOutlet && !shutOut)
            checks.open.append(port);
    }
    for (const Line line : { Line::Cold, Line::Hot }) {
        if (m_pump && line != pumpLine())
            continue;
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
    if (m_pump && !testParts(pumpLine()).contains(id))
        return false;
    if (outlet == 0) {
        if (firstValve(Line::Cold) == id || firstValve(Line::Hot) == id)
            return true;
        // Shut, it keeps that port closed for check 2, as an outlet's valve does.
        const PortRef out{ id.toString(), u"out"_s };
        return hasValve(id) && out != m_pump && pumpPorts().contains(out);
    }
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
        return m_pump->port == u"out"_s;
    const QList<PlacedPart> &parts = m_project.lineParts(line);
    const auto position = [&](const QString &id) {
        return std::ranges::find(parts, id, &PlacedPart::id) - parts.begin();
    };
    // A part not in the line's list is a manifold section or its end, below every valve.
    return position(part) > position(valve);
}

bool Simulation::feeds() const
{
    return (m_plugged || m_project.fixtures().isEmpty()) && isBelowFirstValve()
            && !isOpen(firstValve(pumpLine()));
}

QSet<int> Simulation::pumpReach() const
{
    if (m_built.pumpNode < 0)
        return {};
    return linkedTo(m_built.network, m_solution, m_built.pumpNode);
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

QStringList Simulation::testParts(Line line) const
{
    QStringList ids;
    for (const PlacedPart &part : m_project.lineParts(line)) {
        ids << part.id;
        if (const PlacedPart *side = m_project.sidePart(part.id))
            ids << side->id;
    }
    for (const PlacedPart &section : m_project.manifold(line))
        ids << section.id;
    if (const PlacedPart *end = m_project.manifoldEnd(line))
        ids << end->id;
    return ids;
}

bool Simulation::testWatch(bool timed)
{
    if (m_stage == TestStage::None)
        return false;
    if (!timed && !testChecks().ready()) {
        dropTest();
        return false;
    }
    if (m_stage == TestStage::Done)
        return false;

    const QSet<int> reach = pumpReach();
    const auto record = [&](const QString &key, int node) {
        if (reach.contains(node))
            m_held.insert(key, std::max(m_held.value(key), m_solution.pressures[node]));
    };
    const Line line = pumpLine();
    // The pump's own port never counts: a part is tested only where its water got beyond it.
    const QString pumpPort = portKey(m_pump->id, m_pump->port);
    for (const QString &id : testParts(line)) {
        for (const PortSpec &port : partType(id)->ports) {
            const QString key = portKey(id, port.name);
            if (key != pumpPort)
                record(key, m_built.nodes.value(key, -1));
        }
    }
    for (const Pipe &pipe : m_project.pipes()) {
        if (m_project.pipeLine(pipe.id) == line)
            record(pipe.id, m_built.nodes.value(portKey(pipe.outlet.id, pipe.outlet.port), -1));
    }
    for (const Built::Opening &opening : m_built.openings) {
        Leak leak = opening.leak;
        leak.flow = m_solution.flows[opening.element];
        if (leak.flow >= LeakingFlow && !m_testLeaks.contains(leak.key)
            && reach.contains(m_built.network.elements[opening.element].from))
            m_testLeaks.insert(leak.key, leak);
    }

    const auto testValue
            = [this](EngineeringValue value) { return m_project.value(pressureTestId(), value); };
    const double hold = 60 * testValue(EngineeringValue::HoldMinutes); // s
    // The stages, chained, so that a stage 1 that ends with the needle already down starts stage 2
    // at once. The 1e-9 lets a stroke that lands on a pressure, and a moment cut at a stage's end,
    // count.
    if (m_stage == TestStage::Pumping
        && m_needle >= testValue(EngineeringValue::TestPressure) - 1e-9) {
        m_stage = TestStage::Holding;
        m_stageEnd = m_elapsed + hold;
        logTest(SimulationEvent::Kind::TestHolding, m_needle);
    }
    if (m_stage == TestStage::Holding && m_elapsed >= m_stageEnd - 1e-9) {
        m_stage = TestStage::Lowering;
        logTest(SimulationEvent::Kind::TestLowering, testValue(EngineeringValue::WorkingPressure));
    }
    if (m_stage == TestStage::Lowering
        && m_needle <= testValue(EngineeringValue::WorkingPressure) + 1e-9) {
        m_stage = TestStage::Working;
        m_stageEnd = m_elapsed + hold;
        logTest(SimulationEvent::Kind::TestWorking, m_needle);
    }
    if (m_stage == TestStage::Working && m_elapsed >= m_stageEnd - 1e-9) {
        m_stage = TestStage::Done;
        logTest(testResult().passed() ? SimulationEvent::Kind::TestPassed
                                      : SimulationEvent::Kind::TestFailed);
        return true;
    }
    return false;
}

void Simulation::dropTest()
{
    if (m_stage != TestStage::None && m_stage != TestStage::Done)
        logTest(SimulationEvent::Kind::TestDropped);
    m_stage = TestStage::None;
    m_held.clear();
    m_testLeaks.clear();
}

void Simulation::onProjectChanged()
{
    dropTest();
    m_routes.clear();
    if (m_pump && !pumpPorts().contains(*m_pump)) {
        m_pump.reset();
        m_needle = 0;
        m_stretch = 0;
        log({ .kind = SimulationEvent::Kind::PumpDetached });
    }
    drive(0); // a valve whose time has passed by now shuts at once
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
    log({ .kind = open ? SimulationEvent::Kind::ValveOpened : SimulationEvent::Kind::ValveShut,
          .object = id,
          .outlet = outlet });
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
    const bool cistern = m_project.catalog().fixture(fixture->type)->tank > 0;
    if (cistern) {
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
    if (on)
        log({ .kind = cistern ? SimulationEvent::Kind::Flushed : SimulationEvent::Kind::SwitchedOn,
              .object = fixtureId });
    else if (knocks && !m_knock.lines.isEmpty())
        log({ .kind = SimulationEvent::Kind::KnockedOff, .object = fixtureId, .knock = m_knock });
    else
        log({ .kind = SimulationEvent::Kind::SwitchedOff, .object = fixtureId });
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

Supply Simulation::supply(QStringView fixtureId) const
{
    const PlacedFixture *fixture = m_project.fixture(fixtureId);
    if (!fixture || !isOn(fixtureId))
        return Supply::Off;
    const double shown = std::round(100 * pressure(fixtureId, u"cold"_s));
    const double minimum
            = std::round(100 * m_project.value(fixture->id, EngineeringValue::MinPressure));
    if (shown == 0)
        return Supply::NoWater;
    return shown < minimum ? Supply::Weak : Supply::Enough;
}

double Simulation::sectionFlow(QStringView sectionId) const
{
    const PartType *type = partType(sectionId);
    if (!type || type->mount != Mount::Manifold)
        return 0;
    double flow = elementFlow(sectionId);
    for (int outlet = 1; type->port(outletPort(outlet)); ++outlet)
        flow += elementFlow(portKey(sectionId, outletPort(outlet)));
    for (const Built::Opening &opening : m_built.openings) {
        if (opening.leak.kind == LeakKind::Damage && opening.leak.id == sectionId)
            flow += m_solution.flows[opening.element];
    }
    return flow;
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
    log({ .kind = fault == FixtureFault::None ? SimulationEvent::Kind::FaultRemoved
                                              : SimulationEvent::Kind::FaultSet,
          .object = fixtureId,
          .fault = fault });
    solve();
    return true;
}

FixtureFault Simulation::fault(QStringView fixtureId) const
{
    return m_faults.value(fixtureId, FixtureFault::None);
}

std::optional<Break> Simulation::breakOf(const QString &object) const
{
    const auto item = std::ranges::find(m_built.breakables, object, &Built::Breakable::object);
    if (item == m_built.breakables.end() || !m_damage.contains(item->made))
        return std::nullopt;
    return m_damage.value(item->made);
}

QStringList Simulation::broken() const
{
    QStringList objects;
    for (const Built::Breakable &item : m_built.breakables) {
        if (m_damage.contains(item.made))
            objects << item.object;
    }
    return objects;
}

double Simulation::damagePressure(QStringView partId) const
{
    return breakOf(partId.toString()).value_or(Break{}).at;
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
    log({ .kind = SimulationEvent::Kind::Mopped });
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

QStringList Simulation::motorizedValves() const
{
    QStringList valves = m_project.partIds();
    valves.removeIf([this](const QString &id) { return !isMotorized(id); });
    return valves;
}

QStringList Simulation::valvesToReopen() const
{
    if (!holdsValves())
        return {};
    QStringList valves = motorizedValves();
    if (alarmState() == AlarmState::Closing)
        valves.removeIf([this](const QString &id) { return !m_shutByAlarm.contains(id); });
    return valves;
}

bool Simulation::resetController()
{
    LeakController *controller = placedController();
    if (!controller)
        return false;
    QStringList valves = valvesToReopen();
    if (controller->reset(!wetSensors().isEmpty()) != AlarmChange::Cleared)
        return false;
    valves.removeIf([this](const QString &id) { return isOpen(id); }); // placed since the alarm
    for (const QString &id : std::as_const(valves))
        m_open.insert(valveKey(id, 0), true);
    log({ .kind = SimulationEvent::Kind::ControllerReset,
          .object = m_project.controller()->id,
          .objects = valves });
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
    const PartType *type = partType(partId);
    if (!type || type->mesh == Mesh::None)
        return 1;
    const double stepLitres = m_project.value(partId.toString(), EngineeringValue::ClogLitres);
    return std::max(MinOpenShare, 1 - MeshStepShare * meshSteps(caught(partId), stepLitres));
}

bool Simulation::dirtReaches(QStringView partId) const
{
    for (const Line line : { Line::Cold, Line::Hot }) {
        bool meshAbove = false;
        for (const PlacedPart &part : m_project.lineParts(line)) {
            if (part.id == partId)
                return !meshAbove;
            meshAbove = meshAbove || partType(part.id)->mesh != Mesh::None;
        }
    }
    return false;
}

double Simulation::fouling(QStringView partId) const
{
    return m_fouling.value(partId);
}

bool Simulation::isFouled(QStringView partId) const
{
    const PartType *type = partType(partId);
    // The 1e-9 lets a moment cut at the litres count, as a mesh's step does.
    return type && type->fouls
            && fouling(partId) + 1e-9
            >= m_project.value(partId.toString(), EngineeringValue::FoulLitres);
}

bool Simulation::isWaterOff(QStringView partId) const
{
    return pressure(partId, u"in"_s) < WaterOffPressure
            && pressure(partId, u"out"_s) < WaterOffPressure;
}

bool Simulation::cleanStrainer(const QString &id)
{
    const PartType *type = partType(id);
    const bool cleans = type
            && (type->mesh == Mesh::Flushable || (type->mesh == Mesh::Cleanable && isWaterOff(id)));
    if (!cleans || caught(id) <= 0)
        return false;
    m_caught.remove(id);
    log({ .kind = SimulationEvent::Kind::StrainerCleaned, .object = id, .mesh = type->mesh });
    solve();
    return true;
}

bool Simulation::replaceBroken(const QString &object)
{
    const auto item = std::ranges::find(m_built.breakables, object, &Built::Breakable::object);
    if (item == m_built.breakables.end() || !m_damage.contains(item->made))
        return false;
    makeNew(*item);
    dropTest();
    solve();
    return true;
}

bool Simulation::replaceAllBroken()
{
    bool any = false;
    for (const Built::Breakable &item : m_built.breakables) {
        if (!m_damage.contains(item.made))
            continue;
        makeNew(item);
        any = true;
    }
    if (!any)
        return false;
    dropTest();
    solve();
    return true;
}

void Simulation::makeNew(const Built::Breakable &item)
{
    m_damage.remove(item.made);
    m_litres.remove(item.object);
    m_caught.remove(item.object);
    m_fouling.remove(item.object);
    log({ .kind = SimulationEvent::Kind::Replaced, .object = item.object });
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
                const double stepLitres = m_project.value(id, EngineeringValue::ClogLitres);
                const double next = (meshSteps(caught(id), stepLitres) + 1) * stepLitres;
                moment = std::min(moment, (next - caught(id)) / flow * 60);
            }
        }
        // And where a part that fouls has taken in its FoulLitres, as it stops holding its setting
        // there. Only water going down the line through it while dirt reaches it counts.
        QList<std::pair<QString, double>> dirtied; // by part, L/min down through it
        for (const Line line : { Line::Cold, Line::Hot }) {
            for (const PlacedPart &part : m_project.lineParts(line)) {
                if (!partType(part.id)->fouls || !dirtReaches(part.id))
                    continue;
                const double flow = part.flipped ? -partFlow(part.id) : partFlow(part.id);
                if (flow <= 0)
                    continue;
                dirtied.append({ part.id, flow });
                if (!isFouled(part.id)) {
                    const double litres = m_project.value(part.id, EngineeringValue::FoulLitres);
                    moment = std::min(moment, (litres - fouling(part.id)) / flow * 60);
                }
            }
        }
        // And where the controller's drive ends or the next motorized valve shuts.
        moment = std::min(moment, driveTimeLeft());
        if (alarmState() == AlarmState::Closing) {
            for (const QString &id : motorizedValves()) {
                const double time = m_project.value(id, EngineeringValue::DriveTime);
                if (isOpen(id))
                    moment = std::min(moment, time - alarm().driven());
            }
        }
        // And where the needle has moved by NeedleStep, as the pump's pressure changes there.
        const double needleLeft = m_needleUntil - m_elapsed;
        moment = std::min(moment, needleLeft);
        // And where the running stage ends.
        const double stageLeft = m_stage == TestStage::Holding || m_stage == TestStage::Working
                ? m_stageEnd - m_elapsed
                : std::numeric_limits<double>::infinity();
        moment = std::min(moment, stageLeft);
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
        for (const auto &[id, flow] : dirtied) {
            const bool fouled = isFouled(id);
            m_fouling[id] += flow * moment / 60;
            stepped = stepped || isFouled(id) != fouled;
        }
        QStringList full;
        for (const QString &id : filling) {
            const double tank = m_project.catalog().fixture(m_project.fixture(id)->type)->tank;
            const double level = tankLevel(id) + fixtureFlow(id) * moment / 60;
            // The moment was cut at the first full cistern; others are full when they match it.
            if (level >= tank - 1e-9) {
                m_level.insert(id, tank);
                m_on.insert(id, false);
                full << id;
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
        const bool staged = moment >= stageLeft - 1e-9; // as testWatch() counts a stage's end
        // The 1e-9 keeps a needle that lands on NeedleStep, as exact moments would.
        if (moved && m_needle < NeedleStep - 1e-9) {
            m_needle = 0;
            m_stretch = 0;
        }
        m_elapsed += moment;
        seconds -= moment;
        for (const QString &id : std::as_const(full))
            log({ .kind = SimulationEvent::Kind::TankFull, .object = id });
        const bool shut = drive(moment);
        if (!full.isEmpty() || shut || stepped || moved || staged) {
            solve(true);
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
            // A fouled reducer no longer holds its setting: a plain loss both ways.
            const ElementKind kind = type.oneWay          ? ElementKind::OneWay
                    : type.setPoint && !isFouled(part.id) ? ElementKind::Reducer
                                                          : ElementKind::Loss;
            const double loss = m_project.value(part.id, EngineeringValue::Loss);
            const double share = openShare(part.id);
            addElement(part.id,
                       { kind, node(part.id, u"in"_s), node(part.id, u"out"_s),
                         lossResistance(loss / (share * share), PartBore), part.setPoint });
        }
        for (const PlacedPart &section : m_project.manifold(line)) {
            const PartType &type = *partType(section.id);
            const double loss = m_project.value(section.id, EngineeringValue::Loss);
            const double outletLoss = m_project.value(section.id, EngineeringValue::OutletLoss);
            const int in = node(section.id, u"in"_s);
            addElement(section.id,
                       { ElementKind::Loss, in, node(section.id, u"out"_s),
                         lossResistance(loss, PartBore) });
            for (int outlet = 1; type.port(outletPort(outlet)); ++outlet) {
                if (isOpen(section.id, outlet))
                    addElement(portKey(section.id, outletPort(outlet)),
                               { ElementKind::Loss, in, node(section.id, outletPort(outlet)),
                                 lossResistance(outletLoss, PartBore) });
            }
        }
    }
    for (const Pipe &pipe : m_project.pipes()) {
        addElement(pipe.id,
                   { ElementKind::Loss, node(pipe.outlet.id, pipe.outlet.port),
                     node(pipe.inlet.id, pipe.inlet.port),
                     pipeResistance(pipe.length,
                                    m_project.value(pipe.id, EngineeringValue::InnerDiameter),
                                    m_project.value(pipe.id, EngineeringValue::Friction)) });
    }
    for (const PlacedFixture &fixture : m_project.fixtures()) {
        if (!isOn(fixture.id))
            continue;
        const QString inlet = catalog.fixture(fixture.type)->ports.first().name;
        const double flow = m_project.value(fixture.id, EngineeringValue::Flow);
        addElement(fixture.id,
                   { ElementKind::Loss, node(fixture.id, inlet), OpenAir,
                     m_project.value(fixture.id, EngineeringValue::MinPressure) / (flow * flow) });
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
    // fixture's faulty cold hose pours or drips, and whatever is broken seeps from its first node.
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
    const auto addBreakable = [&](const Built::Breakable &item, const auto &leakPoint) {
        built.breakables.append(item);
        if (m_damage.contains(item.made))
            addOpening({ item.kind, u"damage:"_s + item.object, item.object, QString(), 0,
                         leakPoint() },
                       item.nodes.first(), SeepResistance);
    };
    for (const Joint &joint : joints) {
        if (joint.fittings.isEmpty())
            continue;
        QStringList fittings;
        for (const LinkedFitting &linked : joint.fittings)
            fittings << linked.fitting;
        addBreakable({ LeakKind::JointDamage,
                       joint.key,
                       joint.key + u'/' + fittings.join(u'+'),
                       joint.ratedPressure,
                       { node(joint.b, joint.bPort) } },
                     [&] { return (joint.from + joint.to) / 2; });
    }
    for (const Pipe &pipe : m_project.pipes()) {
        addBreakable({ LeakKind::PipeDamage,
                       pipe.id,
                       pipe.id + u'/' + pipe.system,
                       m_project.value(pipe.id, EngineeringValue::RatedPressure),
                       { node(pipe.outlet.id, pipe.outlet.port),
                         node(pipe.inlet.id, pipe.inlet.port) } },
                     [&] {
                         if (m_routes.isEmpty())
                             m_routes = m_project.pipeRoutes();
                         return halfway(m_routes.value(pipe.id));
                     });
    }
    for (const QString &id : partIds) {
        const PartType &type = *partType(id);
        if (!type.ratedPressure)
            continue;
        QList<int> nodes;
        for (const PortSpec &port : type.ports)
            nodes << node(id, port.name);
        addBreakable({ LeakKind::Damage, id, id,
                       m_project.value(id, EngineeringValue::RatedPressure), nodes },
                     [&] { return m_project.partRect(id).center(); });
    }
    return built;
}

void Simulation::solve(bool timed)
{
    settle();
    const bool done = testWatch(timed);
    announce();
    if (done)
        emit testDone();
}

void Simulation::settle()
{
    // The pump holds no water of its own, or none is left: everything goes, the stretch too.
    if (!feeds() || m_needle <= 1e-9) {
        m_needle = 0;
        m_stretch = 0;
    }
    // What goes above its rating breaks and leaks from the next round on; damage only grows, so the
    // rounds end within one per thing that can break.
    bool damaged = true;
    while (damaged) {
        m_built = build();
        m_solution = solveNetwork(m_built.network);
        damaged = false;
        for (const Built::Breakable &item : m_built.breakables)
            damaged = press(item, highestPressure(item)) || damaged;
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

double Simulation::highestPressure(const Built::Breakable &item) const
{
    double highest = 0;
    for (const int node : item.nodes)
        highest = std::max(highest, m_solution.pressures[node]);
    return highest;
}

bool Simulation::press(const Built::Breakable &item, double bar)
{
    if (m_damage.contains(item.made) || !breaksAt(bar, item.rated))
        return false;
    m_damage.insert(item.made, { bar, item.rated });
    // Made another way it may have been broken before; this break has a line of its own.
    m_problems.removeIf([&](const Problem &problem) {
        return problem.object == item.object && problem.isBreak();
    });
    return true;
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

bool Simulation::knockReaches(const Built::Breakable &item, const LineKnock &hit) const
{
    if (item.kind == LeakKind::JointDamage) {
        const std::optional<Joint> joint = m_project.joint(item.object);
        return joint && hit.felt.contains(joint->a) && hit.felt.contains(joint->b);
    }
    const PortRef outlet = m_project.pipe(item.object)->outlet;
    return m_project.pipeLine(item.object) == hit.line
            && isOpen(outlet.id, outlet.port.mid(7).toInt()); // "outlet-<n>"
}

void Simulation::knock(const QString &fixtureId, const QHash<QString, double> &before)
{
    // Each pipe knocks its outlet's line by how much its flow dropped, softer the slower the close;
    // a line takes the largest.
    const double closing = m_project.value(fixtureId, EngineeringValue::ClosingTime); // s
    std::array<double, 2> spikes{}; // bar, by Line; 0: no knock
    for (const auto &[pipeId, flow] : before.asKeyValueRange()) {
        const double drop = std::abs(flow - pipeFlow(pipeId));
        if (drop < MinShownFlow)
            continue;
        const double inner = m_project.value(pipeId, EngineeringValue::InnerDiameter);
        const double share = closingShare(m_project.pipe(pipeId)->length, closing);
        double &spike = spikes[static_cast<std::size_t>(m_project.pipeLine(pipeId))];
        spike = std::max(spike, share * knockSpike(drop, inner));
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
        double through = 1; // the share the best arrestor lets through
        for (const QString &id : std::views::keys(reach)) {
            if (!partType(id)->softensKnock)
                continue;
            const double share = m_project.value(id, EngineeringValue::KnockShare) / 100;
            if (hit.arrestor.isEmpty() || share < through) {
                hit.arrestor = id;
                through = share;
            }
        }
        hit.spike *= through;
        for (const auto &[id, port] : reach) {
            const double felt = pressure(id, port) + hit.spike;
            hit.felt.insert(id, felt);
            hit.peak = std::max(hit.peak, felt);
        }
        for (const Built::Breakable &item : m_built.breakables) {
            if (item.kind == LeakKind::Damage)
                damaged = press(item, hit.felt.value(item.object)) || damaged;
            else if (knockReaches(item, hit))
                damaged = press(item, highestPressure(item) + hit.spike) || damaged;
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
    return placed ? &m_controllers[placed->id] : nullptr;
}

LeakController Simulation::alarm() const
{
    const PlacedPart *placed = m_project.controller();
    return placed ? m_controllers.value(placed->id) : LeakController();
}

double Simulation::driveTime() const
{
    const QStringList valves = motorizedValves();
    if (valves.isEmpty())
        return largestDriveTime(m_project.catalog());
    double longest = 0;
    for (const QString &id : valves) {
        // One this alarm has shut is not waited for, even with a longer time since.
        if (!m_shutByAlarm.contains(id))
            longest = std::max(longest, m_project.value(id, EngineeringValue::DriveTime));
    }
    return longest;
}

bool Simulation::drive(double seconds)
{
    LeakController *controller = placedController();
    if (!controller || controller->state() != AlarmState::Closing)
        return false;
    controller->setDriveTime(driveTime());
    const bool ended = controller->advance(seconds) == AlarmChange::Shut;
    QStringList shut;
    for (const QString &id : motorizedValves()) {
        const double left = m_project.value(id, EngineeringValue::DriveTime) - controller->driven();
        // The 1e-9 lets a moment cut at a valve's time count.
        if (!isOpen(id) || (!ended && left > 1e-9))
            continue;
        m_open.insert(valveKey(id, 0), false);
        m_shutByAlarm.insert(id);
        shut << id;
    }
    if (!shut.isEmpty())
        log({ .kind = SimulationEvent::Kind::ValvesShut,
              .object = m_project.controller()->id,
              .objects = shut });
    return ended || !shut.isEmpty();
}

void Simulation::watch()
{
    const QStringList wet = wetSensors();
    LeakController *controller = placedController();
    if (controller && controller->see(!wet.isEmpty()) == AlarmChange::Raised) {
        m_shutByAlarm.clear();
        controller->setDriveTime(driveTime());
    }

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
    for (const QString &id : m_project.partIds()) {
        if (isFouled(id))
            going.append({ Condition::Kind::Fouled, id });
    }
    m_conditions.removeIf([&](const Condition &condition) { return !going.contains(condition); });
    for (const Condition &condition : going) {
        if (!m_conditions.contains(condition))
            m_conditions.append(condition);
    }
    logProblems(going);
    emitLogged();
}
