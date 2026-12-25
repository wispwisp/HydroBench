// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/pressuretesttext.h"

#include "app/conditiontext.h"
#include "core/pressuretest.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>

using namespace Qt::StringLiterals;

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
            .arg(items.join(u"; "_s));
}

// A Cleanable mesh holding dirt with water still at it: its cap can't come off yet.
bool strainerNeedsTheWaterOff(const Project &project, const Simulation &simulation,
                              const QString &id)
{
    const PlacedPart *part = project.part(id);
    return part && project.catalog().part(part->type)->mesh == Mesh::Cleanable
            && simulation.caught(id) > 0 && !simulation.isWaterOff(id);
}

// Whether a motorized valve that guards the test is shut and a reset would open it.
bool resetWouldOpenAGuard(const Simulation &simulation)
{
    const QStringList ids = simulation.valvesToReopen();
    return std::any_of(ids.begin(), ids.end(), [&](const QString &id) {
        return !simulation.isOpen(id) && simulation.guardsTest(id);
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
    case Kind::EditValue:
    case Kind::Undo:
    case Kind::Redo:
    case Kind::DetachPump:
    case Kind::Replace:
        return simulation.holdsPressure()
                ? QCoreApplication::translate("PressureTest", "Release the pressure first")
                : QString();
    case Kind::SetValve:
        return simulation.holdsPressure() && action.on
                        && simulation.guardsTest(action.id, action.valveOutlet)
                ? QCoreApplication::translate("PressureTest", "Release the pressure first")
                : QString();
    case Kind::ResetController:
        return simulation.holdsPressure() && resetWouldOpenAGuard(simulation)
                ? QCoreApplication::translate("PressureTest", "Release the pressure first")
                : QString();
    case Kind::Stroke: {
        const TestChecks checks = simulation.testChecks();
        return checks.ready() ? QString() : notReady(checks);
    }
    case Kind::CleanStrainer:
        return strainerNeedsTheWaterOff(project, simulation, action.id)
                ? QCoreApplication::translate("PressureTest", "Shut the water above %1 first")
                          .arg(project.designation(action.id))
                : QString();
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
    case Kind::PressureTest:
    case Kind::PlugOutlets:
    case Kind::AttachPump:
    case Kind::Release:
    case Kind::New:
    case Kind::Open:
    case Kind::Save:
    case Kind::Speed:
        return {};
    }
    return {};
}

QString sectionName(const Project &project, const TestSection &section, Line line)
{
    if (section.above.isEmpty() && section.below.isEmpty())
        return line == Line::Cold ? QCoreApplication::translate("PressureTest", "the cold line")
                                  : QCoreApplication::translate("PressureTest", "the hot line");
    if (section.above.isEmpty())
        return QCoreApplication::translate("PressureTest", "above %1")
                .arg(project.designation(section.below));
    if (section.below.isEmpty())
        return QCoreApplication::translate("PressureTest", "below %1")
                .arg(project.designation(section.above));
    return QCoreApplication::translate("PressureTest", "%1 to %2")
            .arg(project.designation(section.above), project.designation(section.below));
}

QString testPipeName(const Project &project, const QString &pipeId)
{
    const Pipe *pipe = project.pipe(pipeId);
    if (!pipe)
        return {};
    return QCoreApplication::translate("PressureTest", "pipe to %1")
            .arg(fixtureName(project, pipe->inlet.id));
}

QString testDoneText(Line line, bool passed)
{
    if (line == Line::Cold)
        return passed ? QCoreApplication::translate("PressureTest",
                                                    "Pressure test on the cold line: passed")
                      : QCoreApplication::translate("PressureTest",
                                                    "Pressure test on the cold line: failed");
    return passed
            ? QCoreApplication::translate("PressureTest", "Pressure test on the hot line: passed")
            : QCoreApplication::translate("PressureTest", "Pressure test on the hot line: failed");
}
