# 0015. Plumbing model

- **Status:** Accepted
- **Date:** 2026-12-08

## Context

The cabinet editor (F05) lets the user build a sanitary unit by dropping
parts onto a board. Two risers, cold on the left and hot on the right, run
down from the top; the parts hang below them, and manifolds run to the right.
The model lives in `hydrocore` ([ADR 0006](0006-core-and-app-layering.md)), so
the simulation can read it without the GUI. The users are non-experts: the
basic flow must stay simple, and the editor should refuse only what cannot be
built. The catalog it reads is described in
[ADR 0013](0013-component-catalog.md).

## Decision

### Lines are ordered lists

Each line (`Line::Cold`, `Line::Hot`) is a `QList<PlacedPart>`, top to bottom.
Nothing about position is stored: every rectangle and port position is
computed from the lists on demand, so inserting, moving or removing a part
cannot leave a stale coordinate behind.

### Spots

A `Spot` says where a part goes, and each kind of part reads only its own
fields: a line and an index for line parts and manifold sections, a host id
for side parts, an x for floor sensors. An index is counted without the part
being moved, so a move to index `i` always means "so that it ends up at
position `i`", and a drop on the part's own place is an ordinary move.
`placement` and `rectIfPlaced` take the id of the part being moved and take it
(and what it carries) off first, so the scene can preview a drop with the same
code that later performs it.

### Layout rules and the `Board` constants

The constants are in `src/core/board.h`, namespace `Board`, in millimetres.

- A line part's `in` and `out` ports lie on its line's axis (`ColdAxis` 130,
  `HotAxis` 710). The first part's top is at `RiserBottom + JointGap` (70);
  each next top is the previous bottom plus `JointGap` (30). An empty line's
  bottom is `RiserBottom`.
- Nothing of a line may go below `BottomLimit` (1060); a part that would is
  refused with `PastBoardBottom`.
- A manifold starts one gap right of and one gap below its line's bottom, its
  sections and cap follow a gap apart, and it must end by `ColdManifoldLimit`
  (590) or `HotManifoldLimit` (1140). A side part sits one gap from its host's
  `side` port. The leak controller is at (`ControllerX`, `ControllerY`).
  Floor sensors stand on `FloorY`, dropped within the floor band.
  `SideHostReach` is how near a side-part drop must be to a free side port.
- A flipped part is mirrored top to bottom: a port at (x, y) in the picture
  sits at (x, height − y).

### Catalog fields `mount`, `designation` and `setPoint`

F05 adds to every part in `parts.json` a required `mount` (`line`,
`manifold`, `manifold-end`, `side`, `board` or `floor`) saying where the part
goes, and a required `designation` prefix (`BV`, `PRV`, ...). It adds an
optional `setPoint`, in bar, only on the reducer (3). ADRs 0013 and 0014 are
not edited; this ADR records the additions.

The reducer's set point is adjustable from `MinSetPoint` 1.5 to `MaxSetPoint`
6.0 bar in steps of 0.1, defaulting to the catalog's 3.0. The default is
consistent with Valtec's VT.089 passport, which could not be read reliably
when it was checked: the digits of its "Диапазон регулирования, бар" row did
not decode, but a partial factory setting "…,0±0,5 бара" and a table note
"давлении настройки 3 бара" were read
(<https://valtec.ru/document/technical/VT.089-0926.pdf>). **The 1.5–6.0 bar
range is unverified**: it was chosen without a source, and no source has
confirmed it for the reducer in the catalog. If the passport is later read
and gives another range, change the two constants in `catalog.h`.

### What the model refuses

The model refuses only what cannot be built: a part that would run off the
board, a second leak controller, a port that is taken, a unit that has no
place there. It never refuses on order, direction or threads. A ball valve
after a meter, a part fitted against the flow, and a thread that does not
match are all allowed; the checks that explain them belong to later features
and tell the user instead of blocking.

### Side ports, manifold, cap, controller and floor

A tee's or reducer's `side` port carries one side part (gauge, arrestor or
plug). A manifold section hangs off the line's bottom and sections chain left
to right; a cap or an air vent closes the last section's free end, one at
most. The leak controller is a single board part, and floor sensors sit on
the floor line. These follow the same rules (spots, computed geometry, refusal
only of the unbuildable) and are implemented after line parts; this ADR fixes
their geometry, not their code.

## Rejected alternatives

- **Free placement with snapping** — parts would keep stored coordinates that
  could drift from their neighbours, and the user would have to aim at
  connections. Order in a list has one position per part and cannot overlap.
- **A general port network** (any port to any port, as a graph) — the sanitary
  unit is a line with a manifold, not an arbitrary circuit; a graph would make
  the simple flow harder for the user and the model for the reader, and the
  extra freedom has no use in the unit this app builds.

## Consequences

- Moving or deleting a part reflows everything below it, by construction.
- Anything the UI previews uses the model's own `placement` and
  `rectIfPlaced`, so a preview never disagrees with the result.
- The 3 bar factory setting is supported by partial readings of the
  manufacturer's sheet, the VT.089 passport; the 1.5–6.0 bar range stays
  unverified until the passport is read.
- The board's size and the gaps are fixed constants; a larger cabinet means a
  new ADR.
