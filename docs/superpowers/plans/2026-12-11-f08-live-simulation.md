# F08 Live Simulation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the unit is live. The user opens valves by their handles and turns
fixtures on with a button; a solver works out the pressure at every point and
the flow through every part as built; gauges read bar, running fixtures and
open ports show L/min, meters count litres as simulated time runs, and arrows
show the flow in the pipes.

**Architecture:** a GUI-free hydraulic solve in `hydrocore`: the nodal
solver ported from Electricity with real numbers (`nodalsolver.*`) is the
linear step inside an iteration over a network of quadratic losses, one-way
valves and reducers (`hydraulics.*`). A `Simulation` beside the `Project`
(`simulation.*`) keeps the live state by object id (valves, fixtures, tanks,
meters), builds the network from the project after every change and every
click, and moves time with `step()`. The app shows the result on the board
(handles, needles, buttons, readings, pours, arrows), turns clicks into
settings through the action gate, and runs time from a Simulation toolbar.
Order:
1. The catalog: what the simulation reads.
2. Core: the nodal solver, ported.
3. Core: the hydraulic network solve.
4. One change per undo step.
5. Core: the simulation's water, valves and fixtures.
6. Core: time, meters and the cistern.
7. The pictures: handles, needles, buttons and readings.
8. The board shows the water.
9. Clicks on handles and buttons, through the gate.
10. The Simulation toolbar and the flow arrows' toggle.
11. Acceptance: the scenario, ADRs 0023 and 0024, the roadmap, smoke test
    and gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg, Test,
LinguistTools), Graphics View, Qt Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-11-f08-live-simulation-design.md`
  (approved on 2026-12-11; read it first, every task argues from it);
- `docs/roadmap.md`, section F08;
- ADRs 0006, 0007, 0008, 0013 (loss coefficients: every ζ refers to a 15 mm
  bore; the manifold outlet's ζ is F08's), 0014, 0015, 0017, 0018, 0021,
  0022;
- the port's source: `electricity/src/core/nodalsolver.*`,
  `electricity/tests/core/tst_nodalsolver.cpp`, the shape of
  `electricity/src/core/simulation.*` (state by id, `step()` jumping to
  events) and of the handle press in `electricity/src/app/editorscene.cpp`
  (`m_switchId`). Read them; never link to `electricity/` from HydroBench
  files.

## Global Constraints

- **Layers:** `nodalsolver.*`, `hydraulics.*`, `simulation.*`, `project.*`,
  `useraction.h` and the catalog live in `hydrocore` (Qt Core only; the core
  never reads the clock). Items, the scene, the editor, the toolbar, the
  readings' texts and settings live in `hydrobench_lib`.
- **Red/green TDD (CLAUDE.md):** each test is written first, run, and seen to
  fail *on its assertion*; a compile error is not red. A new function first
  gets a stub that compiles and returns an empty or default value. Ported
  code goes in test first too (ADR 0007). Never delete, skip or weaken a test,
  or change its expected values, to make it pass. Expected values in core
  tests are worked out by hand from the laws below, written as formulas in
  the test, never read back from the code. **The only existing test that
  changes** is the one the owner approved: `tst_gate::viewingNeverAsks`
  clicks the ball valve's top thread (outside its handle's click area)
  instead of its middle; every assertion stays (Task 9). If any other
  existing test fails, the code is wrong: stop and report.
- **MSVC rules (`docs/windows-ci.md`):** the container has only GCC and Clang,
  so these breaks show only after a push:
  - no raw `u"…"` literal where a `QStringView` is expected, and never an empty
    raw `u""`; use `u"…"_s` or `QStringLiteral("…")`. Before the last commit,
    `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing;
  - no local that hides a data member (C4458; GCC's `-Wshadow` reports most);
  - no `qFatal()` at the end of a non-void helper, and no Windows-only `QSKIP`
    at the start of a test (C4715, C4702).
- **Every `switch` on an enum** handles every value (warnings are errors),
  including the new `ElementKind`, `Valve` and `UserAction::Kind` values.
- **Units in the core:** pressures in bar (gauge, the open air is 0), flows
  in L/min, resistances in bar per (L/min)² (Δp = R·Q·|Q|), volumes in L,
  time in simulated seconds.
- **Values the design and this plan pin:**
  - `RiserPressure` 4 bar for each riser (ADR 0014).
  - Every part's ζ is its catalog `loss` at `PartBore` 15 mm (ADR 0013);
    a manifold outlet with its valve open has ζ `outletLoss` 11 (Valtec
    VTc.580, ADR 0013; Stout's 61 is not used).
  - `lossResistance(ζ, d) = ζ · ρ / (2 A²)` in the core's units: with
    A = π (d / 2000)² m², R = ζ · 500 / (3.6·10¹⁴ · A²).
  - Pipes: inner diameter = `outerDiameter − 2·wall` (PPR 20: 14.4 mm,
    metal-plastic 16: 12.0, PEX 16: 11.6); `pipeResistance(L, d) =
    PipeFriction · (L / (d / 1000)) · lossResistance(1, d)`,
    `PipeFriction` 0.03.
  - Fixtures are orifices to the open air: R = `minPressure / flow²`, so each
    gives its design flow at 1.96 bar (ADR 0014).
  - An open port pours through ζ = 1 / `PourDischarge`² with
    `PourDischarge` 0.6, at its thread's bore: ¼″ 8 mm, ½″ 15 mm, ¾″ 20 mm.
  - The reducer, holding, is its set point behind its own resistance: the
    pressure at its out port is `setPoint − R·Q²` (ADR 0013 measured its ζ 45
    as exactly this droop at nominal flow). Static, it reads its set point.
  - The cistern's tank: 6 L (`tank` on `toilet-cistern`).
  - `MinShownFlow` 0.05 L/min: below it a flow shows as none (no fixture
    reading, no pour, no arrows).
  - Starting valves: `ball-valve`, `ball-valve-union` and the outlets of
    `manifold-2`, `-3`, `-4` closed; `motorized-valve` open.
  - Time: a 50 ms timer advances `0.05 × speed` simulated seconds; speeds
    Pause (0), ×1, ×10, ×60; every launch starts at ×1, not saved.
  - Pictures: `PartItem::HandleTarget` 18 mm (the least width and height a
    handle takes clicks over, centred on the handle, clipped to the
    picture); the fixture button centred at (width − 12, height − 12) mm,
    radius 7 mm, taking clicks within 12 mm of its centre, outline `#1e2226`
    1.5 mm, filled `#f5f6f7` when off and `Theme::coldWaterColor()` when on;
    `PartItem::ReadingPixelSize` 22, `PartItem::ReadingGap` 4 mm.
  - Pour labels: the no-fit red `#E04040`, their top-left 4 mm right of and
    4 mm below the port.
  - Pipes: `PipeItem::ArrowSpacing` 80 mm, the first arrow 40 mm along the
    route, `PipeItem::ArrowLength` 8 mm, in the palette's Text colour.
  - Readings: one decimal in the UI language's number format, group
    separators omitted (`languageLocale(currentLanguage())`); a gauge's
    number is what its needle shows, `min(pressure, scale)`, never below 0.
- **Object names** tests use, new in F08: toolbar `simulationToolBar`, label
  `timeLabel`, actions `pauseAction`, `speed1Action`, `speed10Action`,
  `speed60Action`, `flowArrowsAction`, timer `simulationTimer`. A pour label
  on the board carries `data(PartItem::IdKey)` `pour:<part id>/<port>`.
- **Texts** (English source, context in the last column), with ru and kk. kk
  follows the existing `hydrobench_kk.ts` vocabulary and is reviewed by a
  native speaker after F20:

  | English | ru | kk | Context |
  |---|---|---|---|
  | %1 bar | %1 бар | %1 бар | Readings |
  | %1 L/min | %1 л/мин | %1 л/мин | Readings |
  | %1 L | %1 л | %1 л | Readings |
  | Simulation | Моделирование | Модельдеу | MainWindow |
  | Time | Время | Уақыт | MainWindow |
  | Pause | Пауза | Үзіліс | MainWindow |
  | Show flow arrows | Показывать стрелки потока | Ағын бағыттамаларын көрсету | MainWindow |

  `×1`, `×10` and `×60` are not translated. New strings get into the `.ts`
  files with `cmake --build build --target update_translations`; never run it
  as part of every build (ADR 0011). `translations_complete` stays green.
- **Screenshots** go to `build/screenshots/f08-<step>.png` through the
  existing `saveScreenshot(window, u"f08"_s, u"<step>"_s)`. Look at each one.
- **Code style:** the existing files' style: SPDX header (also in new SVGs),
  `[[nodiscard]]` on getters, a one-line comment on each declaration whose
  meaning isn't plain, comments only where the logic isn't obvious,
  clang-format.
- **Commits:** each task ends with a commit `F08: <what>`; the body ends with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never push.
- **Build and test:** `cmake --build build` and `ctest --test-dir build
  --output-on-failure`. One binary: `ctest --test-dir build -R tst_hydraulics
  --output-on-failure`, or `build/tests/tst_hydraulics <testFunction>` (GUI
  tests need `QT_QPA_PLATFORM=offscreen` when run directly, from `tests/gui`).
- **GUI tests and the timer:** from Task 10 on, simulated time runs at ×1 in
  every window from its start. A GUI test never asserts a fixed number for
  what counts with time (a meter's litres, a tank's level): it compares with
  the simulation's own value (`litresText(simulation.meterLitres(id))`), or
  clicks Pause first and measures from there. Setters on items that change
  nothing don't redraw, so the ticks stay cheap.

## Review Focus

Five cases the spec implies but no scenario step names, most likely first.
Each has its test in the task named:

1. **An undo brings back a part whose valve was open, or a fixture that was
   running** (delete an opened ball valve, then Ctrl+Z). It comes back open
   and drawn open, and the water runs again. Task 5,
   `tst_simulation::stateSurvivesRemoveAndUndo`; Task 9,
   `tst_simulating::undoBringsBackAnOpenValve`.
2. **The gate refuses a click on a handle or a button.** Nothing changes, the
   hint shows, the part is still selected. Task 9,
   `tst_simulating::refusedClickChangesNothing`.
3. **The main valve is closed after water ran** (the reducer cut off from its
   riser with flow in it). Every gauge below reads 0, nothing pours, the
   solve settles. Task 5,
   `tst_simulation::closingTheMainValveEmptiesTheLine`.
4. **A cistern's fill is interrupted** (its outlet valve closed mid-fill,
   time running). The tank waits, then fills on from where it was. Task 6,
   `tst_simulation::cisternWaitsWithoutWater`.
5. **Time ticks while a part is being moved.** The move's preview stays, the
   readings keep to their parts, and the pours and arrows stay hidden until
   the drop. Task 10, `tst_simulating::tickDuringAMoveKeepsThePreview`.

---

### Task 1: The catalog: what the simulation reads

**Files:**
- Modify: `resources/catalog/parts.json`, `resources/catalog/fixtures.json`,
  `src/core/catalog.h`, `src/core/catalog.cpp`
- Test: `tests/core/tst_catalog.cpp`

**Interfaces:**
- Produces (`catalog.h`):

```cpp
enum class Valve : std::uint8_t { None, StartsClosed, StartsOpen };

struct PartType
{
    // ... existing fields ...
    // A handle the user turns, and where it starts; a manifold section's is on each outlet.
    Valve valve = Valve::None;
    bool oneWay = false;    // passes water only along its arrow: a check valve
    bool counts = false;    // counts the litres along its arrow: a meter
    double outletLoss = 0;  // ζ from "in" to an outlet with its valve open; manifold sections
};

struct FixtureType
{
    // ... existing fields ...
    double tank = 0; // L, a cistern's: a click refills this much, then its float valve shuts
};
```

- [ ] **Step 1: Write the tests in `tst_catalog`.**
  - `simulationDataMatchesSpec`: in `embeddedCatalog()`, `valve` is
    `StartsClosed` for `ball-valve`, `ball-valve-union`, `manifold-2`,
    `manifold-3`, `manifold-4`; `StartsOpen` for `motorized-valve`; `None`
    for every other part. `oneWay` is true only for `check-valve`, `counts`
    only for `meter`. `outletLoss` is 11 for the three manifolds and 0
    elsewhere. `tank` is 6 for `toilet-cistern` and 0 for the other fixtures.
  - `rejectsInvalidCatalog_data` gains rows, each with its one expected error
    word, made from the existing inline `fixture()` catalog: `"valve"` set to
    `"ajar"` (`valve`); `"oneWay": true` on a part without `"directional"`
    (`oneWay`); `"counts": true` without `"directional"` (`counts`);
    `"outletLoss": -1` (`outletLoss`); the fixture's `"tank": 0` (`tank`).
  - Every existing row keeps its one expected error: the new fields are
    optional.
- [ ] **Step 2: Stub:** add the fields, not loaded.
- [ ] **Step 3: Run `tst_catalog`:** `simulationDataMatchesSpec` and the new
  rows fail on their assertions; every other test passes.
- [ ] **Step 4: Implement.** The loader reads `"valve"` (`"closed"` or
  `"open"`, else `"%1: valve must be closed or open"`), `"oneWay"` and
  `"counts"` (each `"%1: <field> needs directional"` without
  `directional`), `"outletLoss"` (`"%1: outletLoss must be positive"` when
  present and not positive) and the fixture's `"tank"` (`"%1: tank must be
  positive"` when present and not positive). Add the values above to the
  JSON files.
- [ ] **Step 5: Run `tst_catalog`, `tst_catalogart`, then the full suite:**
  all pass.
- [ ] **Step 6: Commit** `F08: the catalog says which parts are valves, which
  count, the outlets' loss and the cistern's tank`.

### Task 2: Core: the nodal solver, ported

**Files:**
- Create: `src/core/nodalsolver.h`, `src/core/nodalsolver.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_core_test(tst_nodalsolver core/tst_nodalsolver.cpp)`)
- Test: `tests/core/tst_nodalsolver.cpp`

**Interfaces:**
- Produces (`nodalsolver.h`):

```cpp
inline constexpr int ReferenceNode = -1;
inline constexpr double Gmin = 1e-9; // from every node to the reference

struct Conductance
{
    int a = ReferenceNode;
    int b = ReferenceNode;
    double g = 0;
};

// Node potentials solving G·P = I for nodes 0..injected.size()-1, with Gmin from every node to
// the reference. A branch whose ends are the same node is ignored. injected[i] flows into node i.
[[nodiscard]] QList<double> solveNodes(const QList<Conductance> &branches,
                                       const QList<double> &injected);
```

- [ ] **Step 1: Port the tests.** Bring `tst_nodalsolver.cpp` over
  (`TestNodalSolver`) with real numbers: keep `dividerFromNortonSource`,
  `floatingNodesSitAtReference`, `branchWithinOneNodeIsIgnored` and
  `noNodes`, with `solveNodes` and `Conductance`; drop `phaseCarriesThrough`
  (water has no phase).
- [ ] **Step 2: Stub** `solveNodes` returning `QList<double>(injected.size())`.
- [ ] **Step 3: Run `tst_nodalsolver`:** the divider tests fail on their
  assertions.
- [ ] **Step 4: Port the code:** dense Gaussian elimination with partial
  pivoting, as the original, with `double` for `Complex`.
- [ ] **Step 5: Run `tst_nodalsolver`:** all pass.
- [ ] **Step 6: Commit** `F08: the nodal solver, ported with real numbers`.

### Task 3: Core: the hydraulic network solve

**Files:**
- Create: `src/core/hydraulics.h`, `src/core/hydraulics.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_core_test(tst_hydraulics core/tst_hydraulics.cpp)`)
- Test: `tests/core/tst_hydraulics.cpp`

**Interfaces:**
- Consumes: `solveNodes` (Task 2).
- Produces (`hydraulics.h`):

```cpp
inline constexpr int OpenAir = -1;          // the open air at 0 bar, where water leaves
inline constexpr double PartBore = 15;      // mm: every part's ζ refers to it (ADR 0013)
inline constexpr double PipeFriction = 0.03; // λ: smooth plastic at household flows
inline constexpr double PourDischarge = 0.6; // an open port's discharge coefficient
inline constexpr int MaxSolveRounds = 100;

enum class ElementKind : std::uint8_t {
    Loss,    // both ways
    OneWay,  // a Loss that passes water only from `from` to `to`: a check valve
    Reducer, // a Loss while open; holding, its set point behind its resistance at `to`
};

struct Element
{
    ElementKind kind = ElementKind::Loss;
    int from = OpenAir;
    int to = OpenAir;
    double resistance = 0; // bar per (L/min)², > 0
    double setPoint = 0;   // bar; Reducer only
};

struct Network
{
    int nodes = 0;
    QHash<int, double> sources; // node -> the bar held there: the risers
    QList<Element> elements;
};

struct Solution
{
    QList<double> pressures; // bar by node; 0 where no source reaches
    QList<double> flows;     // L/min by element, positive from `from` to `to`
    bool settled = false;    // false: MaxSolveRounds ran out, and the last round is kept
};

[[nodiscard]] Solution solveNetwork(const Network &network);
[[nodiscard]] double lossResistance(double zeta, double boreMm); // ζ·ρ/(2A²), bar per (L/min)²
[[nodiscard]] double pipeResistance(double lengthM, double innerMm);
[[nodiscard]] double threadBore(QStringView thread); // mm: "1/4" 8, "1/2" 15, "3/4" 20, else 15
```

- [ ] **Step 1: Write `tst_hydraulics`** (`TestHydraulics`). Pressures within
  1e-6 bar and flows within 1e-6 L/min of the hand values, and `settled`
  true, unless a test says otherwise. Node 0 is a source in each.
  - `resistancesFollowTheLaw`: `lossResistance(1, 15)` equals
    `500 / (3.6e14 * A * A)` with `A = π · 0.0075²`; `lossResistance(2, 15)`
    is twice that; `pipeResistance(8, 14.4)` equals
    `0.03 * 8 / 0.0144 * lossResistance(1, 14.4)`; `threadBore` gives 8, 15,
    20, and 15 for `"2"`.
  - `seriesLosses`: source 4; Loss 0→1 R 0.01; Loss 1→OpenAir R 0.03:
    flows 10 and 10, `pressures[1]` 3.
  - `parallelDraws`: as above with a second Loss 1→OpenAir R 0.03: the two
    orifices act as R 0.0075, so the total is `sqrt(4 / 0.0175)`, each takes
    half, and `pressures[1]` is `0.0075 * total²`; each draw is below the 10
    of `seriesLosses`.
  - `missingElementPassesNothing` (a closed valve is an element left out):
    source 4; Loss 0→1 R 0.01; nodes 2 and 3 joined by Loss R 0.01, node 3
    to OpenAir R 0.03, nothing joining 1 to 2: `pressures[1]` 4 (a dead end
    holds the riser's pressure), `pressures[2]` and `[3]` 0, every flow 0.
  - `oneWayPassesAlongIt`: `seriesLosses` with OneWay 0→1: flows 10.
  - `oneWayBackwardsBlocks`: OneWay 1→0 instead: every flow 0, `pressures[1]`
    0.
  - `reducerHoldsItsSetPoint`: source 4; Reducer 0→1 R 0.001 set 3; Loss
    1→OpenAir R 0.03: Q = `sqrt(3 / 0.031)` and `pressures[1]` =
    `3 − 0.001 · Q²` (the droop).
  - `reducerStaticReadsItsSetPoint`: source 4; Reducer 0→1 set 3; node 1 a
    dead end: `pressures[1]` 3, flow 0, `pressures[0]` 4.
  - `reducerBelowItsSetPointIsOpen`: source 2.5; Reducer 0→1 R 0.001 set 3;
    Loss 1→OpenAir R 0.03: Q = `sqrt(2.5 / 0.031)`, `pressures[1]` =
    `0.03 · Q²`.
  - `reducerPassesReverseFlowBelowItsSetPoint`: sources node 0 at 1.5 and
    node 2 at 2.5; Reducer 0→1 R 0.001 set 3; Loss 2→1 R 0.01: the reducer's
    flow is `−sqrt(1.0 / 0.011)`, `pressures[1]` = `1.5 + 0.001 · Q²`.
  - `reducerShutsWhenItsOutletIsAboveItsSetPoint`: sources node 0 at 4 and
    node 2 at 5; Reducer 0→1 set 3 R 0.001; Loss 2→1 R 0.01; Loss
    1→OpenAir R 0.03: the reducer's flow 0, `pressures[1]` = `5 · 0.03 /
    0.04`.
  - `reversedReducerBlocks`: source 4; Loss 0→2 R 0.001; Reducer 1→2 (its
    `to` faces the source) set 3 R 0.001; Loss 1→OpenAir R 0.03: the
    reducer's flow 0, `pressures[1]` 0. The same with Reducer 1→0 (its `to`
    the source node itself).
  - `cutOffReducerReadsZero`: source 4; nodes 1 and 2 with Reducer 1→2 set 3
    and Loss 2→OpenAir R 0.03, nothing joining 0 to 1: `pressures[1]` and
    `[2]` 0, flows 0, settled.
  - `noElements`: a network of 2 nodes, a source on node 0 and no elements:
    pressures {4, 0}, no flows, settled.
- [ ] **Step 2: Stub:** `solveNetwork` returns zero pressures and flows,
  unsettled; the three resistance functions return 0.
- [ ] **Step 3: Run `tst_hydraulics`:** every test but `noElements` fails on
  an assertion.
- [ ] **Step 4: Implement** the three formulas from Global Constraints, and
  `solveNetwork` as this iteration (Newton on the node equations, with each
  reducer's and one-way element's state settled round by round):

```
state: each element's flow Q (start 0); each OneWay open; each Reducer Open (Holding, Shut).
known nodes: the sources at their bar; OpenAir 0; each Holding reducer's `to` is NOT known: it
             is fed by a virtual source at setPoint through the reducer's resistance.
each round, up to MaxSolveRounds:
  for each element that conducts (a Loss; an open OneWay; an Open Reducer, from→to; a Holding
  Reducer, virtual source at setPoint → to):
      q = max(|Q|, MinFlow)        MinFlow = 1e-4 L/min
      g = 1 / (2 R q);  c = Q / 2  (so that Q ≈ g·Δp + c around the last flow)
      stamp g between its two ends and the current c from its upstream end to its downstream
      end; a known end (source, OpenAir, a virtual source) goes to the right-hand side
  each Holding reducer also draws its last Q out of its `from` node
  an element between two known pressures adds nothing; its flow comes straight from its law
  solve the unknown nodes with solveNodes (Gmin keeps cut-off nodes at 0)
  new flows: Q' = g·Δp + c for conducting elements; 0 for shut ones
  states:
      OneWay   open and Q' < 0 → closed;  closed and p(from) > p(to) → open
      Reducer  Open, Q' ≥ 0 and p(from) > setPoint → Holding
               Open, Q' < 0 and p(to) > setPoint → Shut
               Holding and Q' < 0 → Shut;  Holding and p(from) < setPoint → Open
               Shut and p(to) < setPoint → Open
  settled when no state changed and every |Q' − Q| ≤ FlowTolerance (1e-6 L/min); Q = Q'
```

  `MinFlow`, `FlowTolerance` and the starting flows are starting values:
  tune them if a test needs it, never the tests' expected values. Report the pressures and flows
  of the last round.
- [ ] **Step 5: Run `tst_hydraulics`:** all pass.
- [ ] **Step 6: Commit** `F08: the hydraulic network solve`.

### Task 4: One change per undo step

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`,
  `src/app/editcommands.cpp`
- Test: `tests/core/tst_project.cpp`, `tests/gui/tst_editcommands.cpp`

**Interfaces:**
- Produces (`project.h`):

```cpp
// Holds back Project::changed() until the outermost batch on the project ends, then emits it once
// if anything changed meanwhile.
class ChangeBatch
{
public:
    explicit ChangeBatch(Project &project);
    ~ChangeBatch();
    ChangeBatch(const ChangeBatch &) = delete;
    ChangeBatch &operator=(const ChangeBatch &) = delete;

private:
    Project &m_project;
};
```

  `Project` makes `ChangeBatch` a friend; each of its `emit changed()` goes
  through a private `notifyChanged()` that only records the change while a
  batch is open.

- [ ] **Step 1: Write the tests.**
  - `tst_project::batchEmitsChangedOnce`: with a `QSignalSpy` on `changed`,
    two `addPart` calls inside a `ChangeBatch` emit nothing until it ends,
    then once; nested batches emit once, when the outer one ends; a batch in
    which nothing changes emits nothing.
  - `tst_editcommands::multiStepUndoEmitsOneChange`: a cold line with a ball
    valve and a `manifold-3`, three pipes on its outlets to three fixtures;
    push `RemovePartCommand` for the section, then with a spy on `changed`,
    `stack.undo()` emits once and `stack.redo()` once. The same for
    `RemoveFixtureCommand` on a mixer with two pipes.
  - `tst_project::emitsChangedOncePerEdit` keeps its assertions.
- [ ] **Step 2: Stub** `ChangeBatch` with empty bodies.
- [ ] **Step 3: Run `tst_project` and `tst_editcommands`:** the new tests fail
  on their counts.
- [ ] **Step 4: Implement** the batch, and open a `const ChangeBatch
  batch(m_project);` at the start of every command's `undo()` and `redo()`
  in `editcommands.cpp`.
- [ ] **Step 5: Run the full suite:** all pass.
- [ ] **Step 6: Commit** `F08: one change per undo step`.

### Task 5: Core: the simulation's water, valves and fixtures

**Files:**
- Create: `src/core/simulation.h`, `src/core/simulation.cpp`
- Modify: `src/core/project.h`, `src/core/project.cpp` (joint ports),
  `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_core_test(tst_simulation core/tst_simulation.cpp)`)
- Test: `tests/core/tst_simulation.cpp`, `tests/core/tst_project.cpp`

**Interfaces:**
- Consumes: `solveNetwork`, `lossResistance`, `pipeResistance`,
  `threadBore`, `PartBore`, `PourDischarge` (Task 3); `Valve`, `oneWay`,
  `counts`, `outletLoss`, `tank` (Task 1).
- Produces: `Joint` gains `QString aPort, bPort; // the ports facing each
  other, by catalog name; a riser's is ""`. And `simulation.h`:

```cpp
inline constexpr double RiserPressure = 4;   // bar, by day, each riser (ADR 0014)
inline constexpr double MinShownFlow = 0.05; // L/min: a smaller flow shows as none

struct Pour
{
    QString id;      // the part
    QString port;    // its open port, by catalog name
    double flow = 0; // L/min out of it
    friend bool operator==(const Pour &, const Pour &) = default;
};

// The live water of a project (ADR 0023, 0024): valve and fixture settings, cistern tanks and
// meter counts by object id, kept after the object is removed so that an undo brings them back,
// and the latest solve. Solves after every Project::changed() and every setting that changes;
// meters and tanks move only with step().
class Simulation : public QObject
{
    Q_OBJECT
public:
    explicit Simulation(const Project &project, QObject *parent = nullptr);
    [[nodiscard]] double riserPressure(Line line) const;
    void setRiserPressure(Line line, double bar); // solves if it changes
    // Outlet 0 is the valve of a part whose type has one, n the valve on a manifold section's
    // outlet-<n>.
    [[nodiscard]] bool hasValve(QStringView id, int outlet = 0) const;
    [[nodiscard]] bool isOpen(QStringView id, int outlet = 0) const; // false without a valve
    bool setOpen(const QString &id, int outlet, bool open); // false if no such valve or unchanged
    [[nodiscard]] bool isOn(QStringView fixtureId) const; // running; a cistern while it fills
    // On flushes a full cistern; a cistern refuses anything else. False if unchanged, or not a
    // fixture of the project.
    bool setOn(const QString &fixtureId, bool on);
    [[nodiscard]] double tankLevel(QStringView fixtureId) const; // L, full until flushed; 0: no tank
    [[nodiscard]] double pressure(QStringView id, QStringView port) const; // bar; 0 if dry
    [[nodiscard]] double gaugeReading(QStringView gaugeId) const; // bar at its port; 0: not a gauge
    [[nodiscard]] double partFlow(QStringView id) const;          // L/min from "in" to "out"
    [[nodiscard]] double pipeFlow(QStringView pipeId) const;      // L/min from outlet to inlet
    [[nodiscard]] double fixtureFlow(QStringView fixtureId) const; // L/min out of it
    [[nodiscard]] QList<Pour> pours() const; // at least MinShownFlow; partIds() order, then ports'
    [[nodiscard]] double meterLitres(QStringView meterId) const;  // along its arrow; Task 6
    [[nodiscard]] double elapsed() const;                         // simulated s; Task 6
    [[nodiscard]] bool isSettled() const;                         // the latest solve's
    void step(double seconds);                                    // Task 6
signals:
    void solved();   // after every solve
    void advanced(); // after a step that didn't solve; Task 6

private:
    // ...
};
```

- [ ] **Step 1: Write `tst_project::jointsNameTheirPorts`:** a cold line with
  a ball valve, a flipped meter, a tee with a gauge, a `manifold-2`, a second
  `manifold-2` and a cap: the riser joint's ports are `""` and `in`; the
  joint under the ball valve `out` and `out` (the flipped meter's top);
  under the meter `in` and `in`; the side joint `side` and `in`; the drop
  `out` and `in`; the section joint and the end joint `out` and `in`.
- [ ] **Step 2: Write `tst_simulation`** (`TestSimulation`), each on a fresh
  `Project(embeddedCatalog())` and `Simulation`, building through the
  `Project` API. The test spells the resistances as formulas from Global
  Constraints (`zeta15(z)` = `lossResistance` written out, `pipeR(L, d)`,
  `orificeR(fixture)` = 1.96 / flow², `pourR(boreMm)`); pressures and flows
  within 1e-3 of the hand values.
  - `startingStates`: ball valves (both kinds) closed, the motorized valve
    open, a `manifold-3`'s outlets 1–3 closed; `hasValve` false for a
    meter, for a section's outlet 0 and its outlet 4; fixtures off; a cistern
    full (`tankLevel` 6) and off; `pours()` empty.
  - `bareRisersAreDry`: an empty project pours nothing; with only a cold
    line built, nothing pours from the hot riser.
  - `closedValveKeepsTheLineDry`: a ball valve and a meter under it (the
    joint between them fits): nothing pours while closed; `setOpen(valve, 0, true)` returns true and emits
    `solved` once, and the meter's bottom port pours
    `sqrt(4 / (zeta15(0.3) + zeta15(9) + pourR(20)))`; `setOpen` with the
    same value returns false and emits nothing.
  - `gaugesReadBeforeAndAfterTheReducer`: ball valve, tee with a `gauge-10`,
    reducer with a `gauge-10`, `manifold-3` with a cap. Closed: both gauges
    0. Open: the tee's gauge 4.0, the reducer's 3.0; `pours()` empty.
  - `fixtureFlowsThroughItsPipe`: the line of
    `gaugesReadBeforeAndAfterTheReducer` with a kitchen mixer whose cold
    inlet has a PPR 20 pipe of 8 m from outlet-1; open the valve, outlet 1
    and the mixer: its flow is `sqrt(3 / (zeta15(45) + zeta15(11) +
    pipeR(8, 14.4) + orificeR(mixer)))`, `pipeFlow` the same and positive;
    the reducer's gauge reads `3 − zeta15(45) · Q²`; nothing pours (the
    unpiped hot inlet doesn't).
  - `secondFixtureLowersTheFirst`: add a washbasin mixer on outlet 2 with a
    2 m pipe; with both open, the kitchen mixer's flow is below its flow
    alone.
  - `longThinPipeCutsTheFlow`: in `fixtureFlowsThroughItsPipe`, `updatePipe`
    to PEX 16 and 50 m lowers the flow to `sqrt(3 / (zeta15(45) +
    zeta15(11) + pipeR(50, 11.6) + orificeR(mixer)))`.
  - `openPortsPour`: each case on its own line, valves opened: a tee with
    nothing on its side port pours from `side`; sections with no cap pour
    from the last section's `out`; an opened outlet with no pipe pours from
    `outlet-<n>`; a reducer with an arrestor on its ¼″ side port (the joint
    no fitting can make, as `tst_project::jointNoFittingCanMake`) above a
    `manifold-2` with a cap pours from `side` exactly
    `sqrt(3 / (zeta15(45) + pourR(8)))`.
  - `backwardsPartsBlock`: a check valve fitted backwards (`flipped`) above an
    opened outlet blocks: nothing pours; a reducer fitted backwards blocks
    too; a strainer fitted backwards passes the same flow as forwards.
  - `meterFlowFollowsItsArrow`: with water running through a meter, its
    `partFlow` is positive; flipped, negative and the same size.
  - `backflowThroughAnOpenMixer`: both lines with a ball valve, a meter and a
    `manifold-2` with a cap, no check valve or reducer, a kitchen mixer piped
    on both sides; `setRiserPressure(Line::Cold, 1.5)`; everything open: the
    cold meter's `partFlow` and the cold pipe's `pipeFlow` are negative, and
    the hot pipe's flow equals the mixer's flow minus the cold pipe's (water
    is conserved). With the mixer off, every flow is 0. With a check valve on
    the cold line, the cold flow is 0 and the mixer runs on hot.
  - `stateSurvivesRemoveAndUndo`: open a ball valve and turn a mixer on;
    remove the valve with `removePart` and add it back with its old id and
    spot; remove and add back the mixer: both are as they were. A part added
    afresh (a new id) starts closed.
  - `closingTheMainValveEmptiesTheLine`: with water running through the
    reducer to the mixer, close the ball valve: both gauges read 0, the
    mixer's flow 0, nothing pours, `isSettled()`.
  - `solvesOncePerChange`: a spy on `solved`: one `addPart` → 1; a
    `ChangeBatch` with three edits → 1; `setOn` on a mixer → 1.
- [ ] **Step 3: Stub:** `Joint` gains the fields, unset; `Simulation` with
  every getter returning 0, false or empty and no solve.
- [ ] **Step 4: Run `tst_project` and `tst_simulation`:** the new tests fail
  on their assertions (`startingStates`' "off" and "empty" checks may pass;
  its valve checks fail).
- [ ] **Step 5: Implement.** `makeJoint` copies the place's two ports.
  `Simulation` stores what was set (`m_open` by valve key, `m_on`, `m_level`,
  `m_litres` by id); a missing entry means the starting state, so a new object
  starts right and a removed one keeps its state for an undo. It connects to
  `Project::changed` and re-solves after it and after every setting that
  changes, then emits `solved()`. Each solve builds a `Network` by these
  rules, then reads the results back:
  - **Nodes** are the ports of placed parts and fixtures, by id and port
    name. A joint that fits merges its two ports into one node (fittings add
    no loss); a part's `side` port is the same node as its `out` port if the
    type has a set point (the reducer's gauge port reads after it), else as
    its `in` port. A mixer that is on merges its two inlets into one node.
  - **The risers:** a line's riser is a source of `riserPressure(line)` only
    when a joint has it as side `a`; with nothing on the line it is not in
    the network, so a bare riser never pours. Its node is the joint's other
    port when the joint fits; otherwise the riser feeds nothing.
  - **Line parts:** a part with a closed valve has no element; a `oneWay`
    part a OneWay element from `in` to `out`; a part with a set point a
    Reducer with its `setPoint`; any other a Loss; each with
    `lossResistance(loss, PartBore)`.
  - **Manifold sections:** a Loss from `in` to `out` with
    `lossResistance(loss, PartBore)`, and from `in` to each `outlet-<n>`
    whose valve is open, a Loss with `lossResistance(outletLoss, PartBore)`.
  - **Pipes:** a Loss from the outlet's node to the inlet's node with
    `pipeResistance(length, outerDiameter − 2·wall)`.
  - **Fixtures** that are on: a Loss from the inlet (a mixer's merged inlets)
    to `OpenAir` with R = `minPressure / flow²`. An inlet with no pipe is
    just a node: it never pours.
  - **Open ports pour:** every port of a placed part that no fitting joint and
    no pipe joins to anything gets a Loss to `OpenAir` with
    `lossResistance(1 / PourDischarge², threadBore(thread))`. One no water
    reaches carries nothing, so this needs no further cases.
  - **Results:** `pressure` is its node's, clamped at 0; `gaugeReading` the
    gauge's `in` node; `partFlow` its element's flow from `in` to `out` (0
    for a closed valve); `pipeFlow` its element's; `fixtureFlow` its
    orifice's; `pours()` the pour elements with flow ≥ `MinShownFlow`.
- [ ] **Step 6: Run `tst_simulation`, `tst_project`, then the full suite:**
  all pass.
- [ ] **Step 7: Commit** `F08: the simulation's water, valves and fixtures`.

### Task 6: Core: time, meters and the cistern

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_simulation.cpp`

**Interfaces:**
- Consumes and fills in: `Simulation::step`, `meterLitres`, `elapsed`,
  `advanced` (Task 5).

- [ ] **Step 1: Write the tests** in `tst_simulation`, with the kitchen mixer
  line of `fixtureFlowsThroughItsPipe` plus a meter above the reducer
  (flow F) and a toilet cistern piped from outlet 2 (1.5 m PPR) where named:
  - `metersCountWithTime`: `step(60)`: the meter reads F (L/min × 1 min)
    within 1e-6, `elapsed()` 60, `advanced` emitted once and `solved` not.
  - `flippedMeterCountsDown`: after `metersCountWithTime`, flip the meter
    (`updatePart`) and `step(60)`: it reads 0 within 1e-6, and after
    another `step(60)` −F.
  - `stepIsTheSameAtEverySpeed`: `step(60)` on one simulation and 1200 ×
    `step(0.05)` on another of the same unit give the same litres within
    1e-6.
  - `cisternFillsAndStops`: with only the cistern drawing (flow C, worked
    out as in Task 5), `setOn(cistern, true)` returns true, `isOn` true,
    `tankLevel` 0; `step(6 / C · 60 + 10)` leaves `tankLevel` 6, `isOn`
    false, `fixtureFlow` 0, the meter at exactly 6 L within 1e-6 (the fill
    stopped at its moment), and `solved` emitted once by the step.
  - `cisternClickWhileFillingDoesNothing`: after a flush and `step(5)`,
    `setOn(cistern, true)` and `setOn(cistern, false)` return false and the
    level is unchanged.
  - `cisternWaitsWithoutWater`: flush, `step(10)` (level a = C · 10 / 60);
    close outlet 2, `step(30)`: still a; open it, `step(10)`: 2a.
  - `pausedNothingCounts`: with water running and no `step`, the meter and
    `elapsed()` stay 0.
- [ ] **Step 2: Run them:** each fails on its assertion (the stub counts
  nothing).
- [ ] **Step 3: Implement `step`** in Electricity's shape: while time is
  left, take the moment as the smaller of what's left and the time until the
  first filling cistern with flow is full; add `flow · moment / 60` to every
  meter's litres (its `partFlow`) and every filling cistern's level; when a
  cistern reaches its tank, set it full and off and solve. Emit `advanced()`
  if the step solved nothing.
- [ ] **Step 4: Run `tst_simulation`, then the full suite:** all pass.
- [ ] **Step 5: Commit** `F08: time, meters and the cistern`.

### Task 7: The pictures: handles, needles, buttons and readings

**Files:**
- Create: `src/app/readings.h`, `src/app/readings.cpp`,
  `tests/gui/tst_simulating.cpp`
- Modify: `src/app/sceneitems.h`, `src/app/sceneitems.cpp`,
  `src/app/svgpixmap.h`, `src/app/svgpixmap.cpp`, `src/app/language.h`,
  `src/app/language.cpp`, `src/app/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_gui_test(tst_simulating gui/tst_simulating.cpp gui/editorhelpers.cpp
  gui/testsettings.cpp gui/menuclicks.cpp)`), `translations/*.ts`

**Interfaces:**
- Produces:

```cpp
// svgpixmap.h: the picture's SVG with the transform of each named element set as given (its own
// is replaced); empty if the file can't be read.
[[nodiscard]] QByteArray svgWithTransforms(const QString &path,
                                           const QHash<QString, QString> &transforms);

// language.h: numbers in the language's format: ru and kk with a decimal comma, en with a point.
[[nodiscard]] QLocale languageLocale(Language language);

// readings.h: one decimal, the current language's number format, no group separators.
[[nodiscard]] QString pressureText(double bar);          // "3.0 bar"
[[nodiscard]] QString flowText(double litresPerMinute);  // "8.9 L/min"
[[nodiscard]] QString litresText(double litres);         // "12.4 L"

// sceneitems.h
class TextItem // gains:
    void setColor(const QColor &color); // an invalid colour: the palette's Text colour

class PartItem // gains:
    static constexpr int ReadingPixelSize = 22;
    static constexpr qreal ReadingGap = 4;    // mm, between the picture and its reading
    static constexpr qreal HandleTarget = 18; // mm, the least width and height a handle takes clicks
    // 0 is the picture's "handle", n its "handle-<n>"; -1 if the point takes no handle's click.
    [[nodiscard]] int handleAt(QPointF itemPos) const;
    [[nodiscard]] QRectF handleTarget(int handle) const; // item coordinates; empty if none
    void setValveClosed(int handle, bool closed); // drawn a quarter turn round
    [[nodiscard]] bool isValveClosed(int handle) const;
    void setNeedle(double fraction); // 0 at zero, 1 at full scale; clamped to 0..1
    [[nodiscard]] double needle() const;
    void setButton(std::optional<bool> on); // a fixture's on/off button; nullopt: none
    [[nodiscard]] std::optional<bool> button() const;
    [[nodiscard]] QRectF buttonTarget() const; // item coordinates; empty without a button
    // Right of the picture, centred on its height, or under it, centred; "" hides it.
    void setReading(const QString &text, bool below);
    [[nodiscard]] const TextItem *readingItem() const;
```

- [ ] **Step 1: Write the tests** in `tst_simulating` (`TestSimulating`; its
  `initTestCase`, `init` and `cleanup` as `tst_piping`'s, with a
  `MainWindow` and `TestSettings`):
  - `closedHandleTurnsAQuarter`: `svgWithTransforms` of `ball-valve.svg` with
    `handle` → `rotate(90 22 25.5)` renders; its handle's mapped bounds
    (`transformForElement` applied to `boundsOnElement`) have the original
    width and height swapped about the same centre. A `PartItem` of the ball
    valve: `isValveClosed(0)` false; `setValveClosed(0, true)` makes it true.
  - `handleTargetsAreLargeEnough`: on `manifold-3.svg`, `handleTarget(1..3)`
    are at least 18 × 18 mm, inside the picture, and don't overlap one
    another; `handleAt` at each target's centre gives 1, 2, 3, and at the
    bar's middle −1. On `ball-valve.svg`, `handleAt` at (22, 25.5) is 0 and
    at the top thread (22, 6) −1. A part without handles (meter) gives −1
    everywhere.
  - `needleTurnsToTheReading`: a gauge's `PartItem`: `setNeedle(0.5)` then
    `needle()` 0.5; `setNeedle(1.7)` gives 1, `setNeedle(-1)` 0; the needle
    element of the rendered SVG at 0.5 is rotated 135° from zero (its mapped
    bounds' centre lies on the vertical through the pivot (51, 30), above it).
  - `buttonSitsClearOfTheInlets`: for every fixture type, `setButton(false)`
    then `buttonTarget()` is a circle's square of radius 12 mm centred at
    (width − 12, height − 12), and no inlet's port position lies within it;
    the fixture's centre is outside it.
  - `readingsFollowLanguage`: `pressureText(3)` is `3.0 bar` in English,
    `3,0 бар` in Russian and `3,0 бар` in Kazakh (switching with
    `chooseLanguage`); `flowText(8.85)` `8.9 L/min`; `litresText(-8.84)`
    `-8.8 L`; `litresText(1234.5)` `1234.5 L`.
  - `readingPlacement`: `setReading(u"3.0 bar"_s, false)` puts the reading's
    left edge 4 mm right of the picture, centred on its height; with `below`
    true, its top 4 mm under the picture, centred.
- [ ] **Step 2: Stub** the new functions with empty or default results.
- [ ] **Step 3: Run `tst_simulating`:** each new test fails on an assertion.
- [ ] **Step 4: Implement.**
  - `svgWithTransforms` reads the file and sets each named element's
    `transform` attribute on its opening tag (a regular expression over
    `<g id="NAME"` with an optional ` transform="…"`).
  - `PartItem` keeps its closed handles and needle; when any is set it
    renders from its own `QSvgRenderer` built from `svgWithTransforms`, else
    from `svgRenderer(path)` as now, and drops its cached image on a change.
    A closed handle is `rotate(90 cx cy)` about the centre of its element's
    mapped bounds. The needle's angle is the picture's own `rotate(a cx cy)`
    plus 270° × fraction, about the same centre. The button is painted over
    the picture with the colours in Global Constraints. The reading is a
    child `TextItem` of `ReadingPixelSize`.
  - `languageLocale`: ru `QLocale(QLocale::Russian, QLocale::Russia)`, kk
    `QLocale(QLocale::Kazakh, QLocale::Kazakhstan)`, en
    `QLocale(QLocale::English, QLocale::UnitedStates)`.
  - `readings.cpp` translates `%1 bar`, `%1 L/min` and `%1 L` in the context
    `Readings`; run `update_translations` and fill ru and kk from the table.
- [ ] **Step 5: Run `tst_simulating`, `tst_catalogart`, then the full
  suite** (with `translations_complete`): all pass.
- [ ] **Step 6: Commit** `F08: pictures with handles, needles, buttons and
  readings`.

### Task 8: The board shows the water

**Files:**
- Modify: `src/app/editorscene.h`, `src/app/editorscene.cpp`,
  `src/app/sceneitems.h`, `src/app/sceneitems.cpp` (`PipeItem`),
  `src/app/mainwindow.h`, `src/app/mainwindow.cpp`
- Test: `tests/gui/tst_simulating.cpp`

**Interfaces:**
- Consumes: `Simulation` (Tasks 5–6), the `PartItem` additions and readings
  (Task 7).
- Produces:

```cpp
// mainwindow.h
[[nodiscard]] Simulation &simulation();

// editorscene.h
EditorScene(Project &project, Editor &editor, Simulation &simulation, QObject *parent = nullptr);
void setFlowArrowsShown(bool shown);
[[nodiscard]] bool flowArrowsShown() const; // true at first

// sceneitems.h, PipeItem gains:
static constexpr qreal ArrowSpacing = 80; // mm along the route
static constexpr qreal ArrowLength = 8;   // mm
void setFlow(double litresPerMinute);     // positive from the outlet to the inlet
[[nodiscard]] double flow() const;
void setArrowsShown(bool shown);
[[nodiscard]] bool arrowsShown() const;
[[nodiscard]] int arrowCount() const; // drawn now: 0 if hidden or under MinShownFlow
```

- [ ] **Step 1: Write the tests** in `tst_simulating`, setting the water
  through `window->simulation()` (clicks come in Task 9):
  - `handlesShowTheValves`: a ball valve, a motorized valve and a `manifold-3`
    placed: the ball valve's item shows handle 0 closed, the motorized
    valve's open, the section's handles 1–3 closed; after
    `setOpen(valve, 0, true)` and `setOpen(section, 2, true)`, those are
    drawn open.
  - `gaugeShowsItsReading`: the line of `tst_simulation`'s
    `gaugesReadBeforeAndAfterTheReducer` with the valve open: the reducer's
    gauge item's `needle()` is 0.3 (3 of 10) and its reading `3.0 bar`; the
    tee's `0.4` and `4.0 bar`. A `gauge-6` on a 7.5 bar riser (set with
    `setRiserPressure`) shows needle 1 and `6.0 bar`. At the default view
    `PartItem::ReadingPixelSize * canvas->transform().m11() >= 11`.
    Screenshot `gauges`.
  - `meterAndFixtureShowTheirFlow`: the kitchen mixer line running: the
    meter's reading is `litresText(simulation.meterLitres(meter))`, right of
    the meter; the mixer's reading is `flowText` of its
    flow, under it, fully visible in the default view (`fullyVisible`); its
    button is on. With the mixer off, it has no reading and its button is
    off.
  - `poursShowInRed`: an opened outlet with no pipe: a scene item
    `pour:<section>/outlet-<n>` shows `flowText` of the pour, its top-left 4
    mm right of and below the port; closing the outlet removes it.
    Screenshot `pour`.
  - `arrowsShowTheFlow`: the mixer's pipe while running has `flow()` > 0 and
    `arrowCount()` ≥ 1; off, 0 arrows; in `backflowThroughAnOpenMixer`'s unit
    the cold pipe's `flow()` is negative. `setFlowArrowsShown(false)` leaves
    every pipe with 0 arrows and its flow unchanged.
  - `waterFollowsUndo`: delete the running mixer's pipe through the editor:
    its fixture reading goes; Ctrl+Z brings it back.
  - `wholeUnitInBothThemes`: the tutorial unit's two lines (as ADR 0014
    lists them, built through the editor) with all six fixtures piped,
    every valve opened and the mixers running: screenshots `running-dark`
    and `running-light`.
- [ ] **Step 2: Wire it:** `MainWindow` creates the `Simulation` right after
  the project and passes it to the scene; `~MainWindow` deletes it after the
  scene. Stub the scene's water as nothing shown, and `PipeItem`'s
  additions.
- [ ] **Step 3: Run `tst_simulating`:** the new tests fail on their
  assertions.
- [ ] **Step 4: Implement** a private `EditorScene::showWater()` that sets
  every part item's handles (types with a `valve`: handle 0 for a line
  valve, 1..n for a section's outlets), needle (gauges: reading ÷ `scale`)
  and reading (gauges: `pressureText` of `min(reading, scale)`; meters:
  `litresText`), every fixture item's button (`isOn`) and reading
  (`flowText` under it while its flow ≥ `MinShownFlow`), every pipe's flow
  and arrows, and one red `TextItem` per pour. It runs at the end of
  `sync()` and on `Simulation::solved` and `advanced`. Pours and arrows hide
  with the joints and pipes while a part is dragged or lifted. `PipeItem`
  paints a chevron of `ArrowLength` every `ArrowSpacing` along its route from
  40 mm, pointing with the flow, in the palette's Text colour.
- [ ] **Step 5: Run `tst_simulating`, then the full suite:** all pass. Look
  at the screenshots: handles, needles, readings beside the gauges and
  meters, the readings under the fixtures, a red pour, arrows on the pipes,
  readable on both themes.
- [ ] **Step 6: Commit** `F08: the board shows the water`.

### Task 9: Clicks on handles and buttons, through the gate

**Files:**
- Modify: `src/core/useraction.h`, `src/app/editor.h`,
  `src/app/editorscene.h`, `src/app/editorscene.cpp`
- Test: `tests/gui/tst_simulating.cpp`, `tests/gui/tst_gate.cpp`

**Interfaces:**
- Produces (`useraction.h`): `Kind` gains `SetValve` and `SwitchFixture`
  (before `Undo`); `UserAction` gains

```cpp
int outlet = 0;  // SetValve: 0 the part's own valve, n a manifold section's outlet-<n>
bool on = false; // SetValve: to open it; SwitchFixture: to turn it on
```

  `Editor::allowed(const UserAction &)` moves to `public`, with the comment
  "Asks the gate; on a refusal emits its text and returns false. The scene
  asks it for valve and fixture clicks, which are not edits."

- [ ] **Step 1: Change the approved test:** in `tst_gate::viewingNeverAsks`,
  the click `centreOf(valve)` becomes a click on the ball valve's top thread,
  `at(project.partRect(valve).topLeft() + QPointF(22, 6))`; every assertion
  stays (owner, 2026-12-11).
- [ ] **Step 2: Write the tests** in `tst_simulating` (clicks with
  `QTest::mouseClick` on the canvas at a handle's or button's target
  centre, mapped to the viewport):
  - `clickOnHandleOpensAndCloses`: a click on a ball valve's handle opens it
    and selects the part; a second click closes it. The same on a manifold's
    outlet 2 (only outlet 2 changes) and on the motorized valve's knob
    (open → closed).
  - `clickOnBodySelectsWithoutSwitching`: a click on the ball valve's top
    thread selects it and leaves it closed.
  - `dragFromHandleMovesWithoutSwitching`: a drag from a ball valve's handle
    to below the next part moves the part and leaves it closed.
  - `doubleClickOnHandleSwitchesTwice`: a double click on a closed handle
    leaves it closed.
  - `clickOnButtonSwitchesTheFixture`: a click on a kitchen mixer's button
    turns it on and selects it; a second turns it off; a click on its middle
    only selects it.
  - `clickFlushesTheCistern`: a click on a full cistern's button flushes it
    (`isOn`, `tankLevel` below 6); a second click while it fills changes
    nothing and asks no gate.
  - `pipeToolClicksDoNotSwitch`: with the Pipe tool on, clicks on a handle and
    a button change nothing.
  - `clicksAreNotEdits`: after opening a valve and switching a mixer, the undo
    stack is empty; an undo of an earlier edit leaves the valve open.
  - `refusedClickChangesNothing`: with a gate answering "Not now." (as
    `tst_gate`'s), a click on a handle and one on a button change nothing,
    the status bar shows "Not now.", and the part is selected. The gate was
    asked `SetValve` with the part's id, outlet 0 and `on` true, then
    `SwitchFixture` with the mixer's id and `on` true.
  - `undoBringsBackAnOpenValve`: open a ball valve by a click, delete it
    (Delete), Ctrl+Z: it is drawn open and the line under it has water.
  - `wholeUnitSwitchesWithoutLag`: on `wholeUnitInBothThemes`' unit, each
    click on a handle or a button, through to the redrawn board, takes under
    150 ms (`QElapsedTimer`).
- [ ] **Step 3: Run `tst_simulating` and `tst_gate`:** the new tests fail on
  their assertions; `viewingNeverAsks` passes.
- [ ] **Step 4: Implement** in Electricity's shape: a left press on a part
  whose item's `handleAt` is n ≥ 0 with `hasValve(id, n)`, or on a fixture
  inside its `buttonTarget`, also records the switch; the release, if the
  press didn't lift, asks `m_editor.allowed` with `SetValve` (`on` = not
  open) or `SwitchFixture` (`on` = not on; for a cistern only when it is
  full, otherwise nothing is asked or done), and then calls
  `setOpen`/`setOn`. A lift, Esc or a cancelled move drops the recorded
  switch. The press still selects, as now.
- [ ] **Step 5: Run `tst_simulating`, `tst_gate`, `tst_editing`, `tst_piping`,
  then the full suite:** all pass.
- [ ] **Step 6: Commit** `F08: handles and buttons switch, through the gate`.

### Task 10: The Simulation toolbar and the flow arrows' toggle

**Files:**
- Create: `resources/svg/ui/pause.svg` (original, SPDX header, readable at
  20 px on both themes)
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`,
  `src/app/settings.h`, `src/app/settings.cpp`, `src/app/CMakeLists.txt`
  (the icon), `translations/*.ts`
- Test: `tests/gui/tst_simulating.cpp`

**Interfaces:**
- Produces (`settings.h`):

```cpp
bool savedFlowArrows(); // true when unset
void saveFlowArrows(bool shown);
```

- [ ] **Step 1: Write the tests** in `tst_simulating`:
  - `toolbarHasTheTimeControls`: `simulationToolBar` exists, is not movable,
    and sits in the same row as `mainToolBar` (`toolBarArea` top, no
    toolbar break, the same `y()`); it holds `timeLabel`, `pauseAction`,
    `speed1Action`, `speed10Action`, `speed60Action` in that order, checkable
    and exclusive, with `speed1Action` checked and `simulationTimer` active
    at 50 ms; the speeds' texts are `×1`, `×10`, `×60`.
  - `pauseStopsTime`: clicking Pause stops `simulationTimer` and
    `elapsed()` stays put over 300 ms; while paused, a click that opens a
    line's ball valve shows its gauge's reading at once; clicking ×60 starts
    the timer, and within a QTRY of 5 s `elapsed()` passes 60.
  - `flowArrowsToggleAndPersist`: `flowArrowsAction` in the View menu,
    checked; unchecking it hides every pipe's arrows and saves false; a new
    `MainWindow` starts with it unchecked and arrows hidden.
  - `toolbarFollowsLanguage`: in Russian the label reads `Время` and Pause
    `Пауза`, the toolbar's title `Моделирование`; in Kazakh `Уақыт`,
    `Үзіліс`, `Модельдеу`.
  - `tickDuringAMoveKeepsThePreview`: with ×60 running and a mixer drawing,
    press on a ball valve's body and move past the start distance; across
    several timer ticks the part stays lifted where the cursor is, the
    pipes, pours and arrows stay hidden, and the readings stay on their
    parts; the release completes the move.
  - `tst_canvas::defaultViewIsReadable` passes unchanged with the new
    toolbar.
- [ ] **Step 2: Run them:** each fails on its assertion.
- [ ] **Step 3: Implement.** The toolbar as Electricity's time controls
  (a `QActionGroup`; the timer runs while the speed is above 0 and calls
  `simulation().step(0.05 * speed)`), added after `mainToolBar` with
  `addToolBar`; `flowArrowsAction` toggles `EditorScene::setFlowArrowsShown`
  and `Settings::saveFlowArrows`, starting from `savedFlowArrows()`. Texts
  from the table; run `update_translations` and fill ru and kk.
- [ ] **Step 4: Run `tst_simulating`, `tst_canvas`, `tst_piping`, then the
  full suite:** all pass. Screenshot `toolbars` at the default view; look at
  it.
- [ ] **Step 5: Commit** `F08: the Simulation toolbar and the flow arrows'
  toggle`.

### Task 11: Acceptance: the scenario, ADRs 0023 and 0024, the roadmap, smoke test and gates

**Files:**
- Create: `docs/adr/0023-hydraulic-simulation-engine.md`,
  `docs/adr/0024-live-state-beside-the-design.md`
- Modify: `docs/adr/README.md`, `docs/roadmap.md`
- Test: `tests/gui/tst_simulating.cpp`

- [ ] **Step 1: Write `tst_simulating::scenario`,** the design's six steps,
  driven by the UI, starting with a click on Pause: the line placed through
  the editor
  (`window->findChild<Editor *>()->place`) top to bottom: ball valve,
  meter, check valve, tee with a `gauge-10`, reducer with a `gauge-10`,
  `manifold-3` and a cap; a kitchen mixer dropped from the palette; its
  cold pipe drawn with the Pipe tool from outlet 1; clicks on the handles and
  the button; ×60 and Pause on the toolbar for time; Edit → Flip for the
  meter; a click on outlet 2's handle. Assert:
  1. both gauges read 0 and the mixer's button is off;
  2. the valve is open, the tee's gauge reads `4.0 bar`, the reducer's
     `3.0 bar`;
  3. the mixer's flow is the hand value of `tst_simulation`'s
     `fixtureFlowsThroughItsPipe` (with the meter's and check valve's ζ
     upstream not changing it while the reducer holds), within 1e-3, and its
     pipe's arrows point down (`flow()` > 0);
  4. from the meter's litres m0 and `elapsed()` e0, ×60 until `elapsed()` ≥
     e0 + 60, then Pause: the meter has gone up by the mixer's flow ×
     (`elapsed()` − e0) / 60 within 1e-3;
  5. after selecting the meter, Edit → Flip and another such run, the meter
     has gone down by the flow × that run's time;
  6. outlet 2 opened with no pipe pours (its red item shows) and the meter's
     `partFlow` grows.

  Screenshots `scenario-1-built` to `scenario-6-pour`, plus `cistern-filling`
  and the gauges' readings in `ru` and `kk`.
- [ ] **Step 2: Run it.** It should pass on the code of Tasks 1–10. If it
  fails, the code is wrong: find the cause with
  superpowers:systematic-debugging and fix the code, not the test.
- [ ] **Step 3: Write ADR 0023, "Hydraulic simulation engine",** in the
  template's form, standing on its own: the network (ports as nodes, fitting
  joints merging them, the side port's node, the risers as sources only with
  something on them), the element laws and their numbers (ζ at 15 mm, the
  outlet's ζ 11 and why not 61, pipes with λ 0.03 and inner diameters,
  fixtures as orifices giving their design flow at 1.96 bar, pours with Cd
  0.6 at the thread's bore), the check valve, the reducer (holding as its set
  point behind its droop, open below it, passing reverse flow below it,
  shut above it, a backwards one blocking), height ignored, cut-off
  stretches at 0 bar (trapped pressure left to F12), the iteration and its
  cap, time jumping to a cistern's full moment. Rejected: path tracing,
  EPANET, a full transient, an ideal reducer with no droop (a second fixture
  would not lower the first's flow, which the product design asks for).
  Amends ADR 0013 (the new catalog fields).
- [ ] **Step 4: Write ADR 0024, "Live state beside the design":** state by
  object id in `Simulation`, not in `Project` (undo commands copy parts
  whole), missing entries as the starting state, kept after removal for an
  undo, never undoable, not saved (F10 stores the design); the starting
  states; valve and fixture clicks asking the gate with `SetValve` and
  `SwitchFixture`, the time controls not; one change per undo step
  (`ChangeBatch`); the Simulation toolbar in the same row; readings always
  shown, the arrows' toggle remembered. It amends ADRs 0017, 0018 and 0022.
  Add both rows to `docs/adr/README.md`, and "amended by 0023" or "0024" to
  the rows of 0013, 0017, 0018 and 0022.
- [ ] **Step 5: Update the roadmap:** F08's entry gets its design and plan
  links, as F07's has; F09's entry gains "From F08: open ports already pour;
  F09 adds their puddle as for any leak."; F13's gains "From F08: on the
  tutorial unit both gauges sit after the reducers and read 3 bar; '4 and 3
  bar' needs a gauge before the reducer."; F08's status ☑.
- [ ] **Step 6: Smoke-test the real binary:** `cmake --build build`, then
  `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3;
  import -window root build/screenshots/app-f08.png; kill $!'`. Look at it:
  both toolbars in one row, ×1 checked. With `xdotool` in the same session,
  drop a ball valve, click its handle and check `app-f08-open.png`.
- [ ] **Step 7: Run the gates:** `scripts/quality_gates.sh`,
  `grep -rnP '(?<!\w)u""(?!_s)' src tests` (prints nothing), and the full
  `ctest --test-dir build --output-on-failure`. All green. Look at every
  `f08-*` screenshot once more.
- [ ] **Step 8: Commit** `F08: scenario test, ADRs 0023 and 0024; mark F08
  done`.
