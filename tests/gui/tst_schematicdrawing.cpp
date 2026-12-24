// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/language.h"
#include "app/schematictext.h"
#include "app/theme.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/schematic.h"
#include "testsettings.h"
#include "tutorialunit.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestSchematicDrawing : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { useTemporarySettings(); }

    void init()
    {
        clearSettings();
        installLanguage(Language::English);
        Theme::apply(Theme::Mode::Dark);
        m_project.replace(tutorialUnit());
    }

    void warningTexts()
    {
        const QString unchecked = u"WM1: no check valve after the meter"_s;
        const QString backflowTail
                = u"water can flow back into the riser through fixtures 1, 2, 3"_s;
        const QString backflow = u"Cold line: no check valve; "_s + backflowTail;

        QVERIFY(m_project.removePart(named(u"F1"_s)));
        QCOMPARE(texts(), QStringList{ u"WM1: no strainer before the meter"_s });

        m_project.replace(tutorialUnit());
        QVERIFY(m_project.removePart(named(u"CV1"_s)));
        QCOMPARE(texts(), (QStringList{ unchecked, backflow }));

        m_project.replace(tutorialUnit());
        flip(named(u"CV1"_s));
        QCOMPARE(texts(), (QStringList{ unchecked, u"CV1: fitted against the flow"_s, backflow }));

        m_project.replace(tutorialUnit());
        QVERIFY(m_project.removePart(named(u"PRV2"_s)));
        QCOMPARE(texts(), QStringList{ u"Hot line: no pressure reducer"_s });

        m_project.replace(tutorialUnit());
        unpipe(fixture(u"toilet-cistern"_s), u"cold"_s);
        QCOMPARE(texts(), QStringList{ u"Toilet cistern (4): no feed"_s });

        const QString kitchen = fixture(u"kitchen-mixer"_s);
        m_project.replace(tutorialUnit());
        unpipe(kitchen, u"hot"_s);
        QCOMPARE(texts(), QStringList{ u"Kitchen mixer (1): no hot feed"_s });

        m_project.replace(tutorialUnit());
        unpipe(kitchen, u"cold"_s);
        QCOMPARE(texts(), QStringList{ u"Kitchen mixer (1): no cold feed"_s });

        m_project.replace(tutorialUnit());
        unpipe(kitchen, u"hot"_s);
        unpipe(kitchen, u"cold"_s);
        pipe(Line::Cold, 1, { kitchen, u"hot"_s });
        pipe(Line::Hot, 1, { kitchen, u"cold"_s });
        QCOMPARE(texts(),
                 (QStringList{ u"Kitchen mixer (1): hot inlet fed from the cold line"_s,
                               u"Kitchen mixer (1): cold inlet fed from the hot line"_s }));

        m_project.replace(tutorialUnit());
        const QString toilet = fixture(u"toilet-cistern"_s);
        unpipe(fixture(u"washbasin-mixer"_s), u"hot"_s);
        unpipe(toilet, u"cold"_s);
        pipe(Line::Hot, 2, { toilet, u"cold"_s });
        QCOMPARE(texts(),
                 (QStringList{ u"Washbasin mixer (2): no hot feed"_s,
                               u"Toilet cistern (4): fed from the hot line"_s }));
    }

    void namesAndPartNames()
    {
        QCOMPARE(riserName(Line::Cold), u"Cold riser"_s);
        QCOMPARE(riserName(Line::Hot), u"Hot riser"_s);
        QCOMPARE(lineName(Line::Cold), u"Cold line"_s);
        QCOMPARE(lineName(Line::Hot), u"Hot line"_s);

        const QString reducer = named(u"PRV1"_s);
        QCOMPARE(partName(m_project, reducer), u"Pressure reducer, 3.0 bar"_s);
        PlacedPart part = *m_project.part(reducer);
        part.setPoint = 2.5;
        QVERIFY(m_project.updatePart(part));
        QCOMPARE(partName(m_project, reducer), u"Pressure reducer, 2.5 bar"_s);

        QCOMPARE(partName(m_project, named(u"BV1"_s)), u"Ball valve"_s);
        QCOMPARE(partName(m_project, u"no-such-id"_s), QString());
        QCOMPARE(schematicFixtureName(m_project, fixture(u"dishwasher"_s)), u"Dishwasher (6)"_s);
        QCOMPARE(noWarningsText(), u"No warnings"_s);
    }

    void textsInRussianAndKazakh()
    {
        const SchematicWarning unchecked{ SchematicWarning::Kind::NoCheckValve, named(u"WM1"_s) };
        const SchematicWarning unfed{ SchematicWarning::Kind::NoFeed,
                                      fixture(u"toilet-cistern"_s) };
        const QString reducer = named(u"PRV1"_s);

        installLanguage(Language::Russian);
        QCOMPARE(warningText(m_project, unchecked), u"WM1: после счётчика нет обратного клапана"_s);
        QCOMPARE(warningText(m_project, unfed), u"Бачок унитаза (4): нет подводки"_s);
        QCOMPARE(partName(m_project, reducer), u"Редуктор давления, 3,0 бар"_s);
        QCOMPARE(noWarningsText(), u"Замечаний нет"_s);

        installLanguage(Language::Kazakh);
        QCOMPARE(warningText(m_project, unchecked), u"WM1: есептегіштен кейін кері клапан жоқ"_s);
        QCOMPARE(warningText(m_project, unfed), u"Унитаз бакы (4): құбыр жалғанбаған"_s);
        QCOMPARE(partName(m_project, reducer), u"Қысым редукторы, 3,0 бар"_s);
        QCOMPARE(noWarningsText(), u"Ескертулер жоқ"_s);
    }

private:
    [[nodiscard]] QStringList texts() const
    {
        QStringList result;
        for (const SchematicWarning &warning : schematicWarnings(m_project))
            result << warningText(m_project, warning);
        return result;
    }

    [[nodiscard]] QString named(const QString &designation) const
    {
        return partNamed(m_project, designation);
    }

    [[nodiscard]] QString fixture(const QString &type) const { return fixtureOf(m_project, type); }

    void flip(const QString &id)
    {
        PlacedPart part = *m_project.part(id);
        part.flipped = true;
        QVERIFY(m_project.updatePart(part));
    }

    void unpipe(const QString &id, const QString &port)
    {
        const Pipe *found = m_project.pipeOn({ id, port });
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

    Project m_project{ embeddedCatalog() };
};

QTEST_MAIN(TestSchematicDrawing)
#include "tst_schematicdrawing.moc"
