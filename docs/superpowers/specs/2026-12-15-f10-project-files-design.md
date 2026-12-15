# F10: project files (design)

Date: 2026-12-15 · Roadmap: [F10](../../roadmap.md#f10-project-files).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Outputs", save
and open.
Builds on: [F05](2026-12-08-f05-cabinet-editor-design.md) (the model, ids,
undo, the gate), [F06](2026-12-10-f06-joints-design.md) (joint choices),
[F07](2026-12-10-f07-pipes-and-fixtures-design.md) (fixtures and pipes),
[F08](2026-12-11-f08-live-simulation-design.md) and
[F09](2026-12-14-f09-leaks-and-leak-protection-design.md) (the live state
that files never carry).

## Intent

Until now a unit lives only as long as the window. F10 lets the user keep it:
save it to a `.hydro` file, come back to it later, and give the file to
someone else, who opens it in whichever of the three languages they use. The
app asks before it throws away unsaved work, keeps a short list of recent
files, and opens a file it is given at launch, so "Open with → HydroBench" in
the file manager works.

Why: a beginner builds a unit over more than one sitting, and a professional
keeps one unit per flat. The tutorial (F13) ends with a save, and the parts
list, printout and schematic (F16–F18) name the unit after its file.

## Goals

### What the user sees

```
 File  Edit  View  Settings  Language
┌──────────────────────────────┐
│ New                   Ctrl+N │
│ Open…                 Ctrl+O │
│ Open Recent                ▸ │   kitchen.hydro
│──────────────────────────────│   Абая 10.hydro
│ Save                  Ctrl+S │   …up to 8
│ Save As…        Ctrl+Shift+S │
│──────────────────────────────│
│ Quit                  Ctrl+Q │
└──────────────────────────────┘

Window title:  kitchen.hydro* — HydroBench      (* while there are unsaved edits)

┌ HydroBench ─────────────────────────────────┐
│ Save changes to kitchen.hydro?              │
│                [Save] [Don't Save] [Cancel] │
└─────────────────────────────────────────────┘
```

- **File menu,** first in the menu bar: New, Open…, Open Recent, Save,
  Save As…, Quit, with the shortcuts above, set explicitly because Windows
  has no standard key for Save As or Quit.
- **New** gives the empty board the app starts with.
- **Open… and Save As…** use the system's file dialog where there is one,
  filtered to HydroBench projects (`*.hydro`). They start in the last folder
  used for opening or saving, or in Documents the first time.
- **Save** writes to the unit's file; on a unit that has none it is Save As.
- **Save As** adds `.hydro` to a name that doesn't end with it, also to a
  name with a dot such as "ул. Абая 10", and if that names an existing file,
  asks Qt's own question whether to replace it.
- **The title** names the file, or "Untitled" for a unit never saved
  (owner): "Untitled — HydroBench", and "Untitled* — HydroBench" once
  edited. `*` shows while the design differs from the file, or, for a unit
  never saved, while it has edits. "Untitled" follows a language switch.
- **Open Recent** lists the last 8 files opened or saved, newest first, by
  file name, with the full path as the item's status tip; it is disabled when
  empty. A file that no longer exists shows "Can't find kitchen.hydro; it was
  moved or deleted." and leaves the list. A damaged file shows the damaged
  message below and stays.
- **Opening a file at launch:** `hydrobench path/to/kitchen.hydro` (what
  "Open with" runs) opens the file once the window is up, exactly as Open…
  would: it joins the recent list and its folder becomes the last folder. A
  file that can't be opened shows the same message as Open… over the empty
  board. On a first launch the language chooser comes first.

### The unsaved-changes prompt

- Asked before New, Open…, an Open Recent item and closing the window (Quit,
  the window's close button), only when the design has edits not yet saved.
- Save / Don't Save / Cancel; Save is the default, Esc is Cancel.
- Save on a unit with no file opens Save As; cancelling that, or a save that
  fails, cancels the whole action, so nothing is lost.
- **Only design edits count:** what is on the undo stack. Opening a valve,
  switching a fixture, a fault, a mop or a reset is live state (ADR 0024) and
  never marks the unit modified. Undoing back to the saved point clears the
  `*`.
- **A typed value counts.** A number typed into the properties panel but not
  yet confirmed (the focus still in the box when Ctrl+S, Ctrl+N or Ctrl+Q is
  pressed) is sent first, so Save writes it and the prompt asks about it.

### Messages

- A file from a newer version: "kitchen.hydro was saved by a newer version
  of HydroBench. Update the app to open it."
- A file that isn't a HydroBench project, can't be read, or describes
  something the model refuses: "kitchen.hydro is not a HydroBench project
  file, or it is damaged."
- A save that fails: "Can't save kitchen.hydro: <the system's reason>." The
  existing file is unchanged, and an untitled unit stays untitled.
- In every case the design on screen stays exactly as it was.

### New and Open start the water fresh

New, and an Open that succeeds, replace the design and then reset every piece
of live state to its starting state, as on launch: valves, fixtures, faults,
damage, cistern tanks, meters, puddles, the controller's alarm, the riser
pressures and the simulated time. The speed and pause buttons and the flow
arrows' toggle stay as the user set them. The undo stack is emptied, the
selection, a pipe in progress and a move in progress are dropped (the pipe
tool itself stays on), a showing hint goes, and the status bar shows the idle
text for the new unit.

### What a file holds

The design, and nothing else:

- each line's parts top to bottom (id, catalog type, flipped, set point),
  its manifold sections left to right, and its cap or vent;
- side parts with their host's id; the controller; the floor sensors with
  their x, in the order placed;
- the fixtures (id, type, x), in the order placed;
- the pipes (id, outlet, inlet, system, length), in the order added;
- the joint choices the user made (ADR 0021), by joint key: the way and the
  sealing of each seal.

Everything refers to catalog ids, never to names or designations, so a file
opens the same in every language. Designations, layout, joints' fittings,
routes and every simulated value are worked out again from these. Units are
the model's: mm for positions, m for pipe lengths, bar for set points.

A sketch of the shape (exact keys are the builder's):

```json
{
  "format": "hydrobench-project",
  "version": 1,
  "lines": {
    "cold": { "parts": [ { "id": "p1", "type": "ball-valve" },
                         { "id": "p4", "type": "reducer", "setPoint": 3 }, … ],
              "manifold": [ { "id": "p8", "type": "manifold-3" } ],
              "end": { "id": "p9", "type": "manifold-cap" } },
    "hot":  { … }
  },
  "sides": [ { "host": "p6", "id": "p7", "type": "arrestor" } ],
  "controller": { "id": "p12", "type": "leak-controller" },
  "sensors": [ { "id": "p13", "type": "floor-sensor", "x": 120 } ],
  "fixtures": [ { "id": "f1", "type": "kitchen-mixer", "x": 640 } ],
  "pipes": [ { "id": "pipe1", "outlet": { "id": "p8", "port": "outlet-1" },
               "inlet": { "id": "f1", "port": "cold" },
               "system": "pex-16", "length": 3.5 } ],
  "joints": [ { "key": "p1|p2", "way": "union", "sealings": [ "flax-paste", "gasket" ] } ]
}
```

### Ids

Ids in the file are kept, so joint choices, whose keys name the parts on both
sides, come back with them. After opening, each id counter is set past every
id of its kind in the file, so a new part never takes an existing id. Ids
freed by deletions before the save may be used again after opening; nothing
remembers them, since the live state and the undo stack start fresh.

### Versions

- Version 1. A file with a higher version is refused with the newer-version
  message; one with no version, or below 1, is not a HydroBench project.
- The upgrade machinery is in place from the start: a list of steps, each
  turning version n into n + 1, run before reading. In F10 the list is empty.
- **The upgrade scaffold:** a version-1 file made by the app goes into the
  test data, with a test that opens it and checks every part, fixture, pipe
  and joint choice in it. The file is never edited afterwards; when version 2
  arrives, the same test proves the upgrade from 1, and a version-2 file
  joins it.
- Catalog ids become part of the format: later features (F19 above all) add
  ids but never rename or remove one without an upgrade step.

### Languages

Every new text in Russian, Kazakh and English: the menu, the prompt, the
messages, the title's "Untitled", the file filter. Qt's own file dialog texts
are already translated (F03); the replace question uses Qt's own wording in
the `QFileDialog` context, which F03's list already covers or gains.

## Non-goals

- Saving any live state: valve positions, faults, puddles, meters, time
  (ADR 0024).
- Autosave, backups, crash recovery.
- A registered file association or an installer: "Open with" works by
  choosing the executable.
- One running app receiving files: each "Open with" starts its own window.
- Dropping a `.hydro` file onto the window.
- Opening part of a damaged file, or repairing it.
- Opening Electricity's `.panel` files.
- Exports (F16–F18).

## Anti-goals

- Work lost without a question: any path that replaces or closes a design
  with unsaved edits without asking.
- A half-opened design: a file that is refused leaves the window exactly as
  it was, design, undo history, live state and file name included.
- A failed save that damages the file already on disk.
- A reopened design that differs from the saved one in anything the user
  set: order, flips, set points, sealings, pipe systems and lengths.
- A file that depends on the UI language.
- Live state carried across New or Open: the old unit's puddles, alarm,
  meter counts or open valves showing on the new one.
- A valve click marking the unit as modified.
- A first launch that is harder: with no file given, launch is exactly as
  today.

## Constraints

- C++20, static Qt 6.12, Qt Widgets (ADR 0005). Reading and writing files
  live in `hydrocore` with no GUI (ADR 0006), covered by unit tests; the
  menu, dialogs, prompt, recent list and launch path live in the app.
- Red/green TDD (ADR 0008); GUI tests offscreen, driving the File menu, the
  dialogs and the prompt by real clicks and keys, with screenshots inspected.
  Ported code goes in test first (ADR 0007): the ported tests compile against
  an empty stub and fail on their assertions before the code comes over.
- The MSVC rules in `docs/windows-ci.md`, starting with no raw `u"…"` literal
  where a `QStringView` is expected (`u"…"_s` instead), the doc's grep before
  the work is reported done, typing into a `QFileDialog` only once its file
  name field has the focus, and the Clang build before a push.
- Cyrillic file names and folders work on Windows and Linux: the launch path
  comes from Qt's own argument list, which Windows gives in Unicode, never
  from `argv`.
- Saves are atomic (`QSaveFile`).
- New settings (recent files, last folder) go through `Settings`, and the GUI
  tests keep using their isolated settings.
- No GUI test may leave a modal prompt waiting: tests that close a window
  with edits answer the prompt.
- **Existing tests:** no expected value changes, except the two title
  checks the owner approved (below). If an existing test turns out to pin
  something else F10 changes, the builder stops and asks.

## Approaches

**A. Read the file through the model's own edits (chosen).** The reader turns
the JSON into a fresh, empty project by placing each thing as the user would:
line parts top to bottom, sections left to right, caps, side parts, the
controller, sensors, fixtures, pipes, then joint choices. The model's checks
refuse anything that can't be built, and the reader adds the few checks that
placing doesn't make (a set point in range, a flip only on a part with an
arrow). Only when the whole file is read does the window's project take over
the new one's state; then the live state resets and the undo stack empties.
This is Electricity's tested pattern, the model stays the one place that
knows what can be built, and a refused file never touches the window.

**B. Copy the model's internals straight in.** A friend function would write
and read the lists as they are, with a separate validator. It is faster to
write but needs a second copy of every placing rule to catch a damaged file,
and the two would drift apart.

**C. A binary format.** Ruled out: the roadmap asks for versioned JSON, which
can be read, compared and upgraded step by step.

For the launch path, the app reads the first argument after Qt has taken its
own options; a command-line parser would add `--help` and `--version`, which
nobody asked for.

## Decided by the owner (2026-12-15)

- The short design as proposed: approach A, the File menu, the prompt on New,
  Open, Open Recent and close, only design edits counting, the messages, the
  gate.
- **Opening a file given at launch is in F10** ("Open with").
- **A unit never saved is titled "Untitled — HydroBench"** (translated), with
  `*` after "Untitled" once edited, rather than plain "HydroBench".
- **Two existing tests change their expected title, approved:**
  `tst_mainwindow`'s launch test expects "Untitled — HydroBench", and
  `tst_preferences`' Kazakh check expects Kazakh's "Untitled" followed by
  " — HydroBench". Every other assertion in them stays.

## Builder's calls

- **The gate:** New, Open (also Open Recent) and Save (also Save As) become
  user actions that ask the gate (ADR 0018), so the tutorial (F13) can steer
  them. Quit and the launch path don't ask.
- **Quit** (Ctrl+Q) is in the File menu, as in Electricity.
- **The title text is what is shown:** the `*` is put in by the app rather
  than through Qt's `[*]` placeholder, which `windowTitle()` returns raw, so
  the tests compare exactly what the user sees.
- **Recent files:** 8, by absolute path; opened and saved files both join.
- **The first folder** is Documents; afterwards the folder of the last file
  opened or saved, in any of the ways above.
- **Unknown keys are ignored**; missing or malformed required keys refuse the
  file. Values a catalog default could supply (a set point) are always
  written, so a later catalog change doesn't change a saved design.
- **More than one launch argument:** the first is opened, the rest ignored.
- **The launch file** is opened after the window shows, so its messages
  appear over the window. F13 decides whether the tutorial starts when a file
  is given at launch; F10 notes it in F13's roadmap entry.
- **One ADR, 0026, "Project files":** the format, ids, versions and upgrade
  steps, catalog ids as part of the format, reading through the model, atomic
  saves, what resets on New and Open, what counts as a change, the launch
  path. It amends ADR 0018 (the new user actions).
- **Roadmap:** F10's entry gets its design and plan links; F13's notes the
  launch path.

## Scenario test

From the roadmap, plus the launch path. Each case builds its unit through the
editor and drives the File menu by clicks; screenshots at each step.

1. **Save, New, Open gives back the same unit.** Build a small unit: a cold
   line with a ball valve, a reducer with a changed set point, a flipped
   check valve and a manifold section with a cap; one joint set to the union
   way with a non-default sealing; a fixture with a pipe of a non-default
   system and length. Save As to a temporary folder by typing a name in the
   dialog: the file exists with `.hydro`, and the title names it without
   `*`. Choose New: the board is empty, the title is untitled. Open the file:
   assert the design equals the one saved, list by list and field by field,
   and that a part placed next gets an id past every id in the file.
2. **Live state starts fresh.** Open a valve and run time so a meter counts;
   choose New and answer Don't Save if asked: the time reads 0, the meter 0,
   no puddles, the valve back to its starting state. The valve click never
   marked the unit modified.
3. **Modify and close: the prompt.** Open the file, move a part: the title
   shows `*`. Close the window: the prompt names the file. Cancel keeps the
   window open; Save writes the file and closes.
4. **Recent files.** The saved file is first in Open Recent; choosing it
   opens it. Delete the file on disk and choose it again: the "can't find"
   message, and the list no longer has it.
5. **Refused files.** A file with version 2 gives the newer-version message;
   a damaged one the damaged message; in both, the design, the title and the
   undo history stay as they were.
6. **The launch path.** Start the window the way `main` does with the saved
   file's path as the argument: the unit is opened, titled and in the recent
   list.
7. **Upgrade scaffold.** The version-1 test file opens, and its contents are
   checked item by item (core test).

Screenshots also of the File menu and the prompt in Russian and Kazakh, a
refused-file message, and the real binary started under Xvfb with a file
path (the smoke test).

## Left to the builder

The file's exact keys and the JSON layout, how the window's project takes
over another's state, how the simulation resets, the order of steps inside
New and Open, the texts' exact wording and translations, the default file
name in the Save As dialog, and the tests beyond the scenario.
