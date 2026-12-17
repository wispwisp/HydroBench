# 0028. Pressure test

- **Status:** Accepted
- **Date:** 2026-12-16

## Context

A wrong joint shows itself only once water runs, which in a real flat is too
late. Plumbers test a unit before the water goes on: they shut it off from
the risers, raise it with a hand pump to 1.5 times the working pressure and
watch the needle. The
[F12 design](../superpowers/specs/2026-12-16-f12-pressure-test-design.md)
brings that test into the app. The user turns on a "Pressure test" mode,
prepares the unit until four checks tick, attaches a hand pump at a free
port and pumps stroke by stroke. They hold the needle at 9 bar for 30
simulated minutes, let it down to 6 bar and hold for 30 more, then read pass
or fail with each section's highest pressure, the leaks and the untested
parts. The owner chose every check before pumping, stroke by stroke, and one
line per test (2026-12-16).

Forces from earlier decisions:
- The test pressure, the working pressure and the two 30-minute holds are
  ADR 0014's (SP 40-102-2000, cl. 8.5).
- The solve is a network of quadratic losses with the risers as sources,
  the check valve and the reducer as state elements, and a stretch cut off
  from both risers reads 0 bar. Trapped pressure was left to F12. Time is
  stepped in moments that end at each event
  ([ADR 0023](0023-hydraulic-simulation-engine.md)).
- The live state is kept in `Simulation`, never undoable and never saved, and
  each group of controls has a toolbar of its own in the main row
  ([ADR 0024](0024-live-state-beside-the-design.md),
  [ADR 0027](0027-riser-events-water-hammer-and-clogging.md)).
- Leaks are F09's: a wrongly sealed joint and a damaged part seep at 300 bar
  per (L/min)², a part pressed strictly above its rating is damaged, and
  water lands on the floor ([ADR 0025](0025-leaks-leak-controller-and-events.md)).
- Every user action asks the gate before it acts
  ([ADR 0018](0018-user-actions-and-the-gate.md)).
- The core has no GUI and never reads the clock
  ([ADR 0006](0006-core-and-app-layering.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADRs
0014, 0018, 0023, 0024 and 0025, which stay as written.

## Decision

Everything that decides lives in `Simulation` (`hydrocore`), beside F08's
valves, F09's leaks and F11's events: the mode, the plugged outlets, the
pump, the needle, the pipes' stretch, the checks, the stages and the record.
The numbers are constants in `src/core/pressuretest.h`. The app adds a
toolbar, a dock with the checklist panel, the test's own refusals in
`Editor` after the gate, and the pump, the plugged fixtures and the failed
joints on the board.

### The pump: a third source

- **The pump is one more pressure source in the network,** beside the two
  risers, at the needle's reading. Strokes and releases change the reading,
  and water leaving through leaks plus the pipes' stretch lowers it.
  Everything the reducer and the check valve already do carries over: pumped
  above the reducer, the reducer passes water until its outlet is at its set
  point and then holds; pumped below it, it passes water back up while its
  outlet is below its set point and then shuts.
- **A stretch the pump cuts off reads 0 bar,** as one cut off from the
  risers does (ADR 0023). The record keeps the highest each section held, so
  a stretch behind a shut reducer is still reported.
- **Ports that take the pump** (`pumpPorts()`) are every port of a placed
  part that nothing is joined to: a tee's side, the reducer's gauge port, a
  manifold outlet without a pipe, the manifold's end without a cap, the
  bottom of a line with no manifold. Not a pipe's fixture end, and not a
  port with a plug on it. The pump's port is never a pour while the pump is
  on it.
- **Which line it tests:** the line of its part, or of its part's host for a
  side part (`pumpLine()`).
- **The pump feeds its line** (`feeds()`) only when all three hold:
  - the outlets are plugged, or the unit has no fixtures;
  - the line's first valve from the riser (`firstValve(line)`: the first
    line part with a valve, normally the ball valve) is shut;
  - the pump is below that valve: on its `out`, on a part after it in
    `lineParts(line)`, on a side part whose host is, or on a manifold
    section or the manifold's end.

  While it feeds, its node is a source at `m_needle`. While it doesn't, it
  is no source, `m_needle` and the stretch are 0, and `needle()` reads the
  latest pressure at its port. So a riser is never in the pump's reach, and a
  pump on a line still open to its riser reads the riser's 4.0 bar and adds
  nothing.
- **Reach** (`pumpReach()`): the nodes the latest network's elements link to
  the pump's node, either way and in any state, at above 1e-9 bar.

### Strokes and release

- **A stroke** (`stroke()`) is 45 mL (`StrokeLitres`) and raises the needle
  exactly 1.0 bar, wherever the pump is: the unit is taken to yield 45 mL per
  bar. About nine clicks bring it to 9.0 bar. A stroke is refused without a
  pump, while the pump doesn't feed, or with a check unticked. At stage None
  or Done it clears the record and starts Pumping.
- **Overpumping is possible:** a part pressed strictly above its rating is
  damaged and seeps for the rest of the session, as ADR 0025 decided. From 0,
  the 10th stroke reads 10.0 bar and damages nothing. The 11th damages the
  10-bar parts the pump's water presses to 11 bar: the check valve pumped
  from the top, the manifold sections and an air vent pumped below the
  reducer. Fittings and pipes keep no damage.
- **A release** (`release()`) lets out 45 mL, 1 bar of needle. When that
  leaves 1e-9 bar or less, the needle and the stretch are both exactly 0, so
  the edits that wait for 0 bar can go ahead at once. `holdsPressure()` is
  "feeds and `m_needle > 0`".
- Strokes and releases are instant: they work with time paused.

### The needle: leaks, the stretch and moments

- **Water leaving lowers the needle:** every 45 mL that leaves through a leak
  in reach takes 1 bar off. `q` is the net L/min out of the pump's node. It
  is summed as the flows to the open air from the nodes in reach. By
  conservation that is the same quantity, without the solve's rounding noise
  on elements that carry no water.
- **The pipes' stretch:** the plastic pipes in reach hold water toward
  `StretchShare` 10% of their pressure, counted in needle bars, with a time
  constant `StretchSeconds` of 2 minutes. They stretch as one: `p` is the
  highest pressure at the outlet of any pipe in reach, 0 if none, and the
  target is `0.1 · p`. Water moves back out when their pressure falls.
- **The moment:** after each solve while the pump feeds,
  `rate = q / (60 · 0.045) + |target − stretch| / 120` bar/s, and the
  needle's moment ends at `elapsed + NeedleStep / rate`, with `NeedleStep`
  0.01 bar, or never if the rate is 0. Over any `dt` within it:
  - `s' = target + (stretch − target) · e^(−dt / 120)`;
  - `needle −= q · dt / 2.7 + (s' − stretch)`, never below 0;
  - `stretch = s'`.

  At the moment's end, if the needle is below `NeedleStep` (less 1e-9), the
  needle and the stretch both become exactly 0. Then the network is solved
  again. A tick that ends inside a moment doesn't solve, so flows stay
  constant between moments and the result doesn't depend on the speed or
  the tick (`tst_pressuretest::needleMovesTheSameAtEveryTick`,
  `stagesAreTheSameAtEveryTick`).
- **Pumped water adds strainer mesh dirt** through ADR 0027's law: water
  running down the line through the catcher adds to its litres, the pump's
  as well as the riser's. A test's leak lets out a few litres at most,
  against 300 L a step, so it never shows.
- Puddles, wet sensors and the leak controller act on the test's leaks as
  ADR 0025 decided.

### The checks and the edit lock

`testChecks()` lists what the unit still needs, one member per check. They
cover the whole unit, both lines, and tick and untick as the unit changes:

1. **"Meter swapped for the spacer":** no part that counts is fitted.
2. **"Gauges and arrestors off, ports plugged":** no part with a scale or
   that softens a knock is fitted, and no port is open. A port is open when
   it is in `pumpPorts()`, the pump isn't on it, and no shut valve stands
   between it and the line: a manifold outlet's own valve, or the `out` of a
   part with a valve.
3. **"Inlet valves closed":** on each line with parts, the first valve from
   the riser is shut, and the pump, if it is on that line, is below it.
4. **"Fixture outlets plugged":** "Plug the outlets" (`plugOutlets()`) has
   disconnected the fixtures until the mode is left, or there are none.
   Plugging switches running fixtures off without a knock, as deleting one
   doesn't knock. A plugged fixture can't be switched on, its fault opens
   nothing (its hose is off), a mixer joins nothing and a cistern keeps its
   level.

**A stroke is refused until all four are ticked,** with "Not ready for the
test: …" naming the unticked checks, in order, joined by "; ".

**The edit lock follows the pump's own water** (`holdsPressure()`), not the
needle's reading: a pump on a line still open to its riser locks nothing.
While it holds pressure:
- every design edit is refused with "Release the pressure first": placing,
  moving, deleting, flipping and editing parts, joints, fixtures and pipes,
  and Undo and Redo. So is taking the pump off.
- so is anything that would untick a check: opening a valve that
  `guardsTest()` (a line's first valve from the riser; a valve whose `out`
  is free, as at the bottom of a line with no manifold; or the valve of a
  manifold outlet with no pipe; the last two unless the pump is on that
  port), and a controller reset that would open a shut motorized valve that
  guards the test. So the pump's water never pours out or meets a riser, and
  the pass rule looks only at leaks.
- other valve clicks are allowed, as physics: opening a piped outlet's valve
  brings its pipe into the test.

At 0 bar every edit and click works as outside the mode. A design change
(`Project::changed()`) drops the running test, and so does a solve with a
check unticked. If the pump's port is gone (the part deleted or a plug
screwed on), the pump comes off.

### The stages and the record

- **Stage 1** (Holding) starts at the first solve with the needle at or
  above `TestPressure` 9 bar less 1e-9, and lasts `HoldSeconds` 1800 s.
  Topping up is the user's job.
- **Then Lowering:** "Let the pressure down to 6.0 bar". **Stage 2**
  (Working) starts at the first solve after stage 1 with the needle at or
  below `WorkingPressure` 6 bar plus 1e-9, whether by Release or by a leak,
  and lasts 1800 s. A stage 1 that ends with the needle already down starts
  stage 2 at once.
- **Each stage ends** with `elapsed` at or above its end less 1e-9, and
  `step()` cuts a moment there and solves. Then the result is in (Done) and
  `Simulation` emits `testDone()` after that solve's `solved()`.
- **The record counts only the pump's water:** at each solve while the test
  runs, every port of the pumped line's parts (its line parts with their
  side parts, its manifold sections and its end) and every outlet of its
  pipes keeps the highest pressure it held while in reach, and every
  opening in reach leaking at least `LeakingFlow` is kept as first seen. A
  riser-fed port is never recorded.
- **The pump's own port is never recorded:** a part, and its section, count
  as tested only through a port the pump's water reached beyond it. On a
  shut manifold outlet or the free `out` of a shut valve, the pump's port is
  a node of its own. Recording it would report the manifold, and the section
  below the reducer at the needle's 9.0 bar, as tested with no water past
  the valve: the design's anti-goal of a section reported as tested that the
  pump's water never reached.
- **The result** (`testResult()`):
  - **the leaks,** in F09's leak order, with F09's texts; passed when there
    are none, failed otherwise;
  - **the sections:** the pumped line split at each check valve and reducer,
    top to bottom, named by the cut parts around them ("above CV1", "CV1 to
    PRV1", "below PRV1"; "the cold line" with no cut). Each shows the
    highest pressure any of its ports held, or "untested" at 0. A cut part's
    upper port (`in`, or `out` when flipped) goes to the section above, its
    lower one to the section below. Its side port and the part on it go with
    `out`.
  - **untested:** the line's parts none of whose ports held anything, in
    `partIds()` order, then its pipes ("pipe to Washing machine"). A check
    valve or a reducer is tested if either of its sides held pressure.
  - **the other line:** "Hot line: untested" (or cold).
- **Before pumping,** the panel lists the parts in reach that the pump at
  `TestPressure` would press strictly above their rating (`ratedBelow()`,
  from a separate solve that damages nothing). It asks, and shows the list,
  only at stage None and Pumping. No part in today's catalog is rated below
  10 bar, so the list stays hidden until F14 makes the test pressure
  editable.
- **The test is dropped** (stage None, the record cleared) by a design
  change, a solve with a check unticked, the pump attached or taken off,
  leaving the mode and `reset()`.

### The check valve passes no pressure backwards

- A fix in the solve, not a rule of the test. ADR 0023's rounds solve only
  the nodes that conducting elements link to a known pressure. A check valve
  now links its outlet side to a known pressure at its inlet, but never its
  inlet side to a known pressure at its outlet, in any state.
- So with nothing feeding its inlet side, that side reads 0 bar however
  high the pressure below it. Before, a check valve that carried no water
  stayed open, and the pump's pressure seeped up through it on paper:
  pumped from the manifold, the parts above it would read the pump's
  pressure and be reported as tested.
- For normal water it changes only a check valve whose inlet side has no
  other water. No existing test's expected value changed
  (`tst_hydraulics::checkValvePassesNoPressureBackwards`,
  `checkValveAtRestPassesItsInletsPressure`).

### Live state, user actions and refusals

- **The mode, the plugged outlets, the pump, the needle, the stretch and the
  test are live state** (ADR 0024): never saved, never on the undo stack,
  never changed by an undo. New and Open (`reset()`) leave the mode. Save
  works in the mode and saves the design only.
- **Leaving the mode** (`setTestMode(false)`) takes the pump off with its
  water, reconnects the fixtures (all off) and drops the test. Everything
  else stays as the user left it: the spacer, the plugs and the shut valves.
- `UserAction::Kind` gains six actions, each asked of the gate before it acts.
  A refused one changes nothing and shows the gate's text:
  - **`PressureTest`** (`on`: to turn the mode on);
  - **`PlugOutlets`**;
  - **`AttachPump`** (`outlet`: the port). It is asked twice: first by the
    panel's "Attach the pump" with no port, then by the board's click with
    the port picked. F13's tutorial gate sees the port-less ask first;
  - **`DetachPump`**;
  - **`Stroke`**;
  - **`Release`**.
- **The test's own refusals come after the gate,** as the app's rules:
  `Editor::allowed()` asks `testRefusal()` (`pressuretesttext.h`) once the
  gate has let the action through. A plugged fixture's switch is refused
  with "Washing machine is disconnected for the pressure test".

### The toolbar, the dock and the panel

- **`pressureTestToolBar`,** not movable, in the main row after
  `riserToolBar`, holds the checkable `pressureTestAction` with the
  `pressure-test.svg` icon. It shows its icon only, in every language. Its
  tooltip is the text, "Pressure test", then a line describing it.
- **`pressureTestDock`,** on the right, tabbed with Properties, holds the
  `pressureTestPanel`. It is hidden while the mode is off, so the default
  view keeps its 0.52 px per mm, and it is shown and raised when the mode
  comes on.
- **The panel:**
  - the title, "Pressure test: cold line" once a pump is on;
  - the four checks as check boxes the user can't toggle, each unticked one
    with its detail ("Still fitted: WM1", "Open ports: T1", "The cold line
    is open to its riser");
  - "Plug the outlets", hidden whenever check 4 is ticked;
  - the rated-below list;
  - "Attach the pump", or "Pump on T1" with the needle, Pump, Release and
    "Take off the pump";
  - the stage ("Pump to 9.0 bar", "Stage 1 of 2: hold at 9.0 bar", "Let the
    pressure down to 6.0 bar", "Stage 2 of 2: hold at 6.0 bar") with the time
    left in `m:ss`;
  - the result.

  It follows every solve, every step and a language switch.
- **The result's hint:** "Pressure test on the cold line: passed" (or
  failed) in the status bar for 6 s, like F09's and F11's moments.

### The board

- **Picking the port:** "Attach the pump" puts the pipe tool's ring on every
  port in `pumpPorts()`. The status bar says "Click a lit port to attach the
  pump" as its idle text, as it shows the pipe tool's instruction, until the
  pick ends. A click on a lit port asks the gate and attaches the pump. Esc,
  any other click, leaving the mode and New or Open cancel.
- **The pump** is an original picture of a hand test pump
  (`hand-pump.svg`: a tank, a lever and a round gauge, 60 × 100 mm),
  drawn beside its port with its reading below it as a gauge's. Its own
  gauge reads to 60 bar, as a common hand pump's does.
  - It stands on the side away from the other line: left on the cold line,
    right on the hot. It steps further out along that side, 10 mm at a time,
    until it covers no part and no joint.
  - Its hose runs from the port to the pump. From a port facing down (a
    manifold outlet, a line's bottom) it drops 40 mm first and then runs
    across, so it never passes through another port.
- **Plugged fixtures** are dimmed, and each pipe has a cap at its fixture
  end.
- **Once the result is in,** each of its leaks (a joint or a part) is
  outlined in red until the test is dropped or a stroke starts it again.

### Builder's rulings made during the build

The owner approved the design; these were decided while building it and
have not been seen by the owner yet:

- **Feeding needs plugged outlets.** The pump feeds only when its line's
  first valve from the riser is shut with the pump below it, *and* the
  outlets are plugged or the unit has no fixtures. Before that it only reads
  the pressure at its port. Without it, a running mixer joins the other
  riser into the pump's reach before plugging. Strokes need all four checks
  anyway, so nothing the user can do changes.
- **The needle's floor.** Within a moment the needle never goes below 0. At
  any solve while the pump feeds, a needle at or below 1e-9 becomes exactly
  0, with the stretch. The laws as first written let a release that left it
  between 1e-9 and 0.01 bar dip below 0 and stay there, which would block
  stage 1.
- **Damage tolerance.** Damage from settling (`settle()`) uses a 1e-9 bar
  tolerance on "strictly above the rating", so the 10th stroke damages
  nothing: the solve's rounding put a manifold held at exactly 10 bar at
  10 + ε. `knock()` still compares without it, so the two damage rules
  differ by 1e-9 bar.
- **Readiness drop inside a step.** The timed solves inside `step()` skip the
  readiness check that drops the test: nothing inside a step can untick a
  check, since the leak controller only shuts valves and plugged cisterns
  don't fill. A future change that opens a valve inside a step must solve
  untimed. The check recomputes the joints, which costs about 65% more on
  each needle moment in the core alone. In the app the saving is smaller,
  because the panel recomputes the checks itself at every `solved()`. The
  final review measured, in Release, offscreen, with a seep at the pump's
  port, at ×60, before `ratedBelow()` was limited to the time before
  pumping:

  | Setup | Cost per 50 ms tick |
  |---|---|
  | Core alone | 1.85 ms |
  | Core with the panel's `testChecks()` and `ratedBelow()` | 4.9 ms |
  | Whole app | 10.5 ms |
  | Whole app, panel refresh disconnected | 7.4 ms |

  `ratedBelow()` now runs only at stage None and Pumping, so in the stages
  the panel's own cost is its `testChecks()`.
- **The stage cut** at a stage's end uses a 1e-9 s tolerance. After about
  900 needle moments the step's remaining seconds land a hair short of the
  stage's end.
- **Sections.** A flipped reducer's side port and its part go with `out`,
  to the section above, where its pressure is.
- **Mesh dirt.** Pumped water adds strainer mesh dirt through ADR 0027's
  existing law.
- **The toolbar is icon-only in every language.** With its text beside the
  icon, the row overflowed in Russian and Kazakh and pushed out the Risers
  toolbar's "Pressure drop" (`tst_waterevents::toolbarRowFitsEveryLanguage`).
- **The dock is raised only when the mode comes on,** not at every solve,
  which would take the tab away from Properties at every tick.
- **The Plug the outlets button hides whenever check 4 is ticked,** also on
  a unit with no fixtures.
- **The pump on the board** stands beside its port on the side away from the
  other line and steps out until it covers no part or joint. From a port
  facing down, its hose drops 40 mm first and then runs across. The drawn
  gauge reads to 60 bar.
- **The pump's own port never counts as tested (R12).** Found at the final
  review: a pump on a shut manifold outlet reached only its own port, yet
  the manifold counted as tested and the section below the reducer read
  9.0 bar. A part, and its section, are now tested only through a port the
  pump's water reached beyond the pump's own port. Such a test still reads
  "Passed" when nothing leaked; a hint to open the valve would be new scope.
- **A lower valve with a free `out` guards the test (R13).** Found at the
  final review: check 2 counts such an `out` closed only while the valve is
  shut, but `guardsTest()` covered only first valves and pipeless outlets.
  So the valve could be opened at pressure, and a controller reset could
  open a motorized one: the pump's water poured out and the test dropped.
  `guardsTest()` now also covers a valve whose `out` is in `pumpPorts()`,
  unless the pump is on it.

### Reference data

Checked on 2026-12-16; kinds as in ADR 0014.

| Item | Value | Unit | Kind | Source |
|---|---|---|---|---|
| Test pressure | 9 | bar | norm factor × practice value | ADR 0014 (1.5 × 6 bar, SP 40-102-2000 cl. 8.2, 8.5) |
| Working pressure | 6 | bar | practice | ADR 0014 |
| Hold at the test pressure | 30 | min | norm | ADR 0014 (SP 40-102-2000 cl. 8.5, first stage) |
| Hold at the working pressure | 30 | min | norm | ADR 0014 (SP 40-102-2000 cl. 8.5, second stage, "not less than 0.5 h") |
| Water per stroke of a hand test pump | 45 | mL | maker | Rothenberger RP 50-S, "0 – 45 ml/Stroke", 12 L tank, to 60 bar, https://rothenberger.com/scandi-en/v/60200; retailers list "approx. 45 ml/stroke". A smaller pump (Forsage F-HS-HP06) gives 13 mL per stroke. |
| Needle rise per stroke | 1.0 | bar | practice | Builder's call: the unit taken to yield 45 mL per bar, so the basic flow is predictable ("about nine clicks"). |
| Hand pump's gauge | 0–60 | bar | maker | Rothenberger RP 50-S, as above. |
| Pipes' stretch | 10% of their pressure in needle bars, τ 2 min | – | practice | Builder's call; SP 40-102-2000 cl. 8.5 requires topping up "ввиду деформации оболочки трубопровода" until stable but gives no number. |

### Changes to existing tests

None. Every existing test runs with its expected values unchanged, the
check valve's tests included. `tst_simulating::toolbarHasTheTimeControls`
and the Risers toolbar's pins hold because the mode's button is on a
toolbar of its own. `tst_canvas` keeps its 0.52 px per mm because the dock
is hidden outside the mode. `tst_hydraulics` and `tst_gate` only gained
tests.

### What this amends

- ADR 0014: the stroke's water, the needle's rise per stroke, the hand
  pump's gauge and the pipes' stretch are reference values. Their rows and
  sources are in "Reference data" above; the test's pressures and holds are
  ADR 0014's own.
- ADR 0018: `UserAction` gains `PressureTest` (`on`), `PlugOutlets`,
  `AttachPump` (`outlet`), `DetachPump`, `Stroke` and `Release`. The
  pressure test refuses after the gate, through `Editor`.
- ADR 0023: the pump is a third source while it feeds; a check valve passes
  no pressure backwards; a step's moments also end where the needle has
  moved by `NeedleStep` and at each stage's end; damage from `settle()`
  takes a 1e-9 bar tolerance; `solve()` runs `testWatch()` between
  `settle()` and `announce()`, and emits `testDone()` after it.
- ADR 0024: the live state gains the mode, the plugged outlets, the pump,
  the needle, the stretch and the test, under the same rules; the mode's
  button is on a toolbar of its own after `riserToolBar`; the checklist is a
  dock tabbed with Properties.
- ADR 0025: the test records the leaks the pump's water reaches and fails on
  any of them; a plugged fixture's fault opens nothing, since its hose is
  off; the result's leaks are outlined on the board.

## Rejected alternatives

- **Only the meter refused, the rest shown by its consequences** (the
  owner's option B) — less to build, but a user could pass with the gauges
  on.
- **Pumping to the target in one click, the second stage started by the
  app** (option B) — fewer clicks, but no overpumping and no reading of the
  needle.
- **A jumper between the lines,** so one pump tests both — one run instead
  of two, but one more thing on the board and in the checklist.
- **Every closed stretch keeping its own water,** with water passing
  between stretches by the parts' rules — truest to life, but a second
  simulation beside the first, about twice the work and the tests.
- **Trapped pressure everywhere,** closing any valve in normal running
  holding the pressure behind it — real, but it changes how normal water
  behaves and existing tests' expected values.
- **The mode's button in the Simulation toolbar,** as the roadmap first said
  — it changes `tst_simulating::toolbarHasTheTimeControls`'s expected
  value.
- **The needle's net flow read from the elements at the pump's node** — the
  same quantity, but it carried the solve's rounding noise (up to about
  1e-7 L/min) and moved a leak-free needle.
- **A readiness check at every timed solve** — the same result, about 65%
  slower on every needle moment in the core alone (see "Readiness drop
  inside a step" for the app's numbers).

## Consequences

- The unit can be tested before the water goes on: a wrong joint fails the
  test and is outlined before it floods anyone. The check valve and the
  reducer decide what a test reaches, so a test from the wrong port leaves
  parts untested. Core tests (`tst_pressuretest`) pin each law with values
  worked out by hand; the design's scenario in `tst_pressuretesting`
  (`scenarioMeterStillFittedIsRefused`, `scenarioCleanUnitFromTheTopPasses`,
  `scenarioFlaxOnAUnionFails`,
  `scenarioFromAManifoldOutletLeavesTheTopUntested`,
  `scenarioFixingTheJointPasses`) drives it through the app.
- A seep at 9 bar makes a needle moment about every 0.16 simulated s, each a
  solve of about 1.4 ms; at ×60 that is a few hundred solves a real second.
  The panel also runs `testChecks()` on every refresh in the mode, and
  `ratedBelow()` only before pumping (stage None and Pumping).
  `tst_pressuretest` takes about 30 s, mostly its two tick tests.
- F13's tutorial step 6 tests a line whose pump port reaches the hidden
  wrong joint; it can wait for the new actions and read `testStage()` and
  `testResult()`.
- F14 makes the test pressure, working pressure and hold times editable;
  the rated-below list starts to matter then.
- F16's parts list never counts the pump or the outlet caps.
- The new Kazakh texts follow the existing vocabulary and are reviewed by a
  native speaker after F20.

## Amended by F13: the checks follow the pump's line

Once a pump is attached, the four checks cover only the line it is on, the
owner's choice (c) for the tutorial: a plumber testing one line does not
touch the other.

- `meters`, `fitted` and `open` keep only parts of the pump's line (its
  parts, side parts, manifold sections and end). `openLines` considers
  that line alone. `plugged` stays global, as the fixtures are one unit.
- `guardsTest` follows the line: any valve off the pump's line, its first
  valve and its manifold outlets included, no longer guards the test.
- With no pump the checks cover the whole unit, as F12 built them.

Two F12 tests changed with it. `inletCheck`: the hot line's open first
valve no longer counts while the pump is on cold, and counts again once the
pump is detached. `pumpFeedsOnlyOncePlugged`: a comment only.

See `docs/superpowers/specs/2026-12-16-f13-tutorial-design.md`, "Change to
F12".
