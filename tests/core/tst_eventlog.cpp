// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/board.h"
#include "core/catalog.h"
#include "core/simulation.h"
#include "tutorialunit.h"

#include <QSignalSpy>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace Qt::StringLiterals;

namespace {

using Value = EngineeringValue;
using Kind = SimulationEvent::Kind;

// Within half of the last decimal the design's numbers have.
#define VERIFY_NEAR(actual, expected) \
    QVERIFY2(std::abs((actual) - (expected)) <= 0.0005, \
             qPrintable(u"%1, expected %2"_s.arg(double(actual), 0, 'g', 12) \
                                .arg(double(expected), 0, 'g', 12)))

QList<Kind> kindsOf(const QList<SimulationEvent> &events)
{
    QList<Kind> kinds;
    for (const SimulationEvent &event : events)
        kinds << event.kind;
    return kinds;
}

} // namespace

class TstEventLog : public QObject
{
    Q_OBJECT
private slots:
    void init()
    {
        QTest::failOnWarning();
        m_project.replace(tutorialUnit());
        m_simulation.reset();
        m_spy.clear();
    }

    void eachActionHasItsLine_data()
    {
        using Action = std::function<bool()>;
        QTest::addColumn<Action>("prepare");
        QTest::addColumn<Action>("act");
        QTest::addColumn<Kind>("kind");
        QTest::addColumn<QString>("object");
        QTest::addColumn<int>("outlet");

        const Action nothing = [] { return true; };
        const Action allOpen = [this] {
            openEverything(m_project, m_simulation);
            return true;
        };
        const auto valve = [this](const QString &name, int outlet, bool open) -> Action {
            return [this, name, outlet, open] {
                return m_simulation.setOpen(part(name), outlet, open);
            };
        };
        const auto turn = [this](const QString &type, bool on) -> Action {
            return [this, type, on] { return m_simulation.setOn(fixture(type), on); };
        };
        const auto fault = [this](FixtureFault set) -> Action {
            return [this, set] { return m_simulation.setFault(fixture(u"dishwasher"_s), set); };
        };
        QTest::newRow("valve opened")
                << nothing << valve(u"BV1"_s, 0, true) << Kind::ValveOpened << u"BV1"_s << 0;
        QTest::newRow("outlet opened")
                << nothing << valve(u"M1"_s, 2, true) << Kind::ValveOpened << u"M1"_s << 2;
        QTest::newRow("outlet shut")
                << allOpen << valve(u"M2"_s, 3, false) << Kind::ValveShut << u"M2"_s << 3;
        QTest::newRow("switched on") << allOpen << turn(u"bath-mixer"_s, true) << Kind::SwitchedOn
                                     << u"bath-mixer"_s << 0;
        QTest::newRow("switched off without water")
                << turn(u"dishwasher"_s, true) << turn(u"dishwasher"_s, false) << Kind::SwitchedOff
                << u"dishwasher"_s << 0;
        QTest::newRow("knocked off")
                << Action([this] { return threeOn(); }) << turn(u"dishwasher"_s, false)
                << Kind::KnockedOff << u"dishwasher"_s << 0;
        QTest::newRow("flushed") << allOpen << turn(u"toilet-cistern"_s, true) << Kind::Flushed
                                 << u"toilet-cistern"_s << 0;
        QTest::newRow("fault set")
                << nothing << fault(FixtureFault::Drip) << Kind::FaultSet << u"dishwasher"_s << 0;
        QTest::newRow("fault removed") << fault(FixtureFault::Drip) << fault(FixtureFault::None)
                                       << Kind::FaultRemoved << u"dishwasher"_s << 0;
        QTest::newRow("mopped") << Action([this, allOpen] {
            return allOpen()
                    && m_simulation.setFault(fixture(u"dishwasher"_s), FixtureFault::BurstHose);
        }) << Action([this] { return mopAll(); })
                                << Kind::Mopped << QString() << 0;
        QTest::newRow("controller reset")
                << Action([this] { return alarmOver(); })
                << Action([this] { return m_simulation.resetController(); })
                << Kind::ControllerReset << u"LC1"_s << 0;
        QTest::newRow("strainer cleaned") << Action([this] {
            if (!threeOn())
                return false;
            m_simulation.step(5);
            return m_simulation.setOpen(part(u"BV1"_s), 0, false);
        }) << Action([this] { return m_simulation.cleanStrainer(part(u"F1"_s)); })
                                          << Kind::StrainerCleaned << u"F1"_s << 0;
        QTest::newRow("replaced") << Action([this] {
            return breakPart(u"M1"_s);
        }) << Action([this] { return m_simulation.replaceBroken(part(u"M1"_s)); })
                                  << Kind::Replaced << u"M1"_s << 0;
        const auto night = [this](bool on) -> Action {
            return [this, on] { return m_simulation.setNightPressure(on); };
        };
        QTest::newRow("night on") << nothing << night(true) << Kind::NightOn << QString() << 0;
        QTest::newRow("night off")
                << night(true) << night(false) << Kind::NightOff << QString() << 0;
        const auto drop = [this](bool on) -> Action {
            return [this, on] { return m_simulation.setPressureDrop(on); };
        };
        QTest::newRow("drop on") << nothing << drop(true) << Kind::DropOn << QString() << 0;
        QTest::newRow("drop off") << drop(true) << drop(false) << Kind::DropOff << QString() << 0;
        const auto mode = [this](bool on) -> Action {
            return [this, on] { return m_simulation.setTestMode(on); };
        };
        QTest::newRow("test mode on")
                << nothing << mode(true) << Kind::TestModeOn << QString() << 0;
        QTest::newRow("test mode off")
                << mode(true) << mode(false) << Kind::TestModeOff << QString() << 0;
        QTest::newRow("outlets plugged")
                << mode(true) << Action([this] { return m_simulation.plugOutlets(); })
                << Kind::OutletsPlugged << QString() << 0;
        QTest::newRow("pump attached to a side port")
                << Action([this] { return bareTee() && m_simulation.setTestMode(true); })
                << Action([this] { return m_simulation.attachPump({ part(u"T3"_s), u"side"_s }); })
                << Kind::PumpAttached << u"T3"_s << 0;
        QTest::newRow("pump attached to an outlet") << Action([this] {
            return bareOutlet() && m_simulation.setTestMode(true);
        }) << Action([this] { return m_simulation.attachPump({ part(u"M3"_s), u"outlet-2"_s }); })
                                                    << Kind::PumpAttached << u"M3"_s << 2;
        QTest::newRow("pump detached") << Action([this] {
            return bareTee() && m_simulation.setTestMode(true)
                    && m_simulation.attachPump({ part(u"T3"_s), u"side"_s });
        }) << Action([this] { return m_simulation.detachPump(); })
                                       << Kind::PumpDetached << QString() << 0;
    }
    void eachActionHasItsLine()
    {
        QFETCH(const std::function<bool()>, prepare);
        QFETCH(const std::function<bool()>, act);
        QFETCH(const Kind, kind);
        QFETCH(const QString, object);
        QFETCH(const int, outlet);
        QVERIFY(prepare());
        m_simulation.step(5);
        taken();
        QVERIFY(act());
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), QList<Kind>{ kind });
        QCOMPARE(nameOf(events[0].object), object);
        QCOMPARE(events[0].outlet, outlet);
        QCOMPARE(events[0].time, m_simulation.elapsed());
        QVERIFY(events[0].time >= 5);
    }

    void whatChangesNothingHasNone()
    {
        const QString valve = part(u"BV1"_s);
        QVERIFY(m_simulation.setOpen(valve, 0, true));
        QVERIFY(m_simulation.setTestMode(true));
        QVERIFY(m_simulation.plugOutlets());
        QCOMPARE(kindsOf(taken()),
                 (QList<Kind>{ Kind::ValveOpened, Kind::TestModeOn, Kind::OutletsPlugged }));

        QVERIFY(!m_simulation.setOpen(valve, 0, true));
        QVERIFY(!m_simulation.setTestMode(true));
        QVERIFY(!m_simulation.plugOutlets());
        QVERIFY(!m_simulation.setOn(fixture(u"dishwasher"_s), true)); // plugged
        QVERIFY(!m_simulation.cleanStrainer(part(u"F1"_s)));
        QVERIFY(!mopAll());
        QVERIFY(!m_simulation.replaceAllBroken());
        QVERIFY(!m_simulation.setFault(fixture(u"dishwasher"_s), FixtureFault::None));
        QVERIFY(!m_simulation.setNightPressure(false));
        QVERIFY(!m_simulation.setPressureDrop(false));
        QVERIFY(!m_simulation.detachPump());
        QVERIFY(!m_simulation.resetController());

        const QString spacer = place(u"meter-spacer"_s, { .line = Line::Cold, .index = 3 });
        QVERIFY(!spacer.isEmpty());
        QVERIFY(m_project.movePart(spacer, { .line = Line::Cold, .index = 4 }));
        PlacedPart strainer = *m_project.part(part(u"F1"_s));
        strainer.flipped = !strainer.flipped;
        QVERIFY(m_project.updatePart(strainer));
        QCOMPARE(kindsOf(taken()), QList<Kind>());
    }

    // The app reads the unit at solved() and advanced(), with the lines already there.
    void comesBeforeTheChangeIsAnnounced()
    {
        openEverything(m_project, m_simulation);
        QVERIFY(m_simulation.setFault(fixture(u"dishwasher"_s), FixtureFault::BurstHose));
        m_simulation.step(1);
        QStringList order;
        QObject listener;
        connect(&m_simulation, &Simulation::solved, &listener, [&] { order << u"solved"_s; });
        connect(&m_simulation, &Simulation::advanced, &listener, [&] { order << u"advanced"_s; });
        connect(&m_simulation, &Simulation::logged, &listener, [&](const SimulationEvent &event) {
            if (event.kind < Kind::LeakStarted)
                order << u"logged"_s;
        });
        QVERIFY(m_simulation.setOn(fixture(u"bath-mixer"_s), true));
        QVERIFY(mopAll());
        QCOMPARE(order, (QStringList{ u"logged"_s, u"solved"_s, u"logged"_s, u"advanced"_s }));
    }

    void aSlotThatActsRepeatsNoLine()
    {
        QObject listener;
        connect(&m_simulation, &Simulation::logged, &listener,
                [this](const SimulationEvent &) { m_simulation.setOpen(part(u"BV2"_s), 0, true); });
        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, true));
        QStringList opened;
        for (const SimulationEvent &event : taken())
            opened << nameOf(event.object);
        QCOMPARE(opened, (QStringList{ u"BV1"_s, u"BV2"_s }));
    }

    void aFaultNamesItself()
    {
        const QString machine = fixture(u"washing-machine"_s);
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        QVERIFY(m_simulation.setFault(machine, FixtureFault::Drip));
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::FaultSet, Kind::FaultSet }));
        QCOMPARE(events[0].fault, FixtureFault::BurstHose);
        QCOMPARE(events[1].fault, FixtureFault::Drip);
    }

    void aKnockReplacesTheSwitchOff()
    {
        QVERIFY(threeOn());
        taken();
        const QString machine = fixture(u"washing-machine"_s);
        QVERIFY(m_simulation.setOn(machine, false));
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::KnockedOff });
        QCOMPARE(events[0].knock, m_simulation.lastKnock());
        QCOMPARE(events[0].knock.fixture, machine);
        QCOMPARE(events[0].knock.lines.size(), 1);
        const LineKnock &knock = events[0].knock.lines[0];
        QCOMPARE(knock.line, Line::Cold);
        VERIFY_NEAR(knock.spike, 1.473);
        VERIFY_NEAR(knock.peak, 3.958);
        QCOMPARE(nameOf(knock.arrestor), u"WA1"_s);
    }

    void aCisternFillsUp()
    {
        openEverything(m_project, m_simulation);
        taken();
        const QString cistern = fixture(u"toilet-cistern"_s);
        QVERIFY(m_simulation.setOn(cistern, true));
        m_simulation.step(600);
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::Flushed, Kind::TankFull }));
        QCOMPARE(events[1].object, cistern);

        // The moment it got full, not the step's end.
        const double full = events[1].time;
        Simulation again(m_project);
        openEverything(m_project, again);
        QVERIFY(again.setOn(cistern, true));
        again.step(full - 0.001);
        QVERIFY(again.isOn(cistern));
        again.step(0.002);
        QVERIFY(!again.isOn(cistern));
    }

    void nightDuringADrop()
    {
        QVERIFY(m_simulation.setPressureDrop(true));
        QVERIFY(m_simulation.setNightPressure(true));
        QVERIFY(m_simulation.setPressureDrop(false));
        QVERIFY(m_simulation.setNightPressure(false));
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::DropOn, Kind::NightOn, Kind::DropOff, Kind::NightOff }));
        QCOMPARE(events[0].bar, 1.5);
        QCOMPARE(events[0].hotBar, 4.0);
        QCOMPARE(events[1].bar, 1.5);
        QCOMPARE(events[1].hotBar, 7.5);
        QCOMPARE(events[2].bar, 7.5);
        QCOMPARE(events[2].hotBar, 7.5);
        QCOMPARE(events[3].bar, 4.0);
        QCOMPARE(events[3].hotBar, 4.0);
    }

    // At the first alarm both valves take 10 s, at the second the hot one takes 20 s.
    void valvesShutTogetherOrInTheirOwnTimes()
    {
        QVERIFY(guard());
        QVERIFY(flood());
        m_simulation.step(60);
        QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::ValvesShut });
        QCOMPARE(nameOf(events[0].object), u"LC1"_s);
        QCOMPARE(namesOf(events[0].objects), (QStringList{ u"MV1"_s, u"MV2"_s }));
        const double both = events[0].time;
        QVERIFY(both > 10 && both < 60);

        QVERIFY(m_project.setValue(part(u"MV2"_s), Value::DriveTime, 20));
        QVERIFY(dry());
        QVERIFY(m_simulation.resetController());
        events = taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::FaultRemoved, Kind::Mopped, Kind::ControllerReset }));
        QCOMPARE(namesOf(events[2].objects), (QStringList{ u"MV1"_s, u"MV2"_s }));

        QVERIFY(flood());
        m_simulation.step(60);
        events = taken();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::ValvesShut, Kind::ValvesShut }));
        QCOMPARE(namesOf(events[0].objects), QStringList{ u"MV1"_s });
        QCOMPARE(namesOf(events[1].objects), QStringList{ u"MV2"_s });
        VERIFY_NEAR(events[1].time - events[0].time, 10);
    }

    void anEditCanShutAValve()
    {
        QVERIFY(guard());
        QVERIFY(m_project.setValue(part(u"MV2"_s), Value::DriveTime, 20));
        QVERIFY(flood());
        for (int tick = 0; tick < 600 && m_simulation.isOpen(part(u"MV1"_s)); ++tick)
            m_simulation.step(0.1);
        m_simulation.step(3);
        QVERIFY(m_simulation.isOpen(part(u"MV2"_s)));
        QCOMPARE(kindsOf(taken()), QList<Kind>{ Kind::ValvesShut });

        QVERIFY(m_project.setValue(part(u"MV2"_s), Value::DriveTime, 12));
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::ValvesShut });
        QCOMPARE(namesOf(events[0].objects), QStringList{ u"MV2"_s });
        QCOMPARE(events[0].time, m_simulation.elapsed());
    }

    void aResetListsOnlyWhatItOpened()
    {
        QVERIFY(guard());
        QVERIFY(flood());
        for (int tick = 0; tick < 600 && !m_simulation.holdsValves(); ++tick)
            m_simulation.step(0.1);
        QVERIFY(m_simulation.holdsValves());
        QVERIFY(dry());
        taken();
        QVERIFY(m_simulation.resetController()); // during the drive, before a valve has shut
        QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::ControllerReset });
        QCOMPARE(events[0].objects, QStringList());

        QVERIFY(flood());
        m_simulation.step(60);
        QCOMPARE(m_simulation.alarmState(), AlarmState::Shut);
        // A motorized valve comes open, and this one came after the alarm.
        const QString late = place(u"motorized-valve"_s, { .line = Line::Hot, .index = 2 });
        QVERIFY(!late.isEmpty());
        QVERIFY(m_simulation.isOpen(late));
        QVERIFY(m_simulation.valvesToReopen().contains(late));
        QVERIFY(dry());
        taken();
        QVERIFY(m_simulation.resetController());
        events = taken();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::ControllerReset });
        QCOMPARE(events[0].objects.size(), 2);
        QVERIFY(!events[0].objects.contains(late));
    }

    void eachReplacedObjectHasItsLine()
    {
        QVERIFY(breakPart(u"M1"_s));
        QVERIFY(breakPart(u"M3"_s));
        const QStringList broken = m_simulation.broken();
        QCOMPARE(broken.size(), 2);
        taken();
        QVERIFY(m_simulation.replaceAllBroken());
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::Replaced, Kind::Replaced }));
        QCOMPARE((QStringList{ events[0].object, events[1].object }), broken);
    }

    void stagesOfATest()
    {
        QVERIFY(readyToPump());
        taken();
        QVERIFY(strokes(9));
        QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::TestPumping, Kind::TestHolding }));
        QCOMPARE(events[0].bar, 0.0);
        VERIFY_NEAR(events[1].bar, 9);
        const double heldFrom = events[1].time;

        m_simulation.step(90);
        QCOMPARE(m_simulation.testStage(), TestStage::Lowering);
        QVERIFY(releases(3));
        const double lowered = m_simulation.needle();
        m_simulation.step(90);
        events << taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::TestPumping, Kind::TestHolding, Kind::TestLowering,
                               Kind::TestWorking, Kind::TestPassed }));
        for (const SimulationEvent &event : events) {
            QCOMPARE(event.line, Line::Hot);
            QCOMPARE(event.object, QString());
        }
        VERIFY_NEAR(events[2].bar, 6);
        VERIFY_NEAR(events[2].time, heldFrom + 60);
        QCOMPARE(events[3].bar, lowered);
        VERIFY_NEAR(events[4].time, events[3].time + 60);
    }

    // Pumped to 2 bar only, as a falling needle takes a solve for each 0.01 bar.
    void aTestThatLeaksFails()
    {
        QVERIFY(readyToPump());
        QVERIFY(sealWithGaskets(part(u"PRV2"_s) + u'|' + part(u"T4"_s)));
        QVERIFY(m_project.setValue(pressureTestId(), Value::WorkingPressure, 1));
        QVERIFY(m_project.setValue(pressureTestId(), Value::TestPressure, 2));
        taken();
        QVERIFY(runTest());
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::TestPumping, Kind::TestHolding, Kind::TestLowering,
                               Kind::TestWorking, Kind::TestFailed }));
        QCOMPARE(events[4].line, Line::Hot);
    }

    void aTestCanBeDropped()
    {
        QVERIFY(readyToPump());
        const QString pumped = part(u"T3"_s);
        taken();
        QVERIFY(strokes(9));
        PlacedPart strainer = *m_project.part(part(u"F1"_s));
        strainer.flipped = !strainer.flipped;
        QVERIFY(m_project.updatePart(strainer));
        QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::TestPumping, Kind::TestHolding, Kind::TestDropped }));
        QCOMPARE(events[2].line, Line::Hot);
        QVERIFY(releases(9));

        QVERIFY(strokes(1));
        QVERIFY(m_simulation.setOpen(part(u"BV2"_s), 0, true)); // a check unticks
        events = taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::TestPumping, Kind::ValveOpened, Kind::TestDropped }));
        QCOMPARE(events[2].line, Line::Hot);
        QVERIFY(m_simulation.setOpen(part(u"BV2"_s), 0, false));
        taken();

        QVERIFY(strokes(1));
        QVERIFY(m_simulation.detachPump());
        events = taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::TestPumping, Kind::PumpDetached, Kind::TestDropped }));
        QCOMPARE(events[2].line, Line::Hot);
        QVERIFY(m_simulation.attachPump({ pumped, u"side"_s }));
        taken();

        QVERIFY(strokes(1));
        QVERIFY(m_simulation.setTestMode(false));
        events = taken();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::TestPumping, Kind::TestModeOff, Kind::TestDropped }));
        QCOMPARE(events[2].line, Line::Hot);
    }

    void aFinishedTestIsNotDropped()
    {
        QVERIFY(readyToPump());
        QVERIFY(runTest());
        taken();
        QVERIFY(m_simulation.stroke()); // starts the next test
        QCOMPARE(kindsOf(taken()), QList<Kind>{ Kind::TestPumping });
        QVERIFY(runTest());
        taken();
        QVERIFY(m_simulation.detachPump());
        QCOMPARE(kindsOf(taken()), QList<Kind>{ Kind::PumpDetached });
    }

    void thePumpGoesWithItsPort()
    {
        QVERIFY(readyToPump());
        QVERIFY(strokes(1));
        taken();
        QVERIFY(m_project.removePart(part(u"T3"_s)));
        QVERIFY(!m_simulation.pump());
        const QList<SimulationEvent> events = taken();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::TestDropped, Kind::PumpDetached }));
        QCOMPARE(events[0].line, Line::Hot);
    }

    void replaceStartsQuiet()
    {
        QVERIFY(readyToPump());
        QVERIFY(strokes(1));
        QVERIFY(kindsOf(taken()).contains(Kind::TestPumping));
        QVERIFY(m_simulation.setNightPressure(true));
        m_simulation.step(5);
        taken();
        m_project.replace(tutorialUnit());
        QCOMPARE(m_simulation.testStage(), TestStage::None);
        QCOMPARE(m_simulation.elapsed(), 0.0);
        m_simulation.step(1);
        QCOMPARE(kindsOf(taken()), QList<Kind>());
    }

    // The dishwasher is weak beside the other two before the burst already, so its only line is the
    // one when the valves have shut.
    void aBurstHoseTellsItsStory()
    {
        QVERIFY(guard());
        QVERIFY(threeOn());
        const QString machine = fixture(u"washing-machine"_s);
        QCOMPARE(m_simulation.supply(fixture(u"dishwasher"_s)), Supply::Weak);
        everything();
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        m_simulation.step(20);
        const QList<SimulationEvent> events = everything();
        QCOMPARE(
                kindsOf(events),
                (QList<Kind>{ Kind::FaultSet, Kind::LeakStarted, Kind::WeakSupply, Kind::WeakSupply,
                              Kind::SensorWet, Kind::AlarmRaised, Kind::ValvesShut, Kind::LeakEnded,
                              Kind::NoWater, Kind::NoWater, Kind::NoWater }));
        QCOMPARE(labelsOf(events),
                 (QStringList{ u"washing-machine"_s, u"washing-machine"_s, u"bath-mixer"_s,
                               u"washing-machine"_s, u"LS1"_s, u"LC1"_s, u"LC1"_s,
                               u"washing-machine"_s, u"bath-mixer"_s, u"washing-machine"_s,
                               u"dishwasher"_s }));
        QCOMPARE(events[1].leak, LeakKind::Fault);
        QCOMPARE(events[1].cause.fault, FixtureFault::BurstHose);
        VERIFY_NEAR(events[2].bar, 1.254);
        QCOMPARE(events[2].limit, m_project.value(events[2].object, Value::MinPressure));
        VERIFY_NEAR(events[3].bar, 0.124);
        QCOMPARE(events[3].limit, m_project.value(machine, Value::MinPressure));
        QCOMPARE(namesOf(events[6].objects), (QStringList{ u"MV1"_s, u"MV2"_s }));
        const double burst = events[0].time;
        const double alarm = events[5].time;
        QCOMPARE(events[1].time, burst);
        QCOMPARE(events[3].time, burst);
        QVERIFY(alarm > burst);
        QCOMPARE(events[4].time, alarm);
        QCOMPARE(events[6].time, alarm + 10);
        QCOMPARE(events[10].time, events[6].time);

        // The same in small steps.
        Simulation again(m_project);
        openEverything(m_project, again);
        for (const QString &type : { u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s })
            QVERIFY(again.setOn(fixture(type), true));
        QSignalSpy spy(&again, &Simulation::logged);
        QVERIFY(again.setFault(machine, FixtureFault::BurstHose));
        for (int tick = 0; tick < 400; ++tick)
            again.step(0.05);
        const QList<SimulationEvent> stepped = eventsOf(spy);
        QCOMPARE(kindsOf(stepped), kindsOf(events));
        for (qsizetype i = 0; i < events.size(); ++i) {
            QCOMPARE(stepped[i].object, events[i].object);
            QVERIFY(std::abs(stepped[i].time - events[i].time) < 1e-9);
        }
    }

    void andItsEnd()
    {
        QVERIFY(guard());
        QVERIFY(threeOn());
        const QString machine = fixture(u"washing-machine"_s);
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        m_simulation.step(20);
        everything();
        QVERIFY(m_simulation.setFault(machine, FixtureFault::None));
        QVERIFY(mopAll());
        QVERIFY(m_simulation.resetController());
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::FaultRemoved, Kind::Mopped, Kind::SensorDry,
                               Kind::ControllerReset, Kind::SupplyBack, Kind::SupplyBack,
                               Kind::WeakSupply }));
        QCOMPARE(labelsOf(events),
                 (QStringList{ u"washing-machine"_s, QString(), u"LS1"_s, u"LC1"_s, u"bath-mixer"_s,
                               u"washing-machine"_s, u"dishwasher"_s }));
        QCOMPARE(events[4].bar, m_simulation.pressure(events[4].object, u"cold"_s));
        QCOMPARE(events[5].bar, m_simulation.pressure(machine, u"cold"_s));
        QVERIFY(events[5].bar > 1.9);
    }

    void aFaultBehindAShutValve()
    {
        openEverything(m_project, m_simulation);
        const QString machine = fixture(u"washing-machine"_s);
        QVERIFY(m_simulation.setOpen(part(u"M2"_s), 2, false));
        everything();
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        m_simulation.step(5);
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::FaultSet });
        QVERIFY(m_simulation.setOpen(part(u"M2"_s), 2, true));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::ValveOpened, Kind::LeakStarted }));
        QCOMPARE(events[1].object, machine);
        QCOMPARE(events[1].time, 5.0);
    }

    // One fault set in place of another: the old leak has no end of its own.
    void aFaultInPlaceOfAnother()
    {
        openEverything(m_project, m_simulation);
        const QString machine = fixture(u"washing-machine"_s);
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        everything();
        QVERIFY(m_simulation.setFault(machine, FixtureFault::Drip));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::FaultSet, Kind::LeakStarted }));
        QCOMPARE(events[1].cause.fault, FixtureFault::Drip);
        QVERIFY(m_simulation.setFault(machine, FixtureFault::None));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::FaultRemoved });
    }

    void valvesWithTheirOwnTimes()
    {
        QVERIFY(guard());
        QVERIFY(m_project.setValue(part(u"MV2"_s), Value::DriveTime, 20));
        everything();
        QVERIFY(m_simulation.setFault(fixture(u"washing-machine"_s), FixtureFault::BurstHose));
        m_simulation.step(60);
        const QList<SimulationEvent> events = everything();
        QCOMPARE(
                kindsOf(events),
                (QList<Kind>{ Kind::FaultSet, Kind::LeakStarted, Kind::SensorWet, Kind::AlarmRaised,
                              Kind::ValvesShut, Kind::LeakEnded, Kind::ValvesShut }));
        QCOMPARE(namesOf(events[4].objects), QStringList{ u"MV1"_s });
        QCOMPARE(namesOf(events[6].objects), QStringList{ u"MV2"_s });
        QCOMPARE(events[6].time, events[4].time + 10);
    }

    void replacedAndBrokenAgain()
    {
        const QString section = part(u"M1"_s);
        openEverything(m_project, m_simulation);
        QVERIFY(m_project.setValue(section, Value::RatedPressure, 2.5));
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events).last(), Kind::LeakStarted);
        QCOMPARE(events.last().leak, LeakKind::Damage);
        QVERIFY(m_simulation.replaceBroken(section));
        events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::Replaced, Kind::LeakStarted }));
        QCOMPARE(labelsOf(events), (QStringList{ u"M1"_s, u"M1"_s }));
        QVERIFY(events[1].cause.broke);
        QCOMPARE(events[1].cause.broke, m_simulation.breakOf(section));

        QVERIFY(m_project.setValue(section, Value::RatedPressure, 10));
        QVERIFY(m_simulation.replaceBroken(section));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::Replaced });
    }

    // The pump presses CV2 from below, and it leaks at its upper end, which the shut ball valve
    // keeps dry. The union below the pump's tee, rated the same, breaks at the same stroke and
    // leaks.
    void aBreakOnTheDrySide()
    {
        QVERIFY(readyToPump());
        const QString valve = part(u"CV2"_s);
        const QString joint = part(u"T3"_s) + u'|' + part(u"PRV2"_s);
        QVERIFY(strokes(10));
        QCOMPARE(m_simulation.broken(), QStringList());
        everything();
        QVERIFY(strokes(1));
        QCOMPARE(m_simulation.broken(), (QStringList{ joint, valve }));
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::LeakStarted, Kind::Broke }));
        QCOMPARE(events[0].object, joint);
        QCOMPARE(events[0].leak, LeakKind::JointDamage);
        QCOMPARE(events[0].cause.broke, m_simulation.breakOf(joint));
        QCOMPARE(events[0].cause.fitting, u"union"_s);
        QCOMPARE(events[1].object, valve);
        QCOMPARE(events[1].bar, m_simulation.damagePressure(valve));
        QVERIFY(events[1].bar > 10);
        QCOMPARE(events[1].limit, 10.0);

        // The riser's water comes from above: now it leaks, broken as before.
        QVERIFY(m_simulation.setTestMode(false));
        everything();
        QVERIFY(m_simulation.setOpen(part(u"BV2"_s), 0, true));
        events = everything();
        QCOMPARE(kindsOf(events).first(), Kind::ValveOpened);
        const auto leak = std::ranges::find(events, valve, &SimulationEvent::object);
        QVERIFY(leak != events.end());
        QCOMPARE(leak->kind, Kind::LeakStarted);
        QCOMPARE(leak->cause.broke, m_simulation.breakOf(valve));
        QCOMPARE(std::ranges::count(events, Kind::Broke, &SimulationEvent::kind), 0);
    }

    void aLeakKeepsItsCause()
    {
        const QString section = part(u"M1"_s);
        openEverything(m_project, m_simulation);
        QVERIFY(m_project.setValue(section, Value::RatedPressure, 2.5));
        const SimulationEvent leak = everything().last();
        QCOMPARE(leak.kind, Kind::LeakStarted);
        QCOMPARE(leak.object, section);
        QVERIFY(m_project.setValue(section, Value::RatedPressure, 10));
        QCOMPARE(kindsOf(everything()), QList<Kind>());
        QCOMPARE(leak.cause.broke.value_or(Break{}).rated, 2.5);

        // Dry and wet again: still the rating it broke at.
        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, false));
        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, true));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::ValveShut, Kind::LeakEnded, Kind::ValveOpened,
                               Kind::LeakStarted }));
        QCOMPARE(events[1].object, section);
        QCOMPARE(events[3].cause.broke, leak.cause.broke);
    }

    void cleaningSaysItAll()
    {
        const QString strainer = part(u"F1"_s);
        openEverything(m_project, m_simulation);
        QVERIFY(m_project.setValue(strainer, Value::ClogLitres, 10));
        const auto clog = [&] {
            const QString mixer = fixture(u"bath-mixer"_s);
            if (!m_simulation.setOn(mixer, true))
                return false;
            m_simulation.step(600);
            return m_simulation.setOn(mixer, false)
                    && m_simulation.openShare(strainer) <= CloggedShare;
        };
        QVERIFY(clog());
        m_simulation.setOpen(part(u"BV1"_s), 0, false);
        QList<SimulationEvent> events = everything();
        const auto clogged = std::ranges::find(events, Kind::Clogged, &SimulationEvent::kind);
        QVERIFY(clogged != events.end());
        QCOMPARE(clogged->object, strainer);
        QCOMPARE(std::ranges::count(events, Kind::Clogged, &SimulationEvent::kind), 1);
        QVERIFY(m_simulation.cleanStrainer(strainer));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::StrainerCleaned });

        m_simulation.setOpen(part(u"BV1"_s), 0, true);
        QVERIFY(clog());
        everything();
        QVERIFY(m_project.setValue(strainer, Value::ClogLitres, 100000));
        events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::Unclogged });
        QCOMPARE(events[0].object, strainer);
    }

    void foulingSaysItAll()
    {
        // Above everything on the cold line, so that the riser's dirt gets to it.
        const QString prv = place(u"piston-reducer"_s, { .line = Line::Cold, .index = 0 });
        QVERIFY(!prv.isEmpty());
        QVERIFY(!place(u"plug-1-4"_s, { .host = prv }).isEmpty());
        openEverything(m_project, m_simulation);
        QVERIFY(m_project.setValue(prv, Value::FoulLitres, 10));
        const QString mixer = fixture(u"bath-mixer"_s);
        QVERIFY(m_simulation.setOn(mixer, true));
        m_simulation.step(600);
        QVERIFY(m_simulation.setOn(mixer, false));
        QVERIFY(m_simulation.isFouled(prv));
        QList<SimulationEvent> events = everything();
        const auto fouled = std::ranges::find(events, Kind::Fouled, &SimulationEvent::kind);
        QVERIFY(fouled != events.end());
        QCOMPARE(fouled->object, prv);
        QCOMPARE(std::ranges::count(events, Kind::Fouled, &SimulationEvent::kind), 1);

        QVERIFY(m_project.setValue(prv, Value::FoulLitres, 100000));
        events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::Unfouled });
        QCOMPARE(events[0].object, prv);
    }

    void flushingSaysItAll()
    {
        // Above everything on the cold line, so that the riser's dirt gets to it.
        const QString strainer
                = place(u"self-cleaning-strainer"_s, { .line = Line::Cold, .index = 0 });
        QVERIFY(!strainer.isEmpty());
        QVERIFY(threeOn());
        m_simulation.step(5);
        QVERIFY(m_simulation.caught(strainer) > 0);
        everything();
        QVERIFY(m_simulation.cleanStrainer(strainer));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::StrainerCleaned });
        QCOMPARE(events[0].object, strainer);
    }

    // A new one is clean, and its Replaced line says the fouling's end too.
    void replacingAFouledReducerCleansIt()
    {
        const QString prv = place(u"piston-reducer"_s, { .line = Line::Cold, .index = 0 });
        QVERIFY(!prv.isEmpty());
        QVERIFY(!place(u"plug-1-4"_s, { .host = prv }).isEmpty());
        openEverything(m_project, m_simulation);
        QVERIFY(m_project.setValue(prv, Value::FoulLitres, 10));
        const QString mixer = fixture(u"bath-mixer"_s);
        QVERIFY(m_simulation.setOn(mixer, true));
        m_simulation.step(600);
        QVERIFY(m_simulation.setOn(mixer, false));
        QVERIFY(m_simulation.isFouled(prv));
        QVERIFY(breakPart(m_project.designation(prv)));
        everything();
        QVERIFY(m_simulation.replaceBroken(prv));
        QCOMPARE(m_simulation.fouling(prv), 0.0);
        QVERIFY(!m_simulation.isFouled(prv));
        QVERIFY(!m_simulation.conditions().contains({ Condition::Kind::Fouled, prv }));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::Replaced });
        QCOMPARE(events[0].object, prv);
    }

    // The outlet it leaves open pours, and keeps the bath mixer weak.
    void deletingEndsEverythingOnce()
    {
        QVERIFY(threeOn());
        const PlacedFixture machine = *m_project.fixture(fixture(u"washing-machine"_s));
        const Pipe pipe = pipeTo(machine.id);
        QVERIFY(m_simulation.setFault(machine.id, FixtureFault::BurstHose));
        QCOMPARE(m_simulation.supply(machine.id), Supply::Weak);
        everything();
        QVERIFY(m_project.removeFixture(machine.id));
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::Removed, Kind::PourStarted }));
        QCOMPARE(events[0].object, machine.id);
        QCOMPARE(events[1].object, pipe.outlet.id);

        {
            const ChangeBatch batch(m_project);
            QCOMPARE(m_project.addFixture(machine), machine.id);
            QCOMPARE(m_project.addPipe(pipe), pipe.id);
        }
        events = everything();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::PourEnded, Kind::LeakStarted, Kind::WeakSupply }));
        QCOMPARE(events[1].object, machine.id);
        QCOMPARE(events[2].object, machine.id);
    }

    void aPourHasItsLines()
    {
        m_project.replace(Project(embeddedCatalog()));
        const QString valve = place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        QVERIFY(!valve.isEmpty());
        everything();
        QVERIFY(m_simulation.setOpen(valve, 0, true));
        QCOMPARE(m_simulation.pours().size(), 1);
        const double flow = m_simulation.pours().first().flow;
        QVERIFY(m_simulation.setOpen(valve, 0, false));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::ValveOpened, Kind::PourStarted, Kind::ValveShut,
                               Kind::PourEnded }));
        QCOMPARE(events[1].object, valve);
        QCOMPARE(events[1].outlet, 0);
        QVERIFY(flow > 0);
        QCOMPARE(events[1].flow, flow);
        QCOMPARE(events[3].object, valve);
    }

    void aTrickleIsNoPour()
    {
        m_project.replace(Project(embeddedCatalog()));
        const QString valve = place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        QVERIFY(m_project.setValue(valve, Value::Loss, 1000));
        QVERIFY(m_project.setValue(riserId(Line::Cold), Value::DayPressure, 0.0001));
        everything();
        QVERIFY(m_simulation.setOpen(valve, 0, true));
        QCOMPARE(m_simulation.leaks().size(), 1);
        QVERIFY(m_simulation.leaks().first().flow < MinShownFlow);
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::ValveOpened });
        QVERIFY(m_project.setValue(riserId(Line::Cold), Value::DayPressure, 4));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::PourStarted });
    }

    void aPourNamesItsOutlet()
    {
        openEverything(m_project, m_simulation);
        const QString section = part(u"M2"_s);
        const Pipe pipe = pipeTo(fixture(u"washing-machine"_s));
        QCOMPARE(pipe.outlet, (PortRef{ section, u"outlet-2"_s }));
        everything();
        QVERIFY(m_project.removePipe(pipe.id));
        QCOMPARE(m_project.addPipe(pipe), pipe.id);
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::PourStarted, Kind::PourEnded }));
        for (const SimulationEvent &event : events) {
            QCOMPARE(event.object, section);
            QCOMPARE(event.outlet, 2);
        }
    }

    // Only the port it pours from is another one.
    void aFlippedPartPoursOn()
    {
        m_project.replace(Project(embeddedCatalog()));
        const QString strainer = place(u"y-strainer"_s, { .line = Line::Cold, .index = 0 });
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::PourStarted });
        PlacedPart flipped = *m_project.part(strainer);
        flipped.flipped = true;
        QVERIFY(m_project.updatePart(flipped));
        QCOMPARE(m_simulation.pours().first().port, u"in"_s);
        QCOMPARE(kindsOf(everything()), QList<Kind>());
    }

    // It still pours from its lower end once its side is closed, so its line comes when that ends.
    void aTeeThatPoursTwiceStopsOnce()
    {
        m_project.replace(Project(embeddedCatalog()));
        const QString valve = place(u"ball-valve"_s, { .line = Line::Cold, .index = 0 });
        const QString tee = place(u"tee"_s, { .line = Line::Cold, .index = 1 });
        everything();
        QVERIFY(m_simulation.setOpen(valve, 0, true));
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::ValveOpened, Kind::PourStarted, Kind::PourStarted }));
        QCOMPARE(labelsOf(events), (QStringList{ u"BV1"_s, u"T1"_s, u"T1"_s }));
        QVERIFY(!place(u"plug-1-2"_s, { .host = tee }).isEmpty());
        QCOMPARE(kindsOf(everything()), QList<Kind>());

        QVERIFY(m_project.removePart(m_project.sidePart(tee)->id));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::PourStarted });
        QVERIFY(m_simulation.setOpen(valve, 0, false));
        events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::ValveShut, Kind::PourEnded }));
        QCOMPARE(events[1].object, tee);
    }

    void backflowBothWays()
    {
        QVERIFY(m_project.removePart(part(u"CV1"_s)));
        openEverything(m_project, m_simulation);
        QVERIFY(m_simulation.setPressureDrop(true));
        everything();
        const QString mixer = fixture(u"kitchen-mixer"_s);
        QVERIFY(m_simulation.setOn(mixer, true));
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events),
                 (QList<Kind>{ Kind::SwitchedOn, Kind::BackflowStarted, Kind::WeakSupply }));
        QCOMPARE(events[1].object, riserId(Line::Cold));
        QVERIFY(m_simulation.setOn(mixer, false));
        events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::KnockedOff, Kind::BackflowEnded }));
        QCOMPARE(events[1].object, riserId(Line::Cold));
    }

    // The line of what the user did says that a weak fixture is over; the others' ends are theirs.
    void switchingOffEndsAWeakSupply()
    {
        openEverything(m_project, m_simulation);
        const QString dishwasher = fixture(u"dishwasher"_s);
        QVERIFY(m_project.setValue(dishwasher, Value::MinPressure, 6));
        QVERIFY(m_simulation.setOn(dishwasher, true));
        everything();
        QVERIFY(m_simulation.setOn(dishwasher, false));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::KnockedOff });

        // Without water nothing knocks.
        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, false));
        QVERIFY(m_simulation.setOn(dishwasher, true));
        QCOMPARE(kindsOf(everything()),
                 (QList<Kind>{ Kind::ValveShut, Kind::SwitchedOn, Kind::NoWater }));
        QVERIFY(m_simulation.setOn(dishwasher, false));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::SwitchedOff });
        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, true));

        const QString cistern = fixture(u"toilet-cistern"_s);
        QVERIFY(m_project.setValue(cistern, Value::MinPressure, 6));
        everything();
        QVERIFY(m_simulation.setOn(cistern, true));
        m_simulation.step(600);
        QCOMPARE(kindsOf(everything()),
                 (QList<Kind>{ Kind::Flushed, Kind::WeakSupply, Kind::TankFull }));
    }

    void anotherMinimumMakesAndEndsAWeakSupply()
    {
        openEverything(m_project, m_simulation);
        const QString dishwasher = fixture(u"dishwasher"_s);
        QVERIFY(m_simulation.setOn(dishwasher, true));
        everything();
        QVERIFY(m_project.setValue(dishwasher, Value::MinPressure, 5));
        QVERIFY(m_project.setValue(dishwasher, Value::MinPressure, 6)); // weak already
        QVERIFY(m_project.setValue(dishwasher, Value::MinPressure, 1));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::WeakSupply, Kind::SupplyBack }));
        QCOMPARE(events[0].limit, 5.0);
        QVERIFY(events[0].bar < 5);
        QCOMPARE(events[1].bar, m_simulation.pressure(dishwasher, u"cold"_s));
    }

    void pluggingEndsWhatTheFixturesHad()
    {
        QVERIFY(threeOn());
        const QString machine = fixture(u"washing-machine"_s);
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        QVERIFY(m_simulation.setTestMode(true));
        everything();
        QVERIFY(m_simulation.plugOutlets());
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::OutletsPlugged, Kind::LeakEnded }));
        QCOMPARE(events[1].object, machine);
        QVERIFY(m_simulation.setTestMode(false)); // all off, the hose still burst
        events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::TestModeOff, Kind::LeakStarted }));
        QCOMPARE(events[1].object, machine);
    }

    // It has two reasons to leak, and stops leaking only when both are gone.
    void aJointThatLeaksTwiceStopsOnce()
    {
        openEverything(m_project, m_simulation);
        const QString key = part(u"F1"_s) + u'|' + part(u"WM1"_s);
        const QHash<QString, JointChoice> choices = m_project.jointChoices();
        everything();
        QVERIFY(sealWithGaskets(key));
        QVERIFY(m_project.setValue(key, Value::RatedPressure, 2.5));
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::LeakStarted, Kind::LeakStarted }));
        QCOMPARE(events[0].object, key);
        QCOMPARE(events[0].leak, LeakKind::Joint);
        QCOMPARE(events[0].cause.sealing, SealingFault::GasketOnThread);
        QCOMPARE(events[1].object, key);
        QCOMPARE(events[1].leak, LeakKind::JointDamage);
        QCOMPARE(events[1].cause.fitting, u"union"_s); // the first of two rated 10
        QCOMPARE(events[1].cause.broke.value_or(Break{}).rated, 2.5);

        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, false));
        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, true));
        QCOMPARE(kindsOf(everything()),
                 (QList<Kind>{ Kind::ValveShut, Kind::LeakEnded, Kind::ValveOpened,
                               Kind::LeakStarted, Kind::LeakStarted }));

        m_project.restoreJointChoices(choices); // sealed right, its union still broken
        QCOMPARE(kindsOf(everything()), QList<Kind>());
        QVERIFY(m_simulation.replaceBroken(key));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::Replaced });
    }

    // Another chain of fittings is whole, which has a line of its own while a wrong seal leaks on.
    void anotherWayMendsAJoint()
    {
        openEverything(m_project, m_simulation);
        const QString key = part(u"F1"_s) + u'|' + part(u"WM1"_s);
        QVERIFY(sealWithGaskets(key));
        QVERIFY(m_project.setValue(key, Value::RatedPressure, 2.5));
        const QHash<QString, JointChoice> broken = m_project.jointChoices();
        everything();
        QVERIFY(m_project.setJointChoice(key, { FittingWay::Extension, {} }));
        QCOMPARE(kindsOf(everything()), QList<Kind>{ Kind::LeakEnded });

        QVERIFY(sealWithGaskets(key));
        const QHash<QString, JointChoice> whole = m_project.jointChoices();
        m_project.restoreJointChoices(broken);
        everything();
        m_project.restoreJointChoices(whole);
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::Mended });
        QCOMPARE(events[0].object, key);
    }

    void aLeakingJointTakenApart()
    {
        openEverything(m_project, m_simulation);
        const PlacedPart meter = *m_project.part(part(u"WM1"_s));
        const Spot spot = m_project.spot(meter.id).value_or(Spot{});
        const QString key = part(u"F1"_s) + u'|' + meter.id;
        QVERIFY(sealWithGaskets(key));
        const QHash<QString, JointChoice> choices = m_project.jointChoices();
        everything();
        QVERIFY(m_project.removePart(meter.id));
        QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::Removed });
        QCOMPARE(events[0].object, key);
        {
            const ChangeBatch batch(m_project); // as undo puts it back
            QCOMPARE(m_project.addPart(meter, spot), meter.id);
            m_project.restoreJointChoices(choices);
        }
        events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::LeakStarted });
        QCOMPARE(events[0].object, key);
    }

    // Broken and wet it leaks, broken and dry it has a line of its own; so do their ends.
    void aPipeOfAnotherSystemIsWhole()
    {
        openEverything(m_project, m_simulation);
        const Pipe pipe = pipeTo(fixture(u"washing-machine"_s));
        QVERIFY(m_project.setValue(pipe.id, Value::RatedPressure, 2.5));
        QList<SimulationEvent> events = everything();
        QCOMPARE(events.last().kind, Kind::LeakStarted);
        QCOMPARE(events.last().leak, LeakKind::PipeDamage);
        QCOMPARE(events.last().object, pipe.id);
        const Break broke = events.last().cause.broke.value_or(Break{});
        QCOMPARE(broke.rated, 2.5);

        const Pipe broken = *m_project.pipe(pipe.id);
        Pipe other = broken;
        other.system = u"pex-16"_s;
        other.values = {};
        QVERIFY(m_project.updatePipe(other));
        QVERIFY(m_project.updatePipe(broken));
        events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::LeakEnded, Kind::LeakStarted }));
        QCOMPARE(events[1].cause.broke, broke);

        QVERIFY(m_simulation.setOpen(pipe.outlet.id, 2, false));
        everything();
        QVERIFY(m_project.updatePipe(other));
        QVERIFY(m_project.updatePipe(broken));
        events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::Mended, Kind::Broke }));
        QCOMPARE(events[0].object, pipe.id);
        QCOMPARE(events[1].bar, broke.at);
        QCOMPARE(events[1].limit, 2.5);
    }

    // The old pipe leaks and the new one breaks as it is put in: its own numbers have a line.
    void aBrokenPipeForOneThatBreaks()
    {
        openEverything(m_project, m_simulation);
        const Pipe pipe = pipeTo(fixture(u"washing-machine"_s));
        QVERIFY(m_project.setValue(pipe.id, Value::RatedPressure, 2.5));
        everything();
        Pipe other = *m_project.pipe(pipe.id);
        other.system = u"pex-16"_s;
        other.values = { { Value::RatedPressure, 2 } };
        QVERIFY(m_project.updatePipe(other));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), QList<Kind>{ Kind::LeakStarted });
        QCOMPARE(events[0].cause.broke.value_or(Break{}).rated, 2.0);
    }

    void anAlarmGoesWithItsController()
    {
        QVERIFY(guard());
        const PlacedPart controller = *m_project.controller();
        QVERIFY(m_simulation.setFault(fixture(u"washing-machine"_s), FixtureFault::Drip));
        m_simulation.step(600);
        QCOMPARE(m_simulation.alarmState(), AlarmState::Shut);
        everything();
        QVERIFY(m_project.removePart(controller.id));
        QCOMPARE(m_project.addPart(controller, {}), controller.id);
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::Removed, Kind::AlarmRaised }));
        QCOMPARE(events[0].object, controller.id);
        QCOMPARE(events[1].object, controller.id);
    }

    // The water stays where it fell: only the sensor's own place counts.
    void aSensorIsDryAwayFromTheWater()
    {
        QVERIFY(guard());
        const QString machine = fixture(u"washing-machine"_s);
        const QString sensor = part(u"LS1"_s);
        const double x = m_project.fixture(machine)->x;
        QVERIFY(m_simulation.setFault(machine, FixtureFault::BurstHose));
        m_simulation.step(20);
        everything();
        QVERIFY(m_project.moveFixture(machine, x - 5));
        QCOMPARE(kindsOf(everything()), QList<Kind>());
        QVERIFY(m_project.movePart(sensor, { .x = 1000 }));
        QVERIFY(m_project.movePart(sensor, { .x = 510 }));
        QVERIFY(m_project.removePart(sensor));
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::SensorDry, Kind::SensorWet, Kind::Removed }));
        QCOMPARE(events[2].object, sensor);
    }

    void replaceEndsNoProblem()
    {
        QVERIFY(guard());
        QVERIFY(threeOn());
        QVERIFY(m_simulation.setFault(fixture(u"washing-machine"_s), FixtureFault::BurstHose));
        m_simulation.step(20);
        everything();
        m_project.replace(tutorialUnit());
        QCOMPARE(kindsOf(everything()), QList<Kind>());
        m_simulation.reset();
        QCOMPARE(kindsOf(everything()), QList<Kind>());
    }

    // The new unit's own problems are its log's first lines.
    void aNewUnitStartsWithItsOwn()
    {
        Project unit(embeddedCatalog());
        QVERIFY(!unit.addPart(partFromType(*unit.catalog().part(u"tee"_s)), { .line = Line::Hot })
                         .isEmpty());
        QVERIFY(m_simulation.setOpen(part(u"BV1"_s), 0, true));
        everything();
        m_project.replace(unit);
        const QList<SimulationEvent> events = everything();
        QCOMPARE(kindsOf(events), (QList<Kind>{ Kind::PourStarted, Kind::PourStarted }));
        QCOMPARE(events[0].time, 0.0);
    }

private:
    // What was logged since the last call, without the problems (LeakStarted and the kinds after
    // it), so that a list here is whole whatever problems its actions cause.
    QList<SimulationEvent> taken()
    {
        QList<SimulationEvent> events;
        for (const QList<QVariant> &arguments : std::as_const(m_spy)) {
            const auto event = arguments.first().value<SimulationEvent>();
            if (event.kind < Kind::LeakStarted)
                events << event;
        }
        m_spy.clear();
        return events;
    }
    // What the spy caught, problems too, which it then forgets.
    static QList<SimulationEvent> eventsOf(QSignalSpy &spy)
    {
        QList<SimulationEvent> events;
        for (const QList<QVariant> &arguments : std::as_const(spy))
            events << arguments.first().value<SimulationEvent>();
        spy.clear();
        return events;
    }
    QList<SimulationEvent> everything() { return eventsOf(m_spy); }
    QStringList labelsOf(const QList<SimulationEvent> &events) const
    {
        QStringList names;
        for (const SimulationEvent &event : events)
            names << nameOf(event.object);
        return names;
    }
    Pipe pipeTo(const QString &fixtureId) const // its cold one
    {
        return *m_project.pipeOn({ fixtureId, u"cold"_s });
    }
    QString part(const QString &designation) const { return partNamed(m_project, designation); }
    QString fixture(const QString &type) const { return fixtureOf(m_project, type); }
    // A part's designation, a fixture's type, "" for no object.
    QString nameOf(const QString &object) const
    {
        const PlacedFixture *placed = m_project.fixture(object);
        return placed ? placed->type : m_project.designation(object);
    }
    QStringList namesOf(const QStringList &objects) const
    {
        QStringList names;
        for (const QString &object : objects)
            names << nameOf(object);
        return names;
    }
    QString place(const QString &type, const Spot &spot)
    {
        return m_project.addPart(partFromType(*m_project.catalog().part(type)), spot);
    }
    bool mopAll() { return m_simulation.mop(Board::FloorLeft, Board::FloorRight); }

    // Every valve open and three fixtures on.
    bool threeOn()
    {
        openEverything(m_project, m_simulation);
        return std::ranges::all_of(
                QStringList{ u"bath-mixer"_s, u"washing-machine"_s, u"dishwasher"_s },
                [this](const QString &type) { return m_simulation.setOn(fixture(type), true); });
    }
    // Broken above the rating it had, then rated as before.
    bool breakPart(const QString &name)
    {
        openEverything(m_project, m_simulation);
        const QString id = part(name);
        return m_project.setValue(id, Value::RatedPressure, 2.5) && m_simulation.breakOf(id)
                && m_project.setValue(id, Value::RatedPressure, 10);
    }

    // A leak controller, and a sensor by the washing machine; every valve open.
    bool guard()
    {
        const bool placed = !place(u"leak-controller"_s, {}).isEmpty()
                && !place(u"floor-sensor"_s, { .x = 510 }).isEmpty();
        openEverything(m_project, m_simulation);
        taken();
        return placed;
    }
    bool flood()
    {
        const bool set
                = m_simulation.setFault(fixture(u"washing-machine"_s), FixtureFault::BurstHose);
        taken();
        return set;
    }
    bool dry()
    {
        return m_simulation.setFault(fixture(u"washing-machine"_s), FixtureFault::None) && mopAll();
    }
    // The alarm has shut the valves, and the floor is dry again.
    bool alarmOver()
    {
        if (!guard() || !flood())
            return false;
        m_simulation.step(60);
        return m_simulation.alarmState() == AlarmState::Shut && dry();
    }

    bool bareTee() { return m_project.removePart(m_project.sidePart(part(u"T3"_s))->id); }
    bool bareOutlet()
    {
        for (const Pipe &pipe : m_project.pipes()) {
            if (pipe.outlet == PortRef{ part(u"M3"_s), u"outlet-2"_s })
                return m_project.removePipe(QString(pipe.id));
        }
        return false;
    }
    // The hot line ready for the pump on T3, as the tutorial prepares it, with holds of a minute.
    bool readyToPump()
    {
        const QString meter = part(u"WM2"_s);
        const QString reducer = part(u"PRV2"_s);
        const QString tee = part(u"T4"_s);
        bool ready = bareTee() && m_project.removePart(meter)
                && m_project.removePart(m_project.sidePart(reducer)->id)
                && m_project.removePart(m_project.sidePart(tee)->id)
                && !place(u"plug-1-4"_s, { .host = reducer }).isEmpty()
                && !place(u"plug-1-2"_s, { .host = tee }).isEmpty()
                && m_project.setValue(pressureTestId(), Value::HoldMinutes, 1);
        const QString section = part(u"M3"_s);
        for (int outlet = 1; m_simulation.hasValve(section, outlet); ++outlet)
            ready = m_simulation.setOpen(section, outlet, true) && ready;
        return ready && m_simulation.setTestMode(true)
                && m_simulation.attachPump({ part(u"T3"_s), u"side"_s })
                && m_simulation.plugOutlets() && m_simulation.testChecks().ready();
    }
    bool strokes(int count)
    {
        for (int stroke = 0; stroke < count; ++stroke) {
            if (!m_simulation.stroke())
                return false;
        }
        return true;
    }
    bool releases(int count)
    {
        for (int release = 0; release < count; ++release) {
            if (!m_simulation.release())
                return false;
        }
        return true;
    }
    // From the first stroke to the result.
    bool runTest()
    {
        while (m_simulation.testStage() != TestStage::Holding) {
            if (!m_simulation.stroke())
                return false;
        }
        m_simulation.step(60);
        while (m_simulation.testStage() == TestStage::Lowering) {
            if (!m_simulation.release())
                return false;
        }
        m_simulation.step(60);
        return m_simulation.testStage() == TestStage::Done;
    }
    bool sealWithGaskets(const QString &key)
    {
        const std::optional<Joint> joint = m_project.joint(key);
        return joint
                && m_project.setJointChoice(
                        key, { joint->way, QStringList(joint->seals.size(), u"gasket"_s) });
    }

    Project m_project{ embeddedCatalog() };
    Simulation m_simulation{ m_project };
    QSignalSpy m_spy{ &m_simulation, &Simulation::logged };
};

QTEST_APPLESS_MAIN(TstEventLog)
#include "tst_eventlog.moc"
