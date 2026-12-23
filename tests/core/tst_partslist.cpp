// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/catalog.h"
#include "core/partslist.h"
#include "tutorialunit.h"

#include <QtTest>

#include <optional>

using namespace Qt::StringLiterals;

namespace {

using Kind = PartsRow::Kind;
using Counts = QMap<QString, int>;

QList<PartsRow> rowsOf(const QList<PartsRow> &rows, Kind kind)
{
    QList<PartsRow> found;
    for (const PartsRow &row : rows) {
        if (row.kind == kind)
            found << row;
    }
    return found;
}

// The quantities by item of the rows of one kind.
Counts countsOf(const Project &project, Kind kind)
{
    Counts counts;
    for (const PartsRow &row : rowsOf(partsList(project, {}), kind))
        counts[row.item] += row.quantity;
    return counts;
}

// The only row of that item; an empty row if there is none or more than one.
PartsRow rowOf(const Project &project, const QString &item)
{
    QList<PartsRow> found;
    for (const PartsRow &row : partsList(project, {})) {
        if (row.item == item)
            found << row;
    }
    return found.size() == 1 ? found.first() : PartsRow{};
}

// Changes the sealing of the first seals of that kind and size that are wound with `from`.
int reseal(Project &project, SealKind kind, const QString &thread, const QString &from,
           const QString &to, int count)
{
    int changed = 0;
    for (const Joint &joint : project.joints()) {
        QStringList sealings;
        const int before = changed;
        for (const Seal &seal : joint.seals) {
            const bool matches = changed < count && seal.kind == kind && seal.thread == thread
                    && seal.sealing == from;
            changed += matches;
            sealings << (matches ? to : seal.sealing);
        }
        if (changed != before && !project.setJointChoice(joint.key, { joint.way, sealings }))
            return 0;
    }
    return changed;
}

// The amounts needed by material.
QMap<QString, double> amountsOf(const Project &project)
{
    QMap<QString, double> amounts;
    for (const PartsRow &row : rowsOf(partsList(project, {}), Kind::Sealing))
        amounts[row.material] += row.amount;
    return amounts;
}

// "article" of the product in each row of that item; "" for a row without one.
QStringList articlesOf(const QList<PartsRow> &rows, const QString &item)
{
    QStringList articles;
    for (const PartsRow &row : rows) {
        if (row.item == item)
            articles << (row.product ? row.product->article : QString());
    }
    return articles;
}

// The only Sealing row of that material; an empty row if there is none.
PartsRow materialRow(const QList<PartsRow> &rows, const QString &material)
{
    for (const PartsRow &row : rows) {
        if (row.material == material)
            return row;
    }
    return {};
}

} // namespace

class TstPartsList : public QObject
{
    Q_OBJECT
private slots:
    void init() { m_project.replace(tutorialUnit()); }

    void csvTextFormat()
    {
        QCOMPARE(csvText({ { u"a"_s, u"b;c"_s },
                           { u"x\"y"_s, u"line\nbreak"_s },
                           {},
                           { u"0,3"_s, QString() },
                           { u"c\rr"_s } }),
                 QByteArray("\xEF\xBB\xBF"
                            "a;\"b;c\"\r\n\"x\"\"y\";\"line\nbreak\"\r\n\r\n0,3;\r\n\"c\rr\"\r\n"));
    }

    void rowsInGroupOrder()
    {
        QList<Kind> groups;
        for (const PartsRow &row : partsList(m_project, {})) {
            if (groups.isEmpty() || groups.last() != row.kind)
                groups << row.kind;
        }
        QCOMPARE(groups,
                 (QList<Kind>{ Kind::Part, Kind::Fitting, Kind::Hookup, Kind::Pipe, Kind::Sealing,
                               Kind::Gasket }));
    }

    void partsInBoardOrder()
    {
        QStringList expected;
        for (const QString &id : m_project.partIds()) {
            const QString type = m_project.part(id)->type;
            if (!expected.contains(type))
                expected << type;
        }
        QStringList items;
        for (const PartsRow &row : rowsOf(partsList(m_project, {}), Kind::Part)) {
            if (items.isEmpty() || items.last() != row.item)
                items << row.item;
        }
        QVERIFY(!expected.isEmpty());
        QCOMPARE(items, expected);
    }

    void identicalPartsShareARow()
    {
        const PartsRow valves = rowOf(m_project, u"ball-valve"_s);
        QCOMPARE(valves.quantity, 2);
        QCOMPARE(valves.designations, (QStringList{ u"BV1"_s, u"BV2"_s }));
        QVERIFY(!valves.line);
        QCOMPARE(rowOf(m_project, u"tee"_s).quantity, 4);
        QCOMPARE(rowOf(m_project, u"gauge-10"_s).quantity, 4);
        QCOMPARE(countsOf(m_project, Kind::Part),
                 (Counts{ { u"arrestor"_s, 2 },
                          { u"ball-valve"_s, 2 },
                          { u"check-valve"_s, 2 },
                          { u"gauge-10"_s, 4 },
                          { u"manifold-3"_s, 3 },
                          { u"manifold-cap"_s, 2 },
                          { u"meter"_s, 2 },
                          { u"motorized-valve"_s, 2 },
                          { u"reducer"_s, 2 },
                          { u"tee"_s, 4 },
                          { u"y-strainer"_s, 2 } }));

        PlacedPart reducer = *m_project.part(partNamed(m_project, u"PRV1"_s));
        reducer.setPoint = 4.5;
        QVERIFY(reducer.setPoint != m_project.part(partNamed(m_project, u"PRV2"_s))->setPoint);
        QVERIFY(m_project.updatePart(reducer));
        QCOMPARE(rowOf(m_project, u"reducer"_s).quantity, 2);
    }

    void manifoldsSplitByLine()
    {
        QList<PartsRow> manifolds;
        for (const PartsRow &row : partsList(m_project, {})) {
            if (row.item == u"manifold-3"_s)
                manifolds << row;
        }
        QCOMPARE(manifolds.size(), 2);
        QVERIFY(manifolds.at(0).line == Line::Cold);
        QCOMPARE(manifolds.at(0).quantity, 2);
        QCOMPARE(manifolds.at(0).designations.size(), 2);
        QVERIFY(manifolds.at(1).line == Line::Hot);
        QCOMPARE(manifolds.at(1).quantity, 1);
        QCOMPARE(manifolds.at(1).designations.size(), 1);
    }

    void jointFittingsCounted()
    {
        QCOMPARE(countsOf(m_project, Kind::Fitting),
                 (Counts{ { u"nipple"_s, 10 },
                          { u"union"_s, 8 },
                          { u"nut-connector"_s, 4 },
                          { u"adapter-3-4m-1-2f"_s, 2 },
                          { u"bushing-1-2m-1-4f"_s, 2 },
                          { u"elbow-3-4"_s, 2 } }));
    }

    void unionWayAddsItsFittings()
    {
        std::optional<Joint> plain;
        for (const Joint &joint : m_project.joints()) {
            if (joint.way == FittingWay::Plain && joint.ways.contains(FittingWay::Union)) {
                plain = joint;
                break;
            }
        }
        QVERIFY(plain);
        const Joint before = plain.value_or(Joint{});
        Counts expected = countsOf(m_project, Kind::Fitting);
        QVERIFY(m_project.setJointChoice(before.key, { FittingWay::Union, {} }));
        for (const LinkedFitting &linked : before.fittings)
            --expected[linked.fitting];
        const std::optional<Joint> joined = m_project.joint(before.key);
        QVERIFY(joined);
        const Joint after = joined.value_or(Joint{});
        for (const LinkedFitting &linked : after.fittings)
            ++expected[linked.fitting];
        expected.removeIf([](const auto &entry) { return entry.value() == 0; });
        QCOMPARE(countsOf(m_project, Kind::Fitting), expected);
        QVERIFY(expected.value(u"union"_s) > 8);
    }

    void hookupsCounted()
    {
        QCOMPARE(countsOf(m_project, Kind::Hookup),
                 (Counts{ { u"ppr-20-female"_s, 9 }, { u"ppr-20-male"_s, 9 } }));
    }

    void pipeMetresSummed()
    {
        QList<PartsRow> pipes = rowsOf(partsList(m_project, {}), Kind::Pipe);
        QCOMPARE(pipes.size(), 1);
        QCOMPARE(pipes.first().item, u"ppr-20"_s);
        QCOMPARE(pipes.first().amount, 38.5);

        Pipe pipe = m_project.pipes().first();
        const double length = pipe.length;
        pipe.system = u"pex-16"_s;
        QVERIFY(m_project.updatePipe(pipe));
        pipes = rowsOf(partsList(m_project, {}), Kind::Pipe);
        QCOMPARE(pipes.size(), 2);
        QCOMPARE(pipes.at(0).item, u"ppr-20"_s);
        QCOMPARE(pipes.at(0).amount, 38.5 - length);
        QCOMPARE(pipes.at(1).item, u"pex-16"_s);
        QCOMPARE(pipes.at(1).amount, length);
    }

    void leakProtectionListed()
    {
        QVERIFY(!m_project.addPart(partOf(u"leak-controller"_s), {}).isEmpty());
        int sensors = 0;
        for (double x = -3000; x < 6000 && sensors < 2; x += 10) {
            const Spot spot{ .x = x };
            if (m_project.placement(u"floor-sensor"_s, spot) == Placement::Fits) {
                QVERIFY(!m_project.addPart(partOf(u"floor-sensor"_s), spot).isEmpty());
                ++sensors;
            }
        }
        QCOMPARE(sensors, 2);
        QCOMPARE(rowOf(m_project, u"leak-controller"_s).designations, QStringList{ u"LC1"_s });
        const PartsRow row = rowOf(m_project, u"floor-sensor"_s);
        QCOMPARE(row.quantity, 2);
        QCOMPARE(row.designations, (QStringList{ u"LS1"_s, u"LS2"_s }));
    }

    void testModeListsWhatIsOnTheBoard()
    {
        swapPart(partNamed(m_project, u"WM1"_s), u"meter-spacer"_s);
        QStringList gauges;
        for (const QString &id : m_project.partIds()) {
            if (m_project.part(id)->type == u"gauge-10"_s)
                gauges << id;
        }
        for (const QString &id : gauges)
            swapPart(id, u"plug-1-4"_s);
        QCOMPARE(rowOf(m_project, u"meter"_s).quantity, 1);
        QCOMPARE(rowOf(m_project, u"meter-spacer"_s).quantity, 1);
        QCOMPARE(rowOf(m_project, u"plug-1-4"_s).quantity, 4);
        QVERIFY(!countsOf(m_project, Kind::Part).contains(u"gauge-10"_s));
    }

    void engineeringValuesDontSplit()
    {
        const QString valve = partNamed(m_project, u"BV1"_s);
        const double rating = m_project.value(valve, EngineeringValue::RatedPressure);
        QVERIFY(m_project.setValue(valve, EngineeringValue::RatedPressure, rating + 5));
        QCOMPARE(rowOf(m_project, u"ball-valve"_s).quantity, 2);
    }

    void emptyProjectHasNoRows()
    {
        const Project empty(embeddedCatalog());
        QVERIFY(partsList(empty, {}).isEmpty());
    }

    // 32 joint seals and 18 hookup threads at ½″, 7 at ¾″ and 4 at ¼″.
    void sealsCounted()
    {
        const QList<PartsRow> rows = rowsOf(partsList(m_project, {}), Kind::Sealing);
        QCOMPARE(rows.size(), 2);
        const double needed = 50 * 1.0 + 7 * 1.5 + 4 * 0.5;
        const QStringList materials{ u"flax"_s, u"paste"_s };
        for (qsizetype i = 0; i < rows.size(); ++i) {
            QCOMPARE(rows.at(i).item, u"flax-paste"_s);
            QCOMPARE(rows.at(i).material, materials.at(i));
            QCOMPARE(rows.at(i).amount, needed);
            QCOMPARE(rows.at(i).quantity, 0);
            QVERIFY(!rows.at(i).product);
        }
    }

    void chosenSealingCounts()
    {
        const QMap<QString, double> before = amountsOf(m_project);
        QCOMPARE(reseal(m_project, SealKind::Thread, u"1/2"_s, u"flax-paste"_s, u"ptfe-tape"_s, 2),
                 2);
        QCOMPARE(amountsOf(m_project),
                 (QMap<QString, double>{ { u"flax"_s, before.value(u"flax"_s) - 2 },
                                         { u"paste"_s, before.value(u"paste"_s) - 2 },
                                         { u"ptfe-tape"_s, 1.6 } }));
    }

    void rowsInSealingOrder()
    {
        for (const QString &sealing : { u"anaerobic-gel"_s, u"ptfe-tape"_s, u"sealing-thread"_s }) {
            QCOMPARE(reseal(m_project, SealKind::Thread, u"1/2"_s, u"flax-paste"_s, sealing, 1), 1);
        }
        QStringList materials;
        for (const PartsRow &row : rowsOf(partsList(m_project, {}), Kind::Sealing))
            materials << row.material;
        QCOMPARE(materials,
                 (QStringList{ u"flax"_s, u"paste"_s, u"sealing-thread"_s, u"ptfe-tape"_s,
                               u"anaerobic-gel"_s }));
    }

    void gasketsPerNutConnector()
    {
        const QList<PartsRow> rows = rowsOf(partsList(m_project, {}), Kind::Gasket);
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().item, u"gasket"_s);
        QCOMPARE(rows.first().thread, u"3/4"_s);
        QCOMPARE(rows.first().quantity, 4);
        QVERIFY(!rows.first().product);
    }

    void flaxOnANutStillListsItsGasket()
    {
        const QMap<QString, double> before = amountsOf(m_project);
        QCOMPARE(reseal(m_project, SealKind::Nut, u"3/4"_s, u"gasket"_s, u"flax-paste"_s, 1), 1);
        QCOMPARE(rowOf(m_project, u"gasket"_s).quantity, 4);
        QCOMPARE(amountsOf(m_project),
                 (QMap<QString, double>{ { u"flax"_s, before.value(u"flax"_s) + 1.5 },
                                         { u"paste"_s, before.value(u"paste"_s) + 1.5 } }));
    }

    void gasketOnAThreadIsNoRow()
    {
        const QMap<QString, double> before = amountsOf(m_project);
        QCOMPARE(reseal(m_project, SealKind::Thread, u"1/2"_s, u"flax-paste"_s, u"gasket"_s, 1), 1);
        const QList<PartsRow> rows = rowsOf(partsList(m_project, {}), Kind::Gasket);
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().thread, u"3/4"_s);
        QCOMPARE(rows.first().quantity, 4);
        QCOMPARE(amountsOf(m_project),
                 (QMap<QString, double>{ { u"flax"_s, before.value(u"flax"_s) - 1 },
                                         { u"paste"_s, before.value(u"paste"_s) - 1 } }));
    }

    void itemsFallIntoGroups()
    {
        const Catalog &catalog = embeddedCatalog();
        for (const QString &item :
             { u"motorized-valve"_s, u"leak-controller"_s, u"floor-sensor"_s }) {
            QCOMPARE(brandGroup(catalog, item), BrandGroup::LeakProtection);
        }
        for (const SealingType &sealing : catalog.sealings)
            QCOMPARE(brandGroup(catalog, sealing.id), BrandGroup::Sealing);
        for (const QString &item : { u"ball-valve"_s, u"nipple"_s, u"ppr-20"_s })
            QCOMPARE(brandGroup(catalog, item), BrandGroup::Plumbing);
    }

    void brandsByGroup()
    {
        const Catalog &catalog = embeddedCatalog();
        QCOMPARE(productBrands(catalog, BrandGroup::Plumbing),
                 (QStringList{ u"Caleffi"_s, u"Giacomini"_s, u"Itap"_s, u"Stout"_s, u"Valtec"_s }));
        QCOMPARE(productBrands(catalog, BrandGroup::LeakProtection),
                 (QStringList{ u"Gidrolock"_s, u"Neptun"_s, u"Аквасторож"_s }));
        QCOMPARE(productBrands(catalog, BrandGroup::Sealing),
                 (QStringList{ u"Loctite"_s, u"Tangit"_s, u"Unipak"_s }));
    }

    void valtecPlumbing()
    {
        const QList<PartsRow> rows = partsList(m_project, { .plumbing = u"Valtec"_s });
        QCOMPARE(articlesOf(rows, u"ball-valve"_s), QStringList{ u"VT.123.N.04"_s });
        for (const QString &item : { u"union"_s, u"nut-connector"_s, u"motorized-valve"_s })
            QCOMPARE(articlesOf(rows, item), QStringList{ QString() });
        QCOMPARE(articlesOf(rows, u"ppr-20"_s), QStringList{ u"VTp.700.FB20.20"_s });
        QCOMPARE(articlesOf(rows, u"ppr-20-female"_s), QStringList{ u"VTp.702.0.02004"_s });
        QCOMPARE(articlesOf(rows, u"manifold-3"_s),
                 (QStringList{ u"VTc.580.N.0503"_s, u"VTc.580.N.0503"_s }));
    }

    void stoutManifoldsByLine()
    {
        const QList<PartsRow> rows = partsList(m_project, { .plumbing = u"Stout"_s });
        // The cold row comes first.
        QCOMPARE(articlesOf(rows, u"manifold-3"_s),
                 (QStringList{ u"SMB-6201-341203"_s, u"SMB-6200-341203"_s }));
        QCOMPARE(articlesOf(rows, u"meter"_s), QStringList{ QString() });
    }

    void gidrolockLeakProtection()
    {
        QVERIFY(!m_project.addPart(partOf(u"leak-controller"_s), {}).isEmpty());
        bool sensor = false;
        for (double x = -3000; x < 6000 && !sensor; x += 10) {
            const Spot spot{ .x = x };
            if (m_project.placement(u"floor-sensor"_s, spot) == Placement::Fits)
                sensor = !m_project.addPart(partOf(u"floor-sensor"_s), spot).isEmpty();
        }
        QVERIFY(sensor);
        const QList<PartsRow> rows = partsList(
                m_project, { .plumbing = u"Valtec"_s, .leakProtection = u"Gidrolock"_s });
        QCOMPARE(articlesOf(rows, u"motorized-valve"_s), QStringList{ u"11011021"_s });
        QCOMPARE(articlesOf(rows, u"leak-controller"_s), QStringList{ u"20500132"_s });
        QCOMPARE(articlesOf(rows, u"floor-sensor"_s), QStringList{ u"40100111"_s });

        const QList<PartsRow> plumbingOnly = partsList(m_project, { .plumbing = u"Valtec"_s });
        QCOMPARE(rows.size(), plumbingOnly.size());
        for (qsizetype i = 0; i < rows.size(); ++i) {
            if (brandGroup(embeddedCatalog(), rows.at(i).item) == BrandGroup::Plumbing) {
                QCOMPARE(articlesOf({ rows.at(i) }, rows.at(i).item),
                         articlesOf({ plumbingOnly.at(i) }, rows.at(i).item));
            }
        }
    }

    void unipakPacks()
    {
        const QList<PartsRow> rows = partsList(m_project, { .sealing = u"Unipak"_s });
        const PartsRow flax = materialRow(rows, u"flax"_s);
        QVERIFY(flax.product);
        QCOMPARE(flax.product.value_or(Product{}).model, u"Unigarn 100 g"_s);
        QCOMPARE(flax.quantity, 1); // 62.5 g
        QCOMPARE(flax.amount, 62.5);
        const PartsRow paste = materialRow(rows, u"paste"_s);
        QVERIFY(paste.product);
        QCOMPARE(paste.product.value_or(Product{}).model, u"Multipak 50 g tube"_s);
        QCOMPARE(paste.quantity, 2);
        QCOMPARE(paste.amount, 62.5);
    }

    void ptfePacksRoundUp()
    {
        QCOMPARE(reseal(m_project, SealKind::Thread, u"1/2"_s, u"flax-paste"_s, u"ptfe-tape"_s, 13),
                 13);
        const PartsRow row
                = materialRow(partsList(m_project, { .sealing = u"Unipak"_s }), u"ptfe-tape"_s);
        QVERIFY(row.product);
        QCOMPARE(row.amount, 10.4); // a roll is 10 m
        QCOMPARE(row.quantity, 2);
    }

    void sealingBrandWithoutThatMaterial()
    {
        const PartsRow row
                = materialRow(partsList(m_project, { .sealing = u"Loctite"_s }), u"paste"_s);
        QVERIFY(!row.product);
        QCOMPARE(row.quantity, 0);
        QCOMPARE(row.amount, 62.5);
    }

    void gasketsNeverBranded()
    {
        for (const QString &brand : productBrands(embeddedCatalog(), BrandGroup::Sealing)) {
            const QList<PartsRow> rows
                    = rowsOf(partsList(m_project, { .sealing = brand }), Kind::Gasket);
            QCOMPARE(rows.size(), 1);
            QVERIFY(!rows.first().product);
            QCOMPARE(rows.first().quantity, 4);
        }
    }

    void neverBorrowsABrand()
    {
        // Stout sells a union, Valtec none.
        QCOMPARE(articlesOf(partsList(m_project, { .plumbing = u"Stout"_s }), u"union"_s),
                 QStringList{ u"SFT-0041-000012"_s });
        QCOMPARE(articlesOf(partsList(m_project, { .plumbing = u"Valtec"_s }), u"union"_s),
                 QStringList{ QString() });
    }

private:
    static PlacedPart partOf(const QString &type)
    {
        return partFromType(*embeddedCatalog().part(type));
    }

    void swapPart(const QString &id, const QString &type)
    {
        const std::optional<Spot> spot = m_project.spot(id);
        QVERIFY(spot);
        QVERIFY(m_project.removePart(id));
        QVERIFY(!m_project.addPart(partOf(type), spot.value_or(Spot{})).isEmpty());
    }

    Project m_project{ embeddedCatalog() };
};

QTEST_APPLESS_MAIN(TstPartsList)
#include "tst_partslist.moc"
