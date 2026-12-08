# F05 Cabinet Editor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the user drags parts from the Components dock onto the cold and hot
lines of the cabinet board, top to bottom. Parts can be moved, flipped and
deleted, with undo and redo, a properties panel, and an action gate in front of
every edit.

**Architecture:** the model of the board is a `Project` in `hydrocore`. Each
line is an ordered list of parts, plus a list of manifold sections and an
optional cap. Side parts hang on a host's side port. There is one leak
controller and a list of floor sensors. Positions are computed from the
order. In `hydrobench_lib`, an `Editor` asks the gate, then checks the model
and pushes an undo command. The scene, the menus and the properties panel do
every edit through it. The scene (`EditorScene`, `CanvasView`, `PartItem`) is
ported from Electricity (`electricity/`, git-ignored) and cut down to lines.
Order:
1. Catalog fields.
2. Model: line parts and geometry.
3. Model: the other places.
4. Model: flip, set point, designations.
5. Commands, the gate and the `Editor`.
6. The scene and canvas in the window.
7. Drag and drop.
8. Editing by mouse and menus.
9. The properties panel.
10. The gate through the UI.
11. Acceptance.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg, Test,
LinguistTools), Graphics View, `QUndoStack`, Qt Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-08-f05-cabinet-editor-design.md` (approved);
- `docs/roadmap.md`, section F05;
- ADRs 0005, 0006, 0007, 0008, 0011, 0012, 0013 and 0014.

## Global Constraints

- **Layers:** `project.*`, `board.h` and `useraction.h` live in `hydrocore`
  (Qt Core only, no GUI). The commands, `Editor`, `ActionGate`, scene, items,
  canvas and panel live in `hydrobench_lib`.
- **Porting rule (ADR 0007):** each ported test goes in first. It compiles
  against an empty stub and fails on an assertion before the code comes over.
  Rename, drop what lines don't need, and never copy a file whole without
  reading it. Never port Electricity's rails, busbars, wires, loads,
  enclosures, supply, simulation or tutorial code.
- **Units:** scene units and model geometry are millimetres. Pressure is in
  bar.
- **Board geometry** (`src/core/board.h`, namespace `Board`, `inline
  constexpr double`):

  | Name | Value | Meaning |
  |---|---|---|
  | `Width`, `Height` | 1160, 1080 | the board rect is (0, 0, 1160, 1080) |
  | `ColdAxis`, `HotAxis` | 130, 710 | x of each line's axis |
  | `RiserBottom` | 40 | risers run from y 0 to 40 on the axes |
  | `JointGap` | 30 | between neighbours, riser to first part, line to manifold, sections, section to cap, side port to side part |
  | `BottomLimit` | 1060 | nothing of a line may go below it |
  | `ColdManifoldLimit` | 590 | right edge of the cold manifold with its cap; also the x where the board's cold half ends |
  | `HotManifoldLimit` | 1140 | the same for the hot manifold |
  | `ControllerX`, `ControllerY` | 920, 70 | the leak controller's top-left |
  | `FloorY` | 1400 | the floor line; a sensor's bottom edge lies on it |
  | `FloorLeft`, `FloorRight` | -300, 1460 | the floor's ends |
  | `FloorBandTop`, `FloorBandBottom` | 1300, 1440 | where a sensor drop counts as "on the floor" |
  | `SideHostReach` | 100 | how close a side-part drop (the part's centre) must be to a free side port; a gauge's centre sits 69 from its port |

- **Layout** (all from the lists, never stored):
  - a line part's `in` and `out` ports are on its line's axis. The first
    part's top is at `RiserBottom + JointGap` (70). Each next top is the
    previous bottom plus `JointGap`. The line's bottom is the last part's
    bottom, or `RiserBottom` when the line is empty;
  - the first manifold section's `in` port is at (axis + `JointGap`, line
    bottom + `JointGap`). Each next section's `in` is at the previous `out`
    x + `JointGap`, on the same y. This puts the elbow one gap right of and
    one gap below the line's bottom;
  - a cap's or vent's port is at the last section's `out` x + `JointGap`, on
    the `in` ports' y;
  - a side part's port is at the host's `side` port x + `JointGap`, on the
    side port's y;
  - a flipped part is mirrored top to bottom: a port at (x, y) in the picture
    sits at (x, height − y).
- **Lines:** `Line::Cold` is the board's left part (x < `ColdManifoldLimit`)
  and `Line::Hot` the right part. A drop picks its line this way.
- **Catalog additions** (`parts.json`, still `"schemaVersion": 1`):
  - `mount` (required): `"line"`, `"manifold"`, `"manifold-end"`, `"side"`,
    `"board"` or `"floor"`;
  - `designation` (required): one to three uppercase Latin letters;
  - `setPoint` (optional): bar, only on the reducer, 3.

  | Part | mount | designation |
  |---|---|---|
  | `ball-valve`, `ball-valve-union` | line | BV |
  | `motorized-valve` | line | MV |
  | `y-strainer` | line | F |
  | `meter` | line | WM |
  | `meter-spacer` | line | S |
  | `check-valve` | line | CV |
  | `reducer` | line | PRV |
  | `tee` | line | T |
  | `gauge-6`, `gauge-10`, `gauge-16` | side | PG |
  | `arrestor` | side | WA |
  | `plug-1-2`, `plug-1-4` | side | P |
  | `manifold-2`, `manifold-3`, `manifold-4` | manifold | M |
  | `manifold-cap` | manifold-end | C |
  | `air-vent` | manifold-end | AV |
  | `leak-controller` | board | LC |
  | `floor-sensor` | floor | LS |

- **Set point:** `MinSetPoint = 1.5`, `MaxSetPoint = 6.0` (bar, in
  `catalog.h`), step 0.1, default 3.0 from the catalog. Task 1 checks the
  range against Valtec's VT.089 passport. If the passport gives another
  range, use the passport's and change these constants everywhere this plan
  names them.
- **Ids:** placed parts are `p<n>`, from a counter that only grows. An undo
  restores a part under its old id.
- **Designations:** prefix plus a number per prefix, in board order:
  - the cold line's parts from top to bottom, each followed by its side part;
  - then the cold manifold's sections from left to right, then its cap;
  - then the hot line in the same order;
  - then the controller;
  - then the sensors from left to right.

  They are never stored and never translated.
- **MIME type:** `application/x-hydrobench-part`. The data is the part id in
  UTF-8. Fixtures produce no MIME data and start no drag.
- **Object names** the tests use: `canvasView` (now a `CanvasView`),
  `paletteTree`, `paletteDock`, `propertiesDock`, `propertiesPanel`,
  `propertiesName`, `propertiesDesignation`, `propertiesRating`,
  `propertiesScale`, `propertiesDirection`, `propertiesPicture`, `setPointSpin`,
  `propertiesEmpty`, `editMenu`, `viewMenu`, `undoAction`, `redoAction`,
  `flipAction`, `deleteAction`, `fitAction`.
- **Shortcuts:**
  - Undo is `QKeySequence::Undo`;
  - Redo is Ctrl+Shift+Z and Ctrl+Y on every platform;
  - Delete is `QKeySequence::Delete` with `Qt::WidgetShortcut` on the canvas;
  - Fit is Ctrl+0.

  The Undo and Redo texts are plain "Undo" and "Redo". Never use
  `createUndoAction`.
- **Translation:** English source. Every new UI text is translated in
  `hydrobench_ru.ts` and `hydrobench_kk.ts` in the same task that adds it, so
  `translations_complete` stays green. Exact translations the tests pin:

  | Source | ru | kk |
  |---|---|---|
  | Edit | Правка | Өңдеу |
  | Undo | Отменить | Болдырмау |
  | Redo | Повторить | Қайталау |
  | Delete | Удалить | Жою |
  | Flip | Развернуть | Кері бұру |
  | View | Вид | Көрініс |
  | Fit to window | По размеру окна | Терезе өлшеміне сыйғызу |
  | Properties | Свойства | Қасиеттер |
  | Cold | Холодная | Суық |
  | Hot | Горячая | Ыстық |

- **Hints** (context `Editor`, English exact, from `Editor::placementHint`):

  | Placement | Hint |
  |---|---|
  | `PastBoardBottom` | No room: the line would run past the bottom of the board. |
  | `ManifoldTooWide` | No room: the manifold would run into the other line or off the board. |
  | `NoSidePort` | Gauges, arrestors and plugs go on a tee or on the reducer's gauge port. |
  | `PortTaken` | That port is taken. |
  | `NoManifold` | A cap or an air vent closes a manifold's free end. Place a manifold section first. |
  | `EndClosed` | This manifold's end is already closed. |
  | `SecondController` | The unit already has a leak controller. |
  | `OffFloor` | Floor sensors go on the floor. |
  | `OnSensor` | Another sensor is already there. |
  | `Outside` | Drop parts onto the cabinet board. |
  | `Invalid` | This part can't go there. |

- **Code style:** the existing files' style: SPDX header, `#pragma once`,
  `[[nodiscard]]` on getters, a one-line comment on each declaration whose
  meaning isn't plain, and clang-format.
- **Commits:**
  - each task ends with a commit `F05: <what>`;
  - the body ends with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`;
  - author `git -c user.name=wisp -c user.email=forworkandtravel@yandex.ru commit`,
    as the repo's history uses and no git config is set.
- **Build and test:** `cmake --build build` and `ctest --test-dir build
  --output-on-failure` (the `dev` preset's `build/`). Screenshots go to
  `build/screenshots/f05-<step>.png`.

## Review Focus

Five cases the spec implies but no scenario names, most likely first. Each has
its test in the owning task:

1. **An undo that removes the selected part** (for example, undoing its
   placement) must clear the selection and the properties panel, not leave a
   dangling id. Task 8, `undoOfPlacementClearsSelection`; Task 9,
   `panelClearsWhenItsPartGoes`.
2. **Ctrl+Z, Delete or Esc pressed while a part is being dragged with the
   mouse** must cancel the move cleanly: no crash, and no item left floating.
   Task 8, `undoDuringAMoveCancelsIt`.
3. **A language switch** keeps the designations and retranslates the riser
   labels, the hints and the open properties panel. Task 6,
   `languageSwitchKeepsDesignations`; Task 9, `panelFollowsLanguage`.
4. **A drag that leaves the canvas, or a drop refused by the model or the
   gate,** leaves no preview item behind. Task 7,
   `previewGoesAwayOnLeaveAndRefusal`; Task 10, `refusedDropLeavesNoPreview`.
5. **A set point typed outside 1.5–6.0, or an unchanged value,** never reaches
   the model as a bad value or an empty undo step. Task 9,
   `setPointStaysInRangeAndSkipsNoOps`.

---

### Task 1: Catalog fields for placing

**Files:**
- Modify: `src/core/catalog.h`, `src/core/catalog.cpp`,
  `resources/catalog/parts.json`
- Test: `tests/core/tst_catalog.cpp`

**Interfaces:**
- Produces, in `catalog.h`:
  ```cpp
  enum class Mount : std::uint8_t { Line, Manifold, ManifoldEnd, Side, Board, Floor };
  inline constexpr double MinSetPoint = 1.5, MaxSetPoint = 6.0; // bar
  // added to PartType:
  Mount mount = Mount::Line;
  QString designation;             // "BV", the prefix of placed parts' designations
  std::optional<double> setPoint;  // bar, the default; only a reducer has one
  ```

- [ ] **Step 1: Check the set point range against the source**

  Download `https://valtec.ru/document/technical/VT.089-0926.pdf` into the
  scratchpad, in its own folder. Extract the text with `pdftotext` if it is
  installed. Otherwise use a short Python script with `zlib` that inflates
  the streams and decodes the text through each font's ToUnicode map. Run
  it with `python3 -I` from a different folder. Look for the setting range
  ("диапазон настройки") and the factory setting ("заводская настройка").
  Write down the result for Task 2's ADR: the range with its page and table,
  or "could not be read". A range other than 1.5–6.0 replaces
  `MinSetPoint`/`MaxSetPoint` here and in every later task.

- [ ] **Step 2: Write the failing tests**

  - The test fixture's part `x` gains `"mount": "line", "designation": "BV"`.
    The schema now needs both, so this is part of the red step.
  - `loadsValidCatalog`: add `QCOMPARE(part.mount, Mount::Line);` and
    `QCOMPARE(part.designation, u"BV"_s);`.
  - `rejectsInvalidCatalog_data` gets these rows, each expecting one error
    that names the part:
    - `mount` missing;
    - `mount` `"wall"`;
    - `mount` `"side"` on part `x`, which has three ports;
    - `mount` `"manifold"` without an `outlet-1`;
    - `designation` missing;
    - `designation` `""`;
    - `designation` `"bv"`;
    - `designation` `"ABCD"`;
    - `setPoint` 1.4;
    - `setPoint` 6.1.
  - New `loadsSetPoint`: a fixture part with `"setPoint": 3` loads with
    `setPoint == 3.0`, and one without has none.
  - `partsMatchSpec`: `ExpectedPart` gains `mount` and `designation`, from
    the table in Global Constraints. Assert both for every part.
    `QCOMPARE(*embeddedCatalog().part(u"reducer"_s)->setPoint, 3.0);`. No
    other part has a set point.

- [ ] **Step 3: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`.
  Expected: FAIL on the new assertions. A compile error doesn't count as red:
  add the declarations first.

- [ ] **Step 4: Implement**

  Parse and validate in `loadCatalog`:
  - **mount and ports:** a line part has `in` and `out` and no `outlet-1`. A
    manifold has `in`, `out` and `outlet-1`. A manifold end and a side part
    each have exactly one port. Board and floor parts have none.
  - **designation:** matches `^[A-Z]{1,3}$`.
  - **setPoint:** within [`MinSetPoint`, `MaxSetPoint`].

  Add the fields to all 23 parts in `parts.json`, and `"setPoint": 3` to
  `reducer`.

- [ ] **Step 5: Run the tests to see them pass**

  Run: `ctest --test-dir build --output-on-failure`. Expected: all pass.

- [ ] **Step 6: Commit** `F05: catalog mount, designation and set point`.

---

### Task 2: The model, part 1: line parts and their geometry

**Files:**
- Create: `src/core/board.h`, `src/core/project.h`, `src/core/project.cpp`,
  `docs/adr/0015-plumbing-model.md`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`,
  `docs/adr/README.md`
- Test: `tests/core/tst_project.cpp` (`add_core_test(tst_project core/tst_project.cpp)`)

**Interfaces:**
- Consumes: `Catalog`, `PartType::mount`, `PartType::setPoint` (Task 1).
- Produces, in `project.h`:
  ```cpp
  enum class Line : std::uint8_t { Cold, Hot };

  // Where a part goes; each kind of part reads only its own fields.
  struct Spot
  {
      Line line = Line::Cold; // line parts, manifold sections, caps and vents
      int index = 0;          // line parts and sections: position in the list, counted without
                              // the part being moved
      QString host{};         // side parts: the tee's or reducer's id
      double x = 0;           // floor sensors: the picture's left edge
      friend bool operator==(const Spot &, const Spot &) = default;
  };

  struct PlacedPart
  {
      QString id;           // stable "p<n>"; empty until added
      QString type;         // catalog part id
      bool flipped = false; // fitted against the flow; arrowed parts only
      double setPoint = 0;  // bar; a part type with a set point, else 0
      friend bool operator==(const PlacedPart &, const PlacedPart &) = default;
  };
  [[nodiscard]] PlacedPart partFromType(const PartType &type); // not flipped, the type's set point

  enum class Placement : std::uint8_t {
      Fits, PastBoardBottom, ManifoldTooWide, NoSidePort, PortTaken, NoManifold, EndClosed,
      SecondController, OffFloor, OnSensor,
      Outside, // set by the scene: dropped away from the board and the floor
      Invalid  // unknown type, a fixture, or an index outside the list
  };

  class Project : public QObject
  {
      Q_OBJECT
  public:
      explicit Project(const Catalog &catalog, QObject *parent = nullptr);
      [[nodiscard]] const Catalog &catalog() const;
      [[nodiscard]] const QList<PlacedPart> &lineParts(Line line) const; // top to bottom
      [[nodiscard]] const PlacedPart *part(QStringView id) const;        // nullptr if absent
      [[nodiscard]] std::optional<Spot> spot(QStringView id) const;
      // Whether the type fits at the spot, with movingId (and what it carries) taken off first.
      [[nodiscard]] Placement placement(const QString &type, const Spot &spot,
                                        QStringView movingId = {}) const;
      QString addPart(PlacedPart part, const Spot &spot); // keeps a non-empty id; "" if refused
      bool removePart(QStringView id);
      bool movePart(QStringView id, const Spot &to);
      [[nodiscard]] QRectF partRect(QStringView id) const;  // the picture, mm; empty if absent
      [[nodiscard]] QPointF portPosition(QStringView id, QStringView port) const;
      // The picture rect the type would get at the spot, with movingId taken off first.
      [[nodiscard]] QRectF rectIfPlaced(const QString &type, const Spot &spot,
                                        QStringView movingId = {}) const;
  signals:
      void changed(); // after every successful mutation
  };
  ```

- [ ] **Step 1: Write the failing tests** (`tst_project`, against stubs that
  return empty or `Invalid`)

  - `insertsInOrderAndPushesDown`: add ball-valve, y-strainer, meter and
    check-valve at indexes 0, 1, 2, 3 on the cold line. The types come out in
    that order. Then add a reducer at index 3: the order is ball-valve,
    y-strainer, meter, reducer, check-valve. The check valve's top equals the
    reducer's bottom + 30.
  - `computesLineGeometry`: the ball valve's rect is (130 − 22, 70, 44, 54).
    Every line part's `in` and `out` `portPosition` has x 130 (710 on the
    hot line). Each top is the previous bottom + 30.
  - `removeClosesTheGap`: remove the strainer. The meter's top becomes the
    ball valve's bottom + 30.
  - `movesWithinAndAcrossLines`:
    - move the meter (index 2 of 4) to cold index 0: it is first;
    - move it to `{Line::Hot, 0}`: the cold line no longer has it, and the hot
      line's first part is it at top 70;
    - `spot()` of the meter is `{Line::Hot, 0}`.
  - `refusesPastTheBottom`: fill the cold line with meters while
    `placement(..) == Fits`. The next one returns `PastBoardBottom`, and
    `addPart` returns "" and leaves the line unchanged. The lowest meter's
    bottom stays ≤ 1060.
  - `refusesBadIndexAndTypes`: index −1 and index size+1 return `Invalid`, and
    so do the fixture `kitchen-mixer` and an unknown type.
  - `idsAreNeverReused`:
    - add three parts (p1, p2, p3) and remove p3;
    - the next add is p4;
    - re-adding a part with id "p3" keeps "p3".
  - `emitsChangedOncePerEdit`: a `QSignalSpy` on `changed` counts 1 per
    successful add, move and remove, and 0 for a refused one.

- [ ] **Step 2: Run to see them fail.** `ctest --test-dir build -R tst_project`:
  FAIL on assertions.

- [ ] **Step 3: Implement** `board.h`, then `Project` for line parts. Ports
  Electricity's id counter and the "keeps a non-empty id" rule. Keep each line
  as a `QList<PlacedPart>`, and compute rects from the list on demand.
  `placement` for a line part removes `movingId` first, then checks the index
  range, then whether the new bottom of everything on the line would pass
  `BottomLimit`.

- [ ] **Step 4: Run to see them pass.** Full `ctest`.

- [ ] **Step 5: Write ADR 0015, "Plumbing model"**, and add it to the index.
  Cover:
  - lines as ordered lists;
  - spots and the index counted without the moving part;
  - the layout rules and the `Board` constants;
  - the `mount` field and the `setPoint` field with its range, and Task 1's
    finding on the source, or "unverified: the VT.089 passport could not be
    read";
  - that the model refuses only what can't be built, and never order,
    direction or threads;
  - the side ports, manifold, cap, controller and floor (Task 3 implements
    them).

  Rejected alternatives: free placement with snapping, and a general port
  network (the design's Approaches).

- [ ] **Step 6: Commit** `F05: model of lines and line parts; ADR 0015`.

---

### Task 3: The model, part 2: manifolds, caps, side parts, controller, sensors

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`
- Test: `tests/core/tst_project.cpp`

**Interfaces:**
- Produces, on `Project`:
  ```cpp
  [[nodiscard]] const QList<PlacedPart> &manifold(Line line) const; // sections, left to right
  [[nodiscard]] const PlacedPart *manifoldEnd(Line line) const;     // cap or vent; nullptr if none
  [[nodiscard]] const PlacedPart *sidePart(QStringView hostId) const; // nullptr if the port is free
  [[nodiscard]] const PlacedPart *controller() const;               // nullptr if none
  [[nodiscard]] const QList<PlacedPart> &sensors() const;           // in the order placed
  // The free side ports' hosts whose side port lies within SideHostReach of the point,
  // nearest first; a side port held by movingId counts as free.
  [[nodiscard]] QStringList sideHostsNear(QPointF point, QStringView movingId = {}) const;
  ```
  `removePart` and `movePart` keep their signatures. Removing a host also
  removes its side part. Removing a line's last section also removes its cap.
  Moving a line's last section to the other line also removes the source
  line's cap.

- [ ] **Step 1: Write the failing tests**
  - `placesManifoldSections`:
    - on a cold line with the tutorial parts (ball-valve, motorized-valve,
      y-strainer, meter, check-valve, reducer, tee), add manifold-3 at index 0
      and then at index 1;
    - the first `in` port is at (160, tee bottom + 30), and the second
      section's `in` x is the first's `out` x + 30;
    - a cold 4-outlet section added next returns `ManifoldTooWide`, because
      30+134+30+134+30+170 = 528 → right edge 658 > 590.
  - `fitsTheDesignManifolds`:
    - two manifold-4 on the cold line plus a cap fit (right edge 576 ≤ 590);
    - on the hot line, manifold-4, manifold-3 and a cap fit (1120 ≤ 1140),
      but manifold-4 twice plus a cap returns `ManifoldTooWide`.
  - `closesTheManifoldEnd`:
    - a manifold-cap on a line with no section returns `NoManifold`;
    - with one section it fits, and its port is at the section's `out` x + 30
      on the `in` y;
    - a second cap or an air vent returns `EndClosed`.
  - `hangsSidePartsOnFreePorts`:
    - a gauge-10 on the reducer's id fits. Its `in` port is at the reducer's
      `side` port + (30, 0);
    - a second side part on it returns `PortTaken`;
    - a gauge on the ball valve's id returns `NoSidePort`, and so does one on
      an unknown id;
    - threads aren't checked: an arrestor (½″) on the reducer's ¼″ port fits;
    - `sideHostsNear` the reducer's side port returns the reducer, and returns
      nothing once its port is taken, unless `movingId` is the gauge.
  - `hostCarriesItsSidePart`: move the reducer to the hot line. The gauge's
    rect moves with it and `sidePart(reducer)` is still the gauge.
  - `removingCascades`:
    - removing the tee removes its arrestor;
    - removing the only section removes the cap;
    - removing one of two sections keeps the cap at the new end;
    - moving the only cold section to the hot line removes the cold cap.
  - `limitCountsManifoldAndSideParts`: a line whose manifold bottom would
    pass 1060 refuses the next line part with `PastBoardBottom`, even though
    the line parts alone would fit.
  - `oneControllerAtItsPlace`: the leak-controller fits, its rect is
    (920, 70, 100, 76), and a second returns `SecondController`.
  - `sensorsLieOnTheFloor`:
    - a floor-sensor at x 0 fits, with rect (0, 1400 − 36, 70, 36);
    - one at x 40 returns `OnSensor`, and one at x 70 fits;
    - x −301 and x 1460 − 69 return `OffFloor`;
    - moving a sensor to a free x works.
  - `acceptsWrongOrders`: a manifold-3 straight under an empty line, two
    meters in a row and a check valve flipped all fit. The model never judges
    order, direction or threads.
  - `mountsMustMatchTheSpot`: a manifold-3 added with
    `{Line::Cold, 0, "p1", 500}` lands in the cold manifold at index 0,
    ignoring host and x. A ball valve with the same spot lands on the cold
    line at index 0, not in the manifold.

- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement.** Store side parts as (host id, part), and sensors
  as (x, part). `placement` dispatches on `PartType::mount`. Geometry follows
  the layout rules in Global Constraints. The bottom check uses the union of
  the line's parts, its manifold, its cap and its side parts.
- [ ] **Step 4: Run to see them pass.** Full `ctest`.
- [ ] **Step 5: Commit** `F05: manifolds, caps, side parts, controller and sensors`.

---

### Task 4: The model, part 3: flip, set point and designations

**Files:**
- Create: `docs/adr/0016-placed-parts-and-designations.md`
- Modify: `src/core/project.h`, `src/core/project.cpp`, `docs/adr/README.md`
- Test: `tests/core/tst_project.cpp`

**Interfaces:**
- Produces, on `Project`:
  ```cpp
  // Replaces flipped and setPoint of the part with that id; false if unknown, flipped on a part
  // without an arrow, or a set point outside [MinSetPoint, MaxSetPoint] (or non-zero on a type
  // without one). One changed() if anything differs.
  bool updatePart(const PlacedPart &part);
  [[nodiscard]] QStringList partIds() const;          // board order (Global Constraints)
  [[nodiscard]] QString designation(QStringView id) const; // "BV1"; "" if absent
  ```

- [ ] **Step 1: Write the failing tests**
  - `flipsOnlyArrowedParts`:
    - flipping the meter works. Its rect is unchanged, and its `in` port is
      now at the bottom edge and `out` at the top;
    - flipping the reducer keeps its `side` port's x and mirrors its y within
      the rect;
    - flipping a ball valve returns false.
  - `setPointHasItsRange`:
    - a placed reducer from `partFromType` has 3.0;
    - 1.5 and 6.0 are accepted, and 1.4, 6.1 and NaN are refused;
    - a set point on a ball valve is refused;
    - an update that changes nothing emits no `changed`.
  - `designatesInBoardOrder`: build the board below and assert every
    designation:
    - cold line: ball-valve BV1, y-strainer F1, meter WM1, check-valve CV1,
      reducer PRV1 with gauge-10 PG1, tee T1 with arrestor WA1;
    - cold manifold: M1, M2, then cap C1;
    - hot line: ball-valve BV2, reducer PRV2 with gauge-6 PG2;
    - hot manifold: M3, cap C2;
    - the controller LC1;
    - sensors at x 500 → LS2 and x 0 → LS1.
  - `designationsRenumberAfterEdits`: delete BV1. The hot ball valve becomes
    BV1, and moving the sensors swaps LS1 and LS2.

- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run to see them pass.** Full `ctest`.
- [ ] **Step 5: Write ADR 0016, "Placed parts and designations".** Cover:
  - ids `p<n>` never reused;
  - what a placed part stores (type, flipped, set point; no product, as the
    owner chose generic parts);
  - designations worked out in board order;
  - the `designation` catalog field and its prefixes;
  - why they are Latin and untranslated: printed lists and schematics must
    match.

  Rejected alternatives:
  - stored designations;
  - translated abbreviations, because Kazakh ones would be invented;
  - IEC 81346-2 codes, which can't be checked without the paid standard.

- [ ] **Step 6: Commit** `F05: flip, set point and designations; ADR 0016`.

---

### Task 5: Undo commands, user actions, the gate and the Editor

**Files:**
- Create: `src/core/useraction.h`, `src/app/actiongate.h`,
  `src/app/editcommands.h`, `src/app/editcommands.cpp`, `src/app/editor.h`,
  `src/app/editor.cpp`, `docs/adr/0017-undo-and-redo.md`,
  `docs/adr/0018-user-actions-and-the-gate.md`
- Modify: `src/core/CMakeLists.txt`, `src/app/CMakeLists.txt`,
  `tests/CMakeLists.txt`, `docs/adr/README.md`, `translations/*.ts`
- Test: `tests/gui/tst_editcommands.cpp`
  (`add_gui_test(tst_editcommands gui/tst_editcommands.cpp gui/testsettings.cpp)`)

**Interfaces:**
- Consumes: `Project` (Tasks 2–4).
- Produces:
  ```cpp
  // core/useraction.h — what the user tries, as the gate sees it. Selecting, viewing, language
  // and theme never ask.
  struct UserAction
  {
      enum class Kind : std::uint8_t { PlacePart, MovePart, DeletePart, FlipPart, EditPart, Undo, Redo };
      Kind kind = Kind::PlacePart;
      QString type{}; // PlacePart: the catalog part id
      QString id{};   // MovePart, DeletePart, FlipPart, EditPart
      Spot spot{};    // PlacePart, MovePart
  };

  // app/actiongate.h
  class ActionGate
  {
  public:
      virtual ~ActionGate() = default;
      [[nodiscard]] virtual QString refusal(const UserAction &action) = 0; // "" lets it through
  };

  // app/editcommands.h — callers check placement() first; each command asserts its model call.
  class AddPartCommand : public QUndoCommand    { AddPartCommand(Project &, PlacedPart, Spot);
                                                  [[nodiscard]] QString partId() const; };
  class RemovePartCommand : public QUndoCommand { RemovePartCommand(Project &, const QString &id); };
  class MovePartCommand : public QUndoCommand   { MovePartCommand(Project &, const QString &id, Spot to); };
  class UpdatePartCommand : public QUndoCommand { UpdatePartCommand(Project &, PlacedPart after); };

  // app/editor.h — every edit goes through here: gate, then model check, then the undo stack.
  class Editor : public QObject
  {
      Q_OBJECT
  public:
      Editor(Project &project, QUndoStack &undoStack, QObject *parent = nullptr);
      void setActionGate(ActionGate *gate); // nullptr lets everything through
      bool place(const QString &type, const Spot &spot);
      bool move(const QString &id, const Spot &to);
      bool remove(const QString &id);
      bool flip(const QString &id);                    // toggles flipped
      bool setSetPoint(const QString &id, double bar); // no command if unchanged
      bool undo();
      bool redo();
      void refuse(Placement reason);                   // emits hint(placementHint(reason))
      [[nodiscard]] static QString placementHint(Placement reason);
      [[nodiscard]] Project &project() const;
  signals:
      void hint(const QString &text); // why an edit was refused
  };
  ```

- [ ] **Step 1: Write the failing tests** (`tst_editcommands`, no window).
  Port Electricity's `tests/gui/tst_editcommands.cpp` shape:
  - `addUndoRedo`: add, undo, redo. The part comes back under the same id at
    the same spot.
  - `removeRestoresCascade`: removing the tee with an arrestor, then undo,
    gives the model `==` the one before. Compare `lineParts`, `sidePart` and
    the ids. The same holds for the last section with a cap.
  - `moveUndoRestoresTheCap`: moving the only cold section to the hot line,
    then undo, puts the section and the cap back.
  - `updateUndoRedo`: a flip and a set point each undo and redo.
  - `editorAsksTheGateFirst`, with a recording gate answering "No.":
    - `place` returns false and the model is unchanged;
    - `hint` is emitted once with "No.";
    - the gate saw `{PlacePart, "meter", {}, {Line::Cold, 0}}`;
    - the same holds for `move`, `remove`, `flip`, `setSetPoint` (`EditPart`),
      `undo` and `redo`, each with its kind.
  - `editorExplainsModelRefusals`: with no gate, a second controller gives
    false and a hint equal to `Editor::placementHint(Placement::SecondController)`,
    whose English text is in the Hints table.
  - `editorSkipsNoOps`: setting the set point to its current value pushes
    nothing (`undoStack.count()` unchanged), and so does flipping a ball
    valve.

- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement.**
  - `RemovePartCommand` records, before it removes:
    - the part and its spot;
    - the host's side part, if any;
    - the cap, if the part is its line's last section.
  - Undo adds the part back, then the dependants.
  - `MovePartCommand` records the from-spot and any cap the move removes.
  - `Editor` asks the gate first. On a refusal it emits the gate's text and
    stops. Then it checks `placement`, and emits `placementHint` when that
    isn't `Fits`. Then it pushes the command.
  - Translate every hint into ru and kk.
- [ ] **Step 4: Run to see them pass.** Full `ctest`, including
  `translations_complete`.
- [ ] **Step 5: Write ADRs 0017 and 0018** and index them.
  - **0017, Undo and redo.** Port the content of Electricity's ADRs 0011 and
    0026, written for HydroBench:
    - commands for edits only;
    - the scene follows `changed()`;
    - plain texts;
    - Redo on Ctrl+Shift+Z and Ctrl+Y everywhere;
    - Delete as a widget shortcut;
    - the commands capture what a cascade removes.
  - **0018, User actions and the gate:**
    - `UserAction` in core and `ActionGate` in the app;
    - the `Editor` as the single path for edits;
    - no gate means everything passes;
    - F13 brings the tutorial's gate.
- [ ] **Step 6: Commit** `F05: undo commands, user actions, the gate and the Editor; ADRs 0017, 0018`.

---

### Task 6: The board on the canvas

**Files:**
- Create: `src/app/editorscene.h/.cpp`, `src/app/canvasview.h/.cpp`,
  `src/app/sceneitems.h/.cpp`
- Modify: `src/app/mainwindow.h/.cpp`, `src/app/CMakeLists.txt`,
  `tests/CMakeLists.txt`, `translations/*.ts`
- Test: `tests/gui/tst_canvas.cpp`, `tests/gui/editorhelpers.h/.cpp`
  (`add_gui_test(tst_canvas gui/tst_canvas.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)`)

**Interfaces:**
- Consumes: `Project`, `Editor`, `Board::*`.
- Produces:
  ```cpp
  // sceneitems.h
  class PartItem : public QGraphicsItem   // the part's picture at its model rect; data(0) = id
  { public: static constexpr int IdKey = 0; void setFlipped(bool); [[nodiscard]] bool isFlipped() const;
            void setSelectedLook(bool); };
  class TextItem : public QGraphicsItem;  // ported; colour read from the palette at paint time
  class BoardItem : public QGraphicsItem; // board, risers, dashed guides on empty lines, floor
  // editorscene.h
  class EditorScene : public QGraphicsScene
  {
  public:
      EditorScene(Project &project, Editor &editor, QObject *parent = nullptr);
      [[nodiscard]] QRectF boardRect() const; // board, risers and floor band: what Fit shows
      [[nodiscard]] QString selectedPartId() const; // "" if none
      void select(const QString &id);               // "" clears
      void retranslate();                           // riser labels
  signals:
      void selectionChangedTo(const QString &id);
  };
  // canvasview.h — wheel zoom about the cursor (0.1 to 8), middle-button or Space+left pan,
  // fitToBoard() redone on resize until the user zooms or pans.
  class CanvasView : public QGraphicsView { public: explicit CanvasView(EditorScene *, QWidget * = nullptr);
                                            void fitToBoard(); };
  // mainwindow.h additions
  [[nodiscard]] Project &project();
  [[nodiscard]] QUndoStack &undoStack();
  void setActionGate(ActionGate *gate);
  // editorhelpers.h (tests)
  QPoint viewportPoint(QGraphicsView *view, QPointF scenePos);
  QGraphicsItem *sceneItem(QGraphicsScene *scene, const QString &id);
  void mouseDrag(QWidget *viewport, QPoint from, QPoint to,
                 Qt::MouseButton button = Qt::LeftButton, Qt::KeyboardModifiers modifiers = {});
  void wheel(QWidget *viewport, QPoint pos, int angleDeltaY);
  bool fullyVisible(QGraphicsView *view, const QRectF &sceneRect);
  ```

- [ ] **Step 1: Write the failing tests** (`tst_canvas`; parts added
  straight to `window.project()`)
  - `drawsTheEmptyBoard`:
    - `canvasView` is a `CanvasView` whose scene is an `EditorScene`;
    - `boardRect()` contains (0, 0, 1160, 1080) and the floor band;
    - the board is `fullyVisible` after show;
    - screenshot `f05-empty-board`.
  - `drawsPartsWhereTheModelHasThem`:
    - add the tutorial cold line, a gauge on the reducer, two manifold-3 with
      a cap, the controller and a sensor;
    - each `PartItem`'s `sceneBoundingRect()` equals `partRect(id)`;
    - each part has a `TextItem` with its designation;
    - screenshots `f05-board-dark`, and `f05-board-light` after choosing the
      light theme.
  - `drawsAFlippedPartMirrored`: a flipped meter's item `isFlipped()`. Render
    the flipped and the unflipped meter item each into a `QImage` with
    `QGraphicsScene::render` over its rect, and assert
    `flipped == unflipped.flipped(Qt::Vertical)`.
  - `followsTheModel`: removing a part in the model removes its item and its
    label. An undo restores both.
  - `zoomsAndFits`:
    - a wheel notch up over the viewport zooms in and keeps the scene point
      under the cursor within 1 px;
    - zoom stays within 0.1–8;
    - after zooming, Ctrl+0 (`fitAction`) makes the board `fullyVisible`
      again.
  - `pansWithMiddleButtonAndSpace`: a middle-button drag and a Space+left
    drag each move the scene point under the cursor by the drag distance, and
    neither moves or selects a part.
  - `languageSwitchKeepsDesignations`: switch to ru. The riser labels read
    "Холодная" and "Горячая". Every designation text is unchanged.
    Screenshot `f05-board-ru`.

- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement.**
  - Port `CanvasView` from Electricity: zoom, pan, fit-until-changed, and
    Electricity's Space and middle-button handling. Use the zoom limits above.
  - Port `TextItem` and the picture painting from `PictureItem` into
    `PartItem`. Paint a flipped part with `translate(0, h); scale(1, −1)`.
  - `BoardItem` paints, reading the palette at paint time:
    - the board fill (the `Base` colour on a mid tone, readable on both
      themes);
    - the risers, blue `#3d8bfd` and red `#e5534b`, 6 units wide;
    - a dashed guide down an empty line's axis, from `RiserBottom` to
      `BottomLimit`;
    - the floor line with a short hatch.
  - Designations are 14 units high: right-aligned 4 units left of a line
    part, and above a side part, a section, a cap, the controller and a
    sensor.
  - The scene re-syncs everything on `changed()`, as Electricity does
    (ADR 0024 there).
  - The window gains a View menu (`viewMenu`) with `fitAction`, and owns
    `Project` (on `embeddedCatalog()`), `QUndoStack`, `Editor` and the
    scene.
- [ ] **Step 4: Run, then look at every screenshot.** Full `ctest`. Open the
  PNGs: parts on the axes, labels readable, both themes.
- [ ] **Step 5: Commit** `F05: the cabinet board on the canvas`.

---

### Task 7: Drag and drop from the palette

**Files:**
- Create: `docs/adr/0019-palette-drag-and-drop.md`
- Modify: `src/app/palettewidget.h/.cpp`, `src/app/editorscene.h/.cpp`,
  `tests/gui/editorhelpers.h/.cpp`, `tests/CMakeLists.txt`,
  `docs/adr/README.md`, `translations/*.ts`
- Test: `tests/gui/tst_placing.cpp` (registered like `tst_canvas`, with
  `editorhelpers.cpp`, `testsettings.cpp` and `menuclicks.cpp`; the same for
  `tst_editing`, `tst_properties` and `tst_gate` below)

**Interfaces:**
- Consumes: `Editor::place`, `Editor::refuse`, `Project::placement`,
  `rectIfPlaced` and `sideHostsNear`.
- Produces:
  ```cpp
  // palettewidget.h
  static constexpr char PartMimeType[] = "application/x-hydrobench-part"; // NOLINT(modernize-avoid-c-arrays)
  [[nodiscard]] QStringList mimeTypes() const override;
  [[nodiscard]] QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override; // nullptr for fixtures
  // editorscene.h — where a part of that type centred at the point would go; nullopt with the
  // reason (NoSidePort, OffFloor or Outside) when there is no spot.
  [[nodiscard]] std::optional<Spot> spotAt(const QString &type, QPointF centre,
                                           QStringView movingId = {}, Placement *whyNot = nullptr) const;
  // editorhelpers.h
  QTreeWidgetItem *paletteItem(QTreeWidget *tree, const QString &id);
  void dragPartOver(QGraphicsView *view, PaletteWidget *palette, const QString &partId, QPoint viewportPos);
  void leaveDrag(QGraphicsView *view);
  void dropPart(QGraphicsView *view, PaletteWidget *palette, const QString &partId, QPoint viewportPos);
  ```
  `spotAt` rules, by mount:
  - **line:** the point must be on the board. Line = `lineAt(x)`. Index = the
    number of that line's parts, not counting `movingId`, whose rect centre y
    is above the point.
  - **manifold:** the same, but counting sections whose centre x is left of
    the point.
  - **manifold-end:** a point on the board picks the line, and the spot is
    `{line}`.
  - **side:** the first of `sideHostsNear(point, movingId)`, else `NoSidePort`
    when the point is on the board, else `Outside`.
  - **board:** any point on the board.
  - **floor:** a point inside the floor band gives x = point.x − width/2,
    clamped to [`FloorLeft`, `FloorRight` − width]; anywhere else gives
    `OffFloor`.

- [ ] **Step 1: Write the failing tests** (`tst_placing`)
  - `paletteProvidesPartDragData`:
    - `mimeData` for `meter` has `PartMimeType` with the data "meter";
    - for `kitchen-mixer` it is nullptr;
    - a press and a move past `startDragDistance` on the meter's row starts a
      drag; on the mixer's row it doesn't. Port the check from Electricity's
      `tst_placing::paletteProvidesPresetDragData`.
  - **`buildsTheColdLine` (the roadmap's scenario):**
    - drop ball-valve, y-strainer, meter and check-valve, each at
      (130, line bottom + 60);
    - assert the cold types in order and the designations BV1, F1, WM1, CV1;
    - drop a reducer at (130, midpoint between the meter's bottom and the
      check valve's top). Assert the order is ball-valve, y-strainer, meter,
      reducer, check-valve, and PRV1;
    - screenshots `f05-scenario-1-four-parts` and `f05-scenario-2-reducer`.
      Task 8 continues the scenario (flip, undo, redo, delete).
  - `previewShowsWhereThePartLands`:
    - dragging the meter over the gap between two parts shows one lifted,
      translucent `PartItem` at `rectIfPlaced`, not tinted;
    - over a full line the preview is tinted red;
    - screenshot `f05-preview`.
  - `previewGoesAwayOnLeaveAndRefusal`: after `leaveDrag`, and after a refused
    drop, no preview item remains (count the `PartItem`s with an empty id).
  - `refusesWithHints`: each case drops, asserts the model is unchanged, and
    asserts the status bar shows the hint from the table:
    - a meter onto a full cold line;
    - a gauge onto the board away from any tee;
    - a gauge onto a taken reducer port;
    - a cap on a line with no manifold;
    - a third manifold-3 on the cold half after two (`ManifoldTooWide`);
    - a second controller;
    - a sensor dropped on the board;
    - a meter dropped on the floor band (`Outside`).
  - `placesTheOtherKinds`:
    - a gauge-10 dropped at the reducer's side port + (69, 0) lands on it;
    - manifold-3 twice on the cold half joins end to end;
    - the cap closes the end;
    - the leak controller dropped anywhere on the board goes to (920, 70);
    - a sensor dropped at (200, 1400) gets x 165;
    - screenshot `f05-all-kinds`.
  - `dropBelowTheManifoldGoesAboveIt`: with a manifold on the cold line,
    dropping a meter below the manifold puts it last among the line parts.

- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement.**
  - The palette starts the `QDrag` itself, from press and move (ported from
    Electricity), for part rows only. The drag pixmap is the row icon.
  - The scene accepts drag enter and move for a known part type and keeps
    one preview `PartItem` (empty id, opacity 0.6, red tint when the
    placement isn't `Fits`). It removes the preview on leave and on drop.
  - On drop, the scene calls `spotAt`. A spot goes to `editor.place`. No spot
    goes to `editor.refuse(whyNot)`.
  - The hints reach the status bar through `Editor::hint` →
    `statusBar()->showMessage(text, 6000)`.
- [ ] **Step 4: Run, then look at the screenshots.** Full `ctest`.
- [ ] **Step 5: Write ADR 0019, "Palette drag and drop".** Cover:
  - the MIME type;
  - the palette starting the drag;
  - previews, and drops always accepted so the hint can explain a refusal;
  - fixtures not dragging until F07;
  - headless tests that send the drag events, because the offscreen
    `QOffscreenDrag` ends at once;
  - one real drag in the Xvfb smoke run.

  Rejected alternatives: selectable rows with `QAbstractItemView`'s drag, a
  home-made drag, and accepting only fitting moves.
- [ ] **Step 6: Commit** `F05: drag parts from the palette onto the board; ADR 0019`.

---

### Task 8: Selecting, moving, deleting, flipping, undo and redo in the UI

**Files:**
- Modify: `src/app/editorscene.h/.cpp`, `src/app/mainwindow.h/.cpp`,
  `src/app/sceneitems.*`, `tests/CMakeLists.txt`, `translations/*.ts`
- Test: `tests/gui/tst_editing.cpp`, and `tests/gui/tst_placing.cpp`
  (finishing the scenario)

**Interfaces:**
- Consumes: `Editor::move/remove/flip/undo/redo`, `EditorScene::spotAt`.
- Produces:
  - an Edit menu (`editMenu`): `undoAction`, `redoAction`, a separator,
    `flipAction`, `deleteAction`;
  - `EditorScene::setPartContextActions(const QList<QAction *> &actions)`:
    right-click selects the part and shows these;
  - `flipAction` is enabled only while an arrowed part is selected, and
    `deleteAction` while any part is.

- [ ] **Step 1: Write the failing tests**
  - Scenario continued in `tst_placing::buildsTheColdLine`, after the
    reducer:
    - click the meter: `selectedPartId()` is the meter;
    - Edit → Flip through `clickMenuBarItem` and `clickMenuItem`: the meter
      is flipped. Screenshot `f05-scenario-3-flipped`;
    - Ctrl+Z: not flipped. Ctrl+Shift+Z: flipped again. Ctrl+Y after another
      Ctrl+Z: flipped;
    - click the reducer, press Delete on the canvas. The reducer is gone, and
      the check valve's top is the meter's bottom + 30. Screenshot
      `f05-scenario-4-deleted`.
  - `tst_editing`:
    - `clickSelectsAndEmptyBoardClears`;
    - `movesPartByDrag`: drag the strainer below the meter. The order
      changes, and one undo puts it back;
    - `movesSidePartToAnotherPort`: drag the gauge from the reducer to the
      tee's free side port. `sidePart(tee)` is the gauge and
      `sidePart(reducer)` is null;
    - `controllerDoesNotMove`: dragging it leaves its rect unchanged;
    - `deleteTakesTheSidePartAlong`: delete the reducer that holds a gauge.
      Both go, and Edit → Undo brings both back;
    - `contextMenuFlipsAndDeletes`: right-click the meter and trigger Flip
      from the menu. On a ball valve, Flip is disabled;
    - `deleteShortcutOnlyOnCanvas`: with focus in the palette, Delete does
      nothing;
    - `undoTextsArePlain`: `undoAction->text() == "Undo"` before and after an
      edit, and "Отменить" in ru;
    - `undoOfPlacementClearsSelection`: place, select, undo.
      `selectedPartId()` is "" and `deleteAction` is disabled;
    - `undoDuringAMoveCancelsIt`: start a mouse drag of a part (press and
      move past the distance), then send Ctrl+Z, then Delete, then Esc, then
      release. There is no crash, at most one model change (the undo), and
      no lifted item remains;
    - `escapeCancelsAMove`: the part is back at its rect and the model is
      unchanged.
  - Screenshot `f05-context-menu`.

- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement.**
  - Port Electricity's press, move and release handling: start distance, grab
    offset, a lifted item that follows the cursor, the preview tint, Esc
    cancelling, and dropping a move whose release never came.
  - Release calls `editor.move` when `spotAt` gives a spot different from the
    current one. Otherwise the item snaps back.
  - An undo, redo or delete during a move cancels the move first.
  - The selection survives a re-sync by id and clears when its id goes away.
- [ ] **Step 4: Run, then look at the screenshots.** Full `ctest`.
- [ ] **Step 5: Commit** `F05: select, move, delete, flip, undo and redo`.

---

### Task 9: The properties panel

**Files:**
- Create: `src/app/propertiespanel.h/.cpp`
- Modify: `src/app/mainwindow.cpp`, `src/app/CMakeLists.txt`,
  `tests/CMakeLists.txt`, `translations/*.ts`
- Test: `tests/gui/tst_properties.cpp`

**Interfaces:**
- Consumes: `EditorScene::selectionChangedTo`, `Editor::setSetPoint`,
  `Project::designation`, and `PartType` (`ratedPressure`, `scale`,
  `directional`, `setPoint`).
- Produces:
  ```cpp
  class PropertiesPanel : public QWidget // objectName propertiesPanel, in dock propertiesDock (right)
  {
  public:
      PropertiesPanel(Project &project, Editor &editor, QWidget *parent = nullptr);
      void showPart(const QString &id); // "" shows the placeholder
  };
  ```
  Texts:
  - the picture, 64 units high (`propertiesPicture`);
  - name: the translated catalog name;
  - designation;
  - "Rated pressure: %1 bar";
  - "Scale: 0–%1 bar";
  - "With the flow" or "Against the flow";
  - "Set point", with a spin box of suffix " bar", 1.5–6.0, step 0.1, one
    decimal;
  - placeholder: "Select a part to see its properties."

  Rows that don't apply are hidden.

- [ ] **Step 1: Write the failing tests**
  - `showsThePartsBasics`:
    - select the meter: name "Water meter", designation "WM1", rating
      "Rated pressure: 16 bar", direction "With the flow", no set point;
    - select gauge-10: no rating row, and "Scale: 0–10 bar";
    - select the reducer: the set point spin box shows 3.0, with range
      1.5–6.0 and step 0.1.
  - `editsTheSetPointWithUndo`:
    - select-all in `setPointSpin`, `keyClicks("4.5")`, Enter: the model has
      4.5;
    - Edit → Undo gives 3.0 and the spin box follows.
  - `setPointStaysInRangeAndSkipsNoOps`:
    - typing "9" then Enter leaves the model ≤ 6.0 (the spin box clamps), and
      never 9;
    - pressing Enter on an unchanged value leaves `undoStack().count()`
      unchanged.
  - `directionFollowsFlip`: flipping the meter shows "Against the flow".
  - `panelClearsWhenItsPartGoes`: delete the selected part, and separately
    undo its placement. Both show the placeholder.
  - `panelFollowsLanguage`: with the meter selected, switch to kk. The labels
    change to their kk translations (equal to
    `QCoreApplication::translate`, and not the English).
  - Screenshots: `f05-properties-reducer-dark`,
    `f05-properties-meter-light`, `f05-properties-ru`,
    `f05-properties-kk`.

- [ ] **Step 2: Run to see them fail.**
- [ ] **Step 3: Implement.** The panel re-shows on `changed()` and on
  `LanguageChange`. `editingFinished` calls `editor.setSetPoint`. When that
  is refused (gate or range), the spin box goes back to the model's value.
- [ ] **Step 4: Run, then look at the screenshots.** Full `ctest`.
- [ ] **Step 5: Commit** `F05: properties panel with the set point`.

---

### Task 10: The gate through the UI

**Files:**
- Modify: `tests/CMakeLists.txt`, and the app files only if a path misses
  the gate
- Test: `tests/gui/tst_gate.cpp`

**Interfaces:**
- Consumes: `MainWindow::setActionGate`, plus the UI paths from Tasks 7–9.

- [ ] **Step 1: Write the tests**, with a `RecordingGate` that answers
  "Not now." (Electricity's shape).
  - `everyEditAsks`: through the real UI, with the gate refusing, try each of
    these:
    - a drop;
    - a mouse move;
    - the Delete key;
    - Edit → Flip;
    - a set point edit;
    - Ctrl+Z (after pushing a command with the gate off);
    - Ctrl+Shift+Z.

    For each, assert the gate saw the expected `Kind` (and `type`, `id` and
    `spot` for a place and a move). The model is unchanged and the status bar
    shows "Not now.".
  - `viewingNeverAsks`: selecting, zooming, Fit, and a language and theme
    switch add nothing to `asked`.
  - `refusedDropLeavesNoPreview`.
  - `lettingThroughWorks`: with the answer "", a drop places the part.
- [ ] **Step 2: Run.** These are expected to pass if Tasks 5–9 routed
  everything through the `Editor`. Any failure is a real bypass: fix the
  app code, not the test. To confirm a test can go red, briefly break
  one path (for example, make the scene call `project.addPart` directly),
  watch `everyEditAsks` fail, then restore.
- [ ] **Step 3: Commit** `F05: every edit asks the gate`.

---

### Task 11: Acceptance

**Files:**
- Modify: `docs/roadmap.md`:
  - F05 to ☑, with a line linking this design and plan, as F04's entry
    does;
  - `ringoverlay.*` moves from F05's Ports to F13's (the design's call).
- Modify the design's Builder's calls if a value changed in Task 1.

- [ ] **Step 1: Run the full suite.** `ctest --test-dir build
  --output-on-failure`: all pass.
- [ ] **Step 2: Run the quality gates.** `scripts/quality_gates.sh`: "All
  quality gates passed".
- [ ] **Step 3: Look at every `build/screenshots/f05-*.png`.** Check:
  - parts on the axes;
  - 30 mm gaps;
  - the manifold to the right, below the line;
  - side parts to the right of their port;
  - labels readable on dark and light;
  - ru and kk texts fitting.
- [ ] **Step 4: Smoke-test the release binary with a real drag**:
  ```bash
  cmake --preset release && cmake --build build-release
  xvfb-run -a -s "-screen 0 1600x900x24" sh -c '
    ./build-release/hydrobench & sleep 3
    # ball valve row in the palette → onto the cold line (coordinates found with xdotool getmouselocation / a first screenshot)
    xdotool mousemove <paletteX> <paletteY> mousedown 1 mousemove <midX> <midY> sleep 0.3 mousemove <lineX> <lineY> sleep 0.3 mouseup 1
    sleep 1; import -window root build/screenshots/app-f05-drag.png; kill $!'
  ```
  Expected: the screenshot shows the ball valve on the cold line, under the
  riser. If the first launch shows the language dialog, pick a language in
  the same session first, or point `XDG_CONFIG_HOME` at a folder with a saved
  language.
- [ ] **Step 5: Check the release binary's dependencies.** `ldd
  build-release/hydrobench` shows no Qt libraries.
- [ ] **Step 6: Commit** `F05: mark F05 done`.
