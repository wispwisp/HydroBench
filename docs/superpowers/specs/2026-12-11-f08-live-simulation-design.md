# F08: live simulation, pressure and flow (design)

Date: 2026-12-11 · Approved by the owner on 2026-12-11 · Roadmap: [F08](../../roadmap.md#f08-live-simulation-pressure-and-flow).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Simulation".
Builds on: [F05](2026-12-08-f05-cabinet-editor-design.md),
[F06](2026-12-10-f06-joints-design.md),
[F07](2026-12-10-f07-pipes-and-fixtures-design.md).

## Intent

Until now the unit is a drawing. F08 makes it live: the user opens valves by
their handles and turns fixtures on with a button, and the app works out the
pressure everywhere and the flow through every part of what was built.
Gauges read bar, running fixtures show litres per minute, meters count
litres as simulated time runs, and arrows show which way water moves in the
pipes.

Why: this is the "watch the unit behave" half of the product. Mistakes must
behave as in a real flat from the start: a check valve fitted backwards
blocks the line, a meter fitted backwards counts down, a long thin pipe cuts
the flow, and a port left open pours. F09 (leaks), F11 (riser events, water
hammer, clogging), F12 (pressure test), F13 (the tutorial's "water on" step)
and F14 (engineering values) all stand on this solver and this live state.
The basic flow stays as simple as F05 to F07: no hydraulic value is typed to
see water run.

## Goals

### What the user sees

```
 Edit  View  Settings  Language
 [⌇ Pipe] [PPR pipe 20 (welded) ▾]   Time [⏸] [×1] [×10] [×60]
┌Components──┬───────────────────────────────────────────┬Properties──┐
│ ...        │ Cold                  Hot                 │            │
│            │  ┃                     ┃                  │            │
│            │ ⟦BV1⟧ handle across:   ⟦BV2⟧ handle along: │            │
│            │  ┃      closed          ┃      open        │            │
│            │ [WM1]  12.4 L         [WM2]  0.0 L        │            │
│            │ [PRV1]─(PG1) 3.0 bar  [PRV2]─(PG2) 3.0 bar│            │
│            │ [ M1 ][ M2 ]C          [ M3 ]C            │            │
│            │   │ ┆ │                  │                │            │
│            │   │ ┆ 24 L/min (red: outlet open, no pipe)│            │
│            │   ↓   ↓  arrows along pipes with flow     │            │
│            │ [kitchen mixer ●]   [WC ○]                │            │
│            │══════ 8.9 L/min ══════════════════ floor ═│            │
└────────────┴───────────────────────────────────────────┴────────────┘
   ● fixture on, ○ off
```

### Opening and closing valves

- **What has a handle:** ball valves (both kinds), the motorized valve's
  knob, and the valve on each manifold outlet. A click on a handle opens or
  closes that valve. A closed valve's handle is drawn turned across the pipe
  (a quarter turn of the picture's `handle` element, or `handle-<n>` on a
  manifold, about its pivot); an open one along the pipe, as the pictures
  are drawn now.
- **A click on a handle** is a press and release without moving past the
  drag distance. A drag that starts on a handle moves the part, as a drag
  anywhere on a part does today. A click on the body selects, as today. The
  click that switches a valve also selects its part (builder's call, as in
  Electricity), so the panel shows what was touched.
- **Handles take clicks over an area larger than their drawing** (builder's
  call): a manifold outlet's handle is about 4×9 px at the default view. The
  click area stays within the part's picture and never covers another
  handle.
- **With the pipe tool on**, every press belongs to the tool (F07): handles
  don't switch.

### Turning fixtures on and off (owner, choice A)

- **Every fixture shows a small round button drawn by the app** on its
  picture, clear of its inlets: filled when on, hollow when off. A click on
  the button switches the fixture; a click anywhere else on the fixture
  selects it, as today; a drag that starts on the button moves the fixture.
  The click that switches also selects. The button takes clicks over an area
  larger than its drawing, as handles do. With the pipe tool on, buttons
  don't switch.
- **A mixer's button opens it fully, cold and hot together.** While it is
  on, its cold and hot inlets are joined inside it (product design), so the
  stronger side can push water back into the weaker one. The core covers
  that backflow; the app shows it in F11.
- **Washing machine and dishwasher** run while on, until clicked off.
- **The toilet cistern (owner, choice A):** a click on its button flushes
  it. Its tank refills 6 L (builder's call) at whatever flow it gets, and
  then its float valve shuts by itself and the button goes hollow. A click
  while it fills does nothing. A new cistern starts full. While it fills it
  shows its flow like any running fixture. Its tank gains water only while
  simulated time runs and water reaches it: with time paused, its outlet
  valve closed or no pressure, the fill waits and goes on from where it was
  when water comes back. Low pressure fills it slowly (F14's scenario
  relies on this).

### Starting states (owner, choice A)

- **Every valve starts closed, except motorized valves,** which start open:
  they are normally open, and F09's controller shuts them. Ball valves (both
  kinds) and every manifold outlet valve start closed, so an unused outlet
  pours only if the user opens it. To get water to a tap, the user opens the
  line's ball valve, that outlet's valve, then the tap.
- Fixtures start off; a cistern starts full; meters start at 0 L.
- **State belongs to the object** for as long as it exists in the session:
  moving, flipping or editing a part, moving a fixture, or deleting it and
  undoing the deletion keeps its valve, button, tank and meter state. Ids
  are never reused, so a newly dropped part or fixture always starts in its
  starting state.
- **Not saved:** F10's files store the design only, as its roadmap entry
  says. Opening a file will start every object in its starting state.

### Where water goes

- **Two networks joined only at mixers that are on:** the cold riser feeds
  what is connected to it, the hot riser what is connected to it. Each riser
  is a pressure source of 4 bar at its bottom end (ADR 0014), the same for
  both, fixed in F08: F11 adds the night pressure and the pressure drop, and
  F14 makes the pressures editable.
- **Open ports pour (owner, choice A).** Wherever water can reach a port
  that nothing is screwed onto, it pours out, as from a tap fully open:
  - a manifold outlet with no pipe (with its valve open);
  - a free side port on a tee, or the reducer's free gauge port;
  - a manifold's free end with no cap or air vent;
  - the bottom of a line with no manifold;
  - both sides of a joint the app found no fitting for (F06's broken red
    joint): nothing holds those two parts together.

  **The riser's own end doesn't pour** (builder's call): the riser stands for
  the building's supply, which reaches the flat only through the first part
  screwed onto it. A line with no parts stays dry, so the empty board, the
  first screen and an unbuilt line never pour. A line with any part on it
  pours from its bottom when nothing is below.

  The meter counts that water and the pressures fall with it. **A pouring
  port shows its flow in red** at the port ("24 L/min"). F09 adds the drops,
  the puddle, the litres on the floor and the wet sensors.
- **A fixture inlet with no pipe doesn't pour:** a fixture takes water only
  through its pipes (builder's call). A mixer piped on one side only runs on
  that side.
- **A part cut off from both risers reads 0 bar** (builder's call): F08
  doesn't hold trapped pressure in a closed-off stretch. F12's pressure test
  needs a closed unit to hold its pressure and brings that.
- Height is ignored: a metre of height is 0.1 bar, and the whole unit spans
  about one metre.

### How parts behave

- **Pressure falls with the square of the flow** through every part water
  passes, from its catalog loss coefficient (ζ, ADR 0013), and along every
  pipe, from its length and its inner diameter (outer diameter less two
  walls, ADR 0014): PPR 20 has 14.4 mm, metal-plastic 16 has 12.0 mm and
  PEX 16 has 11.6 mm. A long or thin pipe cuts the flow.
- **Fixtures are orifices:** each gives its design flow (ADR 0014) at its
  minimum pressure, 1.96 bar at its inlet, which is what the norm's minimum
  means, and its flow grows and falls with the square root of the pressure.
  At 3 bar a kitchen mixer gives about 8.9 L/min, less what its pipe loses.
  A mixer's design flow is its total, cold and hot together.
- **A closed valve** passes nothing.
- **A check valve** passes water only along its arrow; fitted backwards it
  blocks the line.
- **The reducer** throttles so that the pressure at its out port never rises
  above its set point, and never raises a pressure. Its seat is open
  whenever the pressure at its out port is below the set point, so reverse
  flow passes it then (product design). It closes when the pressure at its
  out port would rise above the set point. **Fitted backwards**, its out port
  faces the riser, whose 4 bar is above the set point, so it shuts and blocks
  the line.
- **The reducer's gauge port reads the pressure after the reducer**, as on
  the reducers sold.
- **The meter** counts litres along its arrow: water running against the
  arrow counts down, so a meter fitted backwards counts down, and its
  reading can go below 0.
- **A strainer fitted backwards** works as normal (its loss either way).
- **Gauges, arrestors, plugs, caps and air vents** pass no water. A gauge
  reads the pressure where it is screwed in.

### Readings on the board

- **Always shown,** not behind a setting: they are what the instruments
  show.
  - **A gauge:** its needle turns to the pressure (the picture's `needle`
    element, 270° from zero to full scale) and stops at the end of its scale
    when the pressure is above it. Its reading in bar, one decimal, is
    written beside the gauge, clear of other labels.
  - **A meter:** its litres, one decimal, beside it.
  - **A running fixture:** its flow in L/min, one decimal, on the floor
    under it. A fixture that is off, or on with no water reaching it, shows
    no flow.
  - **A pouring port:** its flow in L/min in red at the port.
- Readings are at least as readable as designations: 11 px at the default
  view (F05a). They are drawn in the UI language's number format and units
  ("3.0 bar", "3,0 бар"), follow a language switch without a restart, and
  read well on the dark and the light theme.
- **Flow arrows** along each pipe where water flows, pointing with the flow
  (a mixer's backflow turns them round). **View → Show flow arrows** turns
  them off and on; it is on by default and remembered like the theme. It
  hides only the arrows.
- Readings and arrows follow every change at once: a click on a handle or a
  button, an edit, an undo or a redo, and every step of time.

### The Simulation toolbar

- A second toolbar, **Simulation**, in the same row as the pipe tool's,
  holding the time controls **Pause, ×1, ×10, ×60**, one of them checked.
  Every launch starts at **×1** (builder's call: meters and cisterns move at
  the real rate); the choice is not saved. The toolbar keeps to the one row,
  so the default view keeps its 0.52 px per mm (ADR 0022).
- Simulated time moves from a timer by its tick times the speed, as in
  Electricity: at ×10 a tick of 50 ms is half a simulated second. The core
  never reads the clock, so the same simulated time gives the same litres at
  every speed.
- Paused, a click still opens a valve and starts a fixture, and the
  pressures and flows show at once; only what counts with time (meters, a
  cistern's tank) waits.

### Experiments, not edits

- Opening and closing valves and switching fixtures are not edits: they
  don't go on the undo stack, and undo and redo never change them. An edit
  that changes the water (a part, a joint, a pipe, a set point) is undone as
  before, and the water follows the restored design.
- **The gate:** a click on a handle or a fixture's button asks the action
  gate first (ADR 0018), with new kinds of user action carrying the object,
  the manifold outlet where there is one, and the new state, so the tutorial
  (F13) can ask for "open the mixer" or "open BV1". A refused click changes
  nothing and shows the gate's text. The time controls and the arrows toggle
  never ask.

### Speed

- **One solve per edit.** Every undo or redo step ends in one solve and one
  routing, however many model calls it makes. F07's review found that a
  multi-step undo (a section removal with three pipes) re-routes once per
  call; the solve would multiply that.
- A whole unit (the tutorial's two lines and six piped fixtures) switches
  and redraws without visible lag.

### Languages

Every new text (the toolbar's name and buttons, Pause, the arrows toggle,
units in readings, hints from the gate) ships in Russian, Kazakh and English
and changes on a language switch without a restart.

## Non-goals

- Riser pressure readout, night pressure and pressure drop (F11); water
  hammer and strainer clogging (F11).
- Leaks from sealing or ratings, drops, puddles, litres on the floor,
  sensors and the controller (F09); a fault menu on fixtures (F09).
- Saving any live state (F10 stores the design only).
- Editable riser pressures, loss coefficients, flows (F14); the results dock,
  the flows table and marking a fixture below its minimum (F15).
- Live values in the properties panel; status bar messages for water events;
  arrows on the cabinet's lines (pipes only).
- Trapped pressure in a closed-off stretch (F12).
- Temperature, height, transient waves (product design).
- A pouring fixture inlet or hose; a half-open valve or a mixer lever set
  between closed and full.

## Anti-goals

- A unit that would pour shown dry: an open port with water behind it
  always pours.
- A basic flow that needs a value typed before water runs.
- A click meant to select that turns water on, or a click on a handle or
  button that doesn't switch.
- Valve and fixture clicks on the undo stack, or undo changing them.
- Results that depend on the speed setting or on how often the timer ticks.
- Readings smaller than designations at the default view, or a second
  toolbar row that costs the default view its 0.52 px per mm.
- Visible lag when switching on a whole unit.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). The
  solver, the live state and time live in `hydrocore` with no GUI
  (ADR 0006), and are covered by unit tests whose expected values are worked
  out by hand from the laws above, never read back from the code.
- Red/green TDD (ADR 0008); GUI tests offscreen, driven by real clicks on
  handles, buttons and the toolbar, with screenshots inspected. Ported code
  goes in test first (ADR 0007): `tst_nodalsolver` against an empty stub
  before `nodalsolver.*` comes over.
- The MSVC rules in `docs/windows-ci.md`, starting with no raw `u"…"`
  literal where a `QStringView` is expected (`u"…"_s` instead), and the
  doc's grep before the work is reported done.
- Every new text in Russian, Kazakh and English; the translation check stays
  green.
- The scratch project of the drag preview (ADR 0020) is never simulated.
- **Existing tests:** no expected value changes. `tst_piping` pins the pipe
  system drop-down as the main toolbar's last item, which is why the time
  controls go on a toolbar of their own. Existing tests that click the
  middle of a ball valve, where its handle is, will now also switch it; the
  part is still selected, so the assertions of `tst_editing` and
  `tst_piping` hold.
  - **One test changes, approved by the owner (choice A, 2026-12-11):**
    `tst_gate::viewingNeverAsks` clicks the middle of a ball valve with the
    gate refusing everything, then asserts the gate was never asked and the
    status bar says "Ready". That click now lands on the handle and asks the
    gate. Its click moves onto the valve's body outside the handle's click
    area (its top thread); every assertion stays. A new test pins that a
    click on the handle does ask.

  If another existing test turns out to pin something F08 changes, the
  builder stops and asks.

## Approaches

How the solver works (builder's pick; the owner left the how to the builder,
and the product design already chose it):

- ***A steady-state network solve, repeated until it settles:*** **chosen.**
  Each round linearises every part and pipe around its last flow and solves
  the pressures with Electricity's nodal solver, used with real numbers; each
  round also settles whether each check valve and reducer is open, shut or
  holding its set point. Electricity's `Simulation` shape comes with it: live
  state by object id beside the design, a solve after every edit and every
  click, and time that jumps to each event's exact moment (a cistern
  filling up).
- *Tracing a path from each riser to each tap.* Rejected: it breaks on
  parallel taps, shared manifolds and backflow through a mixer.
- *EPANET's toolkit.* Rejected: a C library, while ADR 0004 allows only Qt,
  and built for city networks; ours is two trees of about sixty nodes.
- *A full transient (water-hammer wave) simulation.* Rejected in the product
  design.

What water does at an open port (the owner chose):

- ***A. Open ports pour from F08 on:*** **chosen.** Valves start closed
  except motorized valves, so an unused outlet pours only if opened. Getting
  water to a tap takes the line's valve, the outlet's valve and the tap.
- *B. Open ports stay shut until F09.* Valves could start open now, but F09
  would then flood every unused outlet and have to settle it anyway.
- *C. Open ports never pour.* Simplest, but a unit missing its cap would
  work: the "all fine for a unit that would flood" anti-goal.

How the cistern works (the owner chose):

- ***A. A click flushes it, and it shuts itself when full:*** **chosen.**
- *B. Plain on and off,* running until clicked again; F14 would have to add
  the float valve.

How a fixture is switched (the owner chose):

- ***A. A small on/off button on each fixture:*** **chosen.** Selecting a
  fixture never runs water, and what runs shows at a glance.
- *B. A click anywhere on the fixture switches it and selects it.* The
  biggest target, but looking at a fixture would turn it on or off.

## Decided by the owner

- Open ports pour from F08 on; every valve starts closed except motorized
  valves; an unused outlet pours only if opened (choice A, 2026-12-11).
- A click flushes the cistern, which refills a fixed amount and shuts itself;
  a click while it fills does nothing (choice A, 2026-12-11).
- Fixtures switch by a small on/off button; a click elsewhere selects
  (choice A, 2026-12-11).
- `tst_gate::viewingNeverAsks` clicks the ball valve's body outside its
  handle instead of its middle, keeping every assertion (choice A,
  2026-12-11).
- The fixture button, after the final review (2026-12-11): radius 13 mm at
  (width − 15, height − 15) mm, taking clicks within a circle of 16 mm; off
  a dark disc (#1e2226) with a white power symbol, on filled in
  `Theme::coldWaterColor()` with the same symbol; the pointer a pointing
  hand over a button and over a handle whose valve a click switches, with
  the pipe tool off.
- Readings are always shown, zero included ("0.0 bar", "0.0 L");
  `tst_canvas`'s shared `texts()` helper skips instrument readings and pour
  labels, so `followsTheModel` and `languageSwitchKeepsDesignations` keep
  every assertion and expected value (2026-12-11).
- Approved as proposed (2026-12-11): what counts as an open port and the red
  flow label there; unpiped fixture inlets don't pour; starting states and
  state kept by object; a closed handle turned across the pipe and handles'
  larger click area; the cistern's 6 L, its fill waiting without water and
  its tank kept by object; the mixer's button opening both sides and its
  label showing the total; readings always shown (needle and number beside
  the gauge, stopping at full scale; litres beside the meter, below 0 when
  backwards; L/min on the floor under a fixture); the reducer's gauge port
  reading after it; View → Show flow arrows, on by default and remembered;
  the time controls on their own Simulation toolbar in the same row, ×1 at
  every launch; valve and fixture clicks asking the gate, the time controls
  not; with the pipe tool on, nothing switches; both risers at 4 bar;
  fixtures giving their design flow at 1.96 bar; pipe losses from length and
  inner diameter; a backwards check valve or reducer blocking, a backwards
  strainer working; reverse flow through a reducer below its set point; one
  solve per edit, including a multi-step undo.
- From the roadmap: click a valve handle to open or close it, click a
  fixture to turn it on or off; gauges in bar, fixtures in L/min, meters in
  litres; flow arrows with a toggle; the Simulation toolbar with paused, ×1,
  ×10 and ×60; each riser its own pressure; backflow covered by core tests
  here and shown in F11; ADRs for the engine and for live state beside the
  design; the ports listed there.

## Builder's calls

- **The riser's own end never pours:** an empty line stays dry; water pours
  only from ports below a part on the riser.
- **Height ignored,** and **trapped pressure left to F12:** a stretch cut off
  from both risers reads 0 bar.
- **Readings beside the instruments,** on the side clear of other labels; a
  fixture's flow under the floor line, inside the default view.
- **×1 at every launch,** not saved.
- **The cistern's tank is 6 L,** a common flush volume; no norm is cited.
- **Two ADRs:** the hydraulic simulation engine (the network, element laws,
  open ports, orifice calibration, the reducer and check valve rules, the
  iteration and its cap, time and events) and live state beside the design
  (state by object id, starting states, not undoable, not saved, the new
  user actions, the time controls and their toolbar). They amend ADR 0017
  (one change per undo step), 0018 (the new user actions) and 0022 (the
  simulation controls on a toolbar of their own in the same row, not on
  `mainToolBar`).
- **Roadmap notes:** F08's entry gets its design and plan links. F09's entry
  notes that pouring ports exist from F08 and need F09's puddle too; F13's
  notes that on the tutorial unit, whose only gauge per line is on the
  reducer's port, both gauges read 3 bar, so "the gauges read 4 and 3 bar"
  needs a gauge before the reducer.

## Scenario test

From the roadmap, adapted to the owner's choices (valves start closed):

1. Build a cold line through the editor, top to bottom: ball valve, meter,
   check valve, a tee with a 0–10 gauge, the reducer with a 0–10 gauge on its
   port, and a manifold section with a cap. Drop a kitchen mixer and run one
   pipe from an outlet to its cold inlet. Assert every gauge reads 0 and the
   mixer's button is hollow.
2. Click the ball valve's handle: assert it is open in the live state, the
   gauge before the reducer reads 4.0 bar and the one after reads 3.0 bar.
3. Click the piped outlet's handle, then the mixer's button: assert the
   mixer's flow equals the value worked out by hand from the laws above for
   this line and pipe, and the arrows on its pipe point down.
4. Run 60 simulated seconds through the time controls: assert the meter
   counts the mixer's flow times one minute, within rounding.
5. Flip the meter (Edit → Flip) and run another 60 s: assert it counts down
   by the same amount.
6. Open an unused outlet: assert it pours, shown in red, and the meter counts
   faster.

Screenshots at each step, plus a whole unit running in the dark and light
themes, a cistern filling, readings in Russian and Kazakh, and the default
view with both toolbars.

## Left to the builder

The data structures of the live state, the network's nodes and branches,
the bores used with ζ, the iteration's tolerances and round cap, losses in
joints' fittings, the mixing loss inside a mixer, the size of an open port's
orifice, the button's look and place on each fixture, the readings' exact
placement and the arrows' look and spacing, the Pause icon, the shape of the
new user actions, how one change per undo step is achieved, and the tests
beyond the scenario.
