// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/conditiontext.h"

#include "app/objectlabel.h"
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

QString faultText(const QString &fixture, FixtureFault fault)
{
    switch (fault) {
    case FixtureFault::None:
        return {};
    case FixtureFault::BurstHose:
        return QCoreApplication::translate("Conditions", "%1: burst hose").arg(fixture);
    case FixtureFault::Drip:
        return QCoreApplication::translate("Conditions", "%1 drips").arg(fixture);
    }
    return {};
}

// Both numbers are what it broke at. A joint names its weakest fitting. A pipe has sentences of its
// own, so that each language agrees its words with the pipe.
QString damageText(const Catalog &catalog, const ObjectLabel &label, const Break &broke,
                   const QString &fitting)
{
    const QString at = pressureText(broke.at);
    const QString rated = pressureText(broke.rated);
    if (label.kind == ObjectLabel::Kind::Joint) {
        return QCoreApplication::translate("Conditions",
                                           "Joint %1 – %2 leaks: %3 damaged at %4, rated %5")
                .arg(sideName(label.name), sideName(label.other), fittingName(catalog, fitting), at,
                     rated);
    }
    if (label.kind == ObjectLabel::Kind::Pipe) {
        const QString fixture = pipeFixtureName(catalog, label);
        return label.line == Line::Cold
                ? QCoreApplication::translate("Conditions",
                                              "Pipe to %1, cold leaks: damaged at %2, rated %3")
                          .arg(fixture, at, rated)
                : QCoreApplication::translate("Conditions",
                                              "Pipe to %1, hot leaks: damaged at %2, rated %3")
                          .arg(fixture, at, rated);
    }
    return QCoreApplication::translate("Conditions", "%1 leaks: damaged at %2, rated %3")
            .arg(objectName(catalog, label), at, rated);
}

QString leakText(const Project &project, const Simulation &simulation, const QString &key)
{
    const QList<Leak> leaks = simulation.leaks();
    const auto leak = std::ranges::find(leaks, key, &Leak::key);
    if (leak == leaks.end())
        return {};
    return ::leakText(project, simulation, *leak);
}

QStringList designations(const Project &project, const QStringList &parts)
{
    QStringList names;
    for (const QString &id : parts)
        names << project.designation(id);
    return names;
}
} // namespace

QString leakText(const Project &project, const Simulation &simulation, const Leak &leak)
{
    return leakText(project.catalog(), objectLabel(project, leak.id), leak.kind,
                    simulation.causeOf(leak));
}

QString leakText(const Catalog &catalog, const ObjectLabel &label, LeakKind kind,
                 const LeakCause &cause)
{
    switch (kind) {
    case LeakKind::Pour: // never a condition
        return {};
    case LeakKind::Joint:
        return QCoreApplication::translate("Conditions", "Joint %1 – %2 leaks: %3")
                .arg(sideName(label.name), sideName(label.other), reason(cause.sealing));
    case LeakKind::Fault:
        return faultText(objectName(catalog, label), cause.fault);
    case LeakKind::JointDamage:
    case LeakKind::PipeDamage:
    case LeakKind::Damage:
        return cause.broke ? damageText(catalog, label, *cause.broke, cause.fitting) : QString();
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
    return objectName(project.catalog(), objectLabel(project, object));
}

QString fixtureName(const Project &project, const QString &id)
{
    return project.fixture(id) ? objectName(project, id) : QString();
}

QString conditionText(const Project &project, const Simulation &simulation,
                      const Condition &condition)
{
    switch (condition.kind) {
    case Condition::Kind::Leak:
        return leakText(project, simulation, condition.key);
    case Condition::Kind::WetSensor:
        return wetText(project.designation(condition.key));
    case Condition::Kind::Alarm:
        return alarmText(project.designation(condition.key));
    case Condition::Kind::ValvesShut: {
        // Without a motorized valve nothing was shut: the alarm is all there is to say.
        const QStringList valves = simulation.motorizedValves();
        if (valves.isEmpty())
            return alarmText(project.designation(condition.key));
        return valvesShutText(project.designation(condition.key), designations(project, valves));
    }
    case Condition::Kind::NightPressure:
        return nightText(project.value(riserId(Line::Cold), EngineeringValue::NightPressure),
                         project.value(riserId(Line::Hot), EngineeringValue::NightPressure));
    case Condition::Kind::PressureDrop:
        return dropText(project.value(riserId(Line::Cold), EngineeringValue::DropPressure));
    case Condition::Kind::Backflow:
        return backflowText(condition.key == riserId(Line::Cold) ? Line::Cold : Line::Hot);
    case Condition::Kind::Clogged: {
        const PlacedPart *part = project.part(condition.key);
        const PartType *type = part ? project.catalog().part(part->type) : nullptr;
        if (!type)
            return {};
        switch (type->mesh) {
        case Mesh::Cleanable:
        case Mesh::Flushable:
            return cloggedText(project.designation(condition.key));
        case Mesh::Sealed:
            if (simulation.catcher(Line::Cold) != condition.key
                && simulation.catcher(Line::Hot) != condition.key)
                return cloggedText(project.designation(condition.key));
            return QCoreApplication::translate(
                           "Conditions", "%1 is clogged: no strainer above it catches the dirt")
                    .arg(project.designation(condition.key));
        case Mesh::None:
            return {};
        }
        return {};
    }
    case Condition::Kind::Fouled:
        return fouledText(project.designation(condition.key));
    }
    return {};
}

QString wetText(const QString &sensor)
{
    return QCoreApplication::translate("Conditions", "%1 is wet").arg(sensor);
}

QString alarmText(const QString &controller)
{
    return QCoreApplication::translate("Conditions", "%1: leak alarm").arg(controller);
}

QString valvesShutText(const QString &controller, const QStringList &valves)
{
    return QCoreApplication::translate("Conditions", "%1 has shut %2")
            .arg(controller, valves.join(u", "_s));
}

QString nightText(double coldBar, double hotBar)
{
    const QString cold = pressureText(coldBar);
    const QString hot = pressureText(hotBar);
    if (cold == hot)
        return QCoreApplication::translate("Conditions", "Night pressure: the risers are at %1")
                .arg(cold);
    return QCoreApplication::translate("Conditions",
                                       "Night pressure: the cold riser is at %1, the hot one at %2")
            .arg(cold, hot);
}

QString dropText(double coldBar)
{
    return QCoreApplication::translate("Conditions", "Pressure drop: the cold riser is at %1")
            .arg(pressureText(coldBar));
}

QString backflowText(Line line)
{
    return line == Line::Cold
            ? QCoreApplication::translate("Conditions", "Water flows back into the cold riser")
            : QCoreApplication::translate("Conditions", "Water flows back into the hot riser");
}

QString cloggedText(const QString &part)
{
    return QCoreApplication::translate("Conditions", "%1 is clogged").arg(part);
}

QString fouledText(const QString &part)
{
    return QCoreApplication::translate(
                   "Conditions", "%1 no longer holds its setting: dirt from the riser got into it")
            .arg(part);
}

QString reopenedText(const Project &project, const QStringList &valves, const QString &controllerId)
{
    return reopenedText(project.designation(controllerId), designations(project, valves));
}

QString reopenedText(const QString &controller, const QStringList &valves)
{
    if (valves.isEmpty())
        return {};
    return QCoreApplication::translate("Conditions", "%1 opened %2")
            .arg(controller, valves.join(u", "_s));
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
    QHash<QString, ObjectLabel> labels{ { knock.fixture, objectLabel(project, knock.fixture) } };
    for (const LineKnock &hit : knock.lines)
        labels.insert(hit.arrestor, objectLabel(project, hit.arrestor));
    return knockText(project.catalog(), labels, knock);
}

QString knockText(const Catalog &catalog, const QHash<QString, ObjectLabel> &labels,
                  const Knock &knock)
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
                           .arg(text, objectName(catalog, labels.value(hit.arrestor)));
        lines << text;
    }
    return QCoreApplication::translate("Conditions", "%1 shut off: water hammer, %2")
            .arg(objectName(catalog, labels.value(knock.fixture)), lines.join(u"; "_s));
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
