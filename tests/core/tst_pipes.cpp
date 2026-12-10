// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QtTest>

using namespace Qt::StringLiterals;

namespace {

QString fixtureAt(Project &project, const QString &type, double x)
{
    return project.addFixture({ {}, type, x });
}

} // namespace

class TstPipes : public QObject
{
    Q_OBJECT
private slots:
    void fixturesStandOnTheFloor();
    void fixturesKeepOffEachOtherAndSensors();
    void movingAndRemovingFixtures();
    void fixtureNumbersCountLeftToRight();
    void everyFixtureFitsUnderTheBoard();
    void layoutsIncludeTheFixtures();
};

void TstPipes::fixturesStandOnTheFloor()
{
    Project project(embeddedCatalog());
    const QString id = fixtureAt(project, u"kitchen-mixer"_s, 100);
    QCOMPARE(id, u"f1"_s);
    QCOMPARE(project.fixtureRect(id), QRectF(100, 1240 - 120, 110, 120));
    QCOMPARE(project.portPosition(id, u"cold"_s), QPointF(198, 1120));
    QCOMPARE(project.portPosition(id, u"hot"_s), QPointF(112, 1120));
    QCOMPARE(project.fixtures().size(), 1);
    QCOMPARE(project.fixtures()[0].id, id);
    QVERIFY(project.fixture(id));
    QVERIFY(!project.fixture(u"nope"_s));
}

void TstPipes::fixturesKeepOffEachOtherAndSensors()
{
    Project project(embeddedCatalog());
    const QString mixer = fixtureAt(project, u"kitchen-mixer"_s, 100);
    QCOMPARE(project.fixturePlacement(u"washing-machine"_s, 150), Placement::FloorTaken);
    QCOMPARE(project.fixturePlacement(u"washing-machine"_s, 210), Placement::Fits);
    QCOMPARE(project.placement(u"floor-sensor"_s, { .x = 180 }), Placement::FloorTaken);
    QVERIFY(!project.addPart(partFromType(*project.catalog().part(u"floor-sensor"_s)), { .x = 400 })
                     .isEmpty());
    QCOMPARE(project.fixturePlacement(u"toilet-cistern"_s, 380), Placement::FloorTaken);
    QCOMPARE(project.fixturePlacement(u"kitchen-mixer"_s, -301), Placement::OffFloor);
    QCOMPARE(project.fixturePlacement(u"kitchen-mixer"_s, 1351), Placement::OffFloor);
    QCOMPARE(project.fixturePlacement(u"nope"_s, 0), Placement::Invalid);
    QCOMPARE(project.fixturePlacement(u"floor-sensor"_s, 0), Placement::Invalid);
    QCOMPARE(project.fixturePlacement(u"kitchen-mixer"_s, 120, mixer), Placement::Fits);
    QCOMPARE(project.fixturePlacement(u"kitchen-mixer"_s, 120), Placement::FloorTaken);
}

void TstPipes::movingAndRemovingFixtures()
{
    Project project(embeddedCatalog());
    QSignalSpy changed(&project, &Project::changed);
    const QString first = fixtureAt(project, u"kitchen-mixer"_s, 100);
    QCOMPARE(changed.count(), 1);
    const QString second = fixtureAt(project, u"washing-machine"_s, 400);
    QCOMPARE(changed.count(), 2);
    QVERIFY(project.moveFixture(second, 600));
    QCOMPARE(changed.count(), 3);
    QCOMPARE(project.fixtureRect(second).left(), 600.0);
    QVERIFY(!project.moveFixture(second, 150));
    QCOMPARE(project.fixtureRect(second).left(), 600.0);
    QCOMPARE(changed.count(), 3);
    QVERIFY(project.removeFixture(first));
    QCOMPARE(changed.count(), 4);
    QVERIFY(!project.removeFixture(first));
    QVERIFY(project.removeFixture(second));
    QVERIFY(project.fixtures().isEmpty());
    QCOMPARE(fixtureAt(project, u"kitchen-mixer"_s, 100), u"f3"_s);
    QCOMPARE(project.addFixture({ u"f7"_s, u"toilet-cistern"_s, 500 }), u"f7"_s);
    QCOMPARE(fixtureAt(project, u"kitchen-mixer"_s, 800), u"f8"_s);
    QCOMPARE(project.addFixture({ u"f7"_s, u"toilet-cistern"_s, 1000 }), QString());
}

void TstPipes::fixtureNumbersCountLeftToRight()
{
    Project project(embeddedCatalog());
    const QString right = fixtureAt(project, u"washbasin-mixer"_s, 500);
    QCOMPARE(project.fixtureNumber(right), 0);
    const QString left = fixtureAt(project, u"washbasin-mixer"_s, 100);
    QCOMPARE(project.fixtureNumber(left), 1);
    QCOMPARE(project.fixtureNumber(right), 2);
    const QString toilet = fixtureAt(project, u"toilet-cistern"_s, 900);
    QCOMPARE(project.fixtureNumber(toilet), 0);
}

void TstPipes::everyFixtureFitsUnderTheBoard()
{
    for (const FixtureType &fixture : embeddedCatalog().fixtures)
        QVERIFY2(fixture.size.height() <= Board::FloorY - Board::Height - Board::JointGap,
                 qPrintable(fixture.id));
}

void TstPipes::layoutsIncludeTheFixtures()
{
    Project project(embeddedCatalog());
    const QString mixer = fixtureAt(project, u"kitchen-mixer"_s, 100);
    const QRectF rect = project.fixtureRect(mixer);
    const auto added = project.layoutIfAdded(u"ball-valve"_s, { .line = Line::Cold });
    QVERIFY(!added.isEmpty());
    QCOMPARE(added.value(mixer), rect);
    QVERIFY(project.addPart(partFromType(*project.catalog().part(u"ball-valve"_s)),
                            { .line = Line::Cold })
            != QString());
    const QString valve = project.lineParts(Line::Cold)[0].id;
    const auto moved = project.layoutIfMoved(valve, { .line = Line::Hot });
    QVERIFY(!moved.isEmpty());
    QCOMPARE(moved.value(mixer), rect);
}

QTEST_APPLESS_MAIN(TstPipes)
#include "tst_pipes.moc"
