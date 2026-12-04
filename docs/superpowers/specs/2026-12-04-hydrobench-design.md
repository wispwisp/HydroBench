# HydroBench: product design

Date: 2026-12-04 · Name: **HydroBench** (binary `hydrobench`)

Implementation order: [docs/roadmap.md](../../roadmap.md). Architecture
decisions: `docs/adr/` (started in F01).

## Intent

HydroBench is an open-source desktop app. In it a person builds the water
entry unit of a typical modern CIS apartment: the plumbing cabinet in the
bathroom, where the cold and hot risers enter the flat. The parts are ones
sold in Kazakhstan and the CIS. The person runs pipes from the unit to the
fixtures and watches the unit behave: gauges, flow at the taps, meters
counting, leaks, water hammer and the pressure test.

It is a sibling of **Electricity**, the residential panel designer in
`electricity/`. HydroBench uses the same stack and structure and works the
same way, and its code is ported from Electricity and adapted stage by stage.
`sanitary_node.pdf` is a reference for parts, their order and typical
mistakes only. It describes a training stand, while HydroBench models the
real apartment unit.

Why it exists, in the owner's words: for beginners and professionals. The
tutorial is for beginners, and it should give them a feel for building their
own water unit. Professionals design a real unit in the same window, with
details shown when they ask for them.

## Users and levels

The levels are the same as Electricity's:

1. **Beginner (tutorial):** builds the apartment unit step by step, learning
   what each part does and which mistakes leak.
2. **Regular user (default):** designs a unit with a simple interface: drag,
   drop, choose joints, run pipes, try it, get the outputs.
3. **Professional:** the same window, with the "Show engineering details"
   setting turned on. That shows pressures, ratings, loss data, set points,
   pipe parameters and the results dock.

## What the user builds

### The cabinet (top to bottom: owner)

The board in the riser cabinet is drawn the way it hangs in a flat. The
risers come in at the top. The cold and hot lines run **downwards** side by
side, and each ends in a manifold at the bottom. Pipes leave the manifolds
downwards to fixtures placed around and below the cabinet.

```
      cold riser            hot riser
          │                     │
     [ball valve]          [ball valve]
     [motorized valve]     [motorized valve]
     [strainer]            [strainer]
     [meter ↓]             [meter ↓]
     [check valve]         [check valve]
     [reducer]─gauge       [reducer]─gauge
     ├─arrestor            ├─arrestor
     [manifold]            [manifold]
       │  │  │               │  │  │
   pipes down to the fixtures around and below the cabinet
```

Each line follows the PDF's chain, and getting the order right is the user's
job. The chain is: ball valve, the leak-protection motorized valve,
Y-strainer, meter, check valve, pressure reducer with its gauge, a tee with
the water-hammer arrestor on a dead end, and the manifold with a valve on each
outlet. The manifold's free end is closed with a cap or an air vent.

- **Order and direction:** any order can be built, and the app simulates what
  was built. The PDF's second variant, with the reducer before the meter, is
  just another order. Parts with an arrow (meter, check valve, strainer, and
  the reducer's flow direction) can be fitted backwards.
- **Side parts:** gauges and arrestors sit on tees or on the reducer's port.
  A plug closes a side port.
- **Manifold sections:** 2, 3 and 4 outlets, joined end to end. The six
  fixtures need six cold outlets, so the cold line needs two sections.
- **Leak protection:** a controller with floor sensors. The sensors go under
  the cabinet and next to fixtures. The controller closes every motorized
  valve when a sensor gets wet.

### Joints (approach C: owner)

Every joint between two neighbouring parts on a line is visible and can be
selected.

- **The automatic fitting:** the app inserts the fitting that the two ends
  need. That is a nipple between two female threads and an adapter between ½″
  and ¾″, with a union or a straight thread as the default.
- **The automatic sealing is correct (owner):** flax with paste on threads,
  a gasket under nuts. A unit that is only dragged together works.
- **What the user can change:** the fitting (nipple, union, extension) and
  the sealing of each seal in the joint (flax with paste, sealing thread,
  PTFE tape, anaerobic gel, gasket). A union joint has two seals: its
  threaded end and its nut.
- **Wrong sealing leaks under pressure.** Examples are winding on a
  union-nut joint that seals with a gasket, a gasket on a thread-in-thread
  joint, and PTFE tape alone on ¾″.
- **A part screwed in between two threads with no union beside it** can't
  be removed without taking the line apart. Examples are the reducer and the
  strainer. The meter comes with its own nut connectors (полусгоны), which
  seal with gaskets, so winding them is the classic mistake there.

### Pipes and fixtures

- **Pipes** run from manifold outlets to fixture inlets in three systems:
  - PPR 20, welded;
  - metal-plastic 16, compression or press;
  - PEX 16, axial sleeves.

  Each pipe has a diameter and an editable length. Routes are drawn
  automatically, like Electricity's wires, and there is no floor plan. The
  fittings that join a pipe to a thread at each end are added automatically
  and appear in the parts list.
- **Fixtures** are original pictures:
  - kitchen mixer, washbasin mixer and bath/shower mixer, each fed by cold
    and hot;
  - toilet cistern, cold only, whose fill valve stops when it is full;
  - washing machine, cold only, with a fast solenoid valve;
  - dishwasher, cold only.

  The user turns a fixture on and off by clicking it.

## Simulation (owner approved the list)

The simulation is always live, like Electricity's, with simulated time
(paused, ×1, ×10, ×60).

- **Normal use:** opening valves and fixtures changes the gauge readings and
  the flow at each fixture in litres per minute. Meters count litres.
- **Riser pressure:**
  - each riser has its own pressure, about 4 bar by day for both;
  - a "night pressure" button raises both risers to 7–8 bar for a while,
    like Electricity's surge button;
  - a "pressure drop" button lowers the cold riser (to about 1.5 bar) for a
    while;
  - the reducer holds its set point after it (3 bar by default), and its set
    point is a basic property;
  - a 0–6 bar gauge sticks at the end of its scale.
- **Weak flow:**
  - several open fixtures lower the pressure at the farthest one;
  - a thin or long pipe cuts the flow;
  - the strainer clogs as simulated time passes, and cleaning it restores
    the flow.
- **Direction:**
  - a meter fitted backwards counts backwards;
  - a check valve fitted backwards blocks the line;
  - with no check valve, water from the stronger line pushes through an open
    mixer into the weaker riser. A cold pressure drop sends hot water back
    through the cold meter, which counts down, into the cold riser. This is
    "the neighbours' cold water turned warm".
  - a reducer is not a check valve: it closes only when the pressure after
    it rises above its set point, so reverse flow below the set point passes
    through it.
- **Water hammer:**
  - a valve that closes fast (washing machine, lever mixer) makes a pressure
    spike;
  - an arrestor on the line softens it;
  - parts rated below the spike start to leak.
- **Leaks:**
  - wrong sealing, or pressure above a part's rating, makes a joint leak;
  - a fixture can be given a fault from its context menu (burst hose, drip);
  - litres pile up on the floor where the leak is;
  - a wet sensor makes the controller close the motorized valves;
  - reset is done by drying the sensor and opening the valves again.
- **Pressure test mode:**
  - the user swaps the meter for a spacer and takes off or plugs the gauges
    and arrestor;
  - a hand pump, attached to a port the user chooses, raises the closed unit
    to 1.5× working pressure, about 9 bar for a 6 bar network;
  - the physics decide what is pressurized:
    - pumped from the top, the line down to the reducer gets the test
      pressure and everything below it gets the reducer's set point;
    - a leak anywhere still lowers the needle, because the reducer opens
      again;
    - pumped from a manifold outlet, the check valve keeps the pump away from
      the parts above it;
    - the app reports which sections reached the test pressure;
  - the pressure is held for 30 simulated minutes;
  - the needle falls if any joint leaks;
  - plastic pipes stretch at first and need a top-up;
  - a part rated at 10 bar gets no margin.
- **Servicing:** a part with no union and no nut connector on either side
  can't be removed for service.
- **Not simulated:** water temperature (hot water is a second pressure
  source), sewer, and the quality of a PPR weld.

## Outputs

- **Parts list:** devices, fittings, sealing materials, metres of pipe and
  fixture hookups. There are no prices. Exported to PDF and CSV, with a
  choice of brand.
- **Cabinet printout:** PNG, PDF and print.
- **Generated schematic:** a schematic of the unit with CIS-style plumbing
  symbols, warnings, and PDF/PNG export.
- **Save and open:** versioned project files.

## Goals

- Build both lines top to bottom from real parts. Every joint is visible and
  can be got wrong.
- Pipes and fixtures, with a live simulation of pressure, flow, meters,
  leaks, water hammer, leak protection and the pressure test. Mistakes behave
  as in a real flat.
- A tutorial that gives a beginner the feel for building their own unit.
- Parts list, printout, schematic, save and open.
- UI, catalog and tutorial in Russian, Kazakh and English, with a dark theme
  by default.
- A single statically linked executable for Windows 10/11 and Linux.

## Non-goals

- Prices, shops or ordering.
- Sewer, heating, the heated towel rail on hot circulation, and gas.
- Water temperature and mixing temperature.
- An electric water heater instead of a hot riser. It may come after this
  roadmap.
- Floor plans and routing pipes through walls.
- Transient waveforms. Water hammer is a calculated spike, not a wave
  simulation.
- PPR welding quality, and tool and stand items from the PDF (plywood,
  clamps, tools).
- Strict ГОСТ drawing compliance (frames, stamps).

## Anti-goals

- A basic flow that requires hydraulic parameters.
- A simulation that says "all fine" for a unit that would leak, burst or
  flood the neighbours.
- Brand logos, manufacturer photos or copied catalog images.
- A half-electrical repository: Electricity copied in whole and converted
  later.

## Constraints

- C++20, static Qt 6.12.x, CMake and Ninja, GCC 13+ or MSVC 2022. Windows
  10/11 and Linux. GPLv3 (the repo already has it).
- Original SVG art, readable on the dark theme and at small sizes, embedded
  through the Qt resource system.
- Testable without a display: a GUI-free core, offscreen GUI tests with
  screenshots, and red/green TDD as CLAUDE.md requires.
- One stage per session, in roadmap order.

## Approaches considered

**How the user builds** (the owner chose):

- *A. Every fitting by hand.* Thread genders and sizes must match, and the
  sealing is chosen per joint. This is the most realistic, but it is slow and
  heavy for a beginner.
- *B. Devices and pipes, joints automatic.* Fast, but it teaches nothing
  about sealing or unions.
- ***C. Devices and pipes, with joints you can get wrong:*** **chosen.** The
  app inserts the fitting a joint needs, and the user can change the union
  and the sealing. Beginners get the feel without fitting every nipple, and
  professionals get real joints in the parts list.

**Orientation** (the owner chose): top to bottom, like a real cabinet. The
first sketch, left to right, was rejected.

**How the project is built** (builder's pick; the owner left the how to the
builder):

- ***Port stage by stage:*** **chosen.** The repo grows one stage per
  session. Each stage brings over the matching Electricity pieces, renamed
  and reshaped for water, with their tests, and drops what water doesn't
  need.
- *Copy everything, then convert.* Rejected. It leaves the repo half
  electrical for many sessions, with dead code and electrical tests that need
  approval to delete. It is also the "just copy it" the owner ruled out.
- *A library shared by both apps.* Rejected, because Electricity will be
  deleted.

**Simulation** (builder's call; its ADR comes in F08):

- ***Steady-state hydraulic network solve, plus time-stepped state:***
  **chosen.**
  - Unknown pressures at the nodes, solved iteratively. Each round is a
    linear solve with Electricity's nodal solver, used with real numbers.
  - Element laws: pressure loss growing with the square of the flow for
    pipes, fittings and devices; a one-way check valve; a reducer that holds
    its outlet pressure but never raises it; open fixtures as orifices, so
    their flow falls when the pressure falls.
  - Time-stepped state: meter volume, strainer clogging, litres leaked, the
    leak controller's delays and the pressure-test hold. Time jumps to each
    event's exact moment, as in Electricity.
  - Water hammer is a calculated event, like Electricity's surge.
- *Rule-based path tracing.* Rejected. It fails on parallel draws, shared
  manifolds and backflow through a mixer.
- *Full transient (method of characteristics).* Rejected. It is far more work
  for waveforms that a beginner doesn't need.

## Building on Electricity

`electricity/` stays in the workspace, ignored by git, until F20, and every
stage ports from it.

**Rules for porting:**

- Port, don't copy: rename, drop electrical parts and keep the code simple.
- Ported code also goes in test first. Bring the test over and make it
  compile against an empty stub. See it fail on its assertion, then bring the
  code over.
- HydroBench writes its own ADRs, starting from 0001. Each one stands on its
  own and does not link into `electricity/`.

**What ports where:**

| Electricity | HydroBench |
|---|---|
| CMake, presets, pinned Qt, `build_qt.cmake`, static xcb, CI, quality gates, clang-format/tidy, `-Wshadow`, translation check, Qt notices check, `makeico` | Nearly as is (F01, F02, F03, F20) |
| Theme, embedded font, settings, language chooser, runtime retranslation | As is, renamed (F01, F03) |
| Catalog loader, validation, presets, products with a verified source, SVG rendering, palette | Same shape, plumbing schema (F04) |
| `EditorScene`, `CanvasView`, drag and drop, highlight ring, undo commands, designations, ids never reused | Lines instead of DIN rails, ordered chains instead of module slots (F05) |
| Wire tool, router, terminal limits | Pipes from manifold outlets to fixtures (F07) |
| Loads as pictures, buttons, captions | Fixtures (F07) |
| Nodal solver | The linear step inside the hydraulic iteration (F08) |
| `Simulation` (state by id, not undoable, time jumping to events, event queue), time controls | Same shape, hydraulic content (F08–F12) |
| Protection, faults, reset by click | Leaks and leak protection (F09) |
| Voltage relay state machine, surge, Simulation toolbar | Leak controller, night pressure, water hammer (F09, F11) |
| Project file versioning, upgrade steps, recent files, unsaved prompt | As is, new content (F10) |
| `UserAction` / `ActionGate`, tutorial engine of expected actions | The gate from F05 on; engine in F13 |
| Engineering values, results dock | F14, F15 |
| Parts list, printout, diagram drawing and export | F16, F17, F18 |
| About, licenses, icon, version resource, release workflow | F20 |
| Three-phase panels | Nothing |

## Decided by the owner

- An apartment setup, not the PDF's stand. The PDF is a reference for parts
  and order.
- Users are beginners and professionals. The tutorial is for beginners and
  gives the feel for building their own water unit.
- Approach C for joints, and an inserted joint starts with the correct
  sealing. Leaks come only from the user's changes, pressure, water hammer,
  fixture faults and the tutorial's planted mistake.
- Top-to-bottom orientation.
- Scope, simulation and outputs as proposed ("everything else is fine"):
  - cold and hot risers with the PDF's chain, leak protection, manifolds and
    six fixtures;
  - sewer, heating and gas left out;
  - an electric water heater possibly later;
  - the simulation list above;
  - parts list, printout, schematic, save and open.
- Reuse Electricity as much as possible while keeping the code in good
  shape. Don't just copy it.
- `electricity/` goes into `.gitignore`. One stage per session.

## Builder's calls

- **Names:**
  - HydroBench and the binary `hydrobench`, taken from the README;
  - targets `hydrocore` (Qt Core only), `hydrobench_lib` and `hydrobench`;
  - project files `.hydro`.
- **Porting:** port stage by stage, and the simulation approach above.
- **Lessons Electricity learned late, built in from the start:**
  - one action gate from F05 on, through which every edit and every
    simulation action passes;
  - local clang-tidy checks what CI checks;
  - `-Wshadow` on every compiler;
  - versioned files with upgrade steps from the first version.
- **Starting values,** which F04 checks against СН РК 4.01-01-2011 and
  СП 30.13330 (web search, sources recorded):
  - riser 4 bar by day and 7.5 bar at night;
  - reducer set point 3 bar;
  - working pressure 6 bar and test pressure 9 bar, held for 30 min;
  - gauges 0–6, 0–10 and 0–16 bar;
  - part ratings taken from the catalog (PN, max pressure);
  - fixture flows and minimum pressures from the norms.
- **Distribution:** manifold distribution only. Each manifold outlet feeds
  one fixture inlet.
- **Leak controller:** it acts on every sensor and motorized valve in the
  project, so there is no electrical wiring to draw.
- **Riser pressures:** each riser has its own. Night pressure raises both,
  and a pressure-drop button lowers the cold one. Without the drop, the
  backflow lesson can't happen in a unit with reducers on both lines.
- **The reducer:** its seat is open whenever the pressure after it is below
  its set point, so reverse flow passes. It closes only above the set point.
- **Pressure test:** the pump attaches at a port the user picks, and the
  usual physics apply: the check valve and the reducer still act. The test
  reports each section's pressure, and nothing in it is bypassed.
- **Sealing per seal:** a joint lists its seals (a nipple: two threads; a
  union: a thread and a nut), and each seal has its own choice.
- **The meter:** modelled as a G¾ body with its kit of nut connectors to ½″,
  so its joints are gasket joints.
- **Mixers:** a mixer joins its cold and hot inlets inside itself while it
  is open, which is what allows backflow without check valves.

## Left to the builder of each stage

Exact layout of docks and toolbars, the SVG drawings, the routing algorithm,
designation letters, loss coefficients, the strainer's clogging rate, the
water-hammer formula and arrestor model, the tutorial wording and its final
steps (proposed in the roadmap, refined with the owner in F13), and
translation wording (Kazakh to be reviewed by a native speaker when
possible).
