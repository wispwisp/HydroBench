// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/schematic.h"

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

using Kind = SchematicWarning::Kind;

// The line's own parts and riser; side parts and the manifold never count.
void warnLine(const Project &project, Line line, const QStringList &fedByBoth,
              QList<SchematicWarning> &warnings)
{
    const QList<PlacedPart> &parts = project.lineParts(line);
    const auto typeOf = [&](const PlacedPart &part) { return project.catalog().part(part.type); };
    // A check valve fitted against the flow passes water only toward the riser: it checks nothing.
    const auto checks
            = [&](const PlacedPart &part) { return typeOf(part)->oneWay && !part.flipped; };
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const PlacedPart &part = parts.at(i);
        const PartType &type = *typeOf(part);
        // Dirt reaches a part with no mesh above it, the rule the simulation fouls it by.
        const bool meshAbove
                = std::any_of(parts.cbegin(), parts.cbegin() + i, [&](const PlacedPart &above) {
                      return typeOf(above)->mesh != Mesh::None;
                  });
        if (type.fouls && !meshAbove)
            warnings << SchematicWarning{ Kind::DirtReachesReducer, part.id };
        if (type.counts) {
            const bool strained
                    = std::any_of(parts.cbegin(), parts.cbegin() + i, [&](const PlacedPart &above) {
                          const Mesh mesh = typeOf(above)->mesh;
                          return mesh == Mesh::Cleanable || mesh == Mesh::Flushable;
                      });
            if (!strained)
                warnings << SchematicWarning{ Kind::NoStrainer, part.id };
            if (std::none_of(parts.cbegin() + i + 1, parts.cend(), checks))
                warnings << SchematicWarning{ Kind::NoCheckValve, part.id };
        }
        if (type.directional && part.flipped)
            warnings << SchematicWarning{ Kind::Reversed, part.id };
    }
    const bool reduced = std::any_of(parts.cbegin(), parts.cend(), [&](const PlacedPart &part) {
        return typeOf(part)->setPoint.has_value();
    });
    if (!reduced && !(parts.isEmpty() && project.manifold(line).isEmpty()))
        warnings << SchematicWarning{ Kind::NoReducer, riserId(line) };
    if (!fedByBoth.isEmpty() && std::none_of(parts.cbegin(), parts.cend(), checks))
        warnings << SchematicWarning{ Kind::Backflow, riserId(line), {}, fedByBoth };
}

void warnFixture(const Project &project, const QString &id, QList<SchematicWarning> &warnings)
{
    const QList<PortSpec> &ports = project.catalog().fixture(project.fixture(id)->type)->ports;
    QStringList empty, crossed;
    for (const PortSpec &port : ports) {
        const Pipe *pipe = project.pipeOn({ id, port.name });
        if (!pipe)
            empty << port.name;
        else if ((project.pipeLine(pipe->id) == Line::Hot) != (port.name == u"hot"_s))
            crossed << port.name;
    }
    if (empty.size() == ports.size())
        warnings << SchematicWarning{ Kind::NoFeed, id };
    else
        for (const QString &port : std::as_const(empty))
            warnings << SchematicWarning{ Kind::NoFeed, id, port };
    for (const QString &port : std::as_const(crossed))
        warnings << SchematicWarning{ Kind::CrossedFeed, id, port };
}

bool fedFromBothLines(const Project &project, const QString &fixture)
{
    bool cold = false, hot = false;
    for (const Pipe &pipe : project.pipes()) {
        if (pipe.inlet.id != fixture)
            continue;
        (project.pipeLine(pipe.id) == Line::Cold ? cold : hot) = true;
    }
    return cold && hot;
}

} // namespace

QList<SchematicWarning> schematicWarnings(const Project &project)
{
    const QStringList fixtures = fixturesLeftToRight(project);
    QStringList fedByBoth;
    for (const QString &id : fixtures) {
        if (fedFromBothLines(project, id))
            fedByBoth << id;
    }
    QList<SchematicWarning> warnings;
    for (const Line line : { Line::Cold, Line::Hot })
        warnLine(project, line, fedByBoth, warnings);
    for (const QString &id : fixtures)
        warnFixture(project, id, warnings);
    return warnings;
}
