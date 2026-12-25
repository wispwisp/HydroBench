// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/schematic.h"
#include "tutorialunit.h"

#include <QtTest>

using namespace Qt::StringLiterals;

namespace {

using Kind = SchematicWarning::Kind;
using Warnings = QList<SchematicWarning>;

QString describe(const Project &project, const Warnings &warnings)
{
    static const QStringList kinds{ u"NoStrainer"_s,  u"NoCheckValve"_s,
                                    u"Reversed"_s,    u"NoReducer"_s,
                                    u"NoFeed"_s,      u"Backflow"_s,
                                    u"CrossedFeed"_s, u"DirtReachesReducer"_s };
    const auto name = [&](const QString &id) {
        if (project.part(id))
            return project.designation(id);
        if (const PlacedFixture *fixture = project.fixture(id))
            return fixture->type;
        return id;
    };
    QStringList lines;
    for (const SchematicWarning &warning : warnings) {
        QStringList fixtures;
        for (const QString &id : warning.fixtures)
            fixtures << name(id);
        lines << u"%1 %2 '%3' [%4]"_s.arg(kinds.at(static_cast<int>(warning.kind)),
                                          name(warning.object), warning.port,
                                          fixtures.join(u", "_s));
    }
    return lines.join(u'\n');
}

} // namespace

// Compares as text, so that a failure names the warnings.
#define COMPARE_WARNINGS(project, ...) \
    QCOMPARE(describe(project, schematicWarnings(project)), describe(project, __VA_ARGS__))

class TestSchematic : public QObject
{
    Q_OBJECT
private slots:
    void init() { m_project.replace(tutorialUnit()); }

    void tutorialUnitHasNoWarnings() { COMPARE_WARNINGS(m_project, Warnings{}); }

    void noStrainer()
    {
        const QString meter = named(u"WM1"_s);
        const Warnings expected{ { Kind::NoStrainer, meter } };
        QVERIFY(m_project.removePart(named(u"F1"_s)));
        COMPARE_WARNINGS(m_project, expected);

        m_project.replace(tutorialUnit());
        const int below = indexOf(named(u"WM1"_s));
        QVERIFY(m_project.movePart(named(u"F1"_s), { Line::Cold, below }));
        QVERIFY(indexOf(named(u"F1"_s)) > indexOf(named(u"WM1"_s)));
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::NoStrainer, named(u"WM1"_s) } });

        m_project.replace(tutorialUnit());
        const QString strainer = named(u"F1"_s);
        flip(strainer);
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::Reversed, strainer } });
    }

    void noCheckValve()
    {
        const QString meter = named(u"WM1"_s);
        const SchematicWarning unchecked{ Kind::NoCheckValve, meter };
        const SchematicWarning backflow{ Kind::Backflow, riserId(Line::Cold), {}, mixers() };
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        COMPARE_WARNINGS(m_project, Warnings{ unchecked, backflow });

        m_project.replace(tutorialUnit());
        QVERIFY(m_project.movePart(named(u"CV1"_s), { Line::Cold, indexOf(meter) }));
        QVERIFY(indexOf(named(u"CV1"_s)) < indexOf(meter));
        COMPARE_WARNINGS(m_project, Warnings{ unchecked });

        m_project.replace(tutorialUnit());
        const QString check = named(u"CV1"_s);
        flip(check);
        COMPARE_WARNINGS(m_project, Warnings{ unchecked, { Kind::Reversed, check }, backflow });
    }

    void reversed()
    {
        const QString meter = named(u"WM2"_s);
        const QString reducer = named(u"PRV1"_s);
        flip(meter);
        flip(reducer);
        COMPARE_WARNINGS(m_project,
                         Warnings{ { Kind::Reversed, reducer }, { Kind::Reversed, meter } });
    }

    void noReducer()
    {
        QVERIFY(m_project.removePart(named(u"PRV2"_s)));
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::NoReducer, riserId(Line::Hot) } });

        Project empty(embeddedCatalog());
        COMPARE_WARNINGS(empty, Warnings{});
        add(empty, u"manifold-3"_s, Line::Cold, 0);
        COMPARE_WARNINGS(empty, Warnings{ { Kind::NoReducer, riserId(Line::Cold) } });
    }

    void noFeed()
    {
        const QString toilet = fixtureOf(m_project, u"toilet-cistern"_s);
        unpipe(toilet, u"cold"_s);
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::NoFeed, toilet } });

        m_project.replace(tutorialUnit());
        const QString kitchen = fixtureOf(m_project, u"kitchen-mixer"_s);
        unpipe(kitchen, u"hot"_s);
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::NoFeed, kitchen, u"hot"_s } });
        unpipe(kitchen, u"cold"_s);
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::NoFeed, kitchen } });

        m_project.replace(tutorialUnit());
        double right = 0;
        for (const PlacedFixture &fixture : m_project.fixtures())
            right = std::max(right, m_project.fixtureRect(fixture.id).right());
        const QString added = m_project.addFixture({ {}, u"bath-mixer"_s, right + 10 });
        QVERIFY(!added.isEmpty());
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::NoFeed, added } });
    }

    void backflow()
    {
        const auto unchecked = [&](const QString &meter) {
            return SchematicWarning{ Kind::NoCheckValve, named(meter) };
        };
        const auto back = [&](Line line) {
            return SchematicWarning{ Kind::Backflow, riserId(line), {}, mixers() };
        };
        QVERIFY(m_project.removePart(named(u"CV2"_s)));
        COMPARE_WARNINGS(m_project, Warnings{ unchecked(u"WM2"_s), back(Line::Hot) });

        for (const QString &mixer : mixers())
            unpipe(mixer, u"hot"_s);
        Warnings expected{ unchecked(u"WM2"_s) };
        for (const QString &mixer : mixers())
            expected << SchematicWarning{ Kind::NoFeed, mixer, u"hot"_s };
        COMPARE_WARNINGS(m_project, expected);

        m_project.replace(tutorialUnit());
        const int above = indexOf(named(u"WM2"_s));
        QVERIFY(m_project.movePart(named(u"CV2"_s), { Line::Hot, above }));
        QVERIFY(indexOf(named(u"CV2"_s)) < indexOf(named(u"WM2"_s)));
        COMPARE_WARNINGS(m_project, Warnings{ unchecked(u"WM2"_s) });

        m_project.replace(tutorialUnit());
        const QString second = named(u"CV2"_s);
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        QVERIFY(m_project.removePart(second));
        COMPARE_WARNINGS(m_project,
                         Warnings{ unchecked(u"WM1"_s), back(Line::Cold), unchecked(u"WM2"_s),
                                   back(Line::Hot) });
    }

    void crossedFeed()
    {
        const QString kitchen = fixtureOf(m_project, u"kitchen-mixer"_s);
        unpipe(kitchen, u"hot"_s);
        unpipe(kitchen, u"cold"_s);
        pipe(Line::Cold, 1, { kitchen, u"hot"_s });
        pipe(Line::Hot, 1, { kitchen, u"cold"_s });
        COMPARE_WARNINGS(m_project,
                         Warnings{ { Kind::CrossedFeed, kitchen, u"hot"_s },
                                   { Kind::CrossedFeed, kitchen, u"cold"_s } });

        m_project.replace(tutorialUnit());
        const QString washbasin = fixtureOf(m_project, u"washbasin-mixer"_s);
        const QString toilet = fixtureOf(m_project, u"toilet-cistern"_s);
        unpipe(washbasin, u"hot"_s);
        unpipe(toilet, u"cold"_s);
        pipe(Line::Hot, 2, { toilet, u"cold"_s });
        COMPARE_WARNINGS(m_project,
                         Warnings{ { Kind::NoFeed, washbasin, u"hot"_s },
                                   { Kind::CrossedFeed, toilet, u"cold"_s } });
    }

    void everyMeterChecked()
    {
        const QString second = add(m_project, u"meter"_s, Line::Cold, indexOf(named(u"CV1"_s)) + 1);
        COMPARE_WARNINGS(m_project, Warnings{ { Kind::NoCheckValve, second } });
    }

    void spacerIsNotAMeter()
    {
        Project project(embeddedCatalog());
        add(project, u"meter-spacer"_s, Line::Cold, 0);
        add(project, u"reducer"_s, Line::Cold, 1);
        COMPARE_WARNINGS(project, Warnings{});
    }

    void placeOrder()
    {
        const QString toilet = fixtureOf(m_project, u"toilet-cistern"_s);
        const QString meter = named(u"WM1"_s);
        const QString check = named(u"CV1"_s);
        const QString reducer = named(u"PRV2"_s);
        QVERIFY(m_project.removePart(check));
        QVERIFY(m_project.removePart(reducer));
        unpipe(toilet, u"cold"_s);
        COMPARE_WARNINGS(m_project,
                         Warnings{ { Kind::NoCheckValve, meter },
                                   { Kind::Backflow, riserId(Line::Cold), {}, mixers() },
                                   { Kind::NoReducer, riserId(Line::Hot) },
                                   { Kind::NoFeed, toilet } });
    }

    void oddUnits()
    {
        Project project(embeddedCatalog());
        const QString section = add(project, u"manifold-2"_s, Line::Cold, 0);
        const QString washer = project.addFixture({ {}, u"washing-machine"_s, 0 });
        QVERIFY(!washer.isEmpty());
        const QString system = embeddedCatalog().pipes.first().id;
        QVERIFY(!project.addPipe({ {},
                                   { section, u"outlet-1"_s },
                                   { washer, u"cold"_s },
                                   system,
                                   2 })
                         .isEmpty());
        COMPARE_WARNINGS(project, Warnings{ { Kind::NoReducer, riserId(Line::Cold) } });

        Project bare(embeddedCatalog());
        add(bare, u"ball-valve"_s, Line::Cold, 0);
        add(bare, u"reducer"_s, Line::Cold, 1);
        COMPARE_WARNINGS(bare, Warnings{});
    }

    void pistonReducerWithoutStrainerIsWarned()
    {
        Project dirty(embeddedCatalog());
        fillColdLine(dirty,
                     { u"ball-valve"_s, u"piston-reducer"_s, u"y-strainer"_s, u"meter"_s,
                       u"check-valve"_s });
        const QString prv = dirty.lineParts(Line::Cold).at(1).id;
        COMPARE_WARNINGS(dirty, Warnings{ { Kind::DirtReachesReducer, prv } });

        Project strained(embeddedCatalog());
        fillColdLine(strained,
                     { u"ball-valve"_s, u"y-strainer"_s, u"piston-reducer"_s, u"meter"_s,
                       u"check-valve"_s });
        COMPARE_WARNINGS(strained, Warnings{});

        Project diaphragm(embeddedCatalog());
        fillColdLine(
                diaphragm,
                { u"ball-valve"_s, u"reducer"_s, u"y-strainer"_s, u"meter"_s, u"check-valve"_s });
        COMPARE_WARNINGS(diaphragm, Warnings{});
    }

    void selfCleaningStrainerCountsBeforeTheMeter()
    {
        Project project(embeddedCatalog());
        fillColdLine(project,
                     { u"ball-valve"_s, u"self-cleaning-strainer"_s, u"meter"_s, u"check-valve"_s,
                       u"reducer"_s });
        COMPARE_WARNINGS(project, Warnings{});
    }

private:
    static void fillColdLine(Project &project, const QStringList &types)
    {
        for (const QString &type : types)
            add(project, type, Line::Cold, static_cast<int>(project.lineParts(Line::Cold).size()));
    }

    [[nodiscard]] QString named(const QString &designation) const
    {
        return partNamed(m_project, designation);
    }

    [[nodiscard]] int indexOf(const QString &id) const
    {
        const auto spot = m_project.spot(id);
        return spot ? spot->index : -1;
    }

    // The three mixers, which the tutorial unit has leftmost.
    [[nodiscard]] QStringList mixers() const
    {
        return { fixtureOf(m_project, u"kitchen-mixer"_s),
                 fixtureOf(m_project, u"washbasin-mixer"_s),
                 fixtureOf(m_project, u"bath-mixer"_s) };
    }

    void flip(const QString &id)
    {
        PlacedPart part = *m_project.part(id);
        part.flipped = true;
        QVERIFY(m_project.updatePart(part));
    }

    void unpipe(const QString &fixture, const QString &port)
    {
        const Pipe *found = m_project.pipeOn({ fixture, port });
        QVERIFY(found);
        QVERIFY(m_project.removePipe(found->id));
    }

    // From an outlet of the line's first section, freeing it first.
    void pipe(Line line, int outlet, const PortRef &inlet)
    {
        const PortRef from{ m_project.manifold(line).first().id, u"outlet-%1"_s.arg(outlet) };
        if (const Pipe *taken = m_project.pipeOn(from))
            QVERIFY(m_project.removePipe(taken->id));
        const QString system = embeddedCatalog().pipes.first().id;
        QVERIFY(!m_project.addPipe({ {}, from, inlet, system, 2 }).isEmpty());
    }

    static QString add(Project &project, const QString &type, Line line, int index)
    {
        const QString id
                = project.addPart(partFromType(*project.catalog().part(type)), { line, index });
        [&] { QVERIFY2(!id.isEmpty(), qPrintable(type)); }();
        return id;
    }

    Project m_project{ embeddedCatalog() };
};

QTEST_GUILESS_MAIN(TestSchematic)
#include "tst_schematic.moc"
