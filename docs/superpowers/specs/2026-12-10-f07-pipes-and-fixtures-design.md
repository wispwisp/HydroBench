# F07: pipes and fixtures (design)

Date: 2026-12-10 · Approved by the owner on 2026-12-10 · Roadmap: [F07](../../roadmap.md#f07-pipes-and-fixtures).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Pipes and fixtures".
Builds on: [F05](2026-12-08-f05-cabinet-editor-design.md),
[F05a](2026-12-09-f05a-editor-questions-design.md),
[F06](2026-12-10-f06-joints-design.md).

## Intent

The unit exists to feed the fixtures, and today nothing is below the
manifolds. F07 puts the six fixtures on the floor under the cabinet and lets
the user run pipes from the manifold outlets to their inlets. Each pipe has a
system (PPR 20, metal-plastic 16 or PEX 16), a length, a route the app draws,
and a pipe-to-thread fitting at each end.

Why: F08 simulates water through these pipes (a long or thin pipe cuts the
flow), F09 floods the floor under a fixture and wets the sensor next to it,
F13's tutorial has the learner run the kitchen mixer's two pipes, and F16
counts metres of pipe and the end fittings. The basic flow must stay as simple
as F05 and F06: drag a fixture, click an outlet, click an inlet. No hydraulic
value has to be typed.

## Goals

### What the user sees

```
 Edit  View  Settings  Language
 [⌇ Pipe] [PPR pipe 20 (welded) ▾]
┌Components──┬──────────────────────────────────────┬Properties─────────────┐
│ ...        │ Cold                 Hot             │ Pipe                  │
│ Fixtures   │  ┃                    ┃              │ M1 outlet 2 →         │
│  Kitchen   │  ┗[ M1 ][ M2 ]C       ┗[ M3 ]C       │   Kitchen mixer, cold │
│  mixer     │     │ │ │ │ │ │          │ │ │       │ System [PPR 20 ▾]     │
│  ...       │     │ │ │ │ │ └──────┐   │ │ │       │ Length [8.0 m   ]     │
│            │  ...routes, side by side ...         │ Ends   PPR 20 × ½″ F  │
│            │ [sink][basin][bath][WC]  [WM][DW]    │        PPR 20 × ½″ M  │
│            │═══════════════ floor ════════════════│                       │
└────────────┴──────────────────────────────────────┴───────────────────────┘
```

### The toolbar (owner, choice A)

- The main window gets its first toolbar, along the top: a checkable **Pipe**
  button with a new original SVG icon, and a **system drop-down** for new
  pipes listing the catalog's pipes by name, in catalog order. The first, PPR
  20, is the default. The choice lasts for the session and is not saved.
- F08's simulation controls will join this toolbar.

### Fixtures on the floor (owner, choice A)

- The six fixtures drag from the palette (their rows start a drag from F07 on)
  and **stand on the floor** under the cabinet, their bottom edge on the floor
  line, at the x where they are dropped. A fixture keeps its x until the user
  moves it; it has no place in an order.
- A fixture dropped **anywhere on the canvas** lands on the floor under the
  cursor, kept within the floor's length, like the leak controller, which
  takes its one place from anywhere on the board. The drag preview shows it
  standing there (builder's call: fixtures have nowhere else to go).
- **Nothing overlaps on the floor:** a fixture can't stand on another fixture
  or a sensor, and a sensor can't stand on a fixture. A refused drop explains
  why in the status bar, as for parts, and the preview turns red there. A
  sensor goes beside a fixture, not under it; F09 decides how far spilled
  water spreads (builder's call, the owner did not object).
- A placed fixture is selected by a click and moved by dragging it along the
  floor. Delete, Edit → Delete and the right-click menu delete it together
  with its pipes. Flip is disabled for fixtures.
- **Names, not designations:** fixtures get no designation letters and no
  caption on the board; the picture says what it is. The panel and the pipe
  texts call a fixture by its type name, "Washbasin mixer", with a number when
  there is more than one of that type, counted left to right: "Washbasin
  mixer 1", "Washbasin mixer 2" (builder's call, the owner did not object).

### The floor and the default view

- **The floor moves down** so the tallest fixture (130 mm) stands one joint
  gap below the board: `Board::FloorY` 1160 → 1240. A catalog test checks that
  no fixture is taller than the room between the board and the floor. The
  floor band, where sensor drops count as on the floor, runs from the board's
  bottom edge to about 30 mm under the floor (`FloorBandBottom` 1270), so that
  the default view reaches its target below. The floor keeps its 300 mm
  overhang on each side.
- **Fit frames the board, the floor and every placed fixture**, so a fixture
  standing on the overhang beside the board widens the frame. With no
  fixtures beside the board the frame is the board and the floor, as now.
- **The default view at 1280×800 drops to about 0.53 px per mm** (from about
  0.58), with the toolbar's row and the lower floor. F05a's test asks for at
  least 0.55; it now asks for at least **0.52** (owner, choice A). If the
  builder can't reach 0.52, they stop and ask.
- **Designations grow one size so they stay readable:** 20 → 22 scene units,
  and the riser labels 23 → 25 by the same ratio. At the default view a
  designation's text comes out at least 11 px, as F05a settled (owner, choice
  A). The builder may pick the smallest sizes that reach 11 px.

### The pipe tool

- **Drawing a pipe:** turn on Pipe, click a manifold outlet, then a fixture
  inlet, or the inlet first and then the outlet. The pipe is made with the
  toolbar's system and its fixture's default length, as one undoable edit,
  and it is selected, so the panel shows it at once.
- **The port under the cursor lights up:** every manifold outlet and every
  fixture inlet is a port, ringed in the highlight colour when the cursor is
  over it, or in red when it already has a pipe. After the first click, a
  line follows the cursor from the start port, and the status bar says to
  click an inlet (or an outlet).
- **The tool stays on** after each pipe, so the next one starts with the next
  click. **Esc** cancels the pipe in progress; with none in progress Esc turns
  the tool off. Clicking the Pipe button turns it off too, cancelling a pipe
  in progress. Esc works wherever the focus is while the tool is on; open
  menus and drop-downs still take it first.
- With the tool on, clicks on anything but a port do nothing: no selection,
  and parts and fixtures don't move by dragging. Clicking the start port again
  cancels the pipe in progress, and so does a right-click. Dropping from the
  palette still works and leaves the tool on.
- **Refused, each with a status bar hint, and nothing changes:**
  - a port that already has a pipe, as the start or the end ("one pipe per
    outlet and per inlet");
  - an end of the same kind as the start, outlet to outlet or inlet to inlet:
    a pipe runs from a manifold outlet to a fixture inlet.

  A refused end leaves the pipe in progress started, so the user can pick
  another port.
- **Any outlet may feed any inlet,** even a cold outlet a mixer's hot inlet or
  a hot outlet a toilet: the model refuses only what can't be built
  (ADR 0015). Such mistakes are for the simulation and the schematic to show.

### Pipes on the board

- **The colour follows the manifold's line:** blue from the cold manifold, red
  from the hot one, the riser markers' colours. It is worked out, not stored,
  so a section moved to the other line turns its pipes the other colour.
- **Routes are automatic,** worked out again after every change and never
  stored or edited: square bends only, leaving an outlet downwards and
  entering an inlet from above, never through a part, a joint, a fixture, a
  sensor or the controller, except the short stretch into its own port. Pipes
  that share a stretch run side by side, not on top of each other, so each can
  be followed by eye and clicked. Crossings are allowed: every mixer's two
  pipes cross just above it, because the cabinet has cold on the left while a
  mixer has its hot inlet on the left (ADR 0013). Routes prefer few bends and
  short length, and the same unit always draws the same way, so tests and
  screenshots are stable.
- **Side by side is a target, not a rule** (builder's call). On an ordinary
  unit, such as the tutorial's with 200–400 mm free under the manifolds, no
  two pipes share a stretch. On a crowded one, with a manifold near the
  board's bottom and many pipes, sharing a stretch is the router's last
  resort; no edit is ever refused because of a route (ADR 0015). Routes stay
  above the floor line.
- Pipes are drawn above the board and below the parts, like the joints, so
  they never hide a part, a handle or a designation.
- **Pipes follow:** after a fixture or a manifold section moves, or a line
  grows and lowers its manifold, the pipes end at the ports' new places.
  While a part or a fixture is dragged or moved (the F05a preview), the pipes
  are hidden, as the joints are, and come back with the drop or the cancel.
- With the tool off, clicking a pipe selects it, with the selection
  highlight. One thing is selected at a time: a part, a joint, a pipe or a
  fixture. Delete, Edit → Delete and the right-click menu delete a selected
  pipe; Flip is disabled for pipes.

### Lengths, systems and end fittings

- **A new pipe's length is its fixture's default**, a catalog value on each
  fixture (`pipeLength`, in metres): toilet cistern 1.5, washbasin mixer 2,
  bath mixer 3, washing machine 3, kitchen mixer 8, dishwasher 8 (proposed,
  the owner did not object). These are practice values for a flat whose
  cabinet is in the bathroom and whose kitchen is farther away; no norm states
  them, and the ADR says so. A mixer's two pipes each start at its default.
- The length drawn on the board has nothing to do with the length.
- **The panel changes a pipe's system and length;** each change is one undo
  step. Length is in metres, from 0.5 to 50 in steps of 0.1 (builder's call).
- **End fittings are automatic** and not selectable: at each end, the pipe's
  pipe-to-thread fitting whose thread is the port's size and of the opposite
  gender. With today's catalog every port is ½″: `<pipe>-female` on an outlet
  (½″ male), `<pipe>-male` on an inlet (½″ female). A catalog test checks that
  every pipe has a fitting for every outlet and inlet thread in the catalog,
  so a pipe end always fits. Changing a pipe's system changes its end
  fittings with it. Only the cabinet's joints can be got wrong (product
  design: approach C covers the joints on the lines).

### The properties panel

- **A pipe:** the title "Pipe"; its two ends, "M1 outlet 2 → Kitchen mixer,
  cold" (the section's designation and the outlet's number; the fixture's
  name and the inlet); a **System** drop-down; a **Length** field in metres;
  and its two end fittings by catalog name.
- **A fixture:** its picture and name, and each inlet with what feeds it:
  "Cold: M1 outlet 2, PPR pipe 20, 8.0 m" or "Hot: no pipe". The fixture's
  flow and minimum pressure are engineering values (F14) and not shown.
- Edits apply at once and are undoable; a value the field doesn't accept is
  not an edit. The empty panel's text stays as it is.

### Edits that take pipes along

- **Deleting a fixture** deletes its pipes, and **deleting a manifold
  section** deletes the pipes on its outlets, each as one undo step; undo
  brings the fixture or section back with its pipes, under their old ids and
  with their systems and lengths.
- Moving a fixture or a section keeps every pipe. Nothing else ends a pipe:
  the user deletes it, or deletes what it is attached to.
- An undo or redo that removes the port a pipe in progress started from
  cancels the pipe in progress.

### Undo, redo and the gate

- Placing, moving and deleting a fixture, drawing and deleting a pipe, and
  changing a pipe's system or length are edits: each is one undo step with a
  plain text (ADR 0017), and each asks the action gate first (ADR 0018), with
  new kinds of user action where the existing ones don't fit. A change that
  changes nothing pushes nothing and asks nothing. The tutorial (F13) will
  filter "draw a pipe from this outlet to this inlet", so a pipe's action
  carries its two ends.
- Turning the tool on or off, choosing the toolbar's system and selecting are
  not edits.

### Languages

Every new text (the Pipe button and its tooltip, the toolbar's name, status
bar hints, panel labels, fixture names with numbers, undo texts) ships in
Russian, Kazakh and English and changes on a language switch without a
restart. Pipe and fixture names and descriptions are already catalog strings.

## Non-goals

- Water: opening outlets and fixtures, flow, pressure (F08). Leaks and where
  water spreads (F09). Saving (F10). Pipe roughness, inner diameter and
  fixture flow in the panel (F14). Parts list counts (F16). The schematic and
  its warnings, such as a cold outlet feeding a hot inlet (F18).
- Selecting or sealing a pipe's end joints; a pipe end that can leak.
- Stored or editable routes, dragging bends, moving a pipe's end to another
  port (delete and redraw instead), labels or lengths drawn on the board.
- A pipe between two outlets or two inlets, a tee on a pipe, one outlet
  feeding two fixtures, flexible hoses or wall water sockets as items.
- Fixtures on walls or at heights, rotated or flipped fixtures, a floor plan.
- Remembering the toolbar's system between sessions.

## Anti-goals

- A pipe through a part, a fixture or a sensor, covering a handle or a
  designation, or two pipes drawn on top of each other along a stretch of an
  ordinary unit.
- A pipe that changes its ends, or disappears without the user deleting it or
  what it is attached to.
- A basic flow that needs a length, a diameter or a system typed in.
- Fixtures or sensors on top of each other on the floor.
- A default view or designations less readable than agreed: under 0.52 px per
  mm, or designations under 11 px.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). Fixtures,
  pipes, end fittings, names and the router live in `hydrocore` with no GUI
  (ADR 0006); the router returns point lists, not `QPolygonF`.
- Red/green TDD (ADR 0008); GUI tests offscreen, driven by clicks on the
  board, the toolbar and the panel's widgets by object name; screenshots
  inspected. Ported code goes in test first (ADR 0007).
- The MSVC rules in `docs/windows-ci.md`, starting with no raw `u"…"` literal
  where a `QStringView` is expected (`u"…"_s` instead), and the doc's grep
  before the work is reported done.
- Every new text in Russian, Kazakh and English; the translation check stays
  green.
- Each new edit ships a command and an undo/redo test (ADR 0017); edits that
  take pipes along capture them, so their undo restores them.
- `Project::copyStateFrom` copies the fixtures and pipes, so the preview's
  scratch project (ADR 0020) stays a true copy.
- Routing every pipe after each change stays quick for the dozen pipes a unit
  has, without visible lag.
- **Existing tests that change,** and approving this design approves them:
  - `tst_canvas::defaultViewIsReadable` asks for at least 0.52 px per mm
    instead of 0.55 (owner, choice A).
  - `tst_placing`'s palette drag test pins that fixture rows give no drag data
    and start no drag ("Fixtures don't drag until F07"). They now give their
    id under the fixture MIME type and start a drag.
  - `tst_catalog::fixturesMatchSpec` gains each fixture's `pipeLength`.
  - `tst_project::sensorsLieOnTheFloor` pins the floor as a number,
    `QRectF(0, 1160 - 36, 70, 36)`; it becomes `1240 - 36`, the floor's new
    place (owner, choice A of where fixtures stand), as F05a changed it from
    1400.
  - The valid catalog written inline in `tst_catalog` (its `fixture()` helper)
    gains a `pipeLength`, as F05 added `mount`, so it still loads once the
    field is required; every `rejectsInvalidCatalog` row keeps its one
    expected error.

  `tst_placing::foreignDragsAreIgnored` keeps its assertions: a fixture id
  under the part MIME type is still ignored; only its comment changes.
  `tst_project`'s `refusesBadIndexAndTypes` and `emitsChangedOncePerEdit`
  keep theirs too: a fixture sent through the part functions stays refused,
  because fixtures get functions of their own. No other expected value
  changes. If another existing test turns out to pin something F07 changes,
  the builder stops and asks.

## Approaches

Where fixtures stand (the owner chose):

- ***A. On the floor under the cabinet:*** **chosen.** Fixtures slide along
  the floor like the sensors; pipes run down, along and into the fixture from
  above; F09 knows where a leak lands and which sensor is next to it. The
  floor moves down and the default view zooms out a little.
- *B. Anywhere around the cabinet,* like Electricity's loads. More freedom (a
  mixer up beside the cabinet), but placement rules in two dimensions, routes
  weaving around fixtures, and F09 needing a rule for where water from a
  raised mixer falls.

Where the pipe tool goes (the owner chose):

- ***A. A toolbar along the top:*** **chosen.** The usual place, which F08's
  simulation controls will join. It costs the canvas a row: the default view
  goes to about 0.53 px per mm, designations grow a size to stay at 11 px, and
  F05a's test lowers 0.55 to 0.52.
- *B. A row at the top of the Components dock.* The canvas keeps its height,
  but F08 would face the same question again.

How routes are made (builder's pick; the owner left the how to the builder):

- ***A. Port Electricity's router:*** **chosen.** A pipe is stored by its two
  ends only; its route is worked out after every change, like positions and
  joints (ADR 0015). The router is an A* search on a grid around obstacles,
  with lanes claimed in a fixed order so pipes run side by side and the same
  unit always draws the same way. It comes with its tests and is the port the
  roadmap names.
- *B. A fixed shape for every pipe:* straight down from the outlet, along one
  lane, straight down into the inlet. Less code, but a cold pipe crossing to a
  fixture on the right would cut through the hot line's tee and arrestor, and
  on a long unit there is no free board below the manifolds, so the lanes
  would need a strip of their own under the board and the floor would go down
  further.
- *Stored, editable routes* were dropped: they go stale after every move, and
  nobody asked for them.

## Decided by the owner

- Fixtures stand on the floor under the cabinet (choice A, 2026-12-10).
- The Pipe button and the system drop-down go on a toolbar along the top;
  designations grow a size to stay at 11 px; F05a's default-view test lowers
  0.55 to 0.52 (choice A, 2026-12-10).
- Approved as proposed (2026-12-10): fixtures slide along the floor and
  nothing overlaps there; no designation letters for fixtures, names with a
  number when there are two; the pipe tool (outlet then inlet or the reverse,
  the highlight, taken ports refused, the tool stays on, Esc); new pipes PPR 20
  unless another system is chosen; any outlet to any inlet; colour by the
  manifold's line; square routes around parts and fixtures, side by side,
  mixers' pipes crossing; end fittings automatic and always right, not
  selectable; the default lengths above, edited in the panel, the drawn length
  not counting; deleting a section deletes its pipes, moving keeps them, a
  section moved to the other line changes its pipes' colour.
- From the roadmap: the six fixtures, mixers with a cold and a hot inlet; the
  three systems; routes coloured by the line; editable length with a default
  per fixture; one pipe per outlet and per inlet; pipes follow moved fixtures;
  deleting a fixture deletes its pipes; an ADR for pipes, routes and fixtures.

## Builder's calls

- **A fixture dropped anywhere lands on the floor** under the cursor, within
  the floor's length; sensors keep their floor band.
- **The fixtures' drag has its own MIME type,** `application/x-hydrobench-fixture`,
  carrying the fixture id, so a part drop can never be mistaken for a fixture
  and `foreignDragsAreIgnored` keeps its meaning.
- **The default length is catalog data** (`pipeLength` on each fixture,
  required), so F19's fixtures bring their own; the schema version stays 1, as
  F05 added `mount`.
- **The floor values** (`FloorY` 1240, `FloorBandBottom` 1270) and the label
  sizes (22 and 25), within the owner's targets.
- **Pipes are hidden during drags,** like the joints, instead of routed live.
- **Side by side is a target for ordinary units,** never a reason to refuse an
  edit; routes stay above the floor line.
- **End fittings come from a rule, not a table:** the pipe's fitting with the
  port's thread and the opposite gender, checked complete by a catalog test,
  so no "doesn't fit" state for pipe ends is needed.
- **Length range** 0.5–50 m in 0.1 m steps.
- **The empty panel's text stays** as it is.
- **An ADR records pipes, routes and fixtures:** fixtures on the floor and
  their x, the floor's new values and the frame, names instead of
  designations, pipes stored by their ends and what ends them, colour by line,
  computed routes and the router's rules, end fittings by rule, the default
  length as catalog data, the new user actions and commands, the fixture MIME
  type, and the toolbar's cost to the default view. It amends ADRs 0013
  (`pipeLength`), 0015 (the floor shared by sensors and fixtures), 0016
  (fixtures named, not designated), 0017 (commands that capture pipes), 0018
  (the new user actions), 0019 (fixtures drag, with their own MIME type) and
  0020 (the floor, the frame, label sizes, 0.52 px per mm).
- The roadmap's F07 entry gets its design and plan links.

## Scenario test

From the roadmap, with the editor and the toolbar:

1. Build the tutorial unit's two manifolds through the editor (the cold line
   with two 3-outlet sections and a cap, the hot line with one and a cap; the
   line parts above them may be fewer than the tutorial's).
2. Drag a kitchen mixer and a washing machine from the palette onto the floor;
   assert they stand on the floor at the drop's x.
3. Click Pipe, then a cold outlet and the mixer's cold inlet; a hot outlet and
   the mixer's hot inlet; another cold outlet and the machine's inlet. Assert
   three pipes in the model with their ends, PPR 20, and lengths 8, 8 and 3 m;
   the last one is selected and shown in the panel.
4. Click an outlet that has a pipe: refused with its hint, nothing changes.
5. Esc twice: the tool is off. Select the machine's pipe, choose PEX 16 and
   type 5 m in the panel; assert both in the model and its end fittings.
6. Delete it; assert two pipes. Undo; assert three, the machine's again PEX 16
   and 5 m.
7. Drag the mixer along the floor; assert its pipes end at its inlets' new
   places.

Screenshots at each step, plus a unit with all six fixtures piped in the dark
and light themes, a refused port, and the default view with the toolbar.

## Left to the builder

The data structures and ids of fixtures and pipes, the shape of the new user
actions and commands, the router's grid pitch, costs and obstacle list, the
pipe's drawn width and outline, the port ring's look and reach, the panel's
layout and wording, the Pipe icon, and the tests beyond the scenario.
