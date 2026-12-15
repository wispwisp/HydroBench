# F11 Riser Events, Water Hammer and Clogging Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the risers' pressure can rise at night and drop by day, a fast
closer knocks the line when it shuts, and riser dirt clogs the first mesh it
reaches. The user turns the events on from a Risers toolbar, sees the knock
as a hint and a gauge jump, and cleans the strainer from its menu.

**Architecture:** everything that decides lives in `Simulation`
(`hydrocore`), beside F08's valves and F09's faults:
- The riser events change the effective riser pressures the network's
  sources use.
- The knock is worked out inside `setOn` when a fast closer shuts. It reads
  the pipe flows before the shut and the pressures after it, then damages
  parts through F09's damage map.
- The dirt is kept by part id. A mesh's loss is its ζ over its open share
  squared, and the time step ends at each 10% step of the mesh, as it ends
  where a cistern gets full.

The app adds a Risers toolbar ported from Electricity's surge button and
supply readout, the knock's hint and a 1 s gauge jump in `EditorScene`, the
strainer's "Clean strainer" menu item, and the new conditions' texts.

Order:
1. Catalog: which fixtures close fast, which part softens a knock, which parts have a mesh.
2. Core: riser events and backflow.
3. Core: the water hammer.
4. Core: clogging.
5. App: the Risers toolbar (ported).
6. App: the knock's hint and the gauge jump.
7. App: Clean strainer and the clogged messages.
8. Acceptance: the scenario, ADR 0027, the roadmap, smoke test and gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg,
Test, LinguistTools), Qt Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-15-f11-riser-events-water-hammer-clogging-design.md`
  (approved on 2026-12-15). Read it first: every task argues from it.
- `docs/roadmap.md`, section F11.
- ADRs 0006, 0007, 0008, 0011, 0012, 0013, 0018, 0023 (the solve, time),
  0024 (live state, the Simulation toolbar), 0025 (damage, conditions).
- The port's source (Task 5): in `electricity/src/app/mainwindow.cpp`, the
  surge action, its `triggered` handler and `updateSupply()`; in
  `electricity/tests/gui/tst_relaying.cpp`, `simulationToolBarHoldsTimeAndSurge`,
  `surgeButtonRaisesSupplyForTenSeconds`, `newDuringSurgeResetsTheToolbar`
  and `readoutFollowsLanguageDuringSurge`; in
  `electricity/tests/gui/tst_gate.cpp`, `surgeAsks`. Read them; never link
  to `electricity/` from HydroBench files. The surge's timer is not ported:
  the owner chose on-until-off.

## Global Constraints

- **Layers:** the events, the knock, the dirt, the conditions and the new
  catalog fields live in `hydrocore` (Qt Core only, ADR 0006). The toolbar,
  the hint, the gauge jump, the menu item and every text live in
  `hydrobench_lib`.
- **Red/green TDD (CLAUDE.md):**
  - Write each test first, run it, and see it fail *on its assertion*. A
    compile error is not red. A new function first gets a stub that
    compiles and returns an empty or default value.
  - Ported code goes in test first too (ADR 0007).
  - Expected values in core tests are worked out by hand from the laws
    below (the test file's own helper formulas), never read back from the
    code under test.
  - Never delete, skip or weaken a test, or change its expected values, to
    make it pass. If any existing test fails, the code is wrong: stop and
    report.
- **Existing tests: no expected value changes.** Known pins F11 must keep:
  - `tst_simulating::toolbarHasTheTimeControls`: the Simulation toolbar has
    exactly its five actions, so the riser controls are on `riserToolBar`.
  - `tst_editing`: a meter's right-click menu is exactly Flip and Delete, so
    only a `Mesh::Cleanable` part gets "Clean strainer".
  - `tst_protecting::scenarioWithoutASensorWaterPilesUp`: about 275 L
    through its meter in five minutes, under the first 300 L step.
  - `tst_simulation::everySolveKeepsTheLaws`: random fixtures now knock and
    meshes clog; every solve still keeps ADR 0023's laws, and `solves >= 400`.
  - `tst_canvas`: the default view keeps at least 0.52 px per mm, so the
    Risers toolbar stays in the same row.

  If an existing test turns out to pin something F11 changes, stop and ask.
- **MSVC rules (`docs/windows-ci.md`):** the container has only GCC and
  Clang, so these breaks show only after a push:
  - No raw `u"…"` literal where a `QStringView` is expected, and never an
    empty raw `u""`. Use `u"…"_s` or `QStringLiteral("…")`. Before the last
    commit, `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
  - Never split a `u"…"_s` literal across lines (C3688); hoist a long one
    into a named `QString`.
  - No local that hides a data member (C4458); `-Wshadow` reports most.
  - No `qFatal()` at the end of a non-void helper, no Windows-only `QSKIP`
    (C4715, C4702).
  - Test file names and any file a test writes are legal on Windows (no
    `< > : " | ? *`).
  - Task 8 runs the doc's Clang build.
- **Formatting:** run `clang-format --dry-run --Werror` on every file the
  task changed before its commit, and fix what it reports.
- **Every `switch` on an enum** handles every value (warnings are errors):
  the new `UserAction::Kind`, `Condition::Kind` and `Mesh` values.
- **The numbers** (design, reference data), as constants in
  `src/core/simulation.h` unless named elsewhere:

  | Name | Value | Meaning |
  |---|---|---|
  | `NightRiserPressure` | 7.5 | bar, both risers at night |
  | `DroppedRiserPressure` | 1.5 | bar, the cold riser in a pressure drop |
  | `WaveSpeed` | 480 | m/s, a knock's wave in the unit's pipes |
  | `ArrestorShare` | 0.25 | what an arrestor leaves of a line's spike |
  | `MeshStepLitres` | 300 | L of water whose dirt closes a mesh by one step |
  | `MeshStepShare` | 0.1 | the open share one step takes away |
  | `MinOpenShare` | 0.1 | a mesh never closes further (after 2,700 L) |
  | `CloggedShare` | 0.5 | from this open share down, the status bar says clogged (1,500 L) |
  | `kGaugeJump` (`editorscene.cpp`) | 1000 | ms of real time a gauge shows a knock's peak |

- **The laws** (design, "Water hammer" and "Strainer clogging"):
  - `knockSpike(flowDrop, innerMm)` = 1000 · `WaveSpeed` · v / 100000 bar,
    with v = (flowDrop / 60000) / (π · (innerMm / 2000)²) m/s; 4.8 bar per
    m/s. A pipe's bore is its system's `outerDiameter − 2 · wall` (PPR 20
    14.4, metal-plastic 16 12.0, PEX 16 11.6 mm).
  - A mesh's open share = 1 − `MeshStepShare` · steps, steps =
    min(9, ⌊(litres + 1e-9) / `MeshStepLitres`⌋); its element's resistance
    = `lossResistance(type.loss / (share · share), PartBore)`. The 1e-9
    lets a step cut at its exact moment count, as the cistern's 1e-9 does.
- **Object names** tests use, new in F11:
  - toolbar `riserToolBar`; labels `risersLabel`, `coldRiserLabel`,
    `hotRiserLabel`; actions `nightPressureAction`, `pressureDropAction`;
  - action `cleanStrainerAction`;
  - timer `gaugeJumpTimer` (a child of the scene).
- **Texts** (English source, context in the last column), with ru and kk.
  kk follows the existing `hydrobench_kk.ts` vocabulary (water hammer
  "гидросоққы", riser "тік құбыр") and is reviewed by a native speaker after
  F20:

  | English | ru | kk | Context |
  |---|---|---|---|
  | Risers | Стояки | Тік құбырлар | MainWindow |
  | Risers: | Стояки: | Тік құбырлар: | MainWindow |
  | cold %1 | холодный %1 | суық %1 | MainWindow |
  | hot %1 | горячий %1 | ыстық %1 | MainWindow |
  | Night pressure | Ночное давление | Түнгі қысым | MainWindow |
  | Raises both risers to %1, as at night when the building uses little water. | Поднимает давление в обоих стояках до %1, как ночью, когда в доме почти не расходуют воду. | Екі тік құбырдағы қысымды %1 дейін көтереді: түнде үйде су аз жұмсалғандағыдай. | MainWindow |
  | Pressure drop | Падение давления | Қысымның төмендеуі | MainWindow |
  | Lowers the cold riser to %1, as when the building draws a lot of cold water. | Снижает давление в холодном стояке до %1, как когда в доме разбирают много холодной воды. | Суық су тік құбырындағы қысымды %1 дейін төмендетеді: үйде суық су көп алынғандағыдай. | MainWindow |
  | Clean strainer | Очистить фильтр | Сүзгіні тазалау | EditorScene |
  | Night pressure: the risers are at %1 | Ночное давление: в стояках %1 | Түнгі қысым: тік құбырларда %1 | Conditions |
  | Pressure drop: the cold riser is at %1 | Падение давления: в холодном стояке %1 | Қысымның төмендеуі: суық су тік құбырында %1 | Conditions |
  | Water flows back into the cold riser | Вода уходит обратно в холодный стояк | Су суық су тік құбырына кері ағып жатыр | Conditions |
  | Water flows back into the hot riser | Вода уходит обратно в горячий стояк | Су ыстық су тік құбырына кері ағып жатыр | Conditions |
  | %1 is clogged | %1 засорился | %1 бітелді | Conditions |
  | %1 is clogged: no strainer above it catches the dirt | %1 засорился: выше него нет фильтра, который задержал бы грязь | %1 бітелді: одан жоғары кірді ұстайтын сүзгі жоқ | Conditions |
  | %1 shut off: water hammer, %2 | %1: резкое закрытие, гидроудар — %2 | %1: кенет жабылу, гидросоққы — %2 | Conditions |
  | cold line up to %1 | холодная линия до %1 | суық желі %1 дейін | Conditions |
  | hot line up to %1 | горячая линия до %1 | ыстық желі %1 дейін | Conditions |
  | %1, %2 softened it | %1, %2 смягчил его | %1, %2 оны жұмсартты | Conditions |

  Pressures in texts are `pressureText()` ("7.5 bar", Russian "7,5 бар").
  A knock's lines are joined by "; " (not translated). New strings get into
  the `.ts` files with `cmake --build build --target update_translations`;
  never as part of every build (ADR 0011). Fill each new
  `<translation>` and drop its `type="unfinished"`. `translations_complete`
  stays green.
- **Screenshots** go to `build/screenshots/f11-<step>.png` through
  `saveScreenshot(window, u"f11"_s, u"<step>"_s)`. Look at each one.
- **Code style:** the existing files' style: SPDX header (also in new SVGs),
  `[[nodiscard]]` on getters, a one-line comment on each declaration whose
  meaning isn't plain, comments only where the logic isn't obvious.
- **Commits:** each task ends with a commit `F11: <what>`, the body ending
  with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Commit by
  path (`git commit -- <paths>`). Never push.
- **Build and test:** `cmake --build build` and `ctest --test-dir build
  --output-on-failure`, in the foreground with a timeout of up to 600000 ms.
  One binary: `ctest --test-dir build -R tst_events --output-on-failure`.
  Never wait for a run with a `pgrep -f` loop (it matches itself and never
  ends). Give every wait loop a deadline, and stop every background shell
  you started, by PID, before reporting.
- **GUI tests and the timer:** simulated time runs at ×1 in every window
  from its start. Every new GUI test clicks Pause first (the `pause()`
  helper of `tst_protecting.cpp`, copied) and moves time only with
  `simulation.step()`.

## Review Focus

Five cases the spec implies but no scenario step names, most likely first.
Each has its test in the task named:

1. **A fast closer switched off while time is paused.** The knock, its damage
   and the gauge jump happen at once all the same. Task 6,
   `tst_waterevents::knockWhilePaused`.
2. **Both riser events on, then one turned off.** The other's value stays:
   with night pressure on, ending the drop puts the cold riser at 7.5 bar,
   not 4. Task 2, `tst_events::endingTheDropKeepsTheNight`.
3. **A strainer placed above a meter that has already clogged.** The meter
   keeps its dirt and its loss, and from now on the strainer catches. Task
   4, `tst_events::aNewStrainerAboveTakesOverTheDirt`.
4. **A clogged strainer deleted, then the deletion undone.** It comes back
   still clogged; a newly placed strainer is clean. Task 7,
   `tst_waterevents::dirtSurvivesDeleteAndUndo`.
5. **A mixer piped wrong, both inlets from the cold manifold.** Only the
   cold line knocks, with the larger of its two pipes' spikes. Task 3,
   `tst_events::wrongPipingKnocksTheLineItComesFrom`.

---

### Task 1: Catalog — fast closers, the arrestor, meshes

**Files:**
- Modify: `src/core/catalog.h`, `src/core/catalog.cpp`,
  `src/core/catalogstrings.cpp`
- Modify: `resources/catalog/parts.json`, `resources/catalog/fixtures.json`
- Modify: `translations/hydrobench_*.ts` (the dishwasher's description)
- Test: `tests/core/tst_catalog.cpp`

**Interfaces:**
- Produces, in `catalog.h`:
  - `enum class Mesh : std::uint8_t { None, Cleanable, Sealed };`
  - `PartType::mesh` (`Mesh`, default `None`): catches the riser's dirt; a
    strainer's can be cleaned, a meter's is sealed in its body.
  - `PartType::softensKnock` (`bool`): an arrestor.
  - `FixtureType::fastClosing` (`bool`): shuts at once, so the line knocks.

- [ ] **Step 1: Write the failing tests**

  - `TestCatalog::knockAndMeshDataMatchesSpec`: for every part,
    `mesh == Cleanable` exactly for `y-strainer`, `Sealed` exactly for
    `meter`, else `None`; `softensKnock` exactly for `arrestor`. For every
    fixture, `fastClosing` exactly for `kitchen-mixer`, `washbasin-mixer`,
    `bath-mixer`, `washing-machine`, `dishwasher`. The dishwasher's
    description equals the washing machine's.
  - New rows in `rejectsInvalidCatalog_data`, in the style of "unknown
    valve" (the test part `x` is a line part):
    - "unknown mesh": `"scale": 10,` becomes `"scale": 10, "mesh": "ajar",`;
      the error contains `mesh`;
    - "softensKnock off a side mount": `"scale": 10,` becomes
      `"scale": 10, "softensKnock": true,`; the error contains
      `softensKnock`.

- [ ] **Step 2: Run it to see it fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: FAIL on the new assertions (the fields exist as stubs and
  load nothing).

- [ ] **Step 3: Load the fields and add the data**

  - `loadParts`: `"mesh"` is `"cleanable"` or `"sealed"`, else the error
    "%1: mesh must be cleanable or sealed". `"softensKnock"` is a bool; on
    a part whose mount isn't `side`: "%1: softensKnock needs mount side".
  - `loadFixtures`: `"fastClosing"` is a bool, default false.
  - `parts.json`: `y-strainer` `"mesh": "cleanable"`, `meter`
    `"mesh": "sealed"`, `arrestor` `"softensKnock": true`.
  - `fixtures.json`: `"fastClosing": true` on the three mixers, the washing
    machine and the dishwasher. The dishwasher's description becomes the
    washing machine's ("Fills with cold water through its hose and heats it
    itself. Its valve shuts off sharply, which can knock in the pipes. It
    takes a cold pipe."), and so does its `QT_TRANSLATE_NOOP` in
    `catalogstrings.cpp`. The schema version stays 1.
  - Run `cmake --build build --target update_translations`. The new
    description already has its ru and kk translations from the washing
    machine's message, so the old dishwasher message just goes obsolete.

- [ ] **Step 4: Run the tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass, `translations_complete` included.

- [ ] **Step 5: Commit** — `F11: the catalog says which fixtures close fast,
  which part softens a knock, and which parts have a mesh`

---

### Task 2: Core — riser events and backflow

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Create: `tests/core/tst_events.cpp`; Modify: `tests/CMakeLists.txt`
  (`add_core_test(tst_events core/tst_events.cpp)`)

**Interfaces:**
- Consumes: nothing new.
- Produces, on `Simulation`:
  - `bool setNightPressure(bool on);` false if unchanged; solves.
  - `[[nodiscard]] bool isNightPressure() const;`
  - `bool setPressureDrop(bool on);` false if unchanged; solves.
  - `[[nodiscard]] bool isPressureDrop() const;`
  - `riserPressure(Line)` now returns the effective pressure: the cold
    riser is `DroppedRiserPressure` during a drop, else
    `NightRiserPressure` at night, else its day value; the hot riser is
    `NightRiserPressure` at night, else its day value. `setRiserPressure`
    sets the day value (its comment says so); the network's sources use
    the effective one.
  - `[[nodiscard]] double riserFlow(Line line) const;` L/min from the riser
    into the unit: the net flow out of the riser's source node over the
    elements touching it, positive from it; below 0 when water goes back
    into it; 0 with nothing on the riser.
  - `Condition::Kind` gains `NightPressure` and `PressureDrop` (key ""),
    and `Backflow` (key `riserId(line)`, while `riserFlow(line) <=
    -MinShownFlow`). In `watch()`, after F09's conditions: night pressure,
    pressure drop, backflow cold then hot.
  - `reset()` also turns both events off.

- [ ] **Step 1: Write the failing tests** in `tests/core/tst_events.cpp`

  Copy the helper formulas `lossR`, `zeta15`, `pipeR`, `orificeR` and the
  `add`, `addAt`, `addPipe` helpers from `tst_protection.cpp`, with its
  `VERIFY_NEAR` (1e-3) and `VERIFY_LITRES` (1e-6) macros. Tests:
  - `nightPressureRaisesBothRisers`: a closed ball valve on each line;
    `pressure(bv, "in")` is 4.0 on both. `setNightPressure(true)` is true,
    `isNightPressure()`, `riserPressure` is 7.5 on both, and so is each
    valve's `in`. A second `setNightPressure(true)` is false. Off: 4.0 again.
  - `pressureDropLowersTheColdRiser`: the drop on: cold 1.5, hot 4.0. With
    night pressure on as well: cold 1.5, hot 7.5.
  - `endingTheDropKeepsTheNight` (Review Focus 2): both on, the drop off:
    cold 7.5, hot 7.5.
  - `dayPressureStaysUnderTheEvents`: `setRiserPressure(Cold, 3.2)`, then
    night on and off: `riserPressure(Cold)` is 3.2 again.
  - `eventsAreConditionsWhileOn`: night on, then drop on: `conditions()`
    ends with `{NightPressure, ""}`, `{PressureDrop, ""}` in that order;
    night off: only the drop's is left; drop off: neither.
  - `riserFlowIsWhatTheUnitDraws`: a cold ball valve, manifold-2 and cap,
    a washing machine on outlet 1 (8 m PPR 20), valve and outlet open,
    machine on: `riserFlow(Cold)` = √(4 / (zeta15(0.3) + zeta15(11) +
    pipeR(8, 14.4) + orificeR(12))); `riserFlow(Hot)` = 0.
  - `hotWaterFlowsBackIntoTheDroppedColdRiser`: on each line a ball valve,
    a meter and a manifold-2 with a cap; a kitchen mixer piped from outlet 1
    of each (8 m PPR 20); everything open, the mixer on, no check valve.
    `setPressureDrop(true)`: `riserFlow(Cold) < -MinShownFlow`, the cold
    meter's `partFlow < -MinShownFlow`, and `conditions()` holds
    `{Backflow, riserId(Cold)}`. Drop off: no `Backflow` condition.
  - `checkValveStopsTheBackflow`: the same unit with a check valve under
    the cold meter, drop on: `riserFlow(Cold) >= -1e-6` and no `Backflow`
    condition.
  - `nightPressureAloneDamagesNothing`: a cold line of ball valve, check
    valve, tee with an arrestor, manifold-2 and air vent, all open, no
    fixtures, night on: `damagePressure` is 0 for every part.
  - `resetTurnsTheEventsOff`: both on, `reset()`: both off, both risers 4.0,
    no event conditions.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_events --output-on-failure`
  Expected: FAIL on the assertions; the new functions are stubs
  returning false or 0.

- [ ] **Step 3: Implement** the events, the effective riser pressure,
  `riserFlow` (record each line's source node in `Built` at build time) and
  the three conditions.

- [ ] **Step 4: Run all tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass.

- [ ] **Step 5: Commit** — `F11: night pressure, the pressure drop, and water
  going back into a riser`

---

### Task 3: Core — the water hammer

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_events.cpp`

**Interfaces:**
- Consumes: `FixtureType::fastClosing`, `PartType::softensKnock` (Task 1).
- Produces, in `simulation.h`:

  ```cpp
  struct LineKnock // what one line felt when a fast closer shut
  {
      Line line = Line::Cold;
      double spike = 0;            // bar, after the arrestor's share
      QString arrestor;            // the first arrestor in reach from the manifold up; "" if none
      QHash<QString, double> felt; // bar, by every part in reach: its pressure after the shut + spike
      double peak = 0;             // bar, the highest felt
      friend bool operator==(const LineKnock &, const LineKnock &) = default;
  };

  struct Knock
  {
      QString fixture;        // the fast closer that shut last; "" before any, and after reset()
      QList<LineKnock> lines; // the lines that knocked, cold before hot; empty if none did
      friend bool operator==(const Knock &, const Knock &) = default;
  };

  [[nodiscard]] double knockSpike(double flowDrop, double innerMm); // bar, Global Constraints
  ```

  and `[[nodiscard]] const Knock &lastKnock() const;` on `Simulation`.
  `setOn(fixture, false)` on a running fast closer sets it, with empty
  `lines` when nothing knocked. Every other path leaves it as it was.
  `reset()` clears it.

- [ ] **Step 1: Write the failing tests** in `tst_events.cpp`

  Add a helper `spike(flow, innerMm)` written out from the law, and a
  builder `machineLine(project, simulation, parts, system = "ppr-20")`.
  The builder places the given line parts on the cold line top to bottom,
  then a manifold-2 with a cap, and a washing machine at x 610 piped from
  outlet 1 with 8 m of `system`. It opens every valve on the way and
  outlet 1, and leaves the machine off. Tests:
  - `knockSpikeIsJoukowsky`: `knockSpike(13.5, 14.4)` =
    1000·480·(13.5/60000)/(π·0.0072²)/1e5 (about 6.63); `knockSpike(0, 12)`
    = 0.
  - `machineKnocksTheLineUpToTheRiser` (parts: ball valve): machine on,
    Q = √(4 / (zeta15(0.3) + zeta15(11) + pipeR(8, 14.4) + orificeR(12))).
    `setOn(machine, false)` is true and emits `solved()` once.
    - `lastKnock().fixture` is the machine, with one line, Cold.
    - Its `spike` is `spike(Q, 14.4)` (about 8.0).
    - Its `felt` keys are exactly {ball valve, section, cap}, each 4 +
      spike, and `peak` is 4 + spike.
    - `damagePressure(section)` is 4 + spike (rated 10).
    - The ball valve (40) and the cap (40) are whole.
    - `leaks()` holds `damage:<section>`.
  - `knockStopsAtTheCheckValve` (parts: ball valve, check valve): `felt`
    keys are exactly {check valve, section, cap}, the check valve's 4 +
    spike, and the check valve is damaged at that.
  - `knockStopsAtTheReducer` (parts: ball valve, reducer with a
    `plug-1-4` on its side port): Q = √(3 / (zeta15(45) + zeta15(11) + pipeR(8, 14.4) +
    orificeR(12))).
    - `felt` keys are exactly {reducer, plug, section, cap}, each 3 +
      `spike(Q, 14.4)` (about 9.5).
    - Nothing is damaged: the reducer keeps the knock under the manifold's
      10 bar on PPR.
  - `knockBehindTheReducerOnMetalPlasticBreaksTheManifold` (the same parts,
    system `mp-16`): Q = √(3 / (zeta15(45) + zeta15(11) + pipeR(8, 12.0) +
    orificeR(12))); the section is damaged at 3 + `spike(Q, 12.0)`.
  - `arrestorCutsTheKnockToAQuarter` (parts: ball valve, tee with an
    arrestor): Q = √(4 / (zeta15(0.3) + zeta15(0.5) + zeta15(11) +
    pipeR(8, 14.4) + orificeR(12))); `spike` is 0.25 · `spike(Q, 14.4)`,
    `arrestor` is the arrestor's id, and nothing is damaged.
  - `aGaugeInReachFeelsTheKnock` (parts: ball valve, reducer with a
    `gauge-6`): the gauge's `felt` is 3 + spike, and its `damagePressure` is 0.
  - `aMixerKnocksBothLines`: a ball valve, manifold-2 and cap on each
    line, a kitchen mixer piped from outlet 1 of each (8 m PPR 20), all
    open. The mixer on: read both pipes' flows. Off: two lines, Cold then
    Hot, each `spike` is `spike(|its pipe's flow|, 14.4)`.
  - `wrongPipingKnocksTheLineItComesFrom` (Review Focus 5): the mixer's
    cold and hot inlets both piped from the cold manifold's outlets 1 and
    2. Off: one line, Cold, whose `spike` is the larger of the two pipes'.
  - `aBurstHoseKnocksOnlyByTheDrop` (parts: ball valve): machine on,
    `setFault(machine, BurstHose)`, read the pipe's flow `before`. Off:
    the pipe's flow `after` is still above `MinShownFlow`, and `spike` is
    `spike(before − after, 14.4)`.
  - `aShutWithNoWaterDoesNotKnock` (parts: ball valve, closed again
    before the machine is turned on): off gives `lastKnock().fixture` the
    machine and empty `lines`.
  - `slowClosersNeverKnock`:
    - with the machine running, closing the ball valve (`setOpen(…,
      false)`) leaves `lastKnock()` as `Knock{}`;
    - a toilet cistern piped from outlet 2, flushed and stepped until full,
      leaves it as `Knock{}`;
    - removing the running machine (`Project::removeFixture`) leaves it
      as `Knock{}`;
    - `setOn(dishwasher, false)` on a running dishwasher does knock: it is
      a fast closer.
  - `resetForgetsTheKnock`: after a knock, `reset()` gives `Knock{}`.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_events --output-on-failure`
  Expected: FAIL on the assertions; `knockSpike` and `lastKnock` are
  stubs.

- [ ] **Step 3: Implement the knock in `setOn`**

  - Split `solve()` into `settle()` (the build, solve and steady-damage
    loop) and the rest (the settle warning, `watch()`, `emit solved()`),
    so that `setOn` emits `solved()` once.
  - `setOn(fixture, false)` on a running fast closer:
    1. read the flow of each pipe whose inlet is on the fixture;
    2. switch it off and `settle()`;
    3. work out the knock;
    4. damage every part whose `ratedPressure` is strictly below what it
       felt, at that pressure, unless it is damaged already;
    5. if any was damaged, `settle()` again;
    6. warn, `watch()` and emit `solved()` once.
  - **The knock.** For each of the fixture's pipes, the drop is
    |before − after|, and its spike is `knockSpike(drop, bore)`. A pipe
    with a drop under `MinShownFlow` doesn't knock. Each pipe knocks the
    line its outlet is on (`Project::pipeLine`), and a line takes the
    largest spike of its pipes.
  - **The reach,** walked from the manifold up:

    ```
    reach(line):
        every manifold section of the line, left to right
        the manifold's end part, if any
        for each line part from the bottom up:
            the part, then the part screwed onto its side port, if any
            stop after a part whose type is oneWay or has a setPoint
    ```

  - The first part in reach with `softensKnock` makes the spike ×
    `ArrestorShare`. Each part in reach feels the post-shut pressure at
    the port the knock comes in by, plus the spike. For a line part that
    port is the one facing down the line: `out`, or `in` when flipped. For
    the manifold's sections, its end part and side parts it is `in`.
    `peak` is the largest felt.

- [ ] **Step 4: Run all tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. `tst_simulation::everySolveKeepsTheLaws` in
  particular: if it breaks, stop and report.

- [ ] **Step 5: Commit** — `F11: a fast closer knocks its lines up to the
  first reducer or check valve`

---

### Task 4: Core — clogging

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_events.cpp`

**Interfaces:**
- Consumes: `PartType::mesh` (Task 1).
- Produces, on `Simulation`:
  - `[[nodiscard]] QString catcher(Line line) const;` the first part from
    the riser down whose type has a mesh; "" if none.
  - `[[nodiscard]] double caught(QStringView partId) const;` L of water
    whose dirt the part's mesh holds; 0 if none.
  - `[[nodiscard]] double openShare(QStringView partId) const;` 1 for a
    clean mesh or a part without one, down to `MinOpenShare`.
  - `bool cleanStrainer(const QString &id);` false unless a placed part
    with a `Cleanable` mesh holding dirt; then it is clean and the network
    solves.
  - `Condition::Kind::Clogged` (key the part id) while its open share is at
    most `CloggedShare`, listed after Task 2's, in `partIds()` order.
  - `reset()` also cleans every mesh.
  - Every mesh part's element uses its own open share; only each line's
    `catcher` gains dirt. That is the water going down the line through it
    (`partFlow`, negated when flipped) times the moment / 60, and only
    while that is positive. A step's moment also ends where a catcher's
    litres reach its next `MeshStepLitres` while it is above the floor.
    The network is solved again there, as when a cistern gets full.

- [ ] **Step 1: Write the failing tests** in `tst_events.cpp`

  Units are `machineLine` (Task 3) with the parts named:
  - `theFirstMeshFromTheRiserCatches`:
    - (ball valve, strainer, meter): `catcher(Cold)` is the strainer;
    - (ball valve, meter, strainer): it is the meter;
    - (ball valve): "".
  - `aStrainerClogsInStepsAtTheirMoments` (ball valve, strainer, meter):
    1. Machine on: Q0 = √(4 / (zeta15(0.3) + zeta15(8.2) + zeta15(9) +
       zeta15(11) + pipeR(8, 14.4) + orificeR(12))).
    2. `step(300 / Q0 · 60 − 1)`: `openShare(strainer)` is 1 and no
       `solved()` was emitted.
    3. `step(2)`:
       - `solved()` was emitted once and `openShare(strainer)` is 0.9;
       - the machine's flow is now Q1 = √(4 / (… + zeta15(8.2 / 0.81) +
         …));
       - `caught(strainer)` is 300 + Q1 / 60 (`VERIFY_NEAR`): the second
         after the step's moment ran at the new flow;
       - the meter's `caught` is 0.
  - `cloggingIsTheSameAtEverySpeed`: the same unit twice; one `step(3000)`,
    the other 600 × `step(5)`: equal `elapsed`, `caught(strainer)`,
    `openShare(strainer)` and `meterLitres(meter)` (within 1e-6).
  - `theMeshStopsAtItsFloor`: step until the strainer has passed more than
    3,000 L: `openShare` is 0.1, the machine still flows above
    `MinShownFlow`.
  - `aFlippedStrainerStillCatches` (ball valve, strainer flipped, meter):
    after a step the strainer's `caught` is above 0.
  - `aMeterClogsWithoutAStrainer` (ball valve, meter): step 10 s at a
    time. While `caught(meter) < 1500 − 1e-6`, `openShare(meter)` is above
    0.5 and there's no `Clogged` condition. The first step past it brings
    `{Clogged, meter}` and `openShare(meter)` 0.5.
  - `waterGoingBackBringsNoDirt`: Task 2's backflow unit with the drop on
    and time stepped 600 s: the cold meter's `caught` stays 0.
  - `cleaningRestoresTheStrainer`: clog the strainer past 1,500 L, then
    `cleanStrainer(strainer)` is true:
    - `caught` is 0, `openShare` is 1, the machine's flow is Q0 again, and
      no `Clogged` condition is left;
    - a second `cleanStrainer` is false;
    - `cleanStrainer(meter)` is false (sealed).
  - `aNewStrainerAboveTakesOverTheDirt` (Review Focus 3), (ball valve,
    meter):
    - clog the meter past 300 L, then place a strainer at index 1: it is
      the catcher;
    - the meter keeps its `caught` and `openShare` 0.9 through a further
      step, while the strainer's `caught` grows.
  - `resetCleansEveryMesh`: after clogging, `reset()`: `caught` is 0 for
    every part.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_events --output-on-failure`
  Expected: FAIL on the assertions.

- [ ] **Step 3: Implement** the dirt map (`QHash<QString, double>` by
  part id, kept after removal like `m_damage`), the open share and the
  element's resistance in `build()`, the moment cut and the solve in
  `step()`, `cleanStrainer`, and the `Clogged` condition.

- [ ] **Step 4: Run all tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. `tst_protecting::scenarioWithoutASensorWaterPilesUp`
  and `tst_simulation::everySolveKeepsTheLaws` in particular: if either
  breaks, stop and report.

- [ ] **Step 5: Commit** — `F11: riser dirt clogs the first mesh, in steps`

---

### Task 5: App — the Risers toolbar (ported)

**Files:**
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`,
  `src/app/conditiontext.cpp`, `src/core/useraction.h`,
  `src/app/CMakeLists.txt` (the two icons)
- Create: `resources/svg/ui/night-pressure.svg`,
  `resources/svg/ui/pressure-drop.svg`
- Create: `tests/gui/tst_waterevents.cpp`; Modify: `tests/CMakeLists.txt`
  (`add_gui_test(tst_waterevents gui/tst_waterevents.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)`)
- Modify: `translations/hydrobench_*.ts`

**Interfaces:**
- Consumes: Task 2's `Simulation` functions and condition kinds.
- Produces:
  - `UserAction::Kind` gains, after `ResetController`: `NightPressure`
    (`on`: to turn it on), `PressureDrop` (`on`), and `CleanStrainer`
    (`id`: the strainer; used in Task 7). Comment each as the existing ones
    are.
  - `MainWindow::updateRisers()` (private): the readout's texts and each
    action's checked state from the simulation, ported from
    `updateSupply()`. Connected to `Simulation::solved`, and called from
    `retranslate()`.
  - `conditionText` handles `NightPressure`, `PressureDrop` and `Backflow`.
    `Clogged` returns "" until Task 7.

- [ ] **Step 1: Port the tests first** into `tests/gui/tst_waterevents.cpp`.
  They compile against stubs: the toolbar and actions exist, and nothing
  happens on a click. Window setup is copied from `tst_protecting`
  (`init`, `cleanup`, `pause`, `KindGate`, `message()`), and every test
  starts with `QVERIFY(pause(*window))`. Clicking a toolbar action is
  `QTest::mouseClick(bar->widgetForAction(action), Qt::LeftButton)`.
  - `riserToolBarHoldsTheReadoutAndButtons` (from
    `simulationToolBarHoldsTimeAndSurge`):
    - `riserToolBar` is not movable and sits in the top area with no
      break before it, at the main toolbar's `y` and right of
      `simulationToolBar`;
    - its actions, in order, are the widgets `risersLabel`,
      `coldRiserLabel`, `hotRiserLabel`, then `nightPressureAction` and
      `pressureDropAction`, both checkable and unchecked;
    - the texts are "Risers:", "cold 4.0 bar", "hot 4.0 bar", "Night
      pressure", "Pressure drop";
    - the cold label's `WindowText` is `Theme::coldWaterColor()` and the
      hot one's `Theme::hotWaterColor()`;
    - screenshot `toolbar`.
  - `nightPressureButtonRaisesBothRisers` (from
    `surgeButtonRaisesSupplyForTenSeconds`):
    - click it: `isNightPressure()`, checked, "cold 7.5 bar", "hot 7.5
      bar", and the status bar "Night pressure: the risers are at 7.5 bar";
    - the undo stack is empty and the window not modified;
    - click again: off, unchecked, 4.0 on both, status bar "Ready".
  - `pressureDropButtonLowersTheColdRiser`:
    - click it: "cold 1.5 bar", "hot 4.0 bar", and the status bar
      "Pressure drop: the cold riser is at 1.5 bar";
    - Night pressure as well: "cold 1.5 bar", "hot 7.5 bar";
    - screenshot `both-events`.
  - `newTurnsTheEventsOff` (from `newDuringSurgeResetsTheToolbar`): both
    on, File ▸ New, then both actions unchecked and both labels 4.0.
  - `readoutFollowsTheLanguage` (from `readoutFollowsLanguageDuringSurge`):
    - night on, Language ▸ Русский: "холодный 7,5 бар" and "Ночное
      давление";
    - Language ▸ Қазақша: "суық 7,5 бар";
    - back to English.
  - `riserEventsAskTheGate` (from `surgeAsks`):
    - with `KindGate` refusing `NightPressure` and `PressureDrop`, a click
      on each leaves it off and unchecked, and the message is "Not now.";
    - the gate was asked `NightPressure` with `on` true, then
      `PressureDrop` with `on` true;
    - with nothing refused, a click turns it on.
  - `toolbarRowFitsEveryLanguage`: for English, Russian and Kazakh, at the
    default size:
    - `riserToolBar->geometry().right() <= window->width()`;
    - its extension button (`findChild<QToolButton *>("qt_toolbar_ext_button")`)
      is hidden or absent;
    - screenshots `toolbar-en`, `toolbar-ru`, `toolbar-kk`.
  - `backflowIsNamed`: on each line a ball valve, a meter and a manifold-2
    with a cap, and a kitchen mixer piped from outlet 1 of each, all open
    and the mixer on (model calls). Click Pressure drop: the status bar
    reads "Water flows back into the cold riser".

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_waterevents --output-on-failure`
  Expected: FAIL on the assertions.

- [ ] **Step 3: Implement the toolbar**
  - `riserToolBar`: `addToolBar` right after `simulationToolBar`, not
    movable, icon size `kIconSize`.
  - The actions are checkable, with text beside icon. Their icons are
    `:/svg/ui/night-pressure.svg` (a crescent moon with an up arrow) and
    `:/svg/ui/pressure-drop.svg` (a down arrow), each loaded as
    `pauseIcon` is. They are original 24×24 SVGs, readable on both
    themes, with an SPDX comment.
  - The `triggered` handlers, as the surge's: work out `on` = the
    simulation's opposite, ask `m_editor->allowed({ .kind = …, .on = on })`,
    and set the event if allowed. Then call `updateRisers()`, which puts
    the checked state back to the simulation's when the gate refused.
  - `retranslate()` sets the title "Risers", the texts and the tooltips,
    whose `%1` is `pressureText(NightRiserPressure)` and
    `pressureText(DroppedRiserPressure)`.
  - If `toolbarRowFitsEveryLanguage` fails for a language, set both
    buttons to `Qt::ToolButtonIconOnly` in every language, keeping the
    tooltips (design, Constraints). Don't shorten the texts.
  - Fill the ru and kk translations from Global Constraints.

- [ ] **Step 4: Run all tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. Look at the screenshots.

- [ ] **Step 5: Commit** — `F11: the Risers toolbar, its readout and the two
  events, through the gate`

---

### Task 6: App — the knock's hint and the gauge jump

**Files:**
- Modify: `src/app/editorscene.h`, `src/app/editorscene.cpp`,
  `src/app/conditiontext.h`, `src/app/conditiontext.cpp`
- Test: `tests/gui/tst_waterevents.cpp`
- Modify: `translations/hydrobench_*.ts`

**Interfaces:**
- Consumes: `Simulation::lastKnock()`, `Knock`, `LineKnock` (Task 3).
- Produces:
  - `[[nodiscard]] QString knockText(const Project &project, const Knock &knock);`
    in `conditiontext.h`: "" when `lines` is empty. Otherwise
    "%1 shut off: water hammer, %2". `%1` is `fixtureName`, and `%2` is
    each line's "cold line up to %1" or "hot line up to %1" (its peak in
    `pressureText`), wrapped in "%1, %2 softened it" with the arrestor's
    designation when it has one, the lines joined by "; ".
  - In `EditorScene::switchPressed`, a successful `setOn(id, false)` whose
    `lastKnock()` has lines emits `hint(knockText(…))`. It also sets every
    gauge in `felt` (a part whose type has a `scale`) to show its felt
    pressure, clamped to its scale, needle and reading both, until the
    single-shot `gaugeJumpTimer` (`kGaugeJump` ms) times out. `showWater()`
    then shows readings again. A knock during a jump restarts it.

- [ ] **Step 1: Write the failing tests** in `tst_waterevents.cpp`

  A helper builds, through the model, a cold line: a ball valve, a reducer
  with a `gauge-6`, a tee with a `plug-1-2` or an arrestor (a parameter), a
  manifold-2 and a cap. A washing machine is piped from outlet 1 with 3 m
  of `mp-16`. Everything is open, and the machine is switched on by
  clicking its button. Expected values come from the test's own spike
  formula and the pipe's flow read just before the click, as in Task 3.
  - `switchingOffKnocksWithAHint` (plug): click the machine's button off.
    The message is "Washing machine shut off: water hammer, cold line up to
    X", X being `pressureText(3 + spike)`, and the manifold section is
    damaged.
  - `theArrestorIsNamed` (arrestor): the message is "Washing machine shut
    off: water hammer, cold line up to X, WA1 softened it", X being
    `pressureText(3 + 0.25 · spike)`. Nothing is damaged.
  - `theGaugeJumpsToThePeakForASecond` (plug):
    - just after the click the gauge's reading is "6.0 bar" and its needle
      1.0, and `gaugeJumpTimer` is active with interval 1000;
    - `QTRY_COMPARE_WITH_TIMEOUT(readingOf(gauge), u"3.0 bar"_s, 3000)`
      (`readingOf` copied from `tst_simulating`);
    - screenshots `knock` (during the jump) and `knock-after`.
  - `knockWhilePaused` (Review Focus 1): time is paused, and the damage,
    the hint and the jump all happen with `elapsed()` unchanged.
  - `aMixerNamesBothLines`: a ball valve, manifold-2 and cap on each line,
    and a kitchen mixer piped from both. Click on, then off: the message is
    "Kitchen mixer shut off: water hammer, cold line up to X; hot line up
    to Y".
  - `noWaterNoHint`: the machine's outlet closed, click on and off. The
    message stays "Ready", and `gaugeJumpTimer` is not active.
  - `theDamageStaysNamedAfterTheHint`: after the plug case,
    `statusBar()->clearMessage()`. The message is now "M1 leaks: damaged
    at X, rated 10.0 bar".
  - `knockTextIsTranslated`: with Russian on, the plug case's message
    starts "Стиральная машина: резкое закрытие, гидроудар — холодная линия
    до ".

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_waterevents --output-on-failure`
  Expected: FAIL on the assertions.

- [ ] **Step 3: Implement** `knockText`, the hint in `switchPressed`, the
  jump map and timer in `EditorScene`, the gauge branch of `showWater()`
  reading the jump map first, and the ru and kk translations.

- [ ] **Step 4: Run all tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. Look at the screenshots.

- [ ] **Step 5: Commit** — `F11: a knock shows as a hint and a gauge jump`

---

### Task 7: App — Clean strainer and the clogged messages

**Files:**
- Modify: `src/app/editorscene.h`, `src/app/editorscene.cpp`,
  `src/app/conditiontext.cpp`
- Test: `tests/gui/tst_waterevents.cpp`
- Modify: `translations/hydrobench_*.ts`

**Interfaces:**
- Consumes: `Simulation::cleanStrainer`, `caught`, `openShare`,
  `Condition::Kind::Clogged` (Task 4); `UserAction::Kind::CleanStrainer`
  (Task 5).
- Produces:
  - `cleanStrainerAction` in `EditorScene`, text "Clean strainer".
    `showContextMenu` adds a separator and the action after the part's
    actions, only for a part whose type's mesh is `Cleanable`. It is
    enabled only while `caught(id) > 0`. Triggered, it asks
    `m_editor.allowed({ .kind = CleanStrainer, .id = m_selectedId })` and
    then cleans.
  - `conditionText` for `Clogged`: "%1 is clogged" for a `Cleanable` mesh,
    "%1 is clogged: no strainer above it catches the dirt" for a `Sealed`
    one.

- [ ] **Step 1: Write the failing tests** in `tst_waterevents.cpp`

  A cold line of ball valve, strainer, meter, manifold-2 and cap; a
  washing machine on outlet 1, running. Time moves only by
  `simulation.step()`.
  - `strainerMenuCleansIt`:
    - right-click the strainer: `partContextMenu`'s actions are Flip,
      Delete, a separator and `cleanStrainerAction`, which is disabled;
    - `step(10)`, right-click again: enabled (the mesh has caught
      something); step past 300 L, screenshot `strainer-menu`;
    - click it: `caught(strainer)` is 0, `openShare` 1, and the undo stack
      is empty.
  - `meterMenuHasNoClean`: with no strainer, the meter clogged past
    300 L, its menu holds no `cleanStrainerAction`.
  - `cleanAsksTheGate`: with `KindGate` refusing `CleanStrainer`, the
    dirt stays and the message is "Not now."; the gate was asked with the
    strainer's id.
  - `cloggedIsNamed`:
    - step past 1,500 L: the status bar reads "F1 is clogged";
    - with no strainer, the meter past 1,500 L reads "WM1 is clogged: no
      strainer above it catches the dirt";
    - Russian: "F1 засорился".
  - `dirtSurvivesDeleteAndUndo` (Review Focus 4):
    - step past 1,500 L: "F1 is clogged"; delete the strainer from its
      menu: the message is gone;
    - Edit ▸ Undo: `openShare(F1)` is 0.5 and "F1 is clogged" is back;
    - a strainer newly placed on the hot line has `caught` 0 and
      `openShare` 1.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_waterevents --output-on-failure`
  Expected: FAIL on the assertions.

- [ ] **Step 3: Implement** the menu item, its retranslation, the
  `Clogged` texts and the ru and kk translations.

- [ ] **Step 4: Run all tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. `tst_editing` in particular. Look at the screenshots.

- [ ] **Step 5: Commit** — `F11: Clean strainer, and the clogged strainer or
  meter is named`

---

### Task 8: Acceptance — the scenario, ADR 0027, roadmap, smoke test, gates

**Files:**
- Test: `tests/gui/tst_waterevents.cpp`
- Create: `docs/adr/0027-riser-events-water-hammer-and-clogging.md`
- Modify: `docs/adr/README.md`, `docs/roadmap.md`

**Interfaces:**
- Consumes: everything above. Produces no code beyond fixes the scenario
  finds (each test-first).

- [ ] **Step 1: Write the scenario tests** (design, "Scenario test")

  `buildScenarioUnit` places everything through `Editor::place` and the
  pipe tool, as in `tst_protecting::buildScenarioUnit`, then opens the
  valves on the way by clicking their handles:
  - cold: ball valve, strainer, meter, check valve, reducer with a
    `gauge-6`, tee with an arrestor, manifold-2 with a cap;
  - hot: ball valve, reducer with a `plug-1-4`, tee with a `gauge-6`,
    manifold-2 with a cap;
  - a kitchen mixer piped from cold outlet 1 and hot outlet 1 (PPR 20);
  - a washing machine piped from cold outlet 2 on metal-plastic 16.

  Tests (one screenshot per step, `scenario-<n>-<step>`):
  1. `scenarioNightPressureWithTheReducer`: click Night pressure. The
     readout reads 7.5 on both, the status bar names it, and both gauges
     after the reducers read "3.0 bar".
  2. `scenarioPressureDropAndTheCheckValve` (cases 2 and 3):
     - delete the cold check valve, click the mixer on, click Pressure
       drop, then `step(60)`;
     - the cold meter's `partFlow` is below −`MinShownFlow`, its litres
       changed by that flow × 1 min (so they fell), and the mixer's cold
       pipe's flow is below 0;
     - the status bar reads "Water flows back into the cold riser";
     - Edit ▸ Undo brings the check valve back: the meter's flow is ≥
       −1e-6, and `step(60)` doesn't lower its litres;
     - the message is gone.
  3. `scenarioNightPressureWithoutTheReducer`: delete the hot reducer and
     click Night pressure. The hot tee's gauge reads "6.0 bar" with its
     needle at 1.0.
  4. `scenarioWaterHammerAndTheArrestor` (cases 5 and 6):
     - the machine on, then off by click: the hint names WA1 with the
       peak 3 + 0.25 · spike, and nothing new leaks;
     - replace the arrestor with a `plug-1-2` (delete it, drop the plug
       on the tee's side port), the machine on and off again: the peak is
       3 + spike;
     - the cold section is damaged at it, and `leaks()` holds
       `damage:<section>`;
     - the check valve's `damagePressure` is 0.
  5. `scenarioStrainerClogsAndIsCleaned`:
     - the machine on, read its clean flow, step past 1,500 L: "F1 is
       clogged", and `openShare` is 0.5;
     - step past 2,400 L: the machine's flow is below its clean flow;
     - Clean strainer from the menu: the message is gone and the flow
       equals the clean flow (`VERIFY_NEAR`).

  Then repeat cases 1 and 4's hint in Russian and Kazakh, as
  screenshots `scenario-ru` and `scenario-kk`.

- [ ] **Step 2: Run them.** If one fails, find the cause with
  superpowers:systematic-debugging and fix the code, test-first. Never
  change the scenario's expectations.

  Run: `ctest --test-dir build -R tst_waterevents --output-on-failure`
  Expected: PASS. Look at every `f11-*.png`.

- [ ] **Step 3: Write ADR 0027 and the index row**

  Use the template, the design and this plan. The ADR covers:
  - the riser events, on until clicked off, and their values;
  - the knock's law, reach, arrestor, damage, hint and gauge jump;
  - the mesh law and its steps as moments, with why the steps are 300 L;
  - the new live state (events, dirt, the last knock), user actions and
    conditions;
  - the Risers toolbar and why it's its own;
  - the reference data table from the design, with its sources.

  Its "What this amends" names ADRs 0013, 0014, 0018, 0023, 0024 and 0025
  as the design's Builder's calls list them. Add its row to
  `docs/adr/README.md`, and add "amended by 0027" to the rows of the ADRs
  it amends.

- [ ] **Step 4: Update the roadmap**: F11's row ☑, and its section gains
  "Design: … Plan: …" links like F10's. "for a while" becomes "until
  clicked off (owner, 2026-12-15)" in both places. The scenario's "a 10-bar
  part leaks" line notes that it runs on metal-plastic behind the reducer.

- [ ] **Step 5: Smoke-test the real binary**

  Run: `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3; import -window root build/screenshots/app-f11.png; kill $!'`
  Look at the screenshot: the
  Risers toolbar shows in the row, readable, with nothing cut off.

- [ ] **Step 6: Run the quality gates and the Windows checks**

  Run: `scripts/quality_gates.sh` (foreground, timeout 600000 ms), then
  the Clang build from `docs/windows-ci.md`, then
  `grep -rnP '(?<!\w)u""(?!_s)' src tests`.
  Expected: all gates green, Clang's ctest passes, the grep prints
  nothing. Check `ps -eo pid,ppid,etime,cmd | grep -E "sleep [0-9]|until |while "`
  for leftover shells of yours and stop them by PID.

- [ ] **Step 7: Commit** — `F11: scenario test, ADR 0027; mark F11 done`
