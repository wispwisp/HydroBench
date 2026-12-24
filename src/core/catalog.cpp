// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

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

std::optional<Mount> parseMount(const QString &name)
{
    static const QHash<QString, Mount> mounts{
        { u"line"_s, Mount::Line },
        { u"manifold"_s, Mount::Manifold },
        { u"manifold-end"_s, Mount::ManifoldEnd },
        { u"side"_s, Mount::Side },
        { u"board"_s, Mount::Board },
        { u"floor"_s, Mount::Floor },
    };
    return mounts.contains(name) ? std::optional(mounts.value(name)) : std::nullopt;
}

std::optional<Symbol> parseSymbol(const QString &name)
{
    static const QHash<QString, Symbol> symbols{
        { u"ball-valve"_s, Symbol::BallValve },
        { u"motorized-valve"_s, Symbol::MotorizedValve },
        { u"check-valve"_s, Symbol::CheckValve },
        { u"strainer"_s, Symbol::Strainer },
        { u"meter"_s, Symbol::Meter },
        { u"spacer"_s, Symbol::Spacer },
        { u"reducer"_s, Symbol::Reducer },
        { u"piston-reducer"_s, Symbol::PistonReducer },
        { u"gauge"_s, Symbol::Gauge },
        { u"arrestor"_s, Symbol::Arrestor },
        { u"tee"_s, Symbol::Tee },
        { u"manifold"_s, Symbol::Manifold },
        { u"cap"_s, Symbol::Cap },
        { u"air-vent"_s, Symbol::AirVent },
        { u"plug"_s, Symbol::Plug },
    };
    return symbols.contains(name) ? std::optional(symbols.value(name)) : std::nullopt;
}

// The ports a mount needs; the line parts may carry more (a reducer's gauge port).
void checkMount(const PartType &part, const QString &where, QStringList &errors)
{
    // A directional part missing in or out has that error already.
    const bool inOut = part.directional || (part.port(u"in"_s) && part.port(u"out"_s));
    const bool outlet = part.port(u"outlet-1"_s);
    bool ok = true;
    switch (part.mount) {
    case Mount::Line:
        ok = inOut && !outlet;
        break;
    case Mount::Manifold:
        ok = inOut && outlet;
        break;
    case Mount::ManifoldEnd:
    case Mount::Side:
        ok = part.ports.size() == 1;
        break;
    case Mount::Board:
    case Mount::Floor:
        ok = part.ports.isEmpty();
        break;
    }
    if (!ok)
        errors << u"%1: the ports do not fit its mount"_s.arg(where);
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
        if (part.directional && (!part.port(u"in"_s) || !part.port(u"out"_s)))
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
        if (o.contains("valve")) {
            const QString valve = o.value("valve").toString();
            if (valve == u"closed"_s)
                part.valve = Valve::StartsClosed;
            else if (valve == u"open"_s)
                part.valve = Valve::StartsOpen;
            else
                errors << u"%1: valve must be closed or open"_s.arg(where);
        }
        part.oneWay = o.value("oneWay").toBool(false);
        if (part.oneWay && !part.directional)
            errors << u"%1: oneWay needs directional"_s.arg(where);
        part.counts = o.value("counts").toBool(false);
        if (part.counts && !part.directional)
            errors << u"%1: counts needs directional"_s.arg(where);
        if (o.contains("outletLoss")) {
            part.outletLoss = o.value("outletLoss").toDouble();
            if (!isPositive(part.outletLoss))
                errors << u"%1: outletLoss must be positive"_s.arg(where);
        }
        if (o.contains("driveTime")) {
            part.driveTime = o.value("driveTime").toDouble();
            if (!isPositive(part.driveTime))
                errors << u"%1: driveTime must be positive"_s.arg(where);
            if (part.valve == Valve::None)
                errors << u"%1: driveTime needs valve"_s.arg(where);
        }
        if (o.contains("mesh")) {
            const QString mesh = o.value("mesh").toString();
            if (mesh == u"cleanable"_s)
                part.mesh = Mesh::Cleanable;
            else if (mesh == u"flushable"_s)
                part.mesh = Mesh::Flushable;
            else if (mesh == u"sealed"_s)
                part.mesh = Mesh::Sealed;
            else
                errors << u"%1: mesh must be cleanable, flushable or sealed"_s.arg(where);
        }
        part.fouls = o.value("fouls").toBool(false);
        part.designation = o.value("designation").toString();
        static const QRegularExpression designationPattern(
                QRegularExpression::anchoredPattern(u"[A-Z]{1,3}"_s));
        if (!designationPattern.match(part.designation).hasMatch())
            errors << u"%1: designation must be one to three capital letters"_s.arg(where);
        if (const auto mount = parseMount(o.value("mount").toString())) {
            part.mount = *mount;
            checkMount(part, where, errors);
        } else {
            errors << u"%1: mount is missing or unknown"_s.arg(where);
        }
        part.softensKnock = o.value("softensKnock").toBool();
        part.leakProtection = o.value("leakProtection").toBool();
        if (part.softensKnock && part.mount != Mount::Side)
            errors << u"%1: softensKnock needs mount side"_s.arg(where);
        if (o.contains("setPoint")) {
            part.setPoint = o.value("setPoint").toDouble();
            if (*part.setPoint < MinSetPoint || *part.setPoint > MaxSetPoint)
                errors << u"%1: set point is out of range"_s.arg(where);
        }
        if (o.contains("symbol")) {
            if (const auto symbol = parseSymbol(o.value("symbol").toString()))
                part.symbol = *symbol;
            else
                errors << u"%1: symbol is unknown"_s.arg(where);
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
        fixture.pipeLength = o.value("pipeLength").toDouble();
        if (!isPositive(fixture.flow))
            errors << u"%1: flow must be positive"_s.arg(where);
        if (!isPositive(fixture.minPressure))
            errors << u"%1: minimum pressure must be positive"_s.arg(where);
        if (!isPositive(fixture.pipeLength))
            errors << u"%1: pipeLength must be positive"_s.arg(where);
        if (o.contains("tank")) {
            fixture.tank = o.value("tank").toDouble();
            if (!isPositive(fixture.tank))
                errors << u"%1: tank must be positive"_s.arg(where);
        }
        fixture.fastClosing = o.value("fastClosing").toBool();
        const bool hasCold = std::any_of(fixture.ports.cbegin(), fixture.ports.cend(),
                                         [](const PortSpec &p) { return p.name == u"cold"; });
        if (!hasCold)
            errors << u"%1: needs a cold port"_s.arg(where);
        catalog.fixtures << fixture;
    }
}

// A source's URL and the date it was accessed; the caller checks its host.
ProductSource parseSource(const QJsonObject &o, const QString &where, QStringList &errors)
{
    ProductSource source;
    source.url = o.value("url").toString();
    // Qt::ISODate accepts trailing text and times; only YYYY-MM-DD is allowed here.
    const QString accessed = o.value("accessed").toString();
    source.accessed = QDate::fromString(accessed, u"yyyy-MM-dd"_s);
    if (source.accessed.toString(u"yyyy-MM-dd"_s) != accessed)
        source.accessed = QDate();
    if (QUrl(source.url, QUrl::StrictMode).scheme() != u"https")
        errors << u"%1: source %2 must be https://"_s.arg(where, source.url);
    if (!source.accessed.isValid())
        errors << u"%1: source %2 needs an accessed date"_s.arg(where, source.url);
    return source;
}

// The products, and with them the brands, load later: checkUseSources checks the hosts.
SealingUse parseUse(const QJsonObject &o, const QString &sealingWhere, QStringList &errors)
{
    SealingUse use;
    use.material = o.value("material").toString();
    use.name = o.value("name").toString();
    use.unit = o.value("unit").toString();
    use.practical = o.value("practical").toBool();
    const QString where = u"%1 use %2"_s.arg(sealingWhere, use.material);
    requireText(use.material, u"material"_s, where, errors);
    requireText(use.name, u"name"_s, where, errors);
    if (use.unit != u"g" && use.unit != u"m" && use.unit != u"ml")
        errors << u"%1: unknown unit %2"_s.arg(where, use.unit);
    const QJsonObject perSeal = o.value("perSeal").toObject();
    for (const QString &thread : { u"1/4"_s, u"1/2"_s, u"3/4"_s }) {
        if (!perSeal.contains(thread)) {
            errors << u"%1: missing amount for %2"_s.arg(where, thread);
            continue;
        }
        const double amount = perSeal.value(thread).toDouble();
        if (!isPositive(amount))
            errors << u"%1: amount for %2 must be positive"_s.arg(where, thread);
        use.perSeal.insert(thread, amount);
    }
    for (const auto &sv : o.value("sources").toArray())
        use.sources << parseSource(sv.toObject(), where, errors);
    if (use.practical == !use.sources.isEmpty())
        errors << u"%1: a figure is either sourced or practical"_s.arg(where);
    return use;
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
        for (const auto &uv : o.value("uses").toArray())
            sealing.uses << parseUse(uv.toObject(), where, errors);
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
        group.engineering = go.value("engineering").toBool(false);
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

// The rating a product must mirror: a sealing has none, a part may have one.
// Returns false when the id is not a part, fitting, pipe or sealing (fixtures are not sold).
bool itemRating(const Catalog &catalog, const QString &id, std::optional<double> &rating)
{
    rating = std::nullopt;
    if (const PartType *part = catalog.part(id)) {
        rating = part->ratedPressure;
        return true;
    }
    for (const FittingType &f : catalog.fittings) {
        if (f.id == id) {
            rating = f.ratedPressure;
            return true;
        }
    }
    for (const PipeType &p : catalog.pipes) {
        if (p.id == id) {
            rating = p.ratedPressure;
            return true;
        }
    }
    return std::any_of(catalog.sealings.cbegin(), catalog.sealings.cend(),
                       [&](const SealingType &s) { return s.id == id; });
}

// A source counts only on the maker's own domain (or a subdomain), never a shop.
bool onDomain(const QString &host, const QStringList &domains)
{
    return std::any_of(domains.cbegin(), domains.cend(),
                       [&](const QString &d) { return host == d || host.endsWith(u'.' + d); });
}

// A product of a sealing with uses comes in a pack of one of them; nothing else has a pack.
void parsePack(const Catalog &catalog, const QJsonObject &o, Product &product, const QString &where,
               QStringList &errors)
{
    product.material = o.value("material").toString();
    product.packAmount = o.value("packAmount").toDouble();
    const auto sealing = std::find_if(catalog.sealings.cbegin(), catalog.sealings.cend(),
                                      [&](const SealingType &s) { return s.id == product.item; });
    const bool hasUses = sealing != catalog.sealings.cend() && !sealing->uses.isEmpty();
    if (hasUses && (!o.contains("material") || !o.contains("packAmount"))) {
        errors << u"%1: a sealing product needs a pack: material and packAmount"_s.arg(where);
    } else if (o.contains("material") || o.contains("packAmount")) {
        const bool isUse = hasUses
                && std::any_of(sealing->uses.cbegin(), sealing->uses.cend(),
                               [&](const SealingUse &u) { return u.material == product.material; });
        if (!isUse)
            errors << u"%1: pack material %2 is not one of its item's uses"_s.arg(where,
                                                                                  product.material);
        if (!isPositive(product.packAmount))
            errors << u"%1: packAmount must be positive"_s.arg(where);
    }
}

// Products refer to every item kind, so they load last.
void loadProducts(const QJsonObject &root, Catalog &catalog, QStringList &errors)
{
    QSet<QString> brandNames;
    for (const auto &bv : root.value("brands").toArray()) {
        const QJsonObject o = bv.toObject();
        Brand brand;
        brand.name = o.value("name").toString();
        const QString where = u"brand %1"_s.arg(brand.name);
        requireText(brand.name, u"name"_s, u"brand"_s, errors);
        if (brandNames.contains(brand.name))
            errors << u"%1: duplicate brand"_s.arg(where);
        brandNames.insert(brand.name);
        const QJsonArray domains = o.value("domains").toArray();
        for (const auto &dv : domains) {
            const QString domain = dv.toString().toLower();
            // "" or "ru" would accept any host, or every shop under a top-level domain.
            if (domain.contains(u'.'))
                brand.domains << domain;
            else
                errors << u"%1: bad domain \"%2\""_s.arg(where, domain);
        }
        if (domains.isEmpty())
            errors << u"%1: needs domains"_s.arg(where);
        catalog.brands << brand;
    }

    QSet<QString> models; // brand and model
    for (const auto &sv : root.value("series").toArray()) {
        const QJsonObject so = sv.toObject();
        const QString brandName = so.value("brand").toString();
        const QString seriesName = so.value("series").toString();
        const QString where = u"series %1 %2"_s.arg(brandName, seriesName);
        requireText(seriesName, u"series"_s, where, errors);
        const auto brand = std::find_if(catalog.brands.cbegin(), catalog.brands.cend(),
                                        [&](const Brand &b) { return b.name == brandName; });
        const bool brandKnown = brand != catalog.brands.cend();
        if (!brandKnown)
            errors << u"%1: unknown brand"_s.arg(where);

        QList<ProductSource> sources;
        for (const auto &uv : so.value("sources").toArray()) {
            const ProductSource source = parseSource(uv.toObject(), where, errors);
            const QUrl url(source.url, QUrl::StrictMode);
            // Without a known brand or any domain, every source would be reported as well.
            if (url.scheme() == u"https" && brandKnown && !brand->domains.isEmpty()
                && !onDomain(url.host().toLower(), brand->domains))
                errors << u"%1: source %2 is not on the brand's own domain"_s.arg(where,
                                                                                  source.url);
            sources << source;
        }
        if (sources.isEmpty())
            errors << u"%1: needs sources"_s.arg(where);

        for (const auto &pv : so.value("products").toArray()) {
            const QJsonObject po = pv.toObject();
            Product product;
            product.brand = brandName;
            product.series = seriesName;
            product.model = po.value("model").toString();
            product.article = po.value("article").toString();
            product.item = po.value("item").toString();
            product.sources = sources;
            const QString productWhere = u"product %1 %2"_s.arg(brandName, product.model);
            requireText(product.model, u"model"_s, where, errors);
            const QString key = brandName + u'\n' + product.model;
            if (!product.model.isEmpty() && models.contains(key))
                errors << u"%1: duplicate product"_s.arg(productWhere);
            models.insert(key);

            std::optional<double> itemRated;
            if (!itemRating(catalog, product.item, itemRated))
                errors << u"%1: unknown item %2"_s.arg(productWhere, product.item);
            else if (po.contains("ratedPressure") != itemRated.has_value())
                errors << u"%1: a product has a rating exactly when its item has one"_s.arg(
                        productWhere);
            if (po.contains("ratedPressure")) {
                product.ratedPressure = po.value("ratedPressure").toDouble();
                if (!isPositive(*product.ratedPressure))
                    errors << u"%1: rated pressure must be positive"_s.arg(productWhere);
            }
            parsePack(catalog, po, product, productWhere, errors);
            if (po.contains("line")) {
                product.line = po.value("line").toString();
                if (product.line != u"cold" && product.line != u"hot")
                    errors << u"%1: line must be cold or hot"_s.arg(productWhere);
                const PartType *part = catalog.part(product.item);
                if (!part || part->mount != Mount::Manifold)
                    errors << u"%1: line needs a manifold item"_s.arg(productWhere);
            }
            catalog.products << product;
        }
    }
}

// A use's figure counts only on the own site of a brand that sells that material, as a product's
// source does (ADR 0013); the products name the materials, so this runs after them.
void checkUseSources(const Catalog &catalog, QStringList &errors)
{
    for (const SealingType &sealing : catalog.sealings) {
        for (const SealingUse &use : sealing.uses) {
            QStringList domains;
            for (const Product &product : catalog.products) {
                const auto brand
                        = std::find_if(catalog.brands.cbegin(), catalog.brands.cend(),
                                       [&](const Brand &b) { return b.name == product.brand; });
                if (product.material == use.material && brand != catalog.brands.cend())
                    domains << brand->domains;
            }
            const QString where = u"sealing %1 use %2"_s.arg(sealing.id, use.material);
            for (const ProductSource &source : use.sources) {
                const QUrl url(source.url, QUrl::StrictMode);
                // An http:// source has its error already.
                if (url.scheme() == u"https" && !onDomain(url.host().toLower(), domains))
                    errors << u"%1: source %2 is not on the domain of a brand that sells it"_s.arg(
                            where, source.url);
            }
        }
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
    if (const auto root = parseFile(sources.products, u"products.json"_s, load.errors)) {
        loadProducts(*root, load.catalog, load.errors);
        checkUseSources(load.catalog, load.errors);
    }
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
