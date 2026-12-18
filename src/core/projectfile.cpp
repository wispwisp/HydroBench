// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/projectfile.h"

#include "core/engineering.h"
#include "core/project.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>

#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

using namespace Qt::StringLiterals;

namespace {

using Status = OpenResult::Status;

constexpr QLatin1StringView FormatName = "hydrobench-project"_L1;

// A problem found while reading: the status to report and "where: what".
struct Problem
{
    Status status = Status::Refused;
    QString reason;
};

OpenResult failed(const Problem &problem)
{
    OpenResult r;
    r.status = problem.status;
    r.reason = problem.reason;
    return r;
}

Problem refused(const QString &where, const QString &what)
{
    return { Status::Refused, where + u": "_s + what };
}

bool isInteger(const QJsonValue &v)
{
    return v.isDouble() && v.toDouble() == std::floor(v.toDouble())
            && std::abs(v.toDouble()) <= std::numeric_limits<int>::max();
}

// "<prefix><n>", n without leading zeros and at most MaxIdNumber.
bool hasId(const QString &id, const QString &prefix)
{
    static const QRegularExpression digits(
            QRegularExpression::anchoredPattern(u"[1-9][0-9]{0,17}"_s));
    if (!id.startsWith(prefix))
        return false;
    const QString number = id.sliced(prefix.size());
    return digits.match(number).hasMatch() && number.toLongLong() <= MaxIdNumber;
}

// Each turns the JSON object of version v into version v + 1. Version 2 only adds optional
// "values" and "unit", which a version 1 file doesn't have: nothing to change.
using Upgrade = QJsonObject (*)(const QJsonObject &);
const std::vector<Upgrade> UpgradeSteps{ [](const QJsonObject &root) { return root; } };

const std::array<const char *, 2> Lines = { "cold", "hot" };

// Reads the items of arrays in the reading order; each returns the problem found, if any.
class Reader
{
public:
    explicit Reader(Project &project)
        : m_project(project)
    {
    }

    std::optional<Problem> read(const QJsonObject &root)
    {
        for (const char *key : { "sides", "sensors", "fixtures", "pipes", "joints" })
            if (!root[QLatin1StringView(key)].isArray())
                return refused(QLatin1StringView(key), u"missing"_s);
        const QJsonObject lines = root[u"lines"_s].toObject();
        if (!root[u"lines"_s].isObject())
            return refused(u"lines"_s, u"missing"_s);
        for (const char *name : Lines) {
            const QJsonObject line = lines[QLatin1StringView(name)].toObject();
            const QString where = u"lines.%1"_s.arg(QLatin1StringView(name));
            if (!line[u"parts"_s].isArray() || !line[u"manifold"_s].isArray())
                return refused(where, u"missing"_s);
        }
        // Line parts of both lines first, then both manifolds, then the ends: a section needs
        // its line's parts above it.
        for (const Line line : { Line::Cold, Line::Hot }) {
            const QJsonArray parts = lineObject(lines, line)[u"parts"_s].toArray();
            for (qsizetype i = 0; i < parts.size(); ++i)
                if (const auto problem
                    = readPart(parts[i], Mount::Line, { .line = line, .index = int(i) },
                               u"lines.%1.parts[%2]"_s.arg(lineName(line)).arg(i)))
                    return problem;
        }
        for (const Line line : { Line::Cold, Line::Hot }) {
            const QJsonArray sections = lineObject(lines, line)[u"manifold"_s].toArray();
            for (qsizetype i = 0; i < sections.size(); ++i)
                if (const auto problem
                    = readPart(sections[i], Mount::Manifold, { .line = line, .index = int(i) },
                               u"lines.%1.manifold[%2]"_s.arg(lineName(line)).arg(i)))
                    return problem;
        }
        for (const Line line : { Line::Cold, Line::Hot }) {
            const QJsonObject o = lineObject(lines, line);
            if (o.contains(u"end"_s))
                if (const auto problem = readPart(o[u"end"_s], Mount::ManifoldEnd, { .line = line },
                                                  u"lines.%1.end"_s.arg(lineName(line))))
                    return problem;
        }
        if (const auto problem = readSides(root[u"sides"_s].toArray()))
            return problem;
        if (root.contains(u"controller"_s))
            if (const auto problem
                = readPart(root[u"controller"_s], Mount::Board, {}, u"controller"_s))
                return problem;
        if (const auto problem = readSensors(root[u"sensors"_s].toArray()))
            return problem;
        if (const auto problem = readFixtures(root[u"fixtures"_s].toArray()))
            return problem;
        if (const auto problem = readPipes(root[u"pipes"_s].toArray()))
            return problem;
        if (const auto problem = readJoints(root[u"joints"_s].toArray()))
            return problem;
        return readUnit(root);
    }

private:
    static QString lineName(Line line) { return QLatin1StringView(Lines[int(line)]); }
    static QJsonObject lineObject(const QJsonObject &lines, Line line)
    {
        return lines[lineName(line)].toObject();
    }

    // The "values" of an object that is in the project: none if it has none, else all of them
    // are set at once.
    std::optional<Problem> readValues(const QJsonObject &o, const QString &object,
                                      const QString &where)
    {
        if (!o.contains(u"values"_s))
            return std::nullopt;
        return setValues(o[u"values"_s], object, where + u".values"_s);
    }

    std::optional<Problem> setValues(const QJsonValue &json, const QString &object,
                                     const QString &where)
    {
        EngineeringValues values;
        if (const auto problem = parseValues(json, values, where))
            return problem;
        if (!m_project.setOwnValues(object, values))
            return refused(where, u"values are not valid here"_s);
        return std::nullopt;
    }

    static std::optional<Problem> parseValues(const QJsonValue &json, EngineeringValues &values,
                                              const QString &where)
    {
        if (!json.isObject())
            return refused(where, u"not an object"_s);
        const QJsonObject o = json.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) {
            const std::optional<EngineeringValue> value = valueFromKey(it.key());
            if (!value)
                return refused(where, u"unknown value \"%1\""_s.arg(it.key()));
            if (!it.value().isDouble())
                return refused(where, u"\"%1\" is not a number"_s.arg(it.key()));
            values[*value] = it.value().toDouble();
        }
        return std::nullopt;
    }

    std::optional<Problem> readUnit(const QJsonObject &root)
    {
        if (!root.contains(u"unit"_s))
            return std::nullopt;
        if (!root[u"unit"_s].isObject())
            return refused(u"unit"_s, u"not an object"_s);
        const QJsonObject unit = root[u"unit"_s].toObject();
        const QStringList known{ riserId(Line::Cold), riserId(Line::Hot), pressureTestId() };
        for (auto it = unit.begin(); it != unit.end(); ++it) {
            const QString where = u"unit.%1"_s.arg(it.key());
            if (!known.contains(it.key()))
                return refused(where, u"unknown object"_s);
            if (const auto problem = setValues(it.value(), it.key(), where))
                return problem;
        }
        return std::nullopt;
    }

    // The part in value, added at spot.
    std::optional<Problem> readPart(const QJsonValue &value, Mount mount, const Spot &spot,
                                    const QString &where)
    {
        const QJsonObject o = value.toObject();
        if (!value.isObject() || !o[u"id"_s].isString() || !o[u"type"_s].isString()
            || !o[u"flipped"_s].isBool() || !o[u"setPoint"_s].isDouble())
            return refused(where, u"missing or malformed field"_s);
        PlacedPart part{ o[u"id"_s].toString(), o[u"type"_s].toString(), o[u"flipped"_s].toBool(),
                         o[u"setPoint"_s].toDouble() };
        if (!hasId(part.id, u"p"_s))
            return refused(where, u"bad id"_s);
        const PartType *type = m_project.catalog().part(part.type);
        if (!type)
            return refused(where, u"unknown type"_s);
        if (type->mount != mount)
            return refused(where, u"wrong kind of part for this place"_s);
        if (m_project.addPart(part, spot).isEmpty())
            return refused(where, u"part is not valid here"_s);
        if (!m_project.canUpdate(part))
            return refused(where, u"flip or set point not valid"_s);
        return readValues(o, part.id, where);
    }

    std::optional<Problem> readSides(const QJsonArray &items)
    {
        for (qsizetype i = 0; i < items.size(); ++i) {
            const QString where = u"sides[%1]"_s.arg(i);
            const QJsonObject o = items[i].toObject();
            if (!o[u"host"_s].isString())
                return refused(where, u"missing or malformed field"_s);
            if (const auto problem
                = readPart(items[i], Mount::Side, { .host = o[u"host"_s].toString() }, where))
                return problem;
        }
        return std::nullopt;
    }

    std::optional<Problem> readSensors(const QJsonArray &items)
    {
        for (qsizetype i = 0; i < items.size(); ++i) {
            const QString where = u"sensors[%1]"_s.arg(i);
            const QJsonObject o = items[i].toObject();
            if (!o[u"x"_s].isDouble())
                return refused(where, u"missing or malformed field"_s);
            if (const auto problem
                = readPart(items[i], Mount::Floor, { .x = o[u"x"_s].toDouble() }, where))
                return problem;
        }
        return std::nullopt;
    }

    std::optional<Problem> readFixtures(const QJsonArray &items)
    {
        for (qsizetype i = 0; i < items.size(); ++i) {
            const QString where = u"fixtures[%1]"_s.arg(i);
            const QJsonObject o = items[i].toObject();
            if (!o[u"id"_s].isString() || !o[u"type"_s].isString() || !o[u"x"_s].isDouble())
                return refused(where, u"missing or malformed field"_s);
            const PlacedFixture fixture{ o[u"id"_s].toString(), o[u"type"_s].toString(),
                                         o[u"x"_s].toDouble() };
            if (!hasId(fixture.id, u"f"_s))
                return refused(where, u"bad id"_s);
            if (m_project.addFixture(fixture).isEmpty())
                return refused(where, u"fixture is not valid here"_s);
            if (const auto problem = readValues(o, fixture.id, where))
                return problem;
        }
        return std::nullopt;
    }

    static std::optional<PortRef> readPort(const QJsonValue &value)
    {
        const QJsonObject o = value.toObject();
        if (!o[u"id"_s].isString() || !o[u"port"_s].isString())
            return std::nullopt;
        return PortRef{ o[u"id"_s].toString(), o[u"port"_s].toString() };
    }

    std::optional<Problem> readPipes(const QJsonArray &items)
    {
        for (qsizetype i = 0; i < items.size(); ++i) {
            const QString where = u"pipes[%1]"_s.arg(i);
            const QJsonObject o = items[i].toObject();
            const auto outlet = readPort(o[u"outlet"_s]);
            const auto inlet = readPort(o[u"inlet"_s]);
            if (!o[u"id"_s].isString() || !outlet || !inlet || !o[u"system"_s].isString()
                || !o[u"length"_s].isDouble())
                return refused(where, u"missing or malformed field"_s);
            const Pipe pipe{ o[u"id"_s].toString(), *outlet, *inlet, o[u"system"_s].toString(),
                             o[u"length"_s].toDouble() };
            if (!hasId(pipe.id, u"pipe"_s))
                return refused(where, u"bad id"_s);
            if (m_project.addPipe(pipe).isEmpty())
                return refused(where, u"pipe is not valid here"_s);
            if (const auto problem = readValues(o, pipe.id, where))
                return problem;
        }
        return std::nullopt;
    }

    std::optional<Problem> readJoints(const QJsonArray &items)
    {
        for (qsizetype i = 0; i < items.size(); ++i) {
            const QString where = u"joints[%1]"_s.arg(i);
            const QJsonObject o = items[i].toObject();
            if (!o[u"key"_s].isString() || !o[u"way"_s].isString() || !o[u"sealings"_s].isArray())
                return refused(where, u"missing or malformed field"_s);
            JointChoice choice;
            const QString way = o[u"way"_s].toString();
            if (way == u"plain"_s)
                choice.way = FittingWay::Plain;
            else if (way == u"union"_s)
                choice.way = FittingWay::Union;
            else if (way == u"extension"_s)
                choice.way = FittingWay::Extension;
            else
                return refused(where, u"unknown way"_s);
            for (const QJsonValue sealing : o[u"sealings"_s].toArray()) {
                if (!sealing.isString())
                    return refused(where, u"missing or malformed field"_s);
                choice.sealings.append(sealing.toString());
            }
            // The model reads no sealings as "the defaults", but a file lists every one.
            if (choice.sealings.isEmpty())
                return refused(where, u"sealings must list every seal"_s);
            if (o.contains(u"values"_s))
                if (const auto problem
                    = parseValues(o[u"values"_s], choice.values, where + u".values"_s))
                    return problem;
            if (!m_project.setJointChoice(o[u"key"_s].toString(), choice))
                return refused(where, u"joint choice is not valid here"_s);
        }
        return std::nullopt;
    }

    Project &m_project;
};

// Sets o["values"] if there are any.
void addValues(QJsonObject &o, const EngineeringValues &values)
{
    if (values.isEmpty())
        return;
    QJsonObject json;
    for (const auto &[value, number] : values.asKeyValueRange())
        json[QLatin1StringView(valueSpec(value).key)] = number;
    o["values"] = json;
}

QJsonObject partJson(const PlacedPart &part)
{
    QJsonObject o{ { "id", part.id },
                   { "type", part.type },
                   { "flipped", part.flipped },
                   { "setPoint", part.setPoint } };
    addValues(o, part.values);
    return o;
}

QJsonArray partsJson(const QList<PlacedPart> &parts)
{
    QJsonArray array;
    for (const PlacedPart &part : parts)
        array.append(partJson(part));
    return array;
}

QJsonObject lineJson(const Project &project, Line line)
{
    QJsonObject o{ { "parts", partsJson(project.lineParts(line)) },
                   { "manifold", partsJson(project.manifold(line)) } };
    if (const PlacedPart *end = project.manifoldEnd(line))
        o["end"] = partJson(*end);
    return o;
}

QString wayName(FittingWay way)
{
    switch (way) {
    case FittingWay::Plain:
        return u"plain"_s;
    case FittingWay::Union:
        return u"union"_s;
    case FittingWay::Extension:
        return u"extension"_s;
    }
    return {};
}

QJsonObject portJson(const PortRef &port)
{
    return { { "id", port.id }, { "port", port.port } };
}

} // namespace

OpenResult readProject(const QByteArray &data, Project &project)
{
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject() || doc.object()[u"format"_s].toString() != FormatName)
        return failed({ Status::NotProjectFile, u"format: not a hydrobench-project file"_s });
    QJsonObject root = doc.object();
    if (!isInteger(root[u"version"_s]) || root[u"version"_s].toInt() < 1)
        return failed({ Status::NotProjectFile, u"version: missing or not a version number"_s });
    const int version = root[u"version"_s].toInt();
    if (version > ProjectFileVersion)
        return failed({ Status::NewerVersion, u"version: %1 is newer"_s.arg(version) });
    for (int v = version; v < ProjectFileVersion; ++v)
        root = UpgradeSteps[v - 1](root);

    if (const auto problem = Reader(project).read(root))
        return failed(*problem);
    return {};
}

OpenResult openProject(const QString &path, Project &project)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return failed({ Status::NotProjectFile,
                        u"format: cannot read the file: "_s + file.errorString() });
    return readProject(file.readAll(), project);
}

QByteArray writeProject(const Project &project)
{
    QJsonArray sides;
    for (const QString &id : project.partIds()) {
        if (const PlacedPart *side = project.sidePart(id)) {
            QJsonObject o = partJson(*side);
            o["host"] = id;
            sides.append(o);
        }
    }
    QJsonArray sensors;
    for (const PlacedPart &sensor : project.sensors()) {
        QJsonObject o = partJson(sensor);
        o["x"] = project.spot(sensor.id).value_or(Spot{}).x;
        sensors.append(o);
    }
    QJsonArray fixtures;
    for (const PlacedFixture &f : project.fixtures()) {
        QJsonObject o{ { "id", f.id }, { "type", f.type }, { "x", f.x } };
        addValues(o, f.values);
        fixtures.append(o);
    }
    QJsonArray pipes;
    for (const Pipe &p : project.pipes()) {
        QJsonObject o{ { "id", p.id },
                       { "outlet", portJson(p.outlet) },
                       { "inlet", portJson(p.inlet) },
                       { "system", p.system },
                       { "length", p.length } };
        addValues(o, p.values);
        pipes.append(o);
    }
    // Sorted by key, so the same design is the same bytes whatever order the choices were made in.
    QStringList keys = project.jointChoices().keys();
    keys.sort();
    QJsonArray joints;
    for (const QString &key : keys) {
        const JointChoice &choice = project.jointChoices()[key];
        QJsonObject o{ { "key", key },
                       { "way", wayName(choice.way) },
                       { "sealings", QJsonArray::fromStringList(choice.sealings) } };
        addValues(o, choice.values);
        joints.append(o);
    }
    QJsonObject unit;
    for (const QString &id : { riserId(Line::Cold), riserId(Line::Hot), pressureTestId() }) {
        QJsonObject values;
        addValues(values, project.ownValues(id));
        if (!values.isEmpty())
            unit[id] = values["values"];
    }
    QJsonObject root{ { "format", FormatName },
                      { "version", ProjectFileVersion },
                      { "lines",
                        QJsonObject{ { "cold", lineJson(project, Line::Cold) },
                                     { "hot", lineJson(project, Line::Hot) } } },
                      { "sides", sides },
                      { "sensors", sensors },
                      { "fixtures", fixtures },
                      { "pipes", pipes },
                      { "joints", joints } };
    if (const PlacedPart *controller = project.controller())
        root["controller"] = partJson(*controller);
    if (!unit.isEmpty())
        root["unit"] = unit;
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool saveProject(const QString &path, const Project &project, QString &error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(writeProject(project)) < 0
        || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}
