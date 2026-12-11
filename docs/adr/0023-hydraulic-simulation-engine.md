# 0023. Hydraulic simulation engine

- **Status:** Accepted
- **Date:** 2026-12-11

## Context

From F08 the unit is live: the user opens valves and turns fixtures on, and
the app works out the pressure at every port and the flow through every part,
pipe and fixture as built
([F08 design](../superpowers/specs/2026-12-11-f08-live-simulation-design.md)).
Gauges read bar, running fixtures and open ports show litres per minute,
meters count litres as simulated time runs, and arrows show which way water
moves in the pipes. Mistakes must behave as in a real flat: a check valve or
a reducer fitted backwards blocks the line, a meter fitted backwards counts
down, a long thin pipe cuts the flow, a port left open pours, and two
fixtures running at once each get less than one alone. F09 (leaks), F11
(riser events, water hammer, clogging), F12 (pressure test), F13 (the
tutorial's "water on" step) and F14 (engineering values) all stand on this
solve.

The unit is two small trees, cold and hot, of about sixty ports, joined only
inside a mixer that is on. Each riser is a 4 bar source by day
([ADR 0014](0014-plumbing-reference-data.md)). Every part's catalog `loss`
is its ζ referred to a 15 mm bore; the manifold outlet's ζ and how the
reducer holds its setting were left to F08
([ADR 0013](0013-component-catalog.md)). Fixtures have a design flow and a
minimum pressure of 1.96 bar at their inlet, and pipes an inner diameter
(ADR 0014). The simulation lives in `hydrocore`, with no GUI and no clock
([ADR 0006](0006-core-and-app-layering.md)); the only dependency allowed is
Qt ([ADR 0004](0004-dependencies.md)); the nodal solver is ported test first
([ADR 0007](0007-porting-from-electricity.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADR 0013,
which stays as written.

## Decision

We solve the steady state of a network of quadratic losses, one-way valves
and reducers, repeated until it settles, after every change; and we move
time in steps that end at each event.

### Units

Pressures in bar, gauge (the open air is 0); flows in L/min; resistances in
bar per (L/min)², with Δp = R·Q·|Q|; volumes in L; time in simulated
seconds.

### The network

`Simulation::build()` makes a `Network` from the project and the live state
([ADR 0024](0024-live-state-beside-the-design.md)) for every solve:

- **Nodes.** Every port of every part and fixture starts as its own node.
  Ports that water passes between freely are merged into one: the two sides
  of every joint the app found a fitting for (fittings add no loss), a tee's
  side port with its `in`, a reducer's side (gauge) port with its `out`, so
  its gauge reads after the seat as on the reducers sold, and a running
  mixer's cold and hot inlets, so the stronger side can push water back into
  the weaker one.
- **The risers are sources only where something is on them.** The joint
  between a riser and the first part is not merged: the first part's port
  becomes a source at that riser's pressure (`RiserPressure` 4 bar each, set
  apart per line by `setRiserPressure` for F11). A line with no parts has no
  source, so the empty board, the first screen and an unbuilt line never
  pour, and the riser's own end never does.
- **Elements**, each from one node to another or to the open air:
  - every line part, `in` to `out`, with R from its ζ: a `Loss`; a check
    valve (`oneWay`) a `OneWay`; the reducer a `Reducer` with its set point.
    A closed valve is no element at all;
  - every manifold section: its run, `in` to `out`, with its ζ; and each
    outlet whose valve is open, `in` to `outlet-<n>`, with ζ `outletLoss`. A
    closed outlet is no element;
  - every pipe, outlet to inlet, with its pipe resistance;
  - every running fixture, its inlet to the open air, as an orifice;
  - every port of a part that no fitting joint and no pipe joins: a pour to
    the open air. That is a manifold outlet with no pipe, a free tee side
    port or reducer gauge port, a manifold's free end with no cap or air
    vent, the bottom of a line with no manifold, and both sides of a joint
    with no fitting (F06's broken red joint). It carries water only if water
    reaches it: behind a closed outlet valve its node is cut off.
- Gauges, arrestors, caps, plugs and air vents have one port, screwed on, so
  they pass no water; a gauge reads its node. A fixture inlet with no pipe
  has no element: a fixture takes water only through its pipes.
- **Height is ignored:** a metre of height is 0.1 bar, and the unit spans
  about a metre.

### The element laws and their numbers

- **Parts:** `lossResistance(ζ, d) = ζ·ρ/(2A²)`, with ρ 1000 kg/m³ and
  A = π(d/2000)² m², which in the units above is
  R = ζ·500 / (3.6·10¹⁴·A²). Every part's ζ is its catalog `loss` at
  `PartBore` 15 mm (ADR 0013): ζ 1 there is 4.45·10⁻⁵ bar per (L/min)².
- **The manifold outlet with its valve open has ζ 11**, Valtec VTc.580's
  Kv of 2.7 m³/h (ADR 0013). Stout's SMB-62xx gives a Kvs of 1.151, ζ 61. We
  use 11: 61 would make one open outlet, a branch with a ½″ ball valve, lose
  more than the pressure reducer (ζ 45) and fifteen times the check valve
  (ζ 4.0), so 11 is the more plausible of the two; and the rest of the
  catalog's ζ rest mostly on Valtec's data. The catalog stores it as the
  manifold sections' `outletLoss`.
- **Pipes:** Darcy–Weisbach with a fixed friction factor,
  `pipeResistance(L, d) = λ·(L/(d/1000))·lossResistance(1, d)` with
  `PipeFriction` λ 0.03 (smooth plastic at household flows) and the inner
  diameter, outer less two walls: PPR 20 14.4 mm, metal-plastic 16 12.0 mm,
  PEX 16 11.6 mm.
- **Fixtures are orifices** to the open air: R = `minPressure / flow²`, so
  each gives its design flow at 1.96 bar at its inlet, which is what the
  norm's minimum means, and its flow follows the square root of the pressure.
  At 3 bar a kitchen mixer (7.2 L/min) gives about 8.9 L/min, less what its
  pipe loses. A mixer's design flow is its total, cold and hot together.
- **Pours:** an open port is an orifice with discharge coefficient
  `PourDischarge` 0.6, ζ = 1/0.6², at its thread's bore (`threadBore`): ¼″
  8 mm, ½″ 15 mm, ¾″ 20 mm.
- **The check valve** passes water only along its arrow. Open, it shuts when
  its flow runs back; shut, it opens when the pressure before it is above
  the pressure after it. Fitted backwards, it blocks the line.
- **The reducer** has three states:
  - *holding*, while the pressure at its inlet is above its set point and
    water runs along it: the element's upstream end is a virtual source at
    the set point, so the pressure at its `out` is `setPoint − R·Q²`, its
    own ζ 45 as a droop (ADR 0013 measured that ζ as exactly this droop at
    nominal flow: 1.1 bar at 1.4 m³/h), and its inlet node gives up the flow
    it passes. At rest it reads its set point;
  - *open*, a plain loss both ways, while its inlet is below the set point;
    so reverse flow passes it while the pressure at its `out` is below the
    set point;
  - *shut*, when the pressure at its `out` would rise above the set point
    with water running back; it opens again when that pressure falls below
    the set point. It never raises a pressure. Fitted backwards, its `out`
    faces the riser's 4 bar, above the set point, so it shuts and blocks the
    line.
- **A strainer fitted backwards** works as normal: a `Loss` either way.

### The solve

`solveNetwork` is Newton on the node equations, with the nodal solver ported
from Electricity with real numbers (`solveNodes`: G·P = I, with `Gmin`
1·10⁻⁹ from every node to the reference) as its linear step, inside a search
over the check valves' and reducers' states:

- **Newton runs with every state held.** Each round linearises every
  conducting element around its last flow: Q ≈ g·(p_up − p_down) + Q_last/2
  with g = 1/(2R·max(|Q_last|, MinFlow)), `MinFlow` 1·10⁻³ L/min keeping a
  still element's conductance finite. A holding reducer's upstream end is its
  set point, and its inlet gives up the flow it passed in the round before.
  Rounds go on until no flow moves by more than `FlowTolerance`
  1·10⁻⁶ L/min. Every element starts open with no flow.
- **Only a converged answer switches a state.** It is read against the rules
  above, and the first check valve or reducer, in element order, whose state
  it contradicts switches; Newton goes on from the flows it reached, until no
  state is contradicted. Early rounds are far off (from no flow, the first
  rounds give flows of about 25,000 L/min and pressures of about
  −500,000 bar): when every round switched states, 6% of the states of
  user-built tutorial units never settled, and a reducer's gauge could read
  above its set point.
- **One switch at a time,** because one element's wrong state can make
  another's look wrong: with every valve open, a reducer whose inlet is a dead
  end behind a closed valve reads the other line's pressure through a running
  mixer and would hold, drawing water from nowhere, until the other line's
  reducer holds too.
- **A switch back to states already solved gives way** to the next
  contradicted element; with none left, the solve stops unsettled. Two
  lines whose reducers are joined after them need it at rest: on the way to
  the lower reducer shutting, the check valve before it shuts and asks to
  open again into states already solved
  (`tst_hydraulics::higherReducerShutsTheLower`).
- **A pressure switches a state only past `PressureTolerance` 1·10⁻⁶ bar, and
  a flow reads as backward only below −FlowTolerance.** At rest a reducer set
  to its riser's pressure has its inlet at its set point within rounding, and
  an element with no water through it gets a flow of rounding noise of either
  sign; read exactly, they switched back and forth and the solve never
  settled.
- **Each round solves only the nodes that conducting elements link to a
  known pressure:** a riser, the open air, or a holding reducer's set point.
  Every other node reads exactly 0 bar, and the elements among them carry no
  flow. `Gmin` alone cannot hold a cut-off stretch at 0: beside a ball
  valve's or a manifold's conductance (up to about 10⁸ at `MinFlow`) it is
  lost in rounding, the stretch came out NaN, and the NaN spread to live
  nodes.
- **It stops after `MaxSolveRounds` 100 Newton rounds in all,** keeping the
  last round. `Solution::settled` (and `Simulation::isSettled()`) says
  whether it settled, and the `Simulation` warns (`qWarning`) after every
  solve that didn't.
- **A stretch cut off from both risers reads 0 bar.** Trapped pressure in a
  closed-off stretch is left to F12, whose pressure test needs it.
- Readings: a port's pressure is its node's, never below 0; a gauge reads at
  its port. Flows are signed: a part's from `in` to `out`, a pipe's from
  outlet to inlet, a fixture's and a pour's out of it. A flow under
  `MinShownFlow` 0.05 L/min shows as none (no fixture reading, no pour, no
  arrows).

### When it solves

The `Simulation` builds and solves the whole network again after every
`Project::changed()` (one per edit, ADR 0024), every valve or fixture setting
that changes, a riser pressure that changes, and a cistern getting full. It
emits `solved()` after each.

### Time

- The core never reads the clock: `Simulation::step(seconds)` moves
  simulated time, and the app's timer calls it (ADR 0024).
- Flows are constant between events, so a step runs in moments, each ending
  where the first filling cistern gets full. Over a moment every meter adds
  its flow from `in` to `out` × the moment / 60 (along its arrow: fitted
  backwards it counts down, below 0 if need be), and every filling cistern
  adds its flow to its tank.
- **A cistern** refills `tank` litres (6 L, a common flush volume) after a
  flush, at whatever flow it gets; at full its float valve shuts it, the
  network is solved again, and the step goes on with the new flows. With no
  water, the fill waits.
- So the same simulated time gives the same litres at every speed and every
  tick length. A step that solves nothing emits `advanced()`.

### What this amends

ADR 0013: the catalog gains what the simulation reads. Parts: `valve`
(`"closed"` or `"open"`: a handle the user turns, and how it starts; a
manifold section's are on its outlets), `oneWay` (passes water only along
its arrow; needs `directional`), `counts` (counts litres along its arrow;
needs `directional`) and `outletLoss` (ζ from `in` to an outlet with its
valve open, positive; manifold sections, 11). Fixtures: `tank` (L, positive;
the toilet cistern's 6). The schema version stays 1.

## Rejected alternatives

- **Tracing a path from each riser to each tap** — it breaks on parallel
  taps, shared manifolds and backflow through a mixer.
- **EPANET's toolkit** — a C library, while ADR 0004 allows only Qt, and
  built for city networks; ours is two trees of about sixty nodes.
- **A full transient (water-hammer wave) simulation** — rejected in the
  product design; F11 estimates the spike from the flow instead.
- **An ideal reducer with no droop**, holding its set point exactly at any
  flow — a second fixture opening would not lower the first's flow behind
  it, which the product design asks for (several fixtures at once lower the
  flow).
- **Holding cut-off stretches at 0 by `Gmin` alone** — lost in rounding
  beside the conductances of open valves; the stretch came out NaN.
- **Stout's outlet ζ 61** — see the outlet's ζ above.
- **Settling the states on every Newton round** — early rounds are far off,
  and states switched on them cycled; see the solve above.
- **Switching every contradicted state at once** — one element's wrong state
  makes another's look wrong, and the switches came round in a cycle.

## Consequences

- Every mistake the design lists behaves as in a flat, with no value typed:
  backwards check valves and reducers block, backwards meters count down,
  long thin pipes cut the flow, open ports pour, and a second fixture lowers
  the first. Core tests (`tst_hydraulics`, `tst_simulation`) pin each with
  values worked out by hand from the laws above.
- What the app shows follows from the droop: the gauge after a reducer reads
  3.0 bar at rest, about 2.9 with a kitchen mixer running, 2.5 with the
  tutorial unit's three mixers, and falls to about 0.7 bar when a ½″ outlet
  pours with nothing on it (about 34 L/min). On the tutorial unit both
  gauges sit after the reducers and read 3 bar, so F13's "the gauges read 4
  and 3 bar" needs a gauge before the reducer.
- **How it settles, measured:** on 400 variants of the tutorial unit with
  optional parts left out (7,431 states, every fixture combination) every
  solve settles, in 29 Newton rounds at the median and 51 at most; on 1,500
  random builds with parts fitted backwards and random set points (60,000
  states) every solve settles too, within 47 rounds.
  `tst_simulation::everySolveKeepsTheLaws` checks every solve of 25 such
  variants against the element laws and the water at every node. Networks a
  user cannot build, such as reducers feeding one another in a loop, can still
  run out of rounds: about 4 in 1,000 random small networks.
- The whole network is built and solved again on every change; for two
  trees of about sixty nodes that is quick (a whole unit switches without
  visible lag, `tst_simulating::wholeUnitSwitchesWithoutLag`).
- Later features add to the same network: F09 leaks as more elements to the
  open air (pours already exist, F09 adds their puddle), F11 riser events
  through the riser pressures and a strainer's growing loss, F14 editable
  values. F12 must add trapped pressure, which this solve does not hold.
