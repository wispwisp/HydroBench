# 0024. Live state beside the design

- **Status:** Accepted
- **Date:** 2026-12-11

## Context

From F08 the unit has a state that is not part of its design: whether each
valve is open, whether each fixture is on, how full each cistern's tank is,
how many litres each meter has counted, and how much simulated time has run
([F08 design](../superpowers/specs/2026-12-11-f08-live-simulation-design.md)).
The user changes it by clicking a valve's handle or a fixture's button, and
time changes it as it runs. The hydraulic solve that reads it is
[ADR 0023](0023-hydraulic-simulation-engine.md).

The design asks that opening valves and switching fixtures are experiments,
not edits: they don't go on the undo stack, and undo and redo never change
them, while an edit that changes the water is undone as before and the water
follows the restored design. Yet the state belongs to its object for as long
as the object exists in the session: moving, flipping or editing a part,
moving a fixture, or deleting it and undoing the deletion keeps its valve,
button, tank and meter. It is not saved: F10's files store the design only.
The tutorial (F13) must be able to ask for "open BV1" or "turn on the mixer".

Forces from earlier decisions: the `Project` is the design and emits
`changed()` after every mutation, which the scene follows
([ADR 0015](0015-plumbing-model.md),
[ADR 0017](0017-undo-and-redo.md)); ids are never reused
([ADR 0016](0016-placed-parts-and-designations.md),
[ADR 0022](0022-pipes-and-fixtures.md)); undo commands copy what they remove
whole, parts with every field ([ADR 0017](0017-undo-and-redo.md)); every
user action asks the action gate
([ADR 0018](0018-user-actions-and-the-gate.md)); the main toolbar ends in the
pipe-system drop-down and the default view just keeps its 0.52 px per mm
(ADR 0022). The core never reads the clock
([ADR 0006](0006-core-and-app-layering.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADRs
0017, 0018 and 0022, which stay as written.

## Decision

### State by object id, in the `Simulation`

- The live state lives in `Simulation` (`hydrocore`), beside the `Project`,
  not in it: valves by `"<id>#<outlet>"` (outlet 0 a part's own valve, n the
  valve on a manifold section's `outlet-<n>`), fixtures on or off and
  cisterns' levels by fixture id, meters' litres by part id, and the elapsed
  simulated time.
- **A missing entry is the starting state.** Nothing is written until the
  user or time changes it.
- **Entries are kept after their object is removed,** so undoing a deletion,
  which brings the object back under its old id, brings back its valve,
  button, tank and meter. Since ids are never reused, a newly dropped part or
  fixture always starts in its starting state.
- **Never undoable:** a click on a handle or a button is not an edit. It
  pushes no command, and undo and redo never change it. An edit is undone as
  before, and the water follows the restored design.
- **Not saved:** F10's files store the design only; opening one starts every
  object in its starting state.
- The `Simulation` solves on every `Project::changed()` and every setting
  that changes, and emits `solved()`; the scene follows `solved()` and
  `advanced()` and shows the water (`EditorScene::showWater`). The main
  window creates the `Simulation` before the scene, so it has solved when the
  scene redraws on a change. The drag preview's scratch project
  ([ADR 0020](0020-editor-layout-and-live-preview.md)) has no `Simulation`.

### Starting states

- Every valve starts closed, except motorized valves, which start open: they
  are normally open, and F09's controller shuts them. So ball valves (both
  kinds) and every manifold outlet's valve start closed, and an unused outlet
  pours only if the user opens it. The catalog's `valve` field says which
  (ADR 0023).
- Fixtures start off; a cistern starts full; meters start at 0 L.

### Clicks on handles and buttons

- Valves (both ball valves, the motorized valve's knob, each manifold
  outlet's valve) have a handle; every fixture has a round button the app
  draws (owner's decision, 2026-12-11): radius 13 mm, centred 15 mm in from
  the picture's right and bottom, clear of every fixture's inlets; off, a
  dark disc (`#1e2226`) with a white power symbol (a broken circle and a short
  bar), which reads on white appliances and on the dark board; on, filled in
  `Theme::coldWaterColor()` with the same symbol. A click on a handle opens
  or closes its valve; a click on a fixture's button switches it. A click on
  a full cistern's button flushes it; while it fills, a click does nothing
  and asks nothing.
- **A click** is a press and release without moving past the drag distance.
  A drag that starts on a handle or a button moves the part or fixture, as a
  drag anywhere on it does. The press selects, as before, so the click that
  switches also selects. With the pipe tool on, every press belongs to the
  tool and nothing switches.
- Handles take clicks over at least `PartItem::HandleTarget` 18 mm each way,
  centred on the handle and clipped to the picture, never over another
  handle; a button within 16 mm of its centre, a circle, not a square.
- **The pointer** is a pointing hand over a handle whose valve a click would
  switch and over a fixture's button, while the pipe tool is off and nothing
  is being moved; elsewhere it is as before (owner's decision, 2026-12-11).
- **Each switching click asks the gate first,** through `Editor::allowed`.
  `UserAction::Kind` gains `SetValve` (`id`, `valveOutlet`, and `on`: to
  open it) and `SwitchFixture` (`id`, and `on`: to turn it on). `valveOutlet`
  is 0 for the part's own valve and n for a manifold section's `outlet-<n>`;
  it is not called `outlet` because `UserAction` already has `PortRef outlet`
  for pipes. A refused click changes nothing and shows the gate's text.
- The time controls and the arrows' toggle never ask the gate.

### One change per undo step

`ChangeBatch` holds back `Project::changed()` until the outermost batch on
the project ends, then emits it once if anything changed meanwhile. Every
command's `undo()` and `redo()` opens one, so each undo or redo step ends in
one solve and one routing, however many model calls it makes (removing a
manifold section with three pipes on it, or undoing that).

### Time and the Simulation toolbar

- The Simulation toolbar (`simulationToolBar`, not movable) is a toolbar of
  its own, in the same row as `mainToolBar`, after it. It holds a "Time"
  label and four exclusive checkable actions: Pause, ×1, ×10, ×60.
- A 50 ms timer (`simulationTimer`) calls `Simulation::step(0.05 × speed)`;
  Pause stops it. Every launch starts at ×1, so meters and cisterns move at
  the real rate; the choice is not saved.
- Paused, a click still opens a valve or starts a fixture, and the pressures
  and flows show at once; only what counts with time (meters, a cistern's
  tank) waits.
- It is its own toolbar, not part of `mainToolBar`, because `mainToolBar`'s
  last item is the pipe-system drop-down. In the same row, the default view
  keeps its 0.52 px per mm.

### Readings and arrows

- **Readings are always shown, zero included** ("0.0 bar", "0.0 L"): they
  are what the instruments show (owner's decision, 2026-12-11). A gauge's
  needle and its number beside it, stopping at its scale; a meter's litres
  beside it, below 0 when it runs backwards; a running fixture's L/min under
  it, and a pouring port's in red, both only from `MinShownFlow`
  (ADR 0023). One decimal, in the UI language's number format; they follow a
  language switch at once. Readings and pour labels carry
  `PartItem::ReadingKey`.
- **A pour label** starts 4 mm right of and below its port. One that would
  cover an earlier label moves down below it, so the pours of neighbouring
  outlets stack in rows in port order, never overlapping, each row still
  starting at its own port.
- **Flow arrows** run along each pipe where water flows, pointing with it.
  View → Show flow arrows (`flowArrowsAction`) hides only the arrows; it is
  on by default and remembered in the settings, like the theme.

### Changes to existing tests, approved by the owner

- `tst_gate::viewingNeverAsks` clicks the ball valve's top thread instead of
  its middle, which is now its handle; all its assertions are kept.
- `tst_canvas`'s shared `texts()` helper skips instrument readings and pour
  labels (they carry `PartItem::ReadingKey`), so `followsTheModel` and
  `languageSwitchKeepsDesignations` keep every assertion.

### What this amends

- ADR 0017: every command's `undo()` and `redo()` runs in one `ChangeBatch`,
  so each step emits one `changed()`. Valve and fixture clicks are not
  commands.
- ADR 0018: `UserAction` gains `SetValve` and `SwitchFixture` and the fields
  `valveOutlet` and `on`; the scene asks the gate through `Editor::allowed`
  for these clicks, which are not edits.
- ADR 0022: the simulation controls are on a toolbar of their own in the same
  row, not on `mainToolBar`.

## Rejected alternatives

- **The state in the `Project`, on each placed part or fixture** — undo
  commands copy parts whole, so an undo would set a valve back; every click
  would be a model change, routed and re-solved as an edit; and F10 would
  have to leave it out of the files.
- **Valve and fixture clicks as undoable commands** — the design says they
  are experiments, not edits; an undo meant for an edit would turn water off,
  and the undo stack would fill with clicks.
- **Forgetting an object's state when it is removed** — undoing a deletion
  would bring a valve back closed and a meter back at 0, so undo would change
  the live state.
- **The time controls on `mainToolBar`** — they would push the pipe-system
  drop-down off the end of the toolbar, where `tst_piping` pins it.
- **A second toolbar row** — it costs the default view its 0.52 px per mm.
- **Readings hidden while 0** — a dry gauge shows 0 on its dial too; the
  owner chose always shown.

## Consequences

- Undo stays about the design, and the water always follows what the undo
  stack restores.
- F10 resets the live state on New and Open; the files never carry it.
- F13's tutorial can wait for "open BV1" or "turn the mixer on" by filtering
  `SetValve` and `SwitchFixture` on `id`, `valveOutlet` and `on`.
- F09's controller can shut the motorized valves through
  `Simulation::setOpen` without asking the gate: it is not the user acting.
  F11's riser readout and pressure buttons have `simulationToolBar` to join.
- Kept entries of removed objects stay for the session; they are a few
  bytes each.
- Time runs at ×1 in every window from its start, so a GUI test never
  asserts a fixed number for what counts with time: it compares with the
  simulation's own value, or clicks Pause first and measures from there.
