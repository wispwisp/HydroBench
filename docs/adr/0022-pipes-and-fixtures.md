# 0022. Pipes and fixtures

- **Status:** Accepted
- **Date:** 2026-12-10

## Context

Until F07 nothing stood below the manifolds, though the unit exists to feed
the fixtures. The
[F07 design](../superpowers/specs/2026-12-10-f07-pipes-and-fixtures-design.md)
puts the catalog's six fixtures (kitchen, washbasin and bath mixers, toilet
cistern, washing machine, dishwasher) on the floor under the cabinet and lets
the user run pipes from the manifold outlets to their inlets. A mixer has a
cold and a hot inlet, the others a cold one. Each pipe has a system (PPR 20,
metal-plastic 16 or PEX 16), a length, a route the app draws, and a
pipe-to-thread fitting at each end. Water flows through these pipes in F08,
F09 floods the floor under a fixture and wets the sensor beside it, F13's
tutorial has the learner run the kitchen mixer's two pipes, and F16 counts the
metres of pipe and the end fittings. The basic flow must stay as simple as
placing parts: drag a fixture, click an outlet, click an inlet, with no value
typed.

Forces from earlier decisions: positions, designations and joints are worked
out from the lines, not stored ([ADR 0015](0015-plumbing-model.md),
[ADR 0016](0016-placed-parts-and-designations.md),
[ADR 0021](0021-joints.md)); the model refuses only what can't be built
(ADR 0015); commands capture what a cascade takes away
([ADR 0017](0017-undo-and-redo.md)); every edit goes through the `Editor` and
the gate ([ADR 0018](0018-user-actions-and-the-gate.md)); palette drags carry
a MIME type of their own ([ADR 0019](0019-palette-drag-and-drop.md)); the
default view must stay readable for a beginner
([ADR 0020](0020-editor-layout-and-live-preview.md)); code taken from
Electricity is ported test first ([ADR 0007](0007-porting-from-electricity.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends
[ADR 0013](0013-component-catalog.md), 0015, 0016, 0017, 0018, 0019 and 0020,
which stay as written.

## Decision

### Fixtures stand on the floor, by x

- A placed fixture is a `PlacedFixture`: an id `f<n>` from a counter of its
  own that only grows, its catalog type, and `x`, its picture's left edge.
  Its bottom edge lies on `Board::FloorY`. It has no place in an order: it
  keeps its x until the user moves it. Fixtures are not flipped or rotated.
- The floor is shared by fixtures and floor sensors, and **nothing overlaps on
  it**: a fixture can't stand on another fixture or on a sensor, and a sensor
  can't stand on a fixture. `Project::fixturePlacement` gives `Fits`,
  `OffFloor` (past `FloorLeft` or `FloorRight`), `FloorTaken` or `Invalid`;
  the sensors' placement checks the fixtures too. A refused drop or move says
  "Something already stands there on the floor." and the preview turns red.
- **A fixture dropped anywhere on the canvas lands on the floor** under the
  cursor, centred on it and kept within the floor's length
  (`EditorScene::fixtureXAt`), the way the leak controller takes its one
  place from anywhere on the board. Fixtures have nowhere else to go. The drag
  preview shows it standing there.
- A placed fixture is selected by a click and moved by dragging it along the
  floor. Delete, Edit → Delete and the right-click menu delete it with its
  pipes; Flip is disabled for it.
- `Project::layout()` holds the fixtures' rects with the parts', so the
  preview, the router and the tests see them.

### The floor moves down; Fit frames the fixtures

- `Board::FloorY` goes from 1160 to 1240, so the tallest fixture (130 mm)
  stands one joint gap below the board. `FloorBandBottom` goes from 1200 to
  1270, about 30 mm under the floor. `FloorBandTop` (1080, the board's bottom
  edge), `FloorLeft` (−300) and `FloorRight` (1460) stay. A core test
  (`everyFixtureFitsUnderTheBoard`) checks that no catalog fixture is taller
  than `FloorY − Board::Height − JointGap`.
- `EditorScene::boardRect()`, what Fit shows, is the board and the floor band
  united with every placed fixture's rect. A fixture on the overhang beside the
  board widens the frame; with none there the frame is the board and the floor,
  as before. The canvas keeps its scroll bars and its Fit margin.

### Names, not designations

Fixtures get no designation and no caption on the board; the picture says
what it is. The panel and the pipe texts call a fixture by its translated
type name, with a number when the project has more than one fixture of that
type, counted left to right by x (`Project::fixtureNumber`): "Washbasin
mixer 1", "Washbasin mixer 2". The number is joined in code (`"%1 %2"`), not
through `tr()`. Designations of parts are counted as before.

### Pipes are stored by their two ends

- A `Pipe` holds an id `pipe<n>` from a counter of its own that only grows,
  its `outlet` (a manifold section's id and `outlet-<n>`), its `inlet` (a
  fixture's id and `cold` or `hot`), its `system` (a catalog pipe id) and its
  `length` in metres, from `MinPipeLength` 0.5 to `MaxPipeLength` 50. Nothing
  else: no route, no colour, no fittings.
- **One pipe per outlet and per inlet.** `Project::pipeCheck` gives `Fits`,
  `OutletTaken`, `InletTaken` or `Invalid` (an end that isn't an outlet and an
  inlet, an unknown system, a length out of range). **Any outlet may feed any
  inlet**, a cold outlet a hot inlet included: the model refuses only what
  can't be built, and such mistakes are for the simulation and the schematic
  to show.
- **What ends a pipe:** the user deleting it, deleting its fixture
  (`removeFixture` takes the fixture's pipes) or deleting its manifold section
  (`removePart` takes the pipes on the section's outlets), each in the same
  `changed()`. **What keeps it:** moving its fixture or its section, a line
  growing and lowering its manifold, a section moved to the other line. A pipe
  never changes its ends; to re-run one, the user deletes and redraws it.
- `copyStateFrom` copies the fixtures, the pipes and both counters, so a
  preview's scratch project stays a true copy.

### Colour by the outlet's line

A pipe is drawn blue (`Theme::coldWaterColor()`) when its outlet's section is
on the cold line and red (`Theme::hotWaterColor()`) on the hot one, the riser
markers' colours. It is worked out (`Project::pipeLine`), never stored, so a
section moved to the other line turns its pipes the other colour.

### Routes are computed after every change, never stored

- `Project::pipeRoutes()` works out every pipe's route on demand, as positions
  and joints are, and the scene draws them after every change. A route is a
  point list from the outlet to the inlet, horizontal and vertical segments
  only. Routes are never stored or edited, and nothing is refused because of
  one.
- **The router is ported from Electricity's wire router**, test first
  (`routePipes` in `piperouter.cpp`, `tst_piperouter`). It is an A* search on
  a grid around obstacles:
  - the grid's pitch is 9 mm, so pipes side by side run 9 mm apart; every
    obstacle keeps a 4.5 mm clearance; the grid reaches 10 pitches past
    everything;
  - each step costs one pitch, a bend 3 pitches, running along or bending on
    a lane an earlier route used 40 pitches, and crossing one 1 pitch.
    Electricity's preferred area is dropped;
  - a pipe leaves its outlet downwards and enters its inlet from above,
    passing through its own part's or fixture's clearance only on that short
    stretch;
  - the obstacles are every rect of `layout()` (parts, sensors, the
    controller, fixtures) and every joint's piece, 8 mm wide;
  - before routing, every port's approach is reserved as used lanes, a free
    port's as well as a piped one's: the port's grid node both ways (the stub
    from the port and the jog onto the grid for an off-grid port run through
    it), and the port's approach column, the vertical lane on from that node
    away from the port (up from an inlet, down from an outlet) to the first
    blocked node. Other pipes pay the shared-lane cost to run along them; a
    pipe is routed with its own reservations taken off and put back after,
    and a free port's stay throughout. It is a cost, never a block. Why each
    part:
    - without the node, a pipe ran along the row just over another fixture's
      inlet. Both ways, because whether a port's node lies on the grid depends
      on which outlet the grid is aligned to (the first route's), and a pipe
      crossing under a port on the grid seemed to join it;
    - without the column, a pipe from an outlet right above another pipe's
      inlet ran down that inlet's column and turned off just above where the
      other pipe drops in, so the two read as one pipe crossed by the other.
      Such a pipe now leaves the column at once, under its manifold;
    - without the free ports, that pipe then ran along just under its
      manifold's free outlets, as if they fed it, and a pipe from an outlet
      right above an empty inlet dropped onto it and turned away just above,
      as if it fed the inlet;
  - a bend costs the shared-lane cost only on a node an earlier route runs
    through, not on one only reserved. A column under an outlet and the one
    over an inlet below it are the same lane; when bending in it cost the
    shared-lane cost, the inlet's pipe could only reach its inlet with a
    9 mm step beside the column. It now comes along a row and turns down into
    its inlet. It may still come down beside the column and jog onto its
    inlet's x, by up to a pitch, when the rows just over the fixture are
    taken (the scenario's hot pipe, under a free outlet of M1, jogs 6 mm);
  - no grid row lies below `Board::FloorY`: routes stay above the floor line;
  - a pipe with no way through gets a straight fallback, down from the outlet
    and across to the inlet, so every pipe is drawn.
- **Routes are claimed in the outlets' board order** (`Project::outlets()`:
  the cold sections, then the hot, each outlet 1..n), not in the order pipes
  were drawn or undone, so the same unit always draws the same way and tests
  and screenshots are stable.
- **Side by side is a target, not a rule.** On an ordinary unit, with
  200–400 mm free under the manifolds, no two pipes share a stretch; that is
  tested on the tutorial's unit with its six fixtures
  (`pipesOfAnOrdinaryUnitDoNotShareAStretch`). On a crowded unit,
  sharing a stretch is the router's last resort. Crossings are allowed: every
  mixer's two pipes cross just above it, because the cabinet has cold on the
  left and a mixer has its hot inlet on the left (ADR 0013).
- Pipes (`PipeItem`, 6 mm wide, with a click area 14 mm wide, z −0.4) are
  drawn above the board and the joints (−0.5) and below the parts (0), so they
  never hide a part, a handle or a designation. While a part or a fixture is
  dragged or moved they are hidden, as the joints are, and come back with the
  drop or the cancel. With the pipe tool off, a click selects a pipe; one
  thing is selected at a time (a part, a joint, a pipe or a fixture). Click
  areas of pipes 9 mm apart overlap, so a click where two reach selects the
  one whose route is nearer. Delete, Edit → Delete and the right-click menu
  delete a selected pipe; Flip is disabled for it.
- **A selected pipe** is drawn as a casing in the palette's text colour, 9 mm
  wide, around a 3 mm core of its own colour, not in the highlight colour,
  which is too close to the cold blue to tell a selected cold pipe from the
  others. The casing keeps within 4.5 mm of the route, with round joins at
  the bends, so it never touches a neighbour 9 mm away.

### End fittings by rule

- At each end, a pipe's fitting is the catalog's pipe-to-thread fitting of
  that pipe whose thread is the port's size and of the opposite gender
  (`pipeFitting`, `Project::pipeEndFittings`: the outlet end, then the inlet
  end). With today's catalog every port is ½″: `<pipe>-female` on an outlet
  (½″ male), `<pipe>-male` on an inlet (½″ female). Changing a pipe's system
  changes its end fittings with it.
- End fittings are not selectable and can't be wrong. A catalog test
  (`everyPipeFitsEveryPort`) checks that every pipe has a fitting for every
  manifold outlet's and fixture inlet's thread, so a pipe end always fits and
  no "doesn't fit" state is needed for it. Only the cabinet's joints can be
  got wrong.

### The default length is catalog data

- Every fixture in `fixtures.json` has a required `pipeLength`, in metres: the
  length a new pipe to it gets. The schema version stays 1, as when F05 added
  `mount`. A mixer's two pipes each start at its default.
- The values are practice values for a flat whose cabinet is in the bathroom
  and whose kitchen is farther away, **not taken from any norm**: toilet
  cistern 1.5, washbasin mixer 2, bath mixer 3, washing machine 3, kitchen
  mixer 8, dishwasher 8. F19's fixtures bring their own.
- The length drawn on the board has nothing to do with the length. The user
  changes it in the properties panel, 0.5 to 50 m in steps of 0.1.
- New pipes take the toolbar's system: the catalog's first pipe (`ppr-20`)
  unless another is chosen. The choice lasts for the session and is not saved.

### User actions, the Editor and commands

- `UserAction::Kind` gains `PlaceFixture` (the type and `spot.x`),
  `MoveFixture` (the id and `spot.x`), `DeleteFixture` (the id), `AddPipe`
  (its `outlet` and `inlet`, so the tutorial can filter "this outlet to this
  inlet"), `DeletePipe` and `EditPipe` (the id).
- The `Editor` gains `placeFixture`, `moveFixture`, `removeFixture`,
  `addPipe(outlet, inlet, system)` (with the inlet's fixture's default
  length), `removePipe`, `setPipeSystem` and `setPipeLength`. Each asks the
  gate, then the model, then pushes one command: one undo step with no text of
  its own. An edit that changes nothing (the same system or length, or an
  unknown pipe or system) stops before the gate. `removeFixture` and
  `removePipe` ask the gate first and then refuse an unknown id, as the older
  `remove` does for parts. A refused pipe end explains itself: "That outlet
  already has a pipe." or "That inlet already has a pipe."
- The commands are `AddFixtureCommand`, `MoveFixtureCommand`,
  `RemoveFixtureCommand`, `AddPipeCommand`, `RemovePipeCommand` and
  `UpdatePipeCommand`. `RemoveFixtureCommand` captures the fixture's pipes and
  `RemovePartCommand` the pipes on a section's outlets; their undo adds the
  fixture or section back, then the pipes under their old ids, with their
  systems and lengths. Undo re-adds the pipes at the end of the project's
  pipe list; no route depends on that order.
- Turning the pipe tool on or off, choosing the toolbar's system and selecting
  are not edits and ask nothing.

### The fixture MIME type

Fixture rows of the palette start a drag from F07 on, under their own MIME
type `application/x-hydrobench-fixture` (`PaletteWidget::FixtureMimeType`),
the data the fixture id in UTF-8. Parts keep `application/x-hydrobench-part`,
so a part drop is never taken for a fixture, and a fixture id under the part
type is still ignored. Fixture drops are always accepted, so a refusal is
explained, as for parts.

### The toolbar and the pipe tool

- The main window gets its first toolbar (`mainToolBar`, not movable, 20 px
  icons) along the top: a checkable **Pipe** button with an original SVG icon,
  and a drop-down of the catalog's pipes by name, in catalog order, for new
  pipes. F08's simulation controls will join it.
- With the tool on, a click on a manifold outlet or a fixture inlet starts a
  pipe; a click on a port of the other kind ends it, outlet first or inlet
  first. The port under the cursor is ringed in the highlight colour, or in
  red when it already has a pipe; after the first click a dashed line follows
  the cursor. The new pipe is selected, so the panel shows it, and the tool
  stays on.
- Refused, with a hint and no change: a port that already has a pipe, as the
  start or the end; an end of the same kind as the start ("A pipe runs from a
  manifold outlet to a fixture inlet."). A refused end keeps the pipe in
  progress.
- While the tool is on, the status bar keeps showing what it asks for next
  (`EditorScene::pipeInstruction`): to click a port to start a pipe, or an
  inlet or an outlet to end it. A refusal shows for the hint timeout, and
  then the instruction comes back; an undo or redo brings it back too, and a
  language switch shows it in the new language. Turning the tool off brings
  back "Ready".
- **Esc** cancels the pipe in progress, or with none turns the tool off. It is
  a window shortcut enabled only while the tool is on, so it works wherever
  the focus is, while open menus and drop-downs still take it first; with the
  tool off, Esc still cancels a move. A click on the start port again, a
  right-click, or the Pipe button also cancel the pipe in progress. An undo or
  redo that removes its start port cancels it too.
- With the tool on, a left click on anything but a port does nothing: no
  selection, and parts and fixtures don't move. The second press of a double
  click does nothing either, since the first already acted. A right press
  cancels a pipe in progress and does nothing else; with none in progress it
  goes through as with the tool off: on a part, a fixture or a pipe it selects
  it and opens the context menu, and on a joint it selects the joint. Drops
  from the palette still work.

### The properties panel

A pipe shows the title "Pipe", its two ends ("M1 outlet 2 → Kitchen mixer,
cold"), a System label above a full-width drop-down whose tooltip is the full
name, so Russian and Kazakh names aren't clipped, a Length spin box in metres,
and its two end fittings by catalog name. A fixture shows its picture and
name, and each inlet with what feeds it ("Cold: M1 outlet 2, PPR pipe 20
(welded), 8.0 m", or "Hot: no pipe").

### The toolbar's cost to the default view

The toolbar's row and the lower floor take room from the canvas. At the
default 1280×800 window the view measures 0.5215 px per mm (from about 0.57);
F05a's test now asks for at least **0.52** (owner, choice A). With 24 px
icons it measured 0.5185, under the floor, so the icons are 20 px (the row is
35 px). Designations (`PartItem::DesignationPixelSize`) grow from 20 to 22
scene units and the "Cold" and "Hot" riser labels from 23 to 25, so a
designation still comes out at least 11 px (about 11.5).

### What this amends

- ADR 0013: every fixture has a required `pipeLength` in metres; the schema
  version stays 1.
- ADR 0015: the floor holds fixtures as well as sensors, and nothing overlaps
  on it (`FloorTaken`); fixtures stand by x, outside the lines; the model
  refuses a pipe only on a taken port or an invalid end; `FloorY` and
  `FloorBandBottom` take the values above.
- ADR 0016: fixtures have ids `f<n>` and pipes `pipe<n>`, each from a counter
  that only grows, restored by undo; fixtures get no designation and are
  named by their type, numbered left to right when there are several.
- ADR 0017: the fixture and pipe edits have their commands; removing a section
  or a fixture captures its pipes, and undo restores them under their old ids.
- ADR 0018: `UserAction` gains `PlaceFixture`, `MoveFixture`,
  `DeleteFixture`, `AddPipe`, `DeletePipe` and `EditPipe`; the `Editor` gains
  their methods.
- ADR 0019: fixture rows drag from F07, under
  `application/x-hydrobench-fixture`; a fixture drop lands on the floor from
  anywhere on the canvas.
- ADR 0020: `FloorY` 1240 and `FloorBandBottom` 1270; Fit frames the placed
  fixtures as well; labels 22 and 25; at least 0.52 px per mm at the default
  view.

## Rejected alternatives

- **Fixtures anywhere around the cabinet** (the design's approach B) — more
  freedom, such as a mixer up beside the cabinet, but placement rules in two
  dimensions, routes weaving around fixtures, and F09 needing a rule for where
  water from a raised mixer falls.
- **A fixed shape for every route** (straight down from the outlet, along one
  lane, down into the inlet) — less code, but a cold pipe crossing to a
  fixture on the right would cut through the hot line's tee and arrestor, and
  on a long unit there is no free board below the manifolds, so the lanes
  would need a strip of their own and the floor would go down further.
- **Stored, editable routes** — they go stale after every move, and nobody
  asked for them.
- **The pipe controls in the Components dock** (approach B for the tool) — the
  canvas would keep its height, but F08's simulation controls would face the
  same question again; a toolbar is where users look for tools.

## Consequences

- A pipe can't point at nothing: it lives exactly while its two ends exist,
  and the edits that end it capture it for undo. A new edit that removes a
  section or a fixture must take its pipes and capture them.
- Routes can't go stale, and the drawing order or an undo never changes them.
  The price is routing every pipe after each change, which is quick for the
  dozen pipes a unit has. A crowded unit may get pipes sharing a stretch, or a
  straight fallback through something; that is drawn, never refused.
- New pipes and fixtures are data (F19): a pipe needs a pipe-to-thread fitting
  for every port thread (the catalog test says which is missing), and a
  fixture a `pipeLength` and a height that fits under the board.
- F08 reads each pipe's system and length; F09 the fixtures' x and the floor;
  F10 saves fixtures and pipes with their ids; F16 counts each pipe's metres
  and its two end fittings; F18 shows the mistakes the model allows, such as
  a cold outlet feeding a hot inlet.
- The default view sits just above its 0.52 px per mm floor. Anything else
  that takes height from the canvas, such as F08's controls if they need a
  second row, must win the room back or bring the question to the owner.
