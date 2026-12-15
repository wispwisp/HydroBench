# 0027. Riser events, water hammer and clogging

- **Status:** Accepted
- **Date:** 2026-12-15

## Context

Until F11 the risers sit at a steady 4 bar, nothing ever closes fast, and
the water is always clean, so the reducer, the check valve, the arrestor and
the strainer do nothing the user can see. The
[F11 design](../superpowers/specs/2026-12-15-f11-riser-events-water-hammer-clogging-design.md)
brings in the events they exist for: the risers' pressure rises at night and
drops by day, a fixture that shuts off fast knocks in the pipes, and dirt
from the riser clogs the first mesh it reaches. The user takes a part out,
sets off the event and sees what goes wrong.

Forces from earlier decisions: the solve is a network of quadratic losses
with the risers as sources, the check valve and the reducer as state
elements, and time stepped in moments that end at each event
([ADR 0023](0023-hydraulic-simulation-engine.md)). The live state is kept by
object id in `Simulation`, never undoable, never saved, and the time
controls sit on a toolbar of their own in the main row
([ADR 0024](0024-live-state-beside-the-design.md)). A part pressed strictly
above its rating is damaged and seeps, but until F11 nothing in the app gets
there, and the status bar shows the newest condition still going
([ADR 0025](0025-leaks-leak-controller-and-events.md)). Every user action
asks the gate ([ADR 0018](0018-user-actions-and-the-gate.md)). The catalog's
schema is [ADR 0013](0013-component-catalog.md), and reference values carry a
kind and a source ([ADR 0014](0014-plumbing-reference-data.md)). The core has
no GUI and never reads the clock ([ADR 0006](0006-core-and-app-layering.md)),
and the riser toolbar is ported from Electricity's surge button, test first
([ADR 0007](0007-porting-from-electricity.md)).

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADRs
0013, 0014, 0018, 0023, 0024 and 0025, which stay as written.

## Decision

Everything that decides lives in `Simulation` (`hydrocore`), beside F08's
valves and F09's faults. The riser events change the pressures the network's
sources use; the knock is worked out inside `setOn` when a fast closer shuts
and damages parts through F09's damage; each mesh's dirt is kept by part id
and changes its part's loss in steps, each step a moment. The app shows them
on a Risers toolbar, as a hint and a gauge jump, and in the strainer's menu.

### The riser events (owner: on until clicked off)

- **Night pressure** puts both risers at `NightRiserPressure` 7.5 bar;
  **Pressure drop** puts the cold riser at `DroppedRiserPressure` 1.5 bar
  (ADR 0014; below every fixture minimum, as intended).
- **Each stays on until it is clicked off** (owner's choice, 2026-12-15): no
  timer, so the event lasts as long as the user studies it, at any speed.
  Both can be on: the drop is the cold riser's own and wins there, so the
  cold riser reads 1.5 bar and the hot 7.5. Turning one off keeps the other's
  value: with the night on, ending the drop puts the cold riser at 7.5 bar.
- `Simulation::setNightPressure(on)` and `setPressureDrop(on)` return false
  when nothing changes, else solve. `riserPressure(line)` is what the
  network's sources use: the drop on the cold riser, else the night, else the
  day value, which `setRiserPressure` still sets.
- **No rule of their own beyond that.** Everything else follows from the
  network as built: a reducer holds its set point at night; without one the
  fixtures get the full 7.5 bar and a 0–6 gauge stops at its scale
  (ADR 0024); with the cold riser dropped, no cold check valve and a mixer
  running, hot water runs through the mixer, back up the cold line through
  the open cold reducer (ADR 0023) and the cold meter, which counts down,
  into the cold riser; with the check valve back it shuts and none does.
- **Night pressure alone damages nothing:** every part that keeps damage is
  rated at 10 bar or more. Damage at night comes from a knock on top of it.
- `riserFlow(line)`: L/min from the riser into the unit at its source node;
  below 0 when water goes back into it; 0 without a part on the riser.

### The water hammer

- **Fast closers** are the fixture types with `fastClosing` in the catalog:
  the washing machine and the dishwasher (an inlet solenoid valve) and the
  kitchen, washbasin and bath mixers (a lever). The cistern's float valve,
  the motorized valve, ball valves and manifold valves close slowly and never
  knock, and deleting a running fixture is an edit, not a valve closing.
- **When:** `setOn(id, false)` on a running fast closer reads the flow of
  each pipe on the fixture, shuts it and settles the network, then works out
  the knock (`lastKnock()`) from the flows after, damages what it breaks,
  settles again, and only then announces. `solve()` is split into
  `settle()` (build and solve until no part goes above its rating undamaged)
  and `announce()` (warn if the solve didn't settle, `watch()`, emit
  `solved()`), so the shut, its knock's damage and the second settle emit
  `solved()` once.
- **The spike** is Joukowsky's estimate for a valve that shuts at once:
  `knockSpike(flowDrop, innerMm)` = ρ·a·Δv = 1000 · `WaveSpeed` · v / 100000
  bar, with v = (flowDrop / 60000) / (π · (innerMm / 2000)²) m/s: 4.8 bar per
  m/s at the 480 m/s wave speed. The bore is the pipe system's
  `outerDiameter − 2 · wall`: PPR 20 14.4 mm, metal-plastic 16 12.0 mm,
  PEX 16 11.6 mm, so a thinner bore knocks harder at the same flow.
- **The flow drop** is each pipe's flow before the shut less its flow after,
  whichever way it ran: with a sound hose that is the whole flow; with a
  burst hose or a drip (F09) the hose goes on leaking, so only the fixture's
  share stops and the knock is small.
- **Each line knocks on its own:** each pipe knocks the line of its outlet
  (`Project::pipeLine`), and a line takes the largest spike of its pipes. A
  mixer knocks both lines; a mixer piped wrong knocks whichever line each
  pipe comes from. A drop below `MinShownFlow` knocks nothing.
- **The reach** (`knockReach(line)`): every manifold section of the line and
  its end, the cap or air vent, felt at their `in`; then up the line from the
  bottom, each part at the port facing down (`out`, or `in` when flipped)
  with whatever is screwed onto its side port (at its `in`), **up to and
  including the first check valve or reducer** (a part type that is `oneWay`
  or has a `setPoint`), which shuts against the knock. With neither on the
  line the reach goes up to the first part on the riser. Parts above feel
  nothing.
- **The arrestor:** when a part in reach `softensKnock` (the arrestor), the
  line's spike is cut to `ArrestorShare`, a quarter; one arrestor or several,
  the same quarter. `LineKnock::arrestor` is the first one from the manifold
  up.
- **What each part feels** is its pressure at that port after the shut plus
  the line's spike, as the measurements report static pressure plus the rise.
  A line's `peak` is the highest any part in reach felt.
- **Damage as ADR 0025:** a part whose type's `ratedPressure` is strictly
  below what it felt, and that isn't damaged yet, is damaged at that pressure
  (`damagePressure`) and seeps for the rest of the session; its existing
  condition names it ("M1 leaks: damaged at 12.4 bar, rated 10.0 bar").
  Gauges, fittings, pipes and fixtures keep no damage.
- `lastKnock()` is a `Knock`: the fixture that shut last and the lines that
  knocked, cold before hot, each a `LineKnock` with its line, spike (after the
  arrestor), arrestor, the pressure each part in reach felt, by id, and the
  peak. `reset()` forgets it.
- **What the user sees** (`EditorScene`, after its own fixture click):
  - a hint for 6 s, as F09's moments: "Washing machine shut off: water
    hammer, cold line up to 12.4 bar"; ", WA1 softened it" after a line an
    arrestor softened; a mixer's two lines joined by "; " (not translated).
    With no line knocking nothing is said.
  - **every gauge in reach jumps** to what it felt, stopping at its scale,
    for `kGaugeJump` 1000 ms of real time (`gaugeJumpTimer`, a single-shot
    child of the scene), then reads normally again. It is a view effect in
    real time, not simulated time, so it shows with time paused as well: the
    knock is instant.

### Strainer clogging (sped up)

- **The mesh** is catalog data: a part type's `mesh` is `cleanable` (the
  Y-strainer) or `sealed` (the meter, inside its body); others have none.
- **The first mesh from the riser catches the line's dirt**
  (`catcher(line)`): only that part clogs. A strainer above the meter takes
  all of it and the meter stays clean; with no strainer, or the strainer
  below the meter, the meter clogs. A strainer fitted backwards still
  catches, as it works as normal (ADR 0023).
- **It fills with the water coming down the line through it:** `caught(id)`,
  in litres, grows by its flow from the riser's side over each moment. Water
  running back up toward the riser brings no dirt.
- **The mesh law:** open share = 1 − `MeshStepShare` · steps, steps =
  min(9, ⌊(litres + 1e-9) / `MeshStepLitres`⌋), so 10% less every 300 L down
  to `MinOpenShare` 10% after 2,700 L, where it stays (`openShare(id)`). The
  part's element resistance is `lossResistance(ζ / (share · share),
  PartBore)`: little change at first, steep near the end, 100 times the clean
  loss at 10% open, which still lets water through. The 1e-9 lets a step cut
  at its exact moment count, as the cistern's does.
- **The steps are moments:** `step()` also ends a moment where a line's
  catcher reaches its next step, then solves. Flows stay constant between
  events, and the same simulated time gives the same result at every speed
  and tick.
- **Why 300 L steps** (owner approved on 2026-12-15, replacing the first
  approved 5% per 150 L): F09's five-minute burst-hose scenario
  (`tst_protecting::scenarioWithoutASensorWaterPilesUp`) passes about 275 L
  through its meter and pins the floor's litres to the burst flow times the
  time. With the first step at 300 L it stays on the clean mesh. The pace is
  sped up on purpose: at ×60 a washing machine closes a mesh to its floor in
  about 4 real minutes, where a real strainer takes months.
- **A reducer hides it at first:** while the drop above the reducer stays
  within its headroom, the flow below doesn't change and only a gauge before
  the reducer shows the pressure falling. In the scenario unit the washing
  machine's flow fades at 20% open, after 2,400 L.
- **Clogged** from `CloggedShare` 50% open (1,500 L; four times the clean
  loss): "F1 is clogged", or for a meter "WM1 is clogged: no strainer above
  it catches the dirt".
- **Clean strainer:** `cleanStrainer(id)` makes the mesh of a placed part
  with a `cleanable` mesh holding dirt as new and solves; anything else
  returns false. The strainer's right-click menu gains "Clean strainer"
  (`cleanStrainerAction`) after Flip and Delete, behind a separator, enabled
  once the strainer has caught something. It asks the gate, shows no hint and
  works at any time, under pressure too.
- **A clogged meter can't be cleaned:** its menu stays Flip and Delete. The
  user replaces it: a newly placed meter is clean and starts at 0 L, and
  undoing the deletion brings the old one back still clogged.

### Live state, user actions and conditions

As F08's valves and F09's faults (ADR 0024, 0025):

- `Simulation` keeps night pressure and the pressure drop, each mesh's dirt
  by part id, and the last knock. Dirt is kept after its part is removed;
  none of it goes on the undo stack or into a file. New and Open
  (`reset()`) turn both events off, clean every mesh and forget the knock.
  Damage from a knock is F09's damage and follows its rules.
- `UserAction::Kind` gains, each asked of the gate before it acts, a refused
  one changing nothing and showing the gate's text:
  - **`NightPressure`** and **`PressureDrop`** (`on`: to turn it on);
  - **`CleanStrainer`** (`id`: the strainer).

  The knock follows the `SwitchFixture` click that turns the fixture off,
  which already asks.
- `Condition::Kind` gains:
  - `NightPressure`, `PressureDrop` (empty key): "Night pressure: the risers
    are at 7.5 bar", "Pressure drop: the cold riser is at 1.5 bar", while on,
    so a pressed button always has its words in the status bar;
  - `Backflow` (the riser's id): "Water flows back into the cold riser" (or
    the hot one), while at least `MinShownFlow` runs into that riser
    (`riserFlow` ≤ −`MinShownFlow`);
  - `Clogged` (the part's id): from 50% open until cleaned.
- **Their order** when several start together: F09's first (leaks, wet
  sensors, the alarm, the valves shut), then night pressure, the pressure
  drop, backflow cold then hot, and clogged parts in `partIds()` order. The
  status bar shows the newest still going, so an effect that starts with its
  cause shows over it: clicking Pressure drop with the mixer running and no
  cold check valve names the backflow, and the drop's text comes back when
  the backflow ends.
- The water hammer is a moment, the 6 s hint above, not a condition.

### The Risers toolbar

- `riserToolBar`, not movable, in the same row after `simulationToolBar`:
  the readout `risersLabel` "Risers:", `coldRiserLabel` "cold 4.0 bar" in the
  cold water colour and `hotRiserLabel` "hot 4.0 bar" in the hot, each riser's
  `riserPressure` in one decimal and the UI language's number format; then
  the checkable `nightPressureAction` "Night pressure" (a moon,
  `night-pressure.svg`) and `pressureDropAction` "Pressure drop" (a falling
  arrow, `pressure-drop.svg`), text beside the icon, with tooltips that give
  their values.
- A click asks the gate; the buttons and the readout are then set from the
  simulation, so a refused one stays unpressed. They follow every solve and a
  language switch.
- **Ported from Electricity's surge button and supply readout,** test first
  (ADR 0007). The surge's timer is not ported: the owner chose on until
  clicked off.
- **Its own toolbar,** not the Simulation toolbar as in Electricity:
  `tst_simulating::toolbarHasTheTimeControls` pins that toolbar at its five
  time controls, and the risers' things belong together. The row (main,
  Simulation, Risers) fits the default 1280 px window in all three languages
  (`tst_waterevents::toolbarRowFitsEveryLanguage`), so the default view keeps
  its 0.52 px per mm (`tst_canvas`).

### Reference data

Checked on 2026-12-15; kinds as in ADR 0014.

| Item | Value | Unit | Kind | Source |
|---|---|---|---|---|
| Night riser pressure | 7.5 | bar | practice | ADR 0014 |
| Cold riser in a pressure drop | 1.5 | bar | practice | ADR 0014 (below every fixture minimum, as intended) |
| Pressure wave speed in the unit's plastic pipes | 480 | m/s | measured | NAHB Research Center, *Surge Pressure in Plumbing Pipe Materials*, report 3285_20081013, March 2009, for the Plastics Pipe Institute, Table 1 (cold water, 60 psi static, a solenoid valve closing in about 25 ms, 20 ft of ½″ pipe), https://conduitcalc.plasticpipe.org/pdf/nahbrc-surge-pressure-03-09.pdf. For ½″ SDR 9 PEX (bore about 12.3 mm) the measured peaks less the 60 psi static give 398–561 m/s over 2–6 gpm, median about 480. The same table gives about 1,180 m/s for ½″ type L copper, close to the textbook value, which supports reading the plastics' rises as wave speeds. PPR and metal-plastic weren't tested; the one value stands for all three systems. |
| What an arrestor leaves of a spike | 0.25 | share | practice | ASSE 1010's test as described by Sioux Chief's technical bulletin on arrester endurance (2017): on a 60 psig line hit by a 400 psig spike, the arrestor must keep the line below 150 psig, so a rise of 340 psi is held to under 90, about a quarter, https://siouxchief.com/docs/default-source/technical-documents/other/supply/tech-bulletin-arrester-endurance-test. |
| Litres per 10% step of a mesh's open share | 300 | L | practice | Sped up on purpose (owner approved): the 10% floor comes after 2,700 L, where a real strainer takes months of a flat's water. |

### Changes to existing tests, approved by the owner

- 2026-12-15: F08's `tst_simulation::backflowThroughAnOpenMixer` shuts the
  mixer while hot water crosses through it into the dropped cold riser. The
  mixer is a fast closer now, so the shut knocks: the test expects the
  knock's damage, with the felt pressures worked out by hand. It breaks both
  manifold sections and the hot meter, which then seep; the mixer and its
  pipes still stop. Its check-valve part runs on a fresh `Simulation`, with
  its expected values unchanged.
- With no expected value changed: `tst_protection`'s `named()` helper names
  the four new condition kinds, since a `switch` on an enum must cover every
  value.

### What this amends

- ADR 0013: fixture types gain `fastClosing` (the washing machine, the
  dishwasher and the three mixers); part types gain `softensKnock` (only on a
  side-mounted type; the arrestor) and `mesh`, `cleanable` or `sealed` (the
  Y-strainer and the meter). The dishwasher's description gains the washing
  machine's sentence about its valve shutting off sharply. The schema version
  stays 1.
- ADR 0014: the wave speed, the arrestor's share and the mesh step are
  reference values; their rows and sources are in "Reference data" above.
- ADR 0018: `UserAction` gains `NightPressure` and `PressureDrop`, which use
  `on`, and `CleanStrainer`, which uses `id`.
- ADR 0023: the risers' sources take `riserPressure`, the events included; a
  fast closer's shut knocks its lines and can damage parts; `solve()` is
  `settle()` then `announce()`; a mesh's loss is its ζ over its open share
  squared; a step's moments also end at each mesh step.
- ADR 0024: the live state gains the riser events, each mesh's dirt by part
  id and the last knock, under the same rules; the riser controls are on a
  toolbar of their own after `simulationToolBar`, not on it.
- ADR 0025: damage shows in the app, from a knock; a strainer's menu gains
  Clean strainer (a meter's stays Flip and Delete); the new conditions come
  after F09's in `conditions()`.

## Rejected alternatives

- **Timed events,** as the roadmap first said ("for a while") and as
  Electricity's surge — their length would be in simulated time: a minute is
  over in a second at ×60, and a long one makes a user at ×1 wait.
- **A fixed spike per appliance** ("washing machine +8 bar") — simpler, but
  the roadmap asks for an estimate from the flow, and the reducer and the
  pipe would make no difference.
- **The knock reaching the whole line, through the reducer** — a washing
  machine would break the check valve above the reducer, which doesn't
  happen: the reducer and the check valve shut against a knock from below.
- **A wave simulation** — rejected in the product design (ADR 0023); the
  estimate shows what each protective part changes.
- **Solving before and after the knock with `solve()`** — the app would get a
  `solved()` with the parts the knock breaks still whole, and a second with
  them seeping.
- **The gauge jump in simulated time** — at ×60 a second is gone within a
  tick, and with time paused it would never end.
- **Clogging at the real pace,** months of water — true, but nobody would see
  it.
- **A loss that grows with every litre** — the flows would change inside
  every step, and the results would depend on the timer's tick.
- **5% per 150 L,** the first approved pace — F09's five-minute burst-hose
  scenario would pass its first step and change its pinned litres.
- **The riser controls on the Simulation toolbar,** as in Electricity — it
  changes `tst_simulating::toolbarHasTheTimeControls`'s expected value.

## Consequences

- Each protective part has a job the user can see: the reducer keeps its
  gauge at 3 bar at night, the check valve stops the backflow, the arrestor
  cuts the knock to a quarter, the strainer keeps the meter clean. Core tests
  (`tst_events`) pin each law with values worked out by hand; the scenario in
  `tst_waterevents` (`scenarioNightPressureWithTheReducer`,
  `scenarioPressureDropAndTheCheckValve`,
  `scenarioNightPressureWithoutTheReducer`,
  `scenarioWaterHammerAndTheArrestor`, `scenarioStrainerClogsAndIsCleaned`,
  `scenarioInRussianAndKazakh`) drives them through the app.
- Behind a reducer it is the arrestor that keeps the 10-bar parts whole on
  the thinner pipes: a washing machine on metal-plastic 16 knocks about
  12.4 bar without one and 5.4 bar with one.
- The results don't depend on the speed or the tick: the mesh steps land at
  their exact moments (`tst_events::cloggingIsTheSameAtEverySpeed`). As after
  ADR 0025's drive, the rest of a step past a mesh step emits no signal, so a
  meter's litres on the board catch up on the next step.
- Every test that switches a fast closer off may now knock, hint and move a
  gauge for a second; random fixtures in
  `tst_simulation::everySolveKeepsTheLaws` knock and meshes clog, and every
  solve still keeps ADR 0023's laws.
- F12's pressure test and F13's tutorial build on these events: the tutorial
  can wait for `NightPressure`, `PressureDrop` and `CleanStrainer`, or read
  `isNightPressure`, `lastKnock` and `openShare`.
- Kept dirt of removed parts stays for the session; a few bytes each.
- The new Kazakh texts follow the existing vocabulary and are reviewed by a
  native speaker after F20.
