// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/nodalsolver.h"

#include <QTest>

#include <cmath>

class TestNodalSolver : public QObject
{
    Q_OBJECT

private:
    static QList<Conductance> divider()
    {
        return { { 0, ReferenceNode, 1 / 0.4 },
                 { 0, 1, 1 / 10.0 },
                 { 1, ReferenceNode, 1 / 100.0 } };
    }

private slots:
    void dividerFromNortonSource()
    {
        const QList<double> v = solveNodes(divider(), { 230 / 0.4, 0 });
        QCOMPARE(v.size(), 2);
        QVERIFY(std::abs(v[1] - 230.0 * 100 / 110.4) < 1e-4);
        QVERIFY(std::abs(v[0] - 230.0 * 110 / 110.4) < 1e-4);
    }

    void floatingNodesSitAtReference()
    {
        QList<Conductance> branches = divider();
        branches.append({ 3, 4, 1.0 });
        const QList<double> v = solveNodes(branches, { 230 / 0.4, 0, 0, 0, 0 });
        QCOMPARE(v.size(), 5);
        QVERIFY(std::abs(v[1] - 230.0 * 100 / 110.4) < 1e-4);
        QVERIFY(std::abs(v[2]) < 1e-9);
        QVERIFY(std::abs(v[3]) < 1e-9);
        QVERIFY(std::abs(v[4]) < 1e-9);
    }

    void branchWithinOneNodeIsIgnored()
    {
        QList<Conductance> branches = divider();
        branches.append({ 1, 1, 5.0 });
        const QList<double> v = solveNodes(branches, { 230 / 0.4, 0 });
        QVERIFY(std::abs(v[1] - 230.0 * 100 / 110.4) < 1e-4);
        QVERIFY(std::abs(v[0] - 230.0 * 110 / 110.4) < 1e-4);
    }

    void noNodes() { QVERIFY(solveNodes({}, {}).isEmpty()); }
};

QTEST_APPLESS_MAIN(TestNodalSolver)
#include "tst_nodalsolver.moc"
