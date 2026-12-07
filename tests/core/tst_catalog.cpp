// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"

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
            "width": 30, "height": 50, "flow": 6.5, "minPressure": 0.5,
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

} // namespace

class TestCatalog : public QObject
{
    Q_OBJECT
private slots:
    void loadsValidCatalog();
    void rejectsInvalidCatalog_data();
    void rejectsInvalidCatalog();
    void loadsProducts();
    void acceptsSubdomainOfBrandDomain();
    void rejectsInvalidProducts_data();
    void rejectsInvalidProducts();
    void embeddedCatalogLoadsWithoutErrors();
};

void TestCatalog::loadsValidCatalog()
{
    const CatalogLoad load = loadCatalog(fixture());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    const Catalog &c = load.catalog;

    const PartType *part = c.part(u"x");
    QVERIFY(part);
    QCOMPARE(part->name, u"Ball valve"_s);
    QCOMPARE(part->description, u"Shuts off the line."_s);
    QCOMPARE(part->picture, u"x.svg"_s);
    QCOMPARE(part->size, QSizeF(20, 40));
    QVERIFY(part->directional);
    QCOMPARE(part->ratedPressure, std::nullopt);
    QCOMPARE(part->scale, std::optional(10.0));
    QCOMPARE(part->loss, 2.5);
    QCOMPARE(part->ports.size(), 3);
    const PortSpec *in = part->port(u"in");
    QVERIFY(in);
    QCOMPARE(in->position, QPointF(10, 0));
    QCOMPARE(in->end, (EndSpec{ u"1/2"_s, Gender::Female, true, true }));
    QCOMPARE(part->port(u"out")->end, (EndSpec{ u"3/4"_s, Gender::Male, false, false }));
    QCOMPARE(part->ports.at(2).name, u"side"_s);
    QVERIFY(!part->port(u"nope"));
    QVERIFY(!c.part(u"nope"));

    const FixtureType *fixture = c.fixture(u"y");
    QVERIFY(fixture);
    QCOMPARE(fixture->name, u"Basin"_s);
    QCOMPARE(fixture->picture, u"y.svg"_s);
    QCOMPARE(fixture->size, QSizeF(30, 50));
    QCOMPARE(fixture->flow, 6.5);
    QCOMPARE(fixture->minPressure, 0.5);
    QCOMPARE(fixture->ports.size(), 1);
    QCOMPARE(fixture->ports.first().name, u"cold"_s);
    QVERIFY(!c.fixture(u"nope"));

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
                        R"("picture": "p.svg", "width": 1, "height": 1, "ports": []},)");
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

void TestCatalog::embeddedCatalogLoadsWithoutErrors()
{
    const CatalogLoad load = loadCatalog(embeddedCatalogSources());
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
}

QTEST_APPLESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
