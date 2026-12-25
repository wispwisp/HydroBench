// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/schematictext.h"

#include "app/readings.h"
#include "core/catalog.h"

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

QString catalogName(const QString &name)
{
    return QCoreApplication::translate("Catalog", name.toUtf8().constData());
}

QString numberList(const Project &project, const QStringList &fixtures)
{
    const QStringList order = fixturesLeftToRight(project);
    QStringList numbers;
    for (const QString &id : fixtures)
        numbers << QString::number(order.indexOf(id) + 1);
    return numbers.join(u", "_s);
}

QString crossedFeedText(const Project &project, const SchematicWarning &warning)
{
    const QList<PortSpec> &ports
            = project.catalog().fixture(project.fixture(warning.object)->type)->ports;
    const bool mixer = std::any_of(ports.cbegin(), ports.cend(),
                                   [](const PortSpec &port) { return port.name == u"hot"_s; });
    const QString name = schematicFixtureName(project, warning.object);
    if (!mixer)
        return QCoreApplication::translate("Schematic", "%1: fed from the hot line").arg(name);
    if (warning.port == u"hot"_s) {
        return QCoreApplication::translate("Schematic", "%1: hot inlet fed from the cold line")
                .arg(name);
    }
    return QCoreApplication::translate("Schematic", "%1: cold inlet fed from the hot line")
            .arg(name);
}

QString noFeedText(const Project &project, const SchematicWarning &warning)
{
    const QString name = schematicFixtureName(project, warning.object);
    if (warning.port == u"hot"_s)
        return QCoreApplication::translate("Schematic", "%1: no hot feed").arg(name);
    if (warning.port == u"cold"_s)
        return QCoreApplication::translate("Schematic", "%1: no cold feed").arg(name);
    return QCoreApplication::translate("Schematic", "%1: no feed").arg(name);
}

QString backflowText(const Project &project, const SchematicWarning &warning)
{
    const QString text = warning.fixtures.size() == 1
            ? QCoreApplication::translate("Schematic",
                                          "%1: no check valve; water can flow back into the "
                                          "riser through fixture %2")
            : QCoreApplication::translate("Schematic",
                                          "%1: no check valve; water can flow back into the "
                                          "riser through fixtures %2");
    return text.arg(lineName(warning.object == riserId(Line::Hot) ? Line::Hot : Line::Cold),
                    numberList(project, warning.fixtures));
}

} // namespace

QString riserName(Line line)
{
    return line == Line::Cold ? QCoreApplication::translate("Schematic", "Cold riser")
                              : QCoreApplication::translate("Schematic", "Hot riser");
}

QString lineName(Line line)
{
    return line == Line::Cold ? QCoreApplication::translate("Schematic", "Cold line")
                              : QCoreApplication::translate("Schematic", "Hot line");
}

QString partName(const Project &project, const QString &id)
{
    const PlacedPart *part = project.part(id);
    if (!part)
        return {};
    const PartType &type = *project.catalog().part(part->type);
    const QString name = catalogName(type.name);
    return type.setPoint ? u"%1, %2"_s.arg(name, pressureText(part->setPoint)) : name;
}

QString schematicFixtureName(const Project &project, const QString &id)
{
    const PlacedFixture *fixture = project.fixture(id);
    if (!fixture)
        return {};
    return u"%1 (%2)"_s.arg(catalogName(project.catalog().fixture(fixture->type)->name))
            .arg(fixturesLeftToRight(project).indexOf(id) + 1);
}

QString warningText(const Project &project, const SchematicWarning &warning)
{
    using Kind = SchematicWarning::Kind;
    switch (warning.kind) {
    case Kind::NoStrainer:
        return QCoreApplication::translate("Schematic", "%1: no strainer before the meter")
                .arg(project.designation(warning.object));
    case Kind::NoCheckValve:
        return QCoreApplication::translate("Schematic", "%1: no check valve after the meter")
                .arg(project.designation(warning.object));
    case Kind::Reversed:
        return QCoreApplication::translate("Schematic", "%1: fitted against the flow")
                .arg(project.designation(warning.object));
    case Kind::NoReducer:
        return QCoreApplication::translate("Schematic", "%1: no pressure reducer")
                .arg(lineName(warning.object == riserId(Line::Hot) ? Line::Hot : Line::Cold));
    case Kind::NoFeed:
        return noFeedText(project, warning);
    case Kind::Backflow:
        return backflowText(project, warning);
    case Kind::CrossedFeed:
        return crossedFeedText(project, warning);
    case Kind::DirtReachesReducer:
        return QCoreApplication::translate(
                       "Schematic", "%1: dirt reaches the piston reducer, no strainer before it")
                .arg(project.designation(warning.object));
    }
    return {};
}

QString noWarningsText()
{
    return QCoreApplication::translate("Schematic", "No warnings");
}
