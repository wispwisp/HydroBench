# 0025. Leaks, the leak controller and events

- **Status:** Accepted
- **Date:** 2026-12-14

## Context

From F09 mistakes leak the way they would in a flat
([F09 design](../superpowers/specs/2026-12-14-f09-leaks-and-leak-protection-design.md)):
a joint sealed wrong leaks once water reaches it, a fixture's hose can burst
or drip, a part pressed above its rating leaks, and every leak puts litres on
the floor under it. Leak protection then does its job: a floor sensor that
the water reaches gets wet, the leak controller raises its alarm and shuts
every motorized valve after the valves' drive time, and the user resets it by
drying the sensor and clicking the controller. The status bar names what is
going on. The product design's anti-goal is a simulation that says "all
fine" for a unit that would leak or flood the neighbours.

Forces from earlier decisions: F08's solve is a network of quadratic losses
built and solved after every change, with open ports pouring as orifices to
the open air (discharge coefficient 0.6), and time stepped in moments that
end at each event ([ADR 0023](0023-hydraulic-simulation-engine.md)). The
live state (valves, buttons, tanks, meters) is kept by object id in
`Simulation`, never undoable, never saved
([ADR 0024](0024-live-state-beside-the-design.md)). Joints carry their seals,
and a wrong sealing is never shown before water
([ADR 0021](0021-joints.md)). Every user action asks the action gate
([ADR 0018](0018-user-actions-and-the-gate.md)). The catalog's schema is
[ADR 0013](0013-component-catalog.md), and reference values carry a kind and
a source ([ADR 0014](0014-plumbing-reference-data.md)). The core never reads
the clock ([ADR 0006](0006-core-and-app-layering.md)), and the controller's
state machine is ported from Electricity's voltage relay, test first
([ADR 0007](0007-porting-from-electricity.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADRs
0013, 0014, 0018, 0021, 0023 and 0024, which stay as written.

## Decision

Every leak is one more element to the open air in F08's network. The floor,
the sensors and the controller live in `Simulation` beside the valves, by
object id, and time stops at each sensor's wetting and at the end of the
drive.

### Leaks are elements to the open air

`Simulation::build()` adds one element from a node to the open air for each
leak, so a leak takes water the way a pour does: the pressures fall with it,
the taps below it slow down, and a meter it draws through counts its litres.

- **Ports left open pour as in ADR 0023.** They gain drops and a puddle like
  every other leak.
- **A joint sealed wrong seeps.** A joint that fits, with any seal that F06's
  `sealingFault` finds wrong (a gasket on a thread, a winding on a union nut,
  PTFE tape alone on ¾″), gets **one seep however many of its seals are
  wrong**, from the node of its lower side (`b`). On a riser's joint that
  node is the riser's source, so a wrong seal there seeps with every valve
  closed; a joint below a closed valve stays dry. The automatic pipe-end
  fittings (ADR 0022) have no sealing choice and never leak.
- **Fixture faults are on the cold hose,** the port named `cold`, which every
  fixture has; a mixer's hot hose stays whole. *Burst hose* opens it to the
  air like an open ½″ port; *drip* is a seep at the hose's nut. Both leak
  whenever water reaches the cold inlet, whether the fixture is on or off: a
  closed outlet valve or a shut motorized valve stops them, turning the
  fixture off doesn't.
- **A part above its rating is damaged.** When the pressure at any of its
  ports is strictly above its type's `ratedPressure` (types without one,
  gauges among them, never are), it seeps from its first port for the rest
  of the session, even after the pressure falls, as damaged parts do. A solve
  that damages a part builds and solves again; damage only grows, so this
  ends within one round per part. Damage is kept by part id with the pressure
  it happened at (`damagePressure`): a newly dropped part is whole, and a
  damaged part removed and brought back by undo is still damaged. Fittings,
  pipes and fixtures keep no damage.
- **Damage is core-only until F11.** The risers are fixed at 4 bar and the
  lowest rating in the catalog is 10 bar, so nothing in the app reaches it:
  core tests do, through `setRiserPressure`, and F11's water hammer is what
  shows it in the app.

### The leak laws

- **`SeepResistance` 300 bar per (L/min)²** for every seep, a wrong seal, a
  drip or a damaged part alike: 0.1 L/min at 3 bar, growing with the square
  root of the pressure (owner approved: one rate for every mistake).
- **A burst hose is F08's pour** at the cold port's thread bore:
  `lossResistance(1 / PourDischarge², threadBore(thread))`, ζ = 1/0.6² at
  15 mm for ½″. It takes what the line can deliver there, tens of litres a
  minute: about 54 L/min on the scenario's washing machine, 3 m of PPR 20
  from an open outlet below a ball valve, a motorized valve and a meter.
- **`LeakingFlow` 1·10⁻⁶ L/min:** an element with less flow is no leak. It
  isn't listed, has no drops and grows no puddle. A leak's red flow label
  shows from `MinShownFlow` 0.05 L/min, as a pour's does.
- `Simulation::leaks()` lists pours first, in `pours()`' order, then joints in
  `joints()`' order, fixture faults in `fixtures()`' order and damaged parts
  in `partIds()`' order. A `Leak` has its kind, its key (`pour:<id>/<port>`,
  `joint:<joint key>`, `fault:<fixture id>`, `damage:<part id>`), its flow and
  its point.

### Where the water lands

Every leak falls straight down to the floor (`Board::FloorY`) under its
point; height and whatever lies in between are ignored. The point is a
pour's port, the midpoint of a joint's two ports (`from` and `to`), a fixture
fault's cold port, or a damaged part's picture's centre.

### Puddles and the floor

- **A puddle per leak and place:** `Puddle{source, x, litres}`, with the
  leak's key and the x where its water lands. Over a moment each leak adds
  its flow × the moment / 60 to its puddle at its x, or starts one. A leak
  that moves (a fixture with a burst hose dragged along the floor) starts a
  new puddle under its new place; the old one stays.
- **Width** = min(`PuddleSpread` 300 mm × √litres, `MaxPuddleWidth` 600 mm),
  centred on its x: about 30 cm across after the first litre, never wider
  than 60 cm, since the floor is only about 1.8 m wide (owner approved).
- **Stretches:** puddles that overlap or touch are one wet stretch, as wide
  as its puddles reach, with their litres added (`stretches()`,
  `Simulation::floor()`, left to right). Joining makes none of them spread
  further.
- **Water stays where it fell** and never dries by itself; only a mop takes
  it away. It stays through edits, undo and redo, and after the leak that
  made it stops.
- **A puddle reaches a span** [left, right] when its half width is at least
  the distance from its x to the span (0 inside it) and it holds at least
  `WettingLitres` 1·10⁻⁶ L. `litresToReach` gives the litres that takes,
  (2·distance / 300)², and infinity where the cap keeps it short. A step cut
  at the reaching moment may fall a rounding short, so `reaches()` allows a
  relative 1·10⁻⁹.

### Sensors

A floor sensor **is wet while any puddle reaches its picture's width**. It
doesn't latch, as a real one doesn't: once the water around it is mopped up
it is dry, and if a leak still feeds the place it gets wet again when the
water comes back. What latches is the controller's alarm. Without a
controller, sensors still show wet and nothing closes.

### The controller

- **States** (`LeakController`, ported from Electricity's voltage relay):
  *watching*; *closing*, from the moment any sensor is wet, with the drive
  time left; *shut*, when the drive time has run out and every motorized
  valve of the project shuts. The alarm latches: while closing or shut, dry
  sensors change nothing and a running drive is not restarted. A drive with
  1·10⁻⁹ s or less left has ended.
- **It watches every sensor and shuts every motorized valve of the project;**
  there is no wiring to draw. A part is motorized when its type has a
  `driveTime`, and the alarm's drive time is the largest `driveTime` of the
  catalog's part types: 10 s. Without a motorized valve the alarm still goes
  off and nothing closes.
- **The drive time runs in simulated time.** With time paused it waits; at
  ×60 it is 10 simulated seconds. Water keeps flowing until it ends.
- **The hold.** While the alarm stands, closing or shut, `setOpen` refuses
  every motorized valve. A click on a motorized valve's knob asks the gate
  nothing and shows "LC1 holds MV1 shut: dry the wet sensors, then click
  LC1."
- **The reset** is a click on the controller in alarm. With a sensor still
  wet nothing changes, and the hint names it ("LS1 is still wet: click it to
  mop up."). With every sensor dry, a shut controller opens every motorized
  valve **at once** and goes back to watching: the drive time matters when
  closing, where every second is litres on the floor, and on reopening a wait
  would only slow the reset. During the drive the reset cancels the closing
  and leaves the valves as they are.
- **By id.** The alarm is kept by the controller's id in `Simulation`, made
  when first needed. A controller deleted during the alarm holds nothing; its
  deletion undone, the alarm and the hold are back. A controller placed while
  a sensor is wet raises its alarm at once.
- **A leak above a motorized valve keeps going** after the valves shut: the
  joint between the ball valve and the motorized valve, or a riser's joint.
  That follows from the network, and it is the lesson: the valve protects
  only what is below it.

### Time

`Simulation::step()` already ends a moment where a cistern gets full
(ADR 0023). A moment now also ends where the first dry sensor gets wet, that
is where a leak's puddle, growing by the leak's flow, holds the litres to
reach the sensor, and where the controller's drive ends. So the sensor gets
wet and the valves shut at the same simulated moments at every speed and
every tick length. At the drive's end the valves shut and the network is
solved again, which emits `solved()`; as after a cistern gets full, the rest
of that step emits nothing more. A step that solves nothing emits
`advanced()`, and so does a mop.

### Live state and user actions

As F08's valves and buttons (ADR 0024):

- `Simulation` keeps each fixture's fault, each part's damage and each
  controller's alarm by object id, and the puddles by their leak and place.
  A missing entry is the starting state: no fault, whole, watching, a dry
  floor. Entries are kept after their object is removed, never go on the
  undo stack and are never saved.
- An edit that changes a leak (a sealing, a part removed, a pipe, a fixture
  moved) is undone as before, and the leaks follow the restored design; the
  water already on the floor stays.
- `UserAction::Kind` gains, each asked of the gate before it acts, a refused
  one changing nothing and showing the gate's text:
  - **`SetFault`** (`id` the fixture, and the new field `fault`), from the
    fixture's right-click menu: Fault ▸ None · Burst hose · Drip, one
    checked (`faultMenu`, `noFaultAction`, `burstHoseAction`,
    `dripAction`). Choosing the fault the fixture already has would change
    nothing, so it stops before the gate and says nothing, as such an edit
    does (ADR 0018). A part's menu stays Flip and Delete only.
  - **`Mop`** (`id` the sensor clicked, empty for a click on the water;
    `spot.x` the click's x, or the sensor picture's centre for a sensor): a
    click on a wet sensor mops up every stretch its picture touches, a click
    on a puddle mops up its stretch. The mopped litres are
    gone, and every sensor in that stretch is dry.
  - **`ResetController`** (`id` the controller): the reset above.
- The controller shutting the valves is not the user acting and asks
  nothing.
- These clicks behave as on F08's handles: a press and release without moving
  past the drag distance. The click also selects what it was on, a sensor or
  the controller; a drag that starts on a sensor moves it; a click on a dry
  sensor or a calm controller only selects it; with the pipe tool on none of
  them act. The pointer is a pointing hand over a wet sensor, a puddle and a
  controller in alarm.

### On the board

- **Each leak** has three drops falling from its point toward the floor in
  `Theme::coldWaterColor()` and, from `MinShownFlow`, its flow in the no-fit
  red `#E04040`, 4 mm right of and below its point, stacked as F08's pour
  labels are, pours first so that they keep their keys and places. Drops and
  leak labels draw above the parts (between placed and lifted), and hide
  while a part is being moved.
- **Each stretch** is a 4 mm strip of water on the floor line (alpha 160;
  above the board, below joints and parts) with its litres centred under it,
  one decimal, in the readings' size and the UI language's number format,
  moved down below any fixture reading or earlier litres label it would
  cover.
- **A wet sensor** shows a film of water over its picture's lower half (alpha
  140); **the controller's** `light` element turns red with a halo during the
  alarm.
- Board items carry their keys for tests: the leak labels the leak's key,
  `drops:<leak key>`, and `puddle:<n>` with `litres:<n>`, n from 1 left to
  right.

### The status bar's conditions

Ported from Electricity: when no hint is showing, the status bar shows the
pipe tool's instruction while that tool is on, else **the newest condition
still going**, else "Ready". `Simulation::conditions()` lists what is going,
oldest first:

- a leak, named with its reason: "Joint BV1 – MV1 leaks: winding on a union
  nut", "Washing machine: burst hose", "Washing machine drips", "CV1 leaks:
  damaged at 12.0 bar, rated 10.0 bar";
- a wet sensor: "LS1 is wet";
- the alarm: "LC1: leak alarm";
- the valves shut: "LC1 has shut MV1, MV2", or the alarm's text when no
  motorized valve is placed.

A condition that ends leaves the list, so the status bar never names a leak
that has stopped. **Pours are not conditions:** a line's bottom pours as
soon as one part is on it, so naming pours would push "Ready" and the
editor's hints aside through the whole build, and their red flow already
shows them on the board. Moments, the valves reopened by a reset ("LC1
opened MV1, MV2"), show as a hint for 6 s; with no motorized valve placed
nothing was opened and nothing is said. There is no log of past events (a
results dock is F15). This refines the product design's "the latest event,
no history". Every text is in Russian, Kazakh and English and follows a
language switch at once.

*Amended by [ADR 0034](0034-reading-the-results.md): from F15 the Results panel keeps a log of past events.*

### Water reveals a wrong seal

Before water reaches it, a wrong seal stays hidden, as ADR 0021 decided.
Once it leaks, its red flow and drops show at the joint, and its condition
names the joint and why its seal is wrong.

### Reference data

Checked on 2026-12-14; kinds as in ADR 0014.

| Item | Value | Unit | Kind | Source |
|---|---|---|---|---|
| Motorized valve drive time (90° turn) | 10 | s | practice | A round value for the generic motorized valve, within the makers' range: the Аквасторож Оригинал drive, model 0808.01, "not more than 8 s" per 90°, from the drive's instruction at https://master-water.ru/files/pdf/instrukcziya-privod-akvastorozh-original_removed.pdf; and the Neptun Bugatti Pro 12 V, "from 21 s" to close or open, from the product card at https://www.21vek.by/control_fittings/bugattipro121_neptun.html. Both are retailers' copies of the makers' documents; the makers' own pages with these figures were not found. |

### What this amends

- ADR 0013: part types gain `driveTime` (s, positive, only on a type with a
  `valve`): how long the drive takes to shut the valve after the alarm. A
  part is motorized when its type has one; `motorized-valve` has 10. The
  schema version stays 1.
- ADR 0014: the drive time is a reference value. Its row and sources are in
  "Reference data" above, since ADR 0014 is not rewritten.
- ADR 0018: `UserAction` gains `SetFault`, `Mop` and `ResetController` and
  the field `fault`; `Mop` uses `id` and `spot.x`.
- ADR 0021: water reveals a wrong seal: its leak shows on the board, and its
  condition names the joint and the reason.
- ADR 0023: the network gains leak elements to the open air (seeps, burst
  hoses, damaged parts) beside the pours; a solve that damages a part solves
  again; a step's moments also end at a sensor's wetting and at the drive's
  end.
- ADR 0024: the live state gains faults, damage, puddles and the controllers'
  alarms, by object id, under the same rules; the new user actions are not
  edits; the controller shuts the motorized valves without asking the gate.

## Rejected alternatives

- **Leaks worked out after the solve, from its pressures** — a burst hose
  would lower no pressure and count on no meter, so a flooding unit would
  read normal.
- **Protection as an object beside the simulation** — the controller shuts
  valves, which are the simulation's, and leaks fill the floor, which would
  be protection's, so the two would call each other every step. Electricity
  kept protection inside its simulation too.
- **A fixed wet patch under each leak** — predictable, but the puddle never
  grows, so neither a sensor's place nor the reaction time would show.
- **One shared floor**, any sensor going off once enough water is down —
  loses "put a sensor next to the machine".
- **A drip down the drain**, as a dripping tap — the meter would count it,
  the floor would stay dry and the protection would never see it. The slow
  leak at a hose's nut is the one that floods the neighbours by morning.
- **Opening a motorized valve by hand during the alarm,** like the real
  valves' manual override — water would run again while the alarm stands;
  the owner chose one clear way back.
- **A latching sensor** — a real sensor is dry once the water around it is
  gone. The latch belongs to the controller's alarm, which only the reset
  clears.
- **Pours as conditions** — every line being built pours from its bottom, so
  the status bar would name pours instead of "Ready" and the editor's hints
  through the whole build; `tst_gate::lettingThroughWorks` and
  `tst_placing::successfulEditClearsTheHint` pin "Ready" after a lone meter
  that pours.

## Consequences

- A unit that would leak never shows dry: every wrong seal with pressure
  behind it, every faulty hose with water at it and every damaged part
  leaks, lowers the pressures, drives the meters and puts water on the
  floor. Core tests (`tst_leakcontroller`, `tst_floor`, `tst_protection`) pin
  each with values worked out by hand; the scenario in `tst_protecting`
  (`scenarioFlaxOnAUnion`, `scenarioBurstHoseToReset`,
  `scenarioWithoutASensorWaterPilesUp`) drives them through the app.
- The results don't depend on the speed or the tick: the sensor gets wet and
  the valves shut at their exact moments
  (`tst_protection::alarmMomentIsTheSameAtEverySpeed`).
- After the valves shut partway through a step, the rest of that step emits
  no signal, so the board and the status bar catch up on the next step. A GUI
  test that runs time asserts on them after a step with no event in it.
- F13's tutorial can wait for "burst the washing machine's hose", "dry LS1"
  and "reset LC1" by filtering `SetFault`, `Mop` and `ResetController`, or by
  reading `isWet` and `alarmState`.
- F11 shows damage: its night pressure and water hammer push parts above
  their rating, and they leak as decided here. F12's pressure test sees the
  same leaks as a falling needle.
- F10 resets faults, damage, the floor and the alarm with the rest of the
  live state on New and Open.
- A motorized valve placed while the valves are shut starts open, as every
  motorized valve does, and the hold keeps it open until the reset; the alarm
  shuts valves only at the end of its drive.
- Kept entries of removed objects (faults, damage, alarms) stay for the
  session; they are a few bytes each.
