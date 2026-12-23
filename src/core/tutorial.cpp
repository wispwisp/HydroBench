// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/tutorial.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include "core/board.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

// "cold:tee#2", "hot:tee#1/side", "fixture:kitchen-mixer" or "controller", taken apart.
struct ObjectRef
{
    enum class Kind : std::uint8_t { Part, Fixture, Controller };
    Kind kind = Kind::Controller;
    Line line = Line::Cold;
    QString type;
    int number = 1;
    bool side = false;
};

std::optional<ObjectRef> parseObject(const QString &reference)
{
    static const QRegularExpression partRe(u"^(cold|hot):([a-z0-9-]+)(?:#([0-9]+))?(/side)?$"_s);
    static const QRegularExpression fixtureRe(u"^fixture:([a-z0-9-]+)(?:#([0-9]+))?$"_s);
    ObjectRef ref;
    if (reference == u"controller")
        return ref;
    if (const auto m = partRe.match(reference); m.hasMatch()) {
        ref.kind = ObjectRef::Kind::Part;
        ref.line = m.captured(1) == u"hot" ? Line::Hot : Line::Cold;
        ref.type = m.captured(2);
        ref.side = !m.captured(4).isEmpty();
        if (!m.captured(3).isEmpty())
            ref.number = m.captured(3).toInt();
        return ref;
    }
    if (const auto m = fixtureRe.match(reference); m.hasMatch()) {
        ref.kind = ObjectRef::Kind::Fixture;
        ref.type = m.captured(1);
        if (!m.captured(2).isEmpty())
            ref.number = m.captured(2).toInt();
        return ref;
    }
    return std::nullopt;
}

// "<object>.<port>" as its two halves; the object half is "" when there is no port.
std::pair<QString, QString> splitPort(const QString &reference)
{
    static const QRegularExpression portRe(u"^(.+)\\.([a-z0-9-]+)$"_s);
    const auto m = portRe.match(reference);
    if (!m.hasMatch())
        return {};
    return { m.captured(1), m.captured(2) };
}

// Records an error unless the reference is well formed and names a type of the catalog.
void checkObject(const QString &reference, const Catalog &catalog, const QString &where,
                 QStringList &errors)
{
    const std::optional<ObjectRef> ref = parseObject(reference);
    if (!ref)
        errors << u"%1: bad reference %2"_s.arg(where, reference);
    else if ((ref->kind == ObjectRef::Kind::Part && !catalog.part(ref->type))
             || (ref->kind == ObjectRef::Kind::Fixture && !catalog.fixture(ref->type)))
        errors << u"%1: unknown type in reference %2"_s.arg(where, reference);
}

void checkPort(const QString &reference, const Catalog &catalog, const QString &where,
               QStringList &errors)
{
    const auto [object, port] = splitPort(reference);
    if (object.isEmpty())
        errors << u"%1: bad reference %2"_s.arg(where, reference);
    else
        checkObject(object, catalog, where, errors);
}

// Reads an object reference field; records an error when it is missing or badly formed.
QString objectField(const QJsonObject &o, const char *key, const Catalog &catalog,
                    const QString &where, QStringList &errors)
{
    const QString reference = o.value(QLatin1StringView(key)).toString();
    checkObject(reference, catalog, where, errors);
    return reference;
}

QString target(const QJsonObject &o, const Catalog &catalog, const QString &where,
               QStringList &errors)
{
    if (!o.contains("target")) {
        errors << u"%1: needs a target"_s.arg(where);
        return {};
    }
    return objectField(o, "target", catalog, where, errors);
}

// A value above zero, for the actions that need one.
double positiveValue(const QJsonObject &o, const QString &where, QStringList &errors)
{
    const double value = o.value("value").toDouble();
    if (!(value > 0))
        errors << u"%1: needs a value above 0"_s.arg(where);
    return value;
}

void parsePlace(TutorialAction &a, const QJsonObject &o, const Catalog &catalog,
                const QString &where, QStringList &errors)
{
    a.kind = TutorialAction::Kind::Place;
    a.part = o.value("part").toString();
    const PartType *type = catalog.part(a.part);
    if (!type)
        errors << u"%1: unknown part %2"_s.arg(where, a.part);
    if (o.contains("line")) {
        const QString line = o.value("line").toString();
        if (line == u"cold")
            a.line = Line::Cold;
        else if (line == u"hot")
            a.line = Line::Hot;
        else
            errors << u"%1: unknown line %2"_s.arg(where, line);
    }
    if (o.contains("after"))
        a.after = objectField(o, "after", catalog, where, errors);
    if (o.contains("host"))
        a.host = objectField(o, "host", catalog, where, errors);
    a.x = o.value("x").toDouble();
    if (!type)
        return;
    const bool placed = type->mount == Mount::Side ? !a.host.isEmpty()
            : type->mount == Mount::ManifoldEnd    ? a.line.has_value()
                                                   : a.line.has_value() || !a.after.isEmpty();
    const bool placeless = type->mount == Mount::Floor || type->mount == Mount::Board;
    if (!placed && !placeless)
        errors << u"%1: needs line, after or host"_s.arg(where);
}

TutorialAction parseAction(const QJsonObject &o, const Catalog &catalog, const QString &where,
                           QStringList &errors)
{
    using Kind = TutorialAction::Kind;
    using Until = TutorialAction::Until;
    TutorialAction a;
    a.automatic = o.value("auto").toBool(false);
    a.on = o.value("on").toBool(true);
    const QString kind = o.value("do").toString();

    if (kind == u"place") {
        parsePlace(a, o, catalog, where, errors);
    } else if (kind == u"remove") {
        a.kind = Kind::Remove;
        a.target = target(o, catalog, where, errors);
    } else if (kind == u"fixture") {
        a.kind = Kind::PlaceFixture;
        a.part = o.value("part").toString();
        a.x = o.value("x").toDouble();
        if (!catalog.fixture(a.part))
            errors << u"%1: unknown fixture %2"_s.arg(where, a.part);
    } else if (kind == u"pipe") {
        a.kind = Kind::Pipe;
        if (!o.contains("from") || !o.contains("to")) {
            errors << u"%1: needs from and to"_s.arg(where);
        } else {
            a.from = o.value("from").toString();
            a.to = o.value("to").toString();
            checkPort(a.from, catalog, where, errors);
            checkPort(a.to, catalog, where, errors);
        }
        a.system = o.value("system").toString();
        const auto known = std::any_of(catalog.pipes.begin(), catalog.pipes.end(),
                                       [&](const PipeType &p) { return p.id == a.system; });
        if (!known)
            errors << u"%1: unknown system %2"_s.arg(where, a.system);
    } else if (kind == u"joint") {
        a.kind = Kind::Joint;
        if (!o.contains("from") || !o.contains("to")) {
            errors << u"%1: needs from and to"_s.arg(where);
        } else {
            a.from = objectField(o, "from", catalog, where, errors);
            a.to = objectField(o, "to", catalog, where, errors);
        }
        if (o.contains("way")) { // without one the joint keeps its way
            const QString way = o.value("way").toString();
            if (way == u"plain")
                a.way = FittingWay::Plain;
            else if (way == u"union")
                a.way = FittingWay::Union;
            else if (way == u"extension")
                a.way = FittingWay::Extension;
            else
                errors << u"%1: unknown way %2"_s.arg(where, way);
        }
        a.nutSealing = o.value("nutSealing").toString();
        const auto known = std::any_of(catalog.sealings.begin(), catalog.sealings.end(),
                                       [&](const SealingType &s) { return s.id == a.nutSealing; });
        if (!a.nutSealing.isEmpty() && !known)
            errors << u"%1: unknown sealing %2"_s.arg(where, a.nutSealing);
    } else if (kind == u"valve") {
        a.kind = Kind::Valve;
        a.target = target(o, catalog, where, errors);
        a.outlet = o.value("outlet").toInt();
    } else if (kind == u"switch") {
        a.kind = Kind::Switch;
        a.target = target(o, catalog, where, errors);
    } else if (kind == u"fault") {
        a.kind = Kind::Fault;
        a.target = target(o, catalog, where, errors);
        const QString fault = o.value("fault").toString();
        if (fault == u"none")
            a.fault = FixtureFault::None;
        else if (fault == u"burstHose")
            a.fault = FixtureFault::BurstHose;
        else if (fault == u"drip")
            a.fault = FixtureFault::Drip;
        else
            errors << u"%1: unknown fault %2"_s.arg(where, fault);
    } else if (kind == u"mop") {
        a.kind = Kind::Mop;
    } else if (kind == u"reset") {
        a.kind = Kind::Reset;
    } else if (kind == u"nightPressure") {
        a.kind = Kind::NightPressure;
    } else if (kind == u"pressureDrop") {
        a.kind = Kind::PressureDrop;
    } else if (kind == u"testMode") {
        a.kind = Kind::TestMode;
    } else if (kind == u"plug") {
        a.kind = Kind::Plug;
    } else if (kind == u"attachPump") {
        a.kind = Kind::AttachPump;
        a.target = o.value("target").toString();
        checkPort(a.target, catalog, where, errors);
    } else if (kind == u"detachPump") {
        a.kind = Kind::DetachPump;
    } else if (kind == u"stroke") {
        a.kind = Kind::Stroke;
        a.value = positiveValue(o, where, errors);
    } else if (kind == u"release") {
        a.kind = Kind::Release;
        a.value = o.value("value").toDouble(-1); // 0 lets all the pressure out
        if (!(a.value >= 0))
            errors << u"%1: needs a value of 0 or more"_s.arg(where);
    } else if (kind == u"openPartsList") {
        a.kind = Kind::OpenPartsList;
    } else if (kind == u"wait") {
        a.kind = Kind::Wait;
        const QString until = o.value("until").toString();
        if (until == u"seconds") {
            a.until = Until::Seconds;
            a.value = positiveValue(o, where, errors);
        } else if (until == u"firstHoldOver") {
            a.until = Until::FirstHoldOver;
        } else if (until == u"testDone") {
            a.until = Until::TestDone;
        } else if (until == u"controllerShut") {
            a.until = Until::ControllerShut;
        } else {
            errors << u"%1: unknown wait %2"_s.arg(where, until);
        }
    } else {
        errors << u"%1: unknown kind %2"_s.arg(where, kind);
    }
    return a;
}

} // namespace

TutorialLoad loadTutorial(const QByteArray &json, const Catalog &catalog)
{
    TutorialLoad load;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        load.errors << u"tutorial: parse error: %1"_s.arg(
                parseError.error != QJsonParseError::NoError ? parseError.errorString()
                                                             : u"root must be an object"_s);
        return load;
    }
    if (doc.object().value("version").toInt(0) != 1) {
        load.errors << u"tutorial: version must be 1"_s;
        return load;
    }
    QSet<QString> ids;
    const QJsonArray steps = doc.object().value("steps").toArray();
    for (int i = 0; i < steps.size(); ++i) {
        const QJsonObject so = steps.at(i).toObject();
        const QString where = u"step %1"_s.arg(i + 1);
        TutorialStep step;
        step.id = so.value("id").toString();
        step.title = so.value("title").toString();
        step.text = so.value("text").toString();
        step.result = so.value("result").toString();
        step.ending = so.value("ending").toBool(false);
        if (step.id.isEmpty() || step.title.isEmpty() || step.text.isEmpty())
            load.errors << u"%1: needs id, title and text"_s.arg(where);
        else if (ids.contains(step.id))
            load.errors << u"%1: duplicate id %2"_s.arg(where, step.id);
        ids.insert(step.id);
        const QJsonArray actions = so.value("actions").toArray();
        for (int j = 0; j < actions.size(); ++j)
            step.actions << parseAction(actions.at(j).toObject(), catalog,
                                        u"%1 action %2"_s.arg(where).arg(j + 1), load.errors);
        load.steps << step;
    }
    if (!load.steps.isEmpty() && !load.steps.last().ending)
        load.errors << u"step %1: last step must be ending"_s.arg(load.steps.size());
    return load;
}

const QList<TutorialStep> &embeddedTutorial()
{
    static const QList<TutorialStep> steps = [] {
        QFile file(u":/tutorial/apartment.json"_s);
        if (!file.open(QIODevice::ReadOnly))
            qFatal("missing embedded tutorial");
        const TutorialLoad load = loadTutorial(file.readAll(), embeddedCatalog());
        if (!load.errors.isEmpty())
            qFatal("broken embedded tutorial:\n%s", qPrintable(load.errors.join(u'\n')));
        return load.steps;
    }();
    return steps;
}

Tutorial::Tutorial(QList<TutorialStep> steps, Project &project, Simulation &simulation,
                   QObject *parent)
    : QObject(parent)
    , m_steps(std::move(steps))
    , m_project(project)
    , m_simulation(simulation)
{
    connect(&m_project, &Project::changed, this, &Tutorial::tick);
    connect(&m_simulation, &Simulation::solved, this, &Tutorial::tick);
    connect(&m_simulation, &Simulation::advanced, this, &Tutorial::tick);
    noteWait();
}

const QList<TutorialStep> &Tutorial::steps() const
{
    return m_steps;
}

QString Tutorial::objectId(const QString &reference) const
{
    const std::optional<ObjectRef> ref = parseObject(reference);
    if (!ref)
        return {};
    if (ref->kind == ObjectRef::Kind::Controller)
        return m_project.controller() ? m_project.controller()->id : QString();
    if (ref->kind == ObjectRef::Kind::Fixture) {
        int seen = 0;
        for (const PlacedFixture &f : m_project.fixtures()) {
            if (f.type == ref->type && ++seen == ref->number)
                return f.id;
        }
        return {};
    }
    // line parts top to bottom, then the manifold's sections, then its end
    QList<PlacedPart> parts = m_project.lineParts(ref->line);
    parts << m_project.manifold(ref->line);
    if (const PlacedPart *end = m_project.manifoldEnd(ref->line))
        parts << *end;
    int seen = 0;
    for (const PlacedPart &p : parts) {
        if (p.type != ref->type || ++seen != ref->number)
            continue;
        if (!ref->side)
            return p.id;
        const PlacedPart *side = m_project.sidePart(p.id);
        return side ? side->id : QString();
    }
    return {};
}

std::optional<PortRef> Tutorial::portRef(const QString &reference) const
{
    const auto [object, port] = splitPort(reference);
    const QString id = objectId(object);
    if (id.isEmpty())
        return std::nullopt;
    return PortRef{ id, port };
}

QString Tutorial::jointKey(const QString &from, const QString &to) const
{
    const QString a = objectId(from);
    const QString b = objectId(to);
    if (a.isEmpty() || b.isEmpty())
        return {};
    for (const Joint &joint : m_project.joints()) {
        if ((joint.a == a && joint.b == b) || (joint.a == b && joint.b == a))
            return joint.key;
    }
    return {};
}

std::optional<Spot> Tutorial::spot(const TutorialAction &action) const
{
    const PartType *type = m_project.catalog().part(action.part);
    if (action.kind != TutorialAction::Kind::Place || !type)
        return std::nullopt;
    switch (type->mount) {
    case Mount::Line:
    case Mount::Manifold: {
        if (action.after.isEmpty())
            return action.line ? std::optional(Spot{ .line = *action.line }) : std::nullopt;
        const std::optional<Spot> above = m_project.spot(objectId(action.after));
        if (!above)
            return std::nullopt;
        return Spot{ .line = above->line, .index = above->index + 1 };
    }
    case Mount::ManifoldEnd:
        return action.line ? std::optional(Spot{ .line = *action.line }) : std::nullopt;
    case Mount::Side: {
        const QString host = objectId(action.host);
        return host.isEmpty() ? std::nullopt : std::optional(Spot{ .host = host });
    }
    case Mount::Floor:
        return Spot{ .x = action.x };
    case Mount::Board:
        return Spot{};
    }
    return std::nullopt;
}

Refusal Tutorial::check(const UserAction &action) const
{
    using Reason = Refusal::Reason;
    using UKind = UserAction::Kind;
    using Kind = TutorialAction::Kind;
    switch (action.kind) {
    case UKind::Undo:
    case UKind::Redo:
    case UKind::New:
    case UKind::Open:
        return { Reason::Locked };
    case UKind::Speed:
        return { Reason::Clock };
    case UKind::Save: {
        const bool ending = m_step >= 0 && m_step < m_steps.size() && m_steps.at(m_step).ending;
        return { ending ? Reason::None : Reason::Locked };
    }
    default:
        break;
    }
    if (isWaiting())
        return { Reason::Waiting };
    const TutorialAction *next = nextAction();
    if (!next)
        return { Reason::NotNow };

    const auto yes = [](bool ok) { return Refusal{ ok ? Reason::None : Reason::WrongPlace, {} }; };
    const auto kindIs = [&](Kind kind) { return next->kind == kind; };
    switch (action.kind) {
    case UKind::PlacePart: {
        if (!kindIs(Kind::Place))
            break;
        const std::optional<Spot> want = spot(*next);
        const PartType *type = m_project.catalog().part(next->part);
        if (!want || !type || action.type != next->part)
            return { Reason::WrongPlace };
        switch (type->mount) {
        case Mount::Line:
        case Mount::Manifold:
            return yes(action.spot.line == want->line && action.spot.index == want->index);
        case Mount::Side:
            return yes(action.spot.host == want->host);
        case Mount::ManifoldEnd:
            return yes(action.spot.line == want->line);
        case Mount::Floor:
            return yes(std::abs(action.spot.x - want->x) <= TutorialFixtureMargin);
        case Mount::Board:
            return yes(true); // the controller has one place
        }
        break;
    }
    case UKind::PlaceFixture:
        if (kindIs(Kind::PlaceFixture))
            return yes(action.type == next->part
                       && std::abs(action.spot.x - next->x) <= TutorialFixtureMargin);
        break;
    case UKind::DeletePart:
        if (kindIs(Kind::Remove))
            return yes(action.id == objectId(next->target));
        break;
    case UKind::AddPipe: {
        if (!kindIs(Kind::Pipe))
            break;
        if (portRef(next->from) != std::optional(action.outlet)
            || portRef(next->to) != std::optional(action.inlet))
            return { Reason::WrongPlace };
        if (action.type != next->system)
            return { Reason::WrongSystem, next->system };
        return {};
    }
    case UKind::EditJoint:
        if (kindIs(Kind::Joint))
            return yes(action.joint == jointKey(next->from, next->to));
        break;
    case UKind::SetValve:
        if (kindIs(Kind::Valve))
            return yes(action.id == objectId(next->target) && action.valveOutlet == next->outlet
                       && action.on == next->on);
        break;
    case UKind::SwitchFixture:
        if (kindIs(Kind::Switch))
            return yes(action.id == objectId(next->target) && action.on == next->on);
        break;
    case UKind::SetFault:
        if (kindIs(Kind::Fault))
            return yes(action.id == objectId(next->target) && action.fault == next->fault);
        break;
    case UKind::Mop:
        if (kindIs(Kind::Mop))
            return {};
        break;
    case UKind::ResetController:
        if (kindIs(Kind::Reset))
            return yes(action.id == objectId(u"controller"_s));
        break;
    case UKind::NightPressure:
        if (kindIs(Kind::NightPressure))
            return yes(action.on == next->on);
        break;
    case UKind::PressureDrop:
        if (kindIs(Kind::PressureDrop))
            return yes(action.on == next->on);
        break;
    case UKind::PressureTest:
        if (kindIs(Kind::TestMode))
            return yes(action.on == next->on);
        break;
    case UKind::PlugOutlets:
        if (kindIs(Kind::Plug))
            return {};
        break;
    case UKind::AttachPump:
        // The panel's button asks with no port; the board asks with the port.
        if (kindIs(Kind::AttachPump))
            return yes(action.outlet == PortRef{}
                       || portRef(next->target) == std::optional(action.outlet));
        break;
    case UKind::DetachPump:
        if (kindIs(Kind::DetachPump))
            return {};
        break;
    case UKind::Stroke:
        if (kindIs(Kind::Stroke))
            return {};
        break;
    case UKind::Release:
        if (kindIs(Kind::Release))
            return {};
        break;
    default:
        break;
    }
    return { Reason::NotNow };
}

bool Tutorial::partsListOpened()
{
    const TutorialAction *action = nextAction();
    if (!action || action->kind != TutorialAction::Kind::OpenPartsList)
        return false;
    const bool wasBusy = std::exchange(m_busy, true);
    ++m_done;
    noteWait();
    tickOff();
    m_busy = wasBusy;
    emit progressed();
    return true;
}

int Tutorial::step() const
{
    return m_step;
}

const TutorialAction *Tutorial::nextAction() const
{
    if (m_step < 0 || m_step >= m_steps.size())
        return nullptr;
    const auto &actions = m_steps.at(m_step).actions;
    return m_done < actions.size() ? &actions.at(m_done) : nullptr;
}

bool Tutorial::isStepDone() const
{
    return nextAction() == nullptr;
}

bool Tutorial::isWaiting() const
{
    const TutorialAction *next = nextAction();
    return next && next->kind == TutorialAction::Kind::Wait;
}

void Tutorial::noteWait()
{
    if (isWaiting())
        m_waitStart = m_simulation.elapsed();
}

bool Tutorial::goTo(int step)
{
    if (step < 0 || step >= m_steps.size())
        return false;
    const bool wasBusy = std::exchange(m_busy, true);
    bool ok = true;
    m_project.replace(Project(m_project.catalog()));
    for (int i = 0; i < step; ++i) {
        for (const TutorialAction &action : m_steps.at(i).actions) {
            m_waitStart = m_simulation.elapsed();
            ok = perform(action) && ok;
        }
    }
    m_step = step;
    m_done = 0;
    noteWait();
    tickOff();
    // tickOff stops on an automatic item only when performing it failed: the page is stuck there.
    const TutorialAction *next = nextAction();
    if (next && next->automatic && next->kind != TutorialAction::Kind::Wait)
        ok = false;
    m_busy = wasBusy;
    emit progressed();
    return ok;
}

bool Tutorial::finishStep()
{
    const bool wasBusy = std::exchange(m_busy, true);
    bool ok = true;
    while (const TutorialAction *action = nextAction()) {
        ok = perform(*action) && ok;
        ++m_done;
        noteWait();
    }
    m_busy = wasBusy;
    emit progressed();
    return ok;
}

bool Tutorial::runWait(double seconds)
{
    const TutorialAction *wait = nextAction();
    if (!wait || wait->kind != TutorialAction::Kind::Wait)
        return true;
    return waitFor(*wait, seconds);
}

bool Tutorial::waitFor(const TutorialAction &wait, double seconds)
{
    bool ok = true;
    double spent = 0;
    // Ticking may move on past the wait (and start the next one) while it runs; while the
    // tutorial edits the model itself (replay, finishStep) it is muted and the wait is not next.
    while ((m_busy || nextAction() == &wait) && !happened(wait)) {
        const double left = TutorialMaxWait - (m_simulation.elapsed() - m_waitStart);
        if (left <= 1e-9) {
            ok = false;
            break;
        }
        if (spent >= seconds - 1e-9)
            break;
        const double amount = std::min({ TutorialWaitStep, seconds - spent, left });
        m_simulation.step(amount);
        spent += amount;
    }
    tick();
    return ok;
}

void Tutorial::tick()
{
    if (m_busy)
        return;
    m_busy = true;
    const bool moved = tickOff();
    m_busy = false;
    if (moved)
        emit progressed();
}

bool Tutorial::tickOff()
{
    const int before = m_done;
    while (const TutorialAction *action = nextAction()) {
        if (action->kind != TutorialAction::Kind::Wait && action->automatic) {
            if (!perform(*action))
                break;
        } else if (!happened(*action)) {
            break;
        }
        ++m_done;
        noteWait();
    }
    return m_done != before;
}

bool Tutorial::happened(const TutorialAction &action) const
{
    using Kind = TutorialAction::Kind;
    using Until = TutorialAction::Until;
    switch (action.kind) {
    case Kind::Place:
        return placed(action);
    case Kind::Remove:
        return objectId(action.target).isEmpty();
    case Kind::PlaceFixture:
        return std::ranges::any_of(m_project.fixtures(), [&](const PlacedFixture &f) {
            return f.type == action.part && std::abs(f.x - action.x) <= TutorialFixtureMargin;
        });
    case Kind::Pipe: {
        const std::optional<PortRef> outlet = portRef(action.from);
        const std::optional<PortRef> inlet = portRef(action.to);
        if (!outlet || !inlet)
            return false;
        const Pipe *pipe = m_project.pipeOn(*outlet);
        return pipe && pipe->inlet == *inlet;
    }
    case Kind::Joint: {
        const std::optional<Joint> joint = m_project.joint(jointKey(action.from, action.to));
        if (!joint || (action.way && joint->way != *action.way))
            return false;
        return std::ranges::all_of(joint->seals, [&](const Seal &seal) {
            return seal.kind != SealKind::Nut || action.nutSealing.isEmpty()
                    || seal.sealing == action.nutSealing;
        });
    }
    case Kind::Valve:
        return m_simulation.isOpen(objectId(action.target), action.outlet) == action.on;
    case Kind::Switch:
        return m_simulation.isOn(objectId(action.target)) == action.on;
    case Kind::Fault:
        return m_simulation.fault(objectId(action.target)) == action.fault;
    case Kind::Mop:
        return m_simulation.puddles().isEmpty();
    case Kind::Reset:
        return m_simulation.alarmState() == AlarmState::Watching;
    case Kind::NightPressure:
        return m_simulation.isNightPressure() == action.on;
    case Kind::PressureDrop:
        return m_simulation.isPressureDrop() == action.on;
    case Kind::TestMode:
        return m_simulation.isTestMode() == action.on;
    case Kind::Plug:
        return m_simulation.isPlugged();
    case Kind::AttachPump:
        return m_simulation.pump() == portRef(action.target);
    case Kind::DetachPump:
        return !m_simulation.pump();
    case Kind::Stroke:
        return m_simulation.needle() >= action.value - 1e-9;
    case Kind::Release:
        return m_simulation.needle() <= action.value + 1e-9;
    case Kind::OpenPartsList:
        return false;
    case Kind::Wait:
        switch (action.until) {
        case Until::Seconds:
            return m_simulation.elapsed() >= m_waitStart + action.value - 1e-9;
        case Until::FirstHoldOver: {
            const TestStage stage = m_simulation.testStage();
            return stage == TestStage::Lowering || stage == TestStage::Working
                    || stage == TestStage::Done;
        }
        case Until::TestDone:
            return m_simulation.testStage() == TestStage::Done;
        case Until::ControllerShut:
            return m_simulation.alarmState() == AlarmState::Shut;
        case Until::None:
            return true;
        }
    }
    return false;
}

bool Tutorial::placed(const TutorialAction &action) const
{
    const PartType *type = m_project.catalog().part(action.part);
    const std::optional<Spot> where = spot(action);
    if (!type || !where)
        return false;
    const auto isIt = [&](const PlacedPart *part) { return part && part->type == action.part; };
    switch (type->mount) {
    case Mount::Line: {
        const QList<PlacedPart> &parts = m_project.lineParts(where->line);
        return where->index < parts.size() && parts.at(where->index).type == action.part;
    }
    case Mount::Manifold: {
        const QList<PlacedPart> &parts = m_project.manifold(where->line);
        return where->index < parts.size() && parts.at(where->index).type == action.part;
    }
    case Mount::ManifoldEnd:
        return isIt(m_project.manifoldEnd(where->line));
    case Mount::Side:
        return isIt(m_project.sidePart(where->host));
    case Mount::Floor:
        return std::ranges::any_of(m_project.sensors(), [&](const PlacedPart &sensor) {
            const std::optional<Spot> at = m_project.spot(sensor.id);
            return sensor.type == action.part && at
                    && std::abs(at->x - where->x) <= TutorialFixtureMargin;
        });
    case Mount::Board:
        return isIt(m_project.controller());
    }
    return false;
}

bool Tutorial::perform(const TutorialAction &action)
{
    using Kind = TutorialAction::Kind;
    if (action.kind == Kind::Wait)
        return waitFor(action, TutorialMaxWait);
    if (happened(action))
        return true;
    switch (action.kind) {
    case Kind::Place: {
        const PartType *type = m_project.catalog().part(action.part);
        const std::optional<Spot> where = spot(action);
        return type && where && !m_project.addPart(partFromType(*type), *where).isEmpty();
    }
    case Kind::Remove:
        return m_project.removePart(objectId(action.target));
    case Kind::PlaceFixture:
        return !m_project.addFixture({ {}, action.part, action.x }).isEmpty();
    case Kind::Pipe: {
        const std::optional<PortRef> outlet = portRef(action.from);
        const std::optional<PortRef> inlet = portRef(action.to);
        const PlacedFixture *fixture = inlet ? m_project.fixture(inlet->id) : nullptr;
        const FixtureType *type = fixture ? m_project.catalog().fixture(fixture->type) : nullptr;
        return outlet && inlet && type
                && !m_project.addPipe({ {}, *outlet, *inlet, action.system, type->pipeLength })
                            .isEmpty();
    }
    case Kind::Joint:
        return performJoint(action);
    case Kind::Valve:
        return m_simulation.setOpen(objectId(action.target), action.outlet, action.on);
    case Kind::Switch:
        return m_simulation.setOn(objectId(action.target), action.on);
    case Kind::Fault:
        return m_simulation.setFault(objectId(action.target), action.fault);
    case Kind::Mop:
        return m_simulation.mop(Board::FloorLeft, Board::FloorRight);
    case Kind::Reset:
        return m_simulation.resetController();
    case Kind::NightPressure:
        return m_simulation.setNightPressure(action.on);
    case Kind::PressureDrop:
        return m_simulation.setPressureDrop(action.on);
    case Kind::TestMode:
        return m_simulation.setTestMode(action.on);
    case Kind::Plug:
        return m_simulation.plugOutlets();
    case Kind::AttachPump: {
        const std::optional<PortRef> port = portRef(action.target);
        return port && m_simulation.attachPump(*port);
    }
    case Kind::DetachPump:
        return m_simulation.detachPump();
    case Kind::Stroke:
    case Kind::Release: {
        const bool stroke = action.kind == Kind::Stroke;
        for (int i = 0; i < TutorialMaxRepeats && !happened(action); ++i) {
            if (!(stroke ? m_simulation.stroke() : m_simulation.release()))
                return false;
        }
        return happened(action);
    }
    case Kind::OpenPartsList:
        return true; // the list is the app's: the model has nothing to do
    case Kind::Wait:
        break;
    }
    return false;
}

bool Tutorial::performJoint(const TutorialAction &action)
{
    const QString key = jointKey(action.from, action.to);
    std::optional<Joint> joint = m_project.joint(key);
    if (!joint)
        return false;
    if (action.way && *action.way != joint->way) {
        // The seals differ from way to way: take the new way's defaults, then adjust them.
        if (!m_project.setJointChoice(key, { *action.way, {} }))
            return false;
        joint = m_project.joint(key);
    }
    QStringList sealings;
    for (const Seal &seal : joint->seals) {
        const bool nut = seal.kind == SealKind::Nut && !action.nutSealing.isEmpty();
        sealings << (nut ? action.nutSealing : seal.sealing);
    }
    return m_project.setJointChoice(key, { joint->way, sealings });
}
