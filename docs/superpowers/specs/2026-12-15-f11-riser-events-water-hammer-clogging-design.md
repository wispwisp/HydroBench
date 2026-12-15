# F11: riser pressure events, water hammer, strainer clogging (design)

Date: 2026-12-15 · Roadmap: [F11](../../roadmap.md#f11-riser-pressure-events-water-hammer-strainer-clogging).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Simulation":
riser pressure, weak flow, direction, water hammer.
Builds on: [F08](2026-12-11-f08-live-simulation-design.md) (the solve, live
state, time, the Simulation toolbar) and
[F09](2026-12-14-f09-leaks-and-leak-protection-design.md) (leaks, damage
above a rating, conditions in the status bar).

## Intent

Until now the risers sit at a steady 4 bar, nothing ever closes fast, and
water is always clean. So the reducer, the check valve, the arrestor and the
strainer do nothing the user can see, and a beginner has no reason to fit
them. F11 brings in the events they exist for:
- the risers' pressure rises at night and drops by day;
- a washing machine or a lever mixer that shuts off fast knocks in the pipes;
- dirt from the riser clogs the mesh it reaches first.

Why (the roadmap's goal): each protective part earns its place. The user
takes it out, sets off the event and sees what goes wrong: the gauge
stuck at the end of its scale, the neighbours' cold water turning warm
while the meter counts down, a 10-bar part leaking after a knock, and the
flow fading as the meter clogs. The tutorial (F13) and the pressure test
(F12) build on these events.

## Goals

### What the user sees

The toolbar row, with both events on:

```
 [Pipe][PPR 20 ▾] │ Time ⏸ ×1 ×10 ×60 │ Risers: cold 1.5 bar · hot 7.5 bar  [☾ Night pressure] [↓ Pressure drop]
                                                                              (pressed)          (pressed)
```

During a pressure drop with no cold check valve and the kitchen mixer on:

```
  cold riser  ↑ water going back up          hot riser
  BV1
  F1          right-click: Flip · Delete · ─ · Clean strainer
  WM1  -3.2 L   ← counting down
  PRV1 ─ PG1 1.4 bar                          PRV2 ─ PG2 2.9 bar
  T1 ─ WA1                                    T2
  M1 ← cold pipe's arrows point back up       M2 → hot pipe's arrows to the mixer
 Status bar:  Water flows back into the cold riser
```

Just after the washing machine is clicked off with no arrestor:

```
  PRV1 ─ PG1 6.0 bar   ← jumped to the end of its scale for 1 s
  M1   ✱ 0.1 L/min     ← damaged, seeping
 Status bar:  Water hammer when the washing machine shut: cold line up to 12.4 bar
```

### Riser events (owner: on until clicked off)

- **A riser readout** shows each riser's pressure now, "Risers: cold 4.0 bar
  · hot 4.0 bar", one decimal, in the UI language's number format.
- **Night pressure** raises both risers to **7.5 bar** (ADR 0014).
  **Pressure drop** lowers the cold riser to **1.5 bar** (ADR 0014; below
  every fixture minimum, as intended).
- **Each button stays pressed until it is clicked again** (owner's choice B):
  no timer, so the event lasts as long as the user wants at any speed. Both
  can be on together: the cold riser then reads 1.5 bar (the drop is the
  cold riser's own), the hot 7.5.
- While either is on, the status bar names it (a condition, below), so the
  user doesn't forget it is on.
- What follows from the network as built, with no rule of its own:
  - **with a reducer,** the gauge after it stays at its set point at night;
  - **without a reducer,** the fixtures get the full 7.5 bar, a 0–6 gauge's
    needle and number stop at 6 (they already stop at the scale, ADR 0024),
    and the flows rise;
  - **with the cold riser dropped, no cold check valve and a mixer
    running,** hot water pushes through the mixer, back up the cold line
    (through an open reducer, ADR 0023) and the cold meter, which counts
    down, into the cold riser;
  - **with the check valve back,** the check valve shuts and no hot water
    reaches the cold riser.
- **Night pressure alone damages nothing.** Every part that keeps damage is
  rated at 10 bar or more, and night is 7.5. The roadmap's "parts rated
  below it leak" stays true but no catalog part meets it. Damage at night
  comes from a knock on top of the 7.5 bar (below).

### Water hammer

When a fixture that **closes fast** is switched off while water runs into
it, the line knocks:

- **Fast closers:** the washing machine and the dishwasher (both shut with
  an inlet solenoid valve) and the kitchen, washbasin and bath mixers (lever
  mixers). The cistern's float valve, the motorized valve (10 s drive), ball
  valves and manifold valves turned by hand close slowly and never knock.
  Deleting a running fixture is an edit, not a valve closing, and never
  knocks.
- **The spike** is the classic estimate for a valve that shuts at once
  (Joukowsky): ρ·a·Δv, the water's density times the pressure wave's speed
  in the pipe times **how much the water's speed in the fixture's pipe
  drops** when it shuts. With ρ 1000 kg/m³ and a **480 m/s** wave speed
  (reference data, below) that is **4.8 bar per m/s**. The water's speed is
  the pipe's flow over its inner bore's area; a thinner bore at the same
  flow means a bigger knock.
  - With a sound hose the pipe's flow drops to nothing, so the drop is the
    whole flow it had.
  - With a burst hose or a drip (F09) the hose keeps leaking after the
    fixture shuts, so only the fixture's share stops. The pipe's flow before
    the shut less its flow after it is what counts: a burst hose's knock is
    small, as it is in a flat.
- **Each line knocks on its own,** along each of the fixture's pipes to the
  line its outlet is on: a mixer knocks on the cold line from its cold
  pipe's drop and on the hot line from its hot pipe's. A mixer piped to the
  wrong lines knocks on whichever line each pipe comes from. With water
  running backwards through a mixer (pressure drop), the size of the drop
  counts, whichever way it ran.
- **Where it reaches:** from the fixture's pipe into that line's manifold
  (every section, its end cap or air vent, and whatever sits on their
  ports), then up the line, part by part with what is screwed onto their
  side ports, **up to and including the first reducer or check valve**,
  which shuts against it. With neither on the line it reaches the first
  part on the riser. Parts above that point feel nothing.
- **What each part in reach feels:** the pressure at the port the knock
  comes in by, once the fixture has shut, plus the spike. For a reducer or
  check valve where the knock stops, that is its port facing the fixture.
- **An arrestor softens it:** an arrestor on any side port in the reach cuts
  that line's spike to **a quarter** (reference data, below). One arrestor
  or several, the same quarter.
- **Damage as F09 decided (ADR 0025):** a part whose rated pressure is
  strictly below what it felt is damaged at that pressure and seeps for the
  rest of the session. Its existing condition names it: "M1 leaks: damaged
  at 12.4 bar, rated 10.0 bar". Gauges, fittings, pipes and fixtures keep no
  damage.
- **What the user sees:**
  - a hint for 6 s, like F09's moments: "Water hammer when the washing
    machine shut: cold line up to 12.4 bar", where the number is the highest
    any part in reach felt; a mixer names both lines; ", WA1 softened it"
    is added for a line an arrestor softened;
  - **every gauge in reach jumps to its peak** (stopping at its scale) for
    1 s of real time, then reads normally again. This also happens with time
    paused: the knock is instant.
  - On a line whose pipe's flow drops by less than `MinShownFlow`
    nothing knocks; with no line knocking, nothing is said.

**Rough numbers** (worked out by hand from the existing laws; the plan
computes them exactly). F09's washing machine on 3 m of pipe from a
manifold outlet, the reducer at 3 bar, about 13.5 L/min:

| Pipe | Bore | Knock without arrestor | With an arrestor |
|---|---|---|---|
| PPR 20, with the reducer | 14.4 mm | about 9.6 bar: just under the 10-bar parts | about 4.7 bar |
| PPR 20, no reducer (4 bar riser) | 14.4 mm | about 11.9 bar: the manifold and check valve leak | about 6.0 bar |
| Metal-plastic 16, with the reducer | 12.0 mm | about 12.4 bar: the manifold and air vent leak | about 5.4 bar |
| PEX 16, with the reducer | 11.6 mm | about 13.0 bar | about 5.5 bar |

So the reducer helps, but behind a reducer it is the arrestor that keeps
the 10-bar parts whole on the thinner pipes. A kitchen mixer knocks about
2–3 bar on each line. At night without a reducer a washing machine knocks
well past 16 bar.

### Strainer clogging (sped-up)

- **The dirt from each riser stops at the first strainer or meter on that
  line,** counted from the riser down. Only that part clogs. A strainer
  above the meter takes all of it and the meter stays clean. With no
  strainer, or the strainer below the meter, the meter clogs instead. A
  strainer fitted backwards still catches (it works as normal, ADR 0023).
- **It fills with the litres that come down the line through it** (from the
  riser's side). Water running back up toward the riser brings no dirt.
- **The pace is sped up** (owner approved): the mesh is as full as it gets
  after about **3,000 L** (exactly 2,700 L, below), as if the riser water
  were very dirty. A washing machine at ×60 passes that in about 4 real
  minutes. A real strainer takes months.
- **How it holds the water back:** the mesh's open share falls from 100% in
  steps of 10% (one every 300 L) down to its floor of 10%, reached after
  2,700 L; it stays there. The part's loss is its clean ζ divided by the
  open share squared, so it changes little at first and steeply near the
  end. At 10% open the loss is 100 times the clean one, which still lets
  water through. Behind the reducer, the washing machine's flow starts to
  fade at 20% open, after 2,400 L.
- **Why 300 L steps** (settled while planning): F09's five-minute
  burst-hose scenario passes about 275 L through its meter and pins the
  floor's litres to the burst flow times the time. With a first step at
  300 L it stays within the clean mesh, so no existing test changes.
- **The steps are moments,** as a cistern getting full is: the time step
  ends exactly where the catching part reaches its next step, and the
  network is solved again. So flows stay constant between events, and the
  same simulated time gives the same result at every speed and tick (as F08
  and F09 require).
- **A reducer hides it at first:** while the drop above the reducer is
  under its 1 bar of headroom, the flow below doesn't change. A gauge before
  the reducer shows the pressure falling. Then the flow starts to fade.
- **"F1 is clogged"** in the status bar from 50% open (after 1,500 L; the
  loss is four times the clean one). For a meter: "WM1 is clogged: no
  strainer above it catches the dirt".
- **Clean strainer:** a strainer's right-click menu gains "Clean strainer"
  after Flip and Delete, behind a separator, like a fixture's Fault menu. It
  is enabled only once the strainer has caught something. It asks the gate,
  makes the mesh as new and solves; no hint. It works at any time, under
  pressure too.
- **A clogged meter can't be cleaned:** its mesh is inside the sealed body.
  The user replaces it: delete it and place a new one, which is clean and
  starts at 0 L. Undoing the deletion brings back the old one, still
  clogged, as F08's live state does. The meter's menu stays Flip and
  Delete.

### Live state, not edits

As F08's valves and F09's faults (ADR 0024, 0025):

- Night pressure, the pressure drop and each mesh's dirt live in the
  simulation, the dirt by part id. They are kept after the part is removed,
  never go on the undo stack, and are never saved. New and Open turn both
  buttons off and make every mesh clean. Damage from a knock is F09's damage
  and follows its rules.
- **New user actions, each asked of the gate before it acts** (a refused one
  changes nothing and shows the gate's text): `NightPressure` and
  `PressureDrop` (`on`: to turn it on), and `CleanStrainer` (`id`: the
  strainer). The knock follows the `SwitchFixture` click that turns the
  fixture off, which already asks.

### The status bar

As F09: the newest condition still going, else "Ready". New conditions:

- "Night pressure: the risers are at 7.5 bar";
- "Pressure drop: the cold riser is at 1.5 bar";
- "Water flows back into the cold riser" (or the hot one), while at least
  `MinShownFlow` runs into that riser from its first part;
- "F1 is clogged" and "WM1 is clogged: no strainer above it catches the
  dirt", from 50% open until cleaned.

The water hammer is a moment (a 6 s hint), not a condition. The
conditions' order when several start together, and their place among
F09's, is the builder's to settle in ADR 0027.

### Languages

Every new text (the riser toolbar, the buttons and their tooltips, the menu
item, the conditions and the hint) is in Russian, Kazakh and English and
follows a language switch at once.

## Non-goals

- Timed events that end by themselves (the owner chose on-until-off).
- Changing the riser pressures by hand, or other values (F14).
- A wave simulation, sound, pipes shaking, or the knock's echo.
- Damage to fittings, pipes or fixtures (as F09); a Replace command.
- Cleaning a meter; a strainer that sprays when opened under pressure.
- Dirt in the hot line's water being different from the cold's.
- Saving any live state.
- The pressure test (F12); engineering values such as the loss or the open
  share shown as numbers (F14).

## Anti-goals

- A unit that would break shown whole: a knock past a part's rating always
  damages it, and a clogged meter always cuts the flow.
- A knock from a slow closer (cistern, ball valve, motorized valve), or one
  that passes a reducer or check valve.
- An event the user can't see is on: a pressed button with no word in the
  status bar.
- Results that depend on the speed or the tick: clogging steps land at
  their exact moments.
- Riser events, cleaning or the knock's damage on the undo stack, or undo
  changing them.
- A basic flow that needs a value typed before an event shows.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). Riser
  events, the knock, clogging and the conditions live in `hydrocore` with no
  GUI (ADR 0006), covered by unit tests whose expected values are worked out
  by hand from the rules above, never read back from the code.
- Red/green TDD (ADR 0008). GUI tests offscreen, driven by real clicks on
  the riser buttons, fixture buttons and the strainer's menu, with
  screenshots inspected. Ports go in test first (ADR 0007): Electricity's
  surge pattern (a source changed by a toolbar button, through the gate)
  against an empty stub before its code comes over.
- The MSVC rules in `docs/windows-ci.md`: no raw `u"…"` literal where a
  `QStringView` is expected (`u"…"_s` instead), never split a `u"…"_s`
  literal across lines, test file names legal on Windows, the doc's grep
  before the work is reported done, and `clang-format --dry-run --Werror` on
  every changed file.
- Every new text in Russian, Kazakh and English; the translation check stays
  green. New icons are original SVGs, readable on the dark and light themes
  at toolbar size (ADR 0012).
- The toolbar row (main, Simulation, Risers) fits the default 1280 px window
  in all three languages, so the default view keeps its 0.52 px per mm
  (ADR 0024). If Kazakh doesn't fit, the riser buttons show their icons only,
  with the text as a tooltip.
- The drag preview's scratch project (ADR 0020) is never simulated.
- **Existing tests:** no expected value changes. Known pins:
  - `tst_simulating::toolbarHasTheTimeControls` pins the Simulation toolbar
    at exactly its five time controls, so the riser readout and buttons go on
    a toolbar of their own (`riserToolBar`) in the same row, after it.
  - `tst_editing` pins the meter's right-click menu as exactly Flip and
    Delete; only the strainer's menu gains Clean.
  - Tests that switch a fast closer off (mixers in `tst_simulation` and
    `tst_simulating`) may now knock, hint and move a gauge for 1 s. By the
    numbers above a mixer's knock damages nothing, but the builder checks
    every such test.
  - Tests that run time with water through a meter or strainer reach a
    clogging step only past 300 L. The builder checks the long runs;
    F09's five-minute burst-hose scenario, about 275 L through its meter, is
    the closest.

  If an existing test turns out to pin something F11 changes, the builder
  stops and asks.

## Approaches

How long a riser event lasts (the owner chose):

- *A. Timed, as the roadmap first said ("for a while"), like Electricity's
  surge.* It can't be left on by mistake, but its length is in simulated time:
  a minute is over in a second at ×60, and a long one makes a user at ×1
  wait.
- ***B. On until clicked off:*** **chosen.** The event lasts as long as the
  user studies it, at any speed. The readout and a status-bar condition say
  it is on.

How the knock is estimated (builder's pick; the product design left the
formula and the arrestor model to the builder):

- ***From the physics of a valve shutting at once:*** **chosen.** It grows
  with the water's speed in the fixture's pipe and the wave speed. It stops
  at the first reducer or check valve, and an arrestor cuts it to a quarter.
  The reducer, the pipe system and the arrestor all change the result, as
  in a flat.
- *A fixed spike per appliance* ("washing machine +8 bar"). Simpler, but
  the roadmap asks for an estimate from the flow, and the reducer and the
  pipe would make no difference.
- *The knock reaching the whole line, through the reducer.* A washing
  machine would then break the check valve above the reducer, which doesn't
  happen: the reducer and the check valve shut against a knock from below.

How fast the strainer clogs (builder's pick, owner approved):

- ***Sped up:*** **chosen.** Full after 3,000 L, a few minutes at ×60, so
  the lesson fits a session.
- *The real pace,* months of water: true, but nobody would see it.

How the clogging changes the flow (builder's pick):

- ***In 10% steps, each a moment:*** **chosen.** Flows stay constant between
  events, as F08's time rules need, so results don't depend on the tick.
- *A loss that grows with every litre:* the flows would change inside every
  step, and results would depend on the timer's tick.

Where the riser controls go (builder's pick):

- ***A toolbar of their own, "Risers", in the same row:*** **chosen.** It
  keeps `tst_simulating`'s pin on the Simulation toolbar and groups what
  belongs to the risers.
- *On the Simulation toolbar, as in Electricity:* changes an existing test's
  expected value, which needs the owner's approval.

## Decided by the owner (2026-12-15)

- **Night pressure and the pressure drop stay on until clicked off**
  (choice B), not "for a while". F11's roadmap entry is updated to match.
- Approved as proposed ("looks ok"):
  - the knock estimated from the flow, reaching up to the first reducer or
    check valve, softened by an arrestor in that stretch, damaging parts
    rated below it;
  - the fast closers: the washing machine, the three lever mixers and the
    dishwasher; slow closers make no knock;
  - the knock shown as a status-bar message with its peak and the gauges in
    reach jumping to it for a moment;
  - clogging sped up to show within a few minutes at ×60;
  - the dirt stopped by the first strainer or meter from the riser;
  - "Clean strainer" in the strainer's right-click menu; a clogged meter
    can't be cleaned and is replaced;
  - "F1 is clogged" in the status bar;
  - the riser readout and both buttons in the toolbar row, both able to be
    on at once;
  - a status-bar message while hot water runs back into the cold riser.
- From the roadmap: the readout, the 7.5 and 1.5 bar values, the backflow
  case, the stuck 0–6 gauge, the arrestor, clogging and cleaning, the ADR,
  the surge port and the scenario cases.

## Builder's calls

- **The wave speed** is one value, 480 m/s, for all three pipe systems; the
  bore makes the difference between them. PPR and metal-plastic weren't
  measured (reference data).
- **The arrestor's quarter,** from the arrestor standard's test (reference
  data).
- **What a part in reach feels** is its pressure after the fixture has shut
  plus the spike, as the measurements report it (static pressure plus the
  rise).
- **The spike comes from the drop in the pipe's flow,** not the flow before
  the shut, as the formula has it: the two differ only with a faulty hose,
  where the hose goes on leaking (settled after the builder check).
- **The mesh law:** open share down by 10% per 300 L to a floor of 10%
  (2,700 L), loss = clean ζ / open²; "clogged" from 50% (1,500 L).
- **The dishwasher's description** gains the washing machine's sentence
  about its valve shutting off sharply, so the palette tells the truth
  (translated).
- **The riser readout** is a label on the Risers toolbar, its words for each
  riser in the line's colour (cold blue, hot red, as on the board). The
  buttons are checkable, with text beside an icon (a moon, a falling arrow).
  Tooltips: "Raises both risers to 7.5 bar, as at night when the building
  uses little water." and "Lowers the cold riser to 1.5 bar, as when the
  building draws a lot of cold water."
- **The gauge jump** is a view effect of 1 s real time, not simulated time.
- **One ADR, 0027, "Riser events, water hammer and clogging":**
  - the riser events and their values;
  - the knock: its formula, reach, arrestor, damage and hint;
  - the mesh law and its steps as moments;
  - the new live state, user actions and conditions;
  - the Risers toolbar.

  It amends ADR 0013 (catalog fields: fixtures that close fast, the part
  that softens a knock, the parts with a mesh and whether it can be
  cleaned), 0014 (reference rows), 0018 (user actions), 0023 (the knock,
  clogging moments), 0024 (live state, the Risers toolbar) and 0025 (the
  knock's damage now shows in the app; the strainer's menu).
- **Roadmap:** F11's entry gets its design and plan links and the owner's
  on-until-off. Its scenario's "10-bar part leaks" case runs on
  metal-plastic pipe behind the reducer, where the numbers put it.

## Reference data

Checked 2026-12-15; kinds as in ADR 0014.

| Item | Value | Unit | Kind | Source |
|---|---|---|---|---|
| Night riser pressure | 7.5 | bar | practice | ADR 0014 |
| Cold riser in a pressure drop | 1.5 | bar | practice | ADR 0014 (below every fixture minimum, as intended) |
| Pressure wave speed in the unit's plastic pipes | 480 | m/s | measured | NAHB Research Center, *Surge Pressure in Plumbing Pipe Materials*, report 3285_20081013, March 2009, for the Plastics Pipe Institute, Table 1 (cold water, 60 psi static, a solenoid valve closing in about 25 ms, 20 ft of ½″ pipe), https://conduitcalc.plasticpipe.org/pdf/nahbrc-surge-pressure-03-09.pdf. For ½″ SDR 9 PEX (bore about 12.3 mm) the measured peaks less the 60 psi static give 398–561 m/s over 2–6 gpm, median about 480. The same table gives about 1,180 m/s for ½″ type L copper, close to the textbook value, which supports reading the plastics' rises as wave speeds. PPR and metal-plastic weren't tested; the one value stands for all three systems. |
| What an arrestor leaves of a spike | 0.25 | share | practice | ASSE 1010's test as described by Sioux Chief's technical bulletin on arrester endurance (2017): on a 60 psig line hit by a 400 psig spike, the arrestor must keep the line below 150 psig, so a rise of 340 psi is held to under 90, about a quarter, https://siouxchief.com/docs/default-source/technical-documents/other/supply/tech-bulletin-arrester-endurance-test. |
| Litres per 10% step of a mesh's open share | 300 | L | practice | Sped up on purpose (owner approved): the 10% floor comes after 2,700 L, where a real strainer takes months of a flat's water. |

## Scenario test

From the roadmap. Each test builds its unit through the editor and drives
the riser buttons, fixture buttons and menus by clicks; long runs of time
are stepped through the simulation, as F09's tests do. Screenshots at each
step, in Russian and Kazakh as well as English. Cases 2 and 3 run in one
test, and so do 5 and 6.

Common unit, all valves on the way open:
- a cold line of ball valve, strainer, meter, check valve, reducer with a
  0–6 gauge, tee with an arrestor, and a manifold section with a cap;
- a hot line of ball valve, reducer, tee with a 0–6 gauge, and a section
  with a cap;
- a kitchen mixer piped from both lines (PPR);
- a washing machine piped from a cold outlet on metal-plastic.

1. **Night pressure with the reducer.** Click Night pressure: the readout
   shows 7.5 bar for both risers, the status bar names it, and both gauges
   after the reducers still read 3.0 bar.
2. **A pressure drop with no cold check valve and the kitchen mixer
   open.** Delete the cold check valve. Turn the mixer on, click Pressure
   drop, pause and step a measured time: the cold meter counts down by the
   litres worked out from its flow, the cold pipe's arrows point back to the
   manifold, and the status bar says water flows back into the cold riser.
   (The hot reducer keeps the hot side at 3 bar, so the cold reducer, open
   below its set point, lets the water back.)
3. **With the check valve back, there is no backflow.** Undo the deletion:
   the cold meter stops counting down and the backflow message is gone.
4. **Night pressure without the reducer: the 0–6 gauge sticks.** Delete the
   hot reducer and click Night pressure: the hot tee's 0–6 gauge reads
   6.0 bar, its needle at the end of its scale.
5. **Closing the washing machine with an arrestor makes a small spike.**
   With the machine running alone, click it off: the hint gives the peak
   worked out by hand (about 5.4 bar) and names the arrestor, the cold gauge
   jumps to it for a moment, and nothing new leaks.
6. **Closing it without one makes a large spike, and a 10-bar part
   leaks.** Replace the arrestor with a plug, turn the machine on and click
   it off again: the peak is about 12.4 bar, the manifold section is damaged
   at that pressure, seeps, and its condition shows; the check valve above
   the reducer is whole.
7. **After a run of time the strainer's loss rises, and cleaning it
   restores the flow.** With the washing machine running, step past
   1,500 L: "F1 is clogged" shows and the strainer's loss is four times its
   clean one. Step on until the flow at the machine has fallen below its
   clean value. Then right-click the strainer, Clean strainer: the message
   is gone and the flow is back to its clean value.

Core tests also cover: the meter clogging when no strainer is above it; the
clogging steps landing at the same moments at every speed; a mixer knocking
on both lines; no knock from a cistern, a ball valve or the motorized
valve; the knock stopping at a check valve with no reducer; a burst hose's
small knock from the drop in flow; both riser events on together; New and
Open clearing the events and the dirt.

Screenshots also of the Risers toolbar in the three languages, the strainer's
menu, the jump of a gauge, and the real binary under Xvfb.

## Left to the builder

The data structures for the dirt and the events, how the reach is walked,
how the knock's damage joins F09's damage, the icons' drawing, the readout's
exact layout, the texts' exact wording and translations, and the tests
beyond the scenario.
