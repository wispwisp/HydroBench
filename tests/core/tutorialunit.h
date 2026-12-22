// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"
#include "core/project.h"
#include "core/projectfile.h"
#include "core/simulation.h"
#include "core/tutorial.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QtLogging>

#include <optional>

// The part with that designation, "" if there is none.
inline QString partNamed(const Project &project, const QString &designation)
{
    for (const QString &id : project.partIds()) {
        if (project.designation(id) == designation)
            return id;
    }
    return {};
}

// The id of the first fixture of that type, "" if there is none.
inline QString fixtureOf(const Project &project, const QString &type)
{
    for (const PlacedFixture &fixture : project.fixtures()) {
        if (fixture.type == type)
            return fixture.id;
    }
    return {};
}

// Every part's valve and every manifold outlet's valve.
inline void openEverything(const Project &project, Simulation &simulation)
{
    for (const QString &id : project.partIds()) {
        simulation.setOpen(id, 0, true);
        for (int outlet = 1; simulation.hasValve(id, outlet); ++outlet)
            simulation.setOpen(id, outlet, true);
    }
}

// The tutorial's finished unit (page 23), built once: page 13's, with the leaking joint between
// PRV2 and T4 given the gasket the page asks for. Replaying the script up to page 23 would take
// seconds in every test process. Each call reads it afresh from its file, so that it shares no
// list with a project a test changed: Project::replace() shares them, and moveFixture(),
// updatePart() and updatePipe() write into them.
inline const Project &tutorialUnit()
{
    using namespace Qt::StringLiterals;
    static const QByteArray file = [] {
        Project scratch(embeddedCatalog());
        Simulation simulation(scratch);
        Tutorial tutorial(embeddedTutorial(), scratch, simulation);
        if (!tutorial.goTo(13))
            qFatal("the tutorial's page 13 doesn't build");
        const QString key = partNamed(scratch, u"PRV2"_s) + u'|' + partNamed(scratch, u"T4"_s);
        const std::optional<Joint> joint = scratch.joint(key);
        if (!joint)
            qFatal("no joint between PRV2 and T4");
        QStringList sealings;
        for (const Seal &seal : joint->seals)
            sealings << (seal.kind == SealKind::Nut ? u"gasket"_s : seal.sealing);
        if (!scratch.setJointChoice(key, { joint->way, sealings }))
            qFatal("the joint between PRV2 and T4 doesn't take a gasket");
        return writeProject(scratch);
    }();
    static Project unit(embeddedCatalog());
    Project fresh(embeddedCatalog());
    if (readProject(file, fresh).status != OpenResult::Status::Opened)
        qFatal("the tutorial's unit doesn't read back");
    unit.replace(fresh);
    return unit;
}
