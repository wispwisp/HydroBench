// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/project.h"

#include <QTest>

// QCOMPAREs every list a file holds: both lines' parts, manifolds and ends, the side part of every
// part id, the controller, the sensors and their spots, the fixtures, the pipes, the joint choices,
// the risers' and the pressure test's own values.
inline void compareDesigns(const Project &actual, const Project &expected)
{
    for (const Line line : { Line::Cold, Line::Hot }) {
        QCOMPARE(actual.lineParts(line), expected.lineParts(line));
        QCOMPARE(actual.manifold(line), expected.manifold(line));
        const PlacedPart *end = actual.manifoldEnd(line);
        const PlacedPart *expectedEnd = expected.manifoldEnd(line);
        QCOMPARE(end != nullptr, expectedEnd != nullptr);
        if (end)
            QCOMPARE(*end, *expectedEnd);
    }
    QCOMPARE(actual.partIds(), expected.partIds());
    for (const QString &id : expected.partIds()) {
        const PlacedPart *side = actual.sidePart(id);
        const PlacedPart *expectedSide = expected.sidePart(id);
        QCOMPARE(side != nullptr, expectedSide != nullptr);
        if (side)
            QCOMPARE(*side, *expectedSide);
        QCOMPARE(actual.spot(id), expected.spot(id));
    }
    const PlacedPart *controller = actual.controller();
    QCOMPARE(controller != nullptr, expected.controller() != nullptr);
    if (controller)
        QCOMPARE(*controller, *expected.controller());
    QCOMPARE(actual.sensors(), expected.sensors());
    QCOMPARE(actual.fixtures(), expected.fixtures());
    QCOMPARE(actual.pipes(), expected.pipes());
    QCOMPARE(actual.jointChoices(), expected.jointChoices());
    for (const QString &object : { riserId(Line::Cold), riserId(Line::Hot), pressureTestId() })
        QCOMPARE(actual.ownValues(object), expected.ownValues(object));
}
