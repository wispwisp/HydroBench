// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/leaks.h"

#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <limits>

double puddleWidth(double litres)
{
    return qMin(PuddleSpread * std::sqrt(qMax(litres, 0.0)), MaxPuddleWidth);
}

double litresToReach(double x, double left, double right)
{
    const double distance = std::max({ left - x, x - right, 0.0 });
    if (distance > MaxPuddleWidth / 2)
        return std::numeric_limits<double>::infinity();
    const double spread = 2 * distance / PuddleSpread;
    return qMax(spread * spread, WettingLitres);
}

bool reaches(const Puddle &puddle, double left, double right)
{
    // A time step cut at the reaching moment may fall a rounding short.
    return puddle.litres >= litresToReach(puddle.x, left, right) * (1 - 1e-9);
}

QList<Stretch> stretches(const QList<Puddle> &puddles)
{
    QList<Stretch> wet;
    for (const Puddle &puddle : puddles) {
        if (puddle.litres <= 0)
            continue;
        const double half = puddleWidth(puddle.litres) / 2;
        wet.append({ puddle.x - half, puddle.x + half, puddle.litres });
    }
    std::ranges::sort(wet, {}, &Stretch::left);

    QList<Stretch> joined;
    for (const Stretch &stretch : std::as_const(wet)) {
        if (!joined.isEmpty() && stretch.left <= joined.last().right) {
            joined.last().right = qMax(joined.last().right, stretch.right);
            joined.last().litres += stretch.litres;
        } else {
            joined.append(stretch);
        }
    }
    return joined;
}
