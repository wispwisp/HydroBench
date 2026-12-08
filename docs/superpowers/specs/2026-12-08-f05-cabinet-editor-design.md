# F05: cabinet editor, lines and parts (design)

Date: 2026-12-08 · Approved by the owner on 2026-12-08 · Roadmap: [F05](../../roadmap.md#f05-cabinet-editor-lines-and-parts).
Product design: [HydroBench](2026-12-04-hydrobench-design.md).

## Intent

F05 is where the user first builds something. A new project shows the cabinet
board with the cold and hot risers at the top and an empty line under each.
The user drags parts from the Components dock onto the lines, top to bottom,
the way the unit hangs in a flat. They can change the order, turn an arrowed
part against the flow, delete parts and undo any of it.

Getting the order and the direction right is the user's job. The editor
accepts any order, any direction and any mix of threads, because later
features simulate what was built and show what goes wrong (product design).
The editor refuses only what can't physically be built: a line that runs off
the board, a second part on a taken port, a gauge with nothing to screw into.

F05 also sets up three things that every later feature leans on:

- the model of lines and parts in `hydrocore`, which F06's joints, F07's pipes
  and F08's simulation build on;
- undo and redo;
- the action gate, which every edit passes through, so the tutorial (F13) can
  allow or refuse steps without changing the editor.

## Goals

### The board

```
  ┌─ cabinet board ───────────────────────────────────────────────┐
  │      Cold ┃                      Hot ┃            [controller] │
  │           ┃ riser                    ┃ riser                   │
  │      BV1 [ ]                    BV2 [ ]                        │
  │      F1  [ ]                    F2  [ ]                        │
  │      WM1 [ ]                    WM2 [ ]                        │
  │      CV1 [ ]                    CV2 [ ]                        │
  │      PRV1[ ]─PG1                PRV2[ ]─PG2                    │
  │      T1  [ ]─WA1                T2  [ ]─WA2                    │
  │          └[ M1  ][ M2  ]C1          └[ M3  ]C2                 │
  │                                                                │
  └────────────────────────────────────────────────────────────────┘
  ═══════[LS1]══════════════ floor ═══════════════════[LS2]═════════
```

- **Scene units are millimetres,** the pictures' units. Parts are drawn at
  their catalog size, so the board looks like a real cabinet.
- **The board** is one fixed size. It fits the tutorial unit (ADR 0014) with
  room for at least two more line parts on each line. The cold line's
  manifold has room for two 4-outlet sections, and the hot line's for a 4- and
  a 3-outlet section. No board-size choice.
- **The risers** come in at the top as short vertical pipe stubs: blue on the
  left, labelled "Cold", and red on the right, labelled "Hot".
- **The lines** run straight down from the risers. Each part's `in` and `out`
  ports sit on the line's axis. An empty line shows a faint dashed guide, so a
  beginner sees where parts go.
- **Joint gaps:** neighbours on a line are 30 mm apart, between the riser and
  the first part too. The gap is where F06 draws the joint. Positions are
  worked out from the order, so F06 can give each joint its own length without
  re-laying anything.
- **The floor** is a band under the board that runs past it on both sides,
  where F07 will later put fixtures. In F05 only floor sensors go there.
- **Designations** are printed next to each part (see below).

### Where each part goes

| Part | Goes | How it sits |
|---|---|---|
| Ball valves, motorized valve, Y-strainer, meter, meter spacer, check valve, reducer, tee | On a line, between two neighbours, above the line's manifold if it has one | Ports on the line's axis, `in` up (or down when flipped) |
| Manifold sections (2, 3, 4 outlets) | At the bottom of a line, joined end to end to the right | Horizontal, outlets down. The first section's `in` is one joint gap right of the line's axis and one joint gap below the bottom of the line, where F06 puts the ¾″ elbow |
| Manifold cap, air vent | On the free right end of a line's manifold, one per line | Thread on the left, one joint gap right of the last section's `out` |
| Gauges, arrestor, plugs | On a free side port: a tee's branch or the reducer's gauge port | Thread on the left, one joint gap right of the port, sticking out to the right |
| Leak controller | Its fixed place on the board, top right, clear of both lines. One per project | Upright |
| Floor sensor | Anywhere along the floor, not on another sensor. Any number | On the floor line |

- **Every joint has its gap,** side ports and the manifold's end included, so
  F06 has room for the bushing under a gauge or the adapter under an air vent.
- **Fixtures stay in the palette but don't drag yet:** their entries start no
  drag until F07 places them.
- **Threads aren't checked here.** A ½″ arrestor dropped on the reducer's ¼″
  gauge port is accepted. F06 picks the fitting each joint needs and flags a
  joint that no fitting can make.
- **Wrong order and direction are accepted.** For example, a manifold
  straight under the riser, or two meters.

### Dropping, moving, deleting

- **Dropping a line part** onto the board picks the nearer line, then the gap
  nearest the cursor. The part goes in there, and the parts below move down.
  A gap below the manifold counts as the gap just above it.
- **While dragging,** a translucent preview shows where the part will go.
  The preview is red where the part would be refused, and the drop says why
  in the status bar.
- **Refusals,** each with a hint in the status bar:
  - the line, with its manifold, would run past the board's bottom;
  - a manifold section would run past the board's right edge, or into the
    hot line's space;
  - a side part with no free side port under it ("Gauges, arrestors and plugs
    go on a tee or on the reducer's gauge port", "That port is taken");
  - a cap or vent with no manifold on the line, or with its end already
    closed;
  - a second leak controller;
  - a sensor dropped off the floor, or onto another sensor;
  - anything dropped outside the board and the floor.
- **Moving:** drag a placed part. The same rules apply as for a drop: a line
  part to any gap on either line, a section along either manifold, a side
  part to another free side port, a cap to the other line's free end, a
  sensor along the floor. The controller has one place and doesn't move.
- **A host carries its side part:** moving a tee or a reducer moves the gauge,
  arrestor or plug on it.
- **Deleting** closes the gap. Deleting a tee or reducer also deletes its side
  part. Deleting a line's last manifold section, or moving it to the other
  line, also deletes its cap. One undo brings all of it back. Delete works by the Delete key while the canvas has
  focus, from Edit → Delete and from the context menu.

### Flip

- Only parts with an arrow can be flipped: the Y-strainer, the meter, the
  check valve and the reducer.
- Flip mirrors the picture top to bottom, so the arrow points up. Water then
  enters at the bottom port and leaves at the top one. The reducer's gauge
  port stays on the right.
- Edit → Flip and the context menu flip the selected part. The menu item is
  disabled for parts without an arrow.

### Designations (builder's call)

- Each part type gets a short Latin prefix in the catalog (a new
  `designation` field in `parts.json`):

  | Prefix | Part types |
  |---|---|
  | BV | Ball valve, ball valve with union |
  | MV | Motorized valve |
  | F | Y-strainer |
  | WM | Meter |
  | S | Meter spacer |
  | CV | Check valve |
  | PRV | Reducer |
  | PG | Gauges |
  | WA | Arrestor |
  | T | Tee |
  | M | Manifold sections |
  | C | Manifold cap |
  | AV | Air vent |
  | P | Plugs |
  | LC | Leak controller |
  | LS | Floor sensor |

- Numbers run per prefix in board order: the cold line from top to bottom
  (each side part right after its host, manifold sections left to right,
  then the cap), then the hot line in the same way, then the controller,
  then the sensors from left to right.
- Designations are worked out, never stored, so they renumber after every
  edit (as in Electricity).
- They stay the same in every language. A label that changes with the
  language would no longer match a printed parts list or schematic.
- They are printed small, left of a line part and above a side part, a
  section or a sensor.

### Selection and the properties panel

- A click selects one part and shows a selection outline. A click on the
  empty board clears the selection.
- **The properties panel** is a dock on the right, titled "Properties". It
  shows the selected part's:
  - picture, name and designation;
  - rated pressure, "16 bar". Gauges, the controller and the sensor have
    none. The value is the part type's default (the owner chose generic
    parts).
  - scale for a gauge, "0–10 bar";
  - direction for an arrowed part, "With the flow" or "Against the flow";
  - **set point** for the reducer, a spin box in bar from 1.5 to 6.0 in
    0.1 bar steps, 3.0 by default (ADR 0014). Changing it is undoable.
- With nothing selected it says "Select a part to see its properties."
- Nothing in it needs hydraulic knowledge to build a unit: the set point
  already has a sensible default.

### Canvas

- Wheel zoom around the cursor; pan with the middle button or Space with the
  left button.
- Fit shows the board and the floor in the window. The view refits on
  resize until the user zooms or pans. View → Fit (Ctrl+0) fits again.

### Undo and redo

- Every edit is undoable: place, move, delete, flip and set point.
- Edit → Undo (Ctrl+Z) and Edit → Redo (Ctrl+Shift+Z and Ctrl+Y on every
  platform). The menu texts are plain "Undo" and "Redo", with no command
  names, so nothing goes stale after a language switch (Electricity's
  lesson).
- Undo of a delete restores the part under its old id. Ids are never reused.

### The action gate

- Every edit the user tries is described as a user action and asked of the
  gate before anything changes: place, move, delete, flip, edit, undo and
  redo. Selecting, viewing, language and theme never ask.
- With no gate set, everything passes. F05 has no real gate: tests prove a
  refusing gate stops each action and its hint reaches the status bar. The
  tutorial brings the real one in F13.

### Languages and theme

Every new text (menus, hints, panel labels, the riser labels) is in Russian
and Kazakh, and follows a language switch at once. The board, the parts and
the selection read on both the dark and the light theme.

## Non-goals

- Joints, fittings and sealing (F06), pipes and fixtures (F07), the live
  simulation with valve handles and gauge readings (F08), leaks (F09),
  saving and opening (F10).
- Choosing a product or brand for a placed part (the owner chose generic
  parts; the brand is chosen in the parts list, F16), and editing ratings
  (F14).
- Copy and paste, multiple selection, rotating parts, choosing the board
  size, a second cabinet.
- The tutorial's highlight rings (`ringoverlay.*`): the roadmap lists them
  under F05's ports, but only the tutorial uses them, so they move to F13
  (builder's call).

## Anti-goals

- An editor that refuses a wrong order, a backwards part or mismatched
  threads. Those are the mistakes the app teaches with.
- A basic flow that asks for hydraulic numbers.
- Gaps or overlaps on a line after an insert, move or delete.
- An edit that bypasses the gate or the undo stack.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). The model
  lives in `hydrocore` with no GUI (ADR 0006).
- Red/green TDD. Ported code comes in test first (ADR 0007, ADR 0008).
- GUI tests run offscreen. The offscreen platform never delivers a real drag,
  so the tests send the canvas the drag events Qt would (Electricity's
  lesson). The smoke run under Xvfb does one real drag with `xdotool`.
- The F04 pictures are used unchanged. Flip and placement are done by the
  scene.

## Approaches

**How the lines are kept** (builder's pick, the owner agreed):

- ***A. Each line is an ordered list:*** **chosen.** A line holds its parts
  top to bottom, and positions are worked out from the order. Inserting
  pushes parts down and deleting closes the gap, with no extra code. Side
  parts belong to their host's port, and manifold sections are an ordered
  list at the line's bottom. F06's joints sit between neighbours in the list,
  and F08 turns the lists into the water network.
- *B. Free placement with snapping.* Rejected. Pushing parts down needs
  hand-written code, gaps can open, and "past the bottom" gets fuzzy.
- *C. A general network of ports and connections.* Rejected. It is ready for
  branches the unit doesn't have, since each manifold outlet feeds one
  fixture: more code with no visible gain.

**Products on placed parts** (the owner chose A):

- ***A. Generic parts:*** **chosen.** A placed part is a catalog type. The
  panel shows the type's default rating, the lowest among its products, so
  the simulation never calls a weak part fine. The brand is chosen in F16.
- *B. A product per part.* Rejected. It makes F16's one-brand list a bulk
  swap and needs fallbacks where a brand has no product.
- *C. One brand for the whole project.* Rejected. It brings F16's choice
  forward.

## Decided by the owner

- Generic parts: no product or brand on a placed part in F05.
- Ordered lists for the lines.
- From the roadmap: top-to-bottom lines, insertion between neighbours, the
  refusal past the board's bottom, side parts on a tee or the reducer's port,
  manifold sections end to end, the controller on the board, sensors on the
  floor, Flip for arrowed parts, designations, zoom, pan and fit, the
  properties panel with the rating and the reducer's set point, undo and
  redo, and the action gate.

## Builder's calls

- The board layout above: millimetre units, 30 mm joint gaps, the floor
  band, the manifold one gap right of the line's axis, the controller's
  fixed place. Exact sizes go in the plan.
- The cold line on the left and the hot on the right. Manifolds extend to
  the right; no mirrored pictures.
- A line part dropped below the manifold goes just above it, instead of
  being refused.
- Threads aren't checked in F05; F06 does it.
- One leak controller per project, at a fixed place.
- Latin designation prefixes, the same in every language, numbered in board
  order.
- The set point range 1.5–6.0 bar. Common for ½″ membrane reducers, but not
  yet checked against a source: Valtec's VT.089 passport is the source to
  check (this session's tools could not read the PDF). The plan's first
  task verifies it, and the passport's range wins if it differs. If the
  passport still can't be read, 1.5–6.0 stays and the ADR marks it as
  unverified, never as sourced.
- Side parts and caps sit one joint gap from their port; fixtures don't drag
  until F07; a cap goes with its line's last section.
- The tutorial's highlight rings move to F13.

## Tests

- **Core unit tests:**
  - insert, move and delete keep each line in order with no gaps;
  - every refusal above returns its reason;
  - side parts, manifold sections, caps, the controller and sensors;
  - a host taking its side part along, and the last section its cap;
  - flip;
  - set point range;
  - ids never reused;
  - designations in board order;
  - the computed positions: ports on the axis, 30 mm gaps.
- **Undo commands:** each command's undo and redo restores the model
  exactly, ids included.
- **Scenario test (roadmap):** drag a ball valve, a strainer, a meter and a
  check valve onto the cold line. Assert their order and designations in the
  model. Drop a reducer between the meter and the check valve, and assert it
  went in there. Flip the meter. Undo and redo. Delete. Screenshots at each
  step.
- **More GUI tests:**
  - a gauge onto the reducer and an arrestor onto a tee;
  - two manifold sections and a cap;
  - the controller, and a sensor on the floor;
  - a drop past the board's bottom refused with its hint;
  - moving a part by drag;
  - the Delete key, and Flip from the context menu;
  - the set point in the properties panel, with undo;
  - a refusing gate for each action.

  Screenshots on dark and light, and in Russian and Kazakh for the hints and
  the panel.
- **Smoke:** the real binary under Xvfb, with one real palette drag by
  `xdotool`, and the screenshot inspected.

## ADRs

New ADRs, numbered from 0015:

- **The plumbing model:** lines as ordered lists, ports and placed parts, the
  side ports, manifold and floor. The model refuses only what can't be built.
- **Undo and redo:** commands for edits only, plain texts, the shortcuts.
- **Placed parts and designations:** ids never reused, designations worked
  out in board order, the catalog prefixes.
- **Palette drag and drop:** the drag data, previews, and headless drop
  tests.
- **User actions and the gate.**

ADRs 0013 and 0014 stay as they are, since ADR 0001 never rewrites an
accepted ADR and neither decision changes. The new `designation` field is
recorded in the designations ADR, and the set point range with its source
(or the note that it is unverified) in the plumbing model ADR.

## Ports

From Electricity, renamed and cut down to what lines need:

- `editorscene.*`, `canvasview.*`, `sceneitems.*`, `editcommands.*`,
  `propertiespanel.*`, `actiongate.h`, `useraction.h`;
- the palette's drag start and MIME data;
- the `Project` patterns: ids never reused, placement checks that return a
  reason, one `changed()` per edit;
- tests: `tst_placing`, `tst_editing`, `tst_editcommands`, `tst_gate`, and
  the GUI drag helpers.

Electricity's rails, busbars, wires, loads, enclosures and supply aren't
ported.

## Left to the builder

The exact board and floor sizes, the controller's place, how the scene draws
the selection, the preview, the dashed guide and the labels, the hint
wording, the model's types and names, the MIME type, and how the tests are
split across files.
