# F15 Reading the Results Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** With "Show engineering details" on, a Results panel under the board shows every object's
pressure and flow against its limits, and a timed log of what happened in the unit.

**Architecture:**
- **The simulation reports, the app words.** `Simulation` gets one new signal, `logged(event)`. It
  queues each action and each problem's start and end with the moment's time and numbers.
- **The table is a core function,** `resultRows()`: rows, order, limits, states and marks.
- **The app** gets a table, a log view, a panel with two tabs, a dock and View → Results.

**Order:** 1–2 the table in the core; 3–4 the log in the core; 5 texts; 6–7 the two tabs; 8 the
window; 9 acceptance.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt`, Qt Test offscreen, CTest, Ninja; `build/`.

**Spec:** `docs/superpowers/specs/2026-12-21-f15-reading-the-results-design.md`, approved
2026-12-21. Read it first: its "Rows", "Columns", "State and marks", "What gets a line" and "Rules"
are the requirements, and this plan doesn't repeat them all. Also ADRs 0023–0025, 0027–0029, 0032
and 0033. Port sources (git-ignored, read before writing, never copy a file whole):
`electricity/src/core/results.*`, `electricity/src/app/{resultspanel,eventtext}.*`,
`electricity/tests/{core,gui}/tst_results.cpp`.

**When work starts:** copy this file to
`docs/superpowers/plans/2026-12-21-f15-reading-the-results.md` and commit it on the existing branch
`f15-reading-the-results`.

**How to run it (recommended):** subagent-driven, as for F10–F14. Nine tasks lean on each other's
interfaces, and a wrong log line is easy to miss without a reviewer after each task.

## Global Constraints

- **Layers (ADR 0006).** What gets a line, its numbers and order, and the table's rows, numbers,
  states and marks in `hydrocore`; words, colours and widgets in `hydrobench_lib`.
- **TDD (CLAUDE.md).** Test first, seen failing *on its assertion*. A compile error is not red, so a
  new function first gets a stub returning an empty value. Fix the code, never the test.
- **No existing test changes.** If one fails, stop and report it with the reason; the owner decides.
- **`conditions()` gets no new kinds,** and the status bar's texts stay word for word.
- **With details off the window is exactly today's.**
- **Weak** is `round(100 × pressure) < round(100 × minimum)`; **no water** is `round(100 × pressure)`
  equal to 0. Only while the fixture runs.
- **"Water flows"** means at least `MinShownFlow` (0.05 L/min).
- **MSVC (docs/windows-ci.md).** `u"…"_s` or `QStringLiteral` everywhere;
  `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing; never split a `u"…"_s` literal over two
  lines; no local that hides a member; every path of a helper returns; test file names without
  `< > : " | ? *`.
- **Style.** SPDX header on new files; `clang-format -i` on every changed C++ file in each task;
  comments only where the logic isn't obvious.
- **Translations.** Every new text gets ru, kk and en in the task that adds it:
  `cmake --build build --target update_translations`, fill `translations/hydrobench_{ru,kk,en}.ts`,
  keep `translations_complete` green. Lines that start with a name use the form
  "%1: включение" / "%1: қосылды", so that no word has to agree with the name's gender.
- **GUI tests.** Offscreen, `useTemporarySettings()` in `initTestCase`, `clearSettings()` in `init`,
  real clicks and keys, screenshots through `saveScreenshot(widget, u"f15"_s, u"<step>"_s)`; open
  each one and look.
- **Shells.** Foreground with a timeout; no `pgrep -f` loops; stop every shell you started, by PID.
  - `cmake --build build`
  - `ctest --test-dir build --output-on-failure -R '^<name>$'`
  - For a full run, `-L core` and `-L gui` can go side by side. A GUI test that fails only under that
    load is reported too, not waved through.
- **Commits.** By path: `git add -- <paths> && git commit -m "<msg>" -- <paths>`, ending with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never push. Never edit `CLAUDE.md`.

## Review Focus

1. **Clear, then delete something that leaks.** No earlier line knows its name any more, and the new
   line must still read "M1 removed", not " removed". Task 7: `clearedLogStillNamesWhatIsDeleted`.
2. **A replaced part that breaks again at once.** Two lines, "M1 replaced" and the new leak, not one
   or none. Task 4: `replacedAndBrokenAgain`.
3. **A language switch after an object is gone.** The line about a deleted dishwasher must be wholly
   in the new language, its name too. Task 7: `deletedFixtureIsRenamedByLanguage`.
4. **Reading old lines while new ones arrive.** The list must not jump to the end. Task 7:
   `scrolledUpStaysPut`.
5. **A riser set to 0 bar, or an empty unit.** "0.00 bar" and "no water", or no rows at all; no NaN,
   no warning. Task 1: `aRiserAtZeroGivesNoWater`, `emptyUnitHasNoRows`.

---

### Task 1: Core: the table's rows, order and numbers

**Files:**
- Create: `src/core/results.{h,cpp}`, `tests/core/tst_results.cpp`, `tests/core/tutorialunit.h`
- Modify: `src/core/simulation.{h,cpp}`, `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces (produces):**
```cpp
// simulation.h
enum class Supply : std::uint8_t { Off, Enough, Weak, NoWater };
// A running fixture against its minimum, both as shown, to two decimals; Off while it doesn't run.
[[nodiscard]] Supply supply(QStringView fixtureId) const;
// L/min into a manifold section at its left end: what goes on to the next section, out through its
// outlets, and out of its own damage.
[[nodiscard]] double sectionFlow(QStringView sectionId) const;

// results.h
struct ResultState; // Task 2
struct ResultRow
{
    enum class Group : std::uint8_t { Fixtures, Pipes, Cold, Hot };
    Group group = Group::Fixtures;
    QString object;                     // as Project::value() names it
    double pressure = 0;                // bar: the only one, or the upper, left or manifold end's
    std::optional<double> pressureTo;   // bar: the other end's; a stopped mixer's hot inlet
    std::optional<double> lost;         // bar along the flow, never below 0; none while none flows
    std::optional<double> limit;        // bar: the rating, or a fixture's minimum
    std::optional<double> flow;         // L/min, below 0 towards the riser; a fixture's while it runs
    std::optional<double> designFlow;   // L/min, a running fixture's
    QList<ResultState> states;          // Task 2; worst first
};
[[nodiscard]] QList<ResultRow> resultRows(const Project &project, const Simulation &simulation);

// tutorialunit.h, inline
const Project &tutorialUnit();          // the tutorial's finished unit (page 23), built once
void openEverything(const Project &project, Simulation &simulation); // inlet and outlet valves
QString fixtureOf(const Project &project, const QString &type);
QString partNamed(const Project &project, const QString &designation);
```
`build()` names an outlet's element `portKey(section, "outlet-n")`, so `sectionFlow()` can read it.
Tests take the unit with `project.replace(tutorialUnit())`, which starts at 0 s with all valves shut.

- [ ] **Step 1: Write the failing tests** (`tst_results`, numbers within 0.005; measured on today's code).
  "Three on" is: everything open, then `bath-mixer`, `washing-machine`, `dishwasher` on.
  - `rowsFollowTheUnit`: fixtures kitchen, washbasin, bath, toilet, washing machine, dishwasher; nine
    pipes in that order, cold before hot; Cold: riser, BV1, MV1, F1, WM1, CV1, T1, PRV1, T2, WA1, M1,
    M2, C1; Hot: riser, BV2, MV2, F2, WM2, CV2, T3, PRV2, T4, WA2, M3, C2. No gauge has a row.
  - `numbersOfThreeFixtures`, three on:
    - dishwasher: pressure 1.888, limit 1.96, flow 11.778, design flow 12, no `lost`;
    - its pipe: 2.009 → 1.888, lost 0.121, limit 20, flow 11.778;
    - PRV1: 3.550 → 2.091, lost 1.458, limit 16, flow 21.311;
    - cold riser: 4.0, flow 21.311, no limit;
    - M1: 2.081 → 2.077, flow 21.311; M2: flow 23.776, lost 0.
  - `weakIsJudgedAsShown`, three on: the dishwasher is `Weak`; the washing machine, at 1.959 bar, is
    `Enough`; the toilet is `Off`.
  - `restLosesNothing`: everything open, all off: PRV1 is 4 → 3 without `lost`. BV1 shut: 4 → 0
    without `lost`.
  - `aStoppedMixerShowsBothInlets`: M1's outlet 3 shut: the bath mixer has 0 and 3.
  - `aFlippedPartReadsTopDown`: F1 flipped: its pressure is that of its upper end, its flow above 0.
  - `limitsAreTheUnitsOwn`: the dishwasher's minimum set to 1.5: limit 1.5 and `Enough`; its pipe's
    rating set to 12: limit 12.
  - `aRiserAtZeroGivesNoWater`: both risers' day pressure 0, three on: `NoWater`, every number finite.
  - `emptyUnitHasNoRows`: no parts, no rows, so a bare riser has none either.
- [ ] **Step 2: Run** `ctest … -R '^tst_results$'`. Expected: fails on the assertions.
- [ ] **Step 3: Implement** the three functions and add the files to both `CMakeLists.txt`.
- [ ] **Step 4: Run** `tst_results`, `tst_simulation`, `tst_hydraulics`. Expected: pass.
- [ ] **Step 5: Commit:** "F15: the results table's rows and numbers".

### Task 2: Core: states, marks and leaking joints

**Files:** Modify `src/core/results.{h,cpp}`; Test: `tests/core/tst_results.cpp`

**Interfaces (produces):**
```cpp
struct ResultState
{
    // In the order a row lists them, worst first.
    enum class Kind : std::uint8_t {
        Broken, Leaks, BurstHose, Drips, Pours, NoWater, Weak, FlowsBack, Clogged,
        MeshOpen, Open, Shut, OutletsOpen, On, Off, Filling, Plugged, NightPressure, PressureDrop
    };
    Kind kind = Kind::On;
    double value = 0;      // Broken: bar it broke at; the leaks and Pours: L/min; MeshOpen: open share
    double rated = 0;      // Broken: bar, its rating then
    QList<int> outlets{};  // OutletsOpen, from 1
    friend bool operator==(const ResultState &, const ResultState &) = default;
};
enum class Mark : std::uint8_t { None, Warning, Fault };
[[nodiscard]] Mark mark(const ResultRow &row); // Fault: Broken to Pours; Warning: NoWater to Clogged
```

Rules the spec leaves open:
- `On` is left out beside `Weak` or `NoWater`; `Filling` stays.
- `MeshOpen` shows once the share is below 1; `Clogged` stands beside it at `CloggedShare` or less.
- A section with no outlet open is `Shut`.
- A fault that lets no water out (its valve is shut) has no state.
- The cold riser during a drop shows only `PressureDrop`, as the night doesn't reach it.
- A leaking joint's row: a side joint's right after its host, any other's right before its lower or
  right part. Its pressure is its `b` port's, its flow the sum of its leaks.

- [ ] **Step 1: Write the failing tests.**
  - `fixtureStates`, three on: dishwasher `{Weak}`, washing machine `{On}`, kitchen mixer `{Off}`; the
    cistern flushed: `Weak, Filling` or `Filling`, by its supply.
  - `valveAndSectionStates`: BV1 `Open`, then `Shut`; M1 with outlets 1 and 3 open `{1, 3}`; none open
    `Shut`.
  - `waterFlowingBack`, three on: the bath's cold pipe has flow −2.465, lost ≥ 0, `FlowsBack`,
    `Mark::Warning`.
  - `brokenPartKeepsItsNumbers`: M1's rating set to 2.5 with everything open and off: `Broken` at 3,
    rated 2.5, then `Leaks`; `Mark::Fault`. Its rating raised to 10: unchanged.
  - `meshStates`: F1's litres to clog set to 10, water run until it has caught 10 L: `MeshOpen` 0.9,
    `Mark::None`; 50 L: `Clogged, MeshOpen` 0.5, `Mark::Warning`.
  - `leakingJointHasARow`: the nut above CV1 sealed with flax: a row between WM1 and CV1, `Leaks`,
    limit 10, `Mark::Fault`; BV1 shut: gone. A side joint sealed wrong: its row follows its host.
  - `burstHoseAndPour`: the hose burst: `BurstHose` with 31.67 L/min; its valve shut: no such state.
    A lone open ball valve on the riser: `Pours`.
  - `riserEvents`: night: both `NightPressure`; with the drop too: cold only `PressureDrop`.
  - `pluggedFixtures`: test mode on, outlets plugged: every fixture `{Plugged}`.
- [ ] **Step 2: Run,** see them fail. **Step 3: Implement.** **Step 4: Run** `tst_results`: pass.
- [ ] **Step 5: Commit:** "F15: the results table's states and marks".

### Task 3: Core: the log of actions

**Files:**
- Create: `src/core/simulationevent.h`, `src/core/simulationlog.cpp` (the log's members of
  `Simulation`; `simulation.cpp` is long enough), `tests/core/tst_eventlog.cpp`
- Modify: `src/core/simulation.{h,cpp}`, `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces (produces):**
```cpp
// Why something leaks, as it was at that moment, so that a text stays true after an edit.
struct LeakCause
{
    SealingFault sealing = SealingFault::None; // LeakKind::Joint: its first wrong seal's
    FixtureFault fault = FixtureFault::None;   // LeakKind::Fault
    std::optional<Break> broke{};              // the three kinds of damage
    QString fitting{};                         // LeakKind::JointDamage: the weakest, by catalog id
};
struct SimulationEvent
{
    enum class Kind : std::uint8_t {
        // actions
        ValveOpened, ValveShut, SwitchedOn, SwitchedOff, KnockedOff, Flushed, FaultSet, FaultRemoved,
        Mopped, ControllerReset, StrainerCleaned, Replaced, NightOn, NightOff, DropOn, DropOff,
        TestModeOn, TestModeOff, OutletsPlugged, PumpAttached, PumpDetached,
        // what the unit does
        TankFull, ValvesShut, TestPumping, TestHolding, TestLowering, TestWorking, TestPassed,
        TestFailed, TestDropped,
        // problems (Task 4)
        LeakStarted, LeakEnded, PourStarted, PourEnded, Broke, Mended, SensorWet, SensorDry,
        AlarmRaised, BackflowStarted, BackflowEnded, Clogged, Unclogged, WeakSupply, NoWater,
        SupplyBack, Removed
    };
    Kind kind = Kind::ValveOpened;
    double time = 0;       // simulated s
    QString object{};      // as Project names it; a riser's id for Backflow…; "" for none
    int outlet = 0;        // Valve…, PumpAttached, Pour…: n of "outlet-<n>", else 0
    QStringList objects{}; // ValvesShut, ControllerReset: the valves
    Line line = Line::Cold;                    // Test…: the pumped line
    double bar = 0;        // the pressure the text names; Night…, Drop…: the cold riser's now
    double hotBar = 0;     // Night…: the hot riser's now
    double limit = 0;      // bar: Broke: the rating; WeakSupply: the minimum
    double flow = 0;       // L/min: PourStarted
    FixtureFault fault = FixtureFault::None;   // FaultSet
    LeakKind leak = LeakKind::Joint;           // LeakStarted
    LeakCause cause{};                         // LeakStarted
    Knock knock{};                             // KnockedOff
};
// simulation.h: Break, Knock and the enums they need move to simulationevent.h, names unchanged.
signals:
    // Each thing that happened, in order, with its moment's time and numbers (F15): an action before
    // what it causes. Before the solved() or advanced() of the same change.
    void logged(const SimulationEvent &event);
```

How: private `log(SimulationEvent)` stamps `m_elapsed` and queues; `watch()` ends by emitting the
queue. An action is queued before the solve it causes; `setOn()` queues after `knock()`, which decides
between `SwitchedOff` and `KnockedOff`. In `step()`, events are queued after `m_elapsed` has moved.
`forget()` empties the queue and logs nothing.

- [ ] **Step 1: Write the failing tests** (`tst_eventlog`; a helper turns a `QSignalSpy` into kinds).
  - `eachActionHasItsLine`: one row per action kind above, with its object and outlet.
  - `whatChangesNothingHasNone`: opening an open valve, cleaning a clean strainer, mopping a dry
    floor, a second `plugOutlets()`; and placing, moving and flipping a part.
  - `aKnockReplacesTheSwitchOff`: three on, washing machine off: one `KnockedOff`, cold line, spike
    1.473, peak 3.958, arrestor WA1. The toilet flushed: `Flushed`, later `TankFull`.
  - `nightDuringADrop`: drop on: `DropOn` 1.5; night on: `NightOn` 1.5 and 7.5; drop off: `DropOff`
    7.5; night off: `NightOff` 4 and 4.
  - `stagesOfATest`: the tutorial at page `test-fix`, `finishStep()`: of the `Test…` kinds exactly
    `TestPumping, TestHolding, TestLowering, TestWorking, TestPassed`, line hot, single strokes
    unnamed. An edit while holding: `TestDropped`. Leaving the mode while pumping: `TestModeOff`,
    then `TestDropped`.
  - `replaceStartsQuiet`: `project.replace()`: no event from the unit before; `elapsed()` is 0.
- [ ] **Step 2: Run,** see them fail. **Step 3: Implement.**
- [ ] **Step 4: Run** `tst_eventlog`, `tst_simulation`, `tst_events`, `tst_protection`,
  `tst_pressuretest`, `tst_engineeringvalues`, `tst_tutorial`. Expected: pass.
- [ ] **Step 5: Commit:** "F15: the simulation reports actions".

### Task 4: Core: problems start and end

**Files:** Modify `src/core/simulation.h`, `src/core/simulationlog.cpp`; Test: `tests/core/tst_eventlog.cpp`

How: at each `watch()` the simulation lists its problems and compares them with the last list. Order:
leaks, pours (from `MinShownFlow`), breaks, wet sensors, the alarm, backflow, clogged, weak or dry
fixtures. Then:
- **Queue order:** the actions already queued, then what ended, then what started, each in list order.
- **Ended by an action whose line says so:** the action takes the problem off the last list first.
  - `SwitchedOff`, `KnockedOff`, `TankFull`, `OutletsPlugged`: the fixtures' supply problems.
  - `FaultSet`, `FaultRemoved`: that fault's leak. `StrainerCleaned`: clogged.
  - `Replaced`: the object's break, leak and clogging. `ControllerReset`: the alarm.
- **The object is gone from the project:** one `Removed` for all its problems.
- **A break** gives `Broke` only if no leak of that object starts in the same comparison, and `Mended`
  only if it ends (another pipe system or fitting) without a leak ending.
- **Supply:** `Weak` to `NoWater` and back is one line for the new state; to `Enough`, `SupplyBack`.

- [ ] **Step 1: Write the failing tests.**
  - `aBurstHoseTellsItsStory`: three on, controller and a sensor at x 510, hose burst, one `step(20)`:
```cpp
QCOMPARE(kinds, (QList<Kind>{ Kind::FaultSet, Kind::LeakStarted, Kind::WeakSupply, Kind::WeakSupply,
                              Kind::SensorWet, Kind::AlarmRaised, Kind::ValvesShut, Kind::LeakEnded,
                              Kind::NoWater, Kind::NoWater, Kind::NoWater }));
```
    `WeakSupply` is the bath's 1.254, then the washing machine's 0.124. `ValvesShut` lists MV1 and
    MV2, exactly 10 s after `AlarmRaised`. The same run in 0.05 s steps gives equal kinds and times.
  - `andItsEnd`: fault removed, floor mopped, controller reset: `FaultRemoved, Mopped, SensorDry,
    ControllerReset, SupplyBack` (bath)`, SupplyBack` (machine)`, WeakSupply` (dishwasher).
  - `aFaultBehindAShutValve`: `FaultSet` alone; the valve opened: `ValveOpened, LeakStarted`.
  - `valvesWithTheirOwnTimes`: MV2 at 20 s: two `ValvesShut`, 10 s apart.
  - `replacedAndBrokenAgain`: M1 rated 2.5 at 3 bar, replaced: `Replaced, LeakStarted`.
  - `aBreakOnTheDrySide`: the tutorial's page `test-fix` finished (needle 5.7), five strokes: at 10.7
    `LeakStarted` for the joint beside CV2 and `Broke` for CV2, `bar` 10.7, `limit` 10.
  - `aLeakKeepsItsCause`: M1 rated 2.5, leaking, then rated 10: no line, and the event still has 2.5.
  - `cleaningSaysItAll`: clogged F1 cleaned: only `StrainerCleaned`. Its litres raised: `Unclogged`.
  - `deletingEndsEverythingOnce`: the washing machine, burst and weak, deleted: one `Removed` for it.
    It and its pipe put back under their ids: `LeakStarted` and `WeakSupply` again.
  - `aPourHasItsLines`: a lone ball valve opened, then shut: `ValveOpened, PourStarted, ValveShut,
    PourEnded`.
  - `backflowBothWays`: no check valve, drop on, kitchen mixer on: `BackflowStarted` for the cold
    riser; off: `BackflowEnded`.
- [ ] **Step 2: Run,** see them fail. **Step 3: Implement.**
- [ ] **Step 4: Run** the tests of Task 3, Step 4. Expected: pass.
- [ ] **Step 5: Commit:** "F15: the simulation reports problems".

### Task 5: App: names that last, and the log's texts

**Files:**
- Create: `src/app/objectlabel.{h,cpp}`, `src/app/eventtext.{h,cpp}`, `tests/gui/tst_resultsgui.cpp`
- Modify: `src/app/conditiontext.{h,cpp}`, `src/app/readings.{h,cpp}`, both `CMakeLists.txt`, translations

CTest names are unique, so the GUI file is `tst_resultsgui`, not the spec's `tst_results`.

**Interfaces (produces):**
```cpp
// What it takes to name an object in any language, also once it is gone.
struct ObjectLabel
{
    enum class Kind : std::uint8_t { None, Part, Fixture, Pipe, Joint, Riser };
    Kind kind = Kind::None;
    QString name{};  // Part: designation; Fixture, Pipe: the fixture's catalog id; Joint: side a
    QString other{}; // Joint: side b; a side is a designation or a riser's id
    int number = 0;  // Fixture, Pipe: Project::fixtureNumber()
    Line line = Line::Cold; // Pipe, Riser
    friend bool operator==(const ObjectLabel &, const ObjectLabel &) = default;
};
[[nodiscard]] ObjectLabel objectLabel(const Project &project, const QString &object); // None if gone
[[nodiscard]] QString objectName(const Catalog &catalog, const ObjectLabel &label);

// conditiontext.h: the texts' one source; today's project-based functions call these.
[[nodiscard]] QString leakText(const Catalog &catalog, const ObjectLabel &label, LeakKind kind,
                               const LeakCause &cause);
[[nodiscard]] QString knockText(const Catalog &catalog, const QHash<QString, ObjectLabel> &labels,
                                const Knock &knock);
// readings.h
[[nodiscard]] QString exactNumber(double value);        // two decimals: "1.89", "1,89"
[[nodiscard]] QString exactPressureText(double bar);    // "1.89 bar"
// eventtext.h
struct LogEntry { SimulationEvent event; QHash<QString, ObjectLabel> labels; }; // by object
[[nodiscard]] QStringList namedObjects(const SimulationEvent &event); // valves and arrestors too
[[nodiscard]] QString logText(const Catalog &catalog, const LogEntry &entry);
[[nodiscard]] QString logTime(double seconds); // "0:05:02", whole seconds passed, 1e-6 s forgiven
```

**English texts** (a line's first letter is a capital; an outlet reads "M1 outlet 2"):
- "%1 opened", "%1 shut", "%1 switched on", "%1 switched off", "%1 flushed", "%1 is full"
- "%1: burst hose set", "%1: drip set", "%1: fault removed", "Floor mopped", "%1 cleaned", "%1 replaced"
- "Night pressure over: the risers are at %1", "Night pressure over: the cold riser is at %1, the hot
  one at %2", "Pressure drop over: the cold riser is at %1"
- "Pressure test mode on", "Pressure test mode off", "Fixture outlets plugged", "Hand pump attached to
  %1", "Hand pump taken off", "Pumping started", "Stage 1: %1 reached, the hold begins", "Stage 1 over:
  lower the pressure to %1", "Stage 2: %1, the hold begins", "Pressure test dropped"
- "%1 no longer leaks", "Water pours from %1: %2", "Water no longer pours from %1", "%1 broke at %2,
  rated %3", "%1 is whole again", "%1 is dry", "%1: alarm over", "%1 is no longer clogged"
- "Water no longer flows back into the cold riser", and "… the hot riser"
- "%1 is weak: %2, needs %3", "%1 has no water", "%1 has enough pressure again: %2", "%1 removed"
- In the new texts limits have no unit ("needs 1.96", "rated 10.0"), as in the spec. A row's design flow is written like
  its limit, without needless zeros ("of 12 L/min").
- Reused as they are: the leak, wet, alarm, shut, opened, clogged, backflow, night, drop, knock and
  test-done texts. A reset with no valve to open says "%1: alarm over".

- [ ] **Step 1: Write the failing tests.** `logTexts`, data-driven, one row per event kind in English,
  among them "Dishwasher is weak: 1.89 bar, needs 1.96", "Joint WM1 – CV1 no longer leaks" and
  "Night pressure: the cold riser is at 1.5 bar, the hot one at 7.5 bar". `logTextsTranslate`: every
  kind in ru and kk is not empty, not English, and has no `%`. `logTimes`: 0, 59.9999999, 302 and
  36061 s give 0:00:00, 0:01:00, 0:05:02, 10:01:01.
- [ ] **Step 2: Run,** see them fail. **Step 3: Implement,** the refactoring of `conditiontext` first.
- [ ] **Step 4: Run** `tst_resultsgui`, `tst_protecting`, `tst_waterevents`, `tst_pressuretesting`,
  `translations_complete`. Expected: pass, with no status bar text changed.
- [ ] **Step 5: Commit:** "F15: the log's texts".

### Task 6: App: the table

**Files:**
- Create: `src/app/resultstext.{h,cpp}`, `src/app/resultstable.{h,cpp}`
- Modify: `src/app/theme.{h,cpp}`, `src/app/CMakeLists.txt`, translations; Test: `tst_resultsgui`

**Interfaces (produces):**
```cpp
// resultstext.h: a row's six cells (Object, Pressure, Lost, Limit, Flow, State), current language.
[[nodiscard]] QStringList resultCells(const Project &project, const ResultRow &row);
// resultstable.h, objectName "resultsTable"; an item's Qt::UserRole is the row's object.
class ResultsTable : public QTableWidget
{
public:
    ResultsTable(const Project &project, const Simulation &simulation, QWidget *parent = nullptr);
signals:
    void objectClicked(const QString &object); // a row, not a heading
};
// theme.h, for the current mode
QColor warningColor(); // amber
QColor faultColor();   // red
```

- Refreshes on `solved`, `advanced` and `Project::changed` through a single-shot 0 ms timer, only while
  visible, and again when shown. So a tutorial replay costs one refresh.
- Changes only texts that differ. Rows are matched by object, so the current row and the scroll stay.
- Bold group headings, not selectable. Columns fit their contents and State takes the rest; the table
  scrolls sideways rather than cutting a text.
- The Object and State cells take the mark's colour.

- [ ] **Step 1: Write the failing tests.**
  - `tableCells`, three on:
```cpp
QCOMPARE(cells(dishwasher), (QStringList{ u"Dishwasher"_s, u"1.89 bar"_s, {}, u"min 1.96"_s,
                                          u"11.8 of 12 L/min"_s, u"weak"_s }));
QCOMPARE(cells(reducer), (QStringList{ u"PRV1"_s, u"3.55 → 2.09"_s, u"1.46"_s, u"16"_s,
                                       u"21.3 L/min"_s, {} }));
```
    and the dishwasher's pipe, "to Dishwasher"; the bath's, "to Bath and shower mixer, cold".
  - `stateTexts`, one row per state kind: "broken at 3.0 bar, rated 2.5", "leaks 0.1 L/min" (no
    number below 0.05), "mesh 90% open", "open: 1, 3", …
  - `numbersFollowTheLanguage`: "1,89" in Russian; headings and states translated at once.
  - `keepsRowAndScroll`: a row current, scrolled, then a fixture switched and a joint made to leak:
    the same object is current and the first visible row is the same.
  - `hiddenTableStandsStill`: hidden, nothing is worked out; shown, it is up to date.
  - `marksReadOnBothThemes`: both colours have a contrast of 4.5 or more with `Base` in each theme.
- [ ] **Step 2: Run,** see them fail. **Step 3: Implement.** **Step 4: Run** `tst_resultsgui`,
  `translations_complete`: pass; look at the screenshots `table-dark`, `table-light`.
- [ ] **Step 5: Commit:** "F15: the results table".

### Task 7: App: the log and the panel

**Files:** Create `src/app/eventlog.{h,cpp}`, `src/app/resultspanel.{h,cpp}`; Modify
`src/app/CMakeLists.txt`, translations; Test: `tst_resultsgui`

**Interfaces (produces):**
```cpp
// The log's list ("logTable": time, text) and its Clear button ("clearLogButton").
class EventLog : public QWidget
{
public:
    EventLog(const Project &project, const Simulation &simulation, QWidget *parent = nullptr);
    void clear();
    void setReplaying(bool on); // on: records nothing; off: empties the log and records again
signals:
    void objectClicked(const QString &object); // only for an object the project still has
};
// Tabs "resultsTabs": Table in front, then Log. sizeHint(): the tabs, the header and seven rows high.
class ResultsPanel : public QWidget
{
public:
    ResultsPanel(const Project &project, const Simulation &simulation, QWidget *parent = nullptr);
    [[nodiscard]] EventLog &log();
signals:
    void objectClicked(const QString &object); // from either tab
};
```

- The log keeps the labels of every object as of the last `Project::changed`. The simulation hears
  `changed` first, so a line about something just deleted finds its name there. Afterwards the log
  relabels the lines whose objects still exist; it rewrites them only if a label differs.
- `Project::replaced` empties it. A language change rewrites every line.
- It follows the newest line only if it was at the end before.

- [ ] **Step 1: Write the failing tests.**
  - `linesArriveInOrder`: BV1 opened, dishwasher on: times and texts, newest last.
  - `linesFollowDesignations`: BV1 deleted: a line about BV2 now says BV1, the old BV1's keeps its name.
  - `clearedLogStillNamesWhatIsDeleted`: M1 leaking, Clear, M1 deleted: "M1 removed".
  - `deletedFixtureIsRenamedByLanguage`: the dishwasher switched on, deleted, Russian chosen: its line
    has the Russian name.
  - `scrolledUpStaysPut`, `followsTheEnd`: 100 lines, scrolled to the top, one more: still at the top;
    at the end: the new line shows.
  - `clearLeavesTheTime`: Clear by a click; the next line has the unit's time, not 0:00:00.
  - `goneObjectsClickNothing`: a click on the line of something deleted sends no signal.
- [ ] **Step 2: Run,** see them fail. **Step 3: Implement.** **Step 4: Run** `tst_resultsgui`,
  `translations_complete`: pass.
- [ ] **Step 5: Commit:** "F15: the event log".

### Task 8: The window: dock, View → Results, selecting

**Files:** Modify `src/app/mainwindow.{h,cpp}`, `src/app/editorscene.{h,cpp}`,
`src/app/settings.{h,cpp}`, translations; Test: `tst_resultsgui`

**Interfaces (produces):**
```cpp
bool savedResultsShown();             // settings.h; key "resultsShown", true when unset
void saveResultsShown(bool shown);
// editorscene.h: selects the part, fixture, pipe, joint or riser; anything else changes nothing.
void selectObject(const QString &object);
```

- `resultsDock` at the bottom only, closable; both bottom corners belong to the side docks.
- `resultsAction`, checkable, in the View menu, visible only while details are on. The dock shows when
  details are on and the action is checked. Its ✕ unchecks the action; the action saves the setting.
- The tutorial's `rebuilding` turns `setReplaying` on, `stepChanged` turns it off.
- `~MainWindow` deletes the dock before the scene and the simulation.

- [ ] **Step 1: Write the failing tests** (real clicks).
  - `panelFollowsTheSetting`: details off: no dock, no item; on: both, Table in front.
  - `closesAndComesBack`: ✕: the board's viewport grows back to its old height; View → Results: shown.
  - `closedStaysClosed`: closed, details off and on: closed. A second window: closed.
  - `opensHighEnough`: the tutorial's unit at 1280 × 800: all six fixtures' rows are whole in view.
  - `aRowSelectsItsObject`: a fixture, pipe, part, riser and leaking joint: selected on the board, named
    in Properties. `aLineSelectsItsObject`: a leak's line; a mop's line leaves the selection alone.
  - `recordsWhileHidden`: BV1 opened with details off, then on: its line is there.
  - `newEmptiesTheLog`: File → New, one valve opened: one line, at 0:00:00.
  - `aTutorialPageStartsEmpty`: details on, page 22, Back: no lines; the learner's click: one line.
  - `statusBarSaysNoMore`: a weak dishwasher and nothing else wrong: "Ready".
  - `fitsASmallWindow`: 1024 × 700 with details and test mode on: the window keeps that size.
- [ ] **Step 2: Run,** see them fail. **Step 3: Implement.**
- [ ] **Step 4: Run** `tst_resultsgui`, `tst_engineering`, `tst_mainwindow`, `tst_canvas`,
  `tst_simulating`, `tst_tutorialapp`, `tst_tutorialrings`, `translations_complete`. Expected: pass,
  no existing test touched.
- [ ] **Step 5: Commit:** "F15: the Results panel in the window".

### Task 9: Acceptance: the scenario, docs and gates

**Files:** Create `docs/adr/0034-reading-the-results.md`; Modify `docs/adr/README.md`,
`docs/roadmap.md` (F15 ☑, links, as built), `tests/gui/tst_resultsgui.cpp`

- [ ] **Step 1: Write `scenario`,** the spec's eleven steps in order, by real clicks, on
  `tutorialUnit()` with a controller and a sensor at x 510. Pause the clock first and step the
  simulation by hand. Fixed figures:
  - Step 3: the dishwasher's cells as in Task 6, and its row in view; PRV1's 1.46 lost against its
    pipe's 0.12.
  - Step 5: night: PRV1 reads "7.05 → 2.09", and the dishwasher still 1.89, as the reducer holds.
  - Step 6: the lines of Task 4's `aBurstHoseTellsItsStory`, in words.
  - Step 9: ru and kk at 1280 × 800: no cell elided, no sideways scroll bar. If the texts don't fit,
    shorten the words, not the columns.
- [ ] **Step 2: Run it.** A failure here is a bug in the app: fix it there. Open every `f15-*`
  screenshot in dark, light, ru and kk, and check that nothing is cut off.
- [ ] **Step 3: Check the speed,** in a throwaway program outside the repo: the tutorial's rebuild of
  page 24, and 60 s at ×60 with the panel open, before F15 and after. More than a tenth slower is a
  bug.
- [ ] **Step 4: Docs.** ADR 0034: the simulation reports what happens; the problems' comparison and
  its "each thing once" rules; names kept as labels; the table as a core function, worked out only
  while seen; the panel's memory. It amends ADR 0025 ("There is no log of past events"). Update the
  index and the roadmap. Commit: "F15: the scenario, the ADR and the roadmap".
- [ ] **Step 5: Run the full suite,** then the Clang build and tests of `docs/windows-ci.md` ("Before
  a push") in a scratch folder.
- [ ] **Step 6: Smoke test** with a settings folder holding the language, `engineeringDetails=true`
  and the tutorial ended: `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3;
  import -window root build/screenshots/app-f15.png; kill $!'`. Look at it.
- [ ] **Step 7: Run `scripts/quality_gates.sh`** in the foreground with a timeout. Fix any failure,
  re-run, commit by path.
