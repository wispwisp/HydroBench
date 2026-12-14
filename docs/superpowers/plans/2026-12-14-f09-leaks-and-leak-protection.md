# F09 Leaks and Leak Protection Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** wrong joints, fixture faults and overpressure leak water; every
leak piles litres on the floor under it in a spreading puddle; a floor sensor
that the water reaches gets wet, and the leak controller raises its alarm and
shuts every motorized valve after the drive time; the user resets it by
mopping the sensor's water and clicking the controller.

**Architecture:** every leak is one more element to the open air in F08's
network (`simulation.cpp`'s `build()`), so leaks lower pressures and drive
meters like pours. The floor's arithmetic (puddle width, stretches, how much
water reaches a span) is pure functions in `leaks.*`; the controller's alarm
is a small state machine in `leakcontroller.*`, ported from Electricity's
voltage relay. `Simulation` keeps faults, damage, puddles and the
controller's state by object id, and its `step()` stops at each sensor's
wetting moment and at the end of the drive. The app draws drops, red leak
flows, puddles with their litres, the wet sensor and the alarm light, turns
clicks into mops, resets and faults through the action gate, and shows the
newest condition in the status bar.
Order:
1. The catalog: the motorized valve's drive time.
2. Core: the leak controller's alarm, ported.
3. Core: the floor's arithmetic.
4. Core: leaks in the network.
5. Core: the floor in time.
6. Core: the controller in the simulation, and conditions.
7. The pictures and the texts.
8. The board shows the leaks and the floor.
9. Clicks: the fault menu, mopping, the reset, the hold, through the gate.
10. The status bar's conditions.
11. Acceptance: the scenario, ADR 0025, the roadmap, smoke test and gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg, Test,
LinguistTools), Graphics View, Qt Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-14-f09-leaks-and-leak-protection-design.md`
  (approved on 2026-12-14; read it first, every task argues from it);
- `docs/roadmap.md`, section F09;
- ADRs 0006, 0007, 0008, 0013, 0014, 0018, 0021 (the sealing check:
  `sealingFault`), 0022, 0023 (the network, pours, time), 0024 (live state
  by object id);
- the port's source: `electricity/src/core/voltagerelay.*` and
  `electricity/tests/core/tst_voltagerelay.cpp` (the alarm's shape:
  `see`, `advance`, `timeLeft`, the end-of-delay epsilon), the fault menu in
  `electricity/src/app/editorscene.cpp` (`faultAction`, an exclusive
  `QActionGroup`, checked from the simulation before the popup), and the
  status bar's conditions in `electricity/src/app/mainwindow.cpp`
  (`m_conditions`, `showIdleText`). Read them; never link to `electricity/`
  from HydroBench files.

## Global Constraints

- **Layers:** `leaks.*`, `leakcontroller.*`, `simulation.*`, `useraction.h`
  and the catalog live in `hydrocore` (Qt Core only; the core never reads the
  clock). Items, the scene, the menu, the texts and the status bar live in
  `hydrobench_lib`.
- **Red/green TDD (CLAUDE.md):** each test is written first, run, and seen to
  fail *on its assertion*; a compile error is not red. A new function first
  gets a stub that compiles and returns an empty or default value. Ported
  code goes in test first too (ADR 0007): `tst_leakcontroller` against an
  empty `LeakController` before its code comes over. Never delete, skip or
  weaken a test, or change its expected values, to make it pass. Expected
  values in core tests are worked out by hand from the laws below, written as
  formulas in the test, never read back from the code. **No existing test
  changes.** `tst_editing::contextMenuFlipsAndDeletes` pins a part's menu as
  exactly Flip and Delete; `tst_gate::lettingThroughWorks` and
  `tst_placing::successfulEditClearsTheHint` pin "Ready" after a lone meter
  that pours. If any existing test fails, the code is wrong: stop and report.
- **MSVC rules (`docs/windows-ci.md`):** the container has only GCC and Clang,
  so these breaks show only after a push:
  - no raw `u"…"` literal where a `QStringView` is expected, and never an empty
    raw `u""`; use `u"…"_s` or `QStringLiteral("…")`. Before the last commit,
    `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing;
  - no local that hides a data member (C4458; GCC's `-Wshadow` reports most);
  - no `qFatal()` at the end of a non-void helper, and no Windows-only `QSKIP`
    at the start of a test (C4715, C4702).
- **Every `switch` on an enum** handles every value (warnings are errors),
  including the new `FixtureFault`, `LeakKind`, `AlarmState`, `AlarmChange`,
  `Condition::Kind` and `UserAction::Kind` values.
- **Units in the core:** pressures in bar, flows in L/min, resistances in bar
  per (L/min)² (Δp = R·Q·|Q|), volumes in L, time in simulated seconds,
  lengths in mm (scene units).
- **Values the design and this plan pin:**
  - `SeepResistance` 300 bar per (L/min)²: a wrong seal, a drip and a
    damaged part each give 0.1 L/min at 3 bar (√(3/300)).
  - A burst hose is F08's pour: ζ = 1 / 0.6² at the cold port's thread bore
    (½″: 15 mm), i.e. `lossResistance(1 / (PourDischarge * PourDischarge),
    threadBore(thread))`.
  - `LeakingFlow` 1e-6 L/min: a leak element with less flow is no leak
    (not listed, no drops, no puddle growth). Its red flow label shows from
    `MinShownFlow` (0.05) as F08's pours do; its drops show from
    `LeakingFlow`.
  - Puddle width = min(`PuddleSpread` 300 mm × √litres, `MaxPuddleWidth`
    600 mm), centred on the x where the water lands. A puddle reaches a span
    [left, right] when its half width is at least the distance from its x to
    the span (0 inside it) and it holds at least `WettingLitres` 1e-6 L.
  - The drive time: `driveTime` 10 s on `motorized-valve` (catalog); the
    controller's alarm uses the largest `driveTime` of the catalog's part
    types. A part is **motorized** when its type has a `driveTime`.
  - Where water lands (the leak's `point`; its x is where the puddle forms):
    a pour at its port's position; a joint at the midpoint of the joint's
    `from` and `to`; a fixture fault at its `cold` port's position; a
    damaged part at its picture's centre.
  - A part is **damaged** when the pressure at any of its ports is above its
    type's `ratedPressure` (strictly); a type without one never is. Damage
    is kept by part id for the session and records that pressure.
  - Faults are on the fixture's port named `cold`.
  - Colours: leak flow labels the no-fit red `#E04040` (F08's
    `kPourColor`); drops and puddles `Theme::coldWaterColor()`, the puddle
    at alpha 160; the alarm light `#E04040` with a halo of the same at alpha
    90; the wet sensor's film `Theme::coldWaterColor()` at alpha 140.
  - Leak labels: top-left 4 mm right of and 4 mm below the leak's point,
    stacked as F08's pour labels are (`kPourOffset`), pours first in the same
    order as now, so pour labels keep their keys and places.
  - Drops: `DropsItem::Count` 3 drops, `DropsItem::Spacing` 12 mm apart
    below the point, the first 6 mm below it, each about 4 mm wide and 6 mm
    tall.
  - Puddles: `PuddleItem::Height` 4 mm, from `Board::FloorY − 4` to
    `FloorY`, z `PuddleItem::PuddleZ` −0.6 (above the board, below joints
    and parts); click area from `FloorY − 12` to `FloorY + 4` over its span.
    Its litres label: `PartItem::ReadingPixelSize`, centred under the
    stretch, top at `FloorY + PartItem::ReadingGap`, moved down below any
    fixture reading or earlier litres label it would cover.
- **Object names** tests use, new in F09: menu `faultMenu`, actions
  `noFaultAction`, `burstHoseAction`, `dripAction`. Board items carry
  `data(PartItem::IdKey)`: leak labels the leak's key (`pour:<id>/<port>`
  as in F08, `joint:<joint key>`, `fault:<fixture id>`,
  `damage:<part id>`); drops `drops:<leak key>`; puddles `puddle:<n>` and
  their litres labels `litres:<n>`, n from 1 left to right. Leak labels and
  litres labels have `data(PartItem::ReadingKey)` true.
- **Texts** (English source, context in the last column), with ru and kk. kk
  follows the existing `hydrobench_kk.ts` vocabulary and is reviewed by a
  native speaker after F20:

  | English | ru | kk | Context |
  |---|---|---|---|
  | Fault | Неисправность | Ақау | EditorScene |
  | None | Нет | Жоқ | EditorScene |
  | Burst hose | Разрыв шланга | Шлангтың жарылуы | EditorScene |
  | Drip | Подтекание | Тамшылау | EditorScene |
  | Joint %1 – %2 leaks: %3 | Соединение %1 – %2 течёт: %3 | Қосылыс %1 – %2 ағып тұр: %3 | Conditions |
  | a gasket on a thread | прокладка на резьбе | бұрандадағы тығыздама | Conditions |
  | winding on a union nut | намотка под накидной гайкой | бұрандалы гайкадағы орама | Conditions |
  | PTFE tape alone on ¾″ | одна лента ФУМ на ¾″ | ¾″ бұрандада тек ФУМ лентасы | Conditions |
  | cold riser | холодный стояк | суық су тік құбыры | Conditions |
  | hot riser | горячий стояк | ыстық су тік құбыры | Conditions |
  | %1: burst hose | %1: разрыв шланга | %1: шлангтың жарылуы | Conditions |
  | %1 drips | %1: подтекает | %1: тамшылайды | Conditions |
  | %1 leaks: damaged at %2, rated %3 | %1 течёт: повреждён при %2, рассчитан на %3 | %1 ағып тұр: %2 кезінде зақымданды, есептік қысымы %3 | Conditions |
  | %1 is wet | %1 намок | %1 су болды | Conditions |
  | %1: leak alarm | %1: тревога, протечка | %1: ағу дабылы | Conditions |
  | %1 has shut %2 | %1 перекрыл %2 | %1 %2 жапты | Conditions |
  | %1 opened %2 | %1 открыл %2 | %1 %2 ашты | Conditions |
  | %1 holds %2 shut: dry the wet sensors, then click %1. | %1 держит %2 закрытым: просушите мокрые датчики, затем нажмите на %1. | %1 %2 кранын жабық ұстап тұр: сулы датчиктерді құрғатып, содан кейін %1 басыңыз. | Conditions |
  | %1 is still wet: click it to mop up. | %1 ещё мокрый: нажмите на него, чтобы вытереть воду. | %1 әлі сулы: суды сүрту үшін оны басыңыз. | Conditions |

  Pressures in texts are `pressureText()` ("12.0 bar"); valve lists are
  designations joined by ", " in `partIds()` order. New strings get into the
  `.ts` files with `cmake --build build --target update_translations`; never
  run it as part of every build (ADR 0011). `translations_complete` stays
  green.
- **Screenshots** go to `build/screenshots/f09-<step>.png` through the
  existing `saveScreenshot(window, u"f09"_s, u"<step>"_s)`. Look at each one.
- **Code style:** the existing files' style: SPDX header (also in changed
  SVGs), `[[nodiscard]]` on getters, a one-line comment on each declaration
  whose meaning isn't plain, comments only where the logic isn't obvious,
  clang-format.
- **Commits:** each task ends with a commit `F09: <what>`; the body ends with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never push.
- **Build and test:** `cmake --build build` and `ctest --test-dir build
  --output-on-failure`. One binary: `ctest --test-dir build -R tst_protection
  --output-on-failure`, or `build/tests/tst_protection <testFunction>` (GUI
  tests need `QT_QPA_PLATFORM=offscreen` when run directly, from `tests/gui`).
- **GUI tests and the timer:** simulated time runs at ×1 in every window from
  its start, so puddles grow in any test with a leak. A GUI test never
  asserts a fixed number for what counts with time: it compares with the
  simulation's own value, or clicks Pause first and measures from there.

## Review Focus

Five cases the spec implies but no scenario step names, most likely first.
Each has its test in the task named:

1. **A fixture with a burst hose is dragged along the floor.** The water
   already down stays where it fell; new water starts a new puddle under the
   new place. Task 5, `tst_protection::movedLeakStartsANewPuddle`.
2. **Two sensors are wet and only one is mopped.** The reset is still
   refused, and the hint names the one still wet. Task 6,
   `tst_protection::resetNeedsEverySensorDry`; Task 9,
   `tst_protecting::controllerRefusesWhileWet`.
3. **The controller is deleted during the alarm, then the deletion is
   undone.** Without it nothing holds the valves; with it back, the alarm
   and the hold are back. Task 6,
   `tst_protection::controllerStateSurvivesRemoveAndUndo`.
4. **A wrong seal is fixed by an edit, and the edit is undone.** The leak
   stops, then starts again; the water on the floor stays through both.
   Task 5, `tst_protection::waterStaysWhenTheLeakStops`.
5. **Time runs at ×60 in 3 s steps.** The sensor gets wet and the valves
   shut at the same simulated moments as in one long step. Task 6,
   `tst_protection::alarmMomentIsTheSameAtEverySpeed`.

---

### Task 1: The catalog: the motorized valve's drive time

**Files:**
- Modify: `resources/catalog/parts.json`, `src/core/catalog.h`,
  `src/core/catalog.cpp`
- Test: `tests/core/tst_catalog.cpp`

**Interfaces:**
- Produces (`catalog.h`, in `PartType`):

```cpp
double driveTime = 0; // s, a motorized valve's: the leak controller shuts it this long after its alarm
```

- [ ] **Step 1: Write the tests in `tst_catalog`.**
  - `leakDataMatchesSpec`: in `embeddedCatalog()`, `driveTime` is 10 for
    `motorized-valve` and 0 for every other part.
  - `rejectsInvalidCatalog_data` gains two rows, each with the expected
    error word `driveTime`, made from the existing inline `fixture()`
    catalog: `"driveTime": 0` on a part with `"valve": "open"`;
    `"driveTime": 10` on a part without `"valve"`.
  - Every existing row keeps its one expected error: the field is optional.
- [ ] **Step 2: Stub:** add the field, not loaded.
- [ ] **Step 3: Run `tst_catalog`:** the new test and rows fail on their
  assertions; every other test passes.
- [ ] **Step 4: Implement.** The loader reads `"driveTime"`:
  `"%1: driveTime must be positive"` when present and not positive,
  `"%1: driveTime needs valve"` on a part without `"valve"`. Add
  `"driveTime": 10` to `motorized-valve`.
- [ ] **Step 5: Run `tst_catalog`, then the full suite:** all pass.
- [ ] **Step 6: Commit** `F09: the motorized valve's drive time`.

### Task 2: Core: the leak controller's alarm, ported

**Files:**
- Create: `src/core/leakcontroller.h`, `src/core/leakcontroller.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_core_test(tst_leakcontroller core/tst_leakcontroller.cpp)`)
- Test: `tests/core/tst_leakcontroller.cpp`

**Interfaces:**
- Produces (`leakcontroller.h`):

```cpp
enum class AlarmState : std::uint8_t { Watching, Closing, Shut };
enum class AlarmChange : std::uint8_t { None, Raised, Shut, Cleared };

// The leak controller's alarm (ADR 0025): what it does with its sensors and with time. Knows
// nothing of the network. Starts watching.
class LeakController
{
public:
    explicit LeakController(double driveTime = 0); // s
    AlarmChange see(bool wet);           // whether any sensor is wet now; acts at once
    AlarmChange advance(double seconds); // runs the drive; seconds <= timeLeft()
    // Cleared while closing or shut with no sensor wet: back to watching; None otherwise.
    AlarmChange reset(bool wet);
    [[nodiscard]] double timeLeft() const; // s until the valves are shut; infinity unless closing
    [[nodiscard]] AlarmState state() const;
};
```

The rules: watching and `see(true)`: Closing with the drive time left,
`Raised`. Closing: `see` changes nothing (the alarm latches; a running drive
is not restarted); `advance` counts down and, at the end (left ≤ 1e-9, the
relay's epsilon), Shut with `timeLeft()` infinite, `Shut`. Shut: `see` and
`advance` change nothing. `reset(false)` from Closing or Shut: Watching with
`timeLeft()` infinite, `Cleared`; `reset(true)`, or any reset while watching:
`None`.

- [ ] **Step 1: Write `tst_leakcontroller`** with a 10 s drive, ported from
  `tst_voltagerelay`'s shape: `startsWatching` (state Watching, `timeLeft()`
  infinite); `dryChangesNothing` (`see(false)` is None); `wetRaisesTheAlarm`
  (`see(true)` is Raised, Closing, `timeLeft()` 10); `driveEndsShut`
  (`advance(4)` None with 6 left; `advance(6)` Shut, state Shut, infinite);
  `alarmLatches` (while Closing and while Shut, `see(false)` and
  `see(true)` are None and the state stays); `runningDriveIsNotRestarted`
  (after `advance(4)`, `see(true)` leaves 6); `resetNeedsDrySensors` (Shut:
  `reset(true)` None, still Shut; `reset(false)` Cleared, Watching);
  `resetDuringTheDriveCancelsIt` (Closing: `reset(false)` Cleared, Watching,
  infinite); `resetWhileWatchingDoesNothing`; `advanceWhileWatchingDoesNothing`;
  `wetAfterResetRaisesAgain`.
- [ ] **Step 2: Stub** `LeakController` whose functions return None,
  Watching and infinity; add it to `hydrocore`.
- [ ] **Step 3: Run `tst_leakcontroller`:** every test but `startsWatching`,
  `dryChangesNothing`, `resetWhileWatchingDoesNothing` and
  `advanceWhileWatchingDoesNothing` fails on its assertions.
- [ ] **Step 4: Port the state machine** from `VoltageRelay`, renamed and
  cut down to the rules above.
- [ ] **Step 5: Run `tst_leakcontroller`, then the full suite:** all pass.
- [ ] **Step 6: Commit** `F09: the leak controller's alarm, ported`.

### Task 3: Core: the floor's arithmetic

**Files:**
- Create: `src/core/leaks.h`, `src/core/leaks.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_core_test(tst_floor core/tst_floor.cpp)`)
- Test: `tests/core/tst_floor.cpp`

**Interfaces:**
- Produces (`leaks.h`):

```cpp
inline constexpr double SeepResistance = 300; // bar per (L/min)²: 0.1 L/min at 3 bar
inline constexpr double LeakingFlow = 1e-6;   // L/min: less is no leak
inline constexpr double PuddleSpread = 300;   // mm across per √L
inline constexpr double MaxPuddleWidth = 600; // mm
inline constexpr double WettingLitres = 1e-6; // L: the least water that wets what it touches

enum class FixtureFault : std::uint8_t { None, BurstHose, Drip };
enum class LeakKind : std::uint8_t { Pour, Joint, Fault, Damage };

struct Leak
{
    LeakKind kind = LeakKind::Pour;
    QString key;     // "pour:<id>/<port>", "joint:<joint key>", "fault:<fixture id>", "damage:<id>"
    QString id;      // Pour, Damage: the part; Joint: the joint's key; Fault: the fixture
    QString port;    // Pour: its open port; else ""
    double flow = 0; // L/min out
    QPointF point;   // mm, where it leaks; its water lands on the floor at point.x()
    friend bool operator==(const Leak &, const Leak &) = default;
};

struct Puddle
{
    QString source;     // the key of the leak that fills it
    double x = 0;       // mm, its centre: where the water lands
    double litres = 0;
    friend bool operator==(const Puddle &, const Puddle &) = default;
};

struct Stretch // overlapping puddles, as one wet stretch of floor
{
    double left = 0, right = 0; // mm
    double litres = 0;
    friend bool operator==(const Stretch &, const Stretch &) = default;
};

[[nodiscard]] double puddleWidth(double litres); // mm: min(300·√L, 600); 0 for 0 L
// The litres a puddle centred at x needs to reach [left, right]: at least WettingLitres;
// infinity where its cap keeps it short.
[[nodiscard]] double litresToReach(double x, double left, double right);
[[nodiscard]] bool reaches(const Puddle &puddle, double left, double right);
// Puddles with water, joined where they overlap or touch, left to right.
[[nodiscard]] QList<Stretch> stretches(const QList<Puddle> &puddles);
```

`reaches` is `litres >= litresToReach(...) * (1 − 1e-9)`, so a time step
cut at the reaching moment reaches despite rounding.

- [ ] **Step 1: Write `tst_floor`:**
  - `puddleWidth_data/puddleWidth`: 0 L → 0; 0.25 → 150; 1 → 300; 4 → 600;
    9 → 600.
  - `litresToReach_data/litresToReach`: x 0 to [100, 170] → (2·100/300)²;
    x 135 to [100, 170] (inside) → `WettingLitres`; x 470 to [100, 170]
    (300 mm off) → 4; x 471 → infinity; x 0 to [−170, −100] → (2·100/300)².
  - `reachesTheSpanAtItsLitres`: a puddle at 0 with (2·100/300)² L reaches
    [100, 170]; with 0.99 of that it doesn't; an empty puddle at 135 doesn't
    reach [100, 170].
  - `stretchesJoinOverlappingPuddles`: puddles at 0 (1 L: −150..150) and
    250 (1 L: 100..400) and 1000 (0.25 L: 925..1075) give two stretches,
    {−150, 400, 2} and {925, 1075, 0.25}, in that order whatever the input
    order; two puddles that just touch are one stretch; a puddle with 0 L
    is left out.
- [ ] **Step 2: Stub** the functions returning 0, false and empty.
- [ ] **Step 3: Run `tst_floor`:** each test fails on its assertions.
- [ ] **Step 4: Implement** `leaks.cpp`.
- [ ] **Step 5: Run `tst_floor`, then the full suite:** all pass.
- [ ] **Step 6: Commit** `F09: the floor's arithmetic`.

### Task 4: Core: leaks in the network

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`,
  `tests/CMakeLists.txt` (`add_core_test(tst_protection core/tst_protection.cpp)`)
- Test: `tests/core/tst_protection.cpp` (new; copy the hand-law helpers
  `lossR`, `zeta15`, `pipeR`, `orificeR`, `pourR` and the `add`, `addAt`,
  `addPipe` helpers from `tst_simulation.cpp`, with `VERIFY_NEAR` and
  `VERIFY_LITRES`)

**Interfaces:**
- Consumes: `leaks.h` (Task 3), `sealingFault` (`joints.h`), `PartType::ratedPressure`.
- Produces (`Simulation`):

```cpp
// On a fixture of the project; false if not one or unchanged. Solves.
bool setFault(const QString &fixtureId, FixtureFault fault);
[[nodiscard]] FixtureFault fault(QStringView fixtureId) const;  // None if never set
[[nodiscard]] double damagePressure(QStringView partId) const; // bar it was damaged at; 0: whole
// Every leak with at least LeakingFlow: pours in pours()' order, then joints in joints()' order,
// fixture faults in fixtures()' order, damaged parts in partIds()' order.
[[nodiscard]] QList<Leak> leaks() const;
```

In `build()`, after F08's pours, one element to `OpenAir` per leak source,
remembered with its leak (as `Built::OpenPort` remembers a pour):
- a joint that fits with any seal whose `sealingFault` isn't `None`:
  `SeepResistance`, from the joint's node (`node(joint.b, joint.bPort)`,
  which is also the riser's source node on the riser joint);
- a fixture with a fault: from its `cold` port's node, `SeepResistance` for
  `Drip`, the pour resistance of the cold port's thread bore for
  `BurstHose`;
- a damaged part: `SeepResistance` from its first port's node.

`solve()` builds and solves, then marks every not yet damaged part with a
`ratedPressure` whose largest port pressure is above it, recording that
pressure; if any was marked it builds and solves again, until a round marks
none (damage only grows, so this ends within one round per part).
`setFault` and damage are kept by id like `m_on` (ADR 0024): after a removal
and an undo, the same id has them again.

- [ ] **Step 1: Write `tst_protection`'s leak tests** (worked by hand;
  `bv = zeta15(ball valve loss)`, `S = 300`):
  - `wrongSealSeepsUnderPressure_data/…`: a cold line of two ball valves;
    rows `gasket on thread` (the joint between them, plain way, its seal 0
    set to `gasket` with `setJointChoice`) and `winding on a union nut` (the
    union way, `nipple union`, every seal `flax-paste`, so the nut seal is
    wrong). With the first valve closed, `leaks()` has no joint leak. Open
    it: one leak, kind `Joint`, key `joint:<key>`, flow √(4 / (S + bv)),
    point the midpoint of the joint's `from` and `to`.
  - `rightSealsDoNotLeak`: the same line with the default sealing and the
    first valve open: `leaks()` is empty.
  - `riserJointSeepsWithEveryValveClosed`: a wrong seal on the joint onto
    the riser, every valve closed: flow √(4 / S).
  - `burstHoseLeaksWhetherOnOrOff`: a cold line of a ball valve and a
    `manifold-2` with a cap; a washing machine piped from outlet 1 (8 m PPR
    20). Open the valve and the outlet; `setFault(machine, BurstHose)`: the
    machine off, one leak, kind `Fault`, key `fault:<id>`, flow
    √(4 / (bv + zeta15(11) + pipeR(8, 14.4) + pourR(15))), point the
    machine's `cold` port. Switch it on: with `Rup` the upstream sum and
    `k = 1/√pourR(15) + 1/√orificeR(machine flow)`, the inlet pressure is
    p = 4 / (1 + Rup·k²), the leak √(p / pourR(15)) and the machine's flow
    √(p / orificeR(...)). Close the outlet: no leak.
  - `dripSeeps`: the same unit, `Drip`: flow √(4 / (bv + zeta15(11) +
    pipeR(8, 14.4) + S)).
  - `faultIsOnTheColdHose`: a kitchen mixer piped on its hot inlet only,
    hot line open, `BurstHose`: no leak; piped on cold too: the leak's
    point is its `cold` port.
  - `setFaultRefusesWhatIsNotAFixture`: false for a part id and for an
    unchanged fault.
  - `partAboveItsRatingIsDamaged`: a cold line of a ball valve, a check
    valve (rated 10) and a ball valve, the last closed;
    `setRiserPressure(Cold, 12)`, the first valve open: the check valve's
    `damagePressure` is 12 (within 1e-3), one leak, kind `Damage`, key
    `damage:<id>`, flow √(12 / (bv + S)), point the check valve's picture
    centre; the ball valves (rated 40) aren't damaged. Back at 4 bar it
    still leaks, √(4 / (bv + S)).
  - `gaugesAreNeverDamaged`: a cold line of a ball valve, a tee with a
    `gauge-6` and a closed ball valve, the first open at 12 bar: the
    gauge's `damagePressure` 0, the tee's (rated 16) 0.
  - `faultAndDamageSurviveRemoveAndUndo`: remove the faulty fixture and the
    damaged part and add them back with their ids: the fault and the damage
    are back.
  - `leaksListPoursFirst`: a unit with a pour, a wrong seal and a burst hose
    lists them in that order, and every pour of `pours()` is a `Pour` leak
    with key `pour:<id>/<port>` and the same flow.
- [ ] **Step 2: Stub** the new functions (no fault, 0, empty list).
- [ ] **Step 3: Run `tst_protection`:** the leak tests fail on their
  assertions; `setFaultRefusesWhatIsNotAFixture`, `rightSealsDoNotLeak` and
  `gaugesAreNeverDamaged` pass on the stub (they guard against leaks where
  there are none) and must still pass after Step 4.
- [ ] **Step 4: Implement** the leak elements, `leaks()`, the faults and the
  damage rounds in `solve()`.
- [ ] **Step 5: Run `tst_protection`, `tst_simulation`, then the full
  suite:** all pass; `tst_simulation::everySolveKeepsTheLaws` and
  `solvesOncePerChange` unchanged.
- [ ] **Step 6: Commit** `F09: leaks in the network`.

### Task 5: Core: the floor in time

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_protection.cpp`

**Interfaces:**
- Consumes: `leaks()` (Task 4); `puddleWidth`, `litresToReach`, `reaches`,
  `stretches` (Task 3); `Project::sensors()`, `Project::partRect`.
- Produces (`Simulation`):

```cpp
[[nodiscard]] const QList<Puddle> &puddles() const; // in the order they formed
[[nodiscard]] QList<Stretch> floor() const;         // stretches(puddles())
[[nodiscard]] bool isWet(QStringView sensorId) const; // a puddle reaches its picture's width
[[nodiscard]] QStringList wetSensors() const;          // in sensors()' order
// Mops up every stretch overlapping [left, right], mm; false if none. Emits advanced().
bool mop(double left, double right);
```

`step()` cuts its moments also where the first dry sensor gets wet: for each
dry sensor and each leak, the moment its puddle (with that leak's flow)
reaches `litresToReach(x, left, right)` of the sensor's picture. Each moment
adds every leak's flow × time to the puddle whose `source` is the leak's key
and whose `x` is the leak's point's x, making one if there is none (a leak
that moved starts a new puddle; the old keeps its water). Puddles are kept
for the session; only `mop` removes them. `advanced()` now also follows a
mop.

- [ ] **Step 1: Write the tests** (the riser joint's wrong seal gives
  q = √(4 / 300) at the cold axis, x 130):
  - `leaksFillTheirPuddles`: `step(60)`: one puddle, source the leak's key,
    x 130, litres q·60/60.
  - `waterStaysWhenTheLeakStops`: after `step(60)`, fix the seal
    (`setJointChoice` with the defaults): no leak; `step(60)`: the puddle
    still holds q L. `restoreJointChoices` back to the wrong seal: it leaks
    again, and another `step(60)` adds q L to the same puddle.
  - `movedLeakStartsANewPuddle`: a burst washing machine, `step(10)`,
    `moveFixture` 300 mm right, `step(10)`: two puddles, the first with its
    10 s of water at the old x, the second at the new cold port's x.
  - `sensorGetsWetAtTheExactMoment`: a sensor whose left edge is 100 mm
    right of x 130: t* = (2·100/300)² / q × 60 s. `step(t* − 1)`: dry;
    `step(2)`: wet, and the puddle holds q·(t* + 1)/60.
  - `sensorPlacedInAPuddleIsWet`: after `step(60)`, a sensor added over the
    puddle is wet at once, with no step.
  - `puddleStopsAtItsCap`: a sensor 301 mm from the water's x stays dry
    after `step(3600)`, while the puddle holds q·60 L.
  - `mopDriesTheSensorAndClearsItsStretch`: two stretches, a sensor in the
    first: `mop` over the sensor's picture is true, removes the first
    stretch's puddles only, and the sensor is dry; `mop` where there is no
    water is false; the leak still running refills from 0 L.
  - `wetSensorsWithoutAControllerCloseNothing`: a wet sensor, no controller:
    the motorized valve stays open.
- [ ] **Step 2: Stub** the new functions (empty, false).
- [ ] **Step 3: Run `tst_protection`:** the new tests fail on their
  assertions, except `wetSensorsWithoutAControllerCloseNothing`, a guard
  that passes on the stub and must still pass after Step 4.
- [ ] **Step 4: Implement** the puddles in `step()`, the wetting moment,
  `isWet`, `wetSensors`, `floor`, `mop`.
- [ ] **Step 5: Run `tst_protection`, `tst_simulation`, then the full
  suite:** all pass; `tst_simulation::stepIsTheSameAtEverySpeed` unchanged.
- [ ] **Step 6: Commit** `F09: the floor in time`.

### Task 6: Core: the controller in the simulation, and conditions

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_protection.cpp`

**Interfaces:**
- Consumes: `LeakController` (Task 2), `wetSensors()` (Task 5),
  `Project::controller()`, `PartType::driveTime` (Task 1).
- Produces (`simulation.h`):

```cpp
struct Condition // something still going that the status bar names
{
    enum class Kind : std::uint8_t { Leak, WetSensor, Alarm, ValvesShut };
    Kind kind = Kind::Leak;
    QString key; // Leak: the leak's key; WetSensor: the sensor's id; else the controller's id
    friend bool operator==(const Condition &, const Condition &) = default;
};

// in Simulation:
[[nodiscard]] AlarmState alarmState() const; // Watching without a controller
[[nodiscard]] double driveTimeLeft() const;   // s until the valves shut; infinity unless closing
[[nodiscard]] bool holdsValves() const;       // a controller is placed and not watching
[[nodiscard]] bool isMotorized(QStringView id) const; // a part whose type has a driveTime
// Opens every motorized valve and goes back to watching, then solves; false without a
// controller, while watching, or with a sensor wet.
bool resetController();
// Oldest first, so the newest still going is last; pours are not conditions. Conditions that
// start together keep this order: leaks in leaks()' order, wet sensors, the alarm, the valves shut.
[[nodiscard]] QList<Condition> conditions() const;
```

- The controller's state is kept by its id (`QHash<QString, LeakController>`,
  each made with the largest `driveTime` in the catalog), so removing it and
  undoing the removal keeps its state. Only a placed controller sees and
  advances.
- After every solve and every moment of `step()`, the placed controller
  sees whether any sensor is wet. Its drive runs only in `step()`, which
  also cuts a moment at `driveTimeLeft()`. When the drive ends, every
  motorized valve is shut (straight in `m_open`, not through `setOpen`) and
  the simulation solves.
- `setOpen` returns false for a motorized valve while `holdsValves()`.
- A reset while closing with every sensor dry cancels the drive and leaves
  the valves as they are.
- `conditions()` keeps each condition where it was when it started:
  after every solve, moment and mop the current set is worked out; ones
  that ended are dropped, new ones appended in the order above.
  `Alarm` while the placed controller is Closing or Shut; `ValvesShut`
  while Shut; `Leak` for every leak but pours.

- [ ] **Step 1: Write the tests** (a cold line `ball-valve`,
  `motorized-valve`, `manifold-2` with a cap; a hot line `ball-valve`,
  `motorized-valve`, `manifold-2` with a cap; the controller; the cold riser
  joint sealed wrong, so q = √(4 / 300) lands at x 130; a sensor whose
  picture covers x 130):
  - `alarmShutsEveryMotorizedValveAfterTheDrive`: `step(1)`: Closing,
    `driveTimeLeft()` 10 − (1 − t_w) within 1e-6, where t_w =
    `WettingLitres` / q × 60; both motorized valves still open.
    `step(9.5)`: Shut, both shut (`isOpen` false), every ball valve as it
    was.
  - `leakAboveTheMotorizedValveKeepsGoing`: Shut, then `step(60)`: the
    riser joint still leaks q and its puddle grows by q L.
  - `heldValvesRefuseSetOpen`: while Closing and while Shut,
    `setOpen(motorized, 0, true)` and `setOpen(motorized, 0, false)` are
    false; a ball valve still opens and closes.
  - `resetNeedsEverySensorDry`: two sensors wet; `resetController()` false;
    mop one: still false; mop the other: true, both motorized valves open,
    Watching, and with the leak unfixed the alarm comes back after the next
    wetting.
  - `resetDuringTheDriveCancelsIt`: Closing; fix the riser joint's seal
    (`setJointChoice` with the defaults), mop the sensor, reset: true,
    Watching; through a following `step(20)` both motorized valves stay
    open.
  - `resetRefusedWhileWatchingOrWithoutAController`.
  - `noMotorizedValveStillAlarms`: no motorized valve: Shut after the
    drive, nothing else changes.
  - `controllerPlacedWhileWetAlarmsAtOnce`: the sensor wet first, the
    controller added after: Closing at once.
  - `controllerStateSurvivesRemoveAndUndo`: Shut; remove the controller:
    `holdsValves()` false and `setOpen` on a motorized valve works; add it
    back with its id: Shut again and `holdsValves()` true.
  - `alarmMomentIsTheSameAtEverySpeed`: one `step(300)` against 100 steps
    of 3 s (×60) on a copy of the unit with a sensor 100 mm off: the same
    `elapsed()`, the same moment the valves shut (shut in both; the
    puddle's litres equal within 1e-9).
  - `conditionsInTheOrderTheyStarted`: the riser seep (Leak), then the
    sensor (WetSensor), then the alarm (Alarm), then the drive's end
    (ValvesShut), in that order; an open outlet pouring adds no condition;
    after mopping and a reset only the Leak is left.
- [ ] **Step 2: Stub** the new functions (Watching, infinity, false, empty).
- [ ] **Step 3: Run `tst_protection`:** the new tests fail on their
  assertions, except `resetRefusedWhileWatchingOrWithoutAController`, a
  guard that passes on the stub and must still pass after Step 4.
- [ ] **Step 4: Implement** the controller in the simulation, the hold, the
  reset and `conditions()`.
- [ ] **Step 5: Run `tst_protection`, `tst_simulation`, then the full
  suite:** all pass.
- [ ] **Step 6: Commit** `F09: the controller shuts the motorized valves`.

### Task 7: The pictures and the texts

**Files:**
- Create: `src/app/conditiontext.h`, `src/app/conditiontext.cpp`,
  `tests/gui/tst_protecting.cpp`
- Modify: `resources/svg/parts/leak-controller.svg`, `src/app/sceneitems.h`,
  `src/app/sceneitems.cpp`, `src/app/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_gui_test(tst_protecting gui/tst_protecting.cpp gui/editorhelpers.cpp
  gui/testsettings.cpp gui/menuclicks.cpp)`), `translations/*.ts`

**Interfaces:**
- Consumes: `Condition`, `leaks()`, `fault()`, `damagePressure()` (Tasks
  4–6), `sealingFault`, `pressureText`, `Project::designation`,
  `Project::fixtureNumber`, `catalogText`.
- Produces:

```cpp
// sceneitems.h, in PartItem:
void setWet(bool wet);     // a floor sensor's water: a film over its lower half
[[nodiscard]] bool isWet() const;
void setAlarm(bool on);    // the controller's "light" element drawn lit red, with a halo
[[nodiscard]] bool alarm() const;

// sceneitems.h, new items in scene coordinates, coloured at paint time:
class DropsItem : public QGraphicsItem // drops falling from a leak's point
{
public:
    static constexpr int Count = 3;
    static constexpr qreal Spacing = 12; // mm
    explicit DropsItem(QPointF point);
    void setPoint(QPointF point);
    [[nodiscard]] QPointF point() const;
    // boundingRect, paint
};
class PuddleItem : public QGraphicsItem // a wet stretch of floor
{
public:
    static constexpr qreal Height = 4;    // mm, above Board::FloorY
    static constexpr qreal PuddleZ = -0.6; // above the board, below joints and parts
    PuddleItem();
    void setSpan(double left, double right);
    [[nodiscard]] double left() const;
    [[nodiscard]] double right() const;
    // boundingRect: the span from FloorY − 12 to FloorY + 4 (its click area); paint: the strip
};

// conditiontext.h, in the current language (context "Conditions"):
[[nodiscard]] QString conditionText(const Project &project, const Simulation &simulation,
                                    const Condition &condition);
[[nodiscard]] QString reopenedText(const Project &project, const Simulation &simulation,
                                   const QString &controllerId); // "LC1 opened MV1, MV2"
[[nodiscard]] QString holdText(const Project &project, const QString &controllerId,
                               const QString &valveId);
[[nodiscard]] QString stillWetText(const Project &project, const QString &sensorId);
```

- `leak-controller.svg`: the red circle at (40, 28) gets `id="light"` and
  the unlit fill `#5a2a2a`; `setAlarm(true)` paints over that element's
  bounds (from the renderer's `boundsOnElement`) as the Global Constraints
  say. Both looks are painted in `PartItem::paint` after the picture, as
  F08's fixture button is.
- `conditionText`: a `Leak` condition finds its leak in `leaks()` by key:
  `Joint` names the joint's two sides as the properties panel's joint title
  does (a part's designation; the riser "cold riser" or "hot riser") and the
  reason of its first seal with a fault; `Fault` names the fixture (its
  type's translated name, with its number when `fixtureNumber` isn't 0, as
  the properties panel names it) and the fault; `Damage` the designation,
  `pressureText(damagePressure)` and `pressureText(rating)`. `WetSensor`,
  `Alarm` and `ValvesShut` use designations, the last with the motorized
  valves' list.

- [ ] **Step 1: Write the tests in `tst_protecting`** (the window and settings
  set up as in `tst_simulating`):
  - `wetSensorDrawsWater`: a floor sensor's item grabbed before and after
    `setWet(true)` differs in its lower half and not in its upper half;
    `isWet()` follows.
  - `alarmLightsTheLight`: the controller's item grabbed before and after
    `setAlarm(true)`: the pixel at the `light` element's centre is red
    (#E04040 within a few levels) only after.
  - `dropsHangBelowThePoint`: a `DropsItem`'s bounding rect starts at its
    point's y + 6 mm and spans `Count` drops `Spacing` apart.
  - `puddleSpansItsStretch`: `setSpan(100, 400)`: bounding rect left 100,
    right 400, top `FloorY` − 12, bottom `FloorY` + 4.
  - `conditionTexts_data/conditionTexts`: each kind on a small project
    built in the test, in English, exactly: "Joint BV1 – BV2 leaks: a gasket
    on a thread", "Joint BV1 – MV1 leaks: winding on a union nut", "Washing
    machine: burst hose", "Washing machine drips", "CV1 leaks: damaged at
    12.0 bar, rated 10.0 bar", "LS1 is wet", "LC1: leak alarm", "LC1 has
    shut MV1, MV2", "Joint cold riser – BV1 leaks: a gasket on a thread";
    and `holdText` ("LC1 holds MV1 shut: dry the wet sensors, then click
    LC1."), `stillWetText` ("LS1 is still wet: click it to mop up."),
    `reopenedText` ("LC1 opened MV1, MV2").
  - `conditionTextsFollowLanguage`: the joint text in ru and kk as the
    texts table says.
  - `pictures`: screenshots `wet-sensor` and `alarm` of the items in the
    dark and light themes.
- [ ] **Step 2: Stub** the new functions and items (no look, "" texts).
- [ ] **Step 3: Run `tst_protecting`:** each test fails on its assertions.
- [ ] **Step 4: Implement** the looks, the items, the SVG change and the
  texts; run `update_translations` and fill ru and kk from the table.
- [ ] **Step 5: Run `tst_protecting`, `tst_catalogart`, then the full
  suite:** all pass; look at the screenshots.
- [ ] **Step 6: Commit** `F09: drops, puddles, the wet sensor, the alarm light
  and the conditions' texts`.

### Task 8: The board shows the leaks and the floor

**Files:**
- Modify: `src/app/editorscene.h`, `src/app/editorscene.cpp`
- Test: `tests/gui/tst_protecting.cpp`

**Interfaces:**
- Consumes: `leaks()`, `floor()`, `isWet()`, `alarmState()`, `controller()`
  (core), `DropsItem`, `PuddleItem`, `setWet`, `setAlarm` (Task 7).

`showWater()` replaces its loop over `pours()` with one over `leaks()`:
labels for leaks with at least `MinShownFlow`, keyed by the leak's key,
placed and stacked as pours are now (pours come first, so their keys,
places and order don't change); a `DropsItem` for every leak (`drops:<key>`).
Labels and drops hide while a part is dragged or lifted, as pours do now.
Then one `PuddleItem` per stretch of `floor()` (`puddle:<n>`) with its
litres label (`litres:<n>`, `litresText`), which stay shown during a move;
each floor sensor's `setWet(isWet(id))`; the controller's
`setAlarm(alarmState() != AlarmState::Watching)`. Items are reused by key and
deleted when their key goes, as pour labels are now.

- [ ] **Step 1: Write the tests in `tst_protecting`:**
  - `leaksShowTheirFlowAndDrops`: the riser joint sealed wrong (through
    `project.setJointChoice`): a red label `joint:<key>` with
    `flowText(flow)` at the leak's point + (4, 4), and `drops:joint:<key>`
    at the point.
  - `poursKeepTheirLabels`: an open outlet: its label is still
    `pour:<id>/outlet-1` at the port + (4, 4), and it has drops.
  - `floorShowsStretchesAndLitres`: Pause, then `simulation.step(60)` on two
    leaks far apart: `puddle:1` and `puddle:2` span the two stretches of
    `floor()`, `litres:1` reads `litresText` of the first stretch's litres;
    two leaks close together show one puddle.
  - `litresKeepClearOfFixtureReadings`: a running fixture over a puddle: the
    litres label doesn't intersect the fixture's reading.
  - `wetSensorAndAlarmFollowTheSimulation`: a sensor in the water and the
    controller: `isWet()` and `alarm()` true after the step that wets it;
    after a mop and a reset, false.
  - `dropsHideWhileAPartIsMoved`: during a lift, drops and leak labels are
    hidden and puddles shown; after the drop, drops shown.
  - `boardWithLeaks`: screenshots `leaks-dark`, `leaks-light` of a unit with
    a wrong seal, a burst hose, a wet sensor and the alarm.
- [ ] **Step 2: Run `tst_protecting`:** the new tests fail on their
  assertions.
- [ ] **Step 3: Implement** in `showWater()`.
- [ ] **Step 4: Run `tst_protecting`, `tst_simulating`, `tst_canvas`, then
  the full suite:** all pass; look at the screenshots.
- [ ] **Step 5: Commit** `F09: the board shows the leaks and the floor`.

### Task 9: Clicks: the fault menu, mopping, the reset, the hold

**Files:**
- Modify: `src/core/useraction.h`, `src/app/editorscene.h`,
  `src/app/editorscene.cpp`, `src/app/canvasview.cpp` (only if the pointer
  needs it beyond `switchAt`), `translations/*.ts`
- Test: `tests/gui/tst_protecting.cpp`

**Interfaces:**
- Consumes: `setFault`, `fault`, `mop`, `wetSensors`, `holdsValves`,
  `isMotorized`, `resetController` (core); `holdText`, `stillWetText`,
  `reopenedText` (Task 7).
- Produces (`useraction.h`, including `core/leaks.h`):

```cpp
// new kinds, after SwitchFixture:
SetFault,        // id: the fixture; fault
Mop,             // id: the sensor clicked, "" for a puddle; spot.x: the click's x
ResetController, // id: the controller
// new field:
FixtureFault fault = FixtureFault::None; // SetFault
```

Behaviour (the design's "The reset" and "The fault menu"):
- **The fault menu:** `EditorScene` makes `faultMenu` ("Fault") with the
  checkable, exclusive actions `noFaultAction`, `burstHoseAction`,
  `dripAction`, retranslated in `retranslate()`. A right-click on a fixture
  shows Flip, Delete, a separator and the Fault submenu, the right fault
  checked from `fault()`; on a part, exactly Flip and Delete as now. Choosing
  one asks the gate with `SetFault`, then `setFault`; a refusal changes
  nothing and the editor shows the gate's text.
- **A wet sensor:** a left press and release within the drag distance asks
  the gate (`Mop`, its id, its centre's x) and mops over its picture's
  width; it also selects it. A drag from it moves it, as now; a dry sensor
  only selects.
- **A puddle:** a left press on a `PuddleItem` where no part or fixture is
  clears the selection, as a press on the empty board does; its release
  within the drag distance asks the gate (`Mop`, "", the x) and mops at that
  x.
- **The controller:** a press selects it, as now (it doesn't move); while
  `holdsValves()`, a release within the drag distance: with a sensor wet,
  emit `hint(stillWetText(first wet sensor))` without asking the gate;
  else ask the gate (`ResetController`), `resetController()` and emit
  `hint(reopenedText(...))`.
- **The hold:** a click on a motorized valve's handle while `holdsValves()`
  emits `hint(holdText(controller, valve))` and asks nothing.
- **The pointer:** `switchAt()` is also true over a wet sensor, a puddle
  where no part or fixture is, and the controller while `holdsValves()`.
- With the pipe tool on, none of these act, as handles don't.

- [ ] **Step 1: Write the tests in `tst_protecting`** (driven by
  `QTest::mouseClick` on the canvas viewport and `clickMenuItem`):
  - `faultMenuOnFixturesOnly`: right-click a fixture: `partContextMenu`
    holds Flip, Delete, a separator and `faultMenu`, with `noFaultAction`
    checked; right-click a part: its actions are exactly Flip and Delete.
  - `faultMenuSetsTheFault`: `burstHoseAction` → `fault()` BurstHose;
    reopened, `burstHoseAction` is checked; `noFaultAction` → None; not on
    the undo stack (`undoStack().count()` unchanged).
  - `refusedFaultChangesNothing`: a gate refusing `SetFault`: the fault
    stays None and the status bar shows the gate's text.
  - `clickOnWetSensorMops`: the sensor's stretch is gone, it is dry and
    selected; the gate saw one `Mop` with its id.
  - `dragFromWetSensorMovesWithoutMopping`: dragged 400 mm along the floor,
    away from the water: it moves there and is dry, and `puddles()` is
    unchanged (the same litres).
  - `clickOnPuddleMops`: a click on the strip away from parts mops that
    stretch only.
  - `controllerClickResets`: Shut, every sensor dry: a click opens both
    motorized valves, the alarm light goes out, the status bar shows
    `reopenedText`.
  - `controllerRefusesWhileWet`: two wet sensors, one mopped: a click on
    the controller changes nothing and the hint names the other sensor.
  - `knobRefusedWhileTheAlarmHolds`: Closing, then Shut: a click on MV1's
    handle leaves it as it is and shows `holdText`; the gate was not asked.
  - `mopAndResetAskTheGate`: a gate refusing `Mop` and `ResetController`:
    nothing changes and its text shows.
  - `pointerShowsMopAndReset`: the canvas cursor is a pointing hand over a
    wet sensor, a puddle and the controller in alarm; an arrow over a dry
    sensor and a calm controller.
  - `pipeToolClicksDoNotMopOrReset`.
  - `clicksAreNotEdits`: faults, mops and resets leave the undo stack
    unchanged, and undo and redo don't change them.
  - `menuAndHintsFollowLanguage`: the menu's texts in ru and kk.
- [ ] **Step 2: Stub** the new `UserAction` kinds and field; handle them
  in every `switch` on `Kind`.
- [ ] **Step 3: Run `tst_protecting`:** the new tests fail on their
  assertions.
- [ ] **Step 4: Implement** in `EditorScene`; translations as in Task 7.
- [ ] **Step 5: Run `tst_protecting`, `tst_editing`, `tst_fixtures`,
  `tst_simulating`, `tst_gate`, then the full suite:** all pass.
- [ ] **Step 6: Commit** `F09: faults, mops and the reset, through the gate`.

### Task 10: The status bar's conditions

**Files:**
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`
- Test: `tests/gui/tst_protecting.cpp`

**Interfaces:**
- Consumes: `conditions()` (Task 6), `conditionText` (Task 7).

`showIdleMessage()` shows the pipe tool's instruction while that tool is on,
else `conditionText` of the last of `conditions()`, else "Ready", with no
timeout. `MainWindow` remembers the idle text it last showed; on the
simulation's `solved()` and `advanced()` and on a language change it
recomputes it and shows it only if the status bar's current message is the
last idle text (a hint showing keeps its time, and the idle text comes back
when it ends, as now).

- [ ] **Step 1: Write the tests in `tst_protecting`:**
  - `statusBarShowsTheNewestCondition`: a wrong seal leaking shows its joint
    text; then a sensor gets wet: "LS1 is wet"; the alarm: "LC1: leak
    alarm"; the drive's end: "LC1 has shut MV1, MV2"; mop and reset (the
    reset's hint shows first, then, after the hint's timeout, the leak's
    text again); fix the seal: "Ready".
  - `poursAreNotConditions`: a lone meter on the cold line pours: "Ready".
  - `hintStaysUntilItsTimeout`: a refused drop's hint stays while a
    condition starts; when the hint is cleared the condition shows.
  - `conditionsFollowLanguage`: the wet sensor's text in ru and kk after a
    language switch, without a restart.
- [ ] **Step 2: Run `tst_protecting`:** the new tests fail on their
  assertions.
- [ ] **Step 3: Implement** in `MainWindow`.
- [ ] **Step 4: Run `tst_protecting`, `tst_gate`, `tst_placing`,
  `tst_piping`, then the full suite:** all pass.
- [ ] **Step 5: Commit** `F09: the status bar names what is going on`.

### Task 11: Acceptance: the scenario, ADR 0025, the roadmap, smoke test and gates

**Files:**
- Create: `docs/adr/0025-leaks-leak-controller-and-events.md`
- Modify: `docs/adr/README.md`, `docs/roadmap.md`
- Test: `tests/gui/tst_protecting.cpp`

- [ ] **Step 1: Write the scenario,** the design's five cases, each its own
  test function starting with a click on Pause, the unit placed through the
  editor (`window->findChild<Editor *>()->place`, `placeFixture`, the Pipe
  tool for the machine's pipe): a cold line `ball-valve`, `motorized-valve`,
  `meter`, `manifold-2` and a cap; a hot line `ball-valve`,
  `motorized-valve`, `manifold-2` and a cap; the controller; a washing
  machine on the floor at x 900, piped from cold outlet 1. Valves by clicks
  on their handles, faults through the menu, time through ×60 and Pause,
  mops and the reset by clicks.
  1. `scenarioFlaxOnAUnion`: the BV1–MV1 joint selected and set in the
     panel (`jointWayCombo` "Union", the nut seal's `sealCombo_1` "Flax with
     paste"): no leak with BV1 closed; BV1 opened: the joint leaks the hand
     value √(4 / (300 + bv)) within 1e-3, its red label shows, the status
     bar reads "Joint BV1 – MV1 leaks: winding on a union nut"; after a
     ×60 run of `elapsed()` e0 to e1, its puddle holds the flow × (e1 −
     e0)/60 within 1e-6; a sensor dropped under the cold line is wet, and
     10 s of time later MV1 and MV2 are shut while the joint still leaks
     and the litres still rise.
  2. `scenarioBurstHoseWetsItsSensor`: a sensor dropped 40 mm right of the
     machine, none under the cabinet; BV1, BV2 and outlet 1 opened;
     `burstHoseAction` on the machine: its red label shows; run until the
     sensor is wet: the alarm started at e0 + t* within 1e-6, where t* =
     `litresToReach(cold x, sensor left, sensor right)` / flow × 60 (read
     `elapsed()` − (10 − `driveTimeLeft()`)); 10 s later MV1 and MV2 are
     shut.
  3. `scenarioLitresStopRising`: after that, 60 s more: `floor()`'s litres
     unchanged.
  4. `scenarioResetBringsTheWaterBack`: a click on the controller: refused,
     the hint names the sensor; `noFaultAction`, a click on the sensor (dry,
     its puddle gone), a click on the controller: MV1 and MV2 open; the
     machine's button: it runs, `fixtureFlow` > 0.
  5. `scenarioWithoutASensorWaterPilesUp`: only a sensor under the cold
     line; the hose burst; a ×60 run of five simulated minutes: the floor's
     litres are the burst flow × the time within 1e-6, the machine's puddle
     is 600 mm wide and the sensor dry, MV1 and MV2 open.

  Screenshots `scenario-1-joint`, `scenario-1-alarm`, `scenario-2-wet`,
  `scenario-3-stopped`, `scenario-4-reset`, `scenario-5-piling-up`, plus
  `fault-menu` and the conditions in `ru` and `kk`.
- [ ] **Step 2: Run them.** They should pass on the code of Tasks 1–10. If
  one fails, the code is wrong: find the cause with
  superpowers:systematic-debugging and fix the code, not the test.
- [ ] **Step 3: Write ADR 0025, "Leaks, the leak controller and events",**
  in the template's form, standing on its own: the leak sources and their
  elements (wrong seals, one seep per joint; burst hose and drip on the cold
  hose, on or off; damage above the rating, kept by id, core-only until
  F11; pours as before), `SeepResistance` and the burst's pour law,
  `LeakingFlow`; where water lands; puddles by leak and place, their width
  law and cap, stretches, water staying until mopped; sensors wet while
  water reaches them, not latching; the controller's states, the drive time
  in simulated time, the hold, the reset (opening at once), the controller
  by id; time cut at wetting and at the drive's end; the new live state and
  user actions (`SetFault`, `Mop`, `ResetController`); the status bar's
  conditions (newest still going, pours not conditions); **reference data:**
  the drive time 10 s, kind *practice*, within 8 s (Аквасторож Оригинал,
  model 0808.01, instruction at
  https://master-water.ru/files/pdf/instrukcziya-privod-akvastorozh-original_removed.pdf)
  and 21 s (Neptun Bugatti Pro 12 V, product card at
  https://www.21vek.by/control_fittings/bugattipro121_neptun.html), both
  retailers' copies, checked 2026-12-14, the makers' own pages not found.
  Rejected: leaks worked out after the solve; protection beside the
  simulation; a fixed wet patch; one shared floor; a drip down the drain;
  the hand override during the alarm; a latching sensor; pours as
  conditions. It amends ADRs 0013 (`driveTime`), 0014 (the drive time's
  reference data, recorded here because ADRs are never rewritten; this is
  how the design's "ADR 0014 gets a row" is done), 0018 and 0024 (the new
  user actions and live state), 0021 (water reveals a wrong seal) and 0023
  (leak elements; time cut at wetting and the drive). Add its row to
  `docs/adr/README.md`, and "amended by 0025" to the rows of 0013, 0014,
  0018, 0021, 0023 and 0024.
- [ ] **Step 4: Update the roadmap:** F09's entry gets its design and plan
  links, as F08's has; F11's entry gains "From F09: parts above their
  rating are damaged in the core and keep leaking; F11's spike is what
  shows it in the app."; F09's status ☑.
- [ ] **Step 5: Smoke-test the real binary:** `cmake --build build`, then
  `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3;
  import -window root build/screenshots/app-f09.png; kill $!'`. Look at it.
  With `xdotool` in the same session (ad hoc, not a test), drop a ball
  valve and a meter on the cold line, click the ball valve's handle so the
  meter's free bottom pours, wait 5 s and check `app-f09-leak.png`: drops
  under the meter and a puddle with its litres on the floor.
- [ ] **Step 6: Run the quality gates:** `scripts/quality_gates.sh` green;
  `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing; the full suite
  passes; look at every `f09-*.png`.
- [ ] **Step 7: Commit** `F09: scenario test, ADR 0025; mark F09 done`.
