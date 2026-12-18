// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editcommands.h"

AddPartCommand::AddPartCommand(Project &project, PlacedPart part, Spot spot)
    : m_project(project)
    , m_part(std::move(part))
    , m_spot(std::move(spot))
    , m_choices(project.jointChoices())
{
}

QString AddPartCommand::partId() const
{
    return m_part.id;
}

void AddPartCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool removed = m_project.removePart(m_part.id);
    Q_ASSERT(removed);
    m_project.restoreJointChoices(m_choices);
}

void AddPartCommand::redo()
{
    const ChangeBatch batch(m_project);
    // The first redo gets a fresh id; later ones re-add under it.
    m_part.id = m_project.addPart(m_part, m_spot);
    Q_ASSERT(!m_part.id.isEmpty());
}

RemovePartCommand::RemovePartCommand(Project &project, const QString &id)
    : m_project(project)
    , m_choices(project.jointChoices())
{
    const PlacedPart *part = project.part(id);
    const std::optional<Spot> spot = project.spot(id);
    Q_ASSERT(part && spot);
    m_part = *part;
    m_spot = *spot;
    if (const PlacedPart *side = project.sidePart(id))
        m_side = *side;
    const PartType *type = project.catalog().part(m_part.type);
    // The cap goes with the line's last section.
    if (type->mount == Mount::Manifold && project.manifold(m_spot.line).size() == 1) {
        if (const PlacedPart *cap = project.manifoldEnd(m_spot.line))
            m_cap = *cap;
    }
    if (type->mount == Mount::Manifold) {
        for (const Pipe &pipe : project.pipes()) {
            if (pipe.outlet.id == id)
                m_pipes << pipe;
        }
    }
}

void RemovePartCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] QString id = m_project.addPart(m_part, m_spot);
    Q_ASSERT(id == m_part.id);
    if (!m_side.id.isEmpty()) {
        id = m_project.addPart(m_side, { .host = m_part.id });
        Q_ASSERT(id == m_side.id);
    }
    if (!m_cap.id.isEmpty()) {
        id = m_project.addPart(m_cap, { .line = m_spot.line });
        Q_ASSERT(id == m_cap.id);
    }
    for (const Pipe &pipe : m_pipes) {
        id = m_project.addPipe(pipe);
        Q_ASSERT(id == pipe.id);
    }
    m_project.restoreJointChoices(m_choices);
}

void RemovePartCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool removed = m_project.removePart(m_part.id);
    Q_ASSERT(removed);
}

MovePartCommand::MovePartCommand(Project &project, const QString &id, Spot to)
    : m_project(project)
    , m_id(id)
    , m_to(std::move(to))
    , m_choices(project.jointChoices())
{
    const std::optional<Spot> from = project.spot(id);
    Q_ASSERT(from);
    m_from = *from;
    if (project.catalog().part(project.part(id)->type)->mount == Mount::Manifold) {
        if (const PlacedPart *cap = project.manifoldEnd(m_from.line))
            m_cap = *cap;
    }
}

void MovePartCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool moved = m_project.movePart(m_id, m_from);
    Q_ASSERT(moved);
    // Moving the last section away dropped the cap; the section is back, so the cap returns.
    if (!m_cap.id.isEmpty() && !m_project.part(m_cap.id)) {
        [[maybe_unused]] const QString id = m_project.addPart(m_cap, { .line = m_from.line });
        Q_ASSERT(id == m_cap.id);
    }
    m_project.restoreJointChoices(m_choices);
}

void MovePartCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool moved = m_project.movePart(m_id, m_to);
    Q_ASSERT(moved);
}

UpdatePartCommand::UpdatePartCommand(Project &project, PlacedPart after)
    : m_project(project)
    , m_after(std::move(after))
{
    const PlacedPart *part = project.part(m_after.id);
    Q_ASSERT(part);
    m_before = *part;
}

void UpdatePartCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool updated = m_project.updatePart(m_before);
    Q_ASSERT(updated);
}

void UpdatePartCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool updated = m_project.updatePart(m_after);
    Q_ASSERT(updated);
}

JointChoiceCommand::JointChoiceCommand(Project &project, QString key, JointChoice after)
    : m_project(project)
    , m_key(std::move(key))
    , m_after(std::move(after))
    , m_before(project.jointChoices())
{
}

void JointChoiceCommand::undo()
{
    const ChangeBatch batch(m_project);
    m_project.restoreJointChoices(m_before);
}

void JointChoiceCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool set = m_project.setJointChoice(m_key, m_after);
    Q_ASSERT(set);
}

AddFixtureCommand::AddFixtureCommand(Project &project, PlacedFixture fixture)
    : m_project(project)
    , m_fixture(std::move(fixture))
{
}

QString AddFixtureCommand::fixtureId() const
{
    return m_fixture.id;
}

void AddFixtureCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool removed = m_project.removeFixture(m_fixture.id);
    Q_ASSERT(removed);
}

void AddFixtureCommand::redo()
{
    const ChangeBatch batch(m_project);
    // The first redo gets a fresh id; later ones re-add under it.
    m_fixture.id = m_project.addFixture(m_fixture);
    Q_ASSERT(!m_fixture.id.isEmpty());
}

MoveFixtureCommand::MoveFixtureCommand(Project &project, const QString &id, double x)
    : m_project(project)
    , m_id(id)
    , m_to(x)
{
    const PlacedFixture *fixture = project.fixture(id);
    Q_ASSERT(fixture);
    m_from = fixture->x;
}

void MoveFixtureCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool moved = m_project.moveFixture(m_id, m_from);
    Q_ASSERT(moved);
}

void MoveFixtureCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool moved = m_project.moveFixture(m_id, m_to);
    Q_ASSERT(moved);
}

RemoveFixtureCommand::RemoveFixtureCommand(Project &project, const QString &id)
    : m_project(project)
{
    const PlacedFixture *fixture = project.fixture(id);
    Q_ASSERT(fixture);
    m_fixture = *fixture;
    for (const Pipe &pipe : project.pipes()) {
        if (pipe.inlet.id == id)
            m_pipes << pipe;
    }
}

void RemoveFixtureCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] QString id = m_project.addFixture(m_fixture);
    Q_ASSERT(id == m_fixture.id);
    for (const Pipe &pipe : m_pipes) {
        id = m_project.addPipe(pipe);
        Q_ASSERT(id == pipe.id);
    }
}

void RemoveFixtureCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool removed = m_project.removeFixture(m_fixture.id);
    Q_ASSERT(removed);
}

AddPipeCommand::AddPipeCommand(Project &project, Pipe pipe)
    : m_project(project)
    , m_pipe(std::move(pipe))
{
}

QString AddPipeCommand::pipeId() const
{
    return m_pipe.id;
}

void AddPipeCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool removed = m_project.removePipe(m_pipe.id);
    Q_ASSERT(removed);
}

void AddPipeCommand::redo()
{
    const ChangeBatch batch(m_project);
    // The first redo gets a fresh id; later ones re-add under it.
    m_pipe.id = m_project.addPipe(m_pipe);
    Q_ASSERT(!m_pipe.id.isEmpty());
}

RemovePipeCommand::RemovePipeCommand(Project &project, const QString &id)
    : m_project(project)
{
    const Pipe *pipe = project.pipe(id);
    Q_ASSERT(pipe);
    m_pipe = *pipe;
}

void RemovePipeCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const QString id = m_project.addPipe(m_pipe);
    Q_ASSERT(id == m_pipe.id);
}

void RemovePipeCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool removed = m_project.removePipe(m_pipe.id);
    Q_ASSERT(removed);
}

UpdatePipeCommand::UpdatePipeCommand(Project &project, Pipe after)
    : m_project(project)
    , m_after(std::move(after))
{
    const Pipe *pipe = project.pipe(m_after.id);
    Q_ASSERT(pipe);
    m_before = *pipe;
}

void UpdatePipeCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool updated = m_project.updatePipe(m_before);
    Q_ASSERT(updated);
}

void UpdatePipeCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool updated = m_project.updatePipe(m_after);
    Q_ASSERT(updated);
}

OwnValuesCommand::OwnValuesCommand(Project &project, QString object, EngineeringValues after)
    : m_project(project)
    , m_object(std::move(object))
    , m_before(project.ownValues(m_object))
    , m_after(std::move(after))
{
}

void OwnValuesCommand::undo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool set = m_project.setOwnValues(m_object, m_before);
    Q_ASSERT(set);
}

void OwnValuesCommand::redo()
{
    const ChangeBatch batch(m_project);
    [[maybe_unused]] const bool set = m_project.setOwnValues(m_object, m_after);
    Q_ASSERT(set);
}
