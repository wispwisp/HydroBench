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
        QTest::newRow("strainer cleaned")
                << Action([this] { return threeOn(); })
                << Action([this] { return m_simulation.cleanStrainer(part(u"F1"_s)); })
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
