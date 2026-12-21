# F15: reading the results (design)

Date: 2026-12-21 · Roadmap: [F15](../../roadmap.md#f15-reading-the-results).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Users and
levels" (the professional sees "the results dock").
Builds on:
- [ADR 0023](../../adr/0023-hydraulic-simulation-engine.md): the pressures and
  flows the table shows;
- [ADR 0024](../../adr/0024-live-state-beside-the-design.md): live actions and
  design edits;
- [ADR 0025](../../adr/0025-leaks-leak-controller-and-events.md): the
  conditions the status bar names;
- [ADR 0027](../../adr/0027-riser-events-water-hammer-and-clogging.md): riser
  events, the knock and clogging;
- [ADR 0028](../../adr/0028-pressure-test.md) and
  [ADR 0031](../../adr/0031-the-pressure-test-follows-the-pumps-line.md): the
  pressure test;
- [ADR 0029](../../adr/0029-tutorial.md): the replay of tutorial pages;
- [ADR 0032](../../adr/0032-pipes-and-fittings-break-and-replacing.md) and
  [ADR 0033](../../adr/0033-engineering-values.md): breaking, replacing, and
  the setting.

Ported from: Electricity's results dock (`results.*`, `resultspanel.*`,
`eventtext.*`, `tst_results`), per
[ADR 0007](../../adr/0007-porting-from-electricity.md).

## Intent

A professional's unit misbehaves: a fixture runs weakly, something broke, the
alarm went off. They want to know what is wrong, when it started and why.

F14 let them put in the numbers of a real flat. F15 lets them read what comes
out. Today a pressure shows only where a gauge is fitted, no reading is
compared with its limit, and the status bar names only the newest problem and
forgets it when it ends. Nothing shows simulated time.

An example, worked out on the tutorial's finished unit with the bath mixer,
the washing machine and the dishwasher on: the dishwasher gets 1.89 bar and
needs 1.96. The first suspect is its 8 m pipe, but that takes 0.12 bar. The
reducer takes 1.46.

## The owner's choices (2026-12-21)

- **The table shows both sides** of a part or pipe and the pressure lost
  between them (B), not only the pressure that counts against the limit (A).
  A shows what is weak; B also shows why.
- Approved as played back ("all ok"):
  - fixtures first, then pipes, then each line from the riser down;
  - weak is marked only while a fixture runs;
  - the State column also says shut, clogged, leaking and broken;
  - two decimals for pressures in the table;
  - joints get a row only while they leak;
  - what gets a log line and what doesn't; single pump strokes don't;
  - weak fixtures are logged and the status bar stays as it is;
  - the log always records, starts over on New, Open and each tutorial page,
    and has a Clear button;
  - design edits get no line, as the roadmap has it;
  - clicking a row or a line selects its object on the board;
  - the panel can be closed, and View → Results brings it back.

## Goals

- With "Show engineering details" on, a **Results** panel at the bottom of
  the window with two tabs, **Log** and **Table**.
- **Table:** every object's pressure and flow against its limits, live, with
  weak, leaking and broken ones marked, in an order that leads from a weak
  fixture to its cause.
- **Log:** everything that happened in the running unit and everything the
  user did to it, in order, with the simulated time.
- Russian, Kazakh and English, switchable live.

## Non-goals

- Sorting, filtering, copying, exporting or saving the table or the log.
- Design edits in the log. If a longer pipe makes a fixture weak, the log has
  the weakness but not the edit.
- A knock's peak, or the highest pressure so far, in the table. The table
  shows the steady water; the log keeps each knock's peak.
- Advice ("add a reducer") and design warnings. F18 has the warnings.
- Changes to the status bar, the board's readings or the tutorial's texts.
- A clock in the toolbar.
- Selecting a table row from the board, or moving the view to a selected
  object.
- Anything new in project files.

## Anti-goals

- **Anything new for a beginner.** With details off, the window is exactly
  today's.
- **A log or table that disagrees with the simulation:** a line for something
  that didn't happen, no line for something that did, an effect before its
  cause, or a pressure the unit doesn't have.
- **A weak fixture the user has to scroll for,** in a unit with up to six
  fixtures and the panel at its opening height.
- **A cabinet too small to read,** with no way to get its room back.
- **A slower app:** at ×60 with the panel open, or when the tutorial rebuilds
  a late page.

## The panel

- It lies along the bottom of the board only. The component list and
  Properties keep their full height.
- **It exists only while details are on.** Turning them off hides it.
- **It has a close button.** View → Results, a checkable item shown only
  while details are on, closes it and brings it back.
- **Whether it is open is remembered,** between launches as "Show flow
  arrows" is, and when details go off and on again. The first time, it is
  open.
- **It opens low:** the table's header, the "Fixtures" heading and six
  fixtures show, which is one of each fixture. The border above it drags. At
  the default window size that takes a bit under a third of the board's
  height, so the cabinet shrinks to fit, which is why it can be closed.
- The Table tab is in front at first. The tab isn't remembered.
- The window must still fit 1024 × 700 with the panel, Properties and the
  pressure test's panel open.

## The Table tab

```
                    Pressure      Lost   Limit      Flow              State
Fixtures
 …
 Toilet cistern     2.08 bar             min 1.96                     off
 Washing machine    1.96 bar             min 1.96   12.0 of 12 L/min  on
 Dishwasher         1.89 bar             min 1.96   11.8 of 12 L/min  weak
Pipes
 …
 to Dishwasher      2.01 → 1.89   0.12   20         11.8 L/min
Cold line
 Cold riser         4.00 bar                        21.3 L/min
 BV1                4.00 → 3.99   0.01   40         21.3 L/min        open
 …
 PRV1               3.55 → 2.09   1.46   16         21.3 L/min
```

(The numbers are the example's; "…" stands for rows left out.)

### Rows

1. **Fixtures,** left to right as they stand on the floor. A weak one keeps
   its place: rows that move when a number changes are hard to follow.
2. **Pipes,** in their fixtures' order, a mixer's cold pipe before its hot
   one.
3. **Cold line:** the riser, then the parts from the top down, each followed
   by the part on its side port, then the manifold sections and the end cap
   or vent.
4. **Hot line,** the same.

- A group with nothing in it has no heading. A riser has a row only when a
  part is on it.
- **Everything that carries water or has a rating has a row.** Gauges,
  floor sensors and the leak controller have neither.
- **A joint** has a row only while it leaks, in its place on its line.
- The rows follow the design at once. A changed number never moves the scroll
  or the highlighted row, and neither does a row that comes or goes.

### Columns

| Column | Fixtures | Pipes | Line parts, sections | Side parts, caps | Risers, joints |
|---|---|---|---|---|---|
| Pressure | at the inlet | manifold end → fixture end | upper end → lower end; a section left → right | at its port | one value |
| Lost | — | yes | yes | — | — |
| Limit | its minimum, "min 1.96" | its rating | its rating | its rating | a joint's rating; a riser has none |
| Flow | while it runs, of its design flow | through it | through it | — | a riser's; a joint's leak |
| State | below | below | below | below | below |

- **Limits are the values in use,** the user's own if changed (F14).
- **Pressures and losses have two decimals,** because with one, 1.96 reads as
  2.0. Flows have one, as on the board. Numbers follow the language's format.
- **A mixer** that runs has one pressure, as its two inlets are joined inside
  it. A stopped one shows both inlets, cold and hot.
- **Lost** is the fall in pressure along the flow, so it is never below 0. It
  is empty while no water flows (less than 0.05 L/min, as on the board): a
  closed valve or a reducer at rest holds pressure back, it doesn't lose it.
- **Flow is negative** when water runs back up towards the riser.
- **A manifold section's flow** is what comes into it at its left end, for its
  own outlets and the sections after it together. What only passes on to the
  next section would read 0 on the last one, as if it were dead. In the
  example the first cold section shows 21.3 L/min and the second 23.8: the
  open bath mixer pushes 2.5 of the hot line's water back into the first. Its
  Lost is the fall from its left end to its right one, so it is 0.00 on a last
  section that feeds its outlets.
- The small loss in a manifold outlet's own valve is the step between the
  section's pressure and the start of the pipe's.

### State and marks

A row can have several, joined by commas, the worst first.

| State | When | Mark |
|---|---|---|
| broken at 12.0 bar, rated 10.0 | it is broken; the numbers of that moment | red |
| leaks, burst hose, drips, pours | water leaves it for the floor; with its L/min | red |
| no water | a running fixture whose pressure shows as 0.00 | amber |
| weak | a running fixture below its minimum | amber |
| flows back | water runs back through a riser, pipe or part | amber |
| clogged | a mesh at 50% open or less, as the status bar counts it | amber |
| mesh 70% open | a mesh that has caught some dirt; the number explains the loss | — |
| open, shut | a part with a valve of its own | — |
| open: 1, 3 | a manifold section: which outlets are open | — |
| on, off, filling | a fixture; a cistern fills | — |
| plugged | a fixture disconnected for the pressure test | — |
| night pressure, pressure drop | a riser under that event | — |

- **Weak is judged on the numbers shown:** below the minimum once both are
  rounded to two decimals. A row never says "weak" beside two equal numbers.
  In the example the washing machine at 1.959 bar isn't weak.
- **The words always say it;** the colour only helps to find it. Both colours
  must read on the dark and the light theme.

## The Log tab

```
0:00:12  Dishwasher switched on
0:00:12  Dishwasher is weak: 1.89 bar, needs 1.96
0:04:30  Night pressure: the risers are at 7.5 bar
0:05:02  Washing machine shut off: water hammer, cold line up to 8.3 bar
0:05:02  M1 leaks: damaged at 10.4 bar, rated 10.0
```

(Made-up numbers.)

Oldest at the top. Each line has the unit's simulated time as h:mm:ss, at the
exact moment it happened, not at the end of the clock's tick. The list follows
its newest line unless the user has scrolled up.

### What gets a line

| What | Lines (English sketches) |
|---|---|
| Valves | "BV1 opened", "M1 outlet 2 shut" |
| Fixtures | "Dishwasher switched on", "… switched off"; "Toilet cistern flushed", "Toilet cistern is full" |
| A shut that knocks | the status bar's hint, in place of "switched off": "Washing machine shut off: water hammer, cold line up to 8.3 bar, WA1 softened it" |
| Weak supply | "Dishwasher is weak: 1.89 bar, needs 1.96", "Dishwasher has no water", "Dishwasher has enough pressure again: 2.21 bar" |
| Faults | "Washing machine: burst hose set", "… fault removed" |
| Leaks | the status bar's texts: "Joint F1 – WM1 leaks: a gasket on a thread", "M1 leaks: damaged at 10.4 bar, rated 10.0"; "M1 no longer leaks" |
| Breaks without a leak | "CV2 broke at 10.7 bar, rated 10.0" |
| Pours | "Water pours from BV1: 62.1 L/min", "Water no longer pours from BV1" |
| Sensors, controller | "LS1 is wet", "LS1 is dry"; "LC1: leak alarm", "LC1 has shut MV1, MV2", "LC1 opened MV1, MV2" |
| Floor | "Floor mopped" |
| Meshes | "F1 is clogged", "F1 cleaned", "F1 is no longer clogged" |
| Replacing | "M1 replaced", one line for each thing replaced |
| Risers | "Night pressure: …", "Night pressure over: …", "Pressure drop: …", "Pressure drop over: …", "Water flows back into the cold riser", "Water no longer flows back …" |
| Pressure test | mode on, mode off; outlets plugged; pump attached to a port, pump taken off; pumping started; stage 1 held at a pressure; stage 1 over; stage 2; passed or failed; dropped before it ended |

### Rules

- **Each problem has a line when it starts and one when it ends,** whatever
  ended it: an action, time, an edit or an undo.
- **Each thing once.** When the line of the user's action already says that a
  problem ended, the end has no line of its own: "F1 cleaned", "M1 replaced",
  "Dishwasher switched off", "LC1 opened MV1, MV2".
- **A fault and its leak are two things.** The hose can burst while the valve
  is shut and leak only when it opens. When both come at once, the fault's
  line is first.
- **A break has its line when it happens.** Usually it leaks at once, and the
  leak's line says both. But a part can break while the side it leaks from is
  dry: the hand pump on the tee below CV2 breaks CV2 at 10.7 bar while there
  is no water above it. Then the break has a line of its own, and the leak has
  one when water comes.
- **A problem whose object was deleted** (or taken away by an undo) ends with
  "M1 removed", one line for all the problems it had. "No longer leaks" or
  "has enough pressure again" would not be true. If an undo brings it back
  with its problem, the problem starts again. Deleting something without a
  problem is a design edit and has no line.
- **The controller's valves:** one line for the valves that shut at the same
  moment, so valves with different closing times get a line each. A reset
  that opened nothing says "LC1: alarm over".
- **An action comes before what it causes,** also at the same second. What
  ended comes before what started.
- **An action that changes nothing has no line,** nor does one that was
  refused.
- **No line for:** design edits, undo and redo themselves, single strokes of
  the pump and its release, a mesh closing by one step, speed and pause.
- **A line's numbers are those of its moment** and never change afterwards: a
  rating edited later doesn't rewrite the past.
- **The risers' lines name the pressure each riser really has then.** During
  a pressure drop the night's line doesn't give the cold riser 7.5 bar.
- **A line names its object as the board names it now,** as designations
  follow position. If the object is gone, it keeps the last name it had.
- **Switching the language rewrites every line.**
- **What the tutorial does for the learner on the current page** (Next) gets
  lines, as it happens in the unit. The replay that rebuilds a page leaves
  none, and neither do the actions the page starts with.

### Starting over

- New, Open and each tutorial page empty the log. The Clear button does too.
- The time is the unit's own. It starts at 0:00:00 on New and Open. Clear
  doesn't touch it, and a tutorial page starts at the time its replay reached.
- The log records while the panel is closed and while details are off, so
  turning them on in the middle of an experiment shows what led there.
- It has no limit on its length within a session.

## Selecting

- **A click on a row or a line selects its object** on the board and in
  Properties, as a click on the board does: a part, fixture, pipe, joint or
  riser. Selecting never asks the gate, so it works in the tutorial too.
- A line about something deleted, or about no object (the floor, night
  pressure, the test's stages), selects nothing and leaves the selection
  alone.

## Approaches considered

**What a table row shows** (the owner chose B):
- **A.** Only the pressure that counts against the limit. Compact, but it
  shows only what is weak.
- **B.** Both sides and what is lost between them. Wider rows, and they show
  why.

**Where the log's lines come from** (builder's pick; the owner leaves the how
to the builder):
- **A. The simulation reports each thing as it takes effect: chosen.** It
  knows what really happened and in what order, down to the moment within a
  tick. The core's tests cover it without a window.
- **B. The window writes lines from the user's clicks.** Less work in the
  simulation, but a click is only an attempt. A click that changes nothing
  would get a line, and the order would have to be guessed.
- **C. The window compares the unit before and after each tick.** The
  simulation wouldn't change, but at ×60 several things happen within one
  tick, and their times and order would be lost.

## Existing tests that change

None are expected. The panel shows only with details on, and it leaves
Properties and the pressure test's panel their height. The builder check ran
`tst_engineering`, the only test file that turns details on, with an empty
panel 180 px high in place, and all of it passed. If the build finds a
test that has to change, it goes to the owner with its reason first.

## Constraints

- What gets a line, its numbers and its order, and the table's rows, numbers,
  states and marks are worked out in the core. The app words and shows them
  (ADR 0006).
- The status bar's conditions and hints stay as they are: `conditions()` gets
  no new kinds.
- The table is worked out only while it can be seen.
- Windows CI: the rules in `docs/windows-ci.md`.
- Red/green TDD, the full suite, the quality gates and inspected screenshots.
- One new ADR (0034, reading the results), which amends ADR 0025's "There is
  no log of past events". The roadmap's F15 entry is updated.

## Scenario test

`tst_results` (GUI), on a unit like the tutorial's finished one: both lines,
six fixtures, the leak controller with a sensor, and the dishwasher on an 8 m
pipe.

1. Details off: no panel and no View → Results. Screenshot.
2. Settings → Show engineering details: the panel appears with both tabs.
   Screenshot.
3. The water on, then the bath mixer, washing machine and dishwasher on, by
   clicks. The dishwasher's row shows 1.89 bar, min 1.96 and "weak", marked,
   and it can be seen without scrolling. The reducer's row shows more lost
   than the dishwasher's pipe. Screenshot.
4. The log has the openings in the order clicked, then the weak fixture.
5. Night pressure on: its line, and the rows follow.
6. The washing machine's hose burst: the log has the fault, the leak, the wet
   sensor, the alarm and the shut valves in that order, each at its own time.
   Screenshot.
7. A click on the dishwasher's row, on the leak's line and on a riser's row:
   each is selected on the board and in Properties.
8. Close the panel: the board gets its height back. View → Results brings it
   back. Closed, it stays closed after a restart, and after details go off and
   on.
9. Russian and Kazakh: both tabs, with nothing cut off at the default window
   size. The log's lines are rewritten. Screenshots.
10. Clear empties the log. New empties it, and its time starts at 0:00:00.
11. Details off: the panel and the menu item are gone.

Core tests cover the line of each action, start and end; the order of a cause
and its effects; each thing once; no line for what changes nothing; exact
times within a long step; the risers' lines when night and drop overlap; the
table's rows, order, losses, limits, states and marks, including water
flowing back, a stopped mixer, a last manifold section and a leaking joint; a
break on a dry side; and a leaking part deleted and brought back.

One tutorial check: a page rebuilt with Back leaves an empty log, and a
learner's action on it gets a line.

## Builder's calls (for the owner to check)

1. The simulation itself reports what happens (approach A).
2. The log also names water pouring from an open end, so that a wet sensor
   has its cause. The status bar still doesn't.
3. A running fixture without any water says "no water", not "weak: 0.00 bar".
4. Weak is judged on the rounded numbers shown.
5. "Lost" is empty while no water flows.
6. A strainer's or meter's state gives how far its mesh is open from the
   first dirt on.
7. Amber marks weak, no water, flowing back and clogged; red marks leaking,
   pouring and broken.
8. Whether the panel is open is remembered; its height and tab aren't.
9. The Table tab is in front at first.
10. The replay of a tutorial page leaves no lines, and the page's time goes on
    from the replay's.
11. The table and the log take the pressure test in too: the pump's pressures
    show in the table and its stages in the log.

After the builder check:

12. Fixtures keep their floor order, and the panel opens high enough for six
    of them. That takes a bit under a third of the board's height at the
    default window size, not the quarter named earlier.
13. A manifold section shows the flow that comes into it, not only what passes
    on to the next section.
14. Something that breaks where no water can leak yet gets a line at that
    moment.
15. Deleting something that had a problem gets one line, "M1 removed", though
    other design edits get none.
16. A closed panel stays closed when details go off and on again.

## Left to the builder

Names and structure in the code, the wording in the three languages, column
widths and which column gives way in a narrow window, the exact colours, the
panel's exact height, tooltips, how lines keep the names of deleted objects,
and the scenario's exact numbers.
