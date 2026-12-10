// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPointF>
#include <QRectF>

#include <cstdint>
#include <limits>

enum class Exit : std::uint8_t { Up, Down };

struct RouteEnd
{
    QPointF point; // the port
    Exit exit;     // the side the pipe leaves its own obstacle from
};

struct RouteRequest
{
    RouteEnd from;
    RouteEnd to;
};

// One polyline per request, in request order, from from.point to to.point, with only horizontal
// and vertical segments. Earlier requests claim their lanes first, so the same input always gives
// the same routes. No grid row lies below `bottom`. Other pipes pay to run along a port's approach,
// a free port's too: `freePorts` are the ports no request uses. A request with no way through gets
// the straight fallback from, (from.x, to.y), to. Routes are point lists, not QPolygonF: that is a
// Gui type, and hydrocore links only Qt Core.
[[nodiscard]] QList<QList<QPointF>>
routePipes(const QList<QRectF> &obstacles, const QList<RouteRequest> &requests,
           double bottom = std::numeric_limits<double>::infinity(),
           const QList<RouteEnd> &freePorts = {});
