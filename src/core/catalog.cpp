// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

const PortSpec *PartType::port(QStringView portName) const
{
    for (const PortSpec &p : ports) {
        if (p.name == portName)
            return &p;
    }
    return nullptr;
}

const PartType *Catalog::part(QStringView id) const
{
    for (const PartType &p : parts) {
        if (p.id == id)
            return &p;
    }
    return nullptr;
}

const FixtureType *Catalog::fixture(QStringView id) const
{
    for (const FixtureType &f : fixtures) {
        if (f.id == id)
            return &f;
    }
    return nullptr;
}

namespace {

// Parses one file and returns its root object; nullopt (with an error recorded) when unusable.
std::optional<QJsonObject> parseFile(const QByteArray &bytes, const QString &file,
                                     QStringList &errors)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        errors << u"%1: %2"_s.arg(file,
                                  parseError.error != QJsonParseError::NoError
                                          ? parseError.errorString()
                                          : u"root must be an object"_s);
        return std::nullopt;
    }
    const int version = doc.object().value("schemaVersion").toInt(0);
    if (version != 1) {
        errors << u"%1: unsupported schema version %2"_s.arg(file).arg(version);
        return std::nullopt;
    }
    return doc.object();
}

void checkUnique(QSet<QString> &seen, const QString &id, QStringList &errors)
{
    if (seen.contains(id))
        errors << u"duplicate id %1"_s.arg(id);
    seen.insert(id);
}

void requireText(const QString &value, const QString &field, const QString &where,
                 QStringList &errors)
{
    if (value.isEmpty())
        errors << u"%1: missing %2"_s.arg(where, field);
}

// A rating, a flow or a size: zero, negative and NaN are all wrong.
bool isPositive(double value)
{
    return value > 0;
}

EndSpec parseEnd(const QJsonObject &o, const QString &where, QStringList &errors)
{
    EndSpec end;
    end.thread = o.value("thread").toString();
    if (end.thread != u"1/4" && end.thread != u"1/2" && end.thread != u"3/4")
        errors << u"%1: unknown thread %2"_s.arg(where, end.thread);
    const QString gender = o.value("gender").toString();
    if (gender == u"male")
        end.gender = Gender::Male;
    else if (gender == u"female")
        end.gender = Gender::Female;
    else
        errors << u"%1: unknown gender %2"_s.arg(where, gender);
    end.nut = o.value("nut").toBool(false);
    end.separable = o.value("separable").toBool(false);
    return end;
}

QList<PortSpec> parsePorts(const QJsonObject &o, const QSizeF &size, const QString &where,
                           QStringList &errors)
{
    QList<PortSpec> ports;
    QSet<QString> names;
    for (const auto &pv : o.value("ports").toArray()) {
        const QJsonObject po = pv.toObject();
        PortSpec port;
        port.name = po.value("name").toString();
        port.position = { po.value("x").toDouble(), po.value("y").toDouble() };
        const QString portWhere = u"%1 port %2"_s.arg(where, port.name);
        requireText(port.name, u"name"_s, where, errors);
        if (names.contains(port.name))
            errors << u"%1: duplicate port %2"_s.arg(where, port.name);
        names.insert(port.name);
        // Skipped for a bad size: every port would be reported as well.
        if (size.width() > 0 && size.height() > 0
            && (port.position.x() < 0 || port.position.x() > size.width() || port.position.y() < 0
                || port.position.y() > size.height()))
            errors << u"%1 is outside the picture"_s.arg(portWhere);
        port.end = parseEnd(po, portWhere, errors);
        ports << port;
    }
    return ports;
}

// The fields parts and fixtures share: text, picture size and ports.
template<typename Type>
void parseCommon(const QJsonObject &o, Type &type, const QString &where, QStringList &errors)
{
    type.id = o.value("id").toString();
    type.name = o.value("name").toString();
    type.description = o.value("description").toString();
    type.picture = o.value("picture").toString();
    type.size = { o.value("width").toDouble(), o.value("height").toDouble() };
    requireText(type.id, u"id"_s, where, errors);
    requireText(type.name, u"name"_s, where, errors);
    requireText(type.description, u"description"_s, where, errors);
    requireText(type.picture, u"picture"_s, where, errors);
    if (!isPositive(type.size.width()) || !isPositive(type.size.height()))
        errors << u"%1: picture size must be positive"_s.arg(where);
    type.ports = parsePorts(o, type.size, where, errors);
}

void loadParts(const QJsonObject &root, Catalog &catalog, QSet<QString> &ids, QStringList &errors)
{
    for (const auto &pv : root.value("parts").toArray()) {
        const QJsonObject o = pv.toObject();
        PartType part;
        const QString where = u"part %1"_s.arg(o.value("id").toString());
        parseCommon(o, part, where, errors);
        checkUnique(ids, part.id, errors);
        part.directional = o.value("directional").toBool(false);
        if (part.directional && (!part.port(u"in") || !part.port(u"out")))
            errors << u"%1: a directional part needs ports in and out"_s.arg(where);
        if (o.contains("ratedPressure")) {
            part.ratedPressure = o.value("ratedPressure").toDouble();
            if (!isPositive(*part.ratedPressure))
                errors << u"%1: rated pressure must be positive"_s.arg(where);
        }
        part.loss = o.value("loss").toDouble(0);
        if (!(part.loss >= 0))
            errors << u"%1: loss must not be negative"_s.arg(where);
        if (o.contains("scale")) {
            part.scale = o.value("scale").toDouble();
            if (!isPositive(*part.scale))
                errors << u"%1: scale must be positive"_s.arg(where);
        }
        catalog.parts << part;
    }
}

void loadFixtures(const QJsonObject &root, Catalog &catalog, QSet<QString> &ids,
                  QStringList &errors)
{
    for (const auto &fv : root.value("fixtures").toArray()) {
        const QJsonObject o = fv.toObject();
        FixtureType fixture;
        const QString where = u"fixture %1"_s.arg(o.value("id").toString());
        parseCommon(o, fixture, where, errors);
        checkUnique(ids, fixture.id, errors);
        fixture.flow = o.value("flow").toDouble();
        fixture.minPressure = o.value("minPressure").toDouble();
        if (!isPositive(fixture.flow))
            errors << u"%1: flow must be positive"_s.arg(where);
        if (!isPositive(fixture.minPressure))
            errors << u"%1: minimum pressure must be positive"_s.arg(where);
        const bool hasCold = std::any_of(fixture.ports.cbegin(), fixture.ports.cend(),
                                         [](const PortSpec &p) { return p.name == u"cold"; });
        if (!hasCold)
            errors << u"%1: needs a cold port"_s.arg(where);
        catalog.fixtures << fixture;
    }
}

void loadConnections(const QJsonObject &root, Catalog &catalog, QSet<QString> &ids,
                     QStringList &errors)
{
    for (const auto &pv : root.value("pipes").toArray()) {
        const QJsonObject o = pv.toObject();
        PipeType pipe;
        pipe.id = o.value("id").toString();
        pipe.name = o.value("name").toString();
        pipe.description = o.value("description").toString();
        const QString where = u"pipe %1"_s.arg(pipe.id);
        checkUnique(ids, pipe.id, errors);
        requireText(pipe.id, u"id"_s, where, errors);
        requireText(pipe.name, u"name"_s, where, errors);
        requireText(pipe.description, u"description"_s, where, errors);
        pipe.outerDiameter = o.value("outerDiameter").toDouble();
        pipe.wall = o.value("wall").toDouble();
        pipe.ratedPressure = o.value("ratedPressure").toDouble();
        if (!isPositive(pipe.outerDiameter))
            errors << u"%1: outer diameter must be positive"_s.arg(where);
        else if (!isPositive(pipe.wall) || pipe.wall >= pipe.outerDiameter / 2)
            errors << u"%1: wall must be positive and less than half the diameter"_s.arg(where);
        if (!isPositive(pipe.ratedPressure))
            errors << u"%1: rated pressure must be positive"_s.arg(where);
        const QString joining = o.value("joining").toString();
        if (joining == u"welded")
            pipe.joining = PipeJoining::Welded;
        else if (joining == u"compression")
            pipe.joining = PipeJoining::Compression;
        else if (joining == u"axial-sleeve")
            pipe.joining = PipeJoining::AxialSleeve;
        else
            errors << u"%1: unknown joining %2"_s.arg(where, joining);
        catalog.pipes << pipe;
    }
    for (const auto &fv : root.value("fittings").toArray()) {
        const QJsonObject o = fv.toObject();
        FittingType fitting;
        fitting.id = o.value("id").toString();
        fitting.name = o.value("name").toString();
        fitting.description = o.value("description").toString();
        fitting.pipe = o.value("pipe").toString();
        fitting.ratedPressure = o.value("ratedPressure").toDouble();
        const QString where = u"fitting %1"_s.arg(fitting.id);
        checkUnique(ids, fitting.id, errors);
        requireText(fitting.id, u"id"_s, where, errors);
        requireText(fitting.name, u"name"_s, where, errors);
        requireText(fitting.description, u"description"_s, where, errors);
        if (!isPositive(fitting.ratedPressure))
            errors << u"%1: rated pressure must be positive"_s.arg(where);
        for (const auto &ev : o.value("ends").toArray())
            fitting.ends << parseEnd(ev.toObject(), where, errors);
        if (fitting.ends.isEmpty())
            errors << u"%1: needs ends"_s.arg(where);
        const bool pipeKnown = std::any_of(catalog.pipes.cbegin(), catalog.pipes.cend(),
                                           [&](const PipeType &p) { return p.id == fitting.pipe; });
        if (!fitting.pipe.isEmpty() && !pipeKnown)
            errors << u"%1: unknown pipe %2"_s.arg(where, fitting.pipe);
        catalog.fittings << fitting;
    }
    for (const auto &sv : root.value("sealings").toArray()) {
        const QJsonObject o = sv.toObject();
        SealingType sealing;
        sealing.id = o.value("id").toString();
        sealing.name = o.value("name").toString();
        sealing.description = o.value("description").toString();
        const QString where = u"sealing %1"_s.arg(sealing.id);
        checkUnique(ids, sealing.id, errors);
        requireText(sealing.id, u"id"_s, where, errors);
        requireText(sealing.name, u"name"_s, where, errors);
        requireText(sealing.description, u"description"_s, where, errors);
        catalog.sealings << sealing;
    }
}

// Palette references are checked against parts and fixtures, so both must have loaded.
void loadPalette(const QJsonObject &root, Catalog &catalog, bool checkReferences,
                 QStringList &errors)
{
    QSet<QString> seen;
    for (const auto &gv : root.value("groups").toArray()) {
        const QJsonObject go = gv.toObject();
        PaletteGroup group;
        group.name = go.value("name").toString();
        requireText(group.name, u"name"_s, u"palette group"_s, errors);
        const QString where = u"palette group %1"_s.arg(group.name);
        for (const auto &ev : go.value("entries").toArray()) {
            const QJsonObject eo = ev.toObject();
            PaletteEntry entry;
            entry.part = eo.value("part").toString();
            entry.fixture = eo.value("fixture").toString();
            entry.purpose = eo.value("purpose").toString();
            requireText(entry.purpose, u"purpose"_s, where, errors);
            group.entries << entry;
            if (entry.part.isEmpty() == entry.fixture.isEmpty()) {
                errors << u"%1: an entry needs exactly one of part and fixture"_s.arg(where);
                continue;
            }
            const QString key = entry.part.isEmpty() ? u"fixture "_s + entry.fixture
                                                     : u"part "_s + entry.part;
            if (seen.contains(key))
                errors << u"%1: %2 listed twice"_s.arg(where, key);
            seen.insert(key);
            if (!checkReferences)
                continue;
            if (!entry.part.isEmpty() && !catalog.part(entry.part))
                errors << u"%1: unknown part %2"_s.arg(where, entry.part);
            if (!entry.fixture.isEmpty() && !catalog.fixture(entry.fixture))
                errors << u"%1: unknown fixture %2"_s.arg(where, entry.fixture);
        }
        catalog.palette << group;
    }
}

} // namespace

CatalogLoad loadCatalog(const CatalogSources &sources)
{
    CatalogLoad load;
    QSet<QString> ids; // one id space for every kind
    const auto parts = parseFile(sources.parts, u"parts.json"_s, load.errors);
    if (parts)
        loadParts(*parts, load.catalog, ids, load.errors);
    const auto fixtures = parseFile(sources.fixtures, u"fixtures.json"_s, load.errors);
    if (fixtures)
        loadFixtures(*fixtures, load.catalog, ids, load.errors);
    if (const auto root = parseFile(sources.connections, u"connections.json"_s, load.errors))
        loadConnections(*root, load.catalog, ids, load.errors);
    if (const auto root = parseFile(sources.palette, u"palette.json"_s, load.errors))
        loadPalette(*root, load.catalog, parts && fixtures, load.errors);
    // products.json: only its schema version is checked here.
    parseFile(sources.products, u"products.json"_s, load.errors);
    return load;
}

namespace {

QByteArray readResource(const QString &name)
{
    QFile file(u":/catalog/%1.json"_s.arg(name));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("missing embedded catalog file %s", qPrintable(name));
    return file.readAll();
}

} // namespace

CatalogSources embeddedCatalogSources()
{
    return { readResource(u"parts"_s), readResource(u"fixtures"_s), readResource(u"connections"_s),
             readResource(u"palette"_s), readResource(u"products"_s) };
}

const Catalog &embeddedCatalog()
{
    static const Catalog catalog = [] {
        const CatalogLoad load = loadCatalog(embeddedCatalogSources());
        if (!load.errors.isEmpty())
            qFatal("broken embedded catalog:\n%s", qPrintable(load.errors.join(u'\n')));
        return load.catalog;
    }();
    return catalog;
}
