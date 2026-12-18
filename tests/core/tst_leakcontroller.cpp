// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/leakcontroller.h"

#include <QtTest>

#include <limits>

namespace {

constexpr double Infinity = std::numeric_limits<double>::infinity();
constexpr double DriveTime = 10;

LeakController closing()
{
    LeakController controller(DriveTime);
    controller.see(true);
    return controller;
}

LeakController shut()
{
    LeakController controller = closing();
    controller.advance(DriveTime);
    return controller;
}

} // namespace

class TestLeakController : public QObject
{
    Q_OBJECT

private slots:
    void startsWatching()
    {
        LeakController controller(DriveTime);
        QCOMPARE(controller.state(), AlarmState::Watching);
        QCOMPARE(controller.timeLeft(), Infinity);
    }

    void dryChangesNothing()
    {
        LeakController controller(DriveTime);
        QCOMPARE(controller.see(false), AlarmChange::None);
        QCOMPARE(controller.state(), AlarmState::Watching);
    }

    void wetRaisesTheAlarm()
    {
        LeakController controller(DriveTime);
        QCOMPARE(controller.see(true), AlarmChange::Raised);
        QCOMPARE(controller.state(), AlarmState::Closing);
        QCOMPARE(controller.timeLeft(), 10.0);
    }

    void driveEndsShut()
    {
        LeakController controller = closing();
        QCOMPARE(controller.advance(4), AlarmChange::None);
        QCOMPARE(controller.timeLeft(), 6.0);
        QCOMPARE(controller.advance(6), AlarmChange::Shut);
        QCOMPARE(controller.state(), AlarmState::Shut);
        QCOMPARE(controller.timeLeft(), Infinity);
    }

    void alarmLatches()
    {
        LeakController controller = closing();
        QCOMPARE(controller.see(false), AlarmChange::None);
        QCOMPARE(controller.see(true), AlarmChange::None);
        QCOMPARE(controller.state(), AlarmState::Closing);

        controller = shut();
        QCOMPARE(controller.see(false), AlarmChange::None);
        QCOMPARE(controller.see(true), AlarmChange::None);
        QCOMPARE(controller.state(), AlarmState::Shut);
    }

    void runningDriveIsNotRestarted()
    {
        LeakController controller = closing();
        controller.advance(4);
        controller.see(true);
        QCOMPARE(controller.timeLeft(), 6.0);
    }

    void driveTimeCanChange()
    {
        LeakController controller = closing();
        QCOMPARE(controller.driven(), 0.0);
        controller.advance(4);
        QCOMPARE(controller.driven(), 4.0);
        controller.setDriveTime(20);
        QCOMPARE(controller.timeLeft(), 16.0);
        controller.setDriveTime(3); // already past
        QCOMPARE(controller.timeLeft(), 0.0);
        QCOMPARE(controller.state(), AlarmState::Closing);
        QCOMPARE(controller.advance(0), AlarmChange::Shut);
        QCOMPARE(controller.driven(), 0.0);
    }

    void resetNeedsDrySensors()
    {
        LeakController controller = shut();
        QCOMPARE(controller.reset(true), AlarmChange::None);
        QCOMPARE(controller.state(), AlarmState::Shut);
        QCOMPARE(controller.reset(false), AlarmChange::Cleared);
        QCOMPARE(controller.state(), AlarmState::Watching);
    }

    void resetDuringTheDriveCancelsIt()
    {
        LeakController controller = closing();
        QCOMPARE(controller.reset(false), AlarmChange::Cleared);
        QCOMPARE(controller.state(), AlarmState::Watching);
        QCOMPARE(controller.timeLeft(), Infinity);
    }

    void resetWhileWatchingDoesNothing()
    {
        LeakController controller(DriveTime);
        QCOMPARE(controller.reset(false), AlarmChange::None);
        QCOMPARE(controller.reset(true), AlarmChange::None);
        QCOMPARE(controller.state(), AlarmState::Watching);
    }

    void advanceWhileWatchingDoesNothing()
    {
        LeakController controller(DriveTime);
        QCOMPARE(controller.advance(5), AlarmChange::None);
        QCOMPARE(controller.state(), AlarmState::Watching);
        QCOMPARE(controller.timeLeft(), Infinity);
    }

    void wetAfterResetRaisesAgain()
    {
        LeakController controller = shut();
        controller.reset(false);
        QCOMPARE(controller.see(true), AlarmChange::Raised);
        QCOMPARE(controller.state(), AlarmState::Closing);
        QCOMPARE(controller.timeLeft(), 10.0);
    }
};

QTEST_APPLESS_MAIN(TestLeakController)
#include "tst_leakcontroller.moc"
