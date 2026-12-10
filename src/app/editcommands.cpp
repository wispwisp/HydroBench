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
    [[maybe_unused]] const bool removed = m_project.removePart(m_part.id);
    Q_ASSERT(removed);
    m_project.restoreJointChoices(m_choices);
}

void AddPartCommand::redo()
{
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
}

void RemovePartCommand::undo()
{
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
    m_project.restoreJointChoices(m_choices);
}

void RemovePartCommand::redo()
{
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
    [[maybe_unused]] const bool updated = m_project.updatePart(m_before);
    Q_ASSERT(updated);
}

void UpdatePartCommand::redo()
{
    [[maybe_unused]] const bool updated = m_project.updatePart(m_after);
    Q_ASSERT(updated);
}

JointChoiceCommand::JointChoiceCommand(Project &project, QString key, JointChoice after)
    : m_project(project)
    , m_key(std::move(key))
    , m_after(std::move(after))
{
    const std::optional<Joint> joint = m_project.joint(m_key);
    Q_ASSERT(joint);
    m_before.way = joint->way;
    for (const Seal &seal : joint->seals)
        m_before.sealings << seal.sealing;
}

void JointChoiceCommand::undo()
{
    [[maybe_unused]] const bool set = m_project.setJointChoice(m_key, m_before);
    Q_ASSERT(set);
}

void JointChoiceCommand::redo()
{
    [[maybe_unused]] const bool set = m_project.setJointChoice(m_key, m_after);
    Q_ASSERT(set);
}
