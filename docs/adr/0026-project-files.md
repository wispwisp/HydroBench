# 0026. Project files

- **Status:** Accepted
- **Date:** 2026-12-15

## Context

Until F10 a unit lives only as long as the window. The
[F10 design](../superpowers/specs/2026-12-15-f10-project-files-design.md)
lets the user save it to a `.hydro` file, open it again later, and be asked
before unsaved edits are thrown away. The tutorial (F13) ends with a save,
and the parts list, printout and schematic (F16-F18) name the unit after its
file.

Forces from earlier decisions: the model refuses what can't be built and ids
are never reused ([ADR 0015](0015-plumbing-model.md),
[ADR 0016](0016-placed-parts-and-designations.md),
[ADR 0022](0022-pipes-and-fixtures.md)); joint choices are keyed by the ids of
the two parts they join ([ADR 0021](0021-joints.md)); the undo stack holds
design edits only ([ADR 0017](0017-undo-and-redo.md)); live state is beside
the design and never saved ([ADR 0024](0024-live-state-beside-the-design.md));
every user action asks the gate
([ADR 0018](0018-user-actions-and-the-gate.md)); the core has no GUI
([ADR 0006](0006-core-and-app-layering.md)); code ported from Electricity
goes in test first ([ADR 0007](0007-porting-from-electricity.md)); new texts
come with ru and kk ([ADR 0011](0011-internationalization.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends
ADR 0018, which stays as written.

## Decision

### The format

- Version 1 (`ProjectFileVersion`), JSON written indented, by `projectfile.*`
  in `hydrocore`:

  ```
  root  { "format": "hydrobench-project", "version": 1,
          "lines": { "cold": LINE, "hot": LINE },
          "sides": [ PART + "host" ], "controller": PART,
          "sensors": [ PART + "x" ], "fixtures": [ { id, type, x } ],
          "pipes": [ { id, outlet, inlet, system, length } ],
          "joints": [ { key, way, sealings } ] }
  LINE  { "parts": [ PART ], "manifold": [ PART ], "end": PART }
  PART  { id, type, flipped, setPoint }
  ```

  Positions are mm, pipe lengths m, set points bar. Lists keep the model's
  order; joint choices are sorted by key, so the same design saved twice
  gives identical files. `controller` and `end` are absent when there is
  none; everything else is always written, so a later catalog default can't
  change a saved design.
- **Catalog ids, never names:** a file doesn't depend on the language.
  Catalog ids become part of the format: later features add ids but never
  rename or remove one without an upgrade step.
- **Ids are kept,** so joint keys come back with their parts. After reading,
  each counter is past every id of its kind in the file. The model makes no id
  past `MaxIdNumber`, the largest a file holds, so a saved file always reopens.
- **Unknown keys are ignored.** A missing or malformed required key, an id
  that isn't `p<n>`, `f<n>` or `pipe<n>` with n of one to nine digits, or a
  part of the wrong mount for its list refuses the file.
- **Upgrades:** a list of steps, each turning version n into n + 1, run
  before reading; empty in F10. A higher version is refused as newer, no
  version or below 1 is not a project file. `tests/core/data/v1-unit.hydro`
  is a version-1 file made by the app, frozen: never edited, opened by a test
  that checks every item in it. Version 2 proves its upgrade with the same
  file.

### Reading and replacing

- The reader places each thing in a fresh `Project` through the model's own
  `add...` calls, in the order the user would (line parts, manifold sections,
  ends, sides, controller, sensors, fixtures, pipes, joint choices), and each
  part must pass `Project::canUpdate` with its flip and set point. Anything
  refused refuses the whole file; the model stays the one place that knows
  what can be built.
- Only a fully read project goes on. The window drops the editor's transient
  state, then resets the simulation, then `Project::replace` makes its project
  take over the design and id counters; the old water goes first so the new
  design is never solved with the old live state. The undo stack is then
  cleared, and the file name, title and status message follow. A refused file
  changes nothing: design, undo history, live state and file name stay.
- Saves are atomic (`QSaveFile`): a failed save leaves an existing file as it
  was and an untitled unit untitled.

### What New and Open reset

- The file holds the design only, never live state (ADR 0024). New and a
  successful Open reset it with `Simulation::reset`: valves, fixtures,
  faults, damage, tanks, meters, puddles, the alarm, the risers and the
  time. The speed, Pause and the arrows' toggle stay.
- The undo stack is emptied (Ctrl+Z after Open does nothing). The scene drops
  its transient state (`EditorScene::dropTransientState`: selection, a pipe
  in progress, a move in progress; the pipe tool stays on) and recreates an
  item whose id now names a different part, so an opened `p1` that is a meter
  doesn't keep the old ball valve's handle.

### Changes, the title and the files

- **Only the undo stack counts as a change.** Opening a valve or switching a
  fixture never marks the unit. A number typed into the properties panel but
  not yet confirmed is sent first, so Save writes it and the prompt asks
  about it.
- **The title is built by hand:** the file name or "Untitled", `*` while the
  undo stack isn't clean, then " — HydroBench" (an em dash). Qt's `[*]`
  placeholder is not used: `windowTitle()` returns it raw, and the tests
  compare what the user sees. It is rebuilt on a language change.
- **Recent files:** at most 8, by `QFileInfo::absoluteFilePath`, newest first,
  opened and saved files both; a missing file leaves the list, a damaged one
  stays. The last folder used is remembered (`fileFolder`), Documents the
  first time.
- **The launch path:** `openFileOnLaunch` reads the first argument of
  `QApplication::arguments()` (Unicode on Windows, unlike `argv`) after the
  window shows, and opens it like Open...; the rest are ignored.
- **User actions:** `UserAction::Kind` gains `New`, `Open` and `Save`, which
  the menu asks the gate for (Open Recent as `Open`, Save As as `Save`) so
  the tutorial can steer them. Quit and the launch path don't ask.

## Rejected alternatives

- **Copying the model's internals in, with a separate validator** - a second
  copy of every placing rule, which would drift from the model's.
- **A binary format** - the roadmap asks for JSON that can be read, compared
  and upgraded step by step.
- **Qt's `[*]` placeholder and `setWindowModified`** - Qt warns when the
  title lacks `[*]`, and the shown text differs from `windowTitle()`.
- **A command-line parser** - it adds `--help` and `--version`, which
  nobody asked for; the first argument is enough.

## Consequences

- The file format is a contract: catalog ids stay, and a format change is a
  new version with an upgrade step and a new frozen fixture.
- A damaged or malformed file is refused, never half-opened.
- `EditorScene::dropTransientState`, `Simulation::reset` and `Project::replace`
  are the one way a window takes a design over; a later feature that adds
  design or live state must be taken over or reset there, and written in the
  file if it is design.
- F13 decides whether the tutorial starts when a file is given at launch.
