# F09: leaks and leak protection (design)

Date: 2026-12-14 · Roadmap: [F09](../../roadmap.md#f09-leaks-and-leak-protection).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Simulation", leaks.
Builds on: [F06](2026-12-10-f06-joints-design.md) (joints and their sealing check),
[F07](2026-12-10-f07-pipes-and-fixtures-design.md) (fixtures on the floor),
[F08](2026-12-11-f08-live-simulation-design.md) (the solve, live state, pours, time).

## Intent

Until now a unit built wrong still holds water, except at a port left open.
F09 makes mistakes leak the way they would in a flat: a joint sealed wrong
leaks once water reaches it, a fixture's hose can burst or drip, and every
leak puts litres on the floor below it. Leak protection then does its job: a
floor sensor that the water reaches gets wet, the controller raises its alarm
and shuts every motorized valve after the valves' drive time, and the user
resets it by drying the sensor and reopening the valves from the controller.

Why: the product design's anti-goal is "a simulation that says 'all fine' for
a unit that would leak, burst or flood the neighbours". Approach C for joints
(the user can get sealing wrong) only teaches anything once a wrong seal
shows itself: F06 keeps it hidden until water reveals it (ADR 0021), and F09
is that water. The tutorial (F13) teaches which mistakes leak and where a
sensor belongs; F11 (water hammer) and F12 (the pressure test) build on the
leaks and the damage made here.

## Goals

### What the user sees

```
          ┃ BV1
          ✱  0.1 L/min        ← a leaking joint: red flow, drops below it
          ┃ MV1  (knob)
          ┊
          ┊      drops fall straight down to the floor
   [LC1 ● red light: alarm]
          ┊
 [LS1 wet]≈≈≈≈≈≈≈        [WM ⏻]≈≈≈≈≈≈≈≈≈≈≈≈≈≈
══════════ 0.8 L ═════════════════ 14.2 L ════════ floor
 sensor in the                    burst hose: a wider puddle
 puddle: wet
 Status bar:  LC1: leak alarm
```

### What leaks

Every leak is an opening to the open air in F08's network, so it takes water
the way a pour does: the pressures fall with it, the taps below it slow down,
and a meter it draws through counts its litres.

- **Ports left open** pour as in F08 (ADR 0023). F09 adds their drops and
  puddle like any other leak.
- **A joint sealed wrong** (any seal of the joint with F06's `sealingFault`:
  a gasket on a thread, a winding on a union nut, PTFE tape alone on ¾″)
  seeps whenever its joint has pressure; one below a closed valve stays dry.
  One seep per joint, however many of its seals are wrong, at the same rate
  for every mistake (owner approved): about **0.1 L/min at 3 bar**, growing
  with the square root of the pressure.
  - The joint onto the riser always has the riser's pressure, so a wrong seal
    there seeps even with every valve closed.
  - The automatic pipe-end fittings (F07) have no sealing choice and never
    leak.
- **Fixture faults** (owner, choice A for the drip), set from the fixture's
  right-click menu:
  - **Burst hose:** the fixture's cold hose is open to the air at its cold
    inlet, like F08's pour from an open ½″ port, so it takes what the line
    can deliver there (tens of litres a minute).
  - **Drip:** a trickle at the cold hose's nut onto the floor, the same seep
    as a wrong seal (about 0.1 L/min at 3 bar).
  - Both are on the **cold hose** of every fixture (builder's call; every
    fixture has one, and a mixer's hot hose stays whole).
  - Both leak **whenever water reaches the cold inlet**, whether the fixture
    is on or off: a hose is under pressure while its outlet valve is open. A
    closed outlet valve or a shut motorized valve stops them; turning the
    fixture off doesn't.
- **A part above its rated pressure** (a part type with `ratedPressure` in
  the catalog; gauges and parts without one never) is **damaged** the moment
  the pressure at any of its ports goes above its rating. It then seeps like
  a wrong seal for the rest of the session, even after the pressure falls,
  as damaged parts do (owner approved): F11's water hammer lasts a moment,
  and a leak that stopped with it would go unnoticed. A newly dropped part is
  whole; removing a damaged one and undoing the removal brings it back
  damaged (state by object, ADR 0024).
  - **Not reachable in the app in F09:** the risers are fixed at 4 bar and
    the lowest rating in the catalog is 10 bar. Core tests cover it through
    `setRiserPressure`; the user first sees it with F11's water hammer.
  - Damage is for parts only in F09: fittings, pipes and fixtures keep no
    damage (F11 and F12 decide if they need it).

### Where water lands, and the puddle (owner, choice A)

- **Every leak falls straight down** to the floor (`Board::FloorY`) under
  its leak point: a joint under the joint, a pouring port under the port, a
  fixture fault under its cold inlet, a damaged part under the part. Height
  and what lies in between are ignored.
- **Each leak has its own puddle** centred where its water lands. Its width
  grows with its litres: **about 30 cm across after the first litre and
  never wider than 60 cm** (width = min(300 mm × √litres, 600 mm), owner
  approved). The floor is only about 1.8 m wide, so a bigger cap would cover
  it all.
- **Puddles that overlap are one wet stretch** of floor: drawn as one, with
  their litres added (builder's call, owner approved). A stretch is as wide
  as its puddles reach; joining doesn't make any of them spread further.
- **Water stays where it fell** and never dries by itself (builder's call,
  owner approved). A puddle keeps its place; if its leak moves (a fixture
  with a burst hose dragged along the floor), the new water starts a new
  puddle under the new place.
- **A sensor is wet** while any puddle reaches its picture's width on the
  floor. It gets wet at the exact moment the water reaches it, whatever the
  speed or the timer's tick (as F08's cistern fills to its exact moment).
  The sensor itself doesn't latch, as a real one doesn't: it is dry again
  once the water around it is mopped up. What latches is the controller's
  alarm (below). Builder's call, settled after the review.
- **The litres on the floor** are written on each stretch, one decimal, in
  the readings' style and size (F08: 11 px at the default view, the UI
  language's number format), clear of the fixtures' flow labels.

### The controller (owner, choice A for the hand override)

- **It watches every sensor and shuts every motorized valve of the project**
  (product design: there is no wiring to draw).
- **When a sensor gets wet,** its alarm starts at once: its light turns red.
  Its **drive time** then runs in simulated time, and when it ends every
  motorized valve of the project shuts. Water keeps flowing until then. With
  time paused the drive waits, like everything that counts with time (F08).
- **The drive time is 10 s**, a catalog value on the motorized valve
  (`driveTime`), within the makers' range found (builder's call; sources in
  "Reference data" below).
- **While the alarm stands, the controller holds the valves.** A click on a
  motorized valve's knob is refused, with a hint that explains the reset
  ("LC1 holds MV1 shut: dry the wet sensors, then click LC1"). This holds
  while the drive time runs too.
- **A leak above a motorized valve keeps going** after the alarm: the joint
  between the ball valve and the motorized valve, or the riser's joint. This
  comes from the physics, and it's the lesson: the valve only protects what
  is below it.
- **Without a controller,** sensors still show wet and nothing closes; knob
  clicks work as in F08. **Without a motorized valve,** the controller still
  raises its alarm and nothing closes (builder's calls, owner approved).
- **A controller placed while a sensor is wet** starts its alarm at once
  (builder's call: it watches from the moment it is there).

### The reset

The roadmap's order: dry the sensor, then open the valves from the
controller.

- **A click on a wet sensor mops up the stretch it is in, which dries it**
  (and any other sensor in that stretch). The mopped litres are gone. If a
  leak still feeds that place, water comes back and the sensor gets wet
  again when it reaches it.
- **A click on any puddle mops up its stretch** (builder's call, owner
  approved), so water that no sensor reached can be cleaned up too. Mopping
  a stretch by clicking the water dries a sensor standing in it just the
  same, so F13's "dry LS1" waits for LS1 to be dry, however it was mopped.
- **A click on the controller while the alarm stands** opens every motorized
  valve **at once** and turns its light back to normal, if every sensor is
  dry. If one is still wet, nothing changes and the hint names it ("LS1 is
  still wet: click it to mop up"). Opening at once is the builder's call: the
  drive time matters when closing, where every second is litres on the
  floor; on reopening a wait would only slow the reset. A reset during the
  drive time, with every sensor already dry, cancels the closing.
- **If the cause isn't fixed,** the water comes back after the reset and the
  alarm goes off again. Fixing it: the fault menu's None, a right sealing in
  the joint's panel (an edit, undoable as in F06), or a new part for a
  damaged one.
- **Clicks behave as on F08's handles:** a press and release without moving
  past the drag distance. The click that mops or resets also selects what
  was clicked (a sensor, the controller); a drag that starts on a sensor
  moves it, as today; a click on a dry sensor or a controller without an
  alarm only selects it. With the pipe tool on, none of them act. The
  pointer is a pointing hand over a wet sensor, a puddle and a controller in
  alarm, as over handles (F08).

### The fault menu

- **Right-click a fixture: Fault ▸ None · Burst hose · Drip**, one checked.
  A part's menu stays Flip and Delete only.
- Choosing one asks the action gate first, like a valve click, with a new
  user action carrying the fixture and the fault, so the tutorial (F13) can
  ask for "burst the washing machine's hose". A refused choice changes
  nothing and shows the gate's text.

### Live state, not edits

As F08's valves and buttons (ADR 0024):

- Faults, damage, puddles, wet sensors and the controller's alarm are kept
  by object id in `Simulation` (puddles by their leak and place), never on
  the undo stack, never saved (F10 stores the design only).
- An edit that changes a leak (a sealing, a part removed, a pipe, a fixture
  moved) is undone as before, and the leaks follow the restored design; the
  water already on the floor stays.
- **The gate:** setting a fault, mopping (a sensor or a puddle) and resetting
  the controller each ask the gate, with new kinds of user action, so the
  tutorial can wait for "dry LS1" and "reset LC1". The controller shutting
  the valves is not the user acting and asks nothing (ADR 0024).

### On the board

- **Drops at each leak point,** falling toward the floor, and the **leak's
  flow in red** beside it, in the style of F08's pours (a pour already shows
  its flow; it gains drops).
- **A puddle:** a thin water-blue stretch along the floor line, under
  fixtures and sensors, as wide as the model says, with its litres.
- **A wet sensor** shows water on its picture; **the controller** shows a
  light, red during the alarm, calm otherwise. New elements in their
  original SVGs (ADR 0012), readable on the dark and the light theme and at
  small sizes.
- Everything follows every change at once: a solve, a step of time, an edit,
  an undo or a redo.

### The status bar

Ported from Electricity: when no hint is showing, the status bar shows the
**newest condition still going**; with none, "Ready" (and the pipe tool's
instruction first while that tool is on, as today). This refines what was
agreed ("the latest event, no history"): a condition that ends leaves the
status bar, so it never names a leak that has stopped.

- Conditions: a leak (named with its reason: "Joint MV1–F1 leaks: winding on
  a union nut", "Washing machine: burst hose", "Washing machine drips",
  "CV1 leaks: damaged at 12.0 bar, rated 10 bar"), a wet sensor ("LS1 is wet") and the alarm ("LC1: leak alarm", then "LC1
  has shut MV1, MV2").
- **F08's pours from open ports are not conditions** (builder's call,
  settled after the review). While a line is being built its bottom pours
  as soon as one part is on it, so naming pours would push "Ready" and the
  editor's hints aside through the whole build; their red flow on the board
  already shows them, and they gain drops and a puddle like every leak.
  `tst_gate::lettingThroughWorks` and `tst_placing::successfulEditClearsTheHint`
  drop a lone meter, which pours, and assert "Ready".
- Moments (the valves reopened by a reset) show like a hint for a few
  seconds.
- No log of past events (builder's call; a results dock is F15).
- **Water reveals what F06 hid:** the leak's condition names the joint and
  why its seal is wrong. Before water, nothing says so (ADR 0021 holds).

### Languages

Every new text (the fault menu, the conditions and hints, the litres on the
floor) ships in Russian, Kazakh and English and changes on a language switch
without a restart.

## Non-goals

- Night pressure, pressure drop and water hammer (F11), so pressure damage
  is core-only in F09; the pressure test (F12).
- Damage to fittings, pipes or fixtures; leaks at the automatic pipe-end
  fittings.
- A fault on the hot hose; faults on parts (only fixtures get the menu); a
  Replace command for a damaged part.
- Water flowing to the lowest point, spreading past the cap, reaching the
  neighbours below, or drying by itself.
- Sensor wiring, controller settings, a battery or a sound.
- An event log; live values in the properties panel (as F08).
- Saving any live state.

## Anti-goals

- A unit that would leak shown dry: a wrong seal with pressure behind it
  always leaks, and every leak's water reaches the floor.
- A sensor that stays dry when a puddle reaches it, or gets wet from water
  that never reached it.
- A reset that brings water back while a sensor is still wet, or a knob
  click that defeats the alarm.
- Wrong sealing shown before water (ADR 0021).
- Faults, mopping or resets on the undo stack, or undo changing them.
- Results that depend on the speed or the timer's tick: the sensor gets wet
  and the valves shut at their exact moments.
- A basic flow that needs a value typed before anything leaks.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). Leaks,
  the floor, the controller and time live in `hydrocore` with no GUI
  (ADR 0006), covered by unit tests whose expected values are worked out by
  hand from the rules above, never read back from the code.
- Red/green TDD (ADR 0008); GUI tests offscreen, driven by real clicks on
  sensors, puddles, the controller, knobs and the fault menu, with
  screenshots inspected. Ported code goes in test first (ADR 0007): the
  controller's state machine (from Electricity's voltage relay) against an
  empty stub before its code comes over.
- The MSVC rules in `docs/windows-ci.md`, starting with no raw `u"…"`
  literal where a `QStringView` is expected (`u"…"_s` instead), and the
  doc's grep before the work is reported done.
- Every new text in Russian, Kazakh and English; the translation check stays
  green.
- The scratch project of the drag preview (ADR 0020) is never simulated.
- **Existing tests:** no expected value changes. `tst_editing` pins a part's
  menu as exactly Flip and Delete, so the fault items appear only on a
  fixture's menu. `tst_canvas`'s `texts()` skips readings and pour labels
  (owner, 2026-12-11); the litres on the floor are a new kind of reading
  and are skipped the same way only if an existing assertion would
  otherwise change, which needs the owner's approval first. Tests that run
  time with an open port now also grow a puddle; their assertions don't look
  at the floor. If an existing test turns out to pin something F09 changes,
  the builder stops and asks.

## Approaches

How it is built (builder's pick; the owner left the how to the builder):

- ***Leaks in the network, the floor and the controller in the simulation:***
  **chosen.** Each leak is one more element to the open air in F08's solve
  (ADR 0023 planned this), so leaks lower pressures and drive meters like
  pours. `Simulation` keeps faults, damage, puddles, wet sensors and the
  controller by object id, as it keeps meters and tanks, and its time steps
  stop at each sensor's wetting and at the end of the drive time. Damage
  that a solve finds adds a leak and solves again; damage only grows, so
  this ends (as Electricity's trips do). The controller is a small state
  machine ported from Electricity's voltage relay.
- *Leaks worked out after the solve, from its pressures.* Rejected: a burst
  hose would lower no pressure and count on no meter, so a flooding unit
  would read normal.
- *A protection object beside the simulation.* Rejected: the controller
  shuts valves (the simulation's) and leaks fill the floor (protection's),
  so the two would call each other every step; Electricity kept protection
  inside its simulation too.

How water on the floor reaches a sensor (the owner chose):

- ***A. A spreading puddle:*** **chosen.** It widens with its litres up to a
  cap; placement and reaction time both show.
- *B. A fixed wet patch under each leak.* Predictable, but the puddle never
  grows.
- *C. One shared floor:* any sensor goes off once enough water is down.
  Loses "put a sensor next to the machine".

Where a drip goes (the owner chose):

- ***A. Onto the floor:*** **chosen.** A slow leak at the hose's nut, the
  one that floods the neighbours by morning; it tests the protection.
- *B. Down the drain:* a dripping tap; the meter counts it, the floor stays
  dry and the protection never sees it.

Opening a shut motorized valve by hand during the alarm (the owner chose):

- ***A. No:*** **chosen.** The controller holds them; one clear way back.
- *B. Yes, like the real valves' manual override:* water runs again while
  the alarm stands.

## Decided by the owner (2026-12-14)

- The spreading puddle (choice A): about 30 cm across after the first
  litre, never wider than about 60 cm; puddles that meet join and their
  litres add; water stays until mopped; a sensor is wet when a puddle
  reaches any part of it.
- A drip lands on the floor (choice A).
- No hand opening of a motorized valve during the alarm (choice A).
- Approved as proposed: the fault menu (None, Burst hose, Drip) through the
  gate, not undoable, kept by the fixture, not saved; faults on the cold
  hose; burst about as hard as an open port, drip about 0.1 L/min at 3 bar;
  both leak whenever water reaches the hose, on or off; fixing by None;
  drops and the leak's flow in red; the alarm light, the drive time from
  makers' data, water flowing until the valves shut; the reset by clicking
  the wet sensor (mops its puddle) then the controller, which names a sensor
  still wet; a click on any puddle mops it; sensors without a controller
  show wet and nothing closes, a controller without motorized valves alarms
  and nothing closes; mop and reset clicks through the gate, none undoable;
  a wrong seal seeps whenever its joint has pressure, about the drip's rate,
  the same for every mistake; the leak's status bar text names the joint and
  the reason; a part above its rating stays damaged and leaking until
  replaced, core-only until F11; status bar events for leaks, wet sensors,
  the alarm and the valves.
- From the roadmap: the leak sources, litres on the floor where each leak
  is, wet sensors, the controller shutting every motorized valve after its
  drive time, the fault menu, drops and puddles, the alarm, status bar
  events, the reset order, the ADR, the ports and the scenario cases.

## Builder's calls

- **Leak rates:** a seep (wrong seal, drip, damage) is an orifice giving
  0.1 L/min at 3 bar (resistance 300 bar per (L/min)²); a burst hose is
  F08's open-port pour at a ½″ bore.
- **Puddle width** = min(300 mm × √litres, 600 mm), centred where the water
  lands.
- **The drive time,** 10 s, and the valves reopening at once on a reset.
- **The status bar** shows the newest condition still going, ported from
  Electricity, instead of only the latest event; F08's pours are not
  conditions.
- **A sensor doesn't latch:** it is wet while water reaches it, and mopping
  its stretch, from the sensor or from the water, dries it. The controller's
  alarm latches.
- **A controller placed while a sensor is wet** alarms at once.
- **A leak that moves** starts a new puddle; the old one stays.
- **One ADR, 0025, "Leaks, the leak controller and events":** the leak
  elements and their rates, damage, the floor and puddles, wet sensors, the
  controller's states and drive time, the reset, the new live state and user
  actions, the conditions in the status bar. It amends ADR 0023 (leaks as
  elements; time stops at wetting and at the drive's end), 0024 (new live
  state and user actions), 0018 (the new user actions), 0021 (water reveals
  a wrong seal) and 0013 (the catalog's `driveTime`).
- **ADR 0014** gets a row for the drive time with its sources.
- **Roadmap notes:** F09's entry gets its design and plan links. F11's entry
  notes that pressure damage exists in the core from F09 and needs F11's
  spike to show.

## Reference data

The motorized valve's drive time (90° turn), checked 2026-12-14. The makers'
own pages with this figure were not found; both values are from retailers'
copies of the makers' documents:

- Аквасторож Оригинал drive (model 0808.01): "not more than 8 s" per 90°,
  from the drive's instruction at
  https://master-water.ru/files/pdf/instrukcziya-privod-akvastorozh-original_removed.pdf.
- Neptun Bugatti Pro 12 V: "from 21 s" for closing or opening, from the
  product card at https://www.21vek.by/control_fittings/bugattipro121_neptun.html.

10 s lies within that range; it is a round value for the generic motorized
valve, kind *practice*.

## Scenario test

From the roadmap, one test case per case, each building its unit through the
editor, with screenshots at each step.

Common unit: a cold line of ball valve BV1, motorized valve MV1, meter and
a manifold section with a cap; a hot line of BV2, MV2 and a section with a
cap; the controller; a washing machine on the floor well right of the cold
line, piped from a cold outlet.

1. **Flax on a union joint leaks as soon as the inlet is open.** Set the
   BV1–MV1 joint to the union way and its nut seal to flax with paste.
   Assert it doesn't leak with BV1 closed. Click BV1's handle open: assert
   the joint leaks at the seep's rate worked out by hand for this pressure,
   its flow shows in red, and the status bar names the joint and "winding
   on a union nut". Run 60 s through the time controls: assert a puddle
   under the cold line holds the seep's flow times one minute. Place a
   sensor under the cold line: it is wet, the alarm starts, and after 10 s
   both motorized valves are shut, but the joint above MV1 keeps leaking and
   the litres keep rising.
2. **A burst hose under the washing machine wets its sensor, and both
   motorized valves close.** With a sensor beside the machine and none under
   the cabinet, open BV1, BV2 and the machine's outlet valve, and choose
   Fault ▸ Burst hose on the machine. Assert its flow shows in red and the
   sensor gets wet at the moment worked out from that flow and the sensor's
   distance; the alarm starts; 10 s later MV1 and MV2 are shut.
3. **The floor's litres stop rising.** Run 60 s more: the litres on the
   floor are unchanged.
4. **Reset brings the water back.** Click the controller: refused, the hint
   names the wet sensor. Choose Fault ▸ None, click the sensor (its puddle is
   gone, it is dry), click the controller: both motorized valves open, and
   the machine switched on runs at its flow.
5. **Without a sensor next to the machine, water keeps piling up.** With
   only a sensor under the cold line, burst the machine's hose and run five
   minutes: the litres on the floor equal the burst flow times the time, the
   puddle has stopped growing at 60 cm, short of the sensor, and the
   motorized valves stay open.

Screenshots also of a whole unit with leaks and puddles in the dark and the
light theme, the fault menu, the alarm, and the litres and conditions in
Russian and Kazakh.

## Left to the builder

The data structures of the floor, the puddles and the controller's states,
where exactly a joint's or a damaged part's water lands, how the time step
finds the wetting moment, the drops' and the puddle's look, the new SVG
elements, the exact texts of conditions and hints, the shape of the new
user actions, what a motorized valve placed during an alarm does, and the
tests beyond the scenario.
