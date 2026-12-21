// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/conditiontext.h"

#include "app/readings.h"
#include "core/catalog.h"
#include "core/joints.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace {
QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

// The designation, or the riser, as the properties panel names a joint's side.
QString sideName(const Project &project, const QString &id)
{
    if (id == riserId(Line::Cold))
        return QCoreApplication::translate("Conditions", "cold riser");
    if (id == riserId(Line::Hot))
        return QCoreApplication::translate("Conditions", "hot riser");
    return project.designation(id);
}

QString reason(SealingFault fault)
{
    switch (fault) {
    case SealingFault::None:
        return {};
    case SealingFault::GasketOnThread:
        return QCoreApplication::translate("Conditions", "a gasket on a thread");
    case SealingFault::WindingOnNut:
        return QCoreApplication::translate("Conditions", "winding on a union nut");
    case SealingFault::PtfeOnThreeQuarter:
        return QCoreApplication::translate("Conditions", "PTFE tape alone on ¾″");
    }
    return {};
}

// Named by its sides and the reason of its first wrong seal.
QString jointText(const Project &project, const QString &key)
{
    const std::optional<Joint> joint = project.joint(key);
    if (!joint)
        return {};
    const auto wrong = std::ranges::find_if(joint->seals, [](const Seal &seal) {
        return sealingFault(seal) != SealingFault::None;
    });
    return QCoreApplication::translate("Conditions", "Joint %1 – %2 leaks: %3")
            .arg(sideName(project, joint->a), sideName(project, joint->b),
                 wrong == joint->seals.end() ? QString() : reason(sealingFault(*wrong)));
}

QString faultText(const Project &project, const Simulation &simulation, const QString &fixtureId)
{
    switch (simulation.fault(fixtureId)) {
    case FixtureFault::None:
        return {};
    case FixtureFault::BurstHose:
        return QCoreApplication::translate("Conditions", "%1: burst hose")
                .arg(fixtureName(project, fixtureId));
    case FixtureFault::Drip:
        return QCoreApplication::translate("Conditions", "%1 drips")
                .arg(fixtureName(project, fixtureId));
    }
    return {};
}

// A part's or a pipe's; both numbers are what it broke at. A pipe has sentences of its own, so
// that each language agrees its words with the pipe.
QString damageText(const Project &project, const Simulation &simulation, const QString &object)
{
    const std::optional<Break> broke = simulation.breakOf(object);
    if (!broke)
        return {};
    const QString at = pressureText(broke->at);
    const QString rated = pressureText(broke->rated);
    if (const Pipe *pipe = project.pipe(object)) {
        const QString fixture = fixtureName(project, pipe->inlet.id);
        return project.pipeLine(object) == Line::Cold
                ? QCoreApplication::translate("Conditions",
                                              "Pipe to %1, cold leaks: damaged at %2, rated %3")
                          .arg(fixture, at, rated)
                : QCoreApplication::translate("Conditions",
                                              "Pipe to %1, hot leaks: damaged at %2, rated %3")
                          .arg(fixture, at, rated);
    }
    return QCoreApplication::translate("Conditions", "%1 leaks: damaged at %2, rated %3")
            .arg(project.designation(object), at, rated);
}

// Names the joint's weakest fitting, the first if they are equal.
QString jointDamageText(const Project &project, const Simulation &simulation, const QString &key)
{
    const std::optional<Joint> joint = project.joint(key);
    const std::optional<Break> broke = simulation.breakOf(key);
    if (!joint || !broke)
        return {};
    const auto rating = [&](const LinkedFitting &linked) {
        const auto type
                = std::ranges::find(project.catalog().fittings, linked.fitting, &FittingType::id);
        return type == project.catalog().fittings.end() ? 0.0 : type->ratedPressure;
    };
    const auto weakest = std::ranges::min_element(joint->fittings, {}, rating);
    return QCoreApplication::translate("Conditions",
                                       "Joint %1 – %2 leaks: %3 damaged at %4, rated %5")
            .arg(sideName(project, joint->a), sideName(project, joint->b),
                 weakest == joint->fittings.end()
                         ? QString()
                         : fittingName(project.catalog(), weakest->fitting),
                 pressureText(broke->at), pressureText(broke->rated));
}

QString leakText(const Project &project, const Simulation &simulation, const QString &key)
{
    const QList<Leak> leaks = simulation.leaks();
    const auto leak = std::ranges::find(leaks, key, &Leak::key);
    if (leak == leaks.end())
        return {};
    return ::leakText(project, simulation, *leak);
}

QString alarmText(const Project &project, const QString &controllerId)
{
    return QCoreApplication::translate("Conditions", "%1: leak alarm")
            .arg(project.designation(controllerId));
}

// The valves' designations joined by ", ".
QString valveNames(const Project &project, const QStringList &valves)
{
    QStringList names;
    for (const QString &id : valves)
        names << project.designation(id);
    return names.join(u", "_s);
}
} // namespace

QString leakText(const Project &project, const Simulation &simulation, const Leak &leak)
{
    switch (leak.kind) {
    case LeakKind::Pour: // never a condition
        return {};
    case LeakKind::Joint:
        return jointText(project, leak.id);
    case LeakKind::Fault:
        return faultText(project, simulation, leak.id);
    case LeakKind::JointDamage:
        return jointDamageText(project, simulation, leak.id);
    case LeakKind::PipeDamage:
    case LeakKind::Damage:
        return damageText(project, simulation, leak.id);
    }
    return {};
}

QString fittingName(const Catalog &catalog, const QString &id)
{
    const auto it = std::ranges::find(catalog.fittings, id, &FittingType::id);
    return it == catalog.fittings.end() ? id : catalogText(it->name);
}

QString objectName(const Project &project, const QString &object)
{
    if (const std::optional<Joint> joint = project.joint(object)) {
        return QCoreApplication::translate("Conditions", "joint %1 – %2")
                .arg(sideName(project, joint->a), sideName(project, joint->b));
    }
    if (const Pipe *pipe = project.pipe(object)) {
        const QString fixture = fixtureName(project, pipe->inlet.id);
        return project.pipeLine(object) == Line::Cold
                ? QCoreApplication::translate("Conditions", "pipe to %1, cold").arg(fixture)
                : QCoreApplication::translate("Conditions", "pipe to %1, hot").arg(fixture);
    }
    return project.designation(object);
}

QString fixtureName(const Project &project, const QString &id)
{
    const PlacedFixture *placed = project.fixture(id);
    const FixtureType *type = placed ? project.catalog().fixture(placed->type) : nullptr;
    if (!type)
        return {};
    const QString name = catalogText(type->name);
    const int number = project.fixtureNumber(id);
    return number == 0 ? name : u"%1 %2"_s.arg(name).arg(number);
}

QString conditionText(const Project &project, const Simulation &simulation,
                      const Condition &condition)
{
    switch (condition.kind) {
    case Condition::Kind::Leak:
        return leakText(project, simulation, condition.key);
    case Condition::Kind::WetSensor:
        return QCoreApplication::translate("Conditions", "%1 is wet")
                .arg(project.designation(condition.key));
    case Condition::Kind::Alarm:
        return alarmText(project, condition.key);
    case Condition::Kind::ValvesShut: {
        // Without a motorized valve nothing was shut: the alarm is all there is to say.
        const QStringList valves = simulation.motorizedValves();
        if (valves.isEmpty())
            return alarmText(project, condition.key);
        return QCoreApplication::translate("Conditions", "%1 has shut %2")
                .arg(project.designation(condition.key), valveNames(project, valves));
    }
    case Condition::Kind::NightPressure: {
        const QString cold
                = pressureText(project.value(riserId(Line::Cold), EngineeringValue::NightPressure));
        const QString hot
                = pressureText(project.value(riserId(Line::Hot), EngineeringValue::NightPressure));
        if (cold == hot)
            return QCoreApplication::translate("Conditions", "Night pressure: the risers are at %1")
                    .arg(cold);
        return QCoreApplication::translate(
                       "Conditions", "Night pressure: the cold riser is at %1, the hot one at %2")
                .arg(cold, hot);
    }
    case Condition::Kind::PressureDrop:
        return QCoreApplication::translate("Conditions", "Pressure drop: the cold riser is at %1")
                .arg(pressureText(
                        project.value(riserId(Line::Cold), EngineeringValue::DropPressure)));
    case Condition::Kind::Backflow:
        return condition.key == riserId(Line::Cold)
                ? QCoreApplication::translate("Conditions", "Water flows back into the cold riser")
                : QCoreApplication::translate("Conditions", "Water flows back into the hot riser");
    case Condition::Kind::Clogged: {
        const PlacedPart *part = project.part(condition.key);
        const PartType *type = part ? project.catalog().part(part->type) : nullptr;
        if (!type)
            return {};
        switch (type->mesh) {
        case Mesh::Cleanable:
            return QCoreApplication::translate("Conditions", "%1 is clogged")
                    .arg(project.designation(condition.key));
        case Mesh::Sealed:
            if (simulation.catcher(Line::Cold) != condition.key
                && simulation.catcher(Line::Hot) != condition.key)
                return QCoreApplication::translate("Conditions", "%1 is clogged")
                        .arg(project.designation(condition.key));
            return QCoreApplication::translate(
                           "Conditions", "%1 is clogged: no strainer above it catches the dirt")
                    .arg(project.designation(condition.key));
        case Mesh::None:
            return {};
        }
        return {};
    }
    }
    return {};
}

QString reopenedText(const Project &project, const QStringList &valves, const QString &controllerId)
{
    if (valves.isEmpty())
        return {};
    return QCoreApplication::translate("Conditions", "%1 opened %2")
            .arg(project.designation(controllerId), valveNames(project, valves));
}

QString reopenedText(const Project &project, const Simulation &simulation,
                     const QString &controllerId)
{
    return reopenedText(project, simulation.motorizedValves(), controllerId);
}

QString holdText(const Project &project, const QString &controllerId, const QString &valveId)
{
    return QCoreApplication::translate("Conditions",
                                       "%1 holds %2 shut: dry the wet sensors, then click %1.")
            .arg(project.designation(controllerId), project.designation(valveId));
}

QString stillWetText(const Project &project, const QString &sensorId)
{
    return QCoreApplication::translate("Conditions", "%1 is still wet: click it to mop up.")
            .arg(project.designation(sensorId));
}

QString knockText(const Project &project, const Knock &knock)
{
    if (knock.lines.isEmpty())
        return {};
    QStringList lines;
    for (const LineKnock &hit : knock.lines) {
        const QString peak = pressureText(hit.peak);
        QString text = hit.line == Line::Cold
                ? QCoreApplication::translate("Conditions", "cold line up to %1").arg(peak)
                : QCoreApplication::translate("Conditions", "hot line up to %1").arg(peak);
        if (!hit.arrestor.isEmpty())
            text = QCoreApplication::translate("Conditions", "%1, %2 softened it")
                           .arg(text, project.designation(hit.arrestor));
        lines << text;
    }
    return QCoreApplication::translate("Conditions", "%1 shut off: water hammer, %2")
            .arg(fixtureName(project, knock.fixture), lines.join(u"; "_s));
}

QString brokeAgainText(const Project &project, const Simulation &simulation,
                       const QStringList &objects)
{
    QStringList names;
    for (const QString &object : objects)
        names << objectName(project, object);
    if (objects.size() == 1) {
        const std::optional<Break> broke = simulation.breakOf(objects.first());
        return QCoreApplication::translate("Conditions",
                                           "%1 broke again at %2: lower the pressure first")
                .arg(names.first(), pressureText(broke ? broke->at : 0));
    }
    return QCoreApplication::translate("Conditions", "%1 broke again: lower the pressure first")
            .arg(names.join(u", "_s));
}
