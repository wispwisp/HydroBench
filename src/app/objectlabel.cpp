// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/objectlabel.h"

#include "core/catalog.h"

#include <QCoreApplication>

#include <algorithm>
#include <optional>
#include <utility>

using namespace Qt::StringLiterals;

QStringList fixturesLeftToRight(const Project &project)
{
    QList<PlacedFixture> fixtures = project.fixtures();
    std::ranges::sort(fixtures, {}, &PlacedFixture::x);
    QStringList ids;
    for (const PlacedFixture &fixture : std::as_const(fixtures))
        ids << fixture.id;
    return ids;
}

ObjectLabel jointLabel(const Project &project, const Joint &joint)
{
    const auto side = [&](const QString &id) {
        return id == riserId(joint.line) ? id : project.designation(id);
    };
    return { .kind = ObjectLabel::Kind::Joint, .name = side(joint.a), .other = side(joint.b) };
}

ObjectLabel objectLabel(const Project &project, const QString &object)
{
    using Kind = ObjectLabel::Kind;
    if (project.part(object))
        return { .kind = Kind::Part, .name = project.designation(object) };
    if (const PlacedFixture *fixture = project.fixture(object))
        return { .kind = Kind::Fixture,
                 .name = fixture->type,
                 .number = project.fixtureNumber(object) };
    if (const Pipe *pipe = project.pipe(object)) {
        const ObjectLabel fixture = objectLabel(project, pipe->inlet.id);
        return { .kind = Kind::Pipe,
                 .name = fixture.name,
                 .number = fixture.number,
                 .line = project.pipeLine(object) };
    }
    for (const Line line : { Line::Cold, Line::Hot }) {
        if (object == riserId(line))
            return { .kind = Kind::Riser, .line = line };
    }
    if (const std::optional<Joint> joint = project.joint(object))
        return jointLabel(project, *joint);
    return {};
}

QString sideName(const QString &side)
{
    if (side == riserId(Line::Cold))
        return QCoreApplication::translate("Conditions", "cold riser");
    if (side == riserId(Line::Hot))
        return QCoreApplication::translate("Conditions", "hot riser");
    return side;
}

QString objectName(const Catalog &catalog, const ObjectLabel &label)
{
    using Kind = ObjectLabel::Kind;
    switch (label.kind) {
    case Kind::None:
        return {};
    case Kind::Part:
        return label.name;
    case Kind::Fixture: {
        const FixtureType *type = catalog.fixture(label.name);
        if (!type)
            return {};
        const QString name
                = QCoreApplication::translate("Catalog", type->name.toUtf8().constData());
        return label.number == 0 ? name : u"%1 %2"_s.arg(name).arg(label.number);
    }
    case Kind::Pipe: {
        const QString fixture = pipeFixtureName(catalog, label);
        return label.line == Line::Cold
                ? QCoreApplication::translate("Conditions", "pipe to %1, cold").arg(fixture)
                : QCoreApplication::translate("Conditions", "pipe to %1, hot").arg(fixture);
    }
    case Kind::Joint:
        return QCoreApplication::translate("Conditions", "joint %1 – %2")
                .arg(sideName(label.name), sideName(label.other));
    case Kind::Riser:
        return sideName(riserId(label.line));
    }
    return {};
}

QString pipeFixtureName(const Catalog &catalog, const ObjectLabel &pipe)
{
    return objectName(
            catalog,
            { .kind = ObjectLabel::Kind::Fixture, .name = pipe.name, .number = pipe.number });
}
