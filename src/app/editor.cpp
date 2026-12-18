// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editor.h"

#include "app/actiongate.h"
#include "app/editcommands.h"
#include "app/pressuretesttext.h"

#include <QUndoStack>

#include <algorithm>

Editor::Editor(Project &project, QUndoStack &undoStack, QObject *parent)
    : QObject(parent)
    , m_project(project)
    , m_undoStack(undoStack)
{
}

void Editor::setActionGate(ActionGate *gate)
{
    m_gate = gate;
}

void Editor::setSimulation(const Simulation *simulation)
{
    m_simulation = simulation;
}

bool Editor::allowed(const UserAction &action)
{
    QString text = m_gate ? m_gate->refusal(action) : QString();
    if (text.isEmpty() && m_simulation)
        text = testRefusal(m_project, *m_simulation, action);
    if (text.isEmpty())
        return true;
    emit hint(text);
    return false;
}

bool Editor::place(const QString &type, const Spot &spot)
{
    if (!allowed({ .kind = UserAction::Kind::PlacePart, .type = type, .spot = spot }))
        return false;
    const Placement result
            = m_project.canMakePartId() ? m_project.placement(type, spot) : Placement::Invalid;
    if (result != Placement::Fits) {
        refuse(result);
        return false;
    }
    m_undoStack.push(
            new AddPartCommand(m_project, partFromType(*m_project.catalog().part(type)), spot));
    return true;
}

bool Editor::move(const QString &id, const Spot &to)
{
    if (!allowed({ .kind = UserAction::Kind::MovePart, .id = id, .spot = to }))
        return false;
    const PlacedPart *part = m_project.part(id);
    const Placement result = part ? m_project.placement(part->type, to, id) : Placement::Invalid;
    if (result != Placement::Fits) {
        refuse(result);
        return false;
    }
    m_undoStack.push(new MovePartCommand(m_project, id, to));
    return true;
}

bool Editor::remove(const QString &id)
{
    if (!allowed({ .kind = UserAction::Kind::DeletePart, .id = id }))
        return false;
    if (!m_project.part(id))
        return false;
    m_undoStack.push(new RemovePartCommand(m_project, id));
    return true;
}

bool Editor::flip(const QString &id)
{
    const PlacedPart *part = m_project.part(id);
    if (!part || !m_project.catalog().part(part->type)->directional)
        return false;
    if (!allowed({ .kind = UserAction::Kind::FlipPart, .id = id }))
        return false;
    PlacedPart after = *part;
    after.flipped = !after.flipped;
    if (!m_project.canUpdate(after)) { // directional, so only a side part off the board
        refuse(Placement::PastBoardBottom);
        return false;
    }
    m_undoStack.push(new UpdatePartCommand(m_project, after));
    return true;
}

bool Editor::setSetPoint(const QString &id, double bar)
{
    const PlacedPart *part = m_project.part(id);
    if (!part || !m_project.catalog().part(part->type)->setPoint || part->setPoint == bar)
        return false;
    if (!allowed({ .kind = UserAction::Kind::EditPart, .id = id }))
        return false;
    PlacedPart after = *part;
    after.setPoint = bar;
    if (!m_project.canUpdate(after))
        return false;
    m_undoStack.push(new UpdatePartCommand(m_project, after));
    return true;
}

bool Editor::setJointWay(const QString &key, FittingWay way)
{
    const std::optional<Joint> joint = m_project.joint(key);
    if (!joint || joint->way == way || !joint->ways.contains(way))
        return false;
    if (!allowed({ .kind = UserAction::Kind::EditJoint, .joint = key }))
        return false;
    m_undoStack.push(new JointChoiceCommand(m_project, key, { way, {} }));
    return true;
}

bool Editor::setSealing(const QString &key, int seal, const QString &sealing)
{
    const std::optional<Joint> joint = m_project.joint(key);
    if (!joint || seal < 0 || seal >= joint->seals.size() || joint->seals[seal].sealing == sealing)
        return false;
    const auto &known = m_project.catalog().sealings;
    if (std::ranges::none_of(known, [&](const SealingType &s) { return s.id == sealing; }))
        return false;
    if (!allowed({ .kind = UserAction::Kind::EditJoint, .joint = key }))
        return false;
    JointChoice after{ joint->way, {}, m_project.ownValues(key) };
    for (const Seal &s : joint->seals)
        after.sealings << s.sealing;
    after.sealings[seal] = sealing;
    m_undoStack.push(new JointChoiceCommand(m_project, key, after));
    return true;
}

bool Editor::placeFixture(const QString &type, double x)
{
    if (!allowed({ .kind = UserAction::Kind::PlaceFixture, .type = type, .spot = { .x = x } }))
        return false;
    const Placement result = m_project.canMakeFixtureId() ? m_project.fixturePlacement(type, x)
                                                          : Placement::Invalid;
    if (result != Placement::Fits) {
        refuse(result);
        return false;
    }
    m_undoStack.push(new AddFixtureCommand(m_project, { {}, type, x }));
    return true;
}

bool Editor::moveFixture(const QString &id, double x)
{
    if (!allowed({ .kind = UserAction::Kind::MoveFixture, .id = id, .spot = { .x = x } }))
        return false;
    const PlacedFixture *fixture = m_project.fixture(id);
    const Placement result
            = fixture ? m_project.fixturePlacement(fixture->type, x, id) : Placement::Invalid;
    if (result != Placement::Fits) {
        refuse(result);
        return false;
    }
    m_undoStack.push(new MoveFixtureCommand(m_project, id, x));
    return true;
}

bool Editor::removeFixture(const QString &id)
{
    if (!allowed({ .kind = UserAction::Kind::DeleteFixture, .id = id }))
        return false;
    if (!m_project.fixture(id))
        return false;
    m_undoStack.push(new RemoveFixtureCommand(m_project, id));
    return true;
}

bool Editor::addPipe(const PortRef &outlet, const PortRef &inlet, const QString &system)
{
    if (!allowed({ .kind = UserAction::Kind::AddPipe,
                   .type = system,
                   .outlet = outlet,
                   .inlet = inlet }))
        return false;
    const PlacedFixture *fixture = m_project.fixture(inlet.id);
    const FixtureType *type = fixture ? m_project.catalog().fixture(fixture->type) : nullptr;
    const Pipe pipe{ {}, outlet, inlet, system, type ? type->pipeLength : 0 };
    const PipeCheck result
            = m_project.canMakePipeId() ? m_project.pipeCheck(pipe) : PipeCheck::Invalid;
    if (result != PipeCheck::Fits) {
        const QString text = pipeHint(result);
        if (!text.isEmpty())
            emit hint(text);
        return false;
    }
    m_undoStack.push(new AddPipeCommand(m_project, pipe));
    return true;
}

bool Editor::removePipe(const QString &id)
{
    if (!allowed({ .kind = UserAction::Kind::DeletePipe, .id = id }))
        return false;
    if (!m_project.pipe(id))
        return false;
    m_undoStack.push(new RemovePipeCommand(m_project, id));
    return true;
}

bool Editor::setPipeSystem(const QString &id, const QString &system)
{
    const Pipe *pipe = m_project.pipe(id);
    if (!pipe || pipe->system == system)
        return false;
    const auto &known = m_project.catalog().pipes;
    if (std::ranges::none_of(known, [&](const PipeType &t) { return t.id == system; }))
        return false;
    if (!allowed({ .kind = UserAction::Kind::EditPipe, .id = id }))
        return false;
    Pipe after = *pipe;
    after.system = system;
    after.values = {}; // the new system's defaults
    m_undoStack.push(new UpdatePipeCommand(m_project, after));
    return true;
}

bool Editor::setPipeLength(const QString &id, double metres)
{
    const Pipe *pipe = m_project.pipe(id);
    const bool lengthOk = metres >= MinPipeLength && metres <= MaxPipeLength; // false for NaN
    if (!pipe || pipe->length == metres || !lengthOk)
        return false;
    if (!allowed({ .kind = UserAction::Kind::EditPipe, .id = id }))
        return false;
    Pipe after = *pipe;
    after.length = metres;
    m_undoStack.push(new UpdatePipeCommand(m_project, after));
    return true;
}

bool Editor::setValue(const QString &object, EngineeringValue value, double x)
{
    if (!m_project.valuesOf(object).contains(value)
        || showsTheSame(value, m_project.value(object, value), x))
        return false;
    EngineeringValues own = m_project.ownValues(object);
    if (showsTheSame(value, m_project.defaultValue(object, value), x))
        own.remove(value);
    else
        own[value] = x;
    if (!m_project.canSetOwnValues(object, own))
        return false;
    if (!allowed({ .kind = UserAction::Kind::EditValue, .id = object }))
        return false;
    m_undoStack.push(new OwnValuesCommand(m_project, object, own));
    return true;
}

bool Editor::undo()
{
    if (!allowed({ .kind = UserAction::Kind::Undo }) || !m_undoStack.canUndo())
        return false;
    m_undoStack.undo();
    return true;
}

bool Editor::redo()
{
    if (!allowed({ .kind = UserAction::Kind::Redo }) || !m_undoStack.canRedo())
        return false;
    m_undoStack.redo();
    return true;
}

void Editor::refuse(Placement reason)
{
    emit hint(placementHint(reason));
}

QString Editor::placementHint(Placement reason)
{
    switch (reason) {
    case Placement::Fits:
        return {};
    case Placement::PastBoardBottom:
        return tr("No room: the line would run past the bottom of the board.");
    case Placement::ManifoldTooWide:
        return tr("No room: the manifold would run into the other line or off the board.");
    case Placement::NoSidePort:
        return tr("Gauges, arrestors and plugs go on a tee or on the reducer's gauge port.");
    case Placement::PortTaken:
        return tr("That port is taken.");
    case Placement::NoManifold:
        return tr("A cap or an air vent closes a manifold's free end. Place a manifold section "
                  "first.");
    case Placement::EndClosed:
        return tr("This manifold's end is already closed.");
    case Placement::SecondController:
        return tr("The unit already has a leak controller.");
    case Placement::OffFloor:
        return tr("Floor sensors go on the floor.");
    case Placement::OnSensor:
        return tr("Another sensor is already there.");
    case Placement::FloorTaken:
        return tr("Something already stands there on the floor.");
    case Placement::Outside:
        return tr("Drop parts onto the cabinet board.");
    case Placement::Invalid:
        return tr("This part can't go there.");
    }
    return {};
}

QString Editor::pipeHint(PipeCheck reason)
{
    switch (reason) {
    case PipeCheck::Fits:
    case PipeCheck::Invalid:
        return {};
    case PipeCheck::OutletTaken:
        return tr("That outlet already has a pipe.");
    case PipeCheck::InletTaken:
        return tr("That inlet already has a pipe.");
    }
    return {};
}

Project &Editor::project() const
{
    return m_project;
}
