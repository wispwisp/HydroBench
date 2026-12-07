# 0013. Component catalog

- **Status:** Accepted
- **Date:** 2026-12-07

## Context

The editor offers parts (valves, filters, gauges, tees, manifolds, leak
protection), fixtures, pipes, fittings and sealings that mirror the local
market. Their data and pictures must ship inside the single static executable,
and the simulation (`hydrocore`, no GUI) needs the same data as the UI. The
design is ported from Electricity ([ADR 0007](0007-porting-from-electricity.md)).
Reference values for ratings and fixtures are in
[ADR 0014](0014-plumbing-reference-data.md).

## Decision

### Files

The catalog is five JSON files in `resources/catalog/`, embedded as
`:/catalog/<name>.json` and loaded by `loadCatalog` in `hydrocore`. Each has
`"schemaVersion": 1`; any other version is an error.

- `parts.json`: `parts` with id, name, description, picture, size in
  millimetres, optional `directional`, `ratedPressure`, `loss`, `scale`, and
  `ports` (name, x, y, thread, gender, optional `nut`, `separable`).
- `fixtures.json`: `fixtures` with the same text, size and ports, plus `flow`
  and `minPressure`.
- `connections.json`: `fittings`, `sealings` and `pipes`.
- `palette.json`: `groups` of entries, each naming one part or one fixture and
  a `purpose`. The palette is data, not code.
- `products.json`: brands and series of real products; its rules are added
  with the products loader.

### Rules

- One id space: ids are unique across parts, fixtures, fittings, sealings and
  pipes.
- Every error is collected and reported together; a broken file does not hide
  the others.
- Pictures are drawn upright in millimetres. A part with `in` and `out` has
  `in` on the top edge and `out` on the bottom edge; a side part's single port
  is on its left edge, a `side` port on the right edge. A manifold section has
  `in` on the left, `out` on the right and its outlets on the bottom. A
  fixture's inlets are on the top edge; a mixer's `hot` is left of its `cold`.
- Each port is an SVG element with id `port-<name>` whose bounds contain the
  catalog position.
- Gauges and plugs share pictures with the parts they resemble.
- Pictures are rendered with `QSvgRenderer`; the `imageformats` and
  `iconengines` plugins stay excluded from the static build.
- The embedded catalog is part of the build: `embeddedCatalog()` loads it once
  and calls `qFatal` with every error if it is broken.
- Products rules and the default ratings and losses are recorded here when
  the products loader and the real data are added.

## Rejected alternatives

- **Catalog in code** - data edits would need a rebuild and review of C++;
  JSON is checked by one loader and tests.
- **Files next to the executable** - breaks the single-executable goal and
  lets a broken catalog reach users.
- **One picture per product** - brands and models are text; one generic
  picture per type keeps the art original and the count small.

## Consequences

- Adding an item is a JSON entry, a picture and translations.
- The loader validates structure only; physical sense of the values is
  covered by tests and ADR 0014.
