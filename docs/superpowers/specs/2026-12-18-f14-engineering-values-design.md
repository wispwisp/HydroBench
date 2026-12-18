# F14: engineering values (design)

Date: 2026-12-18 · Roadmap: [F14](../../roadmap.md#f14-engineering-values).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Users and
levels" (the professional).
Builds on:
- [ADR 0023](../../adr/0023-hydraulic-simulation-engine.md): the element laws
  whose numbers become editable;
- [ADR 0024](../../adr/0024-live-state-beside-the-design.md): what is design
  and what is live;
- [ADR 0025](../../adr/0025-leaks-leak-controller-and-events.md): damage and
  the leak controller;
- [ADR 0026](../../adr/0026-project-files.md): files and upgrades;
- [ADR 0027](../../adr/0027-riser-events-water-hammer-and-clogging.md): riser
  events, the knock and clogging;
- [ADR 0028](../../adr/0028-pressure-test.md) and
  [ADR 0031](../../adr/0031-the-pressure-test-follows-the-pumps-line.md): the
  pressure test.

Ported from: Electricity's engineering values (the override pattern, range
checks in `Project`, `tst_engineering`), per
[ADR 0007](../../adr/0007-porting-from-electricity.md).

## Intent

The product design: "Professionals design a real unit in the same window,
with details shown when they ask for them."

Today the simulation answers for a typical flat: risers at 4 bar, catalog
losses, a 9 bar test. A professional working on a real flat knows its real
numbers. F14 lets them put those in, so the simulation answers for that flat:
"Will the shower still work on the top floor at 2 bar?", "Does this
metal-plastic pipe survive a 12 bar riser?"

One test decides what belongs here: **does the value change what the
simulation computes?**

## The owner's choices (2026-12-18)

- **Pipes and fittings fail above their rating, as parts do.** Until F14 only
  overpumping or a knock could pass 10 bar, so "only parts keep damage" was
  acceptable. With the pressures editable, the app would show a 10-bar pipe
  whole at 12 bar, which is the product design's anti-goal. Not "a warning
  only" (B), and not "no change" (C).
- **The values are edited where things are already edited** (A): extra rows
  in the Properties panel, the risers clickable, the test's values in the
  pressure test panel. Not a separate table (B), and not unit-wide defaults
  (C).
- Approved without change:
  - the list of values below;
  - pipe friction is the friction factor λ the app already uses, not a
    roughness in mm;
  - the arrestor's "capacity" is the share of the knock it lets through;
  - taps and machines get a closing time, 0 s by default, and a slower close
    knocks softer;
  - two new right-click actions for everyone: "Replace with a new one" and
    "Replace everything broken".

The product design already decided that the setting is called "Show
engineering details", in the same window.

## Goals

- **Settings → Show engineering details:** checkable, off by default,
  remembered between launches, applied at once.
- **Off:** the window looks exactly as it does today, apart from the new
  right-click actions on broken things.
- **On:** every value below can be seen and changed, in the place where its
  object is already edited.
- **A unit nobody changed behaves as it does today,** with one exception, the
  owner's choice above: a pipe or fitting pressed above its rating breaks.
  Every fitting and pipe in the catalog is rated 10 bar or more, so nothing
  at or below 10 bar changes.
- Every edit can be undone, marks the file changed, is saved and opens equal.
- Files move to version 2; version 1 files open and behave as before.
- Broken things can be replaced without deleting them.
- Russian, Kazakh and English, switchable live, with no text cut off.

## Non-goals

- The event log and the pressures and flows table (F15).
- Unit-wide or bulk editing (approaches B and C).
- Pipe roughness in mm, flow-dependent friction, arrestor sizing by volume.
- Entering Kv instead of the loss coefficient ζ.
- Changing a cistern's tank, the water hammer's wave speed, the seep and
  pour laws, the pump's stroke, or the size of a clogging step (10%).
- Ratings for fixtures and gauges: the catalog has none, so they never
  break, as now.
- Dropping the hot riser's pressure: the drop button lowers the cold one
  only.
- Any marker in the basic view for values someone changed.

## Anti-goals

- **Anything in the basic flow that changes or gets harder.** With the
  setting off, a beginner sees nothing new until something breaks.
- **"All fine" for a unit that would break,** because a pressure went up and
  a pipe or fitting was not checked.
- **A typo that can't be recovered from.** Typing 12 instead of 1.2 must not
  mean rebuilding the unit.
- **Texts that still quote the old number.** Every text in the app that names
  a riser, test or rated pressure follows the unit's value.
- **A value that undoes, saves or opens inconsistently.**

## The values

Every default is today's number. Values outside the range are refused by the
core, so the panel, the file reader and undo share one check.

### Risers

Click a riser on the board, details on.

| Value | Cold | Hot | Range | Step |
|---|---|---|---|---|
| By day | 4.0 bar | 4.0 bar | 0-16 bar | 0.1 |
| At night | 7.5 bar | 7.5 bar | 0-16 bar | 0.1 |
| During a drop | 1.5 bar | not shown | 0-16 bar | 0.1 |

- There is no rule between them: a night below the day is allowed.
- The drop still overrides the night on the cold riser.
- They belong to the unit: saved, undoable. Night pressure and the drop
  themselves stay live and unsaved.

### Parts

Select a part.

| Value | Parts | Default | Range | Step |
|---|---|---|---|---|
| Rated pressure | every type with one | the catalog's | 1-100 bar | 1.0 |
| Loss coefficient ζ | every type water passes through | the catalog's | 0.01-1000 | 0.1 |
| Outlet loss coefficient ζ | manifold sections: one value for all the section's outlets | 11 | 0.01-1000 | 0.1 |
| Litres to clog by 10% | parts with a mesh: the strainer and the meter | 300 L | 10-100,000 L | 10 |
| Knock let through | arrestor | 25% | 0-100% | 5 |
| Closing time | motorized valve | 10 s | 1-120 s | 1 |

- **Litres to clog:** the meter has the value too, because its mesh clogs
  when no strainer sits above it. What a mesh has already caught stays; how
  far it is clogged is worked out again from the new value at once.
- **Several arrestors in reach of a knock:** the one that lets the least
  through counts, and it is the one named. If they are equal, the first from
  the manifold up, as now.
- **Motorized valves shut each at their own time** after the alarm. The
  controller's alarm stays "closing" until the last has shut. A controller
  with no motorized valve keeps today's 10 s. A time changed during the
  drive counts from the alarm: if it has already passed, the valve shuts at
  once.
- **A reset during the drive** reopens the valves this alarm has already shut
  and leaves the rest as they are. With equal times that is today's
  behaviour.

The reducer's set point stays a basic row.

### Joints

Select a joint that has fittings.

| Value | Default | Range | Step |
|---|---|---|---|
| Rated pressure | the lowest rating of its fittings | 1-100 bar | 1.0 |

- One number for the joint, not one per fitting.
- A joint without fittings (two parts screwed together) has no row and never
  breaks: its threads belong to the parts.
- Choosing another fitting way puts other fittings in, so the value goes back
  to their default, as the seals already do. When the joint's two sides stop
  being neighbours, the value goes with the joint's other choices, and undo
  brings it back with them.

### Pipes

Select a pipe. Length stays a basic row.

| Value | Default | Range | Step |
|---|---|---|---|
| Inner diameter | the system's: 14.4, 12.0 or 11.6 mm | 4.0-50.0 mm | 0.1 |
| Friction factor λ | 0.030 | 0.005-0.200 | 0.001 |
| Rated pressure | the system's: 20, 10 or 16 bar | 1-100 bar | 1.0 |

- The rated pressure covers the pipe and its two end fittings: the catalog
  rates them the same.
- The inner diameter counts for the flow and for the knock.
- Choosing another system puts all three back to the new system's defaults,
  in the same undo step.

### Fixtures

Select a fixture.

| Value | Fixtures | Default | Range | Step |
|---|---|---|---|---|
| Flow | all | the norm's (ADR 0014) | 0.5-60 L/min | 0.1 |
| Minimum pressure | all | 1.96 bar | 0.10-6.00 bar | 0.01 |
| Closing time | those that shut at once: the mixers, the washing machine, the dishwasher | 0 s | 0-5 s | 0.01 |

- Flow and minimum pressure together size the fixture's opening, as now: it
  gives that flow at that pressure, and less below it.
- **The closing time softens the knock** by the usual estimate for a valve
  slower than its pipe's reflection time (Michaud): the spike is multiplied by
  `min(1, 2L / (a · t))`, with L the pipe's length, a the 480 m/s wave speed
  and t the closing time. At 0 s it is today's full spike. Example: a 3 m pipe
  reflects in 12.5 ms, so a 0.05 s close leaves a quarter. A mixer's two pipes
  each use their own length. The flow itself still stops at once.

### The pressure test

In the pressure test panel, while the test mode is on and details are on.

| Value | Default | Range | Step |
|---|---|---|---|
| Test pressure | 9.0 bar | 1-25 bar | 0.5 |
| Working pressure | 6.0 bar | 1-16 bar | 0.5 |
| Hold time, each stage | 30 min | 1-240 min | 5 |

- The working pressure can't be above the test pressure. The two fields limit
  each other.
- One hold time serves both stages, as the norm gives both 0.5 h.
- **A stroke still adds 1 bar,** so from 0 a test at 8.5 bar is pumped to 9.0.
  The needle only has to reach the test pressure, as now. The "above their
  rating" list is worked out at the pressure whole strokes from 0 reach, and
  names that pressure, so it lists what pumping straight up would break.
- They belong to the unit: saved, undoable. Changing one is a design change,
  so it drops a running test, as any edit does. While the pump holds water it
  is refused with "Release the pressure first", as any edit is.

## What the user sees

Engineering rows sit under a small "Engineering" heading, below the basic
rows, which keep their place:

```
 Pipe                                 Cold riser
 M1 outlet 2 -> Kitchen mixer, cold   -- Engineering --
 System          [PPR 20       v]     By day         [4.0 bar]
 Length          [8.0 m         ]     At night       [7.5 bar]
 End fittings: ...                    During a drop  [1.5 bar]
 -- Engineering --
 Inner diameter  [14.4 mm       ]     Joint WM1 - CV1
 Friction factor [0.030         ]     Fittings: Nut connector
 Rated pressure  [20.0 bar      ]     Seals ...
                                      -- Engineering --
                                      Rated pressure [10.0 bar]
```

- **Each field shows the value in use.** Its tooltip names the default
  ("Default: 14.4 mm"). Typing the default puts the object back on it.
- **The heading is hidden** when the selected thing has no engineering value
  (a gauge, a plain sensor, the controller, a joint without fittings).
- **A part's "Rated pressure: 10 bar" line** is replaced by the editable row
  while details are on. With details off the line shows the value in use.
- **The risers:** with details on, a left or right click on a riser's pipe or
  its label selects it, with the same selected look as a pipe. One thing is
  selected at a time, as now. Delete does nothing to it. Parts, joints and
  pipes in front of it win the click, and so do the pipe tool and the pump's
  port pick. Turning details off deselects it.
- **Values stay in effect while hidden.** A unit made by a professional
  behaves the same for everyone who opens it.
- **A number typed but not confirmed** is sent before Save, New, Open and
  Quit, as the panel already does for the set point and the length.
- **The texts that name these pressures** follow the unit: the two Risers
  buttons' tooltips, the night and drop lines in the status bar, the pressure
  test button's tooltip, the test panel's stages and its "above their rating"
  line. A leak's text is the exception: it names the rating the thing had when
  it broke, so it stays true after the rating is edited. When the two risers'
  night pressures differ, the night texts name both.

## Breaking

- **A pipe breaks** when the pressure at either end goes strictly above its
  rating; **a joint's fitting breaks** when the pressure in the joint does.
  This holds for a steady pressure, the hand pump and a knock alike.
- **It then seeps like a broken part:** the same law, for the rest of the
  session, even after the pressure falls. A joint leaks where it is, a pipe in
  the middle of its route, onto the floor below. Drops, puddle, sensor and
  alarm all follow.
- **A knock reaches** every joint between two parts it reaches, and every pipe
  of that line whose outlet valve is open. They feel what the line feels: the
  pressure there plus the line's spike, after the arrestor. The peak shown
  stays the parts' highest.
- **The status bar names it:** "Pipe to Kitchen mixer, cold leaks: damaged at
  12.0 bar, rated 10.0 bar"; for a joint, its two sides and the weakest
  fitting. A joint that is also sealed wrong has both leaks.
- **When several things break at the same moment,** joints come first in the
  order, then pipes, then parts, so the status bar still names a part.
- **The pressure test** fails on them, lists them and outlines them in red.
  "At 9.0 bar these would be above their rating" lists them too.
- **Raising the rating of something broken doesn't mend it,** and its text
  keeps the rating it broke at.
- **State by object, as for parts:** deleting a broken pipe and undoing
  brings it back broken. Another system for the pipe, or another fitting way
  for the joint, is a new, whole one; going back to the broken kind brings the
  broken one back.

## Replacing

- **Right-click something broken** (a part, a pipe or a joint):
  - "Replace with a new one";
  - "Replace everything broken", when more than one thing is broken. It covers
    the whole unit.
- For everyone, with details on or off. Things that aren't broken don't show
  the two actions, and a whole joint still has no menu.
- **A new one is whole.** If it is a strainer or a meter, its mesh is clean
  and the meter starts at 0. Its valves stay as they were, and so do its
  settings, joints and pipes. The puddle stays until mopped, as now.
- **If the pressure is still above its rating,** it breaks again at once, and
  the status bar says so and what to do ("M1 broke again at 12.0 bar: lower
  the pressure first").
- **It is a live action,** like cleaning a strainer: it asks the gate, is not
  undoable and doesn't mark the file changed. During a pressure test it is
  refused while the pump holds water; otherwise it drops the test, as an edit
  does.
- **Undoing a pressure never mends what it broke.** Damage is live and undo
  covers the design (ADR 0024); "Replace everything broken" is the way back.

## Files: version 2

- New keys hold the values, written only when they differ from the default.
- The version 1 to 2 step changes nothing but the version: a version 1 file
  has every value at its default.
- A value outside its range, on a thing that has no such value, or a working
  pressure above the test pressure refuses the file, as every other rule does.
- A build before F14 says a version 2 file is from a newer version, as it
  already does.
- Damage is still not saved.
- **New, Open and the tutorial start with nothing broken by the unit before.**
  Today they reset the water first and swap the unit after. With the pressures
  in the unit, that reset would solve the old unit at its own 12 bar, and the
  damage, kept by id, would pass to the new unit's parts. A test covers it.
  What a newly opened unit's own pressure breaks, it breaks.

## The tutorial

- It always starts from an empty project, so it runs on the defaults.
- The setting stays as the user left it, and the tutorial must work either
  way: its rings must still land on the fields they point at, with the extra
  rows showing.
- Engineering edits and replacing are never an expected action, so the
  tutorial refuses them with its usual hint.

## Approaches considered

**Where the values are edited** (the owner chose A):
- **A.** In the panels that already edit each object. One place to edit, and
  nothing new in the basic view. Ten pipes mean ten clicks, but a unit has
  about nine at most.
- **B.** A separate table window. Quick to fill in and compare, but a second
  place to edit the same things, away from the board, and overlapping F15's
  table.
- **C.** A plus unit-wide defaults. Fewer clicks, but each number could come
  from three places. It can be added later without redoing A.

**What happens above a pipe's or fitting's rating** (the owner chose A: it
leaks; see the owner's choices).

**Where a changed value is stored** (builder's call): as an optional value on
the object it belongs to, unset meaning the catalog's, as Electricity does.
Writing every value into every object was dropped: bigger files, and a
version 1 file would change on its first save.

## Existing tests that change

CLAUDE.md asks for approval before changing a test. The owner's approval of
this design approves these and no others:

1. **The riser pressure moves from the running water to the unit.** Sixteen
   calls to `Simulation::setRiserPressure` in five test files (`tst_events`,
   `tst_simulation`, `tst_protection`, `tst_simulating`, `tst_protecting`)
   become the unit's setter. Expected values stay, except in
   `tst_protection::resetStartsTheWaterFresh`: a reset no longer puts 12 and
   6 bar back to 4, because they are now part of the unit. New and Open still
   start from the new unit's own values.
2. **The file version,** in `tst_projectfile`: a saved file says 2, and the
   "newer" file is 3. A version 2 fixture joins the frozen version 1 one,
   which stays untouched.
3. **Units taken above 10 bar, whose fittings or pipes now break too:**
   - `tst_simulation::backflowThroughAnOpenMixer` works out exact seep flows
     after a knock above 10 bar;
   - `tst_pressuretest::ratedBelowNamesThePartsTheTestWouldDamage` expects
     only the part at 11 bar.

The builder check read the other tests and found no more. If the build still
finds another test of kind 3, it is listed with its reason and
brought to the owner before it is changed.

## Constraints

- Values, ranges, effects and the file live in the core; the app shows and
  edits them (ADR 0006).
- Every edit goes through the `Editor` and the gate, and is one undo step.
- An unchanged field never makes an edit: 14.4 mm shown for a computed
  14.399... is not a change when the field loses focus.
- Windows CI: the rules in `docs/windows-ci.md`.
- Red/green TDD, the full suite, the quality gates and inspected screenshots.
- ADRs: one for engineering values and the setting; one for breaking pipes
  and fittings and for replacing, which amends ADR 0025's "Fittings, pipes
  and fixtures keep no damage". The reference data gains the closing-time
  formula with its source.

## Order of work

Breaking and replacing first, as they stand on their own. Then the values in
the core and the file, then the setting and the panels, then the scenario.

## Scenario test

`tst_engineering` (GUI), on a whole unit with both lines, the kitchen mixer,
the toilet and the washing machine. The plan works out the exact numbers.

1. Details off. Select a part, a joint, a pipe and a fixture: no engineering
   row. Click a riser: nothing is selected. Screenshot.
2. Settings → Show engineering details. The rows appear for each kind, and the
   cold riser can be selected. Screenshots.
3. Kitchen mixer on. Its cold pipe from 8 to 40 m: the flow drops.
4. The cold riser by day from 4.0 to 1.0 bar, below the toilet's minimum: the
   cistern takes longer to fill than at 4.0.
5. Undo both: the flow and the riser are back.
6. The washing machine shut off with a closing time of 0 and then 0.05 s: the
   second knock is smaller.
7. The cold riser to 12 bar: the meter's joints and the check valve break and
   leak, and the status bar says so. Replace one at 12 bar: it breaks again,
   with the hint. Undo the 12 bar: they still leak. Replace everything broken:
   nothing leaks.
8. Pressure test mode: test pressure 8, hold time 10: the panel's texts
   follow.
9. Save, New, Open: every value is equal. Details off: the rows are gone and
   the readings are unchanged. Restart the window: the setting is remembered.
10. Screenshots of both states in Russian and Kazakh, nothing cut off.

Core tests cover each value's effect and range, the version 1 to 2 upgrade,
the knock on pipes and joints, valves with different closing times, and a
metal-plastic pipe broken by overpumping.

One tutorial check runs a joint page and a pressure test page with details
on, and asserts that the rings land on their fields.

## Builder's calls (for the owner to check)

1. Values someone changed stay in effect when details are off, with no marker.
2. Riser pressures go up to 16 bar, the test up to 25.
3. The meter has the clogging value too, not only the strainer.
4. A joint has one rating for all its fittings.
5. Another pipe system or fitting way puts that object's values back to the
   defaults.
6. A replaced meter starts at 0, and a replaced strainer is clean.
7. Motorized valves with different times shut one after another.
8. The hold time is one number for both stages.
9. A broken pipe leaks in the middle of its route.
10. A manifold section has one loss value for all its outlets (after the
    builder check).
11. A leak's text names the rating at the moment of breaking (after the
    builder check).
12. The test pressure goes in half bars while a stroke stays 1 bar, so pumping
    can end up to 1 bar above it (after the builder check).

## Left to the builder

Names and structure in the code, the file's key names, the wording in the
three languages, the fields' exact layout in a narrow dock, the order of rows
within the "Engineering" group, and how the riser is made selectable.
