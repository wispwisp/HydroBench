// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/catalogstrings.h"
#include "core/joints.h"

#include <QtTest>

#include <functional>

using Edit = std::function<void(CatalogSources &)>;
Q_DECLARE_METATYPE(Edit)

using namespace Qt::StringLiterals;

namespace {

CatalogSources fixture()
{
    CatalogSources s;
    s.parts = R"json({
        "schemaVersion": 1,
        "parts": [{
            "id": "x", "name": "Ball valve", "description": "Shuts off the line.",
            "picture": "x.svg", "width": 20, "height": 40,
            "mount": "line", "designation": "BV",
            "directional": true, "scale": 10, "loss": 2.5,
            "ports": [
                {"name": "in", "x": 10, "y": 0, "thread": "1/2", "gender": "female",
                 "nut": true, "separable": true},
                {"name": "out", "x": 10, "y": 40, "thread": "3/4", "gender": "male"},
                {"name": "side", "x": 20, "y": 20, "thread": "1/4", "gender": "female"}
            ]
        }]
    })json";
    s.fixtures = R"json({
        "schemaVersion": 1,
        "fixtures": [{
            "id": "y", "name": "Basin", "description": "A basin.", "picture": "y.svg",
            "width": 30, "height": 50, "flow": 6.5, "minPressure": 0.5, "pipeLength": 2,
            "ports": [{"name": "cold", "x": 15, "y": 0, "thread": "1/2", "gender": "male"}]
        }]
    })json";
    s.connections = R"json({
        "schemaVersion": 1,
        "fittings": [{
            "id": "f", "name": "Coupling", "description": "Joins.", "ratedPressure": 16,
            "ends": [{"thread": "1/2", "gender": "male", "separable": true}], "pipe": "p"
        }],
        "sealings": [{"id": "s", "name": "Tape", "description": "Seals a thread."}],
        "pipes": [{"id": "p", "name": "PPR pipe", "description": "Pipe.", "outerDiameter": 20,
                   "wall": 3.4, "joining": "axial-sleeve", "ratedPressure": 20}]
    })json";
    s.palette = R"json({
        "schemaVersion": 1,
        "groups": [{"name": "Valves", "entries": [
            {"part": "x", "purpose": "shuts off"},
            {"fixture": "y", "purpose": "washes"}
        ]}]
    })json";
    s.products = R"json({"schemaVersion": 1, "brands": [], "series": []})json";
    return s;
}

// The valid catalog plus one brand with one series: a rated part and an unrated sealing.
CatalogSources withProducts()
{
    CatalogSources s = fixture();
    s.parts.replace(R"j("directional": true,)j", R"j("directional": true, "ratedPressure": 10,)j");
    s.products = R"json({
        "schemaVersion": 1,
        "brands": [{"name": "Valtec", "domains": ["valtec.ru"]}],
        "series": [{
            "brand": "Valtec", "series": "Base",
            "sources": [
                {"url": "https:SLASHESvaltec.ru/catalog.pdf", "accessed": "2026-12-01"},
                {"url": "https:SLASHESwww.valtec.ru/x", "accessed": "2026-11-30"}
            ],
            "products": [
                {"model": "VT.1", "article": "A-1", "item": "x", "ratedPressure": 16},
                {"model": "VT.2", "article": "A-2", "item": "s"}
            ]
        }]
    })json";
    // moc misreads a literal double slash inside a raw string.
    s.products.replace("SLASHES", "//");
    return s;
}

void replace(QByteArray &file, const char *from, const char *to)
{
    file.replace(from, to);
}

// withProducts() plus a flagged part, a manifold whose product names its line, and two uses of
// the sealing, one practical and one sourced, each with a pack.
CatalogSources withPacks()
{
    CatalogSources s = withProducts();
    replace(s.parts, R"("designation": "BV",)", R"("designation": "BV", "leakProtection": true,)");
    replace(s.parts, R"("parts": [)",
            R"("parts": [{"id": "m", "name": "Manifold", "description": "Shares.", )"
            R"("picture": "m.svg", "width": 40, "height": 20, "mount": "manifold", )"
            R"("designation": "M", "ratedPressure": 10, "ports": [)"
            R"({"name": "in", "x": 0, "y": 10, "thread": "3/4", "gender": "female"},)"
            R"({"name": "out", "x": 40, "y": 10, "thread": "3/4", "gender": "male"},)"
            R"({"name": "outlet-1", "x": 20, "y": 20, "thread": "1/2", "gender": "male"}]},)");
    replace(s.connections, R"("description": "Seals a thread.")",
            R"("description": "Seals a thread.", "uses": [)"
            R"({"material": "flax", "name": "Flax", "unit": "g", )"
            R"("perSeal": {"1/4": 0.5, "1/2": 1, "3/4": 1.5}, "practical": true},)"
            R"({"material": "paste", "name": "Paste", "unit": "ml", )"
            R"("perSeal": {"1/4": 0.2, "1/2": 0.4, "3/4": 0.6}, )"
            R"("sources": [{"url": "https:SLASHESvaltec.ru/paste.pdf", "accessed": "2026-12-20"}]}])");
    // moc misreads a literal double slash inside a raw string.
    replace(s.connections, "SLASHES", "//");
    replace(s.products, R"({"model": "VT.2", "article": "A-2", "item": "s"})",
            R"({"model": "VT.2", "article": "A-2", "item": "s", "material": "flax", )"
            R"("packAmount": 100},)"
            R"({"model": "VT.3", "article": "A-3", "item": "s", "material": "paste", )"
            R"("packAmount": 50},)"
            R"({"model": "VT.4", "article": "A-4", "item": "m", "ratedPressure": 10, )"
            R"("line": "cold"})");
    return s;
}

} // namespace

class TestCatalog : public QObject
{
    Q_OBJECT
private slots:
    void loadsValidCatalog();
    void rejectsInvalidCatalog_data();
    void rejectsInvalidCatalog();
    void loadsFlushableMesh();
    void loadsFouls();
    void loadsEngineeringGroup();
    void loadsPistonReducerSymbol();
    void loadsSetPoint();
    void loadsSymbol();
    void rejectsUnknownSymbol();
    void symbolDataMatchesSpec();
    void loadsProducts();
    void acceptsSubdomainOfBrandDomain();
    void rejectsInvalidProducts_data();
    void rejectsInvalidProducts();
    void loadsUsesPacksAndLines();
    void rejectsInvalidUsesPacksAndLines_data();
    void rejectsInvalidUsesPacksAndLines();
    void embeddedCatalogLoadsWithoutErrors();
    void simulationDataMatchesSpec();
    void leakDataMatchesSpec();
    void knockAndMeshDataMatchesSpec();
    void partsMatchSpec();
    void partsFollowOrientation();
    void fixturesMatchSpec();
    void connectionsMatchSpec();
    void everyPipeFitsEveryPort();
    void couplingHasItsStoutProduct();
    void catalogStringsAreRegisteredForTranslation();
    void valtecCoversTheUnit();
    void leakProtectionBrandsCoverTheKit();
    void sealingHasProducts();
    void premiumPicksArePresentOrRecorded();
    void noProductIsRatedBelowItsItem();
    void everySealingButTheGasketHasUses();
    void useNamesAreRegisteredForTranslation();
    void everySealingProductHasAPack();
    void stoutManifoldsNameTheirLine();
    void onlyLeakProtectionPartsAreFlagged();
    void figuresAreSourcedOrPractical();
    void newPartsMatchSpec();
    void pistonProductsMoved();
    void newItemsHaveProducts();
    void moreGroupHoldsTheNewParts();
};

void TestCatalog::loadsValidCatalog()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const Catalog &c = load.catalog;

    const PartType *part = c.part(u"x"_s);
    QVERIFY(part);
    QCOMPARE(part->name, u"Ball valve"_s);
    QCOMPARE(part->description, u"Shuts off the line."_s);
    QCOMPARE(part->picture, u"x.svg"_s);
    QCOMPARE(part->size, QSizeF(20, 40));
    QVERIFY(part->directional);
    QCOMPARE(part->ratedPressure, std::nullopt);
    QCOMPARE(part->scale, std::optional(10.0));
    QCOMPARE(part->loss, 2.5);
    QCOMPARE(part->mount, Mount::Line);
    QCOMPARE(part->designation, u"BV"_s);
    QCOMPARE(part->ports.size(), 3);
    const PortSpec *in = part->port(u"in"_s);
    QVERIFY(in);
    QCOMPARE(in->position, QPointF(10, 0));
    QCOMPARE(in->end, (EndSpec{ u"1/2"_s, Gender::Female, true, true }));
    QCOMPARE(part->port(u"out"_s)->end, (EndSpec{ u"3/4"_s, Gender::Male, false, false }));
    QCOMPARE(part->ports.at(2).name, u"side"_s);
    QVERIFY(!part->port(u"nope"_s));
    QVERIFY(!c.part(u"nope"_s));

    const FixtureType *basin = c.fixture(u"y"_s);
    QVERIFY(basin);
    QCOMPARE(basin->name, u"Basin"_s);
    QCOMPARE(basin->picture, u"y.svg"_s);
    QCOMPARE(basin->size, QSizeF(30, 50));
    QCOMPARE(basin->flow, 6.5);
    QCOMPARE(basin->minPressure, 0.5);
    QCOMPARE(basin->ports.size(), 1);
    QCOMPARE(basin->ports.first().name, u"cold"_s);
    QVERIFY(!c.fixture(u"nope"_s));

    QCOMPARE(c.fittings.size(), 1);
    const FittingType &fitting = c.fittings.first();
    QCOMPARE(fitting.id, u"f"_s);
    QCOMPARE(fitting.ratedPressure, 16.0);
    QCOMPARE(fitting.pipe, u"p"_s);
    QCOMPARE(fitting.ends, (QList<EndSpec>{ { u"1/2"_s, Gender::Male, false, true } }));
    QCOMPARE(c.sealings.size(), 1);
    QCOMPARE(c.sealings.first().name, u"Tape"_s);
    QCOMPARE(c.pipes.size(), 1);
    QCOMPARE(c.pipes.first().outerDiameter, 20.0);
    QCOMPARE(c.pipes.first().wall, 3.4);
    QCOMPARE(c.pipes.first().joining, PipeJoining::AxialSleeve);
    QCOMPARE(c.pipes.first().ratedPressure, 20.0);

    QCOMPARE(c.palette.size(), 1);
    QCOMPARE(c.palette.first().name, u"Valves"_s);
    QCOMPARE(c.palette.first().entries.size(), 2);
    QCOMPARE(c.palette.first().entries.at(0).part, u"x"_s);
    QCOMPARE(c.palette.first().entries.at(0).purpose, u"shuts off"_s);
    QCOMPARE(c.palette.first().entries.at(1).fixture, u"y"_s);
    QVERIFY(c.palette.first().entries.at(1).part.isEmpty());
}

void TestCatalog::rejectsInvalidCatalog_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<QString>("expected");

    const auto row = [](const char *name, const Edit &edit, const QString &expected) {
        QTest::newRow(name) << edit << expected;
    };
    row("not JSON", [](CatalogSources &s) { s.parts = "{"; }, u"parts.json"_s);
    row(
            "schemaVersion 2",
            [](CatalogSources &s) {
                replace(s.palette, R"("schemaVersion": 1)", R"("schemaVersion": 2)");
            },
            u"unsupported schema version"_s);
    row(
            "duplicate id",
            [](CatalogSources &s) {
                replace(s.parts, R"("parts": [)",
                        R"("parts": [{"id": "x", "name": "n", "description": "d", )"
                        R"("picture": "p.svg", "width": 1, "height": 1, "mount": "board", )"
                        R"("designation": "X", "ports": []},)");
            },
            u"duplicate id"_s);
    row(
            "duplicate id across kinds",
            [](CatalogSources &s) { replace(s.connections, R"("id": "f")", R"("id": "x")"); },
            u"duplicate id"_s);
    row(
            "missing name",
            [](CatalogSources &s) { replace(s.parts, R"("name": "Ball valve")", R"("name": "")"); },
            u"missing name"_s);
    row(
            "missing description",
            [](CatalogSources &s) {
                replace(s.parts, R"("description": "Shuts off the line.")", R"("description": "")");
            },
            u"missing description"_s);
    row(
            "missing picture",
            [](CatalogSources &s) {
                replace(s.parts, R"("picture": "x.svg")", R"("picture": "")");
            },
            u"missing picture"_s);
    row(
            "zero width",
            [](CatalogSources &s) { replace(s.parts, R"("width": 20)", R"("width": 0)"); },
            u"size"_s);
    row(
            "port outside picture",
            [](CatalogSources &s) { replace(s.parts, R"("x": 10, "y": 0)", R"("x": 25, "y": 0)"); },
            u"outside the picture"_s);
    row(
            "unknown thread",
            [](CatalogSources &s) { replace(s.parts, R"("thread": "1/2")", R"("thread": "1")"); },
            u"unknown thread"_s);
    row(
            "unknown gender",
            [](CatalogSources &s) {
                replace(s.parts, R"("gender": "male")", R"("gender": "neuter")");
            },
            u"unknown gender"_s);
    row(
            "duplicate port",
            [](CatalogSources &s) { replace(s.parts, R"("name": "side")", R"("name": "in")"); },
            u"duplicate port"_s);
    row(
            "directional without out",
            [](CatalogSources &s) { replace(s.parts, R"("name": "out")", R"("name": "other")"); },
            u"directional"_s);
    row(
            "rating not positive",
            [](CatalogSources &s) {
                replace(s.parts, R"("directional": true,)",
                        R"("directional": true, "ratedPressure": 0,)");
            },
            u"rated pressure"_s);
    row(
            "negative loss",
            [](CatalogSources &s) { replace(s.parts, R"("loss": 2.5)", R"("loss": -1)"); },
            u"loss"_s);
    row(
            "scale not positive",
            [](CatalogSources &s) { replace(s.parts, R"("scale": 10)", R"("scale": 0)"); },
            u"scale"_s);
    row(
            "mount missing",
            [](CatalogSources &s) { replace(s.parts, R"("mount": "line", )", ""); }, u"part x"_s);
    row(
            "unknown mount",
            [](CatalogSources &s) { replace(s.parts, R"("mount": "line")", R"("mount": "wall")"); },
            u"part x"_s);
    row(
            "side mount with three ports",
            [](CatalogSources &s) { replace(s.parts, R"("mount": "line")", R"("mount": "side")"); },
            u"part x"_s);
    row(
            "manifold without outlet-1",
            [](CatalogSources &s) {
                replace(s.parts, R"("mount": "line")", R"("mount": "manifold")");
            },
            u"part x"_s);
    row(
            "designation missing",
            [](CatalogSources &s) { replace(s.parts, R"("designation": "BV",)", ""); },
            u"part x"_s);
    row(
            "designation empty",
            [](CatalogSources &s) {
                replace(s.parts, R"("designation": "BV")", R"("designation": "")");
            },
            u"part x"_s);
    row(
            "designation lowercase",
            [](CatalogSources &s) {
                replace(s.parts, R"("designation": "BV")", R"("designation": "bv")");
            },
            u"part x"_s);
    row(
            "designation too long",
            [](CatalogSources &s) {
                replace(s.parts, R"("designation": "BV")", R"("designation": "ABCD")");
            },
            u"part x"_s);
    row(
            "designation with trailing newline",
            [](CatalogSources &s) {
                replace(s.parts, R"("designation": "BV")", R"("designation": "BV\n")");
            },
            u"part x"_s);
    row(
            "setPoint below range",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10)", R"("scale": 10, "setPoint": 1.4)");
            },
            u"part x"_s);
    row(
            "setPoint above range",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10)", R"("scale": 10, "setPoint": 6.1)");
            },
            u"part x"_s);
    row(
            "fixture flow zero",
            [](CatalogSources &s) { replace(s.fixtures, R"("flow": 6.5)", R"("flow": 0)"); },
            u"flow"_s);
    row(
            "fixture minPressure zero",
            [](CatalogSources &s) {
                replace(s.fixtures, R"("minPressure": 0.5)", R"("minPressure": 0)");
            },
            u"minimum pressure"_s);
    row(
            "fixture pipeLength zero",
            [](CatalogSources &s) {
                replace(s.fixtures, R"("pipeLength": 2)", R"("pipeLength": 0)");
            },
            u"pipeLength"_s);
    row(
            "fixture without pipeLength",
            [](CatalogSources &s) { replace(s.fixtures, R"(, "pipeLength": 2)", ""); },
            u"pipeLength"_s);
    row(
            "fixture without cold",
            [](CatalogSources &s) { replace(s.fixtures, R"("name": "cold")", R"("name": "hot")"); },
            u"cold"_s);
    row(
            "pipe wall too thick",
            [](CatalogSources &s) { replace(s.connections, R"("wall": 3.4)", R"("wall": 10)"); },
            u"wall"_s);
    row(
            "unknown joining",
            [](CatalogSources &s) {
                replace(s.connections, R"("joining": "axial-sleeve")", R"("joining": "glued")");
            },
            u"joining"_s);
    row(
            "fitting without ends",
            [](CatalogSources &s) {
                replace(s.connections,
                        R"("ends": [{"thread": "1/2", "gender": "male", )"
                        R"("separable": true}])",
                        R"("ends": [])");
            },
            u"ends"_s);
    row(
            "fitting unknown pipe",
            [](CatalogSources &s) {
                replace(s.connections, R"("pipe": "p")", R"("pipe": "nope")");
            },
            u"unknown pipe"_s);
    row(
            "palette unknown part",
            [](CatalogSources &s) { replace(s.palette, R"("part": "x")", R"("part": "nope")"); },
            u"unknown part"_s);
    row(
            "palette entry with both part and fixture",
            [](CatalogSources &s) {
                replace(s.palette, R"("part": "x")", R"("part": "x", "fixture": "y")");
            },
            u"exactly one"_s);
    row(
            "palette entry without purpose",
            [](CatalogSources &s) {
                replace(s.palette, R"("purpose": "shuts off")", R"("purpose": "")");
            },
            u"missing purpose"_s);
    row(
            "palette group without name",
            [](CatalogSources &s) { replace(s.palette, R"("name": "Valves")", R"("name": "")"); },
            u"missing name"_s);
    row(
            "unknown valve",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10,)", R"("scale": 10, "valve": "ajar",)");
            },
            u"valve"_s);
    row(
            "unknown mesh",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10,)", R"("scale": 10, "mesh": "ajar",)");
            },
            u"mesh"_s);
    row(
            "washable mesh",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10,)", R"("scale": 10, "mesh": "washable",)");
            },
            u"mesh must be cleanable, flushable or sealed"_s);
    row(
            "softensKnock off a side mount",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10,)", R"("scale": 10, "softensKnock": true,)");
            },
            u"softensKnock"_s);
    row(
            "oneWay without directional",
            [](CatalogSources &s) {
                replace(s.parts, R"("directional": true,)", R"("oneWay": true,)");
            },
            u"oneWay"_s);
    row(
            "counts without directional",
            [](CatalogSources &s) {
                replace(s.parts, R"("directional": true,)", R"("counts": true,)");
            },
            u"counts"_s);
    row(
            "negative outletLoss",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10,)", R"("scale": 10, "outletLoss": -1,)");
            },
            u"outletLoss"_s);
    row(
            "zero driveTime",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10,)",
                        R"("scale": 10, "valve": "open", "driveTime": 0,)");
            },
            u"driveTime"_s);
    row(
            "driveTime without valve",
            [](CatalogSources &s) {
                replace(s.parts, R"("scale": 10,)", R"("scale": 10, "driveTime": 10,)");
            },
            u"driveTime"_s);
    row(
            "zero tank",
            [](CatalogSources &s) {
                replace(s.fixtures, R"("pipeLength": 2)", R"("pipeLength": 2, "tank": 0)");
            },
            u"tank"_s);
    row(
            "palette entry twice",
            [](CatalogSources &s) { replace(s.palette, R"("fixture": "y")", R"("part": "x")"); },
            u"twice"_s);
}

void TestCatalog::rejectsInvalidCatalog()
{
    QFETCH(Edit, edit);
    QFETCH(QString, expected);
    const CatalogSources valid = fixture();
    CatalogSources sources = valid;
    edit(sources);
    QVERIFY2(sources.parts != valid.parts || sources.fixtures != valid.fixtures
                     || sources.connections != valid.connections
                     || sources.palette != valid.palette,
             "the edit changed nothing");
    const CatalogLoad load = loadCatalog(sources);
    QCOMPARE(load.errors.size(), 1);
    QVERIFY2(load.errors.first().contains(expected),
             qPrintable(u"expected \"%1\" in:\n%2"_s.arg(expected, load.errors.join(u'\n'))));
}

void TestCatalog::loadsFlushableMesh()
{
    CatalogSources sources = fixture();
    replace(sources.parts, R"("scale": 10,)", R"("scale": 10, "mesh": "flushable",)");
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QCOMPARE(load.catalog.part(u"x"_s)->mesh, Mesh::Flushable);
}

void TestCatalog::loadsFouls()
{
    CatalogSources sources = fixture();
    replace(sources.parts, R"("scale": 10,)", R"("scale": 10, "fouls": true,)");
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QVERIFY(load.catalog.part(u"x"_s)->fouls);
    QVERIFY(!loadCatalog(fixture()).catalog.part(u"x"_s)->fouls);
}

void TestCatalog::loadsEngineeringGroup()
{
    CatalogSources sources = fixture();
    replace(sources.palette, R"("groups": [)", R"("groups": [{"name": "Basics", "entries": []}, )");
    replace(sources.palette, R"("name": "Valves",)", R"("name": "Valves", "engineering": true,)");
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QCOMPARE(load.catalog.palette.size(), 2);
    QVERIFY(!load.catalog.palette.at(0).engineering);
    QVERIFY(load.catalog.palette.at(1).engineering);
}

void TestCatalog::loadsPistonReducerSymbol()
{
    CatalogSources sources = fixture();
    replace(sources.parts, R"("scale": 10,)", R"("scale": 10, "symbol": "piston-reducer",)");
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QCOMPARE(load.catalog.part(u"x"_s)->symbol, Symbol::PistonReducer);
}

void TestCatalog::loadsSetPoint()
{
    CatalogSources withSetPoint = fixture();
    withSetPoint.parts.replace(R"j("scale": 10)j", R"j("scale": 10, "setPoint": 3)j");
    const CatalogLoad load = loadCatalog(withSetPoint);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QCOMPARE(load.catalog.part(u"x"_s)->setPoint, std::optional(3.0));
    QCOMPARE(loadCatalog(fixture()).catalog.part(u"x"_s)->setPoint, std::nullopt);
}

void TestCatalog::loadsSymbol()
{
    CatalogSources withSymbol = fixture();
    withSymbol.parts.replace(R"j("scale": 10)j", R"j("scale": 10, "symbol": "gauge")j");
    const CatalogLoad load = loadCatalog(withSymbol);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QCOMPARE(load.catalog.part(u"x"_s)->symbol, Symbol::Gauge);
    QCOMPARE(loadCatalog(fixture()).catalog.part(u"x"_s)->symbol, Symbol::None);
}

void TestCatalog::rejectsUnknownSymbol()
{
    CatalogSources sources = fixture();
    sources.parts.replace(R"j("scale": 10)j", R"j("scale": 10, "symbol": "kettle")j");
    const CatalogLoad load = loadCatalog(sources);
    QCOMPARE(load.errors.size(), 1);
    QVERIFY2(load.errors.first().contains(u"symbol"_s), qPrintable(load.errors.join(u'\n')));
}

void TestCatalog::symbolDataMatchesSpec()
{
    const QMap<QString, Symbol> expected{
        { u"ball-valve"_s, Symbol::BallValve },
        { u"ball-valve-union"_s, Symbol::BallValve },
        { u"motorized-valve"_s, Symbol::MotorizedValve },
        { u"check-valve"_s, Symbol::CheckValve },
        { u"y-strainer"_s, Symbol::Strainer },
        { u"meter"_s, Symbol::Meter },
        { u"meter-spacer"_s, Symbol::Spacer },
        { u"reducer"_s, Symbol::Reducer },
        { u"gauge-6"_s, Symbol::Gauge },
        { u"gauge-10"_s, Symbol::Gauge },
        { u"gauge-16"_s, Symbol::Gauge },
        { u"arrestor"_s, Symbol::Arrestor },
        { u"tee"_s, Symbol::Tee },
        { u"manifold-2"_s, Symbol::Manifold },
        { u"manifold-3"_s, Symbol::Manifold },
        { u"manifold-4"_s, Symbol::Manifold },
        { u"manifold-cap"_s, Symbol::Cap },
        { u"air-vent"_s, Symbol::AirVent },
        { u"plug-1-2"_s, Symbol::Plug },
        { u"plug-1-4"_s, Symbol::Plug },
        { u"leak-controller"_s, Symbol::None },
        { u"floor-sensor"_s, Symbol::None },
        { u"piston-reducer"_s, Symbol::PistonReducer },
        { u"self-cleaning-strainer"_s, Symbol::Strainer },
        { u"pulse-meter"_s, Symbol::Meter },
    };
    QCOMPARE(embeddedCatalog().parts.size(), expected.size());
    for (const PartType &part : embeddedCatalog().parts) {
        QVERIFY2(expected.contains(part.id), qPrintable(part.id));
        QVERIFY2(part.symbol == expected.value(part.id), qPrintable(part.id));
    }
}

void TestCatalog::loadsProducts()
{
    const CatalogLoad load = loadCatalog(withProducts());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const Catalog &c = load.catalog;
    QCOMPARE(c.brands.size(), 1);
    QCOMPARE(c.brands.first().name, u"Valtec"_s);
    QCOMPARE(c.brands.first().domains, QStringList{ u"valtec.ru"_s });
    QCOMPARE(c.products.size(), 2);
    const Product &rated = c.products.at(0);
    QCOMPARE(rated.brand, u"Valtec"_s);
    QCOMPARE(rated.series, u"Base"_s);
    QCOMPARE(rated.model, u"VT.1"_s);
    QCOMPARE(rated.article, u"A-1"_s);
    QCOMPARE(rated.item, u"x"_s);
    QCOMPARE(rated.ratedPressure, std::optional(16.0));
    QCOMPARE(rated.sources.size(), 2);
    QCOMPARE(rated.sources.at(0).url, u"https://valtec.ru/catalog.pdf"_s);
    QCOMPARE(rated.sources.at(0).accessed, QDate(2026, 12, 1));
    QCOMPARE(rated.sources.at(1).url, u"https://www.valtec.ru/x"_s);
    QCOMPARE(rated.sources.at(1).accessed, QDate(2026, 11, 30));
    const Product &sealing = c.products.at(1);
    QCOMPARE(sealing.model, u"VT.2"_s);
    QCOMPARE(sealing.item, u"s"_s);
    QCOMPARE(sealing.ratedPressure, std::nullopt);
    QCOMPARE(sealing.sources.size(), 2);
}

void TestCatalog::acceptsSubdomainOfBrandDomain()
{
    CatalogSources s = withProducts();
    // Only the subdomain source is left.
    replace(s.products, R"({"url": "https://valtec.ru/catalog.pdf", "accessed": "2026-12-01"},)",
            "");
    const CatalogLoad load = loadCatalog(s);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    QCOMPARE(load.catalog.products.first().sources.size(), 1);
}

void TestCatalog::rejectsInvalidProducts_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<QString>("expected");

    const auto row = [](const char *name, const Edit &edit, const QString &expected) {
        QTest::newRow(name) << edit << expected;
    };
    row(
            "unknown brand",
            [](CatalogSources &s) {
                replace(s.products, R"("brand": "Valtec")", R"("brand": "Nope")");
            },
            u"unknown brand"_s);
    row(
            "brand without domains",
            [](CatalogSources &s) { replace(s.products, R"j(["valtec.ru"])j", "[]"); },
            u"needs domains"_s);
    row(
            "empty domain",
            [](CatalogSources &s) { replace(s.products, R"j(["valtec.ru"])j", R"j([""])j"); },
            u"bad domain \"\""_s);
    row(
            "dotless domain",
            [](CatalogSources &s) { replace(s.products, R"j(["valtec.ru"])j", R"j(["ru"])j"); },
            u"bad domain \"ru\""_s);
    row(
            "duplicate brand",
            [](CatalogSources &s) {
                replace(s.products, R"("brands": [)",
                        R"("brands": [{"name": "Valtec", "domains": ["valtec.ru"]},)");
            },
            u"duplicate brand"_s);
    row(
            "series without sources",
            [](CatalogSources &s) {
                s.products = R"json({"schemaVersion": 1,
                    "brands": [{"name": "Valtec", "domains": ["valtec.ru"]}],
                    "series": [{"brand": "Valtec", "series": "Base", "sources": [],
                                "products": []}]})json";
            },
            u"needs sources"_s);
    row(
            "http source",
            [](CatalogSources &s) {
                replace(s.products, "https://valtec.ru/catalog.pdf",
                        "http://valtec.ru/catalog.pdf");
            },
            u"https://"_s);
    row(
            "look-alike domain",
            [](CatalogSources &s) {
                replace(s.products, "https://valtec.ru/catalog.pdf", "https://notvaltec.ru/x");
            },
            u"not on"_s);
    row(
            "suffix domain",
            [](CatalogSources &s) {
                replace(s.products, "https://valtec.ru/catalog.pdf",
                        "https://valtec.ru.example.com/x");
            },
            u"not on"_s);
    row(
            "shop",
            [](CatalogSources &s) {
                replace(s.products, "https://valtec.ru/catalog.pdf", "https://market.yandex.ru/x");
            },
            u"not on"_s);
    row(
            "userinfo",
            [](CatalogSources &s) {
                replace(s.products, "https://valtec.ru/catalog.pdf",
                        "https://valtec.ru@evil.com/x");
            },
            u"not on"_s);
    row(
            "bad date", [](CatalogSources &s) { replace(s.products, "2026-12-01", "2026-13-01"); },
            u"accessed date"_s);
    row(
            "date with trailing text",
            [](CatalogSources &s) { replace(s.products, "2026-12-01", "2026-12-01xyz"); },
            u"accessed date"_s);
    row(
            "date with time",
            [](CatalogSources &s) { replace(s.products, "2026-12-01", "2026-12-01T10:00"); },
            u"accessed date"_s);
    row(
            "missing model",
            [](CatalogSources &s) { replace(s.products, R"("model": "VT.1")", R"("model": "")"); },
            u"missing model"_s);
    row(
            "duplicate product",
            [](CatalogSources &s) {
                replace(s.products, R"("model": "VT.2")", R"("model": "VT.1")");
            },
            u"duplicate product"_s);
    row(
            "unknown item",
            [](CatalogSources &s) { replace(s.products, R"("item": "s")", R"("item": "nope")"); },
            u"unknown item"_s);
    row(
            "item is a fixture",
            [](CatalogSources &s) { replace(s.products, R"("item": "s")", R"("item": "y")"); },
            u"unknown item"_s);
    row(
            "missing rating",
            [](CatalogSources &s) { replace(s.products, R"(, "ratedPressure": 16)", ""); },
            u"exactly when"_s);
    row(
            "rating on sealing",
            [](CatalogSources &s) {
                replace(s.products, R"("item": "s")", R"("item": "s", "ratedPressure": 5)");
            },
            u"exactly when"_s);
    row(
            "rating not positive",
            [](CatalogSources &s) {
                replace(s.products, R"("ratedPressure": 16)", R"("ratedPressure": 0)");
            },
            u"must be positive"_s);
}

void TestCatalog::rejectsInvalidProducts()
{
    QFETCH(Edit, edit);
    QFETCH(QString, expected);
    const CatalogSources valid = withProducts();
    CatalogSources sources = valid;
    edit(sources);
    QVERIFY2(sources.products != valid.products, "the edit changed nothing");
    const CatalogLoad load = loadCatalog(sources);
    QCOMPARE(load.errors.size(), 1);
    QVERIFY2(load.errors.first().contains(expected),
             qPrintable(u"expected \"%1\" in:\n%2"_s.arg(expected, load.errors.join(u'\n'))));
}

void TestCatalog::loadsUsesPacksAndLines()
{
    const CatalogLoad load = loadCatalog(withPacks());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const Catalog &c = load.catalog;
    QVERIFY(c.part(u"x"_s)->leakProtection);
    QVERIFY(!c.part(u"m"_s)->leakProtection);

    QCOMPARE(c.sealings.size(), 1);
    const QList<SealingUse> &uses = c.sealings.first().uses;
    QCOMPARE(uses.size(), 2);
    const SealingUse &flax = uses.at(0);
    QCOMPARE(flax.material, u"flax"_s);
    QCOMPARE(flax.name, u"Flax"_s);
    QCOMPARE(flax.unit, u"g"_s);
    QCOMPARE(flax.perSeal,
             (QMap<QString, double>{ { u"1/4"_s, 0.5 }, { u"1/2"_s, 1.0 }, { u"3/4"_s, 1.5 } }));
    QVERIFY(flax.practical);
    QVERIFY(flax.sources.isEmpty());
    const SealingUse &paste = uses.at(1);
    QCOMPARE(paste.material, u"paste"_s);
    QCOMPARE(paste.unit, u"ml"_s);
    QCOMPARE(paste.perSeal.value(u"3/4"_s), 0.6);
    QVERIFY(!paste.practical);
    QCOMPARE(paste.sources.size(), 1);
    QCOMPARE(paste.sources.first().url, u"https://valtec.ru/paste.pdf"_s);
    QCOMPARE(paste.sources.first().accessed, QDate(2026, 12, 20));

    QCOMPARE(c.products.size(), 4);
    const Product &valve = c.products.at(0);
    QVERIFY(valve.material.isEmpty());
    QCOMPARE(valve.packAmount, 0.0);
    QVERIFY(valve.line.isEmpty());
    QCOMPARE(c.products.at(1).material, u"flax"_s);
    QCOMPARE(c.products.at(1).packAmount, 100.0);
    QCOMPARE(c.products.at(2).material, u"paste"_s);
    QCOMPARE(c.products.at(2).packAmount, 50.0);
    QCOMPARE(c.products.at(3).line, u"cold"_s);
    QVERIFY(c.products.at(3).material.isEmpty());
}

void TestCatalog::rejectsInvalidUsesPacksAndLines_data()
{
    QTest::addColumn<Edit>("edit");
    QTest::addColumn<QString>("expected");

    const auto row = [](const char *name, const Edit &edit, const QString &expected) {
        QTest::newRow(name) << edit << expected;
    };
    row(
            "sealing product without a pack",
            [](CatalogSources &s) {
                replace(s.products, R"(, "material": "flax", "packAmount": 100)", "");
            },
            u"needs a pack"_s);
    row(
            "pack without its amount",
            [](CatalogSources &s) { replace(s.products, R"(, "packAmount": 100)", ""); },
            u"needs a pack"_s);
    row(
            "pack material not one of the item's uses",
            [](CatalogSources &s) {
                replace(s.products, R"("material": "flax")", R"("material": "hemp")");
            },
            u"not one of its item's uses"_s);
    row(
            "pack on a non-sealing",
            [](CatalogSources &s) {
                replace(s.products, R"("item": "x", "ratedPressure": 16)",
                        R"("item": "x", "ratedPressure": 16, "material": "flax", "packAmount": 1)");
            },
            u"not one of its item's uses"_s);
    row(
            "pack not positive",
            [](CatalogSources &s) {
                replace(s.products, R"("packAmount": 100)", R"("packAmount": 0)");
            },
            u"packAmount must be positive"_s);
    row(
            "line on a non-manifold",
            [](CatalogSources &s) {
                replace(s.products, R"("item": "x", "ratedPressure": 16)",
                        R"("item": "x", "ratedPressure": 16, "line": "hot")");
            },
            u"line needs a manifold"_s);
    row(
            "unknown line",
            [](CatalogSources &s) {
                replace(s.products, R"("line": "cold")", R"("line": "warm")");
            },
            u"line must be cold or hot"_s);
    row(
            "use missing a thread",
            [](CatalogSources &s) { replace(s.connections, R"("1/4": 0.5, )", ""); },
            u"missing amount for 1/4"_s);
    row(
            "use amount zero",
            [](CatalogSources &s) { replace(s.connections, R"("1/2": 1,)", R"("1/2": 0,)"); },
            u"amount for 1/2 must be positive"_s);
    row(
            "use amount negative",
            [](CatalogSources &s) { replace(s.connections, R"("3/4": 0.6)", R"("3/4": -0.6)"); },
            u"amount for 3/4 must be positive"_s);
    row(
            "use neither sourced nor practical",
            [](CatalogSources &s) { replace(s.connections, R"(, "practical": true)", ""); },
            u"sourced or practical"_s);
    row(
            "use both sourced and practical",
            [](CatalogSources &s) {
                replace(s.connections, R"("unit": "ml", )", R"("unit": "ml", "practical": true, )");
            },
            u"sourced or practical"_s);
    row(
            "use with an unknown unit",
            [](CatalogSources &s) { replace(s.connections, R"("unit": "g")", R"("unit": "kg")"); },
            u"unknown unit kg"_s);
    row(
            "use without a name",
            [](CatalogSources &s) {
                replace(s.connections, R"("name": "Paste")", R"("name": "")");
            },
            u"missing name"_s);
    row(
            "use without a material",
            [](CatalogSources &s) {
                // The paste's product goes too, or its pack would be reported as well.
                replace(s.connections, R"("material": "paste")", R"("material": "")");
                replace(s.products,
                        R"({"model": "VT.3", "article": "A-3", "item": "s", "material": "paste", )"
                        R"("packAmount": 50},)",
                        "");
            },
            u"missing material"_s);
    row(
            "use source off every brand's domain",
            [](CatalogSources &s) {
                replace(s.connections, "https://valtec.ru/paste.pdf",
                        "https://market.yandex.ru/paste");
            },
            u"not on the domain of a brand that sells it"_s);
    row(
            "use source on a brand that doesn't sell it",
            [](CatalogSources &s) {
                replace(s.products, R"("brands": [)",
                        R"("brands": [{"name": "Stout", "domains": ["stout.ru"]},)");
                replace(s.connections, "https://valtec.ru/paste.pdf", "https://stout.ru/paste");
            },
            u"not on the domain of a brand that sells it"_s);
    row(
            "use source over http",
            [](CatalogSources &s) {
                replace(s.connections, "https://valtec.ru/paste.pdf", "http://valtec.ru/paste.pdf");
            },
            u"https://"_s);
    row(
            "use source without a date",
            [](CatalogSources &s) {
                replace(s.connections, R"("accessed": "2026-12-20")", R"("accessed": "")");
            },
            u"accessed date"_s);
}

void TestCatalog::rejectsInvalidUsesPacksAndLines()
{
    QFETCH(Edit, edit);
    QFETCH(QString, expected);
    const CatalogSources valid = withPacks();
    QVERIFY2(loadCatalog(valid).errors.isEmpty(),
             qPrintable(loadCatalog(valid).errors.join(u'\n')));
    CatalogSources sources = valid;
    edit(sources);
    QVERIFY2(sources.parts != valid.parts || sources.connections != valid.connections
                     || sources.products != valid.products,
             "the edit changed nothing");
    const CatalogLoad load = loadCatalog(sources);
    QCOMPARE(load.errors.size(), 1);
    QVERIFY2(load.errors.first().contains(expected),
             qPrintable(u"expected \"%1\" in:\n%2"_s.arg(expected, load.errors.join(u'\n'))));
}

void TestCatalog::simulationDataMatchesSpec()
{
    const Catalog &c = embeddedCatalog();
    const QStringList closed{ u"ball-valve"_s, u"ball-valve-union"_s, u"manifold-2"_s,
                              u"manifold-3"_s, u"manifold-4"_s };
    for (const PartType &part : c.parts) {
        const Valve expected = closed.contains(part.id) ? Valve::StartsClosed
                : part.id == u"motorized-valve"         ? Valve::StartsOpen
                                                        : Valve::None;
        QVERIFY2(part.valve == expected, qPrintable(part.id));
        QCOMPARE(part.oneWay, part.id == u"check-valve");
        QCOMPARE(part.counts, part.id == u"meter" || part.id == u"pulse-meter");
        QCOMPARE(part.outletLoss,
                 part.id.startsWith(u"manifold-") && part.id != u"manifold-cap" ? 11.0 : 0.0);
    }
    for (const FixtureType &fixture : c.fixtures)
        QCOMPARE(fixture.tank, fixture.id == u"toilet-cistern" ? 6.0 : 0.0);
}

void TestCatalog::leakDataMatchesSpec()
{
    for (const PartType &part : embeddedCatalog().parts)
        QCOMPARE(part.driveTime, part.id == u"motorized-valve" ? 10.0 : 0.0);
}

void TestCatalog::knockAndMeshDataMatchesSpec()
{
    const Catalog &c = embeddedCatalog();
    for (const PartType &part : c.parts) {
        const Mesh expected = part.id == u"y-strainer"             ? Mesh::Cleanable
                : part.id == u"self-cleaning-strainer"             ? Mesh::Flushable
                : part.id == u"meter" || part.id == u"pulse-meter" ? Mesh::Sealed
                                                                   : Mesh::None;
        QVERIFY2(part.mesh == expected, qPrintable(part.id));
        QCOMPARE(part.softensKnock, part.id == u"arrestor");
    }
    const QStringList fast{ u"kitchen-mixer"_s,   u"washbasin-mixer"_s, u"bath-mixer"_s,
                            u"washing-machine"_s, u"dishwasher"_s,      u"bidet"_s,
                            u"shower"_s };
    for (const FixtureType &fixture : c.fixtures)
        QCOMPARE(fixture.fastClosing, fast.contains(fixture.id));
    QCOMPARE(c.fixture(u"dishwasher"_s)->description, c.fixture(u"washing-machine"_s)->description);
}

void TestCatalog::embeddedCatalogLoadsWithoutErrors()
{
    const CatalogLoad load = loadCatalog(embeddedCatalogSources());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
}

namespace {

struct ExpectedPort
{
    QString name;
    EndSpec end;
};

struct ExpectedPart
{
    QString id, name, picture;
    QList<ExpectedPort> ports;
    bool directional = false;
    bool rated = true;
    std::optional<double> scale;
    Mount mount = Mount::Line;
    QString designation;
};

ExpectedPort port(const QString &name, const char *thread, Gender gender, bool separable = false)
{
    return { name, { QString::fromLatin1(thread), gender, false, separable } };
}

// A rated part without a scale.
ExpectedPart part(const QString &id, const QString &name, const QString &picture,
                  const QList<ExpectedPort> &ports, bool directional = false)
{
    ExpectedPart result;
    result.id = id;
    result.name = name;
    result.picture = picture;
    result.ports = ports;
    result.directional = directional;
    return result;
}

ExpectedPart unrated(ExpectedPart expected)
{
    expected.rated = false;
    return expected;
}

QList<ExpectedPart> expectedParts()
{
    const Gender f = Gender::Female;
    const Gender m = Gender::Male;
    const auto manifold = [&](int outlets) {
        QList<ExpectedPort> ports{ port(u"in"_s, "3/4", f), port(u"out"_s, "3/4", m) };
        for (int i = 1; i <= outlets; ++i)
            ports << port(u"outlet-%1"_s.arg(i), "1/2", m);
        return part(u"manifold-%1"_s.arg(outlets), u"Manifold, %1 outlets"_s.arg(outlets),
                    u"manifold-%1.svg"_s.arg(outlets), ports);
    };
    const auto gauge = [&](int scale) {
        ExpectedPart result
                = unrated(part(u"gauge-%1"_s.arg(scale), u"Pressure gauge 0–%1 bar"_s.arg(scale),
                               u"gauge.svg"_s, { port(u"in"_s, "1/4", m) }));
        result.scale = scale;
        return result;
    };
    ExpectedPart selfCleaning = part(u"self-cleaning-strainer"_s, u"Self-cleaning strainer"_s,
                                     u"self-cleaning-strainer.svg"_s,
                                     { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", f) }, true);
    selfCleaning.scale = 10; // its own gauge
    QList<ExpectedPart> parts{
        part(u"ball-valve"_s, u"Ball valve"_s, u"ball-valve.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", m) }),
        part(u"ball-valve-union"_s, u"Ball valve with union"_s, u"ball-valve-union.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", m, true) }),
        part(u"check-valve"_s, u"Check valve"_s, u"check-valve.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", f) }, true),
        part(u"y-strainer"_s, u"Y-strainer"_s, u"y-strainer.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", f) }, true),
        part(u"meter"_s, u"Water meter"_s, u"meter.svg"_s,
             { port(u"in"_s, "3/4", m), port(u"out"_s, "3/4", m) }, true),
        part(u"meter-spacer"_s, u"Meter spacer"_s, u"meter-spacer.svg"_s,
             { port(u"in"_s, "3/4", m), port(u"out"_s, "3/4", m) }),
        part(u"reducer"_s, u"Pressure reducer"_s, u"reducer.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", f), port(u"side"_s, "1/4", f) },
             true),
        gauge(6),
        gauge(10),
        gauge(16),
        part(u"arrestor"_s, u"Water-hammer arrestor"_s, u"arrestor.svg"_s,
             { port(u"in"_s, "1/2", m) }),
        part(u"tee"_s, u"Tee"_s, u"tee.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", f), port(u"side"_s, "1/2", f) }),
        manifold(2),
        manifold(3),
        manifold(4),
        part(u"manifold-cap"_s, u"Manifold cap"_s, u"manifold-cap.svg"_s,
             { port(u"in"_s, "3/4", f) }),
        // ½″ male: the market's vents (ADR 0013); the manifold's free ¾″ end takes an adapter.
        part(u"air-vent"_s, u"Air vent"_s, u"air-vent.svg"_s, { port(u"in"_s, "1/2", m) }),
        part(u"plug-1-2"_s, u"Plug ½″"_s, u"plug.svg"_s, { port(u"in"_s, "1/2", m) }),
        part(u"plug-1-4"_s, u"Plug ¼″"_s, u"plug-1-4.svg"_s, { port(u"in"_s, "1/4", m) }),
        part(u"motorized-valve"_s, u"Motorized valve"_s, u"motorized-valve.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", f) }),
        unrated(part(u"leak-controller"_s, u"Leak controller"_s, u"leak-controller.svg"_s, {})),
        unrated(part(u"floor-sensor"_s, u"Floor sensor"_s, u"floor-sensor.svg"_s, {})),
        part(u"piston-reducer"_s, u"Piston pressure reducer"_s, u"piston-reducer.svg"_s,
             { port(u"in"_s, "1/2", f), port(u"out"_s, "1/2", f), port(u"side"_s, "1/4", f) },
             true),
        selfCleaning,
        part(u"pulse-meter"_s, u"Water meter with pulse output"_s, u"pulse-meter.svg"_s,
             { port(u"in"_s, "3/4", m), port(u"out"_s, "3/4", m) }, true),
    };
    // Where each part goes and the prefix of its designation (ADR 0015).
    const QHash<QString, std::pair<Mount, QString>> placing{
        { u"ball-valve"_s, { Mount::Line, u"BV"_s } },
        { u"ball-valve-union"_s, { Mount::Line, u"BV"_s } },
        { u"motorized-valve"_s, { Mount::Line, u"MV"_s } },
        { u"y-strainer"_s, { Mount::Line, u"F"_s } },
        { u"meter"_s, { Mount::Line, u"WM"_s } },
        { u"meter-spacer"_s, { Mount::Line, u"S"_s } },
        { u"check-valve"_s, { Mount::Line, u"CV"_s } },
        { u"reducer"_s, { Mount::Line, u"PRV"_s } },
        { u"tee"_s, { Mount::Line, u"T"_s } },
        { u"gauge-6"_s, { Mount::Side, u"PG"_s } },
        { u"gauge-10"_s, { Mount::Side, u"PG"_s } },
        { u"gauge-16"_s, { Mount::Side, u"PG"_s } },
        { u"arrestor"_s, { Mount::Side, u"WA"_s } },
        { u"plug-1-2"_s, { Mount::Side, u"P"_s } },
        { u"plug-1-4"_s, { Mount::Side, u"P"_s } },
        { u"manifold-2"_s, { Mount::Manifold, u"M"_s } },
        { u"manifold-3"_s, { Mount::Manifold, u"M"_s } },
        { u"manifold-4"_s, { Mount::Manifold, u"M"_s } },
        { u"manifold-cap"_s, { Mount::ManifoldEnd, u"C"_s } },
        { u"air-vent"_s, { Mount::ManifoldEnd, u"AV"_s } },
        { u"leak-controller"_s, { Mount::Board, u"LC"_s } },
        { u"floor-sensor"_s, { Mount::Floor, u"LS"_s } },
        { u"piston-reducer"_s, { Mount::Line, u"PRV"_s } },
        { u"self-cleaning-strainer"_s, { Mount::Line, u"F"_s } },
        { u"pulse-meter"_s, { Mount::Line, u"WM"_s } },
    };
    for (ExpectedPart &want : parts) {
        want.mount = placing.value(want.id).first;
        want.designation = placing.value(want.id).second;
    }
    return parts;
}

} // namespace

void TestCatalog::partsMatchSpec()
{
    const QList<PartType> &parts = embeddedCatalog().parts;
    const QList<ExpectedPart> expected = expectedParts();
    QStringList ids, expectedIds;
    for (const PartType &type : parts)
        ids << type.id;
    for (const ExpectedPart &want : expected)
        expectedIds << want.id;
    QCOMPARE(ids, expectedIds);

    for (qsizetype i = 0; i < parts.size(); ++i) {
        const PartType &type = parts.at(i);
        const ExpectedPart &want = expected.at(i);
        const QByteArray where = type.id.toUtf8();
        QVERIFY2(type.name == want.name, where);
        QVERIFY2(type.picture == want.picture, where);
        QVERIFY2(type.ports.size() == want.ports.size(), where);
        for (qsizetype p = 0; p < type.ports.size(); ++p) {
            const QByteArray portWhere = where + ' ' + want.ports.at(p).name.toUtf8();
            QVERIFY2(type.ports.at(p).name == want.ports.at(p).name, portWhere);
            QVERIFY2(type.ports.at(p).end == want.ports.at(p).end, portWhere);
        }
        QVERIFY2(type.directional == want.directional, where);
        QVERIFY2(type.scale == want.scale, where);
        QVERIFY2(type.ratedPressure.has_value() == want.rated, where);
        QVERIFY2(type.mount == want.mount, where);
        QVERIFY2(type.designation == want.designation, where);
        QVERIFY2(type.setPoint.has_value()
                         == (type.id == u"reducer"_s || type.id == u"piston-reducer"_s),
                 where);
    }
    const PartType *reducer = embeddedCatalog().part(u"reducer"_s);
    QVERIFY(reducer);
    QVERIFY(reducer->setPoint.has_value());
    QCOMPARE(reducer->setPoint, std::optional(3.0));
    QCOMPARE(embeddedCatalog().part(u"meter"_s)->size.height(), 110.0);
    QCOMPARE(embeddedCatalog().part(u"meter-spacer"_s)->size.height(), 110.0);
}

void TestCatalog::partsFollowOrientation()
{
    const QList<PartType> &parts = embeddedCatalog().parts;
    QVERIFY(!parts.isEmpty());
    for (const PartType &type : parts) {
        const QByteArray where = type.id.toUtf8();
        const QSizeF size = type.size;
        const PortSpec *in = type.port(u"in"_s);
        const PortSpec *out = type.port(u"out"_s);
        if (type.port(u"outlet-1"_s)) {
            // A manifold section lies across the line.
            QVERIFY2(in && in->position.x() == 0, where);
            QVERIFY2(out && out->position.x() == size.width(), where);
            for (const PortSpec &p : type.ports) {
                if (p.name.startsWith(u"outlet-"_s))
                    QVERIFY2(p.position.y() == size.height(), where + ' ' + p.name.toUtf8());
            }
        } else if (in && out) {
            QVERIFY2(in->position.y() == 0, where);
            QVERIFY2(out->position.y() == size.height(), where);
        } else if (type.ports.size() == 1) {
            QVERIFY2(type.ports.first().position.x() == 0, where);
        } else {
            QVERIFY2(type.ports.isEmpty(), where);
        }
        if (const PortSpec *side = type.port(u"side"_s))
            QVERIFY2(side->position.x() == size.width(), where);
    }
}

void TestCatalog::fixturesMatchSpec()
{
    struct ExpectedFixture
    {
        QString id, name, picture;
        QStringList ports;
        double flow, minPressure; // ADR 0014
        double pipeLength;        // m, F07
    };
    const QStringList mixer{ u"hot"_s, u"cold"_s };
    const QStringList cold{ u"cold"_s };
    const QList<ExpectedFixture> expected{
        { u"kitchen-mixer"_s, u"Kitchen mixer"_s, u"kitchen-mixer.svg"_s, mixer, 7.2, 1.96, 8 },
        { u"washbasin-mixer"_s, u"Washbasin mixer"_s, u"washbasin-mixer.svg"_s, mixer, 7.2, 1.96,
          2 },
        { u"bath-mixer"_s, u"Bath and shower mixer"_s, u"bath-mixer.svg"_s, mixer, 15, 1.96, 3 },
        { u"toilet-cistern"_s, u"Toilet cistern"_s, u"toilet-cistern.svg"_s, cold, 6, 1.96, 1.5 },
        { u"washing-machine"_s, u"Washing machine"_s, u"washing-machine.svg"_s, cold, 12, 1.96, 3 },
        { u"dishwasher"_s, u"Dishwasher"_s, u"dishwasher.svg"_s, cold, 12, 1.96, 8 },
        { u"bidet"_s, u"Bidet or hygienic shower"_s, u"bidet.svg"_s, mixer, 4.8, 1.96, 2 },
        { u"shower"_s, u"Shower cabin"_s, u"shower.svg"_s, mixer, 7.2, 1.96, 3 },
    };
    const QList<FixtureType> &fixtures = embeddedCatalog().fixtures;
    QStringList ids, expectedIds;
    for (const FixtureType &type : fixtures)
        ids << type.id;
    for (const ExpectedFixture &want : expected)
        expectedIds << want.id;
    QCOMPARE(ids, expectedIds);

    const EndSpec halfInchFemale{ u"1/2"_s, Gender::Female };
    for (qsizetype i = 0; i < fixtures.size(); ++i) {
        const FixtureType &type = fixtures.at(i);
        const ExpectedFixture &want = expected.at(i);
        const QByteArray where = type.id.toUtf8();
        QVERIFY2(type.name == want.name, where);
        QVERIFY2(type.picture == want.picture, where);
        QStringList names;
        for (const PortSpec &p : type.ports) {
            names << p.name;
            const QByteArray portWhere = where + ' ' + p.name.toUtf8();
            QVERIFY2(p.end == halfInchFemale, portWhere);
            QVERIFY2(p.position.y() == 0, portWhere);
        }
        QVERIFY2(names == want.ports, where);
        if (names == mixer)
            QVERIFY2(type.ports.at(0).position.x() < type.ports.at(1).position.x(), where);
        QVERIFY2(qFuzzyCompare(type.flow, want.flow), where);
        QVERIFY2(qFuzzyCompare(type.minPressure, want.minPressure), where);
        QVERIFY2(qFuzzyCompare(type.pipeLength, want.pipeLength), where);
    }
}

void TestCatalog::everyPipeFitsEveryPort()
{
    const Catalog &c = embeddedCatalog();
    QList<PortSpec> ports;
    for (const PartType &part : c.parts) {
        if (part.mount != Mount::Manifold)
            continue;
        for (const PortSpec &p : part.ports) {
            if (p.name.startsWith(u"outlet-"))
                ports << p;
        }
    }
    for (const FixtureType &fixture : c.fixtures)
        ports << fixture.ports;
    QVERIFY(!ports.isEmpty());
    for (const PipeType &pipe : c.pipes) {
        for (const PortSpec &port : ports) {
            const QByteArray where = (pipe.id + u" "_s + port.name).toUtf8();
            QVERIFY2(!pipeFitting(c, pipe.id, port.end).isEmpty(), where);
        }
    }
}

void TestCatalog::connectionsMatchSpec()
{
    const auto end
            = [](const char *thread, Gender gender, bool nut = false, bool separable = false) {
                  return EndSpec{ QString::fromLatin1(thread), gender, nut, separable };
              };
    const EndSpec m12 = end("1/2", Gender::Male);
    const EndSpec f12 = end("1/2", Gender::Female);
    const EndSpec m34 = end("3/4", Gender::Male);
    const EndSpec f34 = end("3/4", Gender::Female);
    struct ExpectedFitting
    {
        QString id, name;
        QList<EndSpec> ends;
        QString pipe;
    };
    const QList<ExpectedFitting> fittings{
        { u"nipple"_s, u"Nipple"_s, { m12, m12 }, {} },
        { u"union"_s, u"Union"_s, { end("1/2", Gender::Female, true, true), m12 }, {} },
        { u"extension"_s, u"Extension"_s, { f12, m12 }, {} },
        { u"coupling"_s, u"Coupling"_s, { f12, f12 }, {} },
        { u"adapter-3-4m-1-2f"_s, u"Adapter ¾″ M × ½″ F"_s, { m34, f12 }, {} },
        { u"adapter-3-4f-1-2m"_s, u"Adapter ¾″ F × ½″ M"_s, { f34, m12 }, {} },
        { u"adapter-3-4f-1-2f"_s, u"Adapter ¾″ F × ½″ F"_s, { f34, f12 }, {} },
        { u"bushing-1-2m-1-4f"_s, u"Bushing ½″ × ¼″"_s, { m12, end("1/4", Gender::Female) }, {} },
        { u"elbow-3-4"_s, u"Elbow ¾″"_s, { f34, m34 }, {} },
        { u"nut-connector"_s,
          u"Meter nut connector"_s,
          { end("3/4", Gender::Female, true, true), m12 },
          {} },
        { u"ppr-20-male"_s, u"PPR 20 × ½″ M"_s, { m12 }, u"ppr-20"_s },
        { u"ppr-20-female"_s, u"PPR 20 × ½″ F"_s, { f12 }, u"ppr-20"_s },
        { u"mp-16-male"_s, u"Metal-plastic 16 × ½″ M"_s, { m12 }, u"mp-16"_s },
        { u"mp-16-female"_s, u"Metal-plastic 16 × ½″ F"_s, { f12 }, u"mp-16"_s },
        { u"pex-16-male"_s, u"PEX 16 × ½″ M"_s, { m12 }, u"pex-16"_s },
        { u"pex-16-female"_s, u"PEX 16 × ½″ F"_s, { f12 }, u"pex-16"_s },
        { u"ppr-25-male"_s, u"PPR 25 × ½″ M"_s, { m12 }, u"ppr-25"_s },
        { u"ppr-25-female"_s, u"PPR 25 × ½″ F"_s, { f12 }, u"ppr-25"_s },
        { u"mp-20-male"_s, u"Metal-plastic 20 × ½″ M"_s, { m12 }, u"mp-20"_s },
        { u"mp-20-female"_s, u"Metal-plastic 20 × ½″ F"_s, { f12 }, u"mp-20"_s },
    };
    const Catalog &c = embeddedCatalog();
    QStringList ids, expectedIds;
    for (const FittingType &fitting : c.fittings)
        ids << fitting.id;
    for (const ExpectedFitting &fitting : fittings)
        expectedIds << fitting.id;
    QCOMPARE(ids, expectedIds);
    for (qsizetype i = 0; i < fittings.size(); ++i) {
        const QByteArray where = fittings.at(i).id.toUtf8();
        QVERIFY2(c.fittings.at(i).name == fittings.at(i).name, where);
        QVERIFY2(c.fittings.at(i).ends == fittings.at(i).ends, where);
        QVERIFY2(c.fittings.at(i).pipe == fittings.at(i).pipe, where);
    }

    // Ratings: a pipe-to-thread fitting takes its pipe's; the others the lowest of their products
    // (ADR 0013); the three with no verified product take the lowest thread fitting's.
    const QHash<QString, double> rating{
        { u"nipple"_s, 16 },
        { u"union"_s, 10 },
        { u"extension"_s, 16 },
        { u"coupling"_s, 16 },
        { u"adapter-3-4m-1-2f"_s, 16 },
        { u"adapter-3-4f-1-2m"_s, 10 },
        { u"adapter-3-4f-1-2f"_s, 10 },
        { u"bushing-1-2m-1-4f"_s, 16 },
        { u"elbow-3-4"_s, 16 },
        { u"nut-connector"_s, 10 },
    };
    for (const FittingType &fitting : c.fittings) {
        const QByteArray where = fitting.id.toUtf8();
        if (fitting.pipe.isEmpty()) {
            QVERIFY2(rating.contains(fitting.id), where);
            QVERIFY2(fitting.ratedPressure == rating.value(fitting.id), where);
        } else {
            const auto pipe = std::find_if(c.pipes.cbegin(), c.pipes.cend(),
                                           [&](const PipeType &p) { return p.id == fitting.pipe; });
            QVERIFY2(pipe != c.pipes.cend(), where);
            QVERIFY2(fitting.ratedPressure == pipe->ratedPressure, where);
        }
    }

    QStringList sealingIds, sealingNames;
    for (const SealingType &sealing : c.sealings)
        sealingIds << sealing.id, sealingNames << sealing.name;
    QCOMPARE(sealingIds,
             (QStringList{ u"flax-paste"_s, u"sealing-thread"_s, u"ptfe-tape"_s, u"anaerobic-gel"_s,
                           u"gasket"_s }));
    QCOMPARE(sealingNames,
             (QStringList{ u"Flax with paste"_s, u"Sealing thread"_s, u"PTFE tape"_s,
                           u"Anaerobic gel"_s, u"Gasket"_s }));

    // ADR 0014's pipe table.
    struct ExpectedPipe
    {
        QString id, name;
        double outerDiameter, wall;
        PipeJoining joining;
        double rated;
    };
    const QList<ExpectedPipe> pipes{
        { u"ppr-20"_s, u"PPR pipe 20 (welded)"_s, 20, 2.8, PipeJoining::Welded, 20 },
        { u"mp-16"_s, u"Metal-plastic pipe 16 (compression)"_s, 16, 2.0, PipeJoining::Compression,
          10 },
        { u"pex-16"_s, u"PEX pipe 16 (axial sleeve)"_s, 16, 2.2, PipeJoining::AxialSleeve, 16 },
        { u"ppr-25"_s, u"PPR pipe 25 (welded)"_s, 25, 3.5, PipeJoining::Welded, 20 },
        { u"mp-20"_s, u"Metal-plastic pipe 20 (compression)"_s, 20, 2.0, PipeJoining::Compression,
          10 },
    };
    QCOMPARE(c.pipes.size(), pipes.size());
    for (qsizetype i = 0; i < pipes.size(); ++i) {
        const QByteArray where = pipes.at(i).id.toUtf8();
        const PipeType &pipe = c.pipes.at(i);
        QVERIFY2(pipe.id == pipes.at(i).id, where);
        QVERIFY2(pipe.name == pipes.at(i).name, where);
        QVERIFY2(pipe.outerDiameter == pipes.at(i).outerDiameter, where);
        QVERIFY2(pipe.wall == pipes.at(i).wall, where);
        QVERIFY2(pipe.joining == pipes.at(i).joining, where);
        QVERIFY2(pipe.ratedPressure == pipes.at(i).rated, where);
    }
}

void TestCatalog::catalogStringsAreRegisteredForTranslation()
{
    const Catalog &c = embeddedCatalog();
    QStringList texts;
    for (const PartType &type : c.parts)
        texts << type.name << type.description;
    for (const FixtureType &type : c.fixtures)
        texts << type.name << type.description;
    for (const FittingType &fitting : c.fittings)
        texts << fitting.name << fitting.description;
    for (const SealingType &sealing : c.sealings)
        texts << sealing.name << sealing.description;
    for (const PipeType &pipe : c.pipes)
        texts << pipe.name << pipe.description;
    for (const PaletteGroup &group : c.palette) {
        texts << group.name;
        for (const PaletteEntry &entry : group.entries)
            texts << entry.purpose;
    }
    const QStringList sources = catalogTranslationSources();
    for (const QString &text : std::as_const(texts))
        QVERIFY2(sources.contains(text), qPrintable(text));
}

namespace {

bool hasProduct(const QString &brand, const QString &item, const QString &model = {})
{
    const QList<Product> &products = embeddedCatalog().products;
    return std::any_of(products.begin(), products.end(), [&](const Product &p) {
        return p.brand == brand && (item.isEmpty() || p.item == item) && p.model.contains(model);
    });
}

// The ADR's "Products and gaps" section, whitespace collapsed so wrapped lines match.
QString adrGapsSection()
{
    QFile file(QT_TESTCASE_SOURCEDIR "/../docs/adr/0013-component-catalog.md");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString text = QString::fromUtf8(file.readAll());
    const qsizetype start = text.indexOf(u"### Products and gaps"_s);
    if (start < 0)
        return {};
    const qsizetype end = text.indexOf(u"\n#"_s, start + 1);
    return text.mid(start, end < 0 ? -1 : end - start).simplified();
}

} // namespace

void TestCatalog::valtecCoversTheUnit()
{
    const QStringList items = { u"ball-valve"_s, u"check-valve"_s, u"y-strainer"_s, u"meter"_s,
                                u"reducer"_s,    u"gauge-10"_s,    u"arrestor"_s,   u"tee"_s,
                                u"manifold-3"_s, u"nipple"_s,      u"mp-16"_s };
    for (const QString &item : items)
        QVERIFY2(hasProduct(u"Valtec"_s, item), qPrintable(item));
}

void TestCatalog::leakProtectionBrandsCoverTheKit()
{
    // A brand may lack an item only if the ADR's gaps section says so on that brand's line,
    // spelling the item with a space ("motorized valve").
    const QString gaps = adrGapsSection().simplified();
    QVERIFY(!gaps.isEmpty());
    for (const QString &brand : { u"Neptun"_s, u"Gidrolock"_s, u"Аквасторож"_s }) {
        const qsizetype at = gaps.indexOf(u"- **%1**"_s.arg(brand));
        const QString line
                = at < 0 ? QString() : gaps.mid(at, gaps.indexOf(u" - **"_s, at + 1) - at);
        for (const QString &item :
             { u"motorized-valve"_s, u"leak-controller"_s, u"floor-sensor"_s }) {
            QString spaced = item;
            spaced.replace(u'-', u' ');
            QVERIFY2(hasProduct(brand, item) || line.contains(spaced),
                     qPrintable(brand + u' ' + item));
        }
    }
}

// The coupling's product, verified on the maker's page (F06).
void TestCatalog::couplingHasItsStoutProduct()
{
    const Catalog &c = embeddedCatalog();
    const auto it = std::find_if(c.products.cbegin(), c.products.cend(),
                                 [](const Product &p) { return p.item == u"coupling"_s; });
    QVERIFY(it != c.products.cend());
    QCOMPARE(it->brand, u"Stout"_s);
    QCOMPARE(it->article, u"SFT-0005-001212"_s);
    QCOMPARE(it->ratedPressure, std::optional<double>(16));
}

void TestCatalog::sealingHasProducts()
{
    for (const QString &item : { u"flax-paste"_s, u"sealing-thread"_s, u"anaerobic-gel"_s }) {
        const QList<Product> &products = embeddedCatalog().products;
        QVERIFY2(std::any_of(products.begin(), products.end(),
                             [&](const Product &p) { return p.item == item; }),
                 qPrintable(item));
    }
}

void TestCatalog::premiumPicksArePresentOrRecorded()
{
    const QString gaps = adrGapsSection();
    QVERIFY(!gaps.isEmpty());
    const QList<QPair<QString, QString>> picks = { { u"Resideo"_s, u"D04FM"_s },
                                                   { u"Caleffi"_s, u"5330"_s },
                                                   { u"Caleffi"_s, u"525"_s },
                                                   { u"Itap"_s, u"Europa"_s } };
    for (const auto &[brand, model] : picks)
        QVERIFY2(hasProduct(brand, {}, model) || gaps.contains(brand + u' ' + model),
                 qPrintable(brand + u' ' + model));
}

void TestCatalog::noProductIsRatedBelowItsItem()
{
    // An item's default rating is conservative (ADR 0013): at most the lowest of its products'.
    const Catalog &c = embeddedCatalog();
    QHash<QString, double> itemRating;
    for (const PartType &type : c.parts) {
        if (type.ratedPressure)
            itemRating.insert(type.id, *type.ratedPressure);
    }
    for (const FittingType &fitting : c.fittings)
        itemRating.insert(fitting.id, fitting.ratedPressure);
    for (const PipeType &pipe : c.pipes)
        itemRating.insert(pipe.id, pipe.ratedPressure);
    for (const Product &product : c.products) {
        if (product.ratedPressure)
            QVERIFY2(itemRating.contains(product.item)
                             && *product.ratedPressure >= itemRating.value(product.item),
                     qPrintable(product.brand + u' ' + product.model));
    }
}

void TestCatalog::everySealingButTheGasketHasUses()
{
    const QHash<QString, QStringList> materials{
        { u"flax-paste"_s, { u"flax"_s, u"paste"_s } },
        { u"sealing-thread"_s, { u"sealing-thread"_s } },
        { u"ptfe-tape"_s, { u"ptfe-tape"_s } },
        { u"anaerobic-gel"_s, { u"anaerobic-gel"_s } },
        { u"gasket"_s, {} },
    };
    const QHash<QString, std::pair<QString, QString>> nameAndUnit{
        { u"flax"_s, { u"Flax"_s, u"g"_s } },
        { u"paste"_s, { u"Sealing paste"_s, u"g"_s } },
        { u"sealing-thread"_s, { u"Sealing thread"_s, u"m"_s } },
        { u"ptfe-tape"_s, { u"PTFE tape"_s, u"m"_s } },
        { u"anaerobic-gel"_s, { u"Anaerobic gel"_s, u"ml"_s } },
    };
    const QList<SealingType> &sealings = embeddedCatalog().sealings;
    QCOMPARE(sealings.size(), materials.size());
    for (const SealingType &sealing : sealings) {
        QStringList found;
        for (const SealingUse &use : sealing.uses) {
            found << use.material;
            const QByteArray where = (sealing.id + u' ' + use.material).toUtf8();
            QVERIFY2(use.name == nameAndUnit.value(use.material).first, where);
            QVERIFY2(use.unit == nameAndUnit.value(use.material).second, where);
            const double quarter = use.perSeal.value(u"1/4"_s);
            const double half = use.perSeal.value(u"1/2"_s);
            const double threeQuarters = use.perSeal.value(u"3/4"_s);
            QVERIFY2(quarter > 0 && half > 0 && threeQuarters > 0, where);
            // A bigger thread takes more.
            QVERIFY2(quarter < half && half < threeQuarters, where);
        }
        QVERIFY2(found == materials.value(sealing.id), qPrintable(sealing.id));
    }
}

void TestCatalog::useNamesAreRegisteredForTranslation()
{
    const QStringList sources = catalogTranslationSources();
    qsizetype checked = 0;
    for (const SealingType &sealing : embeddedCatalog().sealings) {
        for (const SealingUse &use : sealing.uses) {
            QVERIFY2(sources.contains(use.name), qPrintable(use.name));
            ++checked;
        }
    }
    QVERIFY(checked > 0);
}

void TestCatalog::everySealingProductHasAPack()
{
    // Each pack is in its model's name (F04); Unigarn is flax alone and Multipak paste alone.
    const QHash<QString, std::pair<QString, double>> packs{
        { u"Unigarn 100 g"_s, { u"flax"_s, 100 } },
        { u"Multipak 50 g tube"_s, { u"paste"_s, 50 } },
        { u"Multipak 200 g tube"_s, { u"paste"_s, 200 } },
        { u"P.T.F.E. Tape 10 m x 12 mm"_s, { u"ptfe-tape"_s, 10 } },
        { u"Uni-Lock 160 m"_s, { u"sealing-thread"_s, 160 } },
        { u"LOCTITE 55 160 m"_s, { u"sealing-thread"_s, 160 } },
        { u"LOCTITE 577 50 ml"_s, { u"anaerobic-gel"_s, 50 } },
    };
    const Catalog &c = embeddedCatalog();
    qsizetype sealed = 0;
    for (const Product &product : c.products) {
        const QByteArray where = (product.brand + u' ' + product.model).toUtf8();
        const auto sealing = std::ranges::find(c.sealings, product.item, &SealingType::id);
        if (sealing == c.sealings.cend()) {
            QVERIFY2(product.material.isEmpty() && product.packAmount == 0, where);
            continue;
        }
        ++sealed;
        QVERIFY2(packs.contains(product.model), where);
        QVERIFY2(std::ranges::any_of(
                         sealing->uses,
                         [&](const SealingUse &use) { return use.material == product.material; }),
                 where);
        QVERIFY2(product.material == packs.value(product.model).first, where);
        QVERIFY2(product.packAmount == packs.value(product.model).second, where);
    }
    QCOMPARE(sealed, packs.size());
}

void TestCatalog::stoutManifoldsNameTheirLine()
{
    int cold = 0, hot = 0;
    for (const Product &product : embeddedCatalog().products) {
        const bool blue = product.model.contains(u"синие ручки"_s);
        const bool red = product.model.contains(u"красные ручки"_s);
        const QString expected = blue ? u"cold"_s : red ? u"hot"_s : QString();
        QVERIFY2(product.line == expected, qPrintable(product.brand + u' ' + product.model));
        cold += blue;
        hot += red;
    }
    // Stout's SMB-6201 (blue) and SMB-6200 (red), each with 2, 3 and 4 outlets.
    QCOMPARE(cold, 3);
    QCOMPARE(hot, 3);
}

void TestCatalog::onlyLeakProtectionPartsAreFlagged()
{
    const QStringList flagged{ u"motorized-valve"_s, u"leak-controller"_s, u"floor-sensor"_s };
    const Catalog &c = embeddedCatalog();
    for (const PartType &part : c.parts)
        QVERIFY2(part.leakProtection == flagged.contains(part.id), qPrintable(part.id));
    // The same parts as the palette's Leak protection group.
    const auto group = std::ranges::find(c.palette, u"Leak protection"_s, &PaletteGroup::name);
    QVERIFY(group != c.palette.cend());
    QStringList grouped;
    for (const PaletteEntry &entry : group->entries)
        grouped << entry.part;
    QCOMPARE(grouped, flagged);
}

void TestCatalog::moreGroupHoldsTheNewParts()
{
    QStringList names;
    QStringList flagged;
    QStringList grouped;
    for (const PaletteGroup &group : embeddedCatalog().palette) {
        names << group.name;
        if (!group.engineering)
            continue;
        flagged << group.name;
        for (const PaletteEntry &entry : group.entries)
            grouped << entry.part;
    }
    QCOMPARE(names,
             (QStringList{ u"Valves"_s, u"Filter and meter"_s, u"Pressure"_s,
                           u"Tees and manifolds"_s, u"Leak protection"_s, u"More"_s,
                           u"Fixtures"_s }));
    QCOMPARE(flagged, QStringList{ u"More"_s });
    QCOMPARE(grouped,
             (QStringList{ u"piston-reducer"_s, u"self-cleaning-strainer"_s, u"pulse-meter"_s }));
}

void TestCatalog::figuresAreSourcedOrPractical()
{
    const Catalog &c = embeddedCatalog();
    qsizetype checked = 0;
    for (const SealingType &sealing : c.sealings) {
        for (const SealingUse &use : sealing.uses) {
            ++checked;
            const QByteArray where = use.material.toUtf8();
            QVERIFY2(use.practical == use.sources.isEmpty(), where);
            // A maker's figure is on the site of a brand that sells this material.
            QStringList domains;
            for (const Product &product : c.products) {
                if (product.material != use.material)
                    continue;
                const auto brand = std::ranges::find(c.brands, product.brand, &Brand::name);
                if (brand != c.brands.cend())
                    domains << brand->domains;
            }
            for (const ProductSource &source : use.sources) {
                const QUrl url(source.url);
                const QString host = url.host().toLower();
                QVERIFY2(url.scheme() == u"https", where);
                QVERIFY2(std::ranges::any_of(domains,
                                             [&](const QString &d) {
                                                 return host == d || host.endsWith(u'.' + d);
                                             }),
                         where + ' ' + source.url.toUtf8());
                QVERIFY2(source.accessed.isValid(), where);
            }
        }
    }
    QVERIFY(checked > 0);
}

// F19's parts, as the spec's "What is added" gives them.
void TestCatalog::newPartsMatchSpec()
{
    const Catalog &c = embeddedCatalog();
    const PartType *piston = c.part(u"piston-reducer"_s);
    const PartType *strainer = c.part(u"self-cleaning-strainer"_s);
    const PartType *pulse = c.part(u"pulse-meter"_s);
    QVERIFY(piston && strainer && pulse);
    QCOMPARE(piston->setPoint, std::optional(3.0));
    QCOMPARE(piston->ratedPressure, std::optional(16.0));
    QCOMPARE(piston->loss, 30.0);
    QCOMPARE(piston->designation, u"PRV"_s);
    QCOMPARE(strainer->scale, std::optional(10.0));
    QCOMPARE(strainer->ratedPressure, std::optional(10.0));
    QCOMPARE(strainer->loss, 9.0);
    QCOMPARE(strainer->designation, u"F"_s);
    QVERIFY(strainer->mount == Mount::Line);
    QCOMPARE(pulse->ratedPressure, std::optional(16.0));
    QCOMPARE(pulse->loss, 9.0);
    QCOMPARE(pulse->designation, u"WM"_s);
    for (const PartType &part : c.parts)
        QVERIFY2(part.fouls == (part.id == u"piston-reducer"), qPrintable(part.id));
}

// Their makers call Stout's SVS-10xx and Giacomini's R153P and R153C piston types.
void TestCatalog::pistonProductsMoved()
{
    QHash<QString, QString> items;
    for (const Product &product : embeddedCatalog().products)
        items.insert(product.article, product.item);
    for (const QString &article :
         { u"SVS-1010-000015"_s, u"SVS-1008-000015"_s, u"R153PX003"_s, u"R153CX003"_s })
        QVERIFY2(items.value(article) == u"piston-reducer", qPrintable(article));
    for (const QString &article : { u"VT.089.N.04"_s, u"533441"_s, u"R153MY003"_s })
        QVERIFY2(items.value(article) == u"reducer", qPrintable(article));
}

void TestCatalog::newItemsHaveProducts()
{
    const QList<Product> &products = embeddedCatalog().products;
    for (const QString &item :
         { u"piston-reducer"_s, u"self-cleaning-strainer"_s, u"pulse-meter"_s, u"ppr-25"_s,
           u"mp-20"_s, u"ppr-25-male"_s, u"ppr-25-female"_s, u"mp-20-male"_s, u"mp-20-female"_s })
        QVERIFY2(std::ranges::any_of(products, [&](const Product &p) { return p.item == item; }),
                 qPrintable(item));
    QStringList articles;
    for (const Product &product : products)
        articles << product.article;
    for (const QString &article :
         { u"VT.389.N.04"_s, u"VT.390.N.04"_s, u"VLF-15U-IL.110"_s, u"VTp.700.FB20.25"_s,
           u"V2020.100"_s, u"SPM-0001-102020"_s, u"VTp.701.0.02504"_s, u"VTp.702.0.02504"_s,
           u"VTm.301.N.002004"_s, u"VTm.302.N.002004"_s, u"SFS-0001-001220"_s,
           u"SFS-0002-001220"_s })
        QVERIFY2(articles.contains(article), qPrintable(article));
}

QTEST_APPLESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
