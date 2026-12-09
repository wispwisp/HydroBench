// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QtTest>

#include <array>

using namespace Qt::StringLiterals;

namespace {

QString add(Project &project, const QString &type, Line line, int index)
{
    return project.addPart(partFromType(*project.catalog().part(type)),
                           { .line = line, .index = index });
}

QString addAt(Project &project, const QString &type, const Spot &spot)
{
    return project.addPart(partFromType(*project.catalog().part(type)), spot);
}

QString addManifold(Project &project, const QString &type, Line line, int index)
{
    return addAt(project, type, { .line = line, .index = index });
}

// The tutorial's cold line; returns the reducer's and the tee's ids.
std::pair<QString, QString> tutorialLine(Project &project, Line line = Line::Cold)
{
    QString reducer, tee;
    int i = 0;
    for (const char *type : { "ball-valve", "motorized-valve", "y-strainer", "meter", "check-valve",
                              "reducer", "tee" }) {
        const QString id = add(project, QString::fromLatin1(type), line, i++);
        if (QLatin1StringView(type) == "reducer")
            reducer = id;
        if (QLatin1StringView(type) == "tee")
            tee = id;
    }
    return { reducer, tee };
}

QHash<QString, QRectF> rects(const Project &project)
{
    QHash<QString, QRectF> all;
    for (const QString &id : project.partIds())
        all.insert(id, project.partRect(id));
    return all;
}

struct Unit
{
    QString reducer, gauge, tee, coldM4, hotValve, sensor;
};

// A cold line with a gauge on the reducer and a manifold, and a hot line with a valve and a
// manifold.
Unit buildUnit(Project &project)
{
    Unit unit;
    std::tie(unit.reducer, unit.tee) = tutorialLine(project);
    unit.gauge = addAt(project, u"gauge-6"_s, { .host = unit.reducer });
    unit.coldM4 = addManifold(project, u"manifold-4"_s, Line::Cold, 0);
    addManifold(project, u"manifold-3"_s, Line::Cold, 1);
    addManifold(project, u"manifold-cap"_s, Line::Cold, 2);
    unit.hotValve = add(project, u"ball-valve"_s, Line::Hot, 0);
    addManifold(project, u"manifold-4"_s, Line::Hot, 0);
    addManifold(project, u"manifold-cap"_s, Line::Hot, 1);
    addAt(project, u"leak-controller"_s, {});
    unit.sensor = addAt(project, u"floor-sensor"_s, { .x = 0 });
    return unit;
}

} // namespace

class TstProject : public QObject
{
    Q_OBJECT
private slots:
    void insertsInOrderAndPushesDown();
    void computesLineGeometry();
    void removeClosesTheGap();
    void movesWithinAndAcrossLines();
    void refusesPastTheBottom();
    void refusesBadIndexAndTypes();
    void idsAreNeverReused();
    void emitsChangedOncePerEdit();
    void placesManifoldSections();
    void fitsTheDesignManifolds();
    void closesTheManifoldEnd();
    void hangsSidePartsOnFreePorts();
    void sideHostsNearestFirst();
    void hostCarriesItsSidePart();
    void removingCascades();
    void limitCountsManifoldAndSideParts();
    void oneControllerAtItsPlace();
    void sensorsLieOnTheFloor();
    void acceptsWrongOrders();
    void mountsMustMatchTheSpot();
    void laterSensorsAreAddressedByTheirOwnIndex();
    void emptyIdsMatchNothing();
    void movedHostKeepsItsSidePartInTheBottomCheck();
    void sidePartsStopAtTheBottom();
    void refusedMoveChangesNothing();
    void movesInsideAFullLine();
    void refusesDuplicateIds();
    void flipsOnlyArrowedParts();
    void setPointHasItsRange();
    void designatesInBoardOrder();
    void designationsRenumberAfterEdits();
    void layoutIfAddedMatchesTheAdd();
    void layoutIfMovedMatchesTheMove();
    void layoutIfChangesNothing();
    void layoutIfRefusedIsEmpty();
    void hotManifoldClearsTheController();
    void longHotLineKeepsItsManifoldOneGapBelow();
    void flipKeepsSideGaugeAndEmitsOnce();
    void refusesAFlipThatPushesASidePartOffTheBoard();
};

void TstProject::insertsInOrderAndPushesDown()
{
    Project project(embeddedCatalog());
    for (const auto &[i, type] : { std::pair{ 0, "ball-valve" },
                                   { 1, "y-strainer" },
                                   { 2, "meter" },
                                   { 3, "check-valve" } })
        QVERIFY(!add(project, QString::fromLatin1(type), Line::Cold, i).isEmpty());
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 3);
    QVERIFY(!reducer.isEmpty());

    QStringList types;
    for (const PlacedPart &p : project.lineParts(Line::Cold))
        types << p.type;
    QCOMPARE(types,
             (QStringList{ u"ball-valve"_s, u"y-strainer"_s, u"meter"_s, u"reducer"_s,
                           u"check-valve"_s }));
    const QString check = project.lineParts(Line::Cold).last().id;
    QCOMPARE(project.partRect(check).top(), project.partRect(reducer).bottom() + 30);
}

void TstProject::computesLineGeometry()
{
    Project project(embeddedCatalog());
    for (const auto &[i, type] :
         { std::pair{ 0, "ball-valve" }, { 1, "y-strainer" }, { 2, "meter" } })
        QVERIFY(!add(project, QString::fromLatin1(type), Line::Cold, i).isEmpty());
    QVERIFY(!add(project, u"reducer"_s, Line::Hot, 0).isEmpty());

    const QList<PlacedPart> &cold = project.lineParts(Line::Cold);
    QCOMPARE(project.partRect(cold[0].id), QRectF(130 - 22, 70, 44, 54));
    for (int i = 0; i < cold.size(); ++i) {
        QCOMPARE(project.portPosition(cold[i].id, u"in"_s).x(), 130.0);
        QCOMPARE(project.portPosition(cold[i].id, u"out"_s).x(), 130.0);
        if (i > 0)
            QCOMPARE(project.partRect(cold[i].id).top(),
                     project.partRect(cold[i - 1].id).bottom() + 30);
    }
    const QString hot = project.lineParts(Line::Hot)[0].id;
    QCOMPARE(project.portPosition(hot, u"in"_s).x(), 710.0);
    QCOMPARE(project.portPosition(hot, u"out"_s).x(), 710.0);
    QCOMPARE(project.portPosition(hot, u"in"_s).y(), 70.0);
}

void TstProject::removeClosesTheGap()
{
    Project project(embeddedCatalog());
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QString strainer = add(project, u"y-strainer"_s, Line::Cold, 1);
    const QString meter = add(project, u"meter"_s, Line::Cold, 2);
    QVERIFY(project.removePart(strainer));
    QCOMPARE(project.partRect(meter).top(), project.partRect(valve).bottom() + 30);
    QVERIFY(!project.removePart(strainer));
}

void TstProject::movesWithinAndAcrossLines()
{
    Project project(embeddedCatalog());
    add(project, u"ball-valve"_s, Line::Cold, 0);
    add(project, u"y-strainer"_s, Line::Cold, 1);
    const QString meter = add(project, u"meter"_s, Line::Cold, 2);
    add(project, u"check-valve"_s, Line::Cold, 3);

    QVERIFY(project.movePart(meter, { .line = Line::Cold, .index = 0 }));
    QCOMPARE(project.lineParts(Line::Cold).first().id, meter);

    QVERIFY(project.movePart(meter, { .line = Line::Hot, .index = 0 }));
    QCOMPARE(project.lineParts(Line::Cold).size(), 3);
    for (const PlacedPart &p : project.lineParts(Line::Cold))
        QVERIFY(p.id != meter);
    QCOMPARE(project.lineParts(Line::Hot).first().id, meter);
    QCOMPARE(project.partRect(meter).top(), 70.0);
    QCOMPARE(project.spot(meter), (Spot{ .line = Line::Hot, .index = 0 }));
}

void TstProject::refusesPastTheBottom()
{
    Project project(embeddedCatalog());
    int count = 0;
    while (project.placement(u"meter"_s, { .line = Line::Cold, .index = count })
           == Placement::Fits) {
        QVERIFY(!add(project, u"meter"_s, Line::Cold, count).isEmpty());
        ++count;
    }
    QVERIFY(count > 1);
    QCOMPARE(project.placement(u"meter"_s, { .line = Line::Cold, .index = count }),
             Placement::PastBoardBottom);
    QVERIFY(add(project, u"meter"_s, Line::Cold, count).isEmpty());
    QCOMPARE(project.lineParts(Line::Cold).size(), count);
    QVERIFY(project.partRect(project.lineParts(Line::Cold).last().id).bottom()
            <= Board::BottomLimit);
}

void TstProject::refusesBadIndexAndTypes()
{
    Project project(embeddedCatalog());
    add(project, u"ball-valve"_s, Line::Cold, 0);
    QCOMPARE(project.placement(u"meter"_s, { .line = Line::Cold, .index = -1 }),
             Placement::Invalid);
    QCOMPARE(project.placement(u"meter"_s, { .line = Line::Cold, .index = 2 }), Placement::Invalid);
    QCOMPARE(project.placement(u"meter"_s, { .line = Line::Cold, .index = 1 }), Placement::Fits);
    QCOMPARE(project.placement(u"kitchen-mixer"_s, { .line = Line::Cold }), Placement::Invalid);
    QCOMPARE(project.placement(u"no-such-part"_s, { .line = Line::Cold }), Placement::Invalid);
}

void TstProject::idsAreNeverReused()
{
    Project project(embeddedCatalog());
    QCOMPARE(add(project, u"ball-valve"_s, Line::Cold, 0), u"p1"_s);
    QCOMPARE(add(project, u"ball-valve"_s, Line::Cold, 1), u"p2"_s);
    QCOMPARE(add(project, u"ball-valve"_s, Line::Cold, 2), u"p3"_s);
    QVERIFY(project.removePart(u"p3"_s));
    QCOMPARE(add(project, u"ball-valve"_s, Line::Cold, 2), u"p4"_s);

    PlacedPart again = partFromType(*project.catalog().part(u"meter"_s));
    again.id = u"p3"_s;
    QCOMPARE(project.addPart(again, { .line = Line::Hot }), u"p3"_s);
    QVERIFY(project.part(u"p3"_s));
}

void TstProject::emitsChangedOncePerEdit()
{
    Project project(embeddedCatalog());
    QSignalSpy spy(&project, &Project::changed);
    const QString id = add(project, u"ball-valve"_s, Line::Cold, 0);
    QCOMPARE(spy.count(), 1);
    QVERIFY(project.movePart(id, { .line = Line::Hot }));
    QCOMPARE(spy.count(), 2);
    QVERIFY(project.removePart(id));
    QCOMPARE(spy.count(), 3);

    PlacedPart mixer;
    mixer.type = u"kitchen-mixer"_s;
    QVERIFY(project.addPart(mixer, { .line = Line::Cold }).isEmpty());
    QVERIFY(!project.removePart(id));
    QVERIFY(!project.movePart(id, { .line = Line::Cold }));
    QCOMPARE(spy.count(), 3);
}

void TstProject::placesManifoldSections()
{
    Project project(embeddedCatalog());
    const QString tee = tutorialLine(project).second;
    const QString first = addManifold(project, u"manifold-3"_s, Line::Cold, 0);
    QVERIFY(!first.isEmpty());
    QCOMPARE(project.portPosition(first, u"in"_s),
             QPointF(160, project.partRect(tee).bottom() + 30));
    const QString second = addManifold(project, u"manifold-3"_s, Line::Cold, 1);
    QVERIFY(!second.isEmpty());
    QCOMPARE(project.portPosition(second, u"in"_s).x(),
             project.portPosition(first, u"out"_s).x() + 30);
    QCOMPARE(project.portPosition(second, u"in"_s).y(), project.portPosition(first, u"in"_s).y());
    QCOMPARE(project.manifold(Line::Cold).size(), 2);
    QCOMPARE(project.placement(u"manifold-4"_s, { .line = Line::Cold, .index = 2 }),
             Placement::ManifoldTooWide);
    QVERIFY(addManifold(project, u"manifold-4"_s, Line::Cold, 2).isEmpty());
}

void TstProject::fitsTheDesignManifolds()
{
    Project project(embeddedCatalog());
    QVERIFY(!addManifold(project, u"manifold-4"_s, Line::Cold, 0).isEmpty());
    QVERIFY(!addManifold(project, u"manifold-4"_s, Line::Cold, 1).isEmpty());
    const QString cap = addManifold(project, u"manifold-cap"_s, Line::Cold, 0);
    QVERIFY(!cap.isEmpty());
    QCOMPARE(project.partRect(cap).right(), 576.0);

    QVERIFY(!addManifold(project, u"manifold-4"_s, Line::Hot, 0).isEmpty());
    QVERIFY(!addManifold(project, u"manifold-3"_s, Line::Hot, 1).isEmpty());
    QVERIFY(!addManifold(project, u"manifold-cap"_s, Line::Hot, 0).isEmpty());
    QCOMPARE(project.partRect(project.manifoldEnd(Line::Hot)->id).right(), 1120.0);

    Project tooWide(embeddedCatalog());
    QVERIFY(!addManifold(tooWide, u"manifold-4"_s, Line::Hot, 0).isEmpty());
    QVERIFY(!addManifold(tooWide, u"manifold-4"_s, Line::Hot, 1).isEmpty());
    QCOMPARE(tooWide.placement(u"manifold-cap"_s, { .line = Line::Hot }),
             Placement::ManifoldTooWide);

    // A section may not push an existing cap past the limit either.
    Project capped(embeddedCatalog());
    addManifold(capped, u"manifold-4"_s, Line::Hot, 0);
    addManifold(capped, u"manifold-cap"_s, Line::Hot, 0);
    QCOMPARE(capped.placement(u"manifold-4"_s, { .line = Line::Hot, .index = 1 }),
             Placement::ManifoldTooWide);
    QCOMPARE(capped.placement(u"manifold-3"_s, { .line = Line::Hot, .index = 1 }), Placement::Fits);
}

void TstProject::closesTheManifoldEnd()
{
    Project project(embeddedCatalog());
    QCOMPARE(project.placement(u"manifold-cap"_s, { .line = Line::Cold }), Placement::NoManifold);
    QVERIFY(addManifold(project, u"manifold-cap"_s, Line::Cold, 0).isEmpty());
    const QString section = addManifold(project, u"manifold-2"_s, Line::Cold, 0);
    const QString cap = addManifold(project, u"manifold-cap"_s, Line::Cold, 0);
    QVERIFY(!cap.isEmpty());
    QCOMPARE(project.manifoldEnd(Line::Cold)->id, cap);
    QCOMPARE(project.portPosition(cap, u"in"_s),
             project.portPosition(section, u"out"_s) + QPointF(30, 0));
    QCOMPARE(project.placement(u"manifold-cap"_s, { .line = Line::Cold }), Placement::EndClosed);
    QCOMPARE(project.placement(u"air-vent"_s, { .line = Line::Cold }), Placement::EndClosed);
    QVERIFY(project.removePart(cap));
    const QString vent = addManifold(project, u"air-vent"_s, Line::Cold, 0);
    QVERIFY(!vent.isEmpty());
    QCOMPARE(project.portPosition(vent, u"in"_s).y(), project.portPosition(section, u"in"_s).y());
}

void TstProject::hangsSidePartsOnFreePorts()
{
    Project project(embeddedCatalog());
    const auto [reducer, tee] = tutorialLine(project);
    const QString gauge = addAt(project, u"gauge-10"_s, { .host = reducer });
    QVERIFY(!gauge.isEmpty());
    QCOMPARE(project.portPosition(gauge, u"in"_s),
             project.portPosition(reducer, u"side"_s) + QPointF(30, 0));
    QCOMPARE(project.sidePart(reducer)->id, gauge);
    QCOMPARE(project.placement(u"gauge-6"_s, { .host = reducer }), Placement::PortTaken);
    QCOMPARE(project.placement(u"gauge-6"_s, { .host = project.lineParts(Line::Cold)[0].id }),
             Placement::NoSidePort);
    QCOMPARE(project.placement(u"gauge-6"_s, { .host = u"nobody"_s }), Placement::NoSidePort);
    QCOMPARE(project.placement(u"gauge-6"_s, { .host = gauge }), Placement::NoSidePort);
    QVERIFY(!addAt(project, u"arrestor"_s, { .host = tee }).isEmpty());

    const QPointF port = project.portPosition(reducer, u"side"_s);
    QCOMPARE(project.sideHostsNear(port + QPointF(10, 10), gauge), QStringList{ reducer });
    QCOMPARE(project.sideHostsNear(port), QStringList());
    QCOMPARE(project.sideHostsNear(port + QPointF(500, 0), gauge), QStringList());
    QVERIFY(project.removePart(gauge));
    QCOMPARE(project.sideHostsNear(port), QStringList{ reducer });
    const QStringList both = project.sideHostsNear(port + QPointF(0, 20));
    QVERIFY(both.contains(reducer));
}

void TstProject::sideHostsNearestFirst()
{
    Project project(embeddedCatalog());
    const auto [reducer, tee] = tutorialLine(project);
    const QPointF reducerPort = project.portPosition(reducer, u"side"_s);
    const QPointF teePort = project.portPosition(tee, u"side"_s);
    QVERIFY(QLineF(reducerPort, teePort).length() < Board::SideHostReach);

    // A third of the way from one free port to the other, both are in reach.
    const QPointF nearReducer = reducerPort + (teePort - reducerPort) / 3;
    const QPointF nearTee = teePort + (reducerPort - teePort) / 3;
    QCOMPARE(project.sideHostsNear(nearReducer).size(), 2);
    QCOMPARE(project.sideHostsNear(nearReducer).first(), reducer);
    QCOMPARE(project.sideHostsNear(nearTee).size(), 2);
    QCOMPARE(project.sideHostsNear(nearTee).first(), tee);
}

void TstProject::hostCarriesItsSidePart()
{
    Project project(embeddedCatalog());
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
    const QString gauge = addAt(project, u"gauge-10"_s, { .host = reducer });
    const QRectF before = project.partRect(gauge);
    QVERIFY(project.movePart(reducer, { .line = Line::Hot }));
    QCOMPARE(project.partRect(gauge), before.translated(Board::HotAxis - Board::ColdAxis, 0));
    QCOMPARE(project.sidePart(reducer)->id, gauge);
    QVERIFY(project.movePart(gauge, { .host = reducer }));
}

void TstProject::removingCascades()
{
    Project project(embeddedCatalog());
    const QString tee = add(project, u"tee"_s, Line::Cold, 0);
    const QString arrestor = addAt(project, u"arrestor"_s, { .host = tee });
    QVERIFY(project.removePart(tee));
    QVERIFY(!project.part(arrestor));
    QVERIFY(!project.sidePart(tee));

    const QString only = addManifold(project, u"manifold-2"_s, Line::Cold, 0);
    addManifold(project, u"manifold-cap"_s, Line::Cold, 0);
    QVERIFY(project.removePart(only));
    QVERIFY(!project.manifoldEnd(Line::Cold));

    const QString a = addManifold(project, u"manifold-2"_s, Line::Cold, 0);
    const QString b = addManifold(project, u"manifold-2"_s, Line::Cold, 1);
    const QString cap = addManifold(project, u"manifold-cap"_s, Line::Cold, 0);
    QVERIFY(project.removePart(b));
    QCOMPARE(project.manifoldEnd(Line::Cold)->id, cap);
    QCOMPARE(project.portPosition(cap, u"in"_s).x(), project.portPosition(a, u"out"_s).x() + 30);

    QVERIFY(project.movePart(a, { .line = Line::Hot }));
    QVERIFY(!project.manifoldEnd(Line::Cold));
    QVERIFY(!project.part(cap));
}

void TstProject::limitCountsManifoldAndSideParts()
{
    Project project(embeddedCatalog());
    addManifold(project, u"manifold-2"_s, Line::Cold, 0);
    int count = 0;
    while (project.placement(u"meter"_s, { .line = Line::Cold, .index = count }) == Placement::Fits)
        QVERIFY(!add(project, u"meter"_s, Line::Cold, count++).isEmpty());
    QVERIFY(count > 1);
    QCOMPARE(project.placement(u"meter"_s, { .line = Line::Cold, .index = count }),
             Placement::PastBoardBottom);
    const QString manifold = project.manifold(Line::Cold)[0].id;
    QVERIFY(project.partRect(manifold).bottom() <= Board::BottomLimit);
    // Without the manifold, one more meter would fit.
    QVERIFY(project.removePart(manifold));
    QCOMPARE(project.placement(u"meter"_s, { .line = Line::Cold, .index = count }),
             Placement::Fits);

    // A side part sticking out below its host counts too: the gauge hangs 10 below its tee.
    Project sides(embeddedCatalog());
    const QString tee = add(sides, u"tee"_s, Line::Cold, 0);
    const QString gauge = addAt(sides, u"gauge-10"_s, { .host = tee });
    for (int i = 0; i < 9; ++i)
        QVERIFY(!add(sides, u"tee"_s, Line::Cold, 0).isEmpty());
    for (int i = 0; i < 3; ++i)
        QVERIFY(!add(sides, u"check-valve"_s, Line::Cold, 0).isEmpty());
    // The line would end exactly on the limit, the gauge 10 below it.
    QCOMPARE(sides.placement(u"check-valve"_s, { .line = Line::Cold }), Placement::PastBoardBottom);
    QVERIFY(sides.removePart(gauge));
    QCOMPARE(sides.placement(u"check-valve"_s, { .line = Line::Cold }), Placement::Fits);
}

void TstProject::oneControllerAtItsPlace()
{
    Project project(embeddedCatalog());
    QVERIFY(!project.controller());
    const QString id = addAt(project, u"leak-controller"_s, {});
    QVERIFY(!id.isEmpty());
    QCOMPARE(project.controller()->id, id);
    QCOMPARE(project.partRect(id), QRectF(920, 70, 100, 76));
    QCOMPARE(project.placement(u"leak-controller"_s, {}), Placement::SecondController);
    QVERIFY(addAt(project, u"leak-controller"_s, {}).isEmpty());
    QCOMPARE(project.placement(u"leak-controller"_s, {}, id), Placement::Fits);
    QVERIFY(project.removePart(id));
    QVERIFY(!project.controller());
}

void TstProject::sensorsLieOnTheFloor()
{
    Project project(embeddedCatalog());
    const QString first = addAt(project, u"floor-sensor"_s, { .x = 0 });
    QVERIFY(!first.isEmpty());
    QCOMPARE(project.partRect(first), QRectF(0, 1160 - 36, 70, 36));
    QCOMPARE(project.placement(u"floor-sensor"_s, { .x = 40 }), Placement::OnSensor);
    QCOMPARE(project.placement(u"floor-sensor"_s, { .x = -40 }), Placement::OnSensor);
    const QString second = addAt(project, u"floor-sensor"_s, { .x = 70 });
    QVERIFY(!second.isEmpty());
    QCOMPARE(project.placement(u"floor-sensor"_s, { .x = -301 }), Placement::OffFloor);
    QCOMPARE(project.placement(u"floor-sensor"_s, { .x = 1460 - 69 }), Placement::OffFloor);
    QCOMPARE(project.placement(u"floor-sensor"_s, { .x = 1460 - 70 }), Placement::Fits);
    QCOMPARE(project.sensors().size(), 2);
    QCOMPARE(project.sensors()[0].id, first);

    QVERIFY(!project.movePart(first, { .x = 50 }));
    QVERIFY(project.movePart(first, { .x = 300 }));
    QCOMPARE(project.partRect(first).left(), 300.0);
    QCOMPARE(project.sensors()[0].id, first);
    QCOMPARE(project.spot(first), (Spot{ .x = 300 }));
    QVERIFY(project.movePart(first, { .x = 290 })); // overlaps only itself
}

void TstProject::acceptsWrongOrders()
{
    Project project(embeddedCatalog());
    QVERIFY(!addManifold(project, u"manifold-3"_s, Line::Cold, 0).isEmpty());
    QVERIFY(!add(project, u"meter"_s, Line::Hot, 0).isEmpty());
    QVERIFY(!add(project, u"meter"_s, Line::Hot, 1).isEmpty());
    const QString check = add(project, u"check-valve"_s, Line::Hot, 2);
    QVERIFY(!check.isEmpty());
    PlacedPart flipped = partFromType(*project.catalog().part(u"check-valve"_s));
    flipped.flipped = true;
    QVERIFY(!project.addPart(flipped, { .line = Line::Hot, .index = 3 }).isEmpty());
}

void TstProject::mountsMustMatchTheSpot()
{
    Project project(embeddedCatalog());
    const Spot odd{ .line = Line::Cold, .index = 0, .host = u"p1"_s, .x = 500 };
    const QString section = addAt(project, u"manifold-3"_s, odd);
    QCOMPARE(project.manifold(Line::Cold).size(), 1);
    QCOMPARE(project.spot(section), (Spot{ .line = Line::Cold, .index = 0 }));
    const QString valve = addAt(project, u"ball-valve"_s, odd);
    QCOMPARE(project.lineParts(Line::Cold).first().id, valve);
    QCOMPARE(project.manifold(Line::Cold).size(), 1);
}

void TstProject::refusedMoveChangesNothing()
{
    Project project(embeddedCatalog());
    int count = 0;
    while (project.placement(u"meter"_s, { .line = Line::Hot, .index = count }) == Placement::Fits)
        add(project, u"meter"_s, Line::Hot, count++);
    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 0);
    const QList<PlacedPart> hot = project.lineParts(Line::Hot);
    QVERIFY(!project.movePart(valve, { .line = Line::Hot }));
    QVERIFY(!project.movePart(valve, { .line = Line::Cold, .index = 5 }));
    QCOMPARE(project.lineParts(Line::Hot), hot);
    QCOMPARE(project.lineParts(Line::Cold).size(), 1);
    QCOMPARE(project.spot(valve), (Spot{ .line = Line::Cold, .index = 0 }));
}

void TstProject::movesInsideAFullLine()
{
    Project project(embeddedCatalog());
    int count = 0;
    while (project.placement(u"meter"_s, { .line = Line::Cold, .index = count }) == Placement::Fits)
        add(project, u"meter"_s, Line::Cold, count++);
    const QString last = project.lineParts(Line::Cold).last().id;
    QVERIFY(project.movePart(last, { .line = Line::Cold, .index = 0 }));
    QCOMPARE(project.lineParts(Line::Cold).first().id, last);
    QCOMPARE(project.lineParts(Line::Cold).size(), count);
}

void TstProject::refusesDuplicateIds()
{
    Project project(embeddedCatalog());
    const QString id = add(project, u"ball-valve"_s, Line::Cold, 0);
    PlacedPart again = partFromType(*project.catalog().part(u"meter"_s));
    again.id = id;
    QVERIFY(project.addPart(again, { .line = Line::Hot }).isEmpty());
    QCOMPARE(project.lineParts(Line::Hot).size(), 0);
}

namespace {

// A line of nine tees and four check valves; one more tee would end exactly on the limit.
void fillNearTheBottom(Project &project, Line line)
{
    for (int i = 0; i < 9; ++i)
        QVERIFY(!add(project, u"tee"_s, line, 0).isEmpty());
    for (int i = 0; i < 4; ++i)
        QVERIFY(!add(project, u"check-valve"_s, line, 0).isEmpty());
}

} // namespace

void TstProject::laterSensorsAreAddressedByTheirOwnIndex()
{
    Project project(embeddedCatalog());
    const QString a = addAt(project, u"floor-sensor"_s, { .x = 0 });
    const QString b = addAt(project, u"floor-sensor"_s, { .x = 100 });
    const QString c = addAt(project, u"floor-sensor"_s, { .x = 200 });
    QVERIFY(project.movePart(b, { .x = 400 }));
    QCOMPARE(project.partRect(a).left(), 0.0);
    QCOMPARE(project.partRect(b).left(), 400.0);
    QCOMPARE(project.partRect(c).left(), 200.0);
    QVERIFY(project.removePart(b));
    QCOMPARE(project.sensors().size(), 2);
    QCOMPARE(project.sensors()[0].id, a);
    QCOMPARE(project.sensors()[1].id, c);
    QCOMPARE(project.partRect(a).left(), 0.0);
    QCOMPARE(project.partRect(c).left(), 200.0);
}

void TstProject::emptyIdsMatchNothing()
{
    Project project(embeddedCatalog());
    QVERIFY(project.part(u""_s) == nullptr);
    QVERIFY(!project.spot(u""_s));
    QVERIFY(!project.removePart(u""_s));
    QVERIFY(project.portPosition(u""_s, u"in"_s).isNull());
    QCOMPARE(project.placement(u"gauge-10"_s, {}), Placement::NoSidePort);
    QVERIFY(addAt(project, u"gauge-10"_s, {}).isEmpty());
}

void TstProject::movedHostKeepsItsSidePartInTheBottomCheck()
{
    Project project(embeddedCatalog());
    const QString tee = add(project, u"tee"_s, Line::Cold, 0);
    QVERIFY(!addAt(project, u"gauge-10"_s, { .host = tee }).isEmpty());
    fillNearTheBottom(project, Line::Hot);
    const Spot last{ .line = Line::Hot, .index = 13 };
    QCOMPARE(project.placement(u"tee"_s, last), Placement::Fits);
    QCOMPARE(project.placement(u"tee"_s, last, tee), Placement::PastBoardBottom);
    QVERIFY(!project.movePart(tee, last));
    QCOMPARE(project.spot(tee), (Spot{ .line = Line::Cold, .index = 0 }));
}

void TstProject::sidePartsStopAtTheBottom()
{
    Project project(embeddedCatalog());
    fillNearTheBottom(project, Line::Cold);
    const QString tee = add(project, u"tee"_s, Line::Cold, 13);
    QVERIFY(!tee.isEmpty());
    QCOMPARE(project.placement(u"gauge-10"_s, { .host = tee }), Placement::PastBoardBottom);
    QVERIFY(addAt(project, u"gauge-10"_s, { .host = tee }).isEmpty());
    QVERIFY(!addAt(project, u"gauge-10"_s, { .host = project.lineParts(Line::Cold)[4].id })
                     .isEmpty());
}

void TstProject::flipsOnlyArrowedParts()
{
    Project project(embeddedCatalog());
    const QString meter = add(project, u"meter"_s, Line::Cold, 0);
    const QRectF rect = project.partRect(meter);
    const QPointF in = project.portPosition(meter, u"in"_s);
    const QPointF out = project.portPosition(meter, u"out"_s);
    QCOMPARE(in.y(), rect.top());
    QCOMPARE(out.y(), rect.bottom());
    PlacedPart update = *project.part(meter);
    update.flipped = true;
    QVERIFY(project.updatePart(update));
    QVERIFY(project.part(meter)->flipped);
    QCOMPARE(project.partRect(meter), rect);
    QCOMPARE(project.portPosition(meter, u"in"_s).y(), rect.bottom());
    QCOMPARE(project.portPosition(meter, u"out"_s).y(), rect.top());

    const QString reducer = add(project, u"reducer"_s, Line::Cold, 1);
    const QRectF reducerRect = project.partRect(reducer);
    const QPointF side = project.portPosition(reducer, u"side"_s);
    update = *project.part(reducer);
    update.flipped = true;
    QVERIFY(project.updatePart(update));
    QCOMPARE(project.partRect(reducer), reducerRect);
    const QPointF flippedSide = project.portPosition(reducer, u"side"_s);
    QCOMPARE(flippedSide.x(), side.x());
    QCOMPARE(flippedSide.y(), reducerRect.top() + reducerRect.bottom() - side.y());

    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 2);
    update = *project.part(valve);
    update.flipped = true;
    QVERIFY(!project.updatePart(update));
    QVERIFY(!project.part(valve)->flipped);
}

void TstProject::setPointHasItsRange()
{
    Project project(embeddedCatalog());
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
    QCOMPARE(project.part(reducer)->setPoint, 3.0);
    PlacedPart update = *project.part(reducer);
    for (const double ok : { 1.5, 6.0 }) {
        update.setPoint = ok;
        QVERIFY(project.updatePart(update));
        QCOMPARE(project.part(reducer)->setPoint, ok);
    }
    for (const double bad : { 1.4, 6.1, std::nan("") }) {
        update.setPoint = bad;
        QVERIFY(!project.updatePart(update));
    }
    QCOMPARE(project.part(reducer)->setPoint, 6.0);

    const QString valve = add(project, u"ball-valve"_s, Line::Cold, 1);
    PlacedPart valveUpdate = *project.part(valve);
    valveUpdate.setPoint = 3.0;
    QVERIFY(!project.updatePart(valveUpdate));

    QSignalSpy spy(&project, &Project::changed);
    update.setPoint = 6.0;
    QVERIFY(project.updatePart(update));
    QCOMPARE(spy.count(), 0);
    update.setPoint = 4.0;
    QVERIFY(project.updatePart(update));
    QCOMPARE(spy.count(), 1);
    update.id = u"nobody"_s;
    QVERIFY(!project.updatePart(update));
}

namespace {

// The board of the designation tests; returns the ids in board order.
QStringList designationBoard(Project &project)
{
    QStringList ids;
    const auto put = [&](const QString &type, const Spot &spot) {
        const QString id = addAt(project, type, spot);
        ids << id;
        return id;
    };
    put(u"ball-valve"_s, { .index = 0 });
    put(u"y-strainer"_s, { .index = 1 });
    put(u"meter"_s, { .index = 2 });
    put(u"check-valve"_s, { .index = 3 });
    const QString reducer = put(u"reducer"_s, { .index = 4 });
    put(u"gauge-10"_s, { .host = reducer });
    const QString tee = put(u"tee"_s, { .index = 5 });
    put(u"arrestor"_s, { .host = tee });
    put(u"manifold-2"_s, { .index = 0 });
    put(u"manifold-2"_s, { .index = 1 });
    put(u"manifold-cap"_s, {});
    put(u"ball-valve"_s, { .line = Line::Hot, .index = 0 });
    const QString hotReducer = put(u"reducer"_s, { .line = Line::Hot, .index = 1 });
    put(u"gauge-6"_s, { .host = hotReducer });
    put(u"manifold-3"_s, { .line = Line::Hot, .index = 0 });
    put(u"manifold-cap"_s, { .line = Line::Hot });
    put(u"leak-controller"_s, {});
    // Placed right to left on purpose: designations follow x, not the order placed.
    const QString right = addAt(project, u"floor-sensor"_s, { .x = 500 });
    const QString left = addAt(project, u"floor-sensor"_s, { .x = 0 });
    ids << left << right;
    return ids;
}

} // namespace

void TstProject::designatesInBoardOrder()
{
    Project project(embeddedCatalog());
    const QStringList ids = designationBoard(project);
    for (const QString &id : ids)
        QVERIFY(!id.isEmpty());
    QCOMPARE(project.partIds(), ids);
    const QStringList expected{ u"BV1"_s, u"F1"_s,  u"WM1"_s,  u"CV1"_s, u"PRV1"_s,
                                u"PG1"_s, u"T1"_s,  u"WA1"_s,  u"M1"_s,  u"M2"_s,
                                u"C1"_s,  u"BV2"_s, u"PRV2"_s, u"PG2"_s, u"M3"_s,
                                u"C2"_s,  u"LC1"_s, u"LS1"_s,  u"LS2"_s };
    QStringList actual;
    for (const QString &id : ids)
        actual << project.designation(id);
    QCOMPARE(actual, expected);
    QCOMPARE(project.designation(u"nobody"_s), QString());
    QCOMPARE(project.designation({}), QString());
}

void TstProject::hotManifoldClearsTheController()
{
    Project project(embeddedCatalog());
    const QRectF controller = project.rectIfPlaced(u"leak-controller"_s, {});
    QCOMPARE(controller, QRectF(920, 70, 100, 76));
    const QString m4 = addManifold(project, u"manifold-4"_s, Line::Hot, 0);
    const QString m2 = addManifold(project, u"manifold-2"_s, Line::Hot, 1);
    QVERIFY(!m4.isEmpty() && !m2.isEmpty());
    const QPointF port = project.portPosition(m4, u"in"_s);
    QCOMPARE(port.y(), 238.0);
    const QString vent = addAt(project, u"air-vent"_s, { .line = Line::Hot });
    QVERIFY(!vent.isEmpty());
    // The tallest end picture sits one gap below the controller's place; the sections stay.
    QCOMPARE(project.partRect(vent).top(), controller.bottom() + Board::JointGap);
    QCOMPARE(project.portPosition(m4, u"in"_s), port);
    for (const QString &id : { m4, m2, vent })
        QVERIFY(!project.partRect(id).intersects(controller));
    // A short line and a placed controller change nothing.
    QVERIFY(!add(project, u"ball-valve"_s, Line::Hot, 0).isEmpty());
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    QCOMPARE(project.portPosition(m4, u"in"_s), port);
    // The cold manifold still hangs one gap below its empty line.
    const QString cold = addManifold(project, u"manifold-4"_s, Line::Cold, 0);
    QCOMPARE(project.portPosition(cold, u"in"_s).y(), Board::RiserBottom + Board::JointGap);
}

void TstProject::longHotLineKeepsItsManifoldOneGapBelow()
{
    Project project(embeddedCatalog());
    tutorialLine(project, Line::Hot);
    const QString manifold = addManifold(project, u"manifold-3"_s, Line::Hot, 0);
    QVERIFY(!manifold.isEmpty());
    const QString last = project.lineParts(Line::Hot).last().id;
    QCOMPARE(project.portPosition(manifold, u"in"_s).y(),
             project.partRect(last).bottom() + Board::JointGap);
}

void TstProject::designationsRenumberAfterEdits()
{
    Project project(embeddedCatalog());
    const QStringList ids = designationBoard(project);
    const QString &hotValve = ids[11];
    QCOMPARE(project.designation(hotValve), u"BV2"_s);
    QVERIFY(project.removePart(ids[0]));
    QCOMPARE(project.designation(hotValve), u"BV1"_s);

    const QString &left = ids[17], &right = ids[18];
    QCOMPARE(project.designation(left), u"LS1"_s);
    QVERIFY(project.movePart(left, { .x = 800 }));
    QCOMPARE(project.designation(left), u"LS2"_s);
    QCOMPARE(project.designation(right), u"LS1"_s);
}

void TstProject::flipKeepsSideGaugeAndEmitsOnce()
{
    Project project(embeddedCatalog());
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
    const QString gauge = addAt(project, u"gauge-10"_s, { .host = reducer });
    const QRectF gaugeRect = project.partRect(gauge);
    QSignalSpy spy(&project, &Project::changed);
    PlacedPart update = *project.part(reducer);
    update.flipped = true;
    QVERIFY(project.updatePart(update));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(project.partRect(gauge), gaugeRect);
    QVERIFY(project.updatePart(update)); // same value
    QCOMPARE(spy.count(), 1);
    update.setPoint = 9;
    QVERIFY(!project.updatePart(update));
    QCOMPARE(spy.count(), 1);
}

void TstProject::refusesAFlipThatPushesASidePartOffTheBoard()
{
    CatalogSources sources = embeddedCatalogSources();
    sources.parts = R"json({
        "schemaVersion": 1,
        "parts": [{
            "id": "host", "name": "Host", "description": "A tall arrowed part.",
            "picture": "host.svg", "width": 100, "height": 900,
            "mount": "line", "designation": "H", "directional": true,
            "ports": [
                {"name": "in", "x": 50, "y": 0, "thread": "1/2", "gender": "female"},
                {"name": "out", "x": 50, "y": 900, "thread": "1/2", "gender": "female"},
                {"name": "side", "x": 100, "y": 5, "thread": "1/4", "gender": "female"}
            ]
        }, {
            "id": "long", "name": "Long", "description": "A tall side part.",
            "picture": "long.svg", "width": 50, "height": 200,
            "mount": "side", "designation": "L",
            "ports": [{"name": "in", "x": 0, "y": 0, "thread": "1/4", "gender": "male"}]
        }]
    })json";
    sources.palette = R"json({"schemaVersion": 1, "groups": [{"name": "G", "entries": [
        {"part": "host", "purpose": "p"}, {"part": "long", "purpose": "p"}]}]})json";
    sources.products = R"json({"schemaVersion": 1, "brands": [], "series": []})json";
    const CatalogLoad load = loadCatalog(sources);
    QVERIFY2(load.errors.isEmpty(), qPrintable(load.errors.join(u'\n')));
    Project project(load.catalog);
    const QString host = add(project, u"host"_s, Line::Cold, 0);
    const QString side = addAt(project, u"long"_s, { .host = host });
    QVERIFY(!host.isEmpty() && !side.isEmpty());
    const QRectF sideRect = project.partRect(side);

    QSignalSpy spy(&project, &Project::changed);
    PlacedPart update = *project.part(host);
    update.flipped = true;
    QVERIFY(!project.canUpdate(update));
    QVERIFY(!project.updatePart(update));
    QVERIFY(!project.part(host)->flipped);
    QCOMPARE(project.partRect(side), sideRect);
    QCOMPARE(spy.count(), 0);
}

void TstProject::layoutIfAddedMatchesTheAdd()
{
    for (int c = 0; c < 6; ++c) {
        Project project(embeddedCatalog());
        const Unit unit = buildUnit(project);
        const std::array<std::pair<QString, Spot>, 6> cases{ {
                { u"check-valve"_s, { .line = Line::Cold, .index = 0 } },
                { u"check-valve"_s, { .line = Line::Cold, .index = 4 } },
                { u"check-valve"_s, { .line = Line::Cold, .index = 7 } },
                { u"ball-valve"_s, { .line = Line::Hot, .index = 0 } },
                { u"manifold-2"_s, { .line = Line::Hot, .index = 0 } },
                { u"gauge-10"_s, { .host = unit.tee } },
        } };
        const auto &[type, spot] = cases[c];
        const QHash<QString, QRectF> shown = project.layoutIfAdded(type, spot);
        const QString id = addAt(project, type, spot);
        QVERIFY(!id.isEmpty());
        QHash<QString, QRectF> after = rects(project);
        after.insert(QString(), after.take(id));
        QCOMPARE(shown, after);
    }
}

void TstProject::layoutIfMovedMatchesTheMove()
{
    for (int c = 0; c < 6; ++c) {
        Project project(embeddedCatalog());
        const Unit unit = buildUnit(project);
        const std::array<std::pair<QString, Spot>, 6> cases{ {
                { unit.reducer, { .line = Line::Cold, .index = 1 } },
                { unit.reducer, { .line = Line::Hot, .index = 0 } },
                { unit.hotValve, { .line = Line::Cold, .index = 0 } },
                { unit.coldM4, { .line = Line::Cold, .index = 1 } },
                { unit.gauge, { .host = unit.tee } },
                { unit.sensor, { .x = 300 } },
        } };
        const auto &[id, to] = cases[c];
        const QHash<QString, QRectF> shown = project.layoutIfMoved(id, to);
        QVERIFY(project.movePart(id, to));
        QCOMPARE(shown, rects(project));
    }
}

void TstProject::layoutIfChangesNothing()
{
    Project project(embeddedCatalog());
    const Unit unit = buildUnit(project);
    const QHash<QString, QRectF> before = rects(project);
    const qsizetype count = project.partIds().size();
    QSignalSpy changes(&project, &Project::changed);
    QVERIFY(!project.layoutIfAdded(u"check-valve"_s, { .line = Line::Cold, .index = 2 }).isEmpty());
    QVERIFY(!project.layoutIfMoved(unit.reducer, { .line = Line::Hot, .index = 0 }).isEmpty());
    QCOMPARE(changes.size(), 0);
    QCOMPARE(rects(project), before);
    // The id counter didn't move either.
    QCOMPARE(addAt(project, u"meter"_s, { .line = Line::Hot, .index = 1 }),
             u"p%1"_s.arg(count + 1));
}

void TstProject::layoutIfRefusedIsEmpty()
{
    Project project(embeddedCatalog());
    const Unit unit = buildUnit(project);
    // Meters at the cold line's bottom until one more is refused.
    int index = int(project.lineParts(Line::Cold).size());
    while (!add(project, u"meter"_s, Line::Cold, index).isEmpty())
        ++index;
    QVERIFY(project.layoutIfAdded(u"meter"_s, { .line = Line::Cold, .index = index }).isEmpty());
    QVERIFY(project.layoutIfMoved(unit.hotValve, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(project.layoutIfMoved(u"p999"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(project.layoutIfAdded(u"no-such-part"_s, { .line = Line::Cold }).isEmpty());
}

QTEST_APPLESS_MAIN(TstProject)
#include "tst_project.moc"
