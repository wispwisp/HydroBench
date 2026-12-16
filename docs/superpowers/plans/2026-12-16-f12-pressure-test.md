# F12 Pressure Test Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the plumber's pressure test, in the app. The user turns on the
"Pressure test" mode, ticks four checks by preparing the unit, attaches a
hand pump at a free port, and pumps stroke by stroke. They hold the needle
at 9 bar for 30 simulated minutes, let it down to 6 bar and hold for 30
more. They then read pass or fail, with each section's highest pressure,
the leaks and the untested parts.

**Architecture:** everything that decides lives in `Simulation`
(`hydrocore`), beside F08's valves and F09's leaks:
- The pump is a third pressure source in the network, at the needle's
  reading. Strokes and releases change the reading. Water leaving through
  leaks lowers it, and so does the pipes' stretch, which is kept beside the
  network.
- The needle moves in moments, as cisterns and meshes do. The test's stages
  and its record are worked out after every solve.
- One fix goes into the solve: a check valve passes no pressure backwards.

The app adds:
- a `pressureTestToolBar` with the mode's button;
- a dock with the checklist panel;
- the test's own refusals in `Editor`, after the gate;
- on the board: port picking, the pump with its hose and reading, dimmed
  fixtures, capped pipes and outlined leaks.

Order:
1. The solve: a check valve passes no pressure backwards.
2. Core: the mode, plugging, the pump's port, the checks.
3. Core: strokes, release, the needle, leaks and the stretch.
4. Core: the stages, the record and the result.
5. App: the user actions and the test's refusals.
6. App: the toolbar, the dock and the panel.
7. App: the board.
8. Acceptance: the scenario, ADR 0028, the roadmap, smoke test and gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg,
Test, LinguistTools), Qt Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-16-f12-pressure-test-design.md`
  (approved on 2026-12-16). Read it first: every task argues from it.
- `docs/roadmap.md`, section F12.
- ADRs 0006, 0008, 0011, 0012, 0014 (test pressure, hold times), 0018 (the
  gate), 0023 (the solve, moments), 0024 (live state, toolbars), 0025
  (leaks, damage), 0027 (the Risers toolbar, `settle()`).

## Global Constraints

- **Layers:** the mode, the pump, the needle, the stretch, the checks, the
  stages and the result live in `hydrocore` (Qt Core only, ADR 0006). The
  toolbar, the dock, the panel, the refusals' texts, the board's drawing and
  every text live in `hydrobench_lib`.
- **Red/green TDD (CLAUDE.md):**
  - Write each test first, run it, and see it fail *on its assertion*. A
    compile error is not red. A new function first gets a stub that
    compiles and returns an empty or default value.
  - Expected values in core tests are worked out by hand from the laws
    below (the test file's own helper formulas), never read back from the
    code under test.
  - Never delete, skip or weaken a test, or change its expected values, to
    make it pass. If any existing test fails, the code is wrong: stop and
    report.
- **Existing tests: no expected value changes.** Known pins F12 must keep:
  - `tst_simulating::toolbarHasTheTimeControls` pins the Simulation
    toolbar, and `tst_waterevents::riserToolBarHoldsTheReadoutAndButtons`
    pins the Risers toolbar. The mode's button goes on `pressureTestToolBar`.
  - `tst_canvas`: the default view keeps at least 0.52 px per mm, so the new
    toolbar stays in the same row and the dock stays hidden outside the mode.
  - `tst_mainwindow` and `tst_properties` find the Properties dock as
    before while the mode is off.
  - Task 1's solve change: every test with a check valve runs unchanged.

  If an existing test turns out to pin something F12 changes, stop and ask.
- **MSVC rules (`docs/windows-ci.md`):** the container has only GCC and
  Clang, so these breaks show only after a push:
  - No raw `u"…"` literal where a `QStringView` is expected, and never an
    empty raw `u""`. Use `u"…"_s` or `QStringLiteral("…")`. Before the last
    commit, `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
  - Never split a `u"…"_s` literal across lines (C3688). Hoist a long one
    into a named `QString`.
  - No local that hides a data member (C4458); `-Wshadow` reports most.
  - No `qFatal()` at the end of a non-void helper, and no Windows-only
    `QSKIP` (C4715, C4702).
  - Test file names, and any file a test writes, are legal on Windows (no
    `< > : " | ? *`).
  - Task 8 runs the doc's Clang build.
- **Formatting:** run `clang-format --dry-run --Werror` on every file the
  task changed before its commit, and fix what it reports.
- **Every `switch` on an enum** handles every value (warnings are errors).
  This covers the new `UserAction::Kind` values and `TestStage`.
- **The numbers** (design, reference data), as constants in the new
  `src/core/pressuretest.h`:

  | Name | Value | Meaning |
  |---|---|---|
  | `TestPressure` | 9 | bar, 1.5 × the working pressure (ADR 0014) |
  | `WorkingPressure` | 6 | bar (ADR 0014) |
  | `HoldSeconds` | 1800 | s, each stage (SP 40-102-2000 cl. 8.5) |
  | `StrokeLitres` | 0.045 | L a stroke pumps; the unit takes this much per bar of needle |
  | `StretchShare` | 0.1 | needle bars of water the pipes in reach hold per bar of their pressure |
  | `StretchSeconds` | 120 | s, the stretch's time constant |
  | `NeedleStep` | 0.01 | bar, the most the needle moves in one moment |

- **The laws** (design, "Pumping", "What lowers the needle", "The two
  stages"). The tests' hand-worked values come from these:
  - **Feeding.** The pump *feeds* its line when it is on, the line's first
    valve from the riser is shut, and the pump is below that valve. While
    it feeds, the pump's node is a network source at `m_needle`. While it
    doesn't, `m_needle` and the stretch are 0 and the pump is no source.
    The pump's port is never a pour while the pump is on it.
  - **The needle.** `needle()` is `m_needle` while the pump feeds, else the
    latest pressure at the pump's port; 0 without a pump. A stroke adds 1
    bar. A release takes 1 bar off; if that leaves 1e-9 or less, the
    needle and the stretch are both exactly 0. `holdsPressure()` is
    "feeds and `m_needle > 0`". The edit lock follows it, so a pump on a
    line still open to its riser locks nothing.
  - **Below "below".** The pump is below a line's first valve when its port
    is that valve's `out`, or its part comes after the valve in
    `lineParts(line)`, or it is a side part whose host does, or it is a
    manifold section or the manifold's end.
  - **Reach.** A node is in reach when the latest network's elements link
    it to the pump's node (either way, any state) and its latest pressure
    is above 1e-9. Riser water is never in reach: the shut first valve is
    no element, and plugged fixtures join nothing.
  - **The moment.** After each solve while the pump feeds:
    - `q` is the net L/min out of the pump's node over its elements (as
      `riserFlow`).
    - `p` is the highest pressure at the outlet node of any pipe in reach,
      0 if none.
    - `target` = `StretchShare · p`.
    - `rate` = `q / (60 · StrokeLitres) + |target − m_stretch| /
      StretchSeconds`, in bar/s.
    - The needle's moment ends at `elapsed + NeedleStep / rate`, or never
      if `rate` is 0.

    Over any `dt` within it:
    - `s' = target + (m_stretch − target) · e^(−dt / StretchSeconds)`;
    - `m_needle −= q · dt / (60 · StrokeLitres) + (s' − m_stretch)`;
    - `m_stretch = s'`.

    At the moment's end, if `m_needle < NeedleStep` both become exactly 0;
    then solve. A tick that ends inside a moment doesn't solve, so the
    result doesn't depend on the tick.
  - **Stages.** Stage 1 starts at the first solve with the needle at or
    above `TestPressure − 1e-9`. Stage 2 starts at the first solve after
    stage 1 with the needle at or below `WorkingPressure + 1e-9`. Each
    stage ends at its start plus `HoldSeconds`, with `elapsed` at or above
    the end less 1e-9, and moments are cut there.
  - **Worked values** (the core tests'):

    | Case | Value |
    |---|---|
    | Seep at the pump's node, needle 9, 0.1 s later | `9 − 0.1 · √(9/300) / 2.7` = 8.993585 |
    | The same seep, after 270 s | above 0 |
    | The same seep, after 282 s | exactly 0 |
    | Seep behind the holding reducer, 0.1 s | `9 − 0.1 · √(3/300) / 2.7` = 8.996296 |
    | Stretch with the pipes behind the reducer (p = 3), 300 s | `9 − 0.3 · (1 − e^−2.5)` = 8.724625 |
    | Pipes pumped at the needle (p = needle), 300 s | ≈ 8.2341 (±0.005) |
    | Pipes pumped at the needle, 1800 s | ≈ 9/1.1 = 8.1818 (±0.005) |
    | One stroke at 300 s, then 1500 s more | ≈ 10/1.1 = 9.0909 (±0.005) |
    | 10 strokes from 0 | nothing damaged |
    | 11 strokes from 0 | the 10-bar parts at 11 bar damaged, `damagePressure` 11.0 |
- **Object names** tests use, new in F12:
  - toolbar `pressureTestToolBar` and its action `pressureTestAction`;
  - dock `pressureTestDock`, holding the panel `pressureTestPanel`;
  - in the panel:
    - title `testTitleLabel`;
    - check boxes `meterCheck`, `portsCheck`, `inletsCheck`,
      `outletsCheck`, which the user can't toggle;
    - details `meterCheckDetail`, `portsCheckDetail`, `inletsCheckDetail`;
    - buttons `plugOutletsButton`, `attachPumpButton`, `pumpButton`,
      `releaseButton`, `detachPumpButton`;
    - labels `ratedBelowLabel`, `pumpLabel`, `needleLabel`, `stageLabel`,
      `timeLeftLabel`, `resultLabel`.
  - scene items by `data(PartItem::IdKey)`: the pump `"pump"`, its hose
    `"pump-hose"`, each lit port `"pump-port:<id>/<port>"`.
- **Texts** (English source, context in the last column), with ru and kk.
  ru follows the existing vocabulary: вставка (spacer), гаситель, отвод,
  стояк. kk does too: ендірме, сөндіргіш, саңылау, тік құбыр, желі. A
  native speaker reviews kk after F20.

  | English | ru | kk | Context |
  |---|---|---|---|
  | Pressure test | Опрессовка | Қысыммен сынау | MainWindow, PressureTestPanel |
  | Prepares the unit and tests it with a hand pump at %1, as plumbers do before the water goes on. | Подготовка узла и испытание ручным насосом при %1 — так сантехники проверяют узел перед пуском воды. | Торапты дайындап, қол сорғысымен %1 қысымда сынау — сантехниктер суды жіберер алдында осылай тексереді. | MainWindow |
  | Pressure test: cold line | Опрессовка: холодная линия | Қысыммен сынау: суық желі | PressureTestPanel |
  | Pressure test: hot line | Опрессовка: горячая линия | Қысыммен сынау: ыстық желі | PressureTestPanel |
  | Meter swapped for the spacer | Счётчик заменён вставкой | Есептегіш ендірмемен ауыстырылды | PressureTestPanel |
  | Gauges and arrestors off, ports plugged | Манометры и гасители сняты, отводы заглушены | Манометрлер мен сөндіргіштер алынды, саңылаулар бітелді | PressureTestPanel |
  | Inlet valves closed | Вводные краны закрыты | Кіріс крандары жабық | PressureTestPanel |
  | Fixture outlets plugged | Подводки к приборам заглушены | Аспаптарға баратын құбырлар бітелді | PressureTestPanel |
  | Still fitted: %1 | Ещё стоят: %1 | Әлі тұр: %1 | PressureTestPanel |
  | Open ports: %1 | Открытые отводы: %1 | Ашық саңылаулар: %1 | PressureTestPanel |
  | The cold line is open to its riser | Холодная линия открыта к стояку | Суық желі тік құбырға ашық | PressureTestPanel |
  | The hot line is open to its riser | Горячая линия открыта к стояку | Ыстық желі тік құбырға ашық | PressureTestPanel |
  | Plug the outlets | Заглушить подводки | Құбырларды бітеу | PressureTestPanel |
  | At %1 these parts would be above their rating: %2 | При %1 эти детали окажутся выше своего номинала: %2 | %1 қысымда бұл бөлшектер өз номиналынан асады: %2 | PressureTestPanel |
  | Attach the pump | Подключить насос | Сорғыны қосу | PressureTestPanel |
  | Pump on %1 | Насос на %1 | Сорғы: %1 | PressureTestPanel |
  | Pump | Качнуть | Айдау | PressureTestPanel |
  | Release | Сбросить | Түсіру | PressureTestPanel |
  | Take off the pump | Снять насос | Сорғыны алу | PressureTestPanel |
  | Pump to %1 | Накачайте до %1 | %1 дейін айдаңыз | PressureTestPanel |
  | Stage 1 of 2: hold at %1 | Этап 1 из 2: выдержка при %1 | Кезең 1/2: %1 қысымда ұстау | PressureTestPanel |
  | Let the pressure down to %1 | Сбросьте давление до %1 | Қысымды %1 дейін түсіріңіз | PressureTestPanel |
  | Stage 2 of 2: hold at %1 | Этап 2 из 2: выдержка при %1 | Кезең 2/2: %1 қысымда ұстау | PressureTestPanel |
  | %1 left | Осталось %1 | %1 қалды | PressureTestPanel |
  | Passed | Пройдена | Өтті | PressureTestPanel |
  | Failed | Не пройдена | Өтпеді | PressureTestPanel |
  | Sections | Участки | Бөліктер | PressureTestPanel |
  | untested | не испытан | сыналмады | PressureTestPanel |
  | Untested: %1 | Не испытаны: %1 | Сыналмағандар: %1 | PressureTestPanel |
  | Cold line: untested | Холодная линия: не испытана | Суық желі: сыналмады | PressureTestPanel |
  | Hot line: untested | Горячая линия: не испытана | Ыстық желі: сыналмады | PressureTestPanel |
  | Click a lit port to attach the pump | Щёлкните подсвеченный отвод, чтобы подключить насос | Сорғыны қосу үшін жарықталған саңылауды басыңыз | EditorScene |
  | Release the pressure first | Сначала сбросьте давление | Алдымен қысымды түсіріңіз | PressureTest |
  | Not ready for the test: %1 | Узел не готов к испытанию: %1 | Торап сынаққа дайын емес: %1 | PressureTest |
  | swap the meter for the spacer | замените счётчик вставкой | есептегішті ендірмемен ауыстырыңыз | PressureTest |
  | take off the gauges and arrestors and plug the ports | снимите манометры и гасители, заглушите отводы | манометрлер мен сөндіргіштерді алып, саңылауларды бітеңіз | PressureTest |
  | close the inlet valves | закройте вводные краны | кіріс крандарын жабыңыз | PressureTest |
  | plug the fixture outlets | заглушите подводки к приборам | аспаптарға баратын құбырларды бітеңіз | PressureTest |
  | %1 is disconnected for the pressure test | Прибор «%1» отключён на время опрессовки | «%1» қысыммен сынау кезінде ажыратылған | PressureTest |
  | above %1 | выше %1 | %1 жоғары | PressureTest |
  | %1 to %2 | от %1 до %2 | %1 мен %2 арасы | PressureTest |
  | below %1 | ниже %1 | %1 төмен | PressureTest |
  | the cold line | холодная линия | суық желі | PressureTest |
  | the hot line | горячая линия | ыстық желі | PressureTest |
  | pipe to %1 | подводка к прибору «%1» | «%1» құбыры | PressureTest |
  | Pressure test on the cold line: passed | Опрессовка холодной линии: пройдена | Суық желіні қысыммен сынау: өтті | PressureTest |
  | Pressure test on the hot line: passed | Опрессовка горячей линии: пройдена | Ыстық желіні қысыммен сынау: өтті | PressureTest |
  | Pressure test on the cold line: failed | Опрессовка холодной линии: не пройдена | Суық желіні қысыммен сынау: өтпеді | PressureTest |
  | Pressure test on the hot line: failed | Опрессовка горячей линии: не пройдена | Ыстық желіні қысыммен сынау: өтпеді | PressureTest |

  Formatting rules for these texts:
  - Pressures are `pressureText()` ("9.0 bar", Russian "9,0 бар").
  - Lists are joined by ", ", and the refusal's items by "; " (neither is
    translated).
  - A section's line is `"%1: %2"` (not translated).
  - The time left is `m:ss` from `std::ceil(stageTimeLeft())`, so 1800 s
    shows "30:00".
  - Fixtures are named with `fixtureName()`.

  New strings get into the `.ts` files with `cmake --build build --target
  update_translations`, never as part of every build (ADR 0011). Fill each
  new `<translation>` and drop its `type="unfinished"`.
  `translations_complete` stays green.
- **Pictures:** `resources/svg/ui/pressure-test.svg` (24×24 icon in the
  accent blue `#2a82da`, like `night-pressure.svg`) and
  `resources/svg/ui/hand-pump.svg` (the pump: a tank, a lever and a round
  gauge, drawn by hand). Both are original, with the SPDX header, readable
  on the dark and light themes at their size (ADR 0012), and listed in
  `ui_pictures` in `src/app/CMakeLists.txt`. The pump's view box is in mm
  (about 60 × 100), since `PartItem` draws a picture at its view-box size.
- **Screenshots** go to `build/screenshots/f12-<step>.png` through
  `saveScreenshot(window, u"f12"_s, u"<step>"_s)`. Look at each one.
- **Code style:** follow the existing files: an SPDX header (also in new
  SVGs), `[[nodiscard]]` on getters, a one-line comment on each declaration
  whose meaning isn't plain, and comments only where the logic isn't
  obvious.
- **Commits:** each task ends with a commit `F12: <what>`, the body ending
  with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Commit by
  path (`git commit -- <paths>`). Never push.
- **Build and test:** run `cmake --build build` and `ctest --test-dir build
  --output-on-failure` in the foreground, with a timeout of up to 600000 ms.
  For one binary: `ctest --test-dir build -R tst_pressuretest
  --output-on-failure`. Never wait for a run with a `pgrep -f` loop (it
  matches itself and never ends). Give every wait loop a deadline, and stop
  every background shell you started, by PID, before reporting.
- **GUI tests and the timer:** simulated time runs at ×1 in every window
  from its start. Every new GUI test clicks Pause first (copy the `pause()`
  helper of `tst_protecting.cpp`) and moves time only with
  `window->simulation().step()`.

## Review Focus

Five cases the spec implies but no scenario step names, most likely first.
Each has its test in the task named:

1. **The pump attached while its line is still open to the riser** (the
   valves left open after running water). The needle reads the riser's 4.0
   bar and a stroke is refused with "close the inlet valves". Edits are
   not locked, since the pump holds no water of its own. Once the valve is
   shut, the needle reads 0.0. Task 3,
   `tst_pressuretest::pumpOnAnOpenLineReadsTheRiser` (core).
2. **A language switch while a result shows.** The panel's result and the
   toolbar button follow at once. Task 6,
   `tst_pressuretest::resultFollowsTheLanguage`.
3. **Leaving the mode in the middle of stage 1.** The pump and its pressure
   go, the fixtures are connected again and all off, and the dock hides.
   The spacer, the plugs and the shut valves stay. Task 6,
   `tst_pressuretest::leavingTheModeMidTestDropsIt`.
4. **The pump's port taken away at 0 bar,** by a plug screwed on or the tee
   deleted. The pump comes off, with no pump left floating on the board.
   Task 2, `tst_pressuretest::pumpComesOffWhenItsPortGoes` (core).
5. **Undo after pumping.** Attaching, strokes and releases never reach the
   undo stack. Undo at 0 bar undoes the last design edit and drops the
   test, and above 0 it is refused. Task 5,
   `tst_pressuretest::undoNeverUndoesAStroke`.

---

### Task 1: The solve — a check valve passes no pressure backwards

**Files:**
- Modify: `src/core/hydraulics.cpp` (`converge`'s anchoring loop)
- Test: `tests/core/tst_hydraulics.cpp`

**Interfaces:**
- Consumes: nothing new.
- Produces: no new names. A `OneWay` element anchors its `to` from its
  `from`, never its `from` from its `to`, so a check valve with nothing
  feeding its inlet leaves that side at 0 bar.

- [ ] **Step 1: Write the failing tests**

  - `checkValvePassesNoPressureBackwards`: `Network{ .nodes = 3, .sources
    = { { 2, 9 } }, .elements = { { Loss, 0, 1, 0.01 }, { OneWay, 1, 2,
    0.01 } } }`. Assert `pressures[0]` and `pressures[1]` are 0, every flow
    is 0, and the solve settled.
  - `checkValveAtRestPassesItsInletsPressure` (forward, unchanged by the
    fix): sources `{ 0, 4 }`, elements `{ OneWay, 0, 1, 0.01 }, { Loss, 1,
    2, 0.01 }`, no outflow. Assert `pressures[1]` and `pressures[2]` are
    4.0, and the solve settled.

- [ ] **Step 2: Run them to see the first fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_hydraulics --output-on-failure`
  Expected: `checkValvePassesNoPressureBackwards` FAILS (`pressures[1]` is
  9 today). The second passes already: it pins what the fix must keep.

- [ ] **Step 3: Make the anchoring one-way for `OneWay`**

  In the `for (bool grew = true; grew;)` loop, a `OneWay` element only
  anchors `down` when `up` is anchored. Add a one-line comment: a check
  valve passes no pressure backwards, even with no water running.

- [ ] **Step 4: Run the whole suite**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. If any existing test's value changes, stop and report
  it to the owner (design, "The check valve").

- [ ] **Step 5: Commit** — `F12: a check valve passes no pressure backwards`

---

### Task 2: Core — the mode, plugging, the pump's port, the checks

**Files:**
- Create: `src/core/pressuretest.h` (the constants, `TestChecks`); add it
  to `hydrocore` in `src/core/CMakeLists.txt`
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Create: `tests/core/tst_pressuretest.cpp`. Modify: `tests/CMakeLists.txt`
  (`add_core_test(tst_pressuretest core/tst_pressuretest.cpp)`)

**Interfaces:**
- Produces, in `pressuretest.h`, the constants table above and:
  ```cpp
  struct TestChecks
  {
      QStringList meters;    // 1: meters still fitted (parts that count), partIds() order
      QStringList fitted;    // 2: gauges (a scale) and arrestors (softensKnock), partIds() order
      QList<PortRef> open;   // 2: ports open to the air, pumpPorts() order
      QList<Line> openLines; // 3: lines with parts not shut off from their riser, cold first
      bool plugged = false;  // 4: the outlets are plugged, or there is no fixture
      [[nodiscard]] bool ready() const; // all four ticked
  };
  ```
  - A port is *open* when it is in `pumpPorts()`, the pump isn't on it, and
    it is neither a manifold outlet whose valve is shut nor the `out` of a
    shut valve.
  - A line is *open* when it has line parts or a manifold, and either it
    has no valve, or its first valve from the riser is open, or the pump is
    on the line but not below that valve.
- Produces, on `Simulation`:
  - `bool setTestMode(bool on);` returns false if unchanged. Turning it
    off takes the pump off (and its water), reconnects the fixtures (all
    off) and drops the test. Solves.
  - `[[nodiscard]] bool isTestMode() const;`
  - `bool plugOutlets();` returns false outside the mode or when already
    plugged. It switches every running fixture off without a knock. Until
    the mode is left:
    - `isOn` is false and `setOn` returns false for every fixture, placed
      later or not;
    - a fault set on a fixture keeps its value but adds no opening;
    - a mixer joins nothing;
    - a cistern keeps its level.

    Solves.
  - `[[nodiscard]] bool isPlugged() const;`
  - `[[nodiscard]] QList<PortRef> pumpPorts() const;` returns every port
    of a placed part that nothing is screwed onto, as `build()` finds
    pours: no fitting joint and no pipe on it. The order is `partIds()`,
    then the type's ports. The pump's own port is included.
  - `bool attachPump(const PortRef &port);` returns false outside the
    mode, with a pump already on, or for a port not in `pumpPorts()`. The
    needle starts at 0. Solves.
  - `bool detachPump();` returns false without a pump. Its water goes with
    it and the test is dropped. Solves. The core doesn't refuse it above
    0; the app does (Task 5).
  - `[[nodiscard]] std::optional<PortRef> pump() const;`
  - `[[nodiscard]] Line pumpLine() const;` returns the line of the pump's
    part (a side part's host's line); `Cold` without a pump.
  - `[[nodiscard]] TestChecks testChecks() const;`
  - `[[nodiscard]] bool guardsTest(QStringView id, int outlet = 0) const;`
    is true when opening this valve would untick a check: a line's first
    valve from the riser, or a manifold outlet's valve with no pipe on it
    that the pump isn't on.
  - `reset()` also leaves the mode. Its comment says so.
  - On `Project::changed()`, before the solve, the pump comes off (its
    water too) if its port is no longer in `pumpPorts()`.

The core test file starts with:
- the helpers `add`, `addAt` and `addPipe`, and the `VERIFY_NEAR` macro
  (1e-3), copied from `tst_protection.cpp`;
- a `TestUnit` struct and a `testUnit(Project &)` builder for the cold
  line:
  - line parts in order: `bv` (ball-valve), `t1` (tee, side free), `f1`
    (y-strainer), `sp1` (meter-spacer), `cv` (check-valve), `prv` (reducer
    with a plug-1-4 on its side), `t2` (tee with a plug-1-2), then `m1`
    (manifold-2) and `cap` (manifold-cap);
  - a washing machine `wm` piped from `m1` outlet 1 (`ppr-20`, 8 m), its
    `pipe` id kept; outlet 2 has no pipe;
  - a `withMeter` flag puts a `meter` in place of the spacer.

  Valves start as the catalog says: `bv` shut, both outlets shut.

- [ ] **Step 1: Write the failing tests**

  - `modeTurnsOnAndOff`: `setTestMode(true)` returns true and
    `isTestMode()` is set; a second call returns false; `setTestMode(false)`
    returns true.
  - `plugOutletsDisconnectsTheFixtures`:
    - `bv`, outlet 1 and `wm` are on, so `fixtureFlow(wm) > 0`.
    - Outside the mode, `plugOutlets()` is false. In the mode it is true:
      `isOn(wm)` is false, `lastKnock().fixture` is still "", and
      `setOn(wm, true)` is false.
    - After `setTestMode(false)`: `isPlugged()` is false and
      `setOn(wm, true)` is true.
  - `aDisconnectedFixturesFaultDoesNotLeak`:
    - `bv` and outlet 1 are open. In the mode, plug the outlets.
      `setFault(wm, BurstHose)` returns true, but `leaks()` has no
      `"fault:" + wm`.
    - After `setTestMode(false)`, it has.
  - `pumpPortsAreThePortsNothingIsScrewedOnto`: equals
    `[{t1, "side"}, {m1, "outlet-2"}]`.
  - `attachPumpTakesOnlyAFreePort`:
    - Outside the mode, `attachPump({t1, "side"})` is false.
    - In the mode, `{t1, "in"}` is refused and `{t1, "side"}` is taken.
    - A second `attachPump` is false.
    - `pump()` is `{t1, "side"}` and `pumpLine()` is `Cold`.
  - `thePumpStopsItsPortPouring`: with `bv` open, `pours()` has `t1`'s
    side. After attaching the pump there, `pours()` is empty.
  - `pumpComesOffWhenItsPortGoes` (Review Focus 4):
    - The pump is on `{t1, "side"}`. A plug-1-2 added on `t1` (`addAt` with
      `.host = t1`) takes it off: `pump()` is `nullopt`.
    - In a second unit: removing `t1` does the same.
  - `meterCheck`: `withMeter` gives `meters == {meter}`; the spacer unit
    gives an empty list.
  - `gaugesAndArrestorsCheck`: a `gauge-6` in place of `prv`'s plug and an
    `arrestor` in place of `t2`'s give `fitted == {gauge, arrestor}`.
  - `openPortsCheck`:
    - Without the pump, `open == [{t1, "side"}]`. Opening `m1` outlet 2
      adds `{m1, "outlet-2"}`.
    - With the pump on `t1` and outlet 2 shut, the list is empty.
    - Removing `cap` gives `[{m1, "out"}]`.
  - `inletCheck`:
    - The pump on `t1` and `bv` shut: `openLines` is empty. `bv` open:
      `[Cold]`.
    - A hot line of one `ball-valve` and a `tee` adds `Hot` while its
      valve is open, and drops it once the valve is shut.
    - A cold unit with an extra tee above `bv`, and the pump on that tee:
      `[Cold]`, even with `bv` shut.
  - `outletsCheck`: with no fixtures, `plugged` is true. With `wm` it is
    false until `plugOutlets()`.
  - `readyNeedsAllFour`: ready only when every check above is ticked at
    once; it unticks with each one undone.
  - `guardsTestTheInletsAndTheBareOutlets`:
    - `guardsTest(bv)` and `guardsTest(m1, 2)` are true; `guardsTest(m1, 1)`
      (piped) is false.
    - With the pump on `{m1, "outlet-2"}`, `guardsTest(m1, 2)` is false.
    - A second ball valve lower on the line gives false.
  - `resetLeavesTheMode`: in the mode with the pump on, `reset()` leaves
    `isTestMode()`, `pump()` and `isPlugged()` all cleared.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_pressuretest --output-on-failure`
  Expected: FAIL on the assertions. Stubs return false, empty lists or
  `nullopt`.

- [ ] **Step 3: Implement**

  - The new state goes in members:
    - `bool m_testMode`, `bool m_plugged`;
    - `std::optional<PortRef> m_pump`;
    - `double m_needle`, `double m_stretch`, both 0 for now.
  - `build()`:
    - skips the pour for the pump's port;
    - skips a fault's opening while plugged.
  - The private helper `firstValve(Line)` returns the first valve from the
    riser, or "". `isBelowFirstValve()` follows the rule in Global
    Constraints. `testChecks()` and `guardsTest()` use both, and Task 3
    uses them again for feeding.
  - The constructor's `Project::changed` connection gets a slot that
    checks the pump's port, then solves.

- [ ] **Step 4: Run the tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass.

- [ ] **Step 5: Commit** — `F12: the test mode, plugged outlets, the pump's
  port and the four checks`

---

### Task 3: Core — strokes, release, the needle, leaks and the stretch

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_pressuretest.cpp`

**Interfaces:**
- Consumes: Task 2's `testChecks()`, `firstValve`, `isBelowFirstValve`.
- Produces, on `Simulation`:
  - `bool stroke();` returns false without a pump, when the pump doesn't
    feed, or when `!testChecks().ready()`. Otherwise it adds 1 bar and
    solves.
  - `bool release();` returns false unless `holdsPressure()`. It takes 1
    bar off, and at 1e-9 or less sets the needle and the stretch to
    exactly 0. Solves.
  - `[[nodiscard]] double needle() const;` and
    `[[nodiscard]] bool holdsPressure() const;` as defined in the laws.
  - `build()` makes the pump's node a source at `m_needle` while it feeds.
  - `step()` cuts moments at the needle's moment end and moves the needle
    and the stretch, by the laws. A solve that finds the pump not feeding
    sets `m_needle` and `m_stretch` to 0.

- [ ] **Step 1: Write the failing tests**

  In every test, the unit is ready unless the test says otherwise: in the
  mode, plugged, the pump on `{t1, "side"}`. A test that puts the pump on
  `{m1, "outlet-2"}` instead first screws a plug-1-2 onto `t1`, so that
  check 2 stays ticked. Tasks 4 and 5 do the same.
  - `strokesRaiseTheNeedleABarEach`:
    - After 9 strokes, `needle()` is 9.0, and so are `pressure(bv, "out")`
      and `pressure(cv, "in")`.
    - `pressure(prv, "out")` is 3.0, and `pressure(bv, "in")` is 4.0 (the
      riser, untouched).
  - `strokeRefusedUntilReady`: the `withMeter` unit refuses a stroke and
    the needle stays 0.0.
  - `releaseLowersABarAndEmptiesAtZero`:
    - Outlet 1 is open (the pipe is in reach behind the reducer). 9
      strokes, then `step(300)`.
    - One `release()` lowers the needle by exactly 1.0.
    - Releases until it returns false end with `needle()` exactly 0 and
      `holdsPressure()` false. After `step(600)` the needle is still
      exactly 0 (the stretch was let out).
  - `noPipeInReachNoStretch`: with both outlets shut, 9 strokes and
    `step(600)` leave the needle at exactly 9.0.
  - `seepAtThePumpsPort`:
    - Every seal of the joint `bv + '|' + t1` is set to `gasket`
      (`setJointChoice(key, { Plain, … })`). Check that it fits and leaks
      once pumped, as `tst_protection::wrongSealSeepsUnderPressure` does.
      The seep's node is `t1`'s `in`, which is the pump's node.
    - After 9 strokes and `step(0.1)`: 8.993585.
    - At 270 s in total the needle is above 0. At 282 s it is exactly 0,
      and `holdsPressure()` is false.
  - `seepBehindTheReducerDrawsThroughIt`: `t2 + '|' + m1` seeps in the same
    way. After 9 strokes and `step(0.1)`: 8.996296.
  - `stretchBehindTheReducer`:
    - Outlet 1 is open. After 9 strokes and `step(300)`: 8.724625.
    - After one stroke: 9.724625. After `step(1500)`: 9.7.
  - `stretchPumpedAtTheManifold`:
    - The pump is on `{m1, "outlet-2"}`, then outlets 2 and 1 are opened.
    - After 9 strokes and `step(300)`: about 8.2341, within 0.005. After
      `step(1500)`: 8.1818.
    - Second run: 9 strokes, `step(300)`, one stroke, `step(1500)`: 9.0909.
  - `tenthStrokeDamagesNothingEleventhDamagesTheCheckValve`:
    - After 10 strokes, `damagePressure(cv)` is 0.
    - After the 11th it is 11.0, and `leaks()` holds `"damage:" + cv`.
  - `overpumpedBelowTheReducerDamagesTheManifold`: with the pump on
    `{m1, "outlet-2"}` and outlet 2 open, 11 strokes give
    `damagePressure(m1)` 11.0 and `damagePressure(cv)` 0.
  - `pumpOnAnOpenLineReadsTheRiser` (Review Focus 1):
    - `bv` is open and the pump on `t1`: `needle()` is 4.0,
      `holdsPressure()` is false, and `stroke()` is false.
    - Once `bv` is shut, `needle()` is 0.0.
  - `needleMovesTheSameAtEveryTick`:
    - The unit has the `t2 | m1` seep and outlet 1 open. Three copies get 9
      strokes each.
    - The three runs step 600 s as `step(600)`, as 12000 steps of 0.05,
      and as 200 steps of 3.
    - The three needles agree within 1e-6.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_pressuretest --output-on-failure`
  Expected: FAIL on the assertions (the stubs refuse, the needle stays 0).

- [ ] **Step 3: Implement**

  - After each `settle()`, keep `q`, `target` and the moment's end
    (`m_needleUntil`, s) in members, by the laws.
  - In `step()`:
    - `moment = std::min(moment, m_needleUntil - m_elapsed)`;
    - move the needle and the stretch over each moment;
    - at the moment's end, apply the `NeedleStep` rule and solve, beside
      the existing `full || shut || stepped`.
  - The reach helper (nodes linked to the pump's node, pressure above
    1e-9) and the pump's flow (net out of its node) are private. Task 4
    reuses them.

- [ ] **Step 4: Run the tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass, `tst_simulation::everySolveKeepsTheLaws` included.

- [ ] **Step 5: Commit** — `F12: the pump feeds the line, stroke by stroke;
  leaks and the pipes' stretch lower the needle`

---

### Task 4: Core — the stages, the record and the result

**Files:**
- Modify: `src/core/pressuretest.h`, `src/core/simulation.h`,
  `src/core/simulation.cpp`
- Test: `tests/core/tst_pressuretest.cpp`

**Interfaces:**
- Consumes: Task 3's needle, reach and moments.
- Produces, in `pressuretest.h`:
  ```cpp
  enum class TestStage : std::uint8_t {
      None,     // no stroke since the test was last dropped
      Pumping,  // pumped, the needle not yet at TestPressure
      Holding,  // stage 1
      Lowering, // stage 1 over, the needle not yet down to WorkingPressure
      Working,  // stage 2
      Done      // the result is in
  };
  struct TestSection
  {
      QString above;      // the check valve or reducer above it; "" at the top
      QString below;      // the one below it; "" at the bottom
      double highest = 0; // bar, the most any of its ports held of the pump's water; 0: untested
  };
  struct TestResult
  {
      Line line = Line::Cold;      // the pumped line
      QList<Leak> leaks;           // what the pump's water reached that leaked, leaks()' order
      QList<TestSection> sections; // top to bottom
      QStringList untestedParts;   // the line's parts that held nothing, partIds() order
      QStringList untestedPipes;   // the line's pipes that held nothing, pipes() order
      [[nodiscard]] bool passed() const { return leaks.isEmpty(); }
  };
  ```
- Produces, on `Simulation`:
  - `[[nodiscard]] TestStage testStage() const;`
  - `[[nodiscard]] double stageTimeLeft() const;` returns the s left of
    the running stage; 0 outside `Holding` and `Working`.
  - `[[nodiscard]] TestResult testResult() const;` returns what the
    running or finished test recorded. With a pump on, it describes the
    pump's line even before a stroke: every section 0, every part and pipe
    untested. Without a pump, it is a default `TestResult`.
  - `[[nodiscard]] QStringList ratedBelow(double bar) const;` returns the
    parts in reach that the pump at `bar` would press strictly above their
    rating, in `partIds()` order. It is worked out on a separate solve with
    the source at `bar` and damages nothing. Empty unless the pump feeds.
  - signal `void testDone();` is emitted after the solve at which stage 2
    ended, after `solved()`.
  - A stroke at stage `None` or `Done` clears the record and starts
    `Pumping`.
  - The test is dropped (stage `None`, record cleared, outlines gone)
    when:
    - a `Project::changed()` comes;
    - a solve finds `!testChecks().ready()`;
    - the pump is attached or taken off;
    - the mode is left, or on `reset()`.
- The rules (design, "The result"):
  - **Recording.** At each solve while the stage is `Pumping` to
    `Working`, keep for every port of the pumped line's parts (by
    `"<id>/<port>"`) and every pipe of that line (by its outlet's node)
    the highest pressure while in reach. Also keep every opening of the
    latest network whose flow is at least `LeakingFlow` and whose node is
    in reach.
  - **The line's parts:** its line parts and their side parts, its
    manifold sections, and the manifold's end.
  - **Sections:** walk `lineParts(line)` top to bottom. A *cut* part is
    one whose type is `oneWay` or has a `setPoint`.
    - A cut part's upper port (its `in`, or its `out` when flipped) goes to
      the section above. Its lower port, the reducer's side port (which
      goes with `out`) and the part on that port go to the section below.
    - A part that isn't cut goes with all its ports and its side part.
    - The manifold sections and the end go to the last section.
  - **Untested:** a part none of whose ports held anything, and a pipe that
    held nothing. A check valve or reducer is tested if either side held
    pressure: the same rule.
  - **Result leaks:** in the order of the latest network's openings.
  - **Order within each solve:** record, then transitions, chained:
    `Pumping` → `Holding` → `Lowering` → `Working` → `Done`. A stage 1
    that ends with the needle already at or below 6 starts stage 2 at the
    same moment.

- [ ] **Step 1: Write the failing tests**

  The unit is the ready unit of Task 3 (the pump on `t1`, outlets shut)
  unless the test says otherwise.
  - `stageOneStartsWhenTheNeedleReachesNine`:
    - After 8 strokes the stage is `Pumping`. The 9th makes it `Holding`,
      with `stageTimeLeft()` 1800.
    - After `step(1000)`, 800 is left.
  - `theStagesRunHalfAnHourEach`:
    - Pump to 9, then `step(1800)`: `Lowering`, with 0 left.
    - Two releases (7.0): still `Lowering`. One more (6.0): `Working`, with
      1800 left.
    - `step(1799.9)`: `Working`. `step(0.1)`: `Done`, a `QSignalSpy` on
      `testDone` counts 1, and `testResult().passed()` holds.
  - `aLeakInStageOneStartsStageTwoAtItsEnd`:
    - The unit has the `bv | t1` seep. Pump to 9, then `step(1800)`: the
      stage is `Working` with 1800 left (the needle is long at 0).
    - `step(1800)`: `Done`, not passed. `leaks` is the joint's leak alone.
  - `aLeakThatStartsInStageTwoFails`:
    - Pump to 9, `step(1800)`, release to 6.0, then 5 strokes (11.0 bar):
      `cv` is damaged.
    - `step(1800)`: `Done`. `leaks` holds `"damage:" + cv`, and the test
      failed.
  - `stagesAreTheSameAtEveryTick`:
    - The unit has the `t2 | m1` seep and outlet 1 open. Three copies get 9
      strokes.
    - The copies step to 1799, 1801 and 3601 s, in single steps, in 0.05 s
      ticks and in 3 s ticks.
    - At each time the three agree on `testStage()`, and on `needle()` and
      `stageTimeLeft()` within 1e-6.
  - `sectionsReportTheHighestEachHeld`:
    - After 9 strokes, `sections` is
      `[{"", cv, 9.0}, {cv, prv, 9.0}, {prv, "", 3.0}]`.
    - Released to 5.0, the highests are unchanged.
    - `untestedParts` is empty. `untestedPipes == {pipe}`, because outlet 1
      is shut.
  - `aPipeJoinsTheTestWhenItsValveOpens`: with the needle at 9, opening
    outlet 1 makes `untestedPipes` empty.
  - `pumpedFromBelowTheCheckValveTheTopIsUntested`:
    - The pump is on `{m1, "outlet-2"}` and outlet 2 is opened. 9 strokes.
    - `sections` is `[{"", cv, 0}, {cv, prv, 3.0}, {prv, "", 9.0}]`.
    - `untestedParts` is exactly `bv`, `t1`, `t1`'s plug, `f1` and `sp1`,
      in `partIds()` order. The plug held nothing either.
  - `aLineWithoutCutsIsOneSection`:
    - The hot line is `ball-valve`, `tee`, `manifold-2` and `manifold-cap`,
      with the pump on the hot tee's side and the cold line empty.
    - `sections == [{"", "", 9.0}]` and `line == Hot`.
  - `ratedBelowNamesThePartsTheTestWouldDamage`:
    - With the pump on `t1`: `ratedBelow(9.0)` and `ratedBelow(10.0)` are
      empty; `ratedBelow(11.0) == {cv}`.
    - With the pump on outlet 2 and the outlet open:
      `ratedBelow(11.0) == {m1}`.
    - No damage results: `damagePressure(cv)` is 0.
  - `whatDropsTheTest`. Each case starts from a passed `Done` test,
    released to 0, then does one of these, and the stage is `None` with
    `leaks` empty:
    - `setJointChoice` on any joint;
    - opening `bv`;
    - `detachPump()`;
    - `setTestMode(false)`;
    - `reset()`.

    Opening outlet 1 (piped) keeps `Done`.
  - `aStrokeAfterTheResultStartsAgain`: after `Done`, one stroke gives
    `Pumping`, a cleared record and the needle up 1.0.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_pressuretest --output-on-failure`
  Expected: FAIL on the assertions.

- [ ] **Step 3: Implement**

  - A private `testWatch()` runs in `solve()` between `settle()` and
    `announce()`, and does the recording and the transitions.
  - `step()` also cuts moments at the running stage's end and solves
    there.
  - `testDone()` is emitted at the end of `solve()` when `testWatch()` has
    just reached `Done`.

- [ ] **Step 4: Run the tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass.

- [ ] **Step 5: Commit** — `F12: the two stages, the sections, the untested
  parts and the result`

---

### Task 5: App — the user actions and the test's refusals

**Files:**
- Modify: `src/core/useraction.h`
- Create: `src/app/pressuretesttext.h`, `src/app/pressuretesttext.cpp`;
  add them to `hydrobench_lib` in `src/app/CMakeLists.txt`
- Modify: `src/app/editor.h`, `src/app/editor.cpp`,
  `src/app/mainwindow.cpp` (calls `setSimulation`)
- Modify: `translations/hydrobench_*.ts` (the PressureTest context's
  refusals)
- Create: `tests/gui/tst_pressuretest.cpp`. Modify: `tests/CMakeLists.txt`
  (`add_gui_test(tst_pressuretest gui/tst_pressuretest.cpp
  gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)`)

**Interfaces:**
- Consumes: Tasks 2–4 (`holdsPressure`, `testChecks`, `guardsTest`,
  `isPlugged`, `alarmState`, `isMotorized`, `isOpen`).
- Produces:
  - `UserAction::Kind` gains, after `CleanStrainer`:
    - `PressureTest`, where `on` turns the mode on;
    - `PlugOutlets`;
    - `AttachPump`, where `outlet` is the port; update the field's comment;
    - `DetachPump`, `Stroke`, `Release`.
  - In `pressuretesttext.h`:
    ```cpp
    // The pressure test's own refusal of the action, asked after the gate: "Release the pressure
    // first", "Not ready for the test: …" or a disconnected fixture's hint; "" if none.
    [[nodiscard]] QString testRefusal(const Project &project, const Simulation &simulation,
                                      const UserAction &action);
    ```
    It returns "Release the pressure first" while
    `simulation.holdsPressure()` for:
    - every edit kind: `PlacePart` to `EditPipe`, `Undo` and `Redo`;
    - `DetachPump`;
    - `SetValve` with `on` when `guardsTest(id, valveOutlet)`;
    - `ResetController` when the alarm is `Shut` and a placed motorized
      valve that is shut is `guardsTest`.

    It also returns:
    - for `Stroke` with `!testChecks().ready()`: "Not ready for the test:
      " and the unticked checks' items, in order, joined by "; ";
    - for `SwitchFixture` while `isPlugged()`: "%1 is disconnected for the
      pressure test".

    Context "PressureTest".
  - `Editor`:
    - `void setSimulation(const Simulation *simulation);`
    - `allowed()` asks `testRefusal` after the gate. A refusal emits
      `hint(text)` and returns false.
    - `MainWindow` calls `setSimulation` right after making both.

- [ ] **Step 1: Write the failing tests** in `tests/gui/tst_pressuretest.cpp`

  Tasks 5 to 7 use these helpers:
  - `pause()`, copied from `tst_protecting.cpp`;
  - a `readyUnit(Project &, Simulation &)` builder, the core unit of
    Task 2 built through `Project`, in the mode, plugged, with the pump on
    `t1`.

  These tests make a `Project`, `Simulation`, `QUndoStack` and `Editor`
  directly, as `tst_editcommands` does, with `setSimulation`, and a
  `QSignalSpy` on `hint`.
  - `editsAreRefusedUnderPressure`:
    - After 9 strokes, `editor.place(…)` of a tee returns false, the hint
      is "Release the pressure first", and the part count is unchanged.
    - `editor.undo()` is refused with the same hint, and the stack's index
      is unchanged.
    - `allowed({DetachPump})` is refused with the same hint.
    - After releases to 0, the place goes through.
  - `strokeRefusedUntilReady`:
    - In the `withMeter` unit, `allowed({Stroke})` is false and the hint is
      "Not ready for the test: swap the meter for the spacer".
    - With `bv` open as well: "Not ready for the test: swap the meter for
      the spacer; close the inlet valves".
  - `inletsAndBareOutletsLockUnderPressure`:
    - At 9 bar, `allowed({SetValve, bv, 0, on = true})` and
      `{SetValve, m1, 2, on = true}` are refused with "Release the
      pressure first".
    - `{SetValve, m1, 1, on = true}` (piped) and `{SetValve, bv, 0,
      on = false}` are allowed. At 0 bar all four are allowed.
  - `resetOpeningTheInletIsRefusedUnderPressure`:
    - The cold line is a `motorized-valve`, then a tee with nothing below
      it. There is a `leak-controller` and a `floor-sensor` under the tee.
    - Outside the mode, the tee's free ports pour until the sensor is wet
      and the 10 s drive shuts the valve.
    - Mop. Enter the mode, screw a `plug-1-2` onto the tee's side, attach
      the pump on the tee's `out`, and pump 9 strokes.
    - `allowed({ResetController, controller})` is false with "Release the
      pressure first".
  - `disconnectedFixtureClickShowsTheHint`: once plugged,
    `allowed({SwitchFixture, wm, on = true})` is false and the hint is
    "Washing machine is disconnected for the pressure test".
  - `undoNeverUndoesAStroke` (Review Focus 5):
    - `editor.place` a tee on the hot line, then note the stack's count.
    - Attach, 9 strokes, release to 0: the count is unchanged.
    - `editor.undo()` removes the tee, and `testStage()` is `None`.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_pressuretest --output-on-failure`
  Expected: FAIL on the assertions (`testRefusal` stub returns "").

- [ ] **Step 3: Implement**, then update and fill the translations
  (PressureTest context rows used here).

- [ ] **Step 4: Run the tests**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass, `tst_gate` and `translations_complete` included.

- [ ] **Step 5: Commit** — `F12: the test's actions ask the gate; edits wait
  for the pressure to be released`

---

### Task 6: App — the toolbar, the dock and the panel

**Files:**
- Create: `resources/svg/ui/pressure-test.svg`
- Create: `src/app/pressuretestpanel.h`, `src/app/pressuretestpanel.cpp`
- Modify: `src/app/pressuretesttext.h/.cpp`, `src/app/conditiontext.h/.cpp`,
  `src/app/mainwindow.h/.cpp`, `src/app/CMakeLists.txt`
- Modify: `translations/hydrobench_*.ts`
- Test: `tests/gui/tst_pressuretest.cpp`, `tests/gui/tst_gate.cpp`

**Interfaces:**
- Consumes: Tasks 2–5.
- Produces:
  - In `pressuretesttext.h`:
    - `[[nodiscard]] QString sectionName(const Project &, const TestSection &, Line line);`
      gives "above CV1", "CV1 to PRV1", "below PRV1", or "the cold line".
    - `[[nodiscard]] QString testPipeName(const Project &, const QString &pipeId);`
      gives "pipe to Washing machine".
    - `[[nodiscard]] QString testDoneText(Line line, bool passed);`
  - In `conditiontext.h`:
    `[[nodiscard]] QString leakText(const Project &, const Simulation &, const Leak &leak);`.
    It is the existing keyed function's body; the keyed one now calls it.
    The result's leaks may no longer leak (a drained needle), so they are
    named from the `Leak` itself.
  - `class PressureTestPanel : public QWidget`, constructed with
    `(Project &, Simulation &, Editor &, QWidget *parent)`. It holds the
    object names above, refreshes on `solved()`, `advanced()`,
    `Project::changed()` and a language change, and has the signal
    `void attachPumpPressed();`.
    - Title: "Pressure test" without a pump, else the line's title.
    - The four checks, each with its detail while unticked:
      - meters and the fitted parts listed by designation;
      - open ports as their parts' designations, each once;
      - one line per open line.
    - `plugOutletsButton` is hidden once plugged.
    - `ratedBelowLabel` is shown only with a pump on and
      `ratedBelow(TestPressure)` not empty.
    - Without a pump, `attachPumpButton` shows. With one, `pumpLabel`,
      `needleLabel` (`pressureText(needle())`) and the Pump, Release and
      Take-off buttons show.
    - `stageLabel` reads:
      - "Pump to 9.0 bar" for `None` and `Pumping`;
      - the stage texts for `Holding`, `Lowering` and `Working`;
      - nothing for `Done`.
    - `timeLeftLabel` shows only in `Holding` and `Working`.
    - `resultLabel` shows only in `Done`. Its lines are:
      - "Passed" or "Failed";
      - two spaces and `leakText` for each leak;
      - "Sections";
      - two spaces and "%1: %2" for each section: its name, then
        `pressureText(highest)` or "untested";
      - "Untested: …" (parts by designation, then pipes by
        `testPipeName`), only when not empty;
      - "Cold line: untested" or "Hot line: untested", for the other line.
    - Each button asks `editor.allowed()` with its action, then calls the
      core: Plug the outlets, Pump, Release, Take off the pump. Attach the
      pump asks first, then emits `attachPumpPressed()`.
  - `MainWindow`:
    - `pressureTestToolBar` sits after `riserToolBar` in the same row. It
      holds `pressureTestAction`: checkable, with the icon, text beside
      the icon, and the tooltip.
    - The action's `triggered(bool on)` asks `allowed({PressureTest, .on =
      on})`, then calls `setTestMode(on)`. A refusal puts the check back.
    - `pressureTestDock` is a right dock holding the panel. It is tabified
      with `propertiesDock` and hidden at start.
    - On every `solved()`, `updateTestMode()` sets the action's check from
      `isTestMode()`. It shows and raises the dock in the mode and hides it
      outside. So New and Open, which reset the live state, leave the mode
      on screen too.
    - `testDone` shows `testDoneText(testResult().line, passed())` for
      `kHintTimeout`.
    - `retranslateUi()` covers the action and the dock's title.
    - If the Kazakh row overflows, the toolbar becomes
      `Qt::ToolButtonIconOnly` in every language, with the text kept as
      the tooltip. That is F11's rule.

- [ ] **Step 1: Write the failing tests**

  These tests open a `MainWindow`. They reach the editor with
  `findChild<Editor *>()`, as `tst_waterevents` does, and the project and
  simulation through the window's accessors.

  Task 8 reuses `buildScenarioUnit(MainWindow &)`, written here. It builds
  the unit through the editor and the pipe tool, as
  `tst_waterevents::buildScenarioUnit` does:
  - The cold line:
    - `ball-valve`;
    - the top `tee` with a `plug-1-2`;
    - `y-strainer`, `meter`, `check-valve`;
    - `reducer` with a `gauge-6`;
    - a `tee` with an `arrestor`;
    - `manifold-3` with a `manifold-cap`.
  - The hot line: `ball-valve`, `reducer` with a `gauge-6`, a `tee` with a
    `plug-1-2`, and `manifold-2` with a cap.
  - The pipes:
    - a kitchen mixer piped in PPR from cold outlet 1 and hot outlet 1;
    - a washing machine piped in metal-plastic from cold outlet 2.

    Those three outlet valves are clicked open. Cold outlet 3 stays free
    and shut.

  - `toolbarHoldsTheModeButton`:
    - `pressureTestToolBar` holds exactly `pressureTestAction`, which is
      checkable and has an icon.
    - The toolbar's y equals `riserToolBar`'s, and its x is greater.
  - `modeButtonShowsAndHidesThePanel`:
    - Clicking the action's button turns on `isTestMode()`, makes the panel
      visible, and leaves `propertiesDock` a tab beside it.
    - Clicking again turns the mode off and hides the dock.
  - `checksTickAsTheUnitChanges` uses the scenario unit with the cold ball
    valve clicked open:
    - At first, `meterCheck` and `inletsCheck` are unticked.
      `meterCheckDetail` reads "Still fitted: " and the meter's
      designation, and `inletsCheckDetail` reads "The cold line is open to
      its riser".
    - After the meter is swapped for the spacer (editor delete and place)
      and `bv` is shut on the board, both are ticked.
    - Screenshot `checks-half`.
  - `plugTheOutletsButton`: a click makes `isPlugged()` true, hides the
    button and ticks `outletsCheck`.
  - `refusedStrokeShowsWhatIsLeft`: with the meter still fitted, a click
    on Pump shows "Not ready for the test: swap the meter for the spacer"
    in the status bar, and `needleLabel` stays "0.0 bar".
  - `pumpingStartsStageOne`:
    - The ready unit, with the pump attached through the core.
    - Before the first click, `ratedBelowLabel` is hidden: no part in
      today's catalog is rated below 9 bar.
    - Nine clicks on Pump give `needleLabel` "9.0 bar", `stageLabel`
      "Stage 1 of 2: hold at 9.0 bar" and `timeLeftLabel` "30:00 left".
    - Screenshot `stage-1`.
  - `resultShowsAndHints`: through both stages, `resultLabel` holds
    "Passed", "Sections" and "Hot line: untested", and the status bar
    says "Pressure test on the cold line: passed".
  - `leavingTheModeMidTestDropsIt` (Review Focus 3):
    - In stage 1, click the mode's button: `pump()` is `nullopt`,
      `isPlugged()` false, and the dock hidden.
    - The spacer, the plugs and `bv`'s shut state are as they were.
  - `resultFollowsTheLanguage` (Review Focus 2): with a result showing,
    after switching to ru, `resultLabel` holds "Пройдена" and the action's
    text is "Опрессовка".
  - `newLeavesTheMode`: in the mode, File > New unchecks the action and
    hides the dock.
  - `toolbarRowFitsEveryLanguage`:
    - In en, ru and kk: `pressureTestToolBar->geometry().right() <=
      window->width()`, and no toolbar extension button shows.
    - Screenshots `toolbar-<lang>`.
  - In `tst_gate`, `pressureTestActionsAsk`: a refusing gate (the file's
    test gate) refuses each new kind in turn, and each refused click
    changes nothing:
    - the mode's button;
    - the panel's Plug the outlets, Attach the pump, Pump, Release and
      Take off the pump.

    The gate was asked with the right kind (and `on` for the mode).

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R "tst_pressuretest|tst_gate" --output-on-failure`
  Expected: FAIL on the assertions (the toolbar and panel are empty stubs).

- [ ] **Step 3: Implement**, draw the icon, then update and fill the
  translations.

- [ ] **Step 4: Run the tests and look at the screenshots**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. Open `f12-checks-half`, `f12-stage-1` and the three
  `f12-toolbar-*`. Check that the icon reads on the dark theme and that
  nothing is clipped.

- [ ] **Step 5: Commit** — `F12: the Pressure test toolbar, its dock and the
  checklist panel`

---

### Task 7: App — the board: picking the port, the pump, caps, dim fixtures, outlines

**Files:**
- Create: `resources/svg/ui/hand-pump.svg`
- Modify: `src/app/sceneitems.h/.cpp`, `src/app/editorscene.h/.cpp`,
  `src/app/mainwindow.cpp`, `src/app/CMakeLists.txt`
- Modify: `translations/hydrobench_*.ts` (the pick hint)
- Test: `tests/gui/tst_pressuretest.cpp`

**Interfaces:**
- Consumes: Tasks 2–6 (`attachPumpPressed`, `pumpPorts`, `pump`, `needle`,
  `isPlugged`, `testResult`, `testStage`).
- Produces:
  - `PipeItem::setCapped(bool)` and `[[nodiscard]] bool isCapped() const`
    draw a cap across the route's last point (the fixture end) in the text
    colour.
  - `PartItem::setFlagged(bool)`, `isFlagged()` and
    `JointItem::setFlagged(bool)`, `isFlagged()` draw an outline in the red
    of a joint that doesn't fit.
  - `EditorScene::startPumpPick()`:
    - It lights a ring at every port of `pumpPorts()`, drawn as the pipe
      tool's port rings are, with `data` `"pump-port:<id>/<port>"`. It
      emits `hint` "Click a lit port to attach the pump".
    - A click on a lit port asks `allowed({AttachPump, .outlet = port})`,
      then calls `attachPump`.
    - Escape, a click elsewhere, leaving the mode or
      `dropTransientState()` cancels the pick.
    - `MainWindow` connects the panel's `attachPumpPressed` to it.
  - On every `solved()` and `advanced()` the scene shows the pump while
    `pump()` is set:
    - a `PartItem` of `:/svg/ui/hand-pump.svg` with `data` `"pump"` and no
      designation, beside its port on the side away from the other line,
      never overlapping the part it is on;
    - its reading, `pressureText(needle())`, set with `setReading`;
    - a `"pump-hose"` line from the port to the picture.
  - While `isPlugged()`, each fixture's item has opacity 0.4 and each
    pipe is capped.
  - While `testStage() == Done` and the test failed, each result leak is
    flagged: a joint's `JointItem` by its key, a damaged part's `PartItem`.
  - A click on a disconnected fixture's button goes through `switchPressed`
    as now. Task 5's refusal shows the hint.

- [ ] **Step 1: Write the failing tests**

  - `attachPumpLightsThePorts`:
    - In the ready unit without the pump, a click on `attachPumpButton`
      makes one `"pump-port:…"` item per `pumpPorts()` entry. Screenshot
      `ports-lit`.
    - A click at `viewportPoint(portPosition(t1, "side"))` attaches the
      pump there: the rings are gone, and `sceneItem(scene, "pump")` and
      `"pump-hose"` exist.
    - The pump's rect doesn't intersect `t1`'s. Its reading text is "0.0
      bar".
  - `escapeCancelsThePick`: after the button and then Escape, there are no
    rings and no pump.
  - `pumpReadingFollowsTheNeedle`: after nine Pump clicks the pump's
    reading is "9.0 bar". Screenshot `pump-on-board`.
  - `pluggedFixturesAreDimmedAndPipesCapped`:
    - After Plug the outlets, `wm`'s item has opacity below 1 and its
      `PipeItem::isCapped()` is true.
    - After the mode is left, the opacity is 1 and the pipe not capped.
  - `disconnectedFixtureClickShowsTheHintOnTheBoard`: a click on `wm`'s
    button shows "Washing machine is disconnected for the pressure test"
    in the status bar, and `isOn(wm)` stays false.
  - `failedLeaksAreOutlined`:
    - The `t2 | m1` joint seeps. Through both stages, its `JointItem` is
      flagged. Screenshot `failed`.
    - Setting its seals right through the editor at 0 bar unflags it.

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_pressuretest --output-on-failure`
  Expected: FAIL on the assertions.

- [ ] **Step 3: Implement**, draw the pump, then update and fill the
  translations.

- [ ] **Step 4: Run the tests and look at the screenshots**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: all pass. Open `f12-ports-lit`, `f12-pump-on-board` and
  `f12-failed`. Check that the pump, its hose and its reading read clearly
  on the dark theme, and that the caps and the dimming show.

- [ ] **Step 5: Commit** — `F12: the pump on the board, plugged fixtures and
  the failed joints outlined`

---

### Task 8: Acceptance — the scenario, ADR 0028, the roadmap, smoke test, gates

**Files:**
- Test: `tests/gui/tst_pressuretest.cpp`
- Create: `docs/adr/0028-pressure-test.md`. Modify: `docs/adr/README.md`
- Modify: `docs/roadmap.md`

**Interfaces:**
- Consumes: everything above.

- [ ] **Step 1: Write the scenario tests** (design, "Scenario test")

  Each case builds Task 6's scenario unit with `buildScenarioUnit`. Time
  moves with `step()` after `pause()`. Screenshots at each step, named in
  each case below.
  1. `scenarioMeterStillFittedIsRefused`:
     - Turn the mode on and click Plug the outlets.
     - Swap both gauges for plug-1-4s and the arrestor for a plug-1-2.
     - Delete the top tee's plug, then Attach the pump on its side by
       clicks.
     - Checks 2–4 are ticked and check 1 isn't. A click on Pump shows
       "Not ready for the test: swap the meter for the spacer", and the
       needle stays "0.0 bar".
     - Screenshot `scenario-1-refused`.
  2. `scenarioCleanUnitFromTheTopPasses`:
     - From case 1's state, swap the meter for the spacer.
     - Nine Pump clicks give "9.0 bar" and stage 1.
     - After `step(300)` the needle is about 8.72 (within 0.01). One more
       click gives about 9.72.
     - Step to the end of stage 1. Release until stage 2 starts, then step
       1800.
     - `resultLabel` holds "Passed", "above CV1: 9.7 bar", "CV1 to PRV1:
       9.7 bar", "below PRV1: 3.0 bar" and "Hot line: untested", with the
       designations from `project.designation()`.
     - Screenshots `scenario-2-stage-1`, `scenario-2-passed`, and the panel
       in ru and kk (`scenario-2-passed-ru`, `scenario-2-passed-kk`).
  3. `scenarioFlaxOnAUnionFails_data` / `scenarioFlaxOnAUnionFails`:
     - The rows are "above" (the `check-valve | reducer` joint) and "below"
       (the `reducer | tee` joint).
     - Each joint is set to the union way and its nut's seal to
       `flax-paste`, through `editor->setJointWay` and
       `editor->setSealing`. Check that `setJointWay` returns true and
       that the joint fits.
     - From case 2's prepared state, pump nine times, then `step(6)`. The
       needle is below 8.7 above the reducer, and below 8.85 below it.
     - Through both stages the result is "Failed". It lists the joint's
       `leakText`, and its `JointItem` is flagged.
     - Screenshot `scenario-3-failed-<row>`.
  4. `scenarioFromAManifoldOutletLeavesTheTopUntested`:
     - From a passed case 2: release to 0 and take off the pump.
     - Screw a `plug-1-2` back on the top tee, Attach the pump on cold
       outlet 3, then click that outlet's valve open.
     - Nine strokes, `step(300)`, one stroke, then both stages.
     - The sections read: "below PRV1: 9.2 bar", "CV1 to PRV1: 3.0 bar",
       "above CV1: untested".
     - `testResult().untestedParts` is exactly the ball valve, the top
       tee, its plug, the strainer and the spacer, in `partIds()` order.
       The "Untested: " line shows their designations, then no pipe.
     - Screenshot `scenario-4-untested`.
  5. `scenarioFixingTheJointPasses`:
     - After case 3's "below" row, release to 0.
     - Set the nut's seal back to its default sealing through the editor.
       The outline goes.
     - Pump and hold again: "Passed".
     - Screenshot `scenario-5-passed`.

- [ ] **Step 2: Run them**

  Run: `cmake --build build && ctest --test-dir build -R tst_pressuretest --output-on-failure`
  Expected: PASS. Tasks 1–7 built everything. A failure here is a bug in
  them: fix the code, never the expected values.

- [ ] **Step 3: Write ADR 0028 "Pressure test"**

  Use the format of ADR 0027 (Status Accepted, Date 2026-12-16, Context,
  Decision, Consequences). Record:
  - the pump as a third source, and feeding;
  - 45 mL and 1 bar a stroke, Release, and the exact 0;
  - the stretch law and the needle's moments;
  - the four checks and the edit lock that follows the pump's own water;
  - the stages and the record (the pump's water only, highest per
    section, untested parts);
  - the check valve's fix;
  - the new live state (never saved or undone), the six user actions, the
    toolbar and the dock;
  - the reference data rows from the design.

  Add its row to `docs/adr/README.md`. Add "amended by
  [0028](0028-pressure-test.md)" to the Status column of rows 0014, 0018,
  0023, 0024 and 0025.

- [ ] **Step 4: Update the roadmap**

  - F12's entry gets the "Design: … Plan: …" line, as F11's has.
  - It gets the owner's choices: every check before pumping, stroke by
    stroke, one line per test.
  - "in the Simulation toolbar" becomes "on a toolbar of its own after the
    Risers toolbar (owner-approved)".
  - The table row gets ☑.

- [ ] **Step 5: Smoke-test the real binary and run the gates**

  Run:
  - `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3; import -window root build/screenshots/app-f12.png; kill $!'`.
    Open it: the new toolbar is in the row.
  - `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
  - The Clang scratch build from `docs/windows-ci.md` builds.
  - `scripts/quality_gates.sh` passes all six gates.

  Look at every `build/screenshots/f12-*.png` once more.

- [ ] **Step 6: Commit** — `F12: scenario test, ADR 0028; mark F12 done`
