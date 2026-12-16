// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pressuretesttext.h"

#include "app/conditiontext.h"
#include "core/pressuretest.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>

namespace {
QString notReady(const TestChecks &checks)
{
    QStringList items;
    if (!checks.meters.isEmpty())
        items << QCoreApplication::translate("PressureTest", "swap the meter for the spacer");
    if (!checks.open.isEmpty() || !checks.fitted.isEmpty())
        items << QCoreApplication::translate(
                "PressureTest", "take off the gauges and arrestors and plug the ports");
    if (!checks.openLines.isEmpty())
        items << QCoreApplication::translate("PressureTest", "close the inlet valves");
    if (!checks.plugged)
        items << QCoreApplication::translate("PressureTest", "plug the fixture outlets");
    return QCoreApplication::translate("PressureTest", "Not ready for the test: %1")
            .arg(items.join(u"; "));
}

// Whether a motorized valve that guards the test is shut, so that a reset would open it.
bool resetWouldOpenAGuard(const Project &project, const Simulation &simulation)
{
    if (simulation.alarmState() != AlarmState::Shut)
        return false;
    const QStringList ids = project.partIds();
    return std::any_of(ids.begin(), ids.end(), [&](const QString &id) {
        return simulation.isMotorized(id) && !simulation.isOpen(id) && simulation.guardsTest(id);
    });
}
} // namespace

QString testRefusal(const Project &project, const Simulation &simulation, const UserAction &action)
{
    using Kind = UserAction::Kind;
    switch (action.kind) {
    case Kind::PlacePart:
    case Kind::MovePart:
    case Kind::DeletePart:
    case Kind::FlipPart:
    case Kind::EditPart:
    case Kind::EditJoint:
    case Kind::PlaceFixture:
    case Kind::MoveFixture:
    case Kind::DeleteFixture:
    case Kind::AddPipe:
    case Kind::DeletePipe:
    case Kind::EditPipe:
    case Kind::Undo:
    case Kind::Redo:
    case Kind::DetachPump:
        return simulation.holdsPressure()
                ? QCoreApplication::translate("PressureTest", "Release the pressure first")
                : QString();
    case Kind::SetValve:
        return simulation.holdsPressure() && action.on
                        && simulation.guardsTest(action.id, action.valveOutlet)
                ? QCoreApplication::translate("PressureTest", "Release the pressure first")
                : QString();
    case Kind::ResetController:
        return simulation.holdsPressure() && resetWouldOpenAGuard(project, simulation)
                ? QCoreApplication::translate("PressureTest", "Release the pressure first")
                : QString();
    case Kind::Stroke: {
        const TestChecks checks = simulation.testChecks();
        return checks.ready() ? QString() : notReady(checks);
    }
    case Kind::SwitchFixture:
        return simulation.isPlugged()
                ? QCoreApplication::translate("PressureTest",
                                              "%1 is disconnected for the pressure test")
                          .arg(fixtureName(project, action.id))
                : QString();
    case Kind::SetFault:
    case Kind::Mop:
    case Kind::NightPressure:
    case Kind::PressureDrop:
    case Kind::CleanStrainer:
    case Kind::PressureTest:
    case Kind::PlugOutlets:
    case Kind::AttachPump:
    case Kind::Release:
    case Kind::New:
    case Kind::Open:
    case Kind::Save:
        return {};
    }
    return {};
}
