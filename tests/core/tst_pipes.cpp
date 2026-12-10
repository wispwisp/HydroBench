// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QtTest>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

QString fixtureAt(Project &project, const QString &type, double x)
{
    return project.addFixture({ {}, type, x });
}

// Cold and hot manifold-3 sections "cold" and "hot", at index 0 of their lines.
void addManifolds(Project &project)
{
    for (const auto &[id, line] : { std::pair{ u"cold"_s, Line::Cold }, { u"hot"_s, Line::Hot } })
        QVERIFY(!project.addPart({ id, u"manifold-3"_s }, { .line = line, .index = 0 }).isEmpty());
}

Pipe pipeFrom(const QString &section, int outlet, const QString &fixture, const QString &port,
              double length = 8, const QString &system = u"ppr-20"_s)
{
    return { {}, { section, u"outlet-%1"_s.arg(outlet) }, { fixture, port }, system, length };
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
    void pipesJoinAnOutletToAnInlet();
    void pipeChecksRefuseWhatCantBeBuilt();
    void updatingAPipe();
    void removingTakesThePipesAlong();
    void movingKeepsThePipes();
    void outletsInletsAndTheNearestPort();
    void pipeIdsNeverReused();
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

void TstPipes::pipesJoinAnOutletToAnInlet()
{
    Project project(embeddedCatalog());
    addManifolds(project);
    const QString f1 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    const QString id = project.addPipe(pipeFrom(u"cold"_s, 1, f1, u"cold"_s));
    QCOMPARE(id, u"pipe1"_s);
    const Pipe *pipe = project.pipe(id);
    QVERIFY(pipe);
    QCOMPARE(*pipe, (Pipe{ id, { u"cold"_s, u"outlet-1"_s }, { f1, u"cold"_s }, u"ppr-20"_s, 8 }));
    QCOMPARE(project.pipes().size(), 1);
    QCOMPARE(project.pipeOn({ u"cold"_s, u"outlet-1"_s }), pipe);
    QCOMPARE(project.pipeOn({ f1, u"cold"_s }), pipe);
    QVERIFY(!project.pipeOn({ f1, u"hot"_s }));
    QVERIFY(!project.pipe(u"nope"_s));
    QCOMPARE(project.pipeLine(id), Line::Cold);
    QCOMPARE(project.pipeEndFittings(id), (QStringList{ u"ppr-20-female"_s, u"ppr-20-male"_s }));
    const QString hot = project.addPipe(pipeFrom(u"hot"_s, 1, f1, u"hot"_s));
    QCOMPARE(project.pipeLine(hot), Line::Hot);
}

void TstPipes::pipeChecksRefuseWhatCantBeBuilt()
{
    Project project(embeddedCatalog());
    addManifolds(project);
    const QString f1 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    const QString toilet = fixtureAt(project, u"toilet-cistern"_s, 500);
    const QString valve = project.addPart(partFromType(*project.catalog().part(u"ball-valve"_s)),
                                          { .line = Line::Cold });
    QVERIFY(!valve.isEmpty());
    QVERIFY(!project.addPipe(pipeFrom(u"cold"_s, 1, f1, u"cold"_s)).isEmpty());
    QSignalSpy changed(&project, &Project::changed);

    const auto refused = [&](const Pipe &pipe, PipeCheck check) {
        QCOMPARE(project.pipeCheck(pipe), check);
        QCOMPARE(project.addPipe(pipe), QString());
    };
    refused(pipeFrom(u"cold"_s, 1, f1, u"hot"_s), PipeCheck::OutletTaken);
    refused(pipeFrom(u"cold"_s, 2, f1, u"cold"_s), PipeCheck::InletTaken);
    refused(pipeFrom(u"cold"_s, 4, f1, u"hot"_s), PipeCheck::Invalid);
    refused({ {}, { valve, u"out"_s }, { f1, u"hot"_s }, u"ppr-20"_s, 8 }, PipeCheck::Invalid);
    refused({ {}, { f1, u"hot"_s }, { f1, u"cold"_s }, u"ppr-20"_s, 8 }, PipeCheck::Invalid);
    refused(pipeFrom(u"cold"_s, 2, toilet, u"hot"_s), PipeCheck::Invalid);
    refused(pipeFrom(u"cold"_s, 2, f1, u"hot"_s, 8, u"nope"_s), PipeCheck::Invalid);
    refused(pipeFrom(u"cold"_s, 2, f1, u"hot"_s, 0.4), PipeCheck::Invalid);
    refused(pipeFrom(u"cold"_s, 2, f1, u"hot"_s, 50.1), PipeCheck::Invalid);
    refused(pipeFrom(u"cold"_s, 2, f1, u"hot"_s, std::nan("")), PipeCheck::Invalid);
    QCOMPARE(changed.count(), 0);
    QCOMPARE(project.pipes().size(), 1);

    QCOMPARE(project.pipeCheck(pipeFrom(u"cold"_s, 2, f1, u"hot"_s, 0.5)), PipeCheck::Fits);
    QCOMPARE(project.pipeCheck(pipeFrom(u"cold"_s, 2, f1, u"hot"_s, 50)), PipeCheck::Fits);
    QVERIFY(!project.addPipe(pipeFrom(u"cold"_s, 2, f1, u"hot"_s)).isEmpty());
    QCOMPARE(changed.count(), 1);
}

void TstPipes::updatingAPipe()
{
    Project project(embeddedCatalog());
    addManifolds(project);
    const QString f1 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    const QString id = project.addPipe(pipeFrom(u"cold"_s, 1, f1, u"cold"_s));
    QVERIFY(project.pipe(id));
    Pipe update = *project.pipe(id);
    QSignalSpy changed(&project, &Project::changed);

    update.system = u"pex-16"_s;
    update.length = 5;
    QVERIFY(project.updatePipe(update));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(*project.pipe(id), update);
    QCOMPARE(project.pipeEndFittings(id), (QStringList{ u"pex-16-female"_s, u"pex-16-male"_s }));

    QVERIFY(project.updatePipe(update));
    QCOMPARE(changed.count(), 1);

    Pipe bad = update;
    bad.id = u"nope"_s;
    QVERIFY(!project.updatePipe(bad));
    bad = update;
    bad.inlet.port = u"hot"_s;
    QVERIFY(!project.updatePipe(bad));
    bad = update;
    bad.outlet.port = u"outlet-2"_s;
    QVERIFY(!project.updatePipe(bad));
    bad = update;
    bad.system = u"nope"_s;
    QVERIFY(!project.updatePipe(bad));
    bad = update;
    bad.length = 60;
    QVERIFY(!project.updatePipe(bad));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(*project.pipe(id), update);
}

void TstPipes::removingTakesThePipesAlong()
{
    Project project(embeddedCatalog());
    addManifolds(project);
    const QString f1 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    QVERIFY(!project.addPipe(pipeFrom(u"cold"_s, 1, f1, u"cold"_s)).isEmpty());
    QVERIFY(!project.addPipe(pipeFrom(u"hot"_s, 1, f1, u"hot"_s)).isEmpty());
    QSignalSpy changed(&project, &Project::changed);
    QVERIFY(project.removeFixture(f1));
    QCOMPARE(changed.count(), 1);
    QVERIFY(project.pipes().isEmpty());

    const QString f2 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    const QString toCold = project.addPipe(pipeFrom(u"cold"_s, 1, f2, u"cold"_s));
    QVERIFY(!toCold.isEmpty());
    changed.clear();
    QVERIFY(project.removePart(u"cold"_s));
    QCOMPARE(changed.count(), 1);
    QVERIFY(!project.pipe(toCold));
    QVERIFY(project.pipes().isEmpty());

    // A line part leaves every pipe alone.
    QVERIFY(!project.addPipe(pipeFrom(u"hot"_s, 1, f2, u"hot"_s)).isEmpty());
    const QString valve = project.addPart(partFromType(*project.catalog().part(u"ball-valve"_s)),
                                          { .line = Line::Cold });
    QVERIFY(project.removePart(valve));
    QCOMPARE(project.pipes().size(), 1);

    // The last section goes with its cap, and with the pipes on its outlets.
    const QString cap = project.addPart(partFromType(*project.catalog().part(u"manifold-cap"_s)),
                                        { .line = Line::Hot });
    QVERIFY(!cap.isEmpty());
    changed.clear();
    QVERIFY(project.removePart(u"hot"_s));
    QCOMPARE(changed.count(), 1);
    QVERIFY(!project.part(cap));
    QVERIFY(project.pipes().isEmpty());
}

void TstPipes::movingKeepsThePipes()
{
    Project project(embeddedCatalog());
    addManifolds(project);
    const QString f1 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    const QString id = project.addPipe(pipeFrom(u"cold"_s, 1, f1, u"cold"_s));
    QVERIFY(!project.addPipe(pipeFrom(u"hot"_s, 1, f1, u"hot"_s)).isEmpty());
    const QList<Pipe> before = project.pipes();

    QVERIFY(project.moveFixture(f1, 300));
    QCOMPARE(project.pipes(), before);
    QVERIFY(project.addPart({ u"cold2"_s, u"manifold-3"_s }, { .line = Line::Cold, .index = 0 })
            != QString());
    QVERIFY(project.movePart(u"cold"_s, { .line = Line::Cold, .index = 1 }));
    QCOMPARE(project.pipes(), before);
    QVERIFY(project.movePart(u"cold"_s, { .line = Line::Hot, .index = 1 }));
    QCOMPARE(project.pipes(), before);
    QCOMPARE(project.pipeLine(id), Line::Hot);
}

void TstPipes::outletsInletsAndTheNearestPort()
{
    Project project(embeddedCatalog());
    addManifolds(project);
    const QString f1 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    QCOMPARE(project.outlets(),
             (QList<PortRef>{ { u"cold"_s, u"outlet-1"_s },
                              { u"cold"_s, u"outlet-2"_s },
                              { u"cold"_s, u"outlet-3"_s },
                              { u"hot"_s, u"outlet-1"_s },
                              { u"hot"_s, u"outlet-2"_s },
                              { u"hot"_s, u"outlet-3"_s } }));
    QCOMPARE(project.inlets(), (QList<PortRef>{ { f1, u"hot"_s }, { f1, u"cold"_s } }));
    QVERIFY(project.isOutlet({ u"cold"_s, u"outlet-2"_s }));
    QVERIFY(!project.isOutlet({ f1, u"cold"_s }));
    QVERIFY(project.isInlet({ f1, u"cold"_s }));
    QVERIFY(!project.isInlet({ u"cold"_s, u"outlet-2"_s }));

    const QPointF outlet = project.portPosition(u"cold"_s, u"outlet-2"_s);
    QCOMPARE(project.portNear(outlet + QPointF(5, 0), 14),
             std::optional(PortRef{ u"cold"_s, u"outlet-2"_s }));
    QVERIFY(!project.portNear(outlet + QPointF(20, 0), 14));
    const QPointF inlet = project.portPosition(f1, u"hot"_s);
    QCOMPARE(project.portNear(inlet + QPointF(0, -5), 14), std::optional(PortRef{ f1, u"hot"_s }));
}

void TstPipes::pipeIdsNeverReused()
{
    Project project(embeddedCatalog());
    addManifolds(project);
    const QString f1 = fixtureAt(project, u"kitchen-mixer"_s, 100);
    const QString first = project.addPipe(pipeFrom(u"cold"_s, 1, f1, u"cold"_s));
    QCOMPARE(first, u"pipe1"_s);
    QVERIFY(project.removePipe(first));
    QVERIFY(!project.removePipe(first));
    QCOMPARE(project.addPipe(pipeFrom(u"cold"_s, 1, f1, u"cold"_s)), u"pipe2"_s);
    Pipe kept = pipeFrom(u"cold"_s, 2, f1, u"hot"_s);
    kept.id = u"pipe9"_s;
    QCOMPARE(project.addPipe(kept), u"pipe9"_s);
    QCOMPARE(project.addPipe(pipeFrom(u"cold"_s, 3, f1, u"hot"_s)), QString()); // inlet taken
    QCOMPARE(project.addPipe(pipeFrom(u"hot"_s, 1, f1, u"hot"_s)), QString());
    const QString f2 = fixtureAt(project, u"washbasin-mixer"_s, 500);
    QCOMPARE(project.addPipe(pipeFrom(u"hot"_s, 1, f2, u"cold"_s)), u"pipe10"_s);
}

QTEST_APPLESS_MAIN(TstPipes)
#include "tst_pipes.moc"
