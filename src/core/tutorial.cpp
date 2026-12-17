// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/tutorial.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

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
        const QString way = o.value("way").toString();
        if (way == u"plain")
            a.way = FittingWay::Plain;
        else if (way == u"union")
            a.way = FittingWay::Union;
        else if (way == u"extension")
            a.way = FittingWay::Extension;
        else
            errors << u"%1: unknown way %2"_s.arg(where, way);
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
    } else if (kind == u"stroke" || kind == u"release") {
        a.kind = kind == u"stroke" ? Kind::Stroke : Kind::Release;
        a.value = positiveValue(o, where, errors);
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

Tutorial::Tutorial(QList<TutorialStep> steps, Project &project, Simulation &simulation,
                   QObject *parent)
    : QObject(parent)
    , m_steps(std::move(steps))
    , m_project(project)
    , m_simulation(simulation)
{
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
