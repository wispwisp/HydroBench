// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/board.h"
#include "core/catalog.h"
#include "core/project.h"

#include <QtTest>

using namespace Qt::StringLiterals;

namespace {

QString add(Project &project, const QString &type, Line line, int index)
{
    return project.addPart(partFromType(*project.catalog().part(type)),
                           { .line = line, .index = index });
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
        QCOMPARE(project.portPosition(cold[i].id, u"in").x(), 130.0);
        QCOMPARE(project.portPosition(cold[i].id, u"out").x(), 130.0);
        if (i > 0)
            QCOMPARE(project.partRect(cold[i].id).top(),
                     project.partRect(cold[i - 1].id).bottom() + 30);
    }
    const QString hot = project.lineParts(Line::Hot)[0].id;
    QCOMPARE(project.portPosition(hot, u"in").x(), 710.0);
    QCOMPARE(project.portPosition(hot, u"out").x(), 710.0);
    QCOMPARE(project.portPosition(hot, u"in").y(), 70.0);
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
    QVERIFY(project.removePart(u"p3"));
    QCOMPARE(add(project, u"ball-valve"_s, Line::Cold, 2), u"p4"_s);

    PlacedPart again = partFromType(*project.catalog().part(u"meter"_s));
    again.id = u"p3"_s;
    QCOMPARE(project.addPart(again, { .line = Line::Hot }), u"p3"_s);
    QVERIFY(project.part(u"p3"));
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

QTEST_APPLESS_MAIN(TstProject)
#include "tst_project.moc"
