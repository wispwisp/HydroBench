// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QtTest>

#include <algorithm>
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

QString addPart(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

// The tutorial's cold line; the hot one has a single section.
void line(Project &project, Line line, int sections)
{
    QString reducer, tee;
    int index = 0;
    for (const QString &type : { u"ball-valve"_s, u"motorized-valve"_s, u"y-strainer"_s, u"meter"_s,
                                 u"check-valve"_s, u"reducer"_s, u"tee"_s }) {
        const QString id = addPart(project, type, { .line = line, .index = index++ });
        if (type == u"reducer"_s)
            reducer = id;
        if (type == u"tee"_s)
            tee = id;
    }
    addPart(project, u"gauge-10"_s, { .host = reducer });
    addPart(project, u"arrestor"_s, { .host = tee });
    for (int i = 0; i < sections; ++i)
        addPart(project, u"manifold-3"_s, { .line = line, .index = i });
    addPart(project, u"manifold-cap"_s, { .line = line });
}

// The tutorial's unit with its fixtures and nine pipes, added in the given direction.
Project &ordinaryUnit(Project &project, bool reversed = false)
{
    line(project, Line::Cold, 2);
    line(project, Line::Hot, 1);
    addPart(project, u"leak-controller"_s, {});
    addPart(project, u"floor-sensor"_s, { .x = 900 });
    const QList<std::pair<QString, double>> fixtures
            = { { u"kitchen-mixer"_s, 20 },    { u"washbasin-mixer"_s, 160 },
                { u"bath-mixer"_s, 300 },      { u"toilet-cistern"_s, 480 },
                { u"washing-machine"_s, 610 }, { u"dishwasher"_s, 750 } };
    QStringList ids;
    for (const auto &[type, x] : fixtures)
        ids << fixtureAt(project, type, x);
    QList<PortRef> cold, hot;
    for (const PortRef &outlet : project.outlets())
        (project.spot(outlet.id)->line == Line::Cold ? cold : hot).append(outlet);
    QList<Pipe> pipes;
    qsizetype nextCold = 0, nextHot = 0;
    for (qsizetype i = 0; i < ids.size(); ++i) {
        const bool mixer = i < 3;
        pipes.append({ {}, cold[nextCold++], { ids[i], u"cold"_s }, u"ppr-20"_s, 8 });
        if (mixer)
            pipes.append({ {}, hot[nextHot++], { ids[i], u"hot"_s }, u"ppr-20"_s, 8 });
    }
    if (reversed)
        std::reverse(pipes.begin(), pipes.end());
    for (const Pipe &pipe : pipes)
        project.addPipe(pipe);
    return project;
}

QList<QRectF> rectsOf(const Project &project)
{
    QList<QRectF> rects;
    for (const QString &id : project.partIds())
        rects.append(project.partRect(id));
    for (const PlacedFixture &f : project.fixtures())
        rects.append(project.fixtureRect(f.id));
    return rects;
}

bool orthogonal(const QList<QPointF> &route)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        if (route[i].x() != route[i - 1].x() && route[i].y() != route[i - 1].y())
            return false;
    }
    return true;
}

// The first and the last segment are the stubs into the route's own ports and are skipped.
bool crossesInside(const QList<QPointF> &route, const QRectF &rect)
{
    const QRectF inside = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    for (qsizetype i = 2; i + 1 < route.size(); ++i) {
        const QRectF segment = QRectF(route[i - 1], route[i]).normalized();
        if (segment.left() < inside.right() && segment.right() > inside.left()
            && segment.top() < inside.bottom() && segment.bottom() > inside.top())
            return true;
    }
    return false;
}

bool overlaps(const QList<QPointF> &a, const QList<QPointF> &b)
{
    for (qsizetype i = 1; i < a.size(); ++i) {
        const QRectF s = QRectF(a[i - 1], a[i]).normalized();
        for (qsizetype j = 1; j < b.size(); ++j) {
            const QRectF t = QRectF(b[j - 1], b[j]).normalized();
            const bool sameRow = s.height() == 0 && t.height() == 0 && s.top() == t.top()
                    && std::min(s.right(), t.right()) > std::max(s.left(), t.left());
            const bool sameColumn = s.width() == 0 && t.width() == 0 && s.left() == t.left()
                    && std::min(s.bottom(), t.bottom()) > std::max(s.top(), t.top());
            if (sameRow || sameColumn)
                return true;
        }
    }
    return false;
}

// Whether the route runs along the vertical lane within half a pitch of x, between y0 and y1, for
// more than two pitches: a stub into a pipe's own port, or a crossing, is shorter.
bool runsAlongColumn(const QList<QPointF> &route, double x, double y0, double y1)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QPointF a = route[i - 1];
        const QPointF b = route[i];
        if (a.x() != b.x() || std::abs(a.x() - x) > 4.5)
            continue;
        const double top = std::max(std::min(a.y(), b.y()), y0);
        const double bottom = std::min(std::max(a.y(), b.y()), y1);
        if (bottom - top > 18)
            return true;
    }
    return false;
}

// Whether the route crosses a port's x within a pitch of it, on the side its pipe leaves from.
bool passesBy(const QList<QPointF> &route, QPointF port, bool downwards)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        const QPointF a = route[i - 1];
        const QPointF b = route[i];
        if (a.y() != b.y() || std::min(a.x(), b.x()) > port.x()
            || std::max(a.x(), b.x()) < port.x())
            continue;
        const double distance = downwards ? a.y() - port.y() : port.y() - a.y();
        if (distance > 0 && distance <= 9)
            return true;
    }
    return false;
}

// A joint's piece (8 mm wide, as the scene draws it) as rects.
QList<QRectF> jointRects(const Joint &joint)
{
    QList<QPointF> points = { joint.from };
    if (joint.kind == JointKind::Drop)
        points.append(QPointF(joint.from.x(), joint.to.y()));
    points.append(joint.to);
    QList<QRectF> rects;
    for (qsizetype i = 1; i < points.size(); ++i)
        if (points[i] != points[i - 1])
            rects.append(QRectF(points[i - 1], points[i]).normalized().adjusted(-4, -4, 4, 4));
    return rects;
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
    void routesEndAtTheirPorts();
    void routesKeepOutOfPartsJointsAndFixtures();
    void routesStayAboveTheFloor();
    void pipesOfAnOrdinaryUnitDoNotShareAStretch();
    void routesDoNotDependOnTheOrderDrawn();
    void routesFollowAMovedFixture();
    void routesKeepClearOfFreePorts();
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

void TstPipes::routesEndAtTheirPorts()
{
    Project project(embeddedCatalog());
    ordinaryUnit(project);
    const auto routes = project.pipeRoutes();
    QCOMPARE(routes.size(), 9);
    for (const Pipe &pipe : project.pipes()) {
        const QList<QPointF> route = routes.value(pipe.id);
        QVERIFY(route.size() >= 3);
        QCOMPARE(route.first(), project.portPosition(pipe.outlet.id, pipe.outlet.port));
        QCOMPARE(route.last(), project.portPosition(pipe.inlet.id, pipe.inlet.port));
        QVERIFY(orthogonal(route));
        QVERIFY(route[1].y() > route.first().y());
        QVERIFY(route[route.size() - 2].y() < route.last().y());
    }
}

void TstPipes::routesKeepOutOfPartsJointsAndFixtures()
{
    Project project(embeddedCatalog());
    ordinaryUnit(project);
    QList<QRectF> obstacles = rectsOf(project);
    for (const Joint &joint : project.joints())
        obstacles.append(jointRects(joint));
    const auto routes = project.pipeRoutes();
    QCOMPARE(routes.size(), 9);
    for (const auto &[id, route] : routes.asKeyValueRange())
        for (const QRectF &rect : obstacles)
            QVERIFY2(!crossesInside(route, rect), qPrintable(id));
}

void TstPipes::routesStayAboveTheFloor()
{
    Project project(embeddedCatalog());
    ordinaryUnit(project);
    const auto routes = project.pipeRoutes();
    QCOMPARE(routes.size(), 9);
    for (const QList<QPointF> &route : routes)
        for (const QPointF &p : route)
            QVERIFY(p.y() <= Board::FloorY);
}

void TstPipes::pipesOfAnOrdinaryUnitDoNotShareAStretch()
{
    Project project(embeddedCatalog());
    ordinaryUnit(project);
    const auto routes = project.pipeRoutes();
    QCOMPARE(routes.size(), 9);
    for (auto a = routes.cbegin(); a != routes.cend(); ++a)
        for (auto b = std::next(a); b != routes.cend(); ++b)
            QVERIFY2(!overlaps(a.value(), b.value()), qPrintable(a.key() + u" "_s + b.key()));
}

void TstPipes::routesDoNotDependOnTheOrderDrawn()
{
    Project forward(embeddedCatalog()), backward(embeddedCatalog());
    ordinaryUnit(forward);
    ordinaryUnit(backward, true);
    const auto a = forward.pipeRoutes(), b = backward.pipeRoutes();
    QCOMPARE(a.size(), 9);
    for (const Pipe &pipe : forward.pipes()) {
        const Pipe *twin = backward.pipeOn(pipe.outlet);
        QVERIFY(twin);
        QCOMPARE(b.value(twin->id), a.value(pipe.id));
    }
}

void TstPipes::routesFollowAMovedFixture()
{
    Project project(embeddedCatalog());
    ordinaryUnit(project);
    const QString toilet = project.fixtures()[3].id;
    QVERIFY(project.moveFixture(toilet, 1000));
    const Pipe *pipe = project.pipeOn({ toilet, u"cold"_s });
    QVERIFY(pipe);
    const QList<QPointF> route = project.pipeRoutes().value(pipe->id);
    QVERIFY(!route.isEmpty());
    QCOMPARE(route.last(), project.portPosition(toilet, u"cold"_s));
}

// The design's scenario under the tutorial's lines: a kitchen mixer whose cold inlet lies right
// under M2's first outlet, and a washing machine. With the mixer's cold inlet piped, most outlets
// are free, two of them beside the outlet that feeds the machine; left free, that inlet has M2's
// first outlet's pipe above it. No pipe passes right by a free port, or runs along its column.
void TstPipes::routesKeepClearOfFreePorts()
{
    for (const bool coldPiped : { true, false }) {
        Project project(embeddedCatalog());
        line(project, Line::Cold, 2);
        line(project, Line::Hot, 1);
        const QString mixer = fixtureAt(project, u"kitchen-mixer"_s, 245);
        const QString machine = fixtureAt(project, u"washing-machine"_s, 645);
        QList<PortRef> cold, hot;
        for (const PortRef &outlet : project.outlets()) {
            const std::optional<Spot> at = project.spot(outlet.id);
            if (!at)
                QFAIL("An outlet has no spot.");
            (at->line == Line::Cold ? cold : hot).append(outlet);
        }
        if (coldPiped)
            QVERIFY(!project.addPipe({ {}, cold[1], { mixer, u"cold"_s }, u"ppr-20"_s, 8 })
                             .isEmpty());
        QVERIFY(!project.addPipe({ {}, hot[1], { mixer, u"hot"_s }, u"ppr-20"_s, 8 }).isEmpty());
        QVERIFY(!project.addPipe({ {}, cold[3], { machine, u"cold"_s }, u"ppr-20"_s, 3 })
                         .isEmpty());
        const auto routes = project.pipeRoutes();
        QCOMPARE(routes.size(), coldPiped ? 3 : 2);
        for (const QList<PortRef> &ports : { project.outlets(), project.inlets() })
            for (const PortRef &port : ports) {
                if (project.pipeOn(port))
                    continue;
                const bool downwards = project.isOutlet(port);
                const QPointF at = project.portPosition(port.id, port.port);
                for (const auto &[id, route] : routes.asKeyValueRange()) {
                    const QString where = id + u" by "_s + port.id + u"/"_s + port.port;
                    QVERIFY2(!passesBy(route, at, downwards), qPrintable(where));
                    QVERIFY2(downwards ? !runsAlongColumn(route, at.x(), at.y(), Board::FloorY)
                                       : !runsAlongColumn(route, at.x(), 0, at.y()),
                             qPrintable(where));
                }
            }
    }
}

QTEST_APPLESS_MAIN(TstPipes)
#include "tst_pipes.moc"
