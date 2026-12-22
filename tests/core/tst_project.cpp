// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QtTest>

#include <algorithm>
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

// The tutorial's cold line with a gauge on the reducer, an arrestor on the tee, two sections and
// a cap.
void coldUnit(Project &project)
{
    const auto [reducer, tee] = tutorialLine(project);
    addAt(project, u"gauge-10"_s, { .host = reducer });
    addAt(project, u"arrestor"_s, { .host = tee });
    addManifold(project, u"manifold-3"_s, Line::Cold, 0);
    addManifold(project, u"manifold-3"_s, Line::Cold, 1);
    addAt(project, u"manifold-cap"_s, { .line = Line::Cold });
}

// The designation, or the riser's id.
QString nameOf(const Project &project, const QString &id)
{
    const QString designation = project.designation(id);
    return designation.isEmpty() ? id : designation;
}

QString idOf(const Project &project, const QString &designation)
{
    for (const QString &id : project.partIds())
        if (project.designation(id) == designation)
            return id;
    return {};
}

QString chainOf(const Joint &joint)
{
    if (!joint.fits)
        return u"none"_s;
    if (joint.fittings.isEmpty())
        return u"direct"_s;
    QStringList parts;
    for (const LinkedFitting &f : joint.fittings)
        parts << (f.reversed ? f.fitting + u"(r)"_s : f.fitting);
    return parts.join(u' ');
}

// One line per joint: "<kind> <nameA>-<nameB> <chain>".
QStringList jointSummary(const Project &project)
{
    const QStringList kinds{ u"riser"_s, u"line"_s, u"drop"_s, u"section"_s, u"end"_s, u"side"_s };
    QStringList lines;
    for (const Joint &joint : project.joints())
        lines << u"%1 %2-%3 %4"_s.arg(kinds[int(joint.kind)], nameOf(project, joint.a),
                                      nameOf(project, joint.b), chainOf(joint));
    return lines;
}

// The joint between the sides so named; an empty Joint if there is none.
Joint jointBetween(const Project &project, const QString &nameA, const QString &nameB)
{
    for (const Joint &joint : project.joints())
        if (nameOf(project, joint.a) == nameA && nameOf(project, joint.b) == nameB)
            return joint;
    return {};
}

// coldUnit plus a hot ball valve, the controller, a sensor at x 300, a fixture piped to the
// first section and a joint choice.
void fullDesign(Project &project)
{
    coldUnit(project);
    add(project, u"ball-valve"_s, Line::Hot, 0);
    addAt(project, u"leak-controller"_s, {});
    addAt(project, u"floor-sensor"_s, { .x = 300 });
    const QString mixer = project.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    const QString section = project.manifold(Line::Cold).first().id;
    project.addPipe({ {}, { section, u"outlet-1"_s }, { mixer, u"cold"_s }, u"ppr-20"_s, 8 });
    project.setJointChoice(jointBetween(project, u"PRV1"_s, u"T1"_s).key,
                           { FittingWay::Union, {} });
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
    void batchEmitsChangedOnce();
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
    void makesNoIdPastTheLimit();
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
    void jointsOfTheTutorialLine();
    void jointPositions();
    void jointsNameTheirPorts();
    void emptyLineWithAManifold();
    void jointNoFittingCanMake();
    void waysOffered();
    void setJointChoiceChangesTheJoint();
    void editsThatEndAJointDropItsChoice();
    void flipKeepsJointChoices();
    void servicingCheck();
    void replaceTakesTheDesign();
    void replaceEmitsChangedOnce();
    void replaceTakesTheIdCounters();
    void replaceWithAnEmptyProjectEmpties();
    void aMovedFixtureStaysInItsProject();
    void anUpdatedPartStaysInItsProject();
    void anUpdatedPipeStaysInItsProject();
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

void TstProject::batchEmitsChangedOnce()
{
    Project project(embeddedCatalog());
    QSignalSpy spy(&project, &Project::changed);
    {
        const ChangeBatch batch(project);
        add(project, u"ball-valve"_s, Line::Cold, 0);
        add(project, u"ball-valve"_s, Line::Cold, 1);
        QCOMPARE(spy.count(), 0);
    }
    QCOMPARE(spy.count(), 1);
    {
        const ChangeBatch outer(project);
        {
            const ChangeBatch inner(project);
            add(project, u"ball-valve"_s, Line::Cold, 2);
        }
        QCOMPARE(spy.count(), 1);
        add(project, u"ball-valve"_s, Line::Cold, 3);
    }
    QCOMPARE(spy.count(), 2);
    {
        const ChangeBatch batch(project);
    }
    QCOMPARE(spy.count(), 2);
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
    QCOMPARE(project.partRect(first), QRectF(0, 1240 - 36, 70, 36));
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

void TstProject::makesNoIdPastTheLimit()
{
    Project parts(embeddedCatalog());
    PlacedPart kept = partFromType(*parts.catalog().part(u"ball-valve"_s));
    kept.id = u"p999999999"_s;
    QCOMPARE(parts.addPart(kept, { .line = Line::Cold }), kept.id);
    QVERIFY(add(parts, u"meter"_s, Line::Cold, 1).isEmpty());
    QCOMPARE(parts.lineParts(Line::Cold).size(), 1);

    Project fixtures(embeddedCatalog());
    QCOMPARE(fixtures.addFixture({ u"f999999999"_s, u"kitchen-mixer"_s, 20 }), u"f999999999"_s);
    QVERIFY(fixtures.addFixture({ {}, u"washing-machine"_s, 610 }).isEmpty());
    QCOMPARE(fixtures.fixtures().size(), 1);

    Project pipes(embeddedCatalog());
    const QString section = addAt(pipes, u"manifold-3"_s, { .line = Line::Cold, .index = 0 });
    const QString mixer = pipes.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    const QString machine = pipes.addFixture({ {}, u"washing-machine"_s, 610 });
    QCOMPARE(pipes.addPipe({ u"pipe999999999"_s,
                             { section, u"outlet-1"_s },
                             { mixer, u"cold"_s },
                             u"ppr-20"_s,
                             8 }),
             u"pipe999999999"_s);
    QVERIFY(pipes.addPipe(
                         { {}, { section, u"outlet-2"_s }, { machine, u"cold"_s }, u"ppr-20"_s, 8 })
                    .isEmpty());
    QCOMPARE(pipes.pipes().size(), 1);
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

void TstProject::jointsOfTheTutorialLine()
{
    Project project(embeddedCatalog());
    coldUnit(project);
    QCOMPARE(jointSummary(project),
             (QStringList{
                     u"riser cold-riser-BV1 direct"_s,
                     u"line BV1-MV1 direct"_s,
                     u"line MV1-F1 nipple"_s,
                     u"line F1-WM1 nut-connector(r)"_s,
                     u"line WM1-CV1 nut-connector"_s,
                     u"line CV1-PRV1 nipple"_s,
                     u"side PRV1-PG1 direct"_s,
                     u"line PRV1-T1 nipple"_s,
                     u"side T1-WA1 direct"_s,
                     u"drop T1-M1 nipple adapter-3-4m-1-2f(r) elbow-3-4"_s,
                     u"section M1-M2 direct"_s,
                     u"end M2-C1 direct"_s,
             }));
    for (const Joint &joint : project.joints()) {
        QVERIFY(joint.fits);
        QCOMPARE(joint.way, FittingWay::Plain);
        QCOMPARE(joint.seals,
                 sealsOf(project.catalog(), { .end = joint.endA }, { .end = joint.endB },
                         joint.fittings));
        QCOMPARE(joint.key, joint.a + u'|' + joint.b);
    }
}

void TstProject::jointPositions()
{
    Project project(embeddedCatalog());
    coldUnit(project);
    const auto id = [&](const QString &designation) { return idOf(project, designation); };

    const Joint riser = jointBetween(project, u"cold-riser"_s, u"BV1"_s);
    QCOMPARE(riser.from, QPointF(130, 40));
    QCOMPARE(riser.to, QPointF(130, 70));
    const Joint nipple = jointBetween(project, u"MV1"_s, u"F1"_s);
    QCOMPARE(nipple.from, project.portPosition(id(u"MV1"_s), u"out"_s));
    QCOMPARE(nipple.to, project.portPosition(id(u"F1"_s), u"in"_s));
    const Joint side = jointBetween(project, u"PRV1"_s, u"PG1"_s);
    QCOMPARE(side.from, project.portPosition(id(u"PRV1"_s), u"side"_s));
    QCOMPARE(side.to, project.portPosition(id(u"PG1"_s), u"in"_s));
    const Joint drop = jointBetween(project, u"T1"_s, u"M1"_s);
    QCOMPARE(drop.from, project.portPosition(id(u"T1"_s), u"out"_s));
    QCOMPARE(drop.to, project.portPosition(id(u"M1"_s), u"in"_s));
}

void TstProject::jointsNameTheirPorts()
{
    Project project(embeddedCatalog());
    add(project, u"ball-valve"_s, Line::Cold, 0);
    PlacedPart meter = partFromType(*project.catalog().part(u"meter"_s));
    meter.flipped = true;
    QVERIFY(!project.addPart(meter, { .line = Line::Cold, .index = 1 }).isEmpty());
    const QString tee = add(project, u"tee"_s, Line::Cold, 2);
    QVERIFY(!addAt(project, u"gauge-10"_s, { .host = tee }).isEmpty());
    addManifold(project, u"manifold-2"_s, Line::Cold, 0);
    addManifold(project, u"manifold-2"_s, Line::Cold, 1);
    QVERIFY(!addAt(project, u"manifold-cap"_s, { .line = Line::Cold }).isEmpty());
    QStringList ports;
    for (const Joint &joint : project.joints())
        ports << u"%1:%2 %3:%4"_s.arg(nameOf(project, joint.a), joint.aPort,
                                      nameOf(project, joint.b), joint.bPort);
    QCOMPARE(ports,
             (QStringList{ u"cold-riser: BV1:in"_s, u"BV1:out WM1:out"_s, u"WM1:in T1:in"_s,
                           u"T1:side PG1:in"_s, u"T1:out M1:in"_s, u"M1:out M2:in"_s,
                           u"M2:out C1:in"_s }));
}

void TstProject::emptyLineWithAManifold()
{
    Project project(embeddedCatalog());
    QVERIFY(!addManifold(project, u"manifold-2"_s, Line::Cold, 0).isEmpty());
    QCOMPARE(jointSummary(project),
             QStringList{ u"drop cold-riser-M1 adapter-3-4m-1-2f(r) elbow-3-4"_s });
}

void TstProject::jointNoFittingCanMake()
{
    Project project(embeddedCatalog());
    const QString reducer = add(project, u"reducer"_s, Line::Cold, 0);
    const QString arrestor = addAt(project, u"arrestor"_s, { .host = reducer });
    QVERIFY(!arrestor.isEmpty());
    const Joint joint = jointBetween(project, u"PRV1"_s, u"WA1"_s);
    QCOMPARE(joint.key, reducer + u'|' + arrestor);
    QCOMPARE(joint.kind, JointKind::Side);
    QVERIFY(!joint.fits);
    QVERIFY(joint.ways.isEmpty());
    QVERIFY(joint.fittings.isEmpty());
    QVERIFY(joint.seals.isEmpty());
    QVERIFY(!joint.comesApart);
}

void TstProject::waysOffered()
{
    Project project(embeddedCatalog());
    coldUnit(project);
    const QList<FittingWay> all{ FittingWay::Plain, FittingWay::Union, FittingWay::Extension };
    for (const auto &[a, b] : { std::pair{ u"CV1"_s, u"PRV1"_s },
                                { u"T1"_s, u"WA1"_s },
                                { u"cold-riser"_s, u"BV1"_s },
                                { u"T1"_s, u"M1"_s } })
        QCOMPARE(jointBetween(project, a, b).ways, all);
    for (const auto &[a, b] :
         { std::pair{ u"M1"_s, u"M2"_s }, { u"M2"_s, u"C1"_s }, { u"PRV1"_s, u"PG1"_s } })
        QCOMPARE(jointBetween(project, a, b).ways, QList<FittingWay>{ FittingWay::Plain });
}

void TstProject::setJointChoiceChangesTheJoint()
{
    Project project(embeddedCatalog());
    coldUnit(project);
    const QString key = jointBetween(project, u"PRV1"_s, u"T1"_s).key;
    const QString flax = u"flax-paste"_s, gasket = u"gasket"_s;
    QSignalSpy spy(&project, &Project::changed);

    QVERIFY(project.setJointChoice(key, { FittingWay::Union, {} }));
    QCOMPARE(spy.count(), 1);
    const Joint joint = project.joint(key).value_or(Joint{});
    QCOMPARE(joint.way, FittingWay::Union);
    QCOMPARE(chainOf(joint), u"nipple union"_s);
    QCOMPARE(joint.seals.size(), 3);
    QCOMPARE(joint.seals[0].kind, SealKind::Thread);
    QCOMPARE(joint.seals[1].kind, SealKind::Nut);
    QCOMPARE(joint.seals[1].sealing, gasket);
    QCOMPARE(joint.seals[2].kind, SealKind::Thread);
    QVERIFY(joint.comesApart);
    QCOMPARE(project.jointChoices(),
             (QHash<QString, JointChoice>{
                     { key, { FittingWay::Union, { flax, gasket, flax } } } }));
    QVERIFY(project.setJointChoice(key, { FittingWay::Union, {} }));
    QCOMPARE(spy.count(), 1);

    QVERIFY(project.setJointChoice(key, { FittingWay::Union, { flax, flax, flax } }));
    const Joint wound = project.joint(key).value_or(Joint{});
    QCOMPARE(wound.seals.size(), 3);
    QCOMPARE(sealingFault(wound.seals[1]), SealingFault::WindingOnNut);
    QVERIFY(project.setJointChoice(key, { FittingWay::Plain, {} }));
    QVERIFY(project.jointChoices().isEmpty());

    const qsizetype count = spy.count();
    QVERIFY(!project.setJointChoice(u"nobody|nothing"_s, {}));
    QVERIFY(!project.setJointChoice(jointBetween(project, u"M1"_s, u"M2"_s).key,
                                    { FittingWay::Union, {} }));
    QVERIFY(!project.setJointChoice(key, { FittingWay::Plain, { flax, flax, flax } }));
    QVERIFY(!project.setJointChoice(jointBetween(project, u"MV1"_s, u"F1"_s).key,
                                    { FittingWay::Plain, { flax, u"glue"_s } }));
    QCOMPARE(spy.count(), count);
}

void TstProject::editsThatEndAJointDropItsChoice()
{
    Project project(embeddedCatalog());
    coldUnit(project);
    const QString reducer = idOf(project, u"PRV1"_s), tee = idOf(project, u"T1"_s);
    const QString key = reducer + u'|' + tee;
    QVERIFY(project.setJointChoice(key, { FittingWay::Union, {} }));

    QVERIFY(project.movePart(idOf(project, u"WM1"_s), { .line = Line::Hot, .index = 0 }));
    QVERIFY(project.jointChoices().contains(key));

    const QHash<QString, JointChoice> saved = project.jointChoices();
    const std::optional<Spot> teeSpot = project.spot(tee);
    if (!teeSpot)
        QFAIL("no spot for the tee");
    const QString check = add(project, u"check-valve"_s, Line::Cold, teeSpot->index);
    QVERIFY(!check.isEmpty());
    QVERIFY(project.jointChoices().isEmpty());
    for (const QString &newKey : { reducer + u'|' + check, check + u'|' + tee }) {
        const std::optional<Joint> joint = project.joint(newKey);
        if (!joint)
            QFAIL("no joint for the new key");
        QCOMPARE(joint->way, FittingWay::Plain);
    }

    QVERIFY(project.removePart(check));
    QSignalSpy spy(&project, &Project::changed);
    project.restoreJointChoices(saved);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(project.jointChoices(), saved);
    QCOMPARE(project.joint(key).value_or(Joint{}).way, FittingWay::Union);

    const QString sideKey = tee + u'|' + idOf(project, u"WA1"_s);
    QVERIFY(project.setJointChoice(sideKey, { FittingWay::Union, {} }));
    QVERIFY(project.removePart(tee));
    QVERIFY(!project.jointChoices().contains(sideKey));
}

void TstProject::flipKeepsJointChoices()
{
    Project project(embeddedCatalog());
    coldUnit(project);
    const QString key = jointBetween(project, u"WM1"_s, u"CV1"_s).key;
    QVERIFY(project.setJointChoice(key,
                                   { FittingWay::Plain, { u"gasket"_s, u"sealing-thread"_s } }));
    const QHash<QString, JointChoice> before = project.jointChoices();
    QCOMPARE(before.size(), 1);

    PlacedPart update = *project.part(idOf(project, u"WM1"_s));
    update.flipped = true;
    QVERIFY(project.updatePart(update));
    QCOMPARE(project.jointChoices(), before);
    const Joint joint = project.joint(key).value_or(Joint{});
    QCOMPARE(joint.seals.size(), 2);
    QCOMPARE(joint.seals[1].sealing, u"sealing-thread"_s);
}

void TstProject::servicingCheck()
{
    Project project(embeddedCatalog());
    coldUnit(project);
    const QHash<QString, bool> expected{ { u"BV1"_s, false }, { u"MV1"_s, false },
                                         { u"F1"_s, true },   { u"WM1"_s, true },
                                         { u"CV1"_s, true },  { u"PRV1"_s, false },
                                         { u"T1"_s, false } };
    for (auto it = expected.cbegin(); it != expected.cend(); ++it)
        QCOMPARE_EQ(project.canComeOutForService(idOf(project, it.key())), it.value());

    const QString key = jointBetween(project, u"PRV1"_s, u"T1"_s).key;
    QVERIFY(project.setJointChoice(key, { FittingWay::Union, {} }));
    QVERIFY(project.canComeOutForService(idOf(project, u"PRV1"_s)));
    QVERIFY(project.canComeOutForService(idOf(project, u"T1"_s)));

    for (const QString &name : { u"PG1"_s, u"M1"_s, u"M2"_s })
        QVERIFY2(!project.canComeOutForService(idOf(project, name)), qPrintable(name));
    QVERIFY(!project.canComeOutForService(idOf(project, u"C1"_s)));
    QVERIFY(!project.canComeOutForService(u"nope"_s));

    Project bare(embeddedCatalog());
    const QString valve = add(bare, u"ball-valve-union"_s, Line::Cold, 0);
    const QString motor = add(bare, u"motorized-valve"_s, Line::Cold, 1);
    const QString tee = add(bare, u"tee"_s, Line::Cold, 2);
    QVERIFY(bare.canComeOutForService(valve));
    QVERIFY(bare.canComeOutForService(motor));
    QVERIFY(bare.canComeOutForService(tee));
}

void TstProject::replaceTakesTheDesign()
{
    Project other(embeddedCatalog());
    fullDesign(other);
    QVERIFY(!other.jointChoices().isEmpty());
    QVERIFY(!other.pipes().isEmpty());
    Project project(embeddedCatalog());
    add(project, u"meter"_s, Line::Cold, 0);

    project.replace(other);

    for (const Line line : { Line::Cold, Line::Hot }) {
        QCOMPARE(project.lineParts(line), other.lineParts(line));
        QCOMPARE(project.manifold(line), other.manifold(line));
        QCOMPARE(project.manifoldEnd(line) != nullptr, other.manifoldEnd(line) != nullptr);
        if (other.manifoldEnd(line))
            QCOMPARE(*project.manifoldEnd(line), *other.manifoldEnd(line));
    }
    QVERIFY(project.manifoldEnd(Line::Cold));
    bool sawSide = false;
    for (const QString &id : other.partIds()) {
        const PlacedPart *side = other.sidePart(id);
        QCOMPARE(project.sidePart(id) != nullptr, side != nullptr);
        if (side) {
            sawSide = true;
            QCOMPARE(*project.sidePart(id), *side);
        }
    }
    QVERIFY(sawSide); // the design holds a side part, so the check above ran
    QVERIFY(other.controller());
    QVERIFY(project.controller());
    QCOMPARE(*project.controller(), *other.controller());
    QCOMPARE(project.sensors(), other.sensors());
    QCOMPARE(project.sensors().size(), 1);
    QCOMPARE(project.spot(project.sensors().first().id), (Spot{ .x = 300 }));
    QCOMPARE(project.fixtures(), other.fixtures());
    QCOMPARE(project.pipes(), other.pipes());
    QCOMPARE(project.jointChoices(), other.jointChoices());
}

void TstProject::replaceEmitsChangedOnce()
{
    Project other(embeddedCatalog());
    fullDesign(other);
    Project project(embeddedCatalog());
    QSignalSpy spy(&project, &Project::changed);
    project.replace(other);
    QCOMPARE(spy.count(), 1);
}

void TstProject::replaceTakesTheIdCounters()
{
    Project other(embeddedCatalog());
    add(other, u"ball-valve"_s, Line::Cold, 0);
    add(other, u"meter"_s, Line::Cold, 1);
    const QString third = add(other, u"check-valve"_s, Line::Cold, 2);
    QVERIFY(other.removePart(third));
    const QString mixer = other.addFixture({ {}, u"kitchen-mixer"_s, 20 });
    QCOMPARE(mixer, u"f1"_s);
    add(other, u"manifold-3"_s, Line::Cold, 0); // takes p4, so the next part is p5
    addAt(other, u"manifold-cap"_s, { .line = Line::Cold });
    const QString pipe = other.addPipe({ {},
                                         { other.manifold(Line::Cold).first().id, u"outlet-1"_s },
                                         { mixer, u"cold"_s },
                                         u"ppr-20"_s,
                                         8 });
    QCOMPARE(pipe, u"pipe1"_s);
    QVERIFY(other.removePipe(pipe));

    Project project(embeddedCatalog());
    project.replace(other);
    QCOMPARE(add(project, u"meter"_s, Line::Hot, 0), u"p6"_s);
    QCOMPARE(project.addFixture({ {}, u"kitchen-mixer"_s, 400 }), u"f2"_s);
    const QString section = project.manifold(Line::Cold).first().id;
    QCOMPARE(project.addPipe(
                     { {}, { section, u"outlet-1"_s }, { u"f2"_s, u"cold"_s }, u"ppr-20"_s, 8 }),
             u"pipe2"_s);
}

void TstProject::replaceWithAnEmptyProjectEmpties()
{
    Project project(embeddedCatalog());
    fullDesign(project);
    const Project empty(embeddedCatalog());
    project.replace(empty);
    for (const Line line : { Line::Cold, Line::Hot }) {
        QVERIFY(project.lineParts(line).isEmpty());
        QVERIFY(project.manifold(line).isEmpty());
        QVERIFY(!project.manifoldEnd(line));
    }
    QVERIFY(project.partIds().isEmpty());
    QVERIFY(!project.controller());
    QVERIFY(project.sensors().isEmpty());
    QVERIFY(project.fixtures().isEmpty());
    QVERIFY(project.pipes().isEmpty());
    QVERIFY(project.jointChoices().isEmpty());
    QCOMPARE(add(project, u"meter"_s, Line::Cold, 0), u"p1"_s);
}

void TstProject::aMovedFixtureStaysInItsProject()
{
    Project other(embeddedCatalog());
    fullDesign(other);
    Project project(embeddedCatalog());
    project.replace(other);
    const PlacedFixture before = other.fixtures().first();
    QVERIFY(project.moveFixture(before.id, before.x + 100));
    QCOMPARE(project.fixture(before.id)->x, before.x + 100);
    QCOMPARE(other.fixture(before.id)->x, before.x);
}

void TstProject::anUpdatedPartStaysInItsProject()
{
    Project other(embeddedCatalog());
    fullDesign(other);
    Project project(embeddedCatalog());
    project.replace(other);
    const auto reducer
            = std::ranges::find(other.lineParts(Line::Cold), u"reducer"_s, &PlacedPart::type);
    QVERIFY(reducer != other.lineParts(Line::Cold).end());
    const double setPoint = reducer->setPoint; // a copy: the list may be shared
    PlacedPart update = *reducer;
    update.setPoint = setPoint - 0.5;
    QVERIFY(project.updatePart(update));
    QCOMPARE(project.part(update.id)->setPoint, update.setPoint);
    QCOMPARE(other.part(update.id)->setPoint, setPoint);
}

// The other way round: the project replaced from keeps an edit of its own.
void TstProject::anUpdatedPipeStaysInItsProject()
{
    Project other(embeddedCatalog());
    fullDesign(other);
    Project project(embeddedCatalog());
    project.replace(other);
    const Pipe before = other.pipes().first();
    Pipe update = before;
    update.length = before.length + 4;
    QVERIFY(other.updatePipe(update));
    QCOMPARE(other.pipe(before.id)->length, update.length);
    QCOMPARE(project.pipe(before.id)->length, before.length);
}

QTEST_APPLESS_MAIN(TstProject)
#include "tst_project.moc"
