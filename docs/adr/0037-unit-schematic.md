# 0037. Unit schematic

- **Status:** Accepted
- **Date:** 2026-12-24

## Context

F18 ([design](../superpowers/specs/2026-12-24-f18-unit-schematic-design.md))
draws the unit from the risers to the fixtures in symbols after ГОСТ
21.205-2016, names the classic mistakes of a sanitary unit, and exports one A4
page. It is the design only: valves count as open, and nothing of the water,
breaks or leaks plays a part. Electricity's single-line diagram
([ADR 0007](0007-porting-from-electricity.md)) traces a wiring graph to find its
branches; HydroBench's lines are ordered lists.

## Decision

**The trace is the project's own lists.** A line's parts, their side parts, its
manifold sections and end, and the pipes to the fixtures already say the way
from riser to fixture, so no trace structure is built and Electricity's
`diagramwalk` is not ported.

**The warnings are core data** (`hydrocore`, `schematic.h`):
`schematicWarnings(const Project &)` returns a kind, the object, the inlet and,
for backflow, the fixtures. The app words them.

| Kind | Rule | Object |
|---|---|---|
| NoStrainer | a meter (`counts`) with no part with a cleanable mesh above it on its line | the meter |
| NoCheckValve | a meter with no check valve (`oneWay`) below it on its line | the meter |
| Reversed | a directional part fitted against the flow | the part |
| NoReducer | a line with a part or a manifold on it and no part with a set point | the riser |
| NoFeed | a fixture inlet with no pipe; one warning for the fixture when all are empty | the fixture |
| Backflow | a line with no check valve, while some fixture is fed from both lines | the riser |
| CrossedFeed | a pipe from a cold outlet to a hot inlet, or from a hot outlet to a cold one | the fixture |

Only the line's own parts count, never side parts or the manifold. NoCheckValve
and Backflow count only check valves fitted with the flow: a flipped one passes
water only toward the riser, so it stops neither and is Reversed. A reducer is
not a check valve. NoCheckValve and Backflow overlap on purpose: a cold line
with a meter and no check valve gets both, as the meter counts backwards and
the neighbours' hot water can come out of the cold riser. A check valve
anywhere on the line stops Backflow, only one below the meter clears
NoCheckValve. The order is the drawing's: the cold line's parts top to bottom,
the cold line's own warnings, the hot line's the same way, then the fixtures
left to right, numbered as on the printout.

**The catalog names each part type's symbol** in a `symbol` key of
`parts.json`, amending [ADR 0013](0013-component-catalog.md). An unknown name is
a load error. A line part without the key is drawn as a box with its labels
(`Symbol::None`); the leak controller and the sensors aren't drawn because they
are not on the lines.

**One painter routine in mm.** `SchematicDrawing` lays the schematic out in
millimetres, texts measured in the language shown, and paints it with one
`QPainter` routine that the window and the page share; only the colours differ.
Side parts carry their designation only, under the symbol; line parts, manifold
sections and the end carry the designation in bold and the name. The manifold
sections' labels sit above the bar, the end's are stacked to its right. A
reversed symbol is mirrored along the pipe, so it points up the line. Each pipe
to a fixture has a lane of its own.

**A window of its own**, View → Unit schematic, owned by the main window, not a
dock. At the default 1280 × 800 a bottom dock is about 260 px tall, too short
for a drawing about as tall as it is wide, and a tab beside the canvas would
hide the canvas and the tutorial's rings. The window follows every project
change, the language and the theme. It lists the warnings at its own font size
in the theme's warning colour above the drawing, which is centred both ways and
drawn at most twice its true size. It is not open at launch and not remembered.

It takes its opening size from the drawing when first shown: 800 px high and at
least 700 px wide, widened until the drawing fits the height, each within 90 % of
the screen. A longer language thus opens a wider window, not smaller labels.
Later the size is the user's.

The Backflow warning has a text of its own for a single fixture ("through fixture
1"), not a plural form.

**The page** is A4 with 15 mm margins, black on white whatever the theme. The
warnings are at the top at 9 pt, in red (the screen's amber doesn't read on
white), then the drawing at `min(1, fit)`, then F17's title block in the
lower-right corner; PDF and PNG go through F17's writers
([ADR 0036](0036-cabinet-printout.md)). It is portrait or landscape, whichever
prints the drawing larger, portrait on a tie. The tutorial unit's drawing is
160 × 151 mm in English and prints portrait; in Russian (211 mm wide) and
Kazakh (194 mm) it is wider than portrait A4's 180 mm, so those pages turn
landscape.

**Not tutorial actions:** opening and exporting change nothing in the design, so
they don't ask the gate ([ADR 0018](0018-user-actions-and-the-gate.md)), and the
tutorial gets no page.

## Rejected alternatives

- **Horizontal, as a project sheet** — no crossings and landscape, but each
  mixer would appear under both lines, so the two lines would never visibly
  meet where backflow happens.
- **A tab in the bottom dock**, as Electricity's diagram — the labels would be a
  few pixels high at the default window size.
- **A tab beside the canvas** — large, but the canvas disappears while the
  schematic shows.
- **Scene items, as the canvas** — nothing on the schematic is edited, and the
  page would need a print look again.
- **A generated SVG** — the layout needs text measured in the language shown.

## Consequences

- A new part type takes a symbol by data; a new shape of symbol needs a value in
  `Symbol` and its drawing.
- The catalog has no hot-only fixture, so there is no "fed from the cold line"
  text for a whole fixture; adding such a fixture needs one.
- A longer language widens the drawing and, at first show, the window. Changing
  the language after that, or a screen too narrow for it, gives smaller labels
  until the window is resized.
