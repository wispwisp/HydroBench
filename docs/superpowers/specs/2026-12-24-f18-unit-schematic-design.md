# F18: unit schematic (design)

Date: 2026-12-24 · Roadmap: [F18](../../roadmap.md#f18-unit-schematic).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Outputs"
(generated schematic: CIS-style plumbing symbols, warnings, PDF/PNG export).
Builds on:
- [ADR 0006](../../adr/0006-core-and-app-layering.md): the trace and the
  warnings in `hydrocore`, the drawing and the texts in the app;
- [ADR 0011](../../adr/0011-internationalization.md): ru, kk and en;
- [ADR 0012](../../adr/0012-dark-theme-and-svg-art.md): the theme's colours;
- [ADR 0013](../../adr/0013-component-catalog.md): the catalog's keys
  (`directional`, `oneWay`, `counts`, `mesh`, `setPoint`, a mixer's `hot`
  port);
- [ADR 0015](../../adr/0015-plumbing-model.md) and
  [ADR 0016](../../adr/0016-placed-parts-and-designations.md): lines as
  ordered lists, side parts, manifolds, designations;
- [ADR 0022](../../adr/0022-pipes-and-fixtures.md): any outlet may feed any
  inlet, "such mistakes are for the simulation and the schematic to show";
- [ADR 0024](../../adr/0024-live-state-beside-the-design.md): the water as
  live state beside the design;
- [ADR 0029](../../adr/0029-tutorial.md): what the tutorial filters;
- [ADR 0035](../../adr/0035-parts-list.md) and
  [ADR 0036](../../adr/0036-cabinet-printout.md): the exports' names, suffix
  rule and error box; the A4 page, title block and PDF and PNG writers; the
  fixture numbers by floor x.

Ported from: Electricity's single-line diagram (`diagram.*`,
`diagramdrawing.*`, `diagrampanel.*`, `diagramprint.*`, `diagramtext.*`,
`tst_diagram`), per [ADR 0007](../../adr/0007-porting-from-electricity.md).
`diagramwalk.*` follows phases through a wiring graph; HydroBench's lines are
ordered lists, so it has nothing to port and is dropped.

## Intent

The parts list (F16) says what to buy and the printout (F17) shows how the
cabinet goes together. The schematic shows **what the unit does**: the way
from each riser through every part to every fixture, in the notation a CIS
plumber reads, and **the classic mistakes of a sanitary unit** found in the
design before anything is bought or built. It is for the user checking their
own design and for the sheet kept with the flat's papers or handed to a
plumber.

So the schematic must never look right while the design under it is wrong:
every mistake on the list is named above it and marked where it is.

## The owner's choice (2026-12-24)

The owner asked to "just start" and left the choices to the builder. The
first message offered:
- **A**: drawn like the board, both lines top to bottom, the fixtures in a
  row at the bottom, each mixer drawn once and fed from both manifolds;
- **B**: horizontal, each line left to right as on a plumbing project sheet,
  each mixer listed under both lines.

It recommended A, and it proposed a seventh warning, for crossed feeds,
beyond the roadmap's six. This design is A with the seventh warning.
Everything else is a builder's call, listed at the end.

## Goals

- **View → Unit schematic** opens the schematic in a window of its own. It
  follows every edit, the language and the theme.
- The drawing: both lines from riser to fixtures in symbols after ГОСТ
  21.205-2016, each part with its designation and name, the reducers' set
  points, the manifolds, every pipe, the fixtures numbered as on the printout.
- **Seven warnings**, listed above the drawing and marked on it.
- **Save as PDF…** and **Save as PNG…**: one A4 page with the warnings, the
  drawing and the title block.

## Non-goals

- Joints, fittings and sealing (the canvas, the printout and the parts list
  have them), and a joint no fitting can make (the canvas draws it in red).
- Pipe systems and lengths on the drawing (the printout's table has them).
- The leak controller, the floor sensors and their wiring.
- The water: valve positions, readings, flow, leaks, broken parts, the
  pressure test and its pump. The schematic is the design only.
- Design-rule checks beyond the seven: a gauge's scale against the pressure,
  a pipe too thin for its fixture, parts in an unusual but working order.
- Printing (the exported PDF prints), a print preview, zoom and pan.
- ГОСТ frames and stamps (the product design's non-goals).
- A tutorial page.

## Anti-goals

- A schematic that looks right while the design is wrong: a mistake on the
  list that isn't named and marked.
- A warning on a correct unit: the tutorial unit has none.
- A schematic that disagrees with the design: a missing or extra part, a
  wrong order, a wrong designation or set point, a pipe to the wrong fixture.
- A moment of the water shown as if it were the design.
- Opening or exporting it disturbing the canvas, the water, the undo history
  or the unsaved mark.
- Text too small to read in the window at its opening size, or on A4 for the
  tutorial unit.

## What it shows

```
┌ Unit schematic ─────────────────────────────────────────────── ┐
│                                   [Save as PDF…] [Save as PNG…] │
│ ⚠ WM1: no check valve after the meter                           │
│ ⚠ Cold line: no check valve; water can flow back into the       │
│   riser through fixtures 1, 2, 3                                │
│                                                                 │
│        Cold riser ⚠                   Hot riser                 │
│            │                              │                     │
│            ⋈ BV1 Ball valve               ⋈ BV2 Ball valve      │
│            ⋈Ⓜ MV1 Motorized valve         …                     │
│            ◇ F1 Y-strainer                                      │
│          ⚠ ⊖ WM1 Water meter                                    │
│   (PI)─────● T1 Tee                                             │
│   PG1      │                                                    │
│   (PI)─────▽ PRV1 Pressure reducer 3.0 bar                      │
│   PG2      │                                                    │
│   ▭────────● T2 Tee                                             │
│   WA1      │                              …                     │
│            └─┬──┬──┬───┬──┬──┬─┤C1          └─┬──┬──┬─┤C2       │
│             M1 ╎  ╎   M2 ╎  ╎                M3 ╎  ╎            │
│     blue and red pipes in lanes, crossing without dots          │
│   ┌─H─C─┐  ┌─H─C─┐  ┌─H─C─┐  ┌──C──┐  ┌──C──┐  ┌──C──┐          │
│   │  1  │  │  2  │  │  3  │  │  4  │  │  5  │  │  6  │          │
│   └─────┘  └─────┘  └─────┘  └─────┘  └─────┘  └─────┘          │
│   Kitchen  Wash-    Bath and Toilet   Washing  Dish-            │
│   mixer    basin…   shower…  cistern  machine  washer           │
└─────────────────────────────────────────────────────────────────┘
```

### The lines

- **Two columns**, cold on the left and hot on the right, each headed by its
  riser's name ("Cold riser", "Hot riser"). The hot column starts right of
  everything the cold column draws, its manifold and labels included.
- **The chain:** each line part, top to bottom as on the board, as its
  symbol on the vertical pipe, evenly spaced (ГОСТ 21.205-2016, 3.2: symbols
  are not to scale). Its label is to the right: the designation in bold, then
  the catalog name; a reducer adds its own set point as the readings write
  pressure ("3.0 bar", "3,0 бар"). A tee is a dot on the pipe with its label.
- **Side parts** (on a tee's or a reducer's side port) hang on a short branch
  to the left, their designation under the symbol.
- **A reversed part** (a directional part fitted against the flow) is drawn
  as fitted: its symbol turned to point up the line.
- **The manifold:** at the chain's bottom the pipe turns right into the
  sections, left to right as on the board, each a bar with its outlets
  hanging below, each outlet with its valve, the designation under the bar.
  The cap or air vent closes the right end, with its designation.
- An empty line draws only its riser's name and stub. A manifold on a line
  with no parts hangs straight off the riser, as on the board.

### The fixtures and pipes

- **The fixtures** stand in a row under both manifolds, left to right by
  floor x, numbered 1, 2, 3… as on the printout (ADR 0036), the number in
  the box and the catalog name under it. A mixer has two inlets on its top,
  hot left of cold as its catalog ports are; a cold-only fixture has one.
- **Each pipe** runs from its outlet down to a lane of its own, across, and
  down into its inlet, in its manifold's line colour. Pipes cross without a
  dot; nothing joins them but the fixture. An inlet with no pipe is a stub
  with nothing on it.

### The symbols

After ГОСТ 21.205-2016 (tables 1, 4, 5 and 6) and ГОСТ 21.208-2013 for the
gauge. The standard's figures could not be read as text; two notes could:
a check valve's water runs from its white triangle to its black one, and a
reducing valve's triangle points toward the higher pressure. Where the
standard has no symbol, 3.8's footnote allows the part's real shape.

| Part | Symbol |
|---|---|
| Ball valve, ball valve with union (6.16) | two triangles tip to tip across the pipe, a filled dot at the tips |
| Motorized valve | the ball valve with a stem to a small circle marked "M" (5.4) |
| Check valve (6.5) | two triangles tip to tip, the one the water leaves by filled |
| Y-strainer (1.1) | a rhombus on the pipe with a dashed line across it |
| Water meter (6.26) | a circle on the pipe with an arrow the way it counts |
| Meter spacer (4.6, insert) | a narrow rectangle around the pipe |
| Pressure reducer (6.8) | a triangle on the pipe, its apex toward the riser, with a diaphragm drive (5.4д) |
| Pressure gauge (21.208) | a circle marked "PI" on its branch |
| Water-hammer arrestor | a small upright capsule on its branch (real shape) |
| Plug, manifold cap | a short thick bar across the pipe's end |
| Air vent (6.18) | a small box on the pipe's end with an arrow up |
| Tee | a dot where the branch leaves |
| Manifold section | a thick bar, its outlets below, each with a small ball valve |
| Fixture | a box with its number, inlets on top, its name below |

Each part type names its symbol in `parts.json` (a new key), so F19's new
parts (a piston reducer, other strainers and meters) take a symbol by data.

### Colours

In the window: the theme's text colour for symbols and labels, the
canvas's cold blue and hot red for the pipes, the theme's warning amber for
warnings. On the page: black, the same blue and red, and the warnings in
red, as amber doesn't read on white.

## The warnings

Worked out from the design only (valves count as open, nothing of the
water). Each names its object, is listed in the window and on the page, and
marks its symbol with a warning-coloured frame and sign:

| # | Warning | Rule | Example text | Marks |
|---|---|---|---|---|
| 1 | No strainer | a meter (`counts`) with no part with a cleanable mesh above it on its line (the meter's own sealed mesh doesn't count) | "WM1: no strainer before the meter" | the meter |
| 2 | No check valve | a meter with no check valve (`oneWay`) below it on its line | "WM1: no check valve after the meter" | the meter |
| 3 | Reversed | a directional part fitted against the flow | "CV1: fitted against the flow" | the part |
| 4 | No reducer | a line with anything on it and no part with a set point | "Hot line: no pressure reducer" | the riser |
| 5 | No feed | a fixture inlet with no pipe; a mixer names which inlet unless both are empty | "Toilet cistern (4): no feed", "Kitchen mixer (1): no hot feed" | the fixture |
| 6 | Backflow | a line with no check valve fitted with the flow, while some fixture is fed from both lines | "Cold line: no check valve; water can flow back into the riser through fixtures 1, 2, 3" | the riser |
| 7 | Crossed feed | a pipe from a cold outlet to a hot inlet, or from a hot outlet to a cold inlet | "Toilet cistern (4): fed from the hot line", "Kitchen mixer (1): hot inlet fed from the cold line" | the fixture |

Notes on the rules:
- **2 and 6 overlap on purpose.** A cold line with a meter and no check
  valve gets both: the meter counts backwards (2), and the neighbours' hot
  water can come out of the cold riser (6). A line with no meter gets 6 only.
- **A check valve anywhere on the line stops 6**, but only one below the
  meter clears 2: the rule asks for it after the meter, as the meter's
  installation does. A reversed check valve passes water only toward the
  riser, so it stops neither; it is warning 3.
- **A reducer is not a check valve** (the product design), so it never
  clears 2 or 6.
- **A strainer below the meter doesn't count; a reversed one above it
  does,** as it still catches the dirt; it is warning 3.
- A mixer fed twice from one line is warning 7, not 6.
- Every meter is checked on its own; a meter spacer is not a meter.
- **Order:** by place, as the drawing reads: the cold line's parts top to
  bottom, then the cold line's own warnings (4, 6), then the hot line's the
  same way, then the fixtures left to right; on one object, in the table's
  order.
- Fixtures are named in warnings by their catalog name and the number on the
  drawing, as the printout numbers them.

## In the app

- **View → Unit schematic**, after Parts list, a checkable item like it. It
  opens the **Unit schematic** window; closing the window unticks it. Not
  open at launch and not remembered. The window stays above the main window
  and closes with it.
- **The window:** at the top, **Save as PDF…** and **Save as PNG…** at the
  right. Under them the warnings, one per line at the window's own font size
  with the warning sign, or "No warnings" when there are none. Under that
  the drawing, fitted to the rest of the window, centred, at most twice its
  true size. It opens large enough for the tutorial unit's labels to read
  (about 700 × 800 px, within the screen), and it can be resized and
  maximized.
- It follows every edit (undo and redo included), New and Open, the language
  and the theme.
- **Not tutorial actions:** opening the window and exporting change nothing
  in the design, so they work on every tutorial page, during the pressure
  test and while time runs, without asking the gate (ADR 0018). The tutorial
  gets no page.

## The page

- **One A4 page**, 15 mm margins, black on white whatever the theme.
- The warning lines at the top, at a fixed 9 pt, so they stay readable when
  a large unit's drawing shrinks; "No warnings" when there are none.
- The drawing under them, centred, scaled to fit the rest, never above true
  size.
- The title block in the lower-right corner, as the printout's: the project
  name (or "Untitled") and the date in the language's short format.
- **Portrait or landscape, whichever lets the drawing print larger.** The
  tutorial unit is expected to print portrait.
- **PDF** A4 at 300 dpi and **PNG** the same page at 200 dpi, through the
  printout's writers.
- **The save dialogs** start in the last used folder with the suggested name
  "<project name> - schematic" (translated); a missing suffix is added and an
  existing file asks before it is replaced (`withSuffix`); a failed write
  shows the window's error box with "Can't save %1: %2"; a successful one
  remembers the folder.

## Constraints

- **Layering (ADR 0006):** the trace and the warnings are core data
  (`hydrocore`, no GUI), tested there. Texts, drawing, window and page are
  in the app.
- **No new Qt module:** `QPainter`, `QPdfWriter` and `QImage` are Qt Gui.
- **Windows CI:** the rules in `docs/windows-ci.md` apply to all new code
  and tests.
- Texts in ru, kk and en; the translation check passes (ADR 0011).
- Red/green TDD; an offscreen GUI scenario test with screenshots; the full
  suite and the six gates (ADR 0008).
- The new decisions get ADR 0037, and ADR 0013 gains the catalog's `symbol`
  key by amendment; the roadmap is updated.

## Approaches considered

### The layout

- **A. Like the board. Chosen** (see "The owner's choice"). Same shape as
  the canvas; a mixer is drawn once, fed from both manifolds, so the path
  warning 6 is about can be seen. Pipes cross on the way to the mixers.
- **B. Horizontal, as a project sheet.** Familiar to a professional, no
  crossings, landscape; but each mixer appears under both lines, so the two
  lines never visibly meet.

### Where it shows

- **Its own window. Chosen.** The drawing is about as tall as it is wide;
  the window gives it room, can be maximized, and the canvas stays usable
  beside it, so an edit's warnings can be watched appearing.
- **A tab in the bottom dock**, beside Results and Parts list, as
  Electricity's diagram. At the default 1280 × 800 that dock is about 260 px
  tall, so the tutorial unit would draw its labels a few pixels high.
- **A tab beside the canvas.** Large, but the canvas disappears while the
  schematic shows, and the tutorial's rings would point at a hidden canvas.

### How it is drawn

- **One `QPainter` routine laid out in millimetres, shared by the window
  and the page. Chosen,** as Electricity's diagram (its ADR's reasons stand:
  nothing to select, the page needs no second look).
- **Scene items, as the canvas.** Nothing on the schematic is edited, and
  the page would need a print look again.
- **A generated SVG.** The layout needs text measured in the language
  shown.

## Existing tests that change

None expected: no test pins the View menu's items. If one does change, it
goes to the owner first.

## Scenario test

The roadmap's scenario made concrete, on the tutorial unit with its six
fixtures (GUI, offscreen):

1. Load the tutorial unit with its fixtures. View → Unit schematic opens the
   window: "No warnings"; the drawing has a symbol for every part of both
   lines and six fixtures. Screenshot.
2. Select CV1 on the canvas and press Delete: the window lists "WM1: no
   check valve after the meter" and the cold line's backflow warning, and
   marks WM1 and the cold riser. Screenshot. Ctrl+Z: "No warnings" again.
3. Delete the toilet cistern's pipe: "Toilet cistern (4): no feed".
   Screenshot. Ctrl+Z.
4. Save as PDF… into a temporary folder through its dialog: the file starts
   with `%PDF` and its page is A4. Save as PNG…: 1654 × 2339 (portrait), a
   white corner. The PNG is copied to the screenshots and inspected. The
   canvas, the water, the undo stack and the unsaved mark are unchanged.
5. Exporting into a folder that doesn't exist shows the error box and
   writes nothing.
6. Russian and Kazakh: screenshots of the window and of an exported page,
   with a warning showing.
7. During the tutorial, View → Unit schematic and an export work, and the
   tutorial's page doesn't change.

Unit tests cover: each warning's rule, both ways, and their order; the
tutorial unit with none; the trace's lines, side parts, manifolds and
fixtures; the texts in each language; the drawing (a symbol per part, a box
per fixture, a route per pipe, a mark per warning, labels not overlapping
for the tutorial unit); the page's orientation and sizes; a write failure's
message.

## Builder's calls (for the owner to check)

1. Layout A, from the owner's "just start".
2. A seventh warning, crossed feeds, which ADR 0022 left to the schematic.
3. The schematic has its own window, not a tab in the bottom dock: that
   dock is too short for a drawing as tall as it is wide.
4. The warnings in the window are a list at normal size above the drawing,
   not scaled with it; on the page they print at a fixed 9 pt.
5. Every part is labelled with its designation and catalog name, so a
   beginner needn't know the symbols; the reducer adds its set point.
6. Fixtures are boxes with their number and name, numbered as on the
   printout, rather than the standard's fixture outlines.
7. Pipes are coloured by line, on screen and on paper.
8. Joints, fittings, the leak controller and sensors, pipe sizes and the
   water are left off.
9. Warning 2 asks for the check valve after the meter, though one above it
   also stops backflow; warning 6 is satisfied by a check valve anywhere on
   the line.
10. Opening and exporting aren't tutorial actions, and the tutorial gets no
    page.
11. Each part type names its symbol in the catalog.

## Left to the builder

The core's types and function names; the symbols' exact shapes and sizes;
the text sizes, gaps, lanes' order and spacing; how fixture names wrap; the
warning sign's look; the window's exact opening size and placement; the
texts' exact wording and translations; ADR 0037, ADR 0013's amendment and
the roadmap update.
