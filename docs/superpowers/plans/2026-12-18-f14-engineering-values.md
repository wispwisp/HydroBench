# F14 Engineering Values Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** "Show engineering details" reveals every value that changes what
the simulation computes, editable in place, undoable and saved; pipes and
fittings break above their rating as parts do, and broken things can be
replaced.

**Architecture:**
- **One mechanism for every value.** An `EngineeringValue` enum with one table
  of keys, ranges, steps and decimals. Each object (part, joint, pipe, fixture,
  riser, the pressure test) keeps only the values that differ from its
  default, in an `EngineeringValues` map. `Project` addresses any object by one
  string, so the editor, the undo command, the file and the panel rows are
  each written once.
- **`Simulation` reads values from `Project`.** Damage grows from parts to
  joints and pipes, kept by object and by how the object is made.
- **The app** gets a remembered setting, rows in Properties and the pressure
  test panel, selectable risers and two replace actions.

Order: 1–3 breaking and replacing; 4–8 values in the core and the file; 9–12
editor and panels; 13 acceptance.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt`, Qt Test offscreen,
CTest, Ninja; build dir `build/`.

**Spec:** `docs/superpowers/specs/2026-12-18-f14-engineering-values-design.md`,
approved 2026-12-18. Read it first: its value tables, "Breaking", "Replacing"
and "Files" are the requirements, and this plan doesn't repeat them all. Also
ADRs 0017, 0018, 0023–0028 and 0031. Electricity's port sources (git-ignored):
`electricity/tests/core/tst_engineering.cpp`,
`electricity/tests/gui/tst_engineering.cpp`, `electricity/docs/adr/0034*`.

## Global Constraints

- **Layers (ADR 0006).** Values, ranges, effects and the file in `hydrocore`
  (Qt Core only); rows, texts, the setting and selection in `hydrobench_lib`.
- **TDD (CLAUDE.md).** Test first, seen failing *on its assertion*; a compile
  error is not red, so a new function first gets a stub returning an empty
  value. Fix the code, never the test.
- **Existing tests.** The owner approved exactly these changes, and no others:
  1. Task 1: `tst_simulation::backflowThroughAnOpenMixer` (exact seep flows)
     and `tst_pressuretest::ratedBelowNamesThePartsTheTestWouldDamage` :1129.
  2. Task 5: the 16 `setRiserPressure` calls, and
     `tst_protection::resetStartsTheWaterFresh` :533–534.
  3. Task 8: `tst_projectfile` :201 (version 1→2) and :367 ("newer" 2→3).

  If any other existing test fails, stop and report it with the reason. Don't
  edit it. `compareDesigns` may only grow.
- **Defaults are today's numbers.** Keep the constants' names (`RiserPressure`,
  `TestPressure`, …): they are the defaults, and tests use them.
- **MSVC (docs/windows-ci.md).** `u"…"_s` or `QStringLiteral` everywhere;
  `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing; never split a
  `u"…"_s` literal over two lines; no local that hides a member; every path of
  a helper returns.
- **Style.** SPDX header on new files; `clang-format -i` on every changed C++
  file in each task; comments only where the logic isn't obvious.
- **Translations.** Every new `tr()`/`translate()` text gets ru, kk and en in
  the task that adds it: `cmake --build build --target update_translations`,
  fill `translations/hydrobench_{ru,kk,en}.ts`, keep `translations_complete`
  green.
- **Aggregates.** Tests build `PlacedPart`, `PlacedFixture`, `Pipe` and
  `JointChoice` positionally: a new field goes last, with a `{}` initializer.
- **GUI tests.** Offscreen, `useTemporarySettings()` in `initTestCase`,
  `clearSettings()` in `init`, real clicks and keys, screenshots through
  `saveScreenshot(widget, u"f14"_s, u"<step>"_s)`; open each one and look.
- **Shells.** ctest and gates run in the foreground with a timeout; no
  `pgrep -f` loops; stop every shell you started, by PID.
  - `cmake --build build`
  - `ctest --test-dir build --output-on-failure -R '^<name>$'`
- **Commits.** By path:
  `git add -- <paths> && git commit -m "<msg>" -- <paths>`, ending with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Branch
  `f14-engineering-values`. Never push.
- **Never edit** `CLAUDE.md`. Ignore the two `*_claudecode_isolation_container.sh`
  scripts and `claudecode.dockerfile`.

## Review Focus

1. **A number typed for one object, then another object selected.** Pipes,
   parts and joints share the "Rated pressure" row, so a pending number must
   never land on the newly selected one. Task 10: `typedValueNeverLandsOnAnotherObject`.
2. **Typing in the test panel while the clock runs.** The panel refreshes on
   every tick, and a refresh must not overwrite half-typed digits. Task 12:
   `aTickLeavesTheTypedNumberAlone`.
3. **A decimal comma.** In Russian and Kazakh "12,5" must be read as 12.5,
   not refused or read as 125. Task 10: `decimalCommaIsRead`.
4. **A riser at 0 bar.** The range allows it: the unit must simply be dry,
   with no NaN and no warning, and a cistern must just not fill. Task 5:
   `aRiserAtZeroLeavesTheUnitDry`.
5. **Every value at its extremes at once.** λ 0.2, a 4 mm bore, 50 m, ζ 1000
   and the opposite corner must still settle (`qWarning` fails the test).
   Task 6: `extremeValuesStillSettle`.

---

### Task 1: Core: pipes and joints break above their rating

**Files:**
- Modify: `src/core/leaks.h`, `src/core/project.{h,cpp}` (`Joint`, `makeJoint`
  :729), `src/core/simulation.{h,cpp}` (`ratedBelow` :373, `build` :1085–1190,
  `settle` :1205, `knock` :1275), `src/app/conditiontext.cpp` (:115 switch)
- Test: `tests/core/tst_protection.cpp`, `tst_events.cpp`,
  `tst_pressuretest.cpp`, `tst_simulation.cpp`, `tst_joints.cpp`

**Interfaces (produces):**
```cpp
// leaks.h: Leak::key is "damage:<id>" for all three kinds of damage; Leak::id is the joint's key
// or the pipe's id for the new ones.
enum class LeakKind : std::uint8_t { Pour, Joint, Fault, JointDamage, PipeDamage, Damage };
// project.h, last in Joint: bar, the lowest rating of its fittings; 0 without fittings
double ratedPressure = 0;
// simulation.h
struct Break { double at = 0; double rated = 0; /* bar; defaulted == */ };
// What broke the object (a part's or pipe's id, a joint's key) as it is made now; none: whole.
[[nodiscard]] std::optional<Break> breakOf(const QString &object) const;
// The unit's broken objects, flowing or not: joints, then pipes, then parts.
[[nodiscard]] QStringList broken() const;
// Now joint keys, pipe ids and part ids, in broken()'s order.
[[nodiscard]] QStringList ratedBelow(double bar) const;
```
`damagePressure(partId)` stays (`breakOf(id)`'s `at`, or 0).

- [ ] **Step 1: Write the failing tests.** Use each file's helpers; `S` is 300.
  - `tst_joints`, `ratedPressureIsTheWeakestFittings`: ball valve, meter, ball
    valve on cold. `BV1|WM1` (coupling 16, nut connector 10) is 10; the riser
    joint, with no fittings, is 0.
  - `tst_protection`:
```cpp
void jointAboveItsRatingBreaks()  // cold: ball-valve, meter, ball-valve (shut); riser 12, first open
    const QString above = first + u'|' + meter, below = meter + u'|' + last;
    QCOMPARE(simulation.broken(), (QStringList{ above, below }));   // the meter is rated 16
    VERIFY_NEAR(simulation.breakOf(above)->at, 12);
    VERIFY_NEAR(simulation.breakOf(above)->rated, 10);
    const double inlet = 12 / (1 + bv * std::pow(1 / std::sqrt(S)
                                                 + 1 / std::sqrt(S + zeta15(9)), 2));
    const QList<Leak> leaks = simulation.leaks();
    QCOMPARE(kinds(leaks), (QList<LeakKind>{ LeakKind::JointDamage, LeakKind::JointDamage }));
    QCOMPARE(leaks[0].key, u"damage:"_s + above);
    QCOMPARE(leaks[0].point, (joint.from + joint.to) / 2);
    VERIFY_NEAR(leaks[0].flow, std::sqrt(inlet / S));
    // back to 4 bar: both still leak
void jointAtItsRatingHolds()      // the same at exactly 10 bar: broken() is empty
void pipeAboveItsRatingBreaks()   // sectionLine + machine on an mp-16 pipe, outlet open, riser 12
    QCOMPARE(*simulation.breakOf(pipe), (Break{ 12, 10 }));  // within 1e-3
    // its leak is PipeDamage, after every JointDamage and before the section's Damage; its point
    // is half of the route's length along project.pipeRoutes().value(pipe); a step(60) gives a
    // puddle at that point's x
    // rows: pex-16 (16 bar) and ppr-20 (20) hold; mp-16 with the outlet shut holds
void brokenIsKeptByHowItIsMade()
    // the mp-16 pipe above at 4 bar again: updatePipe to ppr-20 -> breakOf none; back -> broken.
    // removePipe and addPipe(the same Pipe) -> broken.
    // the meter's upper joint: setJointChoice Union -> whole; restoreJointChoices -> broken.
void jointSealedWrongAndBrokenHasBothLeaks()  // keys "joint:<key>" and "damage:<key>"
```
  - `tst_events`:
```cpp
void knockBreaksPipesAndJoints()  // machineLine({ball-valve, meter}, mp-16), machine on, then off
    const double flow = std::sqrt(4 / (bv + zeta15(9) + outletR + pipeR(8, 12.0) + orificeR(12)));
    const double felt = 4 + spike(flow, 12.0);                    // 14.952
    // broken with at = felt, rated 10: BV1|WM1, WM1|M1, the pipe; the riser joint and the cap's
    // (no fittings) are whole; lastKnock().lines[0].peak is still the parts' highest
void knockSparesWhatItDoesNotReach()
    // machineLine({ball-valve, meter, check-valve}, mp-16): the meter's two joints are whole;
    // a second mp-16 machine pipe on outlet 2: shut -> whole, open -> broken
```
  - `tst_pressuretest`, `overpumpingBreaksAMetalPlasticPipe`: `testUnit` with its
    pipe changed to `mp-16`, `prepareAtTheManifold`, outlet 1 open. After 10
    strokes `broken()` is empty; after the 11th it holds the pipe and `m1`,
    and `testResult().leaks` has both, so the test isn't `passed()`.

- [ ] **Step 2: Build with stubs, run the five tests, see each new one fail on
  its assertion.**
  `ctest --test-dir build --output-on-failure -R '^tst_(protection|events|pressuretest|simulation|joints)$'`

- [ ] **Step 3: Implement.**
  - `m_damage` becomes `QHash<QString, Break>` keyed by how the object is made:
    a part's id; `"<pipe id>/<system>"`; `"<joint key>/<fitting ids joined by +>"`.
  - `Built` gets one list of what can break, in `broken()`'s order, each with
    its object, key, rating and nodes (a part's ports, a pipe's two ends, a
    joint's `b` port). `settle()`, `ratedBelow()` and `knock()` all use it, so
    the rule (strictly above, 1e-9) is written once.
  - A knock reaches a joint whose `a` and `b` are both in `knockReach(line)`,
    and a pipe of the line whose outlet valve is open. They feel the pressure
    at their node after the shut plus the line's spike. `LineKnock::felt` and
    `peak` stay parts only.
  - New openings go after the faults: joints, pipes, parts, each
    `SeepResistance`. Ask `pipeRoutes()` only when a pipe is broken.
  - `leakText`'s switch gets the two kinds returning `{}`; Task 2 fills them.

- [ ] **Step 4: Make the two approved test changes, and only these.**
  - `ratedBelowNamesThePartsTheTestWouldDamage` :1129 expects
    `(QStringList{ unit.f1 + u'|' + unit.sp1, unit.sp1 + u'|' + unit.cv, unit.cv })`.
    Line 1138 stays `{ unit.m1 }`.
  - `backflowThroughAnOpenMixer` :616–631: both meter joints of both lines now
    seep. With `a` seeps at the meter's inlet and 2 behind it,
    `inlet = P / (1 + bv·(a/√S + 1/√(S/4 + meterR))²)`; the meter carries
    `√(inlet/(S/4 + meterR))` and the valve that plus `a·√(inlet/S)`. Cold:
    P 1.5, a 1 (the joint). Hot: P 4, a 2 (the joint and the meter). The
    damage pressures and zero flows stay as they are.

- [ ] **Step 5: Run the five tests, then the whole suite.** Expected: pass.
- [ ] **Step 6: Commit.** "F14: pipes and fittings break above their rating"

---

### Task 2: App: what the window says and shows of a broken pipe or joint

**Files:**
- Modify: `src/app/conditiontext.{h,cpp}`, `pressuretestpanel.cpp` (:205–225,
  `designations`), `sceneitems.{h,cpp}` (`PipeItem`), `editorscene.cpp`
  (`showWater` :445), `propertiespanel.cpp` (`fittingName` moves out), translations
- Test: `tests/gui/tst_protecting.cpp`, `tests/gui/tst_pressuretesting.cpp`

**Interfaces:**
- Consumes: Task 1's `breakOf`, `ratedBelow`, `LeakKind`.
- Produces:
```cpp
// conditiontext.h
[[nodiscard]] QString fittingName(const Catalog &catalog, const QString &id);
// "M1", "joint WM1 – CV1" or "pipe to Kitchen mixer, cold", for a list or a hint.
[[nodiscard]] QString objectName(const Project &project, const QString &object);
// sceneitems.h, PipeItem
void setFlagged(bool flagged); // in the no-fit red: it leaked in a failed test
[[nodiscard]] bool isFlagged() const;
```

- [ ] **Step 1: Write the failing tests.**
  - `tst_protecting`, `brokenPipeAndJointAreNamed`, a row each, checking
    `leakText` and the status bar once it is the newest condition:
    - `Pipe to Washing machine, cold leaks: damaged at 12.0 bar, rated 10.0 bar`
    - `Joint BV1 – WM1 leaks: Meter nut connector damaged at 12.0 bar, rated 10.0 bar`
  - `tst_protecting`, `brokenPipeDripsFromItsMiddle`: a `drops:damage:<pipe>`
    item sits at the leak's point. Screenshot `broken-pipe`.
  - `tst_pressuretesting`, `overpumpedPipeIsFlaggedAndListed`: an mp-16 pipe
    pumped to 11 at the manifold, then the test run to its end. `resultLabel` has
    the pipe's text, and `PipeItem::isFlagged()` is true for that pipe only.
    Before pumping, with a catalog copy whose mp-16 is rated 8,
    `ratedBelowLabel` contains "pipe to Washing machine". Screenshot
    `test-broken-pipe`.

- [ ] **Step 2: Run both tests; the new ones fail on their assertions.**
- [ ] **Step 3: Implement.** Damage texts take both numbers from `breakOf`,
  parts included, so a text stays true when the rating is edited later. The
  joint text names the chain's lowest-rated fitting (the first, if equal). The
  panel's line becomes "At %1 these would be above their rating: %2", parts by
  designation, the others by `objectName`.
- [ ] **Step 4: Run both tests and `translations_complete`; look at the
  screenshots.**
- [ ] **Step 5: Commit.** "F14: broken pipes and joints are named, drip and are outlined"

---

### Task 3: Replacing broken things

**Files:**
- Modify: `src/core/simulation.{h,cpp}`, `src/core/useraction.h`,
  `src/app/pressuretesttext.cpp` (`testRefusal`), `src/app/editorscene.{h,cpp}`
  (`mousePressEvent` :747, `showContextMenu` :945), translations
- Create: `docs/adr/0032-pipes-and-fittings-break-and-replacing.md`; update
  `docs/adr/README.md` and 0025's status line
- Test: `tests/core/tst_protection.cpp`, `tests/core/tst_tutorial.cpp`,
  `tests/gui/tst_protecting.cpp`

**Interfaces (produces):**
```cpp
// simulation.h. A new one is whole: a mesh clean, a meter at 0; valves stay. Drops the test, solves.
bool replaceBroken(const QString &object); // false unless it is in broken()
bool replaceAllBroken();                   // false if nothing is broken
// useraction.h
Replace, // id: the broken object; "" for everything broken
```
Menu actions: `replaceAction` "Replace with a new one", `replaceAllAction`
"Replace everything broken".

- [ ] **Step 1: Write the failing tests.**
  - `tst_protection`, `replacingMakesItWhole`: the broken check valve, joint and
    pipe of Task 1, riser back at 4. Each `replaceBroken` empties its `breakOf`
    and ends its leak; a second call is false. The puddles stay. A broken meter
    (a catalog copy with the meter rated 8) goes back to `meterLitres` 0 and
    `caught` 0, and an open valve replaced stays open.
  - `replacingAtTheSamePressureBreaksItAgain`: at 12 bar `replaceBroken(check)`
    is true and `breakOf(check)->at` is 12 again.
  - `replaceAllTakesOnlyTheUnitsOwn`: a broken check valve removed, then
    `replaceAllBroken()`, then the part added back with its id: still broken.
  - `replacingDropsTheTest`: after a finished failed test with the needle at 0,
    `testStage()` is `None`.
  - `tst_tutorial`, `replaceIsNeverExpected`: on the `joints` page `check` gives
    `NotNow`.
  - `tst_protecting`, through real right-clicks:
    - `brokenPartHasReplace`: the menu of a broken part ends with
      `replaceAction`; `replaceAllAction` shows only with two or more broken.
      A whole part's menu has neither.
    - `brokenJointHasOnlyReplace`: a broken joint opens a menu of just these; a
      whole joint opens none.
    - `replacingAboveTheRatingHints`: the status bar reads
      `CV1 broke again at 12.0 bar: lower the pressure first`; for everything,
      `joint BV1 – WM1, CV1 broke again: lower the pressure first`.
    - `replaceAsksTheGateAndTheTest`: refused by a gate, nothing changes; with
      the pump holding water the hint is `Release the pressure first`. The undo
      stack stays clean. Screenshot `replace-menu`.

- [ ] **Step 2: Run the three tests; the new ones fail on their assertions.**
- [ ] **Step 3: Implement.** `Kind::Replace` joins `testRefusal`'s "Release the
  pressure first" group. The scene asks `m_editor.allowed`, then calls the
  simulation, then compares `breakOf` to hint.
- [ ] **Step 4: Write ADR 0032:** breaking by how an object is made, the order
  joints–pipes–parts and why, what a knock reaches, text from the break's own
  rating, replacing as a live action. It amends 0025 ("Fittings, pipes and
  fixtures keep no damage"), 0027 :120 and 0028 :102.
- [ ] **Step 5: Run the three tests, then the suite; look at the screenshot.**
- [ ] **Step 6: Commit.** "F14: replace what is broken"

---

### Task 4: Core: the values, their ranges and where they are kept

**Files:**
- Create: `src/core/engineering.{h,cpp}`, `tests/core/tst_engineeringvalues.cpp`
  (`add_core_test(tst_engineeringvalues core/tst_engineeringvalues.cpp)`),
  `docs/adr/0033-engineering-values.md`
- Modify: `src/core/project.{h,cpp}`, `src/core/simulation.h`,
  `src/core/pressuretest.h`, `src/core/CMakeLists.txt`,
  `tests/core/designcompare.h`, `docs/adr/README.md`

**Interfaces (produces):**
```cpp
// engineering.h
enum class EngineeringValue : std::uint8_t {
    DayPressure, NightPressure, DropPressure,            // a riser; the drop on the cold one only
    RatedPressure,                                       // a part, a joint with fittings, a pipe
    Loss, OutletLoss, ClogLitres, KnockShare, DriveTime, // a part
    InnerDiameter, Friction,                             // a pipe
    Flow, MinPressure, ClosingTime,                      // a fixture
    TestPressure, WorkingPressure, HoldMinutes           // the pressure test
};
struct ValueSpec { EngineeringValue value; const char *key; double min, max, step; int decimals; };
[[nodiscard]] const ValueSpec &valueSpec(EngineeringValue value);
[[nodiscard]] std::optional<EngineeringValue> valueFromKey(QStringView key);
// Whether a field with the value's decimals shows both as the same number.
[[nodiscard]] bool showsTheSame(EngineeringValue value, double a, double b);
using EngineeringValues = QMap<EngineeringValue, double>; // only those that differ from the default

// project.h. PlacedPart, PlacedFixture, Pipe and JointChoice each end with:
EngineeringValues values{};
[[nodiscard]] QString pressureTestId(); // "pressure-test"
// An object: a part's, pipe's or fixture's id, a joint's key, a riser's id or pressureTestId().
[[nodiscard]] QList<EngineeringValue> valuesOf(const QString &object) const; // in row order
[[nodiscard]] double value(const QString &object, EngineeringValue value) const;        // in use
[[nodiscard]] double defaultValue(const QString &object, EngineeringValue value) const; // 0: none
[[nodiscard]] EngineeringValues ownValues(const QString &object) const;
// Replaces all of the object's own values; one equal to its default is not kept. False, changing
// nothing, for a value the object doesn't have, one out of range (NaN too), or a working pressure
// above the test pressure. One changed() if anything differs.
bool setOwnValues(const QString &object, const EngineeringValues &values);
bool setValue(const QString &object, EngineeringValue value, double x); // the others stay
```
The table (key, min–max, step, decimals):

| Value | | Value | |
|---|---|---|---|
| `dayPressure`, `nightPressure`, `dropPressure` | 0–16, 0.1, 1 | `innerDiameter` | 4–50, 0.1, 1 |
| `ratedPressure` | 1–100, 1, 1 | `friction` | 0.005–0.2, 0.001, 3 |
| `loss`, `outletLoss` | 0.01–1000, 0.1, 2 | `flow` | 0.5–60, 0.1, 1 |
| `clogLitres` | 10–100000, 10, 0 | `minPressure` | 0.1–6, 0.01, 2 |
| `knockShare` (%) | 0–100, 5, 0 | `closingTime` | 0–5, 0.01, 2 |
| `driveTime` | 1–120, 1, 0 | `testPressure` | 1–25, 0.5, 1 |
| `holdMinutes` | 1–240, 5, 0 | `workingPressure` | 1–16, 0.5, 1 |

Which objects have which: `RatedPressure` where the type has one; `Loss` where
`type.loss > 0`; `OutletLoss` where `outletLoss > 0`; `ClogLitres` where the
type has a mesh; `KnockShare` where `softensKnock`; `DriveTime` where
`driveTime > 0`; `ClosingTime` where `fastClosing`.

- [ ] **Step 1: Write the failing tests** in `tst_engineeringvalues`:
  - `defaultsAreTheCatalogsAndTheNorms`: a row per value, e.g. cold riser
    4/7.5/1.5, hot riser without `DropPressure`, ball valve ζ 0.3 and 40 bar,
    `manifold-2` outlet ζ 11, strainer and meter 300 L, arrestor 25 %,
    motorized valve 10 s, ppr-20 14.4 / mp-16 12.0 / pex-16 11.6 mm and
    20/10/16 bar, λ 0.03, kitchen mixer 7.2 and 1.96 and 0 s, test 9/6/30. A
    gauge, a sensor, the controller and the riser joint: `valuesOf` is empty.
    The toilet has no `ClosingTime`.
  - `rangesAreChecked`: for each value min and max are accepted; min − step,
    max + step and NaN are refused with nothing changed and no `changed()`.
    Test and working pressure are set together, so only the range decides.
  - `theDefaultIsNotKept`: 12 then the default leaves `ownValues` empty.
  - `workingNeverAboveTest`: test 5 alone is refused (working is 6);
    `{5, 4}` together is accepted; then working 5.5 is refused.
  - `flippingAndMovingKeepValues`, `copiesKeepValues` (`layoutIfAdded` leaves
    the source alone; `replace` takes the parts' and the unit's values).
  - `aJointsRatingIsKeptWithPlainSeals`: rating 25 on an untouched joint gives
    `Joint::ratedPressure` 25 and one stored choice; back to the default, none
    is stored. Removing the neighbour drops it; `restoreJointChoices` returns it.
  - `showsTheSameRounds`: 14.4 and 14.399999 for `InnerDiameter` yes; 0.030 and
    0.031 for `Friction` no.

- [ ] **Step 2: Build with stubs; run; each fails on its assertion.**
- [ ] **Step 3: Implement.** Move the constants that are defaults
  (`RiserPressure`, `NightRiserPressure`, `DroppedRiserPressure`,
  `ArrestorShare`, `MeshStepLitres`, `TestPressure`, `WorkingPressure`,
  `HoldSeconds`) into `engineering.h`, names unchanged; `project.h` includes it.
  `updatePart` keeps copying only `flipped` and `setPoint`, so values survive a
  flip. `setJointChoice` checks `choice.values` and stores a plain-default
  choice when it has values; a choice whose way can't be used ignores its
  rating too. `copyStateFrom` carries the unit's values; `compareDesigns`
  compares `ownValues` of both risers and the pressure test.
- [ ] **Step 4: Write ADR 0033:** the setting; one enum, table and map for every
  value; what belongs (does it change what the simulation computes?); values in
  effect while hidden; the risers and the test in the unit, and why `replaced()`
  comes before `changed()` (Task 5). It amends 0024, 0026, 0027 and 0028; index
  it in `docs/adr/README.md`.
- [ ] **Step 5: Run it, `tst_project`, `tst_joints`, `tst_pipes`,
  `tst_projectfile`.** Expected: pass.
- [ ] **Step 6: Commit.** "F14: engineering values on the unit's objects"

---

### Task 5: Core: riser and test pressures come from the unit

**Files:**
- Modify: `src/core/simulation.{h,cpp}` (`riserPressure` :86,
  `setRiserPressure` goes, `reset` :146, `testWatch` :570), `src/core/pressuretest.h`,
  `src/core/project.{h,cpp}` (`replace` :557), `src/core/tutorial.cpp` (:606),
  `src/app/mainwindow.cpp` (`takeOver` :886)
- Test: `tst_engineeringvalues`, `tst_tutorial`, `tests/gui/tst_files.cpp`, and
  the approved changes

**Interfaces:**
- Consumes: `Project::value`, `setValue`, `riserId`, `pressureTestId`.
- Produces:
```cpp
// project.h, signal: in replace(), before its changed(): every object is another one now.
void replaced();
// pressuretest.h: bar, where whole strokes from 0 first reach that test pressure.
[[nodiscard]] double pumpedTo(double testPressure); // 9 -> 9, 8.5 -> 9
```

- [ ] **Step 1: Write the failing tests.**
  - `tst_engineeringvalues`:
    - `risersFollowTheUnit`: day 5 and 3.5, night 8 (cold) and 6 (hot), drop 1.
      By day 5/3.5; at night 8/6; with the drop too, 1/6. One `solved()` per
      change that differs.
    - `testFollowsTheUnit`: test 8, working 5, hold 10. Eight strokes give
      `Holding` with `stageTimeLeft()` 600; `step(600)` gives `Lowering`; three
      releases `Working`; `step(600)` `Done`. At test 8.5 the ninth stroke starts
      it. Changing a value during a stage drops the test.
    - `aRiserAtZeroLeavesTheUnitDry`: `QTest::failOnWarning()`; the cold riser at
      0 with a cistern filling: flows and pressures are 0 and finite, the
      level stays through `step(60)`, `isSettled()`.
    - `replacedUnitStartsWhole`: a check valve `p2` broken at 12 bar, then
      `project.replace(other)` where `other` (4 bar) has a check valve `p2`:
      `broken()` is empty, `elapsed()` 0, no puddle, test mode off. Opened at
      12 bar itself, `other` breaks.
  - `tst_tutorial`, `startsWholeAfterAnOverpressuredUnit`: the same unit, then
    `goTo(1)`: nothing is broken.
  - `tst_files`, `newStartsWholeAfterAnOverpressuredUnit`: File → New, a check
    valve placed with the same id, 4 bar: no damage.

- [ ] **Step 2: Run them; they fail on their assertions.**
- [ ] **Step 3: Implement.** Split `reset()` into a private `forget()` (clears
  every live thing, no solve) and `solve()`. `replaced()` calls `forget()`, so
  the solve after `changed()` is the new unit's first. `takeOver` and
  `Tutorial::goTo` drop their `reset()` call: it would solve the *old* unit at
  its own pressure and pass the damage on by id. Update `takeOver`'s comment.
- [ ] **Step 4: Make the approved test changes, and only these.** The 16 calls
  `simulation.setRiserPressure(line, bar)` become
  `project.setValue(riserId(line), EngineeringValue::DayPressure, bar)`:
  `tst_events` :264; `tst_simulation` :585, 638, 941, 942; `tst_protection`
  :408, 423, 439, 455, 465, 500, 501; `tst_simulating` :604, 608, 708;
  `tst_protecting` :290 (and this plan's own from Tasks 1–3).
  `resetStartsTheWaterFresh` :533–534 expects 12 and 6. No other expected value
  changes.
- [ ] **Step 5: Run the whole suite.** Expected: pass.
- [ ] **Step 6: Commit.** "F14: riser and test pressures belong to the unit"

---

### Task 6: Core: what the other values do

**Files:**
- Modify: `src/core/hydraulics.{h,cpp}`, `src/core/simulation.{h,cpp}`
  (`meshSteps` :40, `openShare` :864, `step` :955, `build` :1085–1136, `knock` :1275),
  `docs/adr/0014-plumbing-reference-data.md`
- Test: `tests/core/tst_engineeringvalues.cpp`

**Interfaces (produces):**
```cpp
// hydraulics.h
[[nodiscard]] double pipeResistance(double lengthM, double innerMm, double friction = PipeFriction);
// simulation.h: what a close of that many s leaves of a pipe's spike: min(1, 2L/(a·t)); 1 at 0 s
[[nodiscard]] double closingShare(double lengthM, double seconds);
```

- [ ] **Step 1: Write the failing tests.** Copy the hand laws from
  `tst_events.cpp` (`lossR`, `zeta15`, `pipeR` with a λ argument, `orificeR`,
  `spike`). On `machineUnit` with the machine on, each value alone, within 1e-3:
  - `lossesChangeTheFlow`: valve ζ 5; section ζ 3; `OutletLoss` 40 (on both
    outlets); against `√(4/ΣR)`.
  - `pipeValuesChangeTheFlowAndTheKnock`: inner 10 mm, λ 0.05; the knock's spike
    uses the 10 mm bore.
  - `ratingsMoveTheBreakingPoint`: a check valve rated 25 and a joint rated 25
    hold at 12; an mp-16 pipe rated 5 breaks at 6; raising the rating of
    something broken leaves it broken with the old `rated`.
  - `fixtureValuesSizeTheOpening`: flow 20 at 1.0 bar gives R = 1.0/400.
  - `clogLitresSetTheStep`: a strainer at 100 L is at share 0.9 after 100 L and
    0.8 after 200; set to 50 at 200 L it is 0.6 at once; `caught` unchanged.
    The step lands at its exact moment whatever the tick (1 s and 60 s agree).
  - `theBestArrestorCounts`: two arrestors in reach, the farther at 10 % and the
    nearer at 25 %: the farther is named and the spike is a tenth; equal shares
    name the first from the manifold up; 0 % gives a spike of 0 and still a
    `LineKnock`.
  - `aSlowerCloseKnocksSofter`: `closingShare(3, 0.05)` is 0.25,
    `closingShare(3, 0)` and `closingShare(3, 0.01)` are 1. A machine on 3 m
    closing in 0.05 s has a quarter of its 0 s spike, and its flow is 0 at once.
    A mixer with pipes of 3 m and 6 m: each line by its own length.
  - `extremeValuesStillSettle`: `QTest::failOnWarning()`; every value of the unit
    at min, then at max, then alternating, machine on and off, `step(60)` each:
    `isSettled()` and every pressure and flow finite.

- [ ] **Step 2: Run; each fails on its assertion.**
- [ ] **Step 3: Implement.** Every catalog read of these numbers in
  `simulation.cpp` goes through `m_project.value(...)`. ADR 0014 gains the
  closing-time formula; look its source (Michaud) up and cite only what you have
  confirmed.
- [ ] **Step 4: Run it and the whole suite.** Expected: pass, with no other
  test touched.
- [ ] **Step 5: Commit.** "F14: the values drive the simulation"

---

### Task 7: Core: motorized valves shut at their own times

**Files:**
- Modify: `src/core/leakcontroller.{h,cpp}`, `src/core/simulation.{h,cpp}`
  (`resetController` :824, `step`, `onProjectChanged` :595, `setMotorizedOpen`)
- Test: `tests/core/tst_leakcontroller.cpp`, `tests/core/tst_engineeringvalues.cpp`

**Interfaces (produces):**
```cpp
// leakcontroller.h
void setDriveTime(double driveTime);  // s from the alarm; a running drive ends by the new one
[[nodiscard]] double driven() const;  // s since the alarm was raised; 0 unless closing
// simulation.h: driveTimeLeft() is now until the last valve has shut.
```

- [ ] **Step 1: Write the failing tests.**
  - `tst_leakcontroller`, `driveTimeCanChange`: raised at 10 s, advanced 4;
    `driven()` 4; set to 20 gives `timeLeft()` 16; set to 3 gives `timeLeft()` 0
    and `advance(0)` returns `Shut`.
  - `tst_engineeringvalues`, on a cold line with a riser seep, two motorized
    valves (5 s and 20 s), a controller and a sensor at the seep:
    - `valvesShutAtTheirOwnTimes`: at the alarm `driveTimeLeft()` is 20. Just
      before 5 s both are open; just after, the first is shut and the state is
      `Closing`; after 20 s both are shut and it is `Shut`. One `step(60)` and
      sixty `step(1)` agree.
    - `resetDuringTheDriveReopensWhatItShut`: at 7 s, floor mopped, the reset
      opens the first and leaves the second; a valve the user had shut before
      the alarm stays shut. After `Shut` a reset opens every one, as now.
    - `aTimeChangedDuringTheDriveCountsFromTheAlarm`: at 7 s the second set to
      3 s shuts at once and the state is `Shut`.
    - `aControllerWithoutAValveKeepsTenSeconds`.

- [ ] **Step 2: Run; they fail on their assertions.**
- [ ] **Step 3: Implement.** The controller's drive time is the longest of the
  placed motorized valves', or the catalog's largest without one. A moment in
  `step()` also ends where the next valve's time does. Remember which valves
  this alarm shut, cleared when an alarm is raised or reset. A `changed()`
  applies new times before it solves.
- [ ] **Step 4: Run both and `tst_protection`, `tst_tutorialscript`.** Pass.
- [ ] **Step 5: Commit.** "F14: motorized valves shut at their own times"

---

### Task 8: Files, version 2

**Files:**
- Modify: `src/core/projectfile.{h,cpp}`, `docs/adr/0026-project-files.md`
  (a short "Amended by F14" section)
- Create: `tests/core/data/v2-unit.hydro`
- Test: `tests/core/tst_projectfile.cpp`

**Format.** A part, fixture, pipe or joint gets `"values": { "<key>": number }`
with `ValueSpec::key`, only when it has own values. The root gets
`"unit": { "cold-riser": {…}, "hot-riser": {…}, "pressure-test": {…} }`, each
only when it has own values, and `"unit"` only if any has. An unchanged unit's
file differs from version 1 only in `version`.

- [ ] **Step 1: Write the failing tests.**
  - `valuesRoundTrip`: `buildEveryKind` with at least one own value of every
    `EngineeringValue`, including test 5 with working 4 and test 20 with
    working 16: `compareDesigns`, and the same bytes written twice.
  - `unchangedUnitWritesNoValues`: no `"values"` or `"unit"` anywhere.
  - `refuses_data` rows, each naming its place: a value out of range, text for a
    number, an unknown key, `loss` on a gauge (a side part), `ratedPressure` on
    a joint without fittings, `dropPressure` on the hot riser, an unknown
    object in `unit`, working above test, `values` not an object.
  - `opensVersion2Fixture`: the frozen file, asserted value by value.
    `opensVersion1Fixture` stays as it is and also has no own values.
- [ ] **Step 2: Run; the new ones fail on their assertions.**
- [ ] **Step 3: Implement.** `ProjectFileVersion = 2`; `UpgradeSteps` gets one
  step returning its argument. Read each object's values with `setOwnValues`
  in one call, so test and working pressure are checked together.
- [ ] **Step 4: The approved test changes:** :201 expects 2; the "newer" row
  :367 uses 3.
- [ ] **Step 5: Run `tst_projectfile` and `tst_files`.** Expected: pass.
- [ ] **Step 6: Commit.** "F14: project files version 2"

---

### Task 9: Editing a value: the editor, undo and the gate

**Files:**
- Modify: `src/core/useraction.h`, `src/app/editor.{h,cpp}` (`setSealing` :140,
  `setPipeSystem`), `src/app/editcommands.{h,cpp}`, `src/app/pressuretesttext.cpp`
- Test: `tests/gui/tst_editcommands.cpp`, `tests/core/tst_tutorial.cpp`

**Interfaces (produces):**
```cpp
// useraction.h
EditValue, // id: the object, as Project::value() names it
// editor.h. Typing the default puts the object back on it. False, without asking the gate, when a
// field would show the same number.
bool setValue(const QString &object, EngineeringValue value, double x);
// editcommands.h
class OwnValuesCommand : public QUndoCommand
{ public: OwnValuesCommand(Project &project, QString object, EngineeringValues after); };
```

- [ ] **Step 1: Write the failing tests** in `tst_editcommands` (give it
  `target_include_directories(… PRIVATE core)` for `designcompare.h`, as
  `tst_files` has), with a recording gate:
  - `setValueIsOneUndoStep`: a row per kind of object; push, undo, redo compared
    with `compareDesigns`; the gate was asked `EditValue` with the object.
  - `sameNumberIsNoEdit`: 14.4 on a ppr-20 pipe (14.399…) pushes nothing and
    asks nothing. A file's 12.04 shown as 12.0 and confirmed stays 12.04.
  - `typingTheDefaultClearsIt`: after 12.0, 14.4 leaves `ownValues` empty.
  - `anotherSystemOrWayStartsFromItsDefaults`: values on a pipe, then
    `setPipeSystem`: all three are the new system's; one undo brings back the
    system and the values. The same for `setJointWay` and the joint's rating.
  - `anotherSealKeepsTheRating`, `lengthKeepsThePipesValues`.
  - `deletingAndUndoingKeepsValues`: part, fixture with its pipes, pipe.
  - `pumpedWaterRefusesAValue`: hint `Release the pressure first`.
  - `tst_tutorial`, `valueEditsAreNeverExpected`: `EditValue` on the expected
    joint of the `joints` page gives `NotNow`.
- [ ] **Step 2: Run; they fail on their assertions.**
- [ ] **Step 3: Implement.** `Kind::EditValue` joins `testRefusal`'s edit group.
- [ ] **Step 4: Run both tests.** Expected: pass.
- [ ] **Step 5: Commit.** "F14: edit a value through the editor"

---

### Task 10: The setting and the rows in Properties

**Files:**
- Create: `src/app/engineeringtext.{h,cpp}`, `src/app/valuerow.{h,cpp}`,
  `tests/gui/tst_engineering.cpp`; register
  `add_gui_test(tst_engineering gui/tst_engineering.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)`
  with `target_include_directories(tst_engineering PRIVATE core)`
- Modify: `src/app/settings.{h,cpp}`, `src/app/mainwindow.{h,cpp}` (settings
  menu :254, `retranslateUi`), `src/app/propertiespanel.{h,cpp}`,
  `src/app/CMakeLists.txt`, translations

**Interfaces (produces):**
```cpp
// settings.h, key "engineeringDetails"
bool savedEngineeringDetails(); // false when unset
void saveEngineeringDetails(bool shown);
// engineeringtext.h, in the current language
[[nodiscard]] QString valueName(EngineeringValue value);             // "Inner diameter"
[[nodiscard]] QString valueUnit(EngineeringValue value);             // " mm"; "" for ζ and λ
[[nodiscard]] QString valueText(EngineeringValue value, double x);   // "14.4 mm"
// valuerow.h: a label and a spin box for one value. Objects: "valueRow_<key>", "valueLabel_<key>",
// "valueSpin_<key>", with ValueSpec::key. It edits nothing itself.
class ValueRow : public QWidget
{
public:
    ValueRow(EngineeringValue value, QWidget *parent = nullptr);
    [[nodiscard]] EngineeringValue value() const;
    void showValue(double inUse, double defaultValue); // the number, the texts, "Default: 14.4 mm"
    void setLimits(double min, double max);            // narrower than the spec's
    [[nodiscard]] double typed();                      // reads the text typed so far
signals:
    void committed(); // Enter, or the focus leaving
};
// propertiespanel.h
void setEngineeringDetails(bool shown);
```
Menu action `engineeringDetailsAction` in the Settings menu, after Theme:
"Show engineering details". Heading label `engineeringHeading`: "Engineering".

- [ ] **Step 1: Write the failing tests** in `tst_engineering`, on a window with
  a cold line, a joint with fittings, an mp-16 pipe and a kitchen mixer, driven
  by clicks and keys:
  - `detailsOffShowsNothingNew`: part, joint, pipe, fixture selected in turn: no
    visible `engineeringHeading` or `valueRow_*`. Screenshot `off-part`.
  - `detailsOnShowsEachObjectsRows`: after the menu click, each object's visible
    rows are exactly `valuesOf(object)`, with `value()` shown and the tooltip
    naming the default; a gauge and the riser joint have no heading; a part's
    `propertiesRating` line is hidden. With details off again it shows the value
    in use. Screenshots `on-part`, `on-joint`, `on-pipe`, `on-fixture`.
  - `typingEditsAndUndoes`: 9 and Enter in the pipe's inner diameter; `value()`
    is 9.0; Ctrl+Z puts back 12.0 in the model and the field.
  - `focusAloneEditsNothing`: click into every field and out: the undo stack is
    clean.
  - `decimalCommaIsRead`: ru, then kk: `12,5` in Rated pressure gives 12.5.
  - `typedValueNeverLandsOnAnotherObject`: `15` typed in a pipe's Rated pressure
    without Enter, then `selectJoint` called directly, then a click on another
    part: neither the joint nor the part has own values.
  - `typedValueIsSaved`: typed without Enter, then Ctrl+S: it is in the file.
  - `settingIsRemembered`: a second window opens with details on.
- [ ] **Step 2: Run; they fail on their assertions.**
- [ ] **Step 3: Implement.** One `ValueRow` per value but the three test ones,
  under the basic rows. Fill a row before showing or hiding it, and show or
  hide it once: hiding a focused spin box finishes its edit. Names: "By day",
  "At night", "During a drop", "Rated pressure", "Loss coefficient ζ", "Outlet
  loss coefficient ζ", "Litres to clog by 10%", "Knock let through", "Closing
  time" (valve and fixture), "Inner diameter", "Friction factor λ", "Flow",
  "Minimum pressure", "Test pressure", "Working pressure", "Hold time, each
  stage".
- [ ] **Step 4: Run it, `tst_properties`, `tst_preferences`,
  `translations_complete`; look at the screenshots.** No text is cut off.
- [ ] **Step 5: Commit.** "F14: engineering rows in Properties"

---

### Task 11: Risers can be selected

**Files:**
- Modify: `src/app/sceneitems.{h,cpp}` (`BoardItem`), `src/app/editorscene.{h,cpp}`,
  `src/app/propertiespanel.{h,cpp}`, `src/app/mainwindow.cpp` (:170–186), translations
- Test: `tests/gui/tst_engineering.cpp`

**Interfaces (produces):**
```cpp
// sceneitems.h, BoardItem
[[nodiscard]] bool onRiser(Line line, QPointF scenePos) const; // its pipe, 14 mm wide, or its label
void setSelectedRiser(std::optional<Line> line); // drawn as a selected pipe
[[nodiscard]] std::optional<Line> selectedRiser() const;
// editorscene.h
void setRisersSelectable(bool on); // off at first; turning it off lets a selected one go
[[nodiscard]] QString selectedRiserId() const; // "" if none
void selectRiser(const QString &id);           // "" clears; like selectPipe: one thing at a time
signals: void riserSelectionChangedTo(const QString &id);
// propertiespanel.h
void showRiser(const QString &id); // title "Cold riser" or "Hot riser" (riserTitle), its rows
```

- [ ] **Step 1: Write the failing tests:**
  - `riserIsNotSelectableWithDetailsOff`: a click on it selects nothing.
  - `clickSelectsARiser`: details on; a left click on the pipe, a right click on
    the label: selected, no menu, three rows for cold and two for hot, the
    Delete key changes nothing, `deleteAction` is disabled. Selecting a part
    clears it, and the other way round. Screenshot `riser`.
  - `whatIsInFrontWins`: a click where the first joint meets the riser selects
    the joint; with the pipe tool or the pump pick on, a riser click selects
    nothing.
  - `detailsOffLetsTheRiserGo`; `newLetsTheRiserGo` (`dropTransientState`).
  - `editingTheRiserChangesTheWater`: 5 and Enter in By day: `coldRiserLabel`
    and the gauge follow at once.
- [ ] **Step 2: Run; they fail on their assertions.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run it, `tst_editing`, `tst_canvas`, `tst_piping`; look.** Pass.
- [ ] **Step 5: Commit.** "F14: select a riser and edit its pressures"

---

### Task 12: The pressure test's values, and texts that follow the unit

**Files:**
- Modify: `src/app/pressuretestpanel.{h,cpp}`, `src/app/conditiontext.cpp`
  (:160–166), `src/app/mainwindow.{h,cpp}` (:608–625, `saveTo`, `maybeSave`),
  translations
- Test: `tests/gui/tst_engineering.cpp`

**Interfaces (produces):**
```cpp
// pressuretestpanel.h
void setEngineeringDetails(bool shown);
void sendTypedValues(); // as PropertiesPanel's
```

- [ ] **Step 1: Write the failing tests:**
  - `testValuesShowWithDetailsOnly`: the rows `testPressure`, `workingPressure`
    and `holdMinutes`, in the mode.
  - `testPanelFollowsTheUnit`: 8, 5 and 10 typed: `stageLabel` reads `Pump to 8.0
    bar`; after eight strokes `Stage 1 of 2: hold at 8.0 bar` and `10:00` left;
    then `Let the pressure down to 5.0 bar`. At test 10.5 `ratedBelowLabel`
    starts `At 11.0 bar`. Screenshot `test-values`.
  - `testAndWorkingLimitEachOther`: at test 8, typing 9 in working ends at 8.
  - `aTickLeavesTheTypedNumberAlone`: the test field's text half-typed, then
    `simulation.step(1)` and `solved()`: the text is unchanged.
  - `pumpedWaterKeepsTheOldTestValue`: the needle at 3, 7 and Enter: the hint
    `Release the pressure first`, and the field shows 9.0 again.
  - `textsFollowTheUnit`: risers at night 8 and 8: the status bar reads `Night
    pressure: the risers are at 8.0 bar` and the button's tooltip has `8.0 bar`;
    at 8 and 6: `Night pressure: the cold riser is at 8.0 bar, the hot one at 6.0
    bar`, and the tooltip names both. Drop 1: the drop's text and tooltip.
    Test 8: `pressureTestAction`'s tooltip. All still right after switching to
    ru and after Undo.
  - `typedTestValueIsSaved`: as in Task 10, through Ctrl+S and through File →
    New's unsaved-changes box.
- [ ] **Step 2: Run; they fail on their assertions.**
- [ ] **Step 3: Implement.** The rows refresh only on `Project::changed()`, a
  language change or the setting, never on `solved()` or `advanced()`. The
  window's tooltips also refresh on `Project::changed()`. `ratedBelow` is asked
  at `pumpedTo(test pressure)`, and its line names that pressure.
- [ ] **Step 4: Run it, `tst_pressuretesting`, `tst_waterevents`, `tst_files`,
  `translations_complete`; look.** Expected: pass.
- [ ] **Step 5: Commit.** "F14: the pressure test's values and the texts that name pressures"

---

### Task 13: Acceptance: the scenario, the tutorial check, docs and gates

**Files:**
- Modify: `tests/gui/tst_engineering.cpp`, `docs/roadmap.md` (F14 ☑, links to
  the design and this plan, the values' list as built)

- [ ] **Step 1: Write `scenario`,** the design's ten steps in order, on two lines
  as ADR 0014 lists them (ball valve, motorized valve, strainer, meter, check
  valve, reducer with a gauge, tee with an arrestor, one `manifold-3`, cap),
  with the kitchen mixer (8 m cold and hot), the toilet (1.5 m) and the washing
  machine (3 m), every valve open. Figures measured on today's code:
  - Step 3: the mixer's cold pipe carries 4.405 L/min at 8 m and 3.618 at 40 m.
    The tap itself falls only from 8.810 to 8.773, as hot makes up for it, so
    assert the pipe's flow within 0.01 and the tap's as lower.
  - Step 4: the cistern fills in 50 s at 4.0 bar and 87 s at 1.0 (1 s steps).
  - Step 6: the knock's spike is 1.658 bar at 0 s and a quarter of it at 0.05 s.
  - Step 7: at 12 bar `broken()` is, by designation, the joints F1–WM1 and
    WM1–CV1, then CV1, and the status bar reads `CV1 leaks: damaged at 12.0 bar, rated 10.0 bar`.
  - Step 9: `compareDesigns` before and after; with details off every reading is
    the same; a second window remembers the setting.
  - Step 10: screenshots `ru-on`, `ru-off`, `kk-on`, `kk-off` at 1024×700 with a
    pipe and then a part selected, the Properties dock scrolled to its end.

- [ ] **Step 2: Write `tutorialWorksWithDetailsOn`:** the setting on, then
  `startTutorial(pageOf(…))` for `joints` and `test-fix`, each walked with
  `actOnRing` to its end; before each gesture a ring lies over the field it asks
  for (`jointWayCombo`, `sealCombo_<n>`) and that field is visible. Screenshots
  `tutorial-joints`, `tutorial-test-fix`.

- [ ] **Step 3: Run both.** A failure here is a bug in the app: fix it there.
  Open every `f14-*` screenshot and check that nothing is cut off and that the
  off state looks as before F14.

- [ ] **Step 4: Docs.** Update the roadmap; check that ADRs 0032 and 0033 and
  the index say what was built. Commit with the tests: "F14: the scenario and
  the roadmap".

- [ ] **Step 5: Run the full suite,** then the Clang build and tests from
  `docs/windows-ci.md` ("Before a push"), in a scratch folder.

- [ ] **Step 6: Smoke test** with a settings folder holding the language and
  `engineeringDetails=true`:
  `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3; import -window root build/screenshots/app-f14.png; kill $!'`.
  Look at it.

- [ ] **Step 7: Run `scripts/quality_gates.sh`** in the foreground with a
  timeout. Fix any failure, re-run, commit fixes by path.
