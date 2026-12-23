// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tutorialtext.h"

#include "app/conditiontext.h"
#include "app/readings.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/tutorial.h"

#include <QCoreApplication>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace {
class TutorialText
{
    Q_DECLARE_TR_FUNCTIONS(TutorialText)
};

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

QString partName(const Project &project, const QString &type)
{
    const PartType *part = project.catalog().part(type);
    return part ? catalogText(part->name) : type;
}

// "BV1" for a reference to a placed part; "" if it names none.
QString designation(const Tutorial &tutorial, const Project &project, const QString &reference)
{
    return project.designation(tutorial.objectId(reference));
}

// A manifold outlet or a fixture inlet, as the properties panel names a pipe's ends.
QString portName(const Project &project, const std::optional<PortRef> &port)
{
    if (!port)
        return {};
    if (project.fixture(port->id)) {
        const QString fixture = fixtureName(project, port->id);
        return port->port == u"hot"
                ? QCoreApplication::translate("PropertiesPanel", "%1, hot").arg(fixture)
                : QCoreApplication::translate("PropertiesPanel", "%1, cold").arg(fixture);
    }
    return QCoreApplication::translate("PropertiesPanel", "%1 outlet %2")
            .arg(project.designation(port->id), port->port.mid(u"outlet-"_s.size()));
}

// The properties panel's entry for the way.
QString wayName(FittingWay way)
{
    switch (way) {
    case FittingWay::Plain:
        return QCoreApplication::translate("PropertiesPanel", "Plain");
    case FittingWay::Union:
        return QCoreApplication::translate("PropertiesPanel", "With a union");
    case FittingWay::Extension:
        return QCoreApplication::translate("PropertiesPanel", "With an extension");
    }
    return {};
}

// The fixture menu's entry for the fault.
QString faultEntry(FixtureFault fault)
{
    switch (fault) {
    case FixtureFault::BurstHose:
        return QCoreApplication::translate("EditorScene", "Burst hose");
    case FixtureFault::Drip:
        return QCoreApplication::translate("EditorScene", "Drip");
    case FixtureFault::None:
        break;
    }
    return QCoreApplication::translate("EditorScene", "None");
}

QString placeText(const Tutorial &tutorial, const Project &project, const TutorialAction &action)
{
    const PartType *type = project.catalog().part(action.part);
    const QString name = partName(project, action.part);
    const bool hot = action.line == Line::Hot;
    switch (type ? type->mount : Mount::Board) {
    case Mount::Line:
        if (!action.after.isEmpty())
            return TutorialText::tr("Drag “%1” from Components to the ringed spot below %2.")
                    .arg(name, designation(tutorial, project, action.after));
        return hot
                ? TutorialText::tr(
                          "Drag “%1” from Components to the ringed spot at the top of the hot "
                          "line.")
                          .arg(name)
                : TutorialText::tr("Drag “%1” from Components to the ringed spot at the top of the "
                                   "cold line.")
                          .arg(name);
    case Mount::Manifold:
        if (!action.after.isEmpty())
            return TutorialText::tr("Drag “%1” from Components to the ringed spot right of %2.")
                    .arg(name, designation(tutorial, project, action.after));
        return hot ? TutorialText::tr(
                             "Drag “%1” from Components to the ringed spot at the foot of the hot "
                             "line.")
                             .arg(name)
                   : TutorialText::tr(
                             "Drag “%1” from Components to the ringed spot at the foot of the "
                             "cold line.")
                             .arg(name);
    case Mount::ManifoldEnd:
        return hot ? TutorialText::tr("Drag “%1” from Components to the free end of the hot "
                                      "manifold.")
                             .arg(name)
                   : TutorialText::tr("Drag “%1” from Components to the free end of the cold "
                                      "manifold.")
                             .arg(name);
    case Mount::Side:
        return TutorialText::tr("Drag “%1” from Components to the side port of %2.")
                .arg(name, designation(tutorial, project, action.host));
    case Mount::Floor:
    case Mount::Board:
        break;
    }
    return TutorialText::tr("Drag “%1” from Components to the ringed spot.").arg(name);
}

QString pipeText(const Tutorial &tutorial, const Project &project, const TutorialAction &action,
                 const EditorState &state)
{
    if (!state.pipeTool)
        return TutorialText::tr("Turn on the %1 tool in the toolbar.")
                .arg(QCoreApplication::translate("MainWindow", "Pipe"));
    const QString inlet = portName(project, tutorial.portRef(action.to));
    if (state.pipeStarted)
        return TutorialText::tr("Now click %1.").arg(inlet);
    return TutorialText::tr("Click %1, then %2.")
            .arg(portName(project, tutorial.portRef(action.from)), inlet);
}

// Selecting the joint first, then the way, then the nut's seal, as the item asks for them.
QString jointText(const Tutorial &tutorial, const Project &project, const TutorialAction &action,
                  const EditorState &state)
{
    const QString key = tutorial.jointKey(action.from, action.to);
    const std::optional<Joint> joint = project.joint(key);
    if (joint && !key.isEmpty() && state.selectedJoint == key) {
        if (action.way && joint->way != *action.way)
            return TutorialText::tr("In Properties, choose %1 under %2.")
                    .arg(wayName(*action.way),
                         QCoreApplication::translate("PropertiesPanel", "Fitting"));
        const auto sealing = std::ranges::find(project.catalog().sealings, action.nutSealing,
                                               &SealingType::id);
        if (sealing != project.catalog().sealings.end())
            return TutorialText::tr("In Properties, choose %1 for the seal under the nut.")
                    .arg(catalogText(sealing->name));
    }
    return TutorialText::tr("Click the joint between %1 and %2.")
            .arg(designation(tutorial, project, action.from),
                 designation(tutorial, project, action.to));
}

QString waitText(TutorialAction::Until until)
{
    using Until = TutorialAction::Until;
    switch (until) {
    case Until::Seconds:
        return TutorialText::tr("Wait: the tutorial lets time pass.");
    case Until::FirstHoldOver:
        return TutorialText::tr("Wait for the test's first half hour to pass.");
    case Until::TestDone:
        return TutorialText::tr("Wait for the test to end.");
    case Until::ControllerShut:
        return TutorialText::tr("Wait for the leak controller to shut the water off.");
    case Until::None:
        break;
    }
    return TutorialText::tr("Wait.");
}
} // namespace

QString tutorialText(const QString &source)
{
    return QCoreApplication::translate("Tutorial", source.toUtf8().constData());
}

QString instructionText(const Tutorial &tutorial, const Project &project,
                        const TutorialAction &action, const EditorState &state)
{
    using Kind = TutorialAction::Kind;
    const auto name
            = [&](const QString &reference) { return designation(tutorial, project, reference); };
    const auto toolbar = [](bool on, const QString &button) {
        return (on ? TutorialText::tr("Turn on %1 in the toolbar.")
                   : TutorialText::tr("Turn off %1 in the toolbar."))
                .arg(button);
    };
    const auto panel = [](const QString &button) {
        return TutorialText::tr("Press %1 in the pressure test panel.").arg(button);
    };
    switch (action.kind) {
    case Kind::Place:
        return placeText(tutorial, project, action);
    case Kind::Remove:
        return TutorialText::tr("Remove %1: right-click it and choose %2.")
                .arg(name(action.target), QCoreApplication::translate("MainWindow", "Delete"));
    case Kind::PlaceFixture: {
        const FixtureType *type = project.catalog().fixture(action.part);
        return TutorialText::tr("Drag “%1” from Components to the ringed spot on the floor.")
                .arg(type ? catalogText(type->name) : action.part);
    }
    case Kind::Pipe:
        return pipeText(tutorial, project, action, state);
    case Kind::Joint:
        return jointText(tutorial, project, action, state);
    case Kind::Valve: {
        const QString id = tutorial.objectId(action.target);
        const QString valve = action.outlet == 0
                ? project.designation(id)
                : QCoreApplication::translate("PropertiesPanel", "%1 outlet %2")
                          .arg(project.designation(id))
                          .arg(action.outlet);
        return (action.on ? TutorialText::tr("Open %1: click its handle.")
                          : TutorialText::tr("Close %1: click its handle."))
                .arg(valve);
    }
    case Kind::Switch: {
        const QString fixture = fixtureName(project, tutorial.objectId(action.target));
        return (action.on ? TutorialText::tr("Turn on %1: click its button.")
                          : TutorialText::tr("Turn off %1: click its button."))
                .arg(fixture);
    }
    case Kind::Fault:
        return TutorialText::tr("Right-click %1 and choose %2 → %3.")
                .arg(fixtureName(project, tutorial.objectId(action.target)),
                     QCoreApplication::translate("EditorScene", "Fault"), faultEntry(action.fault));
    case Kind::Mop:
        return TutorialText::tr("Mop the floor: click the puddle.");
    case Kind::Reset:
        return TutorialText::tr("Reset %1: click it.").arg(name(u"controller"_s));
    case Kind::NightPressure:
        return toolbar(action.on, QCoreApplication::translate("MainWindow", "Night pressure"));
    case Kind::PressureDrop:
        return toolbar(action.on, QCoreApplication::translate("MainWindow", "Pressure drop"));
    case Kind::TestMode:
        return toolbar(action.on, QCoreApplication::translate("MainWindow", "Pressure test"));
    case Kind::Plug:
        return panel(QCoreApplication::translate("PressureTestPanel", "Plug the outlets"));
    case Kind::AttachPump: {
        if (!state.pumpPick)
            return panel(QCoreApplication::translate("PressureTestPanel", "Attach the pump"));
        const std::optional<PortRef> port = tutorial.portRef(action.target);
        return TutorialText::tr("Click the lit port on %1.")
                .arg(port ? project.designation(port->id) : QString());
    }
    case Kind::DetachPump:
        return panel(QCoreApplication::translate("PressureTestPanel", "Take off the pump"));
    case Kind::Stroke:
        return TutorialText::tr("Press %1 until the needle reaches %2.")
                .arg(QCoreApplication::translate("PressureTestPanel", "Pump"),
                     pressureText(action.value));
    case Kind::Release:
        return TutorialText::tr("Press %1 until the needle falls to %2.")
                .arg(QCoreApplication::translate("PressureTestPanel", "Release"),
                     pressureText(action.value));
    case Kind::OpenPartsList:
        return TutorialText::tr("Open the parts list.");
    case Kind::Wait:
        return waitText(action.until);
    }
    return {};
}

QString doneText(bool ending, bool last)
{
    if (last)
        return TutorialText::tr("Done. Save the unit if you like, then press Finish.");
    if (ending)
        return TutorialText::tr(
                "Done. Save the unit if you like, then press Finish, or go on to see what can go "
                "wrong.");
    return TutorialText::tr("Done. Press Next to go on.");
}

QString refusalText(const Refusal &refusal, const QString &instruction, const Catalog &catalog)
{
    using Reason = Refusal::Reason;
    switch (refusal.reason) {
    case Reason::None:
        break;
    case Reason::NotNow:
        return TutorialText::tr("Not now: %1").arg(instruction);
    case Reason::Locked:
        return TutorialText::tr("Not during the tutorial: finish or skip it first.");
    case Reason::Clock:
        return TutorialText::tr(
                "The tutorial runs the clock itself: time moves only while a page waits.");
    case Reason::Waiting:
        return TutorialText::tr("Not while time runs: wait a moment, or press Next.");
    case Reason::WrongPlace:
        return TutorialText::tr("Not there, or not that part: %1").arg(instruction);
    case Reason::WrongSystem: {
        const auto pipe = std::ranges::find(catalog.pipes, refusal.system, &PipeType::id);
        return TutorialText::tr("Choose “%1” in the toolbar first.")
                .arg(pipe != catalog.pipes.end() ? catalogText(pipe->name) : refusal.system);
    }
    }
    return {};
}
