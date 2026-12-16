# F12: pressure test (design)

Date: 2026-12-16 · Roadmap: [F12](../../roadmap.md#f12-pressure-test).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Simulation":
pressure test mode; "Builder's calls": pressure test.
Builds on: [F08](2026-12-11-f08-live-simulation-design.md) (the solve, live
state, time), [F09](2026-12-14-f09-leaks-and-leak-protection-design.md)
(leaks, damage above a rating, puddles, conditions) and
[F11](2026-12-15-f11-riser-events-water-hammer-clogging-design.md) (the
Risers toolbar, the reducer and check valve as the lines' cut points).
Reference values: [ADR 0014](../../adr/0014-plumbing-reference-data.md)
(test pressure, working pressure, hold times, SP 40-102-2000 cl. 8.5).

## Intent

The roadmap's goal: the PDF's test, in the app. The user prepares the unit,
pumps, holds and reads the needle.

Today water reaches the unit only from the risers, and a part cut off from
them reads 0 bar. A wrong joint shows itself only once water runs, which is
too late in a real flat. F12 brings the step a plumber takes before the
water goes on: the unit is shut off from the risers, a hand pump raises it
to 1.5 times the working pressure, and the needle shows whether it holds.

Why, as the owner and the roadmap put it:
- **For the tutorial.** Step 6 of F13 has the test fail on the hidden wrong
  joint; the learner finds the joint, fixes it and passes.
- **For the lesson in the physics.** The needle catches a wrong joint before
  it floods anyone. The check valve and the reducer still act during the
  test, so they decide which parts a test actually reaches; a test from the
  wrong port leaves parts untested.
- **For the procedure.** The real test has a checklist: swap the meter,
  take off the gauges and the arrestor, shut the inlets, plug the outlets.
  Skipping a step spoils a real test, so the app insists on every one.

## Goals

### What the user sees

The toolbar row, with the mode on:

```
 [Pipe][PPR 20 ▾] │ Time ⏸ ×1 ×10 ×60 │ Risers: cold 4.0 bar · hot 4.0 bar [☾ Night pressure] [↓ Pressure drop] │ [⊕ Pressure test]
                                                                                                                  (pressed)
```

The panel, while preparing (the pump is on the top tee of the cold line):

```
┌ Pressure test: cold line ──────────────┐
│ ☑ Meter swapped for the spacer         │
│ ☐ Gauges and arrestors off, ports      │
│   plugged                              │
│     PG1 and WA1 still fitted           │
│ ☑ Inlet valves closed                  │
│ ☐ Fixture outlets plugged              │
│     [Plug the outlets]                 │
│                                        │
│ Pump on T1     0.0 bar                 │
│ [Pump] [Release] [Take off the pump]   │
└────────────────────────────────────────┘
```

On the board: the pump drawn beside its port, a short hose to the port, its
reading beside it as a gauge's is ("9.0 bar"). Each fixture is dimmed and
each pipe has a cap at its fixture end.

During stage 1:

```
│ Stage 1 of 2: hold at 9.0 bar          │
│ 24:10 left                             │
│ Pump on T1     8.7 bar                 │
```

The result, pumped at the arrestor's tee with one wrong joint:

```
┌ Pressure test: cold line ──────────────────┐
│ Failed: 1 leak                             │
│   Joint PRV1 – T2 leaks: winding on a      │
│   union nut                                │
│ Sections                                   │
│   below PRV1                    9.0 bar    │
│   CV1 to PRV1                   3.0 bar    │
│   above CV1                     untested   │
│ Untested: BV1, T1, F1, S1, the pipe to the │
│   dishwasher                               │
│ Hot line: untested                         │
└────────────────────────────────────────────┘
```

### The mode

- **A "Pressure test" button**, checkable, with an icon, on a toolbar of
  its own (`pressureTestToolBar`) at the end of the top row, after the
  Risers toolbar. Pressing it turns the mode on and shows the panel; pressing
  it again turns the mode off.
- **The panel** is a dock on the right, tabbed with Properties and brought
  to the front while the mode is on, hidden when it is off. The canvas keeps
  its size, so the default view keeps its 0.52 px per mm.
- **Leaving the mode** at any point drops the test: the pump comes off and
  its pressure goes with it, the fixtures are connected again, all off, and
  the panel goes. Everything else stays as the user left it, as in a flat:
  the spacer stays until they fit the meter back, the plugs stay, the
  valves stay shut.
- **New and Open** leave the mode, as they reset the rest of the live
  state. Save works in the mode and saves the design only.
- **The mode, the pump, the plugged outlets and the test are live state**
  (ADR 0024): never saved, never on the undo stack, and an undo never
  changes them.

### The checks (owner's choice A: every check before pumping)

The panel lists four checks. Each ticks itself from the unit as it stands
and unticks if the unit changes. The checks cover the whole unit, both
lines, so moving the pump to the other line needs no new preparation (but
the port the pump leaves is open again, below).

1. **"Meter swapped for the spacer":** no meter (a part that counts) is
   fitted anywhere. The line closes up without one; the text names the
   spacer because that is what a plumber fits.
2. **"Gauges and arrestors off, ports plugged":** no gauge and no arrestor
   is fitted, and no port is open to the air. A port is open when nothing
   is screwed onto it, the pump isn't on it, and no shut valve stands
   between it and the line (a manifold outlet with its valve shut isn't
   open). Unticked, it names what is left: "PG1 and WA1 still fitted",
   "T1 has an open port".
3. **"Inlet valves closed":** on each line with parts on it, the first
   valve from the riser (normally the ball valve at the top; a motorized
   valve if it comes first) is shut, and the pump, if it is on that line,
   is below it. Unticked, it names the lines still open: "the cold line is
   open to its riser". Parts above that valve stay at the riser's
   pressure; the test never counts them (below).
4. **"Fixture outlets plugged":** the "Plug the outlets" button below it
   disconnects every fixture and caps each pipe at its fixture end, until
   the mode is left. With no fixtures on the board it is ticked.

**A stroke is refused until all four are ticked.** The status bar says what
is left, as other refusals do: "Not ready for the test: swap the meter for
the spacer; close the inlet valves" (the checks still unticked, in order).
This is the roadmap's "starting with the meter still fitted is refused with
a hint".

**Disconnected fixtures:**
- are off; plugging them switches running ones off without a knock (it is
  not a valve shutting, as deleting a running fixture isn't);
- clicking one does nothing but show a hint: "The washing machine is
  disconnected for the pressure test";
- a fault set on one (burst hose, drip) doesn't leak while it is
  disconnected: its hose is off. Its context menu still sets the fault for
  later;
- a mixer doesn't join its lines;
- a cistern keeps its level.

### The pump

- **"Attach the pump"** in the panel lights up every port that can take it,
  and the user clicks one. Escape or a click elsewhere cancels.
- **Ports that take it:** any port of a placed line part, side part or
  manifold part that nothing is screwed onto: a tee's side port, the
  reducer's gauge port, a manifold outlet without a pipe, the manifold's
  end without a cap, the bottom of a line that ends without a manifold. Not
  a pipe end at a fixture, not a port with a plug on it (the user takes the
  plug off first, as a plumber unscrews it).
- **On the board:** an original picture of a hand test pump (a tank, a
  lever, its own gauge), beside the port with a short hose to it, with its
  reading beside it in one decimal. Its gauge reads to 60 bar, as a
  common hand pump's does, so its reading is never stuck at a scale.
- **The needle** is the pump's reading: the pressure at its port. It starts
  at 0 bar when the pump goes on, as if the unit had been filled and left
  at rest.
- **"Take off the pump"** works only at 0 bar; above it, it is refused with
  "Release the pressure first". To test the other line the user releases,
  takes the pump off, plugs the port it leaves (check 2) and attaches it to
  the other line, which starts a fresh test.
- **Which line it tests:** the line of the part it is on. The panel's title
  names it: "Pressure test: cold line".

### Pumping (owner's choice A: stroke by stroke)

- **Each click on Pump is one stroke** of 45 mL, which raises the needle by
  1.0 bar. About nine clicks bring it to 9.0 bar.
- **The water goes where the unit lets it,** with the parts' usual rules:
  - pumped above the reducer, the reducer passes water until its outlet is
    at its set point (3.0 bar), then holds; only the part above it keeps
    climbing;
  - pumped below the reducer, the reducer passes water back up while its
    outlet is below its set point, then shuts; the stretch between it and
    the check valve keeps no more than that (and, with today's solve,
    reads 0 once the reducer has shut: the result reports the highest it
    held, below);
  - a check valve never passes the pump's water backwards, even with no
    water running (see "The check valve", below);
  - a shut valve stops it; a manifold outlet's valve keeps the pump away
    from its pipe until it is opened.
- **Overpumping is possible:** a part pressed strictly above its rating is
  damaged at that pressure and seeps for the rest of the session, as F09
  decided. At the 11th stroke from 0 the 10-bar parts the pump's water
  presses to 11 bar are damaged: pumped from the top, the check valve;
  pumped below the reducer, the manifold sections and an air vent. This is
  the product design's "a part rated at 10 bar gets no margin". Fittings
  and pipes keep no damage, as ADR 0025 decided, so a 10-bar union or
  metal-plastic pipe stays whole.
- **Release:** each click lets out 45 mL, so the needle drops 1.0 bar. A
  click that would take it to 0 or below lets everything out, the pipes'
  stretch too: the needle reads exactly 0 and stays there, so the edits
  that wait for 0 bar can go ahead at once.
- **Strokes and releases are instant:** they work with time paused, and
  the time controls run the stretch, the leaks and the stages.

### What lowers the needle

- **Water leaving:** every 45 mL that leaves through a leak lowers the
  needle 1.0 bar. The leaks are F09's: a wrongly sealed joint and a damaged
  part seep, by the same law as always (0.17 L/min at 9 bar). A leak below
  the reducer draws its water through the reducer, which opens again, so
  the needle falls wherever the leak is. A seep at 9 bar with nothing else
  takes the needle from 9.0 to 0 in about 4.7 minutes (worked out below).
- **The pipes stretching:** plastic pipes in reach (a pipe whose outlet
  valve is open on the pumped line) take up water in the first minutes.
  They stretch as one, however many are in reach: one pipe is enough, and
  a second adds nothing. The water they hold moves toward 10% of their
  pressure (the pressure at their outlets, which they share with the
  manifold), counted in the needle's bar (45 mL each), with a time
  constant of 2 minutes; it moves back out when their pressure falls. So:
  - pumped from the manifold to 9.0 bar, the needle sags to about 8.2 within
    five minutes and settles there; one more stroke brings it to about 9.1,
    where it stays;
  - pumped from above the reducer, the pipes sit at 3.0 bar behind it, so
    the needle sags only about 0.3 bar; one stroke tops it up;
  - with no pipe in reach (outlet valves shut), nothing stretches.
- **The leaks' water lands on the floor** as always: puddles, wet sensors
  and the leak controller act as F09 decided.

### The two stages

From ADR 0014 (SP 40-102-2000, cl. 8.5):

1. **Stage 1 starts the moment the needle first reaches 9.0 bar** (the
   test pressure) and lasts 30 simulated minutes. The panel shows "Stage 1
   of 2: hold at 9.0 bar" and the time left. Topping up is the user's job.
2. **When stage 1 is over** the panel says "Let the pressure down to 6.0
   bar". **Stage 2 starts the moment the needle is first at or below 6.0
   bar** (the working pressure) after stage 1, whether by Release or by a
   leak, and lasts 30 simulated minutes.
3. **When stage 2 is over the result comes:** the panel shows it, and a
   hint in the status bar for 6 s says "Pressure test on the cold line:
   passed" (or "failed").

The time runs at the Simulation toolbar's speed: an hour of test is a
minute at ×60. If the needle never reaches 9.0 bar, stage 1 never starts and
no result comes; the falling needle and the leak on the board say why.

### The result

- **The pump's water:** what the test records (the pressures, the leaks)
  counts only ports the pump's water reaches, that is, joined to the pump's
  port through parts that pass water at that moment. A port held up by a
  riser (above the shut inlet valve) never counts, so the riser's 4 bar is
  never reported as tested.
- **Passed** when nothing the pump's water reached leaked, from the first
  stroke to the end of stage 2. **Failed** otherwise. Untested parts don't
  fail a test; they are listed.
- **The leaks:** every joint or part the pump's water reached that leaked
  at any moment of the test, in F09's leak order, with F09's texts ("Joint
  PRV1 – T1 leaks: winding on a union nut", "M1 leaks: damaged at 11.0 bar,
  rated 10.0 bar"). On the board each is outlined until the test is
  dropped or started again.
- **The sections:** the pumped line split at each check valve and reducer,
  top to bottom, each named by the cut parts around it: "above CV1", "CV1
  to PRV1", "below PRV1" (a line with neither is one section, "the cold
  line"). Each shows the highest pressure any of its ports held during the
  test, in one decimal, or "untested" if that is 0.
- **Untested:** every part and pipe of the pumped line that never held any
  pressure, parts by designation, pipes as "the pipe to the dishwasher". A
  check valve or reducer counts as tested if either of its sides held
  pressure.
- **The other line:** "Hot line: untested" (or cold).
- **Before pumping,** once the pump is on, the panel lists the parts in
  reach that the test pressure would put above their rating, worked out
  as if the needle read 9.0 bar: "At 9.0 bar these parts would be above
  their rating: …". Parts only, as only parts keep damage. No part in
  today's catalog is rated below 10 bar, so the list stays empty and hidden
  until F14 makes the test pressure editable.

### Editing during the test

- **While the needle is above 0,** every edit is refused with "Release the
  pressure first": placing, moving, deleting, flipping, editing parts,
  joints and pipes, and Undo and Redo. So is taking the pump off, and so
  is anything that would untick a check: opening a line's inlet valve
  (either line), opening the valve of a manifold outlet with no pipe, or a
  controller reset that would open a shut inlet. So the checks stay ticked
  for as long as the unit holds pressure, and the pump's water never pours
  out or meets a riser.
- **Other valve clicks are allowed,** as physics: opening a piped manifold
  outlet's valve brings its pipe into the test, shutting one takes it out.
  Fixture clicks show the disconnected hint. Night pressure and the
  pressure drop work as always; the shut lines don't feel them.
- **At 0 bar every edit and every valve works,** as outside the mode. A
  change to the design, or a click that unticks a check, drops the running
  test: its clock, the leaks it saw and the pressures it recorded start
  again at the next stroke. If the pump's port is gone or something is
  screwed onto it, the pump comes off.
- **While the pump's own line is open to its riser** (check 3 unticked for
  that line, so the pump can't be used), the pump's reading is just the
  pressure at its port, and the pump adds no water.

### The check valve

- **A check valve never passes pressure backwards,** even when no water
  runs through it. With nothing feeding its inlet side, that side reads 0
  bar however high the pressure below it. Today's solve lets a check valve
  that carries no water stay open, so pressure from below seeps up through
  it on paper; pumped from the manifold at 1 to 3 bar, the parts above the
  check valve would read the pump's pressure and be reported as tested.
- **This changes the solve for normal water too,** but only where a check
  valve's inlet side has no other water: what a real check valve does.
  If an existing test's expected value changes, the builder stops and asks.

### Languages

Every new text (the button and its tooltip, the panel, the checks, the
hints, the result, the refusals) is in Russian, Kazakh and English and
follows a language switch at once.

## Non-goals

- Testing both lines at once (a jumper between them): one line per test
  (owner's choice).
- Pumping to a target in one click, or an automatic top-up or release.
- A pump on a fixture's pipe end, or a pump bought as a part of the unit:
  it is a tool, never in the parts list (F16) and never saved.
- Filling the unit and bleeding the air; the 2 h rest before the test
  (SP 40-102-2000, cl. 8.5, not simulated, ADR 0014).
- Trapped pressure outside the test: a stretch cut off from the risers
  still reads 0 in normal running, as F08 decided. Inside the test, a
  stretch the pump cut off (a reducer shut against it) reads 0 too.
- Editing the test pressure, the working pressure or the hold times (F14).
- An allowed pressure drop as the pass rule (SP 40-102 states none; ADR
  0014); the stretch's sag is not a fail.
- Saving the mode, the test or its result.

## Anti-goals

- A test that passes a unit that leaks: any leak the pump's water reaches,
  in either stage, fails it.
- A section reported as tested that the pump's water never reached, such
  as the parts above a check valve pumped from below.
- A stroke that goes through with a check unticked.
- A pump that bypasses the check valve or the reducer.
- An edit made while the unit holds pressure.
- Results that depend on the speed or the tick: the same strokes at the
  same simulated times give the same needle, stages and result at ×1 and
  ×60.
- A basic flow that needs a value typed in.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). The test
  (strokes, the needle, the stretch, the stages, the checks and the result)
  lives in `hydrocore` with no GUI (ADR 0006), covered by unit tests whose
  expected values are worked out by hand from the rules above, never read
  back from the code.
- Red/green TDD (ADR 0008). GUI tests offscreen, driven by real clicks on
  the mode button, the panel's buttons, the board's ports, valves and
  fixtures, with screenshots inspected. Long runs of time are stepped
  through the simulation, as F09's and F11's tests do.
- The MSVC rules in `docs/windows-ci.md`: no raw `u"…"` literal where a
  `QStringView` is expected (`u"…"_s` instead), never split a `u"…"_s`
  literal across lines, test file names legal on Windows, the doc's grep
  before the work is reported done, and `clang-format --dry-run --Werror` on
  every changed file.
- Every new text in Russian, Kazakh and English; the translation check stays
  green. The pump's picture and the mode's icon are original SVGs, readable
  on the dark and light themes at their size (ADR 0012), embedded through
  the resource system.
- The toolbar row fits the default 1280 px window in all three languages.
  Kazakh leaves about 110 px after the Risers toolbar; if the button
  doesn't fit, it shows its icon only, with the text as a tooltip (F11's
  rule).
- The drag preview's scratch project (ADR 0020) is never simulated.
- **Existing tests:** no expected value changes. Known pins:
  - `tst_simulating::toolbarHasTheTimeControls` pins the Simulation toolbar
    at exactly its time controls, and `tst_waterevents` pins the Risers
    toolbar: the mode's button goes on a toolbar of its own.
  - The check valve change (above) touches the solve; every test with a
    check valve runs unchanged or the builder stops and asks.
  - Tests that look for the Properties dock see it unchanged while the mode
    is off.

  If an existing test turns out to pin something F12 changes, the builder
  stops and asks.

## Approaches

How strict the preparation is (the owner chose):

- ***A. Every check before pumping:*** **chosen.** The checklist ticks itself
  as the user works on the board; a stroke is refused until all four are
  ticked. The test always starts from a proper setup, as a real tester
  would insist.
- *B. Only the meter refused, the rest shown by its consequences.* Less to
  build, but a user could pass with the gauges on.

How pumping feels (the owner chose):

- ***A. Stroke by stroke:*** **chosen.** About a bar a click, overpumping
  possible, the top-up and the release by hand. The user reads the needle
  as in a real test, and the 10-bar parts' margin is a lesson.
- *B. Pump to the target in one click, the second stage started by the
  app.* Fewer clicks; no way to overpump.

What one test covers (the owner chose):

- ***One line per test:*** **chosen.** The result covers the pump's line and
  lists the other as untested. Nothing new on the board; clear which
  pressure went where.
- *A jumper between the lines,* so one pump reaches both. One run instead
  of two, but one more thing on the board and in the checklist.

How the closed unit holds water (builder's pick; the owner left the how to
the builder):

- ***The pump as a third pressure source:*** **chosen.** The solve already
  holds each riser's pressure and lets the reducer and the check valve act
  on it. The pump is one more source, at the needle's reading; strokes and
  releases change the reading, and the water the solve sends out through
  leaks, plus the pipes' stretch, lowers it. Everything the reducer and the
  check valve do carries over. Its limit: a stretch the pump has cut off
  holds nothing, so the result reports the highest pressure each section
  held rather than what it holds now.
- *Every closed stretch keeps its own water,* with water passing between
  stretches by the parts' rules. Truest to life, but a second simulation
  beside the first, about twice the work and the tests.
- *Trapped pressure everywhere,* closing any valve in normal running holding
  the pressure behind it. Real, but it changes how normal water behaves and
  existing tests' expected values.

## Decided by the owner (2026-12-16)

- **Preparation A:** every check must be ticked before a stroke goes
  through; one "Plug the outlets" button disconnects the fixtures and caps
  their pipes until the mode is left; a refusal names what is left.
- **Pumping A:** stroke by stroke, about a bar each; overpumping damages
  the 10-bar parts; the plastic's stretch sags the needle in the first
  minutes and more strokes top it up; after 30 minutes the user lets it
  down to 6 bar with Release, and the result comes after the second 30.
- **One line per test;** the other line listed as untested.
- **Approved as proposed** ("nothing missing"):
  - the mode's button on a small toolbar of its own at the end of the top
    row, not inside the Simulation toolbar;
  - the checklist panel on the right; the checks as listed: no meter; no
    gauge or arrestor and no open port; each line shut off by a shut
    valve; the fixtures plugged;
  - leaving the mode reconnects the fixtures and leaves everything else as
    it is; leaving mid-test drops the test; New and Open leave the mode;
    the mode never saved and never undone;
  - the pump at any free port in the cabinet, chosen with "Attach the
    pump" and a click, not on a fixture's pipe end; its own gauge;
  - the pipes out of the test until their outlet valves are opened, and
    listed as untested;
  - the parts the test pressure would put above their rating listed before
    pumping (none in today's catalog);
  - the needle starting at 0;
  - passed when nothing leaked in either stage; untested parts listed, not
    a fail;
  - edits refused with "Release the pressure first" while the unit holds
    pressure;
  - a disconnected fixture's click shows a hint;
  - the result: pass or fail, the leaks outlined and listed, each section's
    pressure, the untested parts, the other line;
  - every new text in Russian, Kazakh and English.
- From the roadmap: the mode, the checks, the pump's two kinds of port, the
  check valve and the reducer still acting, 1.5 × working pressure (9 bar),
  the sections' report, the two 30-minute stages, the top-up, a leak
  lowering the needle, pass or fail with the leaks shown, the rated-below
  report, the ADR and the scenario cases.

## Builder's calls

- **The pump as a third source** (approaches, above).
- **A stroke is 45 mL and raises the needle exactly 1.0 bar** wherever the
  pump is: the unit is taken to yield 45 mL per bar. In a real unit the
  rise per stroke depends on the air left in it and the size of the
  pipework; one fixed value keeps the basic flow predictable ("about nine
  clicks"). It also sets how fast a leak lowers the needle: 1 bar per 45 mL
  out.
- **The stretch law:** the pipes in reach hold water toward 10% of their
  pressure in needle bars, time constant 2 min, the same for all three pipe
  systems (as F11's one wave speed). It is a practice value chosen to give
  "about a bar, in the first minutes, settled by one top-up"; no source
  gives a number.
- **The needle moves in moments,** as the mesh's steps and the cisterns do
  (ADR 0023, 0027): the time step ends wherever the needle has moved by
  0.01 bar, at each stage's start and end, and the network is solved again
  there. So flows stay constant between moments and the result doesn't
  depend on the speed or the tick. (The builder may pick a finer step if
  the hand-worked values need it, keeping the rule.)
- **"Reached" for the stage starts:** the needle at or above 9.0 bar less
  1e-9, and at or below 6.0 bar plus 1e-9, so a stroke landing exactly on
  the value counts.
- **The pump's gauge reads to 60 bar,** as the RP 50-S's does (reference
  data).
- **The check valve passes no pressure backwards** (above), a fix in the
  solve, not a rule of the test.
- **Only parts keep damage,** as ADR 0025 decided: fittings and pipes rated
  10 bar (the union, the nut connectors, metal-plastic pipe and its
  fittings) stay whole when overpumped, and the rated-below list names
  parts only.
- **Check 3 asks for the first valve from the riser,** shut, with the pump
  below it, so the pump can never push into a riser.
- **The test counts only the pump's water:** ports joined to the pump's
  port through parts passing water at that moment. A riser-fed port is
  never recorded as tested, and its leaks never fail the test.
- **Release to 0 lets everything out,** the pipes' stretch included, so 0
  bar is exact and the edits waiting for it can go ahead.
- **The pipes stretch as one,** whether one pipe is in reach or six, so the
  sag stays "about a bar" on any unit, in step with the fixed 1 bar a
  stroke.
- **Above 0 bar, nothing may untick a check:** a valve or a reset that
  would is refused with "Release the pressure first". At 0 bar it goes
  through and drops the running test. So the pump's water never pours out
  or meets a riser, and the pass rule needs to look only at leaks.
- **The panel is a dock tabbed with Properties,** shown on top while the
  mode is on.
- **The result's hint** in the status bar for 6 s, like F09's and F11's
  moments.
- **The refusals' texts:** "Not ready for the test: …" listing the unticked
  checks; "Release the pressure first".
- **New user actions, each asked of the gate before it acts** (a refused
  one changes nothing and shows the gate's text): the mode on or off, plug
  the outlets, attach the pump (the port), take off the pump, a stroke, a
  release. The checks' and the pressure's refusals come after the gate, as
  the app's own rules.
- **One ADR, 0028, "Pressure test":** the pump as a source; strokes,
  release, the stretch and the needle's moments; the checks; the stages
  and the result; the check valve's fix; the new live state, user actions
  and the toolbar; the panel. It amends ADR 0014 (reference rows), 0018
  (user actions), 0023 (the pump source, the check valve, the needle's
  moments), 0024 (live state, the toolbar, the panel) and 0025 (the test's
  leaks; a disconnected fixture's fault doesn't leak).
- **Roadmap:** F12's entry gets its design and plan links and the owner's
  choices (every check before pumping, stroke by stroke, one line per
  test).

## Reference data

Checked 2026-12-16; kinds as in ADR 0014.

| Item | Value | Unit | Kind | Source |
|---|---|---|---|---|
| Test pressure | 9 | bar | norm factor × practice value | ADR 0014 (1.5 × 6 bar, SP 40-102-2000 cl. 8.2, 8.5) |
| Working pressure | 6 | bar | practice | ADR 0014 |
| Hold at the test pressure | 30 | min | norm | ADR 0014 (SP 40-102-2000 cl. 8.5, first stage) |
| Hold at the working pressure | 30 | min | norm | ADR 0014 (SP 40-102-2000 cl. 8.5, second stage, "not less than 0.5 h") |
| Water per stroke of a hand test pump | 45 | mL | maker | Rothenberger RP 50-S, "0 – 45 ml/Stroke", 12 L tank, to 60 bar, https://rothenberger.com/scandi-en/v/60200; retailers list "approx. 45 ml/stroke". A smaller pump (Forsage F-HS-HP06) gives 13 mL per stroke. |
| Needle rise per stroke | 1.0 | bar | practice | Builder's call (above): the unit taken to yield 45 mL per bar. |
| Hand pump's gauge | 0–60 | bar | maker | Rothenberger RP 50-S, as above. |
| Pipes' stretch | 10% of their pressure in needle bars, τ 2 min | – | practice | Builder's call; SP 40-102-2000 cl. 8.5 requires topping up "ввиду деформации оболочки трубопровода" until stable but gives no number. |

## Worked numbers

For the core tests (the plan computes them exactly):

- **A seep at the needle's port** (300 bar per (L/min)², ADR 0025) at 9 bar
  lets out √(9/300) = 0.173 L/min, so the needle first falls at 0.173 /
  0.045 = 3.85 bar per minute. With the flow √(P/300) and 1 bar per 45 mL,
  √P falls at a steady 1/(2 × 0.045 × √300) = 0.64 per minute: from √9 = 3
  to 0 in about 4.7 minutes.
- **The same seep behind the reducer,** pumped above it at 9 bar: the
  reducer holds 3 bar at the seep, 0.1 L/min, so the needle first falls
  at 2.2 bar per minute until it meets 3 bar, then both sides fall
  together.
- **The stretch, pumped from the manifold to 9.0:** the needle settles at
  9 / 1.1 = 8.18 with a time constant of 2 / 1.1 = 1.82 min (8.23 after 5
  minutes); one stroke then brings it to about 9.23, settling at 9.09.
- **The stretch, pumped above the reducer to 9.0:** the pipes at 3.0 bar
  take 0.3 bar of water, so the needle settles at 8.7; one stroke makes it
  9.7.
- **Overpumping:** from 0, the 10th stroke reads 10.0 bar and damages
  nothing (damage is strictly above the rating); the 11th reads 11.0 and
  damages the 10-bar parts it presses there, which then seep: the check
  valve pumped from the top, the manifold sections and an air vent pumped
  below the reducer.

## Scenario test

From the roadmap. Each test builds its unit through the editor and drives
the mode's button, the panel's buttons, the board's ports, valves and
fixtures by clicks; long runs of time are stepped through the simulation.
Screenshots at each step, the panel also in Russian and Kazakh.

Common unit, the cold line: a ball valve, a tee with a ½″ plug on its side
(the "tee near the top"), a strainer, a meter, a check valve, a reducer with
a 0–6 gauge, a tee with an arrestor, a 3-outlet manifold section with a cap;
the hot line: a ball valve, a reducer with a 0–6 gauge, a tee with a plug,
a section with a cap. A kitchen mixer piped from both lines (PPR) and a
washing machine piped from a cold outlet (metal-plastic), their outlet
valves open, one cold outlet free.

1. **Starting with the meter still fitted is refused with a hint.** Turn
   the mode on, plug the outlets, swap both gauges and the arrestor for
   plugs, leave the ball valves shut, take the plug off the top tee and
   attach the pump there. The panel shows checks 2–4 ticked and check 1
   not. Click Pump: the status bar says the meter is still fitted, and the
   needle stays at 0.0.
2. **A clean unit pumped from the top holds after a top-up and reports
   the part below the reducer at its set point.** Swap the meter for the
   spacer. Click Pump nine times: the needle reads 9.0 and stage 1 starts.
   Step 5 minutes: the needle has sagged (to about 8.7, worked out from the
   stretch). One stroke: about 9.7. Step through stage 1, release to 6.0 or
   below, step through stage 2: "Passed", "above CV1: 9.7 bar" and "CV1 to
   PRV1: 9.7 bar" (their highest), "below PRV1: 3.0 bar", "Hot line:
   untested".
3. **A unit with flax on a union joint fails, and that joint is shown,
   both above and below the reducer.** Above: a union joint above the
   reducer with flax on its nut; pump to 9.0: the needle falls (at the
   worked rate), the test fails and lists and outlines that joint. Below:
   the same on a union joint below the reducer: the needle falls as the
   reducer opens again, the test fails, the joint is listed and outlined.
4. **Pumped from a manifold outlet, the parts above the check valve are
   reported as untested.** Release, take the pump off, plug the top tee,
   attach the pump to the free cold outlet, then open that outlet's valve,
   and test with one top-up: "below PRV1" at its worked highest (about
   9.2 bar), "CV1 to PRV1: 3.0 bar", "above CV1: untested", and BV1, the
   top tee, F1 and the spacer listed as untested.
5. **Fixing the joint and testing again passes.** Release, set the joint's
   nut back to a gasket, pump and hold again: "Passed".

Core tests also cover: each check, ticked and unticked by edits; a stroke
refused with a check unticked; the check valve passing no pressure
backwards; the seep's worked fall; the stretch's worked sag and top-up; the
overpump damage at the 11th stroke and not the 10th; the stages' moments at
every speed and tick; a leak that starts after stage 1 still failing the
test; the result's sections, untested parts and the other line; a pipe out
of the test until its outlet valve opens; the rated-below list at a higher
test pressure than 9 bar; a disconnected fixture's fault not leaking; edits
and joining the riser refused above 0 bar; a design change at 0 bar
dropping the test; leaving the mode, New and Open dropping it.

Screenshots also of the toolbar in the three languages, the panel's checks
half done, the ports lit for the pump, the pump on the board, a stage
running, a failed and a passed result, and the real binary under Xvfb.

## Consequences for later features

- F13's tutorial step 6 tests a line whose pump port reaches the hidden
  wrong joint: the tutorial unit's only tee is below the reducer, so either
  the joint sits below the check valve or the learner adds a tee at the top.
  F13 decides.
- F14 makes the test pressure, working pressure and hold times editable;
  the rated-below list starts to matter then.
- F16's parts list never counts the pump or the outlet caps.

## Left to the builder

The data structures for the mode, the pump and the test; how the reach and
the sections are worked out; how the check valve's fix goes into the solve;
the needle's moment step if 0.01 bar is too coarse; the pictures and the
icon; the panel's exact layout and the texts' exact wording and
translations; how the lit ports and the outlined leaks are drawn; and the
tests beyond the scenario.
