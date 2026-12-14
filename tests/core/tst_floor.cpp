// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/leaks.h"

#include <QTest>

#include <cmath>
#include <limits>

class TestFloor : public QObject
{
    Q_OBJECT

private:
    static Puddle puddleAt(double x, double litres)
    {
        return { .source = {}, .x = x, .litres = litres };
    }

private slots:
    void puddleWidth_data()
    {
        QTest::addColumn<double>("litres");
        QTest::addColumn<double>("width");
        QTest::newRow("empty") << 0.0 << 0.0;
        QTest::newRow("quarter litre") << 0.25 << 300 * std::sqrt(0.25);
        QTest::newRow("one litre") << 1.0 << 300.0;
        QTest::newRow("capped exactly") << 4.0 << 600.0;
        QTest::newRow("capped") << 9.0 << 600.0;
    }
    void puddleWidth()
    {
        QFETCH(double, litres);
        QFETCH(double, width);
        QVERIFY(std::abs(::puddleWidth(litres) - width) < 1e-9);
    }

    void litresToReach_data()
    {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("left");
        QTest::addColumn<double>("right");
        QTest::addColumn<double>("litres");
        const double inf = std::numeric_limits<double>::infinity();
        QTest::newRow("100 mm off, right") << 0.0 << 100.0 << 170.0 << std::pow(2 * 100.0 / 300, 2);
        QTest::newRow("inside") << 135.0 << 100.0 << 170.0 << WettingLitres;
        QTest::newRow("at the cap") << 470.0 << 100.0 << 170.0 << std::pow(2 * 300.0 / 300, 2);
        QTest::newRow("beyond the cap") << 471.0 << 100.0 << 170.0 << inf;
        QTest::newRow("100 mm off, left")
                << 0.0 << -170.0 << -100.0 << std::pow(2 * 100.0 / 300, 2);
    }
    void litresToReach()
    {
        QFETCH(double, x);
        QFETCH(double, left);
        QFETCH(double, right);
        QFETCH(double, litres);
        const double got = ::litresToReach(x, left, right);
        if (std::isinf(litres))
            QVERIFY(std::isinf(got) && got > 0);
        else
            QVERIFY2(std::abs(got - litres) < 1e-9, qPrintable(QString::number(got, 'g', 12)));
    }

    void reachesTheSpanAtItsLitres()
    {
        const double need = std::pow(2 * 100.0 / 300, 2);
        QVERIFY(reaches(puddleAt(0, need), 100, 170));
        QVERIFY(!reaches(puddleAt(0, 0.99 * need), 100, 170));
        QVERIFY(!reaches(puddleAt(135, 0), 100, 170));
    }

    void stretchesJoinOverlappingPuddles()
    {
        const QList<Puddle> puddles = { puddleAt(0, 1), puddleAt(250, 1), puddleAt(1000, 0.25) };
        const QList<Stretch> expected = { { -150, 400, 2 }, { 925, 1075, 0.25 } };
        QCOMPARE(stretches(puddles), expected);
        QCOMPARE(stretches({ puddles[2], puddles[1], puddles[0] }), expected);
    }
    void touchingPuddlesAreOneStretch()
    {
        // 1 L at 0 spans −150..150; 1 L at 300 spans 150..450.
        const QList<Stretch> expected = { { -150, 450, 2 } };
        QCOMPARE(stretches({ puddleAt(0, 1), puddleAt(300, 1) }), expected);
    }
    void emptyPuddlesAreLeftOut()
    {
        const QList<Stretch> expected = { { -150, 150, 1 } };
        QCOMPARE(stretches({ puddleAt(0, 1), puddleAt(50, 0) }), expected);
        QVERIFY(stretches({ puddleAt(0, 0) }).isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestFloor)
#include "tst_floor.moc"
