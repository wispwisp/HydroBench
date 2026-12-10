// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/piperouter.h"

#include <QtTest>

#include <algorithm>
#include <cmath>

namespace {

// 2-module device bodies from y 48 to 138, with the 9-unit designation band above.
constexpr QRectF DeviceA(32, 39, 36, 99);
constexpr QRectF DeviceB(68, 39, 36, 99);
constexpr QRectF DeviceC(104, 39, 36, 99);

RouteRequest request(QPointF from, Exit fromExit, QPointF to, Exit toExit)
{
    return { { from, fromExit }, { to, toExit } };
}

bool orthogonal(const QList<QPointF> &route)
{
    for (qsizetype i = 1; i < route.size(); ++i) {
        if (route[i].x() != route[i - 1].x() && route[i].y() != route[i - 1].y())
            return false;
    }
    return true;
}

// For orthogonal routes, where a segment's bounding rect is the segment itself. The first and the
// last segment are the stubs into the route's own ports and are skipped.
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

// From A's bottom-left port to B's top-left one: the route has to go around A.
QList<QPointF> bottomToTopRoute()
{
    return routePipes({ DeviceA, DeviceB },
                      { request({ 41, 130 }, Exit::Down, { 77, 56 }, Exit::Up) })
            .value(0);
}

} // namespace

class TestPipeRouter : public QObject
{
    Q_OBJECT
private slots:
    void endsOnPortsAndIsOrthogonal();
    void leavesDownwardFromBottomPorts();
    void avoidsObstacles();
    void routesAroundOwnObstacle();
    void parallelPipesDoNotOverlap();
    void staysAboveTheBottom();
    void keepsOffAnotherPortsApproach();
    void keepsOutOfTheColumnAboveAnotherInlet();
    void isDeterministic();
    void fallsBackWhenBoxedIn();
};

void TestPipeRouter::endsOnPortsAndIsOrthogonal()
{
    const QList<QList<QPointF>> routes = routePipes(
            { DeviceA, DeviceB }, { request({ 41, 56 }, Exit::Up, { 77, 56 }, Exit::Up) });
    QCOMPARE(routes.size(), 1);
    const QList<QPointF> &route = routes.first();
    QVERIFY(route.size() >= 3);
    QCOMPARE(route.first(), QPointF(41, 56));
    QCOMPARE(route.last(), QPointF(77, 56));
    QVERIFY(orthogonal(route));
    QVERIFY(route[1].y() < 56);
    QVERIFY(route[route.size() - 2].y() < 56);
}

void TestPipeRouter::leavesDownwardFromBottomPorts()
{
    const QList<QPointF> route = bottomToTopRoute();
    QVERIFY(route.size() >= 3);
    QVERIFY(route[1].y() > 130);
    QVERIFY(orthogonal(route));
}

void TestPipeRouter::avoidsObstacles()
{
    const QList<QPointF> route = bottomToTopRoute();
    QVERIFY(route.size() >= 3);
    QVERIFY(!crossesInside(route, DeviceA));
    QVERIFY(!crossesInside(route, DeviceB));
    // crossesInside skips the stubs, so check that they end outside their own bodies.
    QVERIFY(!DeviceA.contains(route[1]));
    QVERIFY(!DeviceB.contains(route[route.size() - 2]));
}

void TestPipeRouter::routesAroundOwnObstacle()
{
    const QList<QList<QPointF>> routes
            = routePipes({ DeviceA }, { request({ 41, 56 }, Exit::Up, { 41, 130 }, Exit::Down) });
    QCOMPARE(routes.size(), 1);
    QVERIFY(routes.first().size() >= 3);
    QVERIFY(orthogonal(routes.first()));
    QVERIFY(!crossesInside(routes.first(), DeviceA));
    QVERIFY(!DeviceA.contains(routes.first()[1]));
    QVERIFY(!DeviceA.contains(routes.first()[routes.first().size() - 2]));
}

void TestPipeRouter::parallelPipesDoNotOverlap()
{
    const QList<QList<QPointF>> routes
            = routePipes({ DeviceA, DeviceB, DeviceC },
                         { request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
                           request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up) });
    QCOMPARE(routes.size(), 2);
    QVERIFY(routes[0].size() >= 2);
    QVERIFY(routes[1].size() >= 2);
    QVERIFY(!overlaps(routes[0], routes[1]));
}

void TestPipeRouter::staysAboveTheBottom()
{
    const QList<QPointF> route
            = routePipes({ DeviceA, DeviceB },
                         { request({ 41, 130 }, Exit::Down, { 77, 56 }, Exit::Up) }, 150)
                      .value(0);
    QVERIFY(route.size() >= 3);
    QVERIFY(std::ranges::all_of(route, [](QPointF p) { return p.y() <= 150; }));
    QCOMPARE(route.first(), QPointF(41, 130));
    QCOMPARE(route.last(), QPointF(77, 56));
    QVERIFY(!crossesInside(route, DeviceA));
    QVERIFY(!crossesInside(route, DeviceB));

    // A wall between the ports: the cheap way under it lies below `bottom`, so the route must
    // go over it.
    const QRectF wall(50, 60, 10, 100);
    const QList<QPointF> over
            = routePipes({ wall }, { request({ 41, 130 }, Exit::Down, { 77, 130 }, Exit::Down) },
                         170)
                      .value(0);
    QVERIFY(over.size() >= 3);
    QVERIFY(std::ranges::all_of(over, [](QPointF p) { return p.y() <= 170; }));
    QCOMPARE(over.first(), QPointF(41, 130));
    QCOMPARE(over.last(), QPointF(77, 130));
    QVERIFY(orthogonal(over));
    QVERIFY(!crossesInside(over, wall));
    QVERIFY(std::ranges::any_of(over, [](QPointF p) { return p.y() < 60; }));
}

// Both ports lie off the 9 mm grid, as a mixer's two inlets do; the first pipe's cheapest way
// runs along the row above them, across the second port's approach.
void TestPipeRouter::keepsOffAnotherPortsApproach()
{
    const QRectF body(0, 100, 200, 60);
    const QList<QList<QPointF>> routes
            = routePipes({ body },
                         { request({ 120, 50 }, Exit::Down, { 50, 100 }, Exit::Up),
                           request({ 10, 50 }, Exit::Down, { 56, 100 }, Exit::Up) });
    QCOMPARE(routes.size(), 2);
    QCOMPARE(routes[0].first(), QPointF(120, 50));
    QCOMPARE(routes[0].last(), QPointF(50, 100));
    QCOMPARE(routes[1].first(), QPointF(10, 50));
    QCOMPARE(routes[1].last(), QPointF(56, 100));
    QVERIFY(!overlaps(routes[0], routes[1]));
}

// The F07 scenario's layout: two manifold sections, a kitchen mixer and a washing machine on the
// floor. The second section's first outlet stands right above the mixer's cold inlet; the pipe from
// it must not run down the column the first pipe drops into the inlet from, or the two would read
// as one pipe, crossed by the other.
void TestPipeRouter::keepsOutOfTheColumnAboveAnotherInlet()
{
    const QRectF m1(160, 137, 134, 71);
    const QRectF m2(324, 137, 134, 71);
    const QRectF mixer(245, 1120, 110, 120);
    const QRectF machine(645, 1110, 110, 130);
    const QPointF coldInlet(343, 1120);
    const QList<QList<QPointF>> routes
            = routePipes({ m1, m2, mixer, machine },
                         { request({ 218, 208 }, Exit::Down, coldInlet, Exit::Up),
                           request({ 346, 208 }, Exit::Down, { 733, 1110 }, Exit::Up) },
                         1240);
    QCOMPARE(routes.size(), 2);
    QCOMPARE(routes[0].first(), QPointF(218, 208));
    QCOMPARE(routes[0].last(), coldInlet);
    QCOMPARE(routes[1].first(), QPointF(346, 208));
    QCOMPARE(routes[1].last(), QPointF(733, 1110));
    QVERIFY(orthogonal(routes[0]));
    QVERIFY(orthogonal(routes[1]));
    QVERIFY(!overlaps(routes[0], routes[1]));
    // The second route's first segment is the stub from its own outlet, which stands 3 mm right of
    // the inlet's x; past it, nothing of that route runs vertically within half a pitch of the
    // inlet's x above the inlet.
    for (qsizetype i = 2; i < routes[1].size(); ++i) {
        const QPointF a = routes[1][i - 1];
        const QPointF b = routes[1][i];
        const bool inColumn = a.x() == b.x() && std::abs(a.x() - coldInlet.x()) <= 4.5;
        QVERIFY2(!inColumn || std::min(a.y(), b.y()) >= coldInlet.y(),
                 qPrintable(QStringLiteral("(%1, %2) to (%3, %4)")
                                    .arg(a.x())
                                    .arg(a.y())
                                    .arg(b.x())
                                    .arg(b.y())));
    }
}

void TestPipeRouter::isDeterministic()
{
    const QList<QRectF> obstacles{ DeviceA, DeviceB, DeviceC };
    const QList<RouteRequest> requests{
        request({ 41, 56 }, Exit::Up, { 113, 56 }, Exit::Up),
        request({ 59, 56 }, Exit::Up, { 131, 56 }, Exit::Up),
        request({ 41, 130 }, Exit::Down, { 95, 130 }, Exit::Down),
    };
    const QList<QList<QPointF>> first = routePipes(obstacles, requests);
    QCOMPARE(first.size(), 3);
    QCOMPARE(routePipes(obstacles, requests), first);
}

void TestPipeRouter::fallsBackWhenBoxedIn()
{
    // The from port sits in its own small body inside a closed ring of walls, with free room
    // between the body and the ring: its end node is found, but no path leads out of the ring.
    const QList<QRectF> obstacles{
        QRectF(36, 50, 10, 10), // the port's own body
        QRectF(10, 20, 62, 6),  // top wall
        QRectF(10, 84, 62, 6),  // bottom wall
        QRectF(10, 20, 6, 70),  // left wall
        QRectF(66, 20, 6, 70),  // right wall
    };
    const QList<QList<QPointF>> routes
            = routePipes(obstacles, { request({ 41, 56 }, Exit::Up, { 122, 110 }, Exit::Down) });
    const QList<QPointF> fallback{ QPointF(41, 56), QPointF(41, 110), QPointF(122, 110) };
    QCOMPARE(routes, QList<QList<QPointF>>{ fallback });
}

QTEST_APPLESS_MAIN(TestPipeRouter)
#include "tst_piperouter.moc"
