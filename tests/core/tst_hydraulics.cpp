// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/hydraulics.h"

#include <QTest>

#include <cmath>
#include <numbers>

using namespace Qt::StringLiterals;

// Within 1e-6 bar or L/min of the hand value.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 1e-6, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

class TestHydraulics : public QObject
{
    Q_OBJECT

private:
    // Source 4 at node 0; first 0→1 R 0.01; Loss 1→OpenAir R 0.03.
    static Network series(ElementKind first = ElementKind::Loss)
    {
        return { .nodes = 2,
                 .sources = { { 0, 4 } },
                 .elements = { { first, 0, 1, 0.01 }, { ElementKind::Loss, 1, OpenAir, 0.03 } } };
    }

private slots:
    void resistancesFollowTheLaw()
    {
        const double area = std::numbers::pi * 0.0075 * 0.0075;
        QCOMPARE(lossResistance(1, 15), 500 / (3.6e14 * area * area));
        QCOMPARE(lossResistance(2, 15), 2 * 500 / (3.6e14 * area * area));
        QCOMPARE(pipeResistance(8, 14.4), 0.03 * 8 / 0.0144 * lossResistance(1, 14.4));
        QCOMPARE(threadBore(u"1/4"_s), 8.0);
        QCOMPARE(threadBore(u"1/2"_s), 15.0);
        QCOMPARE(threadBore(u"3/4"_s), 20.0);
        QCOMPARE(threadBore(u"2"_s), 15.0);
    }

    void seriesLosses()
    {
        const Solution solution = solveNetwork(series());
        VERIFY_NEAR(solution.flows[0], 10);
        VERIFY_NEAR(solution.flows[1], 10);
        VERIFY_NEAR(solution.pressures[1], 3);
        QVERIFY(solution.settled);
    }

    void parallelDraws()
    {
        Network network = series();
        network.elements.append({ ElementKind::Loss, 1, OpenAir, 0.03 });
        const Solution solution = solveNetwork(network);
        // The two orifices act as R 0.0075.
        const double total = std::sqrt(4 / 0.0175);
        VERIFY_NEAR(solution.flows[0], total);
        VERIFY_NEAR(solution.flows[1], total / 2);
        VERIFY_NEAR(solution.flows[2], total / 2);
        VERIFY_NEAR(solution.pressures[1], 0.0075 * total * total);
        QVERIFY(solution.flows[1] < 10);
        QVERIFY(solution.flows[2] < 10);
        QVERIFY(solution.settled);
    }

    void missingElementPassesNothing()
    {
        const Network network{ .nodes = 4,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::Loss, 0, 1, 0.01 },
                                             { ElementKind::Loss, 2, 3, 0.01 },
                                             { ElementKind::Loss, 3, OpenAir, 0.03 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[1], 4); // a dead end holds the riser's pressure
        VERIFY_NEAR(solution.pressures[2], 0);
        VERIFY_NEAR(solution.pressures[3], 0);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void oneWayPassesAlongIt()
    {
        const Solution solution = solveNetwork(series(ElementKind::OneWay));
        VERIFY_NEAR(solution.flows[0], 10);
        VERIFY_NEAR(solution.flows[1], 10);
        QVERIFY(solution.settled);
    }

    void oneWayBackwardsBlocks()
    {
        Network network = series();
        network.elements[0] = { ElementKind::OneWay, 1, 0, 0.01 };
        const Solution solution = solveNetwork(network);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        VERIFY_NEAR(solution.pressures[1], 0);
        QVERIFY(solution.settled);
    }

    void reducerHoldsItsSetPoint()
    {
        const Network network{ .nodes = 2,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::Reducer, 0, 1, 0.001, 3 },
                                             { ElementKind::Loss, 1, OpenAir, 0.03 } } };
        const Solution solution = solveNetwork(network);
        const double q = std::sqrt(3 / 0.031);
        VERIFY_NEAR(solution.flows[0], q);
        VERIFY_NEAR(solution.flows[1], q);
        VERIFY_NEAR(solution.pressures[1], 3 - 0.001 * q * q); // the droop
        QVERIFY(solution.settled);
    }

    void reducerStaticReadsItsSetPoint()
    {
        const Network network{ .nodes = 2,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::Reducer, 0, 1, 0.001, 3 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[1], 3);
        VERIFY_NEAR(solution.flows[0], 0);
        VERIFY_NEAR(solution.pressures[0], 4);
        QVERIFY(solution.settled);
    }

    void reducerBelowItsSetPointIsOpen()
    {
        const Network network{ .nodes = 2,
                               .sources = { { 0, 2.5 } },
                               .elements = { { ElementKind::Reducer, 0, 1, 0.001, 3 },
                                             { ElementKind::Loss, 1, OpenAir, 0.03 } } };
        const Solution solution = solveNetwork(network);
        const double q = std::sqrt(2.5 / 0.031);
        VERIFY_NEAR(solution.flows[0], q);
        VERIFY_NEAR(solution.flows[1], q);
        VERIFY_NEAR(solution.pressures[1], 0.03 * q * q);
        QVERIFY(solution.settled);
    }

    void reducerPassesReverseFlowBelowItsSetPoint()
    {
        const Network network{ .nodes = 3,
                               .sources = { { 0, 1.5 }, { 2, 2.5 } },
                               .elements = { { ElementKind::Reducer, 0, 1, 0.001, 3 },
                                             { ElementKind::Loss, 2, 1, 0.01 } } };
        const Solution solution = solveNetwork(network);
        const double q = -std::sqrt(1.0 / 0.011);
        VERIFY_NEAR(solution.flows[0], q);
        VERIFY_NEAR(solution.pressures[1], 1.5 + 0.001 * q * q);
        QVERIFY(solution.settled);
    }

    void reducerShutsWhenItsOutletIsAboveItsSetPoint()
    {
        const Network network{ .nodes = 3,
                               .sources = { { 0, 4 }, { 2, 5 } },
                               .elements = { { ElementKind::Reducer, 0, 1, 0.001, 3 },
                                             { ElementKind::Loss, 2, 1, 0.01 },
                                             { ElementKind::Loss, 1, OpenAir, 0.03 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.flows[0], 0);
        VERIFY_NEAR(solution.pressures[1], 5 * 0.03 / 0.04);
        QVERIFY(solution.settled);
    }

    void reversedReducerBlocks_data()
    {
        QTest::addColumn<int>("to");
        QTest::newRow("its to faces the source") << 2;
        QTest::newRow("its to is the source") << 0;
    }

    void reversedReducerBlocks()
    {
        QFETCH(int, to);
        const Network network{ .nodes = 3,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::Loss, 0, 2, 0.001 },
                                             { ElementKind::Reducer, 1, to, 0.001, 3 },
                                             { ElementKind::Loss, 1, OpenAir, 0.03 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.flows[1], 0);
        VERIFY_NEAR(solution.pressures[1], 0);
        QVERIFY(solution.settled);
    }

    void cutOffReducerReadsZero()
    {
        const Network network{ .nodes = 3,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::Reducer, 1, 2, 0.001, 3 },
                                             { ElementKind::Loss, 2, OpenAir, 0.03 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[1], 0);
        VERIFY_NEAR(solution.pressures[2], 0);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void noElements()
    {
        const Solution solution
                = solveNetwork({ .nodes = 2, .sources = { { 0, 4 } }, .elements = {} });
        QCOMPARE(solution.pressures.size(), 2);
        VERIFY_NEAR(solution.pressures[0], 4);
        VERIFY_NEAR(solution.pressures[1], 0);
        QVERIFY(solution.flows.isEmpty());
        QVERIFY(solution.settled);
    }

    void checkValveAtRestSettles()
    {
        // A riser, a ball valve, a filter, a check valve, a meter and a closed tap.
        const Network network{ .nodes = 5,
                               .sources = { { 0, 4 } },
                               .elements
                               = { { ElementKind::Loss, 0, 1, lossResistance(0.5, 15) },
                                   { ElementKind::Loss, 1, 2, lossResistance(3, 15) },
                                   { ElementKind::OneWay, 2, 3, lossResistance(2.5, 15) },
                                   { ElementKind::Loss, 3, 4, lossResistance(10, 15) } } };
        const Solution solution = solveNetwork(network);
        for (const double pressure : solution.pressures)
            VERIFY_NEAR(pressure, 4);
        QVERIFY(solution.settled);
    }

    void checkValvePassesNoPressureBackwards()
    {
        // Pressure at the valve's outlet only, with nothing feeding its inlet.
        const Network network{ .nodes = 3,
                               .sources = { { 2, 9 } },
                               .elements = { { ElementKind::Loss, 0, 1, 0.01 },
                                             { ElementKind::OneWay, 1, 2, 0.01 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[0], 0);
        VERIFY_NEAR(solution.pressures[1], 0);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void checkValveAtRestPassesItsInletsPressure()
    {
        const Network network{ .nodes = 3,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::OneWay, 0, 1, 0.01 },
                                             { ElementKind::Loss, 1, 2, 0.01 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[1], 4);
        VERIFY_NEAR(solution.pressures[2], 4);
        QVERIFY(solution.settled);
    }

    void reducerAtRestBehindACheckValveSettles()
    {
        // A riser, a ball valve, a check valve and the reducer before a dead end.
        const Network network{ .nodes = 4,
                               .sources = { { 0, 4 } },
                               .elements
                               = { { ElementKind::Loss, 0, 1, lossResistance(0.3, 15) },
                                   { ElementKind::OneWay, 1, 2, lossResistance(4, 15) },
                                   { ElementKind::Reducer, 2, 3, lossResistance(45, 15), 3 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[1], 4);
        VERIFY_NEAR(solution.pressures[2], 4);
        VERIFY_NEAR(solution.pressures[3], 3);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void reducerAtRestAmongSmallLossesSettles()
    {
        // Manifold sections around the check valve and the reducer before a dead end.
        const double section = lossResistance(0.16, PartBore);
        const Network network{ .nodes = 6,
                               .sources = { { 0, 4 } },
                               .elements
                               = { { ElementKind::Loss, 0, 1, section },
                                   { ElementKind::OneWay, 1, 2, lossResistance(4, PartBore) },
                                   { ElementKind::Loss, 2, 3, section },
                                   { ElementKind::Reducer, 3, 4, lossResistance(45, PartBore), 3 },
                                   { ElementKind::Loss, 4, 5, section } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[1], 4);
        VERIFY_NEAR(solution.pressures[2], 4);
        VERIFY_NEAR(solution.pressures[3], 4);
        VERIFY_NEAR(solution.pressures[4], 3);
        VERIFY_NEAR(solution.pressures[5], 3);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void cutOffRegionReadsZero_data()
    {
        QTest::addColumn<bool>("pours");
        QTest::newRow("a closed main valve above a manifold section and a cap") << false;
        QTest::newRow("an open port pours from it") << true;
    }

    void cutOffRegionReadsZero()
    {
        QFETCH(bool, pours);
        // Nothing feeds node 1.
        Network network{ .nodes = 3,
                         .sources = { { 0, 4 } },
                         .elements
                         = { { ElementKind::Loss, 1, 2, lossResistance(0.16, PartBore) } } };
        if (pours) {
            network.elements[0].resistance = lossResistance(0.3, PartBore);
            network.elements.append(
                    { ElementKind::Loss, 2, OpenAir, lossResistance(1 / 0.36, 20) });
        }
        const Solution solution = solveNetwork(network);
        for (const double value : solution.pressures + solution.flows)
            QVERIFY(qIsFinite(value));
        VERIFY_NEAR(solution.pressures[1], 0);
        VERIFY_NEAR(solution.pressures[2], 0);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void liveLineBesideACutOffLine_data()
    {
        QTest::addColumn<int>("live");
        QTest::addColumn<int>("cutOff"); // the first of the two cut-off nodes
        QTest::newRow("the cut-off nodes after the live one") << 1 << 2;
        QTest::newRow("the cut-off nodes before the live one") << 3 << 1;
    }

    void liveLineBesideACutOffLine()
    {
        QFETCH(int, live);
        QFETCH(int, cutOff);
        const double valve = lossResistance(0.3, PartBore);
        const double orifice = 1.96 / (7.2 * 7.2);
        const Network network{ .nodes = 4,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::Loss, 0, live, valve },
                                             { ElementKind::Loss, live, OpenAir, orifice },
                                             { ElementKind::Loss, cutOff, cutOff + 1,
                                               lossResistance(0.16, PartBore) } } };
        const Solution solution = solveNetwork(network);
        for (const double value : solution.pressures + solution.flows)
            QVERIFY(qIsFinite(value));
        const double q = std::sqrt(4 / (valve + orifice));
        VERIFY_NEAR(solution.flows[0], q);
        VERIFY_NEAR(solution.flows[1], q);
        VERIFY_NEAR(solution.flows[2], 0);
        VERIFY_NEAR(solution.pressures[live], orifice * q * q);
        VERIFY_NEAR(solution.pressures[cutOff], 0);
        VERIFY_NEAR(solution.pressures[cutOff + 1], 0);
        QVERIFY(solution.settled);
    }

    void holdingReducerDrawsFromItsInlet()
    {
        const Network network{ .nodes = 3,
                               .sources = { { 0, 4 } },
                               .elements = { { ElementKind::Loss, 0, 1, 0.01 },
                                             { ElementKind::Reducer, 1, 2, 0.001, 3 },
                                             { ElementKind::Loss, 2, OpenAir, 0.03 } } };
        const Solution solution = solveNetwork(network);
        const double q = std::sqrt(3 / 0.031);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, q);
        VERIFY_NEAR(solution.pressures[1], 4 - 0.01 * q * q);
        VERIFY_NEAR(solution.pressures[2], 3 - 0.001 * q * q);
        QVERIFY(solution.settled);
    }

    void knownEndsFlowByTheirLaw()
    {
        const Solution loss
                = solveNetwork({ .nodes = 1,
                                 .sources = { { 0, 4 } },
                                 .elements = { { ElementKind::Loss, 0, OpenAir, 0.04 } } });
        VERIFY_NEAR(loss.flows[0], 10);
        QVERIFY(loss.settled);
        const Solution reducer
                = solveNetwork({ .nodes = 1,
                                 .sources = { { 0, 4 } },
                                 .elements = { { ElementKind::Reducer, 0, OpenAir, 0.001, 3 } } });
        VERIFY_NEAR(reducer.flows[0], std::sqrt(3 / 0.001));
        QVERIFY(reducer.settled);
    }

    void reducersSideBySideHold()
    {
        // Two reducers at 3 bar feed one mixer: the cold one straight from its riser, the hot one
        // behind a meter and a check valve. Both hold, and each passes half the mixer's flow.
        const double reducer = lossResistance(45, PartBore);
        const double meter = lossResistance(9, PartBore);
        const double check = lossResistance(4, PartBore);
        const double mixer = 1.96 / (7.2 * 7.2);
        const Network network{ .nodes = 5,
                               .sources = { { 0, 4 }, { 2, 4 } },
                               .elements = { { ElementKind::Reducer, 0, 1, reducer, 3 },
                                             { ElementKind::Loss, 2, 3, meter },
                                             { ElementKind::OneWay, 3, 4, check },
                                             { ElementKind::Reducer, 4, 1, reducer, 3 },
                                             { ElementKind::Loss, 1, OpenAir, mixer } } };
        const Solution solution = solveNetwork(network);
        const double q = std::sqrt(3 / (mixer + reducer / 4));
        VERIFY_NEAR(solution.flows[4], q);
        for (const int half : { 0, 1, 2, 3 })
            VERIFY_NEAR(solution.flows[half], q / 2);
        VERIFY_NEAR(solution.pressures[1], 3 - reducer * q * q / 4);
        VERIFY_NEAR(solution.pressures[3], 4 - meter * q * q / 4);
        VERIFY_NEAR(solution.pressures[4], 4 - (meter + check) * q * q / 4);
        QVERIFY(solution.settled);
    }

    void higherReducerShutsTheLower()
    {
        // Two lines, each a check valve and a reducer, joined after the reducers at rest: the 2.3
        // bar reducer holds the join, and the 1.7 bar one, its outlet above its set point, shuts.
        const double check = lossResistance(4, PartBore);
        const double reducer = lossResistance(45, PartBore);
        const Network network{ .nodes = 5,
                               .sources = { { 0, 4 }, { 3, 4 } },
                               .elements = { { ElementKind::OneWay, 0, 1, check },
                                             { ElementKind::Reducer, 1, 2, reducer, 1.7 },
                                             { ElementKind::OneWay, 3, 4, check },
                                             { ElementKind::Reducer, 4, 2, reducer, 2.3 } } };
        const Solution solution = solveNetwork(network);
        VERIFY_NEAR(solution.pressures[1], 4);
        VERIFY_NEAR(solution.pressures[2], 2.3);
        VERIFY_NEAR(solution.pressures[4], 4);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void reducerSetToItsRisersPressureSettles()
    {
        // At rest the reducer's inlet sits at its set point, give or take rounding; beside another
        // line's reducer it must not switch between open and holding on that rounding.
        const double check = lossResistance(4, PartBore);
        const double reducer = lossResistance(45, PartBore);
        const Network network{ .nodes = 9,
                               .sources = { { 0, 4 }, { 6, 4 } },
                               .elements
                               = { { ElementKind::Loss, 0, 1, lossResistance(0.3, PartBore) },
                                   { ElementKind::Loss, 1, 2, lossResistance(9, PartBore) },
                                   { ElementKind::OneWay, 2, 3, check },
                                   { ElementKind::Reducer, 3, 4, reducer, 4 },
                                   { ElementKind::Loss, 4, 5, lossResistance(0.5, PartBore) },
                                   { ElementKind::OneWay, 6, 7, check },
                                   { ElementKind::Reducer, 7, 8, reducer, 3 } } };
        const Solution solution = solveNetwork(network);
        for (const int node : { 1, 2, 3, 4, 5, 7 })
            VERIFY_NEAR(solution.pressures[node], 4);
        VERIFY_NEAR(solution.pressures[8], 3);
        for (const double flow : solution.flows)
            VERIFY_NEAR(flow, 0);
        QVERIFY(solution.settled);
    }

    void lowLossesSettleAtRest_data()
    {
        QTest::addColumn<int>("outlets"); // on the second section; the first has one
        QTest::addColumn<bool>("reducer");
        QTest::addColumn<double>("length"); // m, of every pipe
        for (const int outlets : { 1, 2, 3 }) {
            for (const bool reducer : { false, true }) {
                for (const double length : { 0.5, 50.0 })
                    QTest::addRow("%d, %s, %g m", outlets, reducer ? "reducer" : "check valve",
                                  length)
                            << outlets << reducer << length;
            }
        }
    }

    // A riser at 16 bar, a check valve or a reducer, two manifold sections and pipes with every tap
    // shut, all at the lowest losses a unit can have: the rounding of the pressures is no flow.
    void lowLossesSettleAtRest()
    {
        QFETCH(const int, outlets);
        QFETCH(const bool, reducer);
        QFETCH(const double, length);
        const double part = lossResistance(0.01, PartBore);
        const double pipe = pipeResistance(length, 50, 0.005);
        Network network{ .nodes = 4, .sources = { { 0, 16 } }, .elements = {} };
        network.elements
                = { { reducer ? ElementKind::Reducer : ElementKind::OneWay, 0, 1, part, 3 },
                    { ElementKind::Loss, 1, 2, part },
                    { ElementKind::Loss, 2, 3, part } };
        const auto addPipe = [&](int section) {
            const int outlet = network.nodes++, inlet = network.nodes++;
            network.elements.append({ ElementKind::Loss, section, outlet, part });
            network.elements.append({ ElementKind::Loss, outlet, inlet, pipe });
        };
        addPipe(1);
        for (int outlet = 0; outlet < outlets; ++outlet)
            addPipe(2);
        const Solution solution = solveNetwork(network);
        QVERIFY(solution.settled);
        for (int node = 1; node < network.nodes; ++node)
            VERIFY_NEAR(solution.pressures[node], reducer ? 3 : 16);
        for (const double flow : solution.flows)
            QVERIFY2(std::abs(flow) < 1e-4, qPrintable(QString::number(flow)));
    }
};

QTEST_APPLESS_MAIN(TestHydraulics)
#include "tst_hydraulics.moc"
