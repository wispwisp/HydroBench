# F05a Editor Questions Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** while a part is dragged, the parts below it make room; the default
view frames the cabinet with readable labels; the hot manifold never overlaps
the leak controller; and two Russian words change.

**Architecture:** layout stays in `hydrocore`'s `Project`, which already works
out every position from the order of its lists. Two new functions give every
part's rect "as it would be" after an add or a move, computed on a scratch copy
of the project with the real layout code. The scene draws the parts at those
rects while a drag is over a spot where the part fits, and back at the model's
rects otherwise. The hot manifold's clearance is one rule in the layout code.
The floor and the frame are `Board` constants and `EditorScene::boardRect()`.
Order:
1. The hot manifold keeps clear of the controller.
2. The floor under the board, the frame and bigger labels.
3. The model's "as it would be" layout.
4. The board makes room while dragging.
5. The two Russian words.
6. Acceptance: scenario test, ADR 0020, smoke, roadmap.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg, Test,
LinguistTools), Graphics View, Qt Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-09-f05a-editor-questions-design.md` (approved);
- `docs/superpowers/specs/2026-12-08-f05-cabinet-editor-design.md` (what F05a
  builds on);
- `docs/roadmap.md`, section F05a;
- ADRs 0005, 0006, 0008, 0015, 0017, 0018 and 0019.

## Global Constraints

- **Layers:** `project.*` and `board.h` live in `hydrocore` (Qt Core only, no
  GUI). The scene, items, canvas and panel live in `hydrobench_lib`.
- **Red/green TDD (CLAUDE.md):** each test is written first, run, and seen to
  fail *on its assertion*; a compile error is not red. A new function first
  gets a stub that compiles and returns an empty value. Never delete, skip or
  weaken a test, or change its expected values, to make it pass. The only
  expected values that change are the two the owner approved, named in Task 2.
  If any other existing test fails, the code is wrong: stop and report.
- **MSVC rules (`docs/windows-ci.md`):** the container has only GCC and Clang,
  so these breaks show only after a push:
  - no raw `u"…"` literal where a `QStringView` is expected, and never an empty
    raw `u""`; use `u"…"_s` or `QStringLiteral("…")`. Before the last commit,
    `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing;
  - no `qFatal()` at the end of a non-void helper, and no Windows-only `QSKIP`
    at the start of a test (C4715, C4702).
- **Board geometry after F05a** (`src/core/board.h`, `inline constexpr
  double`); only these three values change:

  | Name | F05 | F05a | Meaning |
  |---|---|---|---|
  | `FloorY` | 1400 | 1160 | a sensor's bottom edge lies on it; 80 mm under the board |
  | `FloorBandTop` | 1300 | 1080 | the board's bottom edge (`Height`) |
  | `FloorBandBottom` | 1440 | 1200 | 40 mm under the floor, as before |

  `FloorLeft` −300 and `FloorRight` 1460 stay: the floor still overhangs the
  board by 300 mm on each side.
- **The hot manifold's clearance:** the hot manifold's `in` port never sits
  above `m_hotManifoldPortTop` = `Board::ControllerY` + the tallest
  `Mount::Board` picture's height + `Board::JointGap` + the largest `in` port
  y among `Mount::Manifold` and `Mount::ManifoldEnd` pictures. With the
  embedded catalog: 70 + 76 + 30 + 62 (the air vent) = **238**. It holds
  whether or not a controller is placed, and doesn't depend on which sections
  or end are on the manifold (builder's call: adding an air vent never moves
  the sections). The cold line is unchanged.
- **Labels:** `PartItem::DesignationPixelSize` 14 → **20**; the riser labels'
  `kRiserLabelPixelSize` 16 → **23** (the same ratio).
- **The frame:** `EditorScene::boardRect()` is what Fit shows and becomes
  `QRectF(0, 0, Board::Width, Board::FloorBandBottom)`: the board with its
  risers and the floor under it, without the side overhang. `CanvasView`'s
  40-unit fit margin stays.
- **Texts:** ru "Flip" → `Перевернуть`, ru "Set point" → `Заданное давление`
  (in `translations/hydrobench_ru.ts`). Kazakh stays as it is.
  `translations_complete` stays green.
- **Object names** tests use, new in F05a: `propertiesSetPointLabel` (the
  set point's `QLabel`).
- **Screenshots** go to `build/screenshots/f05a-<step>.png` through the existing
  `saveScreenshot(window, u"f05a"_s, u"<step>"_s)`.
- **Code style:** the existing files' style: SPDX header, `[[nodiscard]]` on
  getters, a one-line comment on each declaration whose meaning isn't plain,
  comments only where the logic isn't obvious, clang-format.
- **Commits:** each task ends with a commit `F05a: <what>`. The body ends with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Author:
  `git -c user.name=wisp -c user.email=forworkandtravel@yandex.ru commit`, as
  the history uses; no git config is set.
- **Build and test:** `cmake --build build` and `ctest --test-dir build
  --output-on-failure` (the `dev` preset's `build/`). One test binary:
  `ctest --test-dir build -R tst_project --output-on-failure`, or run
  `build/tests/tst_project <testFunction>` for one function.

## Review Focus

Five cases the spec implies but no scenario names, most likely first. Each has
its test in Task 4:

1. **The gate refuses a drop after the parts made room.** Every part goes back
   to where the model has it; nothing stays shifted. `tst_gate`,
   `refusedDropPutsShiftedPartsBack`.
2. **The cursor leaves a gap for a place where the part has no spot or no
   rect** (off the board, or a cap over a line without a manifold). Every part
   goes back and the preview hides. `tst_placing`,
   `partsGoBackWhereThePartHasNoPlace`.
3. **A host moved with its side part.** The side part rides at its "as it
   would be" rect, lifted with its host. `tst_editing`,
   `hostCarriesItsSidePartWhileMakingRoom`.
4. **Ctrl+Z during a move that shifted neighbours.** The move cancels, and
   every part is where the undone model has it. `tst_editing`,
   `undoDuringAShiftingMovePutsEverythingBack`.
5. **A part dragged back over its own slot.** Nothing else moves, and the
   release makes no edit. `tst_editing`, `dragOverItsOwnSlotMovesNothing`.

---

### Task 1: The hot manifold keeps clear of the controller

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`
- Test: `tests/core/tst_project.cpp`

**Interfaces:**
- Produces: the rule in Global Constraints; `partRect`, `rectIfPlaced`,
  `portPosition` and `placement` all follow it. No public signature changes.

- [ ] **Step 1: Write the failing tests** in `tst_project.cpp` (add both slots
  to the class):

```cpp
void TstProject::hotManifoldClearsTheController()
{
    Project project(embeddedCatalog());
    const QRectF controller = project.rectIfPlaced(u"leak-controller"_s, {});
    QCOMPARE(controller, QRectF(920, 70, 100, 76));
    const QString m4 = addManifold(project, u"manifold-4"_s, Line::Hot, 0);
    const QString m2 = addManifold(project, u"manifold-2"_s, Line::Hot, 1);
    QVERIFY(!m4.isEmpty() && !m2.isEmpty());
    const QPointF port = project.portPosition(m4, u"in"_s);
    QCOMPARE(port.y(), 238.0);
    const QString vent = addAt(project, u"air-vent"_s, { .line = Line::Hot });
    QVERIFY(!vent.isEmpty());
    // The tallest end picture sits one gap below the controller's place; the sections stay.
    QCOMPARE(project.partRect(vent).top(), controller.bottom() + Board::JointGap);
    QCOMPARE(project.portPosition(m4, u"in"_s), port);
    for (const QString &id : { m4, m2, vent })
        QVERIFY(!project.partRect(id).intersects(controller));
    // A short line and a placed controller change nothing.
    QVERIFY(!add(project, u"ball-valve"_s, Line::Hot, 0).isEmpty());
    QVERIFY(!addAt(project, u"leak-controller"_s, {}).isEmpty());
    QCOMPARE(project.portPosition(m4, u"in"_s), port);
    // The cold manifold still hangs one gap below its empty line.
    const QString cold = addManifold(project, u"manifold-4"_s, Line::Cold, 0);
    QCOMPARE(project.portPosition(cold, u"in"_s).y(), Board::RiserBottom + Board::JointGap);
}

void TstProject::longHotLineKeepsItsManifoldOneGapBelow()
{
    Project project(embeddedCatalog());
    tutorialLine(project, Line::Hot);
    const QString manifold = addManifold(project, u"manifold-3"_s, Line::Hot, 0);
    QVERIFY(!manifold.isEmpty());
    const QString last = project.lineParts(Line::Hot).last().id;
    QCOMPARE(project.portPosition(manifold, u"in"_s).y(),
             project.partRect(last).bottom() + Board::JointGap);
}
```

- [ ] **Step 2: Run them and see `hotManifoldClearsTheController` fail** on
  `QCOMPARE(port.y(), 238.0)` (actual 70). `longHotLine…` passes already: it
  pins what must not change.
- [ ] **Step 3: Implement.** In `project.h`, private:
  `[[nodiscard]] double manifoldPortY(Line line, const Parts &parts) const;`
  (the y of the line's manifold `in` port for the line's parts as given: one
  gap below them, and on the hot line never above `m_hotManifoldPortTop`), and
  `double m_hotManifoldPortTop = 0;` with a comment. Compute it in the
  constructor from the catalog as in Global Constraints. Use `manifoldPortY` in
  `rectIfPlaced` (the manifold and end case, in place of
  `lineBottom(lineParts(spot.line)) + Board::JointGap`) and in `lowestPoint`'s
  `hangingTop` (in place of `bottom + Board::JointGap`).
- [ ] **Step 4: Run `tst_project`:** every test passes.
- [ ] **Step 5: Run the full suite:** every test passes. If a GUI test fails,
  stop and report it; don't change it.
- [ ] **Step 6: Commit** `F05a: the hot manifold keeps clear of the leak controller`.

### Task 2: The floor under the board, the frame and bigger labels

**Files:**
- Modify: `src/core/board.h`, `src/app/editorscene.h`, `src/app/editorscene.cpp`
  (`boardRect`), `src/app/sceneitems.h` (`DesignationPixelSize`),
  `src/app/sceneitems.cpp` (`kRiserLabelPixelSize`)
- Test: `tests/gui/tst_canvas.cpp`, `tests/core/tst_project.cpp`,
  `tests/gui/tst_placing.cpp` (a comment only)

**Interfaces:**
- Produces: the new `Board` floor values; `EditorScene::boardRect()` returns
  the frame in Global Constraints.

- [ ] **Step 1: Change the two tests the owner approved** (design,
  Constraints):
  - `tst_canvas::drawsTheEmptyBoard`: replace the assertion that `board`
    contains the floor band from `Board::FloorLeft` to `Board::FloorRight` with
    ```cpp
    // The board and the floor under it, without the floor's side overhang (F05a).
    QCOMPARE(board, QRectF(0, 0, Board::Width, Board::FloorBandBottom));
    ```
    Every other line of the test stays.
  - `tst_project::sensorsLieOnTheFloor`: `QRectF(0, 1400 - 36, 70, 36)`
    becomes `QRectF(0, 1160 - 36, 70, 36)`. Nothing else in it changes.
- [ ] **Step 2: Write the failing readability test** in `tst_canvas.cpp`:

```cpp
// At the default window the cabinet fills the view and its labels can be read (F05a).
void TestCanvas::defaultViewIsReadable()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCOMPARE(window.size(), QSize(1280, 800));
    CanvasView *canvas = canvasOf(window);
    EditorScene *scene = sceneOf(window);
    QVERIFY(canvas && scene);
    // On each line: ball valve, strainer, meter, check valve, reducer with a 0–6 gauge, tee with
    // an arrestor; a 4-outlet section and a cap on each; the controller; a sensor at x 100.
    const QString valve = buildUnit(window.project()); // the cold ball valve's id
    QVERIFY(canvas->transform().m11() >= 0.55);
    QVERIFY(fullyVisible(canvas, QRectF(0, 0, Board::Width, Board::Height)));
    QVERIFY(fullyVisible(canvas, QRectF(0, Board::FloorY - 1, Board::Width, 2)));
    const QGraphicsItem *label = sceneItem(scene, valve)->childItems().value(0);
    QVERIFY(label);
    QVERIFY(canvas->mapFromScene(label->sceneBoundingRect()).boundingRect().height() >= 11);
    QVERIFY(saveScreenshot(window, u"f05a"_s, u"default-view-dark"_s));
    // Then: Theme::apply(Theme::Mode::Light) → "default-view-light"; Theme::apply(Dark) and
    // installLanguage(Language::Russian) with a processEvents() → "default-view-ru".
}
```

  `buildUnit(Project &)` is a helper in the test's anonymous namespace. It
  builds the unit with `Project::addPart` and `partFromType`, using the
  catalog ids `ball-valve`, `y-strainer`, `meter`, `check-valve`,
  `reducer`, `gauge-6`, `tee`, `arrestor`, `manifold-4`, `manifold-cap`,
  `leak-controller` and `floor-sensor`. `valve` is the cold ball valve. The
  part item's only child is its designation's `TextItem`.
- [ ] **Step 3: Run `tst_canvas` and `tst_project`:** `drawsTheEmptyBoard`
  fails on the new `QCOMPARE` (actual left −300), `defaultViewIsReadable` on
  `m11() >= 0.55` (about 0.40), and `sensorsLieOnTheFloor` on the rect (actual
  top 1364).
- [ ] **Step 4: Implement** the three `Board` values, `boardRect()` and the
  two label sizes from Global Constraints. Update `boardRect()`'s comment in
  `editorscene.h` ("the board with its risers and the floor under it, without
  the floor's side overhang: what Fit shows") and the floor comments in
  `board.h`. In `tst_placing.cpp`, the comment "(200, 1400)" becomes
  "(200, Board::FloorY)".
- [ ] **Step 5: Run the full suite:** every test passes. The `refusesWithHints`
  row "meter on the floor" drops at y 1370, now below the floor. It still
  checks a drop outside the board, so it stays as it is.
- [ ] **Step 6: Look at** `f05a-default-view-{dark,light,ru}.png`:
  - the board fills the canvas, with the floor line just under it;
  - designations and riser labels can be read;
  - no label overlaps a part or runs off the board;
  - the hot manifold sits clear below the controller.
- [ ] **Step 7: Commit** `F05a: the default view frames the cabinet, with bigger labels`.

### Task 3: The model's "as it would be" layout

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`
- Test: `tests/core/tst_project.cpp`

**Interfaces:**
- Produces (public, `Project`, `#include <QHash>`):
  ```cpp
  // Every part's picture rect as it would be after adding a part of that type at the spot, the
  // new part under the key ""; empty if it doesn't fit there. Changes nothing.
  [[nodiscard]] QHash<QString, QRectF> layoutIfAdded(const QString &type, const Spot &spot) const;
  // Every part's picture rect as it would be after moving the part there; empty if the move is
  // refused. Changes nothing.
  [[nodiscard]] QHash<QString, QRectF> layoutIfMoved(QStringView id, const Spot &to) const;
  ```
- Private: `void copyStateFrom(const Project &other);` (every list, the ends,
  the side parts, the controller, the sensors and their x, the id counter) and
  `[[nodiscard]] QHash<QString, QRectF> layout() const;` (`partRect` of every
  id in `partIds()`).

- [ ] **Step 1: Write the failing tests** in `tst_project.cpp`. Test helpers in
  the anonymous namespace:
  - `QHash<QString, QRectF> rects(const Project &)`: every part's `partRect`
    by id;
  - `struct Unit { QString reducer, gauge, tee, coldM4, hotValve; }` and
    `Unit buildUnit(Project &)`, which builds:
    - the cold line: `tutorialLine` with a `gauge-6` on the reducer, then
      `manifold-4` and `manifold-3` sections and a `manifold-cap`;
    - the hot line: one `ball-valve`, a `manifold-4` and a `manifold-cap`.

```cpp
void TstProject::layoutIfAddedMatchesTheAdd()
{
    for (int c = 0; c < 6; ++c) {
        Project project(embeddedCatalog());
        const Unit unit = buildUnit(project);
        const std::pair<QString, Spot> cases[] = {
            { u"check-valve"_s, { .line = Line::Cold, .index = 0 } },
            { u"check-valve"_s, { .line = Line::Cold, .index = 4 } },
            { u"check-valve"_s, { .line = Line::Cold, .index = 7 } },
            { u"ball-valve"_s, { .line = Line::Hot, .index = 0 } },
            { u"manifold-2"_s, { .line = Line::Hot, .index = 0 } },
            { u"gauge-10"_s, { .host = unit.tee } },
        };
        const auto &[type, spot] = cases[c];
        const QHash<QString, QRectF> shown = project.layoutIfAdded(type, spot);
        const QString id = addAt(project, type, spot);
        QVERIFY(!id.isEmpty());
        QHash<QString, QRectF> after = rects(project);
        after.insert(QString(), after.take(id));
        QCOMPARE(shown, after);
    }
}
```

  `layoutIfMovedMatchesTheMove`, in the same pattern: build a fresh unit per
  case, take `shown = layoutIfMoved(id, to)`, do `movePart(id, to)`, and
  compare with `rects(project)`. The cases:
  - the reducer to cold index 1, then to hot index 0 (its gauge rides along);
  - the hot ball valve to cold index 0 (the hot line empties and its manifold
    stays at the controller clearance);
  - `coldM4` to cold slot 1;
  - the gauge to the tee.

```cpp
void TstProject::layoutIfChangesNothing()
{
    Project project(embeddedCatalog());
    const Unit unit = buildUnit(project);
    const QHash<QString, QRectF> before = rects(project);
    const qsizetype count = project.partIds().size();
    QSignalSpy changes(&project, &Project::changed);
    QVERIFY(!project.layoutIfAdded(u"check-valve"_s, { .line = Line::Cold, .index = 2 }).isEmpty());
    QVERIFY(!project.layoutIfMoved(unit.reducer, { .line = Line::Hot, .index = 0 }).isEmpty());
    QCOMPARE(changes.size(), 0);
    QCOMPARE(rects(project), before);
    // The id counter didn't move either.
    QCOMPARE(addAt(project, u"meter"_s, { .line = Line::Hot, .index = 1 }),
             u"p%1"_s.arg(count + 1));
}

void TstProject::layoutIfRefusedIsEmpty()
{
    Project project(embeddedCatalog());
    const Unit unit = buildUnit(project);
    // Meters at the cold line's bottom until one more is refused.
    int index = int(project.lineParts(Line::Cold).size());
    while (!add(project, u"meter"_s, Line::Cold, index).isEmpty())
        ++index;
    QVERIFY(project.layoutIfAdded(u"meter"_s, { .line = Line::Cold, .index = index }).isEmpty());
    QVERIFY(project.layoutIfMoved(unit.hotValve, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(project.layoutIfMoved(u"p999"_s, { .line = Line::Cold, .index = 0 }).isEmpty());
    QVERIFY(project.layoutIfAdded(u"no-such-part"_s, { .line = Line::Cold }).isEmpty());
}
```

  Check the `buildUnit` ids are `p1`…`pN` in build order, which
  `layoutIfChangesNothing` relies on.
- [ ] **Step 2: Add the two public functions with stub bodies** that return
  `{}`, so the tests compile.
- [ ] **Step 3: Run `tst_project`:** the first three new tests fail on their
  assertions (`QCOMPARE(shown, after)`, and `!…isEmpty()`).
  `layoutIfRefusedIsEmpty` passes on the stub; it pins the refusals.
- [ ] **Step 4: Implement.** Each function builds a scratch
  `Project scratch(m_catalog)`, calls `scratch.copyStateFrom(*this)`, applies
  `addPart(partFromType(type), spot)` or `movePart(id, to)`, returns `{}` if
  that refuses, else `scratch.layout()`. An unknown type returns `{}` before
  `partFromType` is reached. For an add, move the new id's rect to the key
  `QString()`. The scratch copy has no listeners, so its
  `changed()` reaches nobody.
- [ ] **Step 5: Run `tst_project`:** every test passes.
- [ ] **Step 6: Commit** `F05a: the model gives the layout as it would be after an add or a move`.

### Task 4: The board makes room while dragging

**Files:**
- Modify: `src/app/editorscene.h`, `src/app/editorscene.cpp`
- Test: `tests/gui/tst_placing.cpp`, `tests/gui/tst_editing.cpp`,
  `tests/gui/tst_gate.cpp`

**Interfaces:**
- Consumes: `Project::layoutIfAdded`, `Project::layoutIfMoved` (Task 3).
- Produces (private, `EditorScene`):
  `void placeItems(const QHash<QString, QRectF> &layout = {});` puts every
  placed part's item at its rect in `layout`, or where the model has it when
  `layout` is empty.
- Behaviour:
  - a palette drag over a spot where the part fits shows `layoutIfAdded`;
  - a move whose spot fits shows `layoutIfMoved`;
  - with no spot, no rect, or a refusal, every item sits at the model's rect,
    and the preview or lifted part behaves as in F05;
  - `removePreview()` also calls `placeItems()`, so leave, drop and enter put
    everything back;
  - `cancelMove()` already does the same for moves;
  - `spotAt` keeps reading the model's rects, never the shifted items, so the
    shifted view never feeds back into where the part goes.

- [ ] **Step 1: Write the failing tests.** Each compares item rects with
  `sceneItem(scene, id)->sceneBoundingRect()`. For "everything back where the
  model has it", `tst_editing` has `nothingLifted()`. Add a `nothingShifted()`
  to `tst_placing` and `tst_gate`: every placed part's item sits at
  `project.partRect(id)`.

  In `tst_placing`:
  - `partsMakeRoomWhileDragging`:
    - build on the cold line, through the project: `ball-valve`, `meter`,
      `reducer` with a `gauge-6`, `tee`, and a `manifold-4`;
    - `dragPartOver` a `check-valve` at `(ColdAxis, (meter.bottom +
      reducer.top) / 2)`;
    - `expected = project.layoutIfAdded(u"check-valve"_s, { .line =
      Line::Cold, .index = 2 })`;
    - assert:
      - every placed part's item rect equals `expected[id]`;
      - the reducer's item top is greater than `project.partRect(reducer).top()`;
      - the one preview's rect equals `expected[QString()]`;
      - `project.partIds()` is unchanged, a `QSignalSpy` on `changed` has
        0, and `undoStack().count()` is 0;
    - screenshot `making-room`;
    - `leaveDrag` → `nothingShifted()` and no previews.
  - `partsGoBackWhereThePartHasNoPlace` (Review Focus 2), on the same unit:
    - drag the check valve into the gap (the reducer is shifted);
    - `moveDrag` to `(ColdAxis, Board::FloorY)` → `nothingShifted()` and the
      preview hidden;
    - `moveDrag` back to the gap → shifted again;
    - `leaveDrag`;
    - then a `manifold-cap` dragged over the hot line, which has no manifold →
      `nothingShifted()`.
  - `refusedDragMovesNothing`: fill the cold line with meters until one more is
    refused, then drag a meter over the line → the preview `isRefused()` and
    `nothingShifted()`.
  - `sectionsMakeRoomAlongTheManifold`:
    - build on the hot line: `ball-valve`, `manifold-4`, `manifold-cap`;
    - drag a `manifold-2` to `(m4.left() + 10, m4.center().y())`;
    - every item equals `layoutIfAdded(u"manifold-2"_s, { .line = Line::Hot,
      .index = 0 })`, and the cap's item moved right.

  In `tst_editing` (with the existing `pressAndMove` and `moveHeld` helpers):
  - `movedPartLeavesItsGapClosed`:
    - build on the cold line: `ball-valve`, `y-strainer`, `meter`,
      `check-valve`;
    - `pressAndMove` the strainer to `(ColdAxis, check.bottom + 15)`;
    - `expected = layoutIfMoved(strainer, { .line = Line::Cold, .index = 3 })`;
    - every item equals `expected`, and the meter's item top is less than its
      `partRect` top;
    - screenshot `move-closes-gap`;
    - Esc → `nothingLifted()`;
    - press and move again, release at the same point:
      - the cold order is valve, meter, check valve, strainer;
      - every item's rect equals what `expected` showed.
  - `hostCarriesItsSidePartWhileMakingRoom` (Review Focus 3):
    - build on the cold line: `ball-valve`, `reducer` with a `gauge-6`,
      `meter`;
    - move the reducer below the meter;
    - the gauge's item rect equals `layoutIfMoved(reducer, …)[gauge]`, with
      `zValue() == PartItem::LiftedZ`;
    - the meter's item moved up.
  - `undoDuringAShiftingMovePutsEverythingBack` (Review Focus 4):
    - `dropPart` a ball valve, a strainer and a meter onto the cold line, top
      to bottom;
    - `pressAndMove` the strainer below the meter, and assert the meter's item
      moved up;
    - Ctrl+Z (the meter's placement is undone, which cancels the move);
    - `nothingLifted()`, and the cold types are valve, strainer.
  - `dragOverItsOwnSlotMovesNothing` (Review Focus 5):
    - build on the cold line: `ball-valve`, `y-strainer`, `meter`;
    - `pressAndMove` the strainer by 8 px down;
    - every item rect equals its `partRect`;
    - release → `undoStack().count()` is 0 and a spy on `changed` has 0.

  In `tst_gate`:
  - `refusedDropPutsShiftedPartsBack` (Review Focus 1):
    - `gate.answer = u"Not now."_s`;
    - build `ball-valve`, `meter` on the cold line through the project;
    - drag a `check-valve` into the gap above the meter, and assert the
      meter's item moved down;
    - drop at the same point;
    - `askedOnce(UserAction::Kind::PlacePart, &action)`;
    - the project is unchanged, and every part item is at `partRect`.
- [ ] **Step 2: Run `tst_placing`, `tst_editing` and `tst_gate`:** each new test
  fails on its first "moved" or "equals expected" assertion, except
  `refusedDragMovesNothing`, `dragOverItsOwnSlotMovesNothing` and the
  "back" halves, which pass on F05 and pin what must not change.
- [ ] **Step 3: Implement `placeItems` and the behaviour above** in
  `EditorScene` (`dragMoveEvent`, `liftTo`, `removePreview`). In `liftTo`, when
  the spot fits, the moved part and its side part take their rects from the
  layout and stay lifted (`LiftedZ`, untinted). Otherwise call `placeItems()`
  first, then keep F05's shift-and-tint code. Update the class comment and
  `liftTo`'s comment: the other parts make room.
- [ ] **Step 4: Run the full suite:** every test passes.
- [ ] **Step 5: Look at** `f05a-making-room.png` and `f05a-move-closes-gap.png`:
  - the faded copy sits in an open gap;
  - nothing overlaps;
  - the labels moved with their parts.
- [ ] **Step 6: Commit** `F05a: parts make room while a part is dragged`.

### Task 5: The two Russian words

**Files:**
- Modify: `translations/hydrobench_ru.ts`, `src/app/propertiespanel.cpp`
  (the set point label's object name)
- Test: `tests/gui/tst_editing.cpp`, `tests/gui/tst_properties.cpp`

- [ ] **Step 1: Write the failing tests:**
  - `tst_editing::russianFlipReadsAsTurnOver`:
    - `installLanguage(Language::Russian)`, then
      `QCoreApplication::processEvents()`;
    - `QCOMPARE(named<QAction>(u"flipAction"_s)->text(), u"Перевернуть"_s)`.
  - `tst_properties::russianSetPointIsPlain`:
    - `chooseLanguage(*window, u"ru"_s)`;
    - select a reducer added at cold index 0;
    - `auto *label = named<QLabel>(u"propertiesSetPointLabel"_s); QVERIFY(label);`
    - `QCOMPARE(label->text(), u"Заданное давление"_s)`.
- [ ] **Step 2: Run them:** the first fails on the `QCOMPARE` (actual
  "Развернуть"). The second fails on `QVERIFY(label)`; first give the label its
  object name `propertiesSetPointLabel` in `propertiespanel.cpp`, run again,
  and see it fail on the text ("Уставка").
- [ ] **Step 3: Change the two `<translation>`s** in `hydrobench_ru.ts`.
- [ ] **Step 4: Run the full suite:** every test passes, `translations_complete`
  included.
- [ ] **Step 5: Commit** `F05a: plainer Russian for Flip and the set point`.

### Task 6: Acceptance

**Files:**
- Create: `docs/adr/0020-editor-layout-and-live-preview.md`
- Modify: `docs/adr/README.md`, `docs/roadmap.md`
- Test: `tests/gui/tst_editing.cpp` (it has both the palette drag helpers and
  `pressAndMove`)

- [ ] **Step 1: Write the F05a scenario test** `tst_editing::f05aScenario`, by
  real drags through the existing helpers, as the design's Tests section
  says:
  1. `dropPart` onto the cold line, top to bottom, each at `(ColdAxis, line
     bottom + 60)` as `buildsTheColdLine` does: `ball-valve`, `y-strainer`,
     `meter`, `reducer`. Then `gauge-6` at the reducer's side port plus
     (40, 0), then `tee`, and `manifold-4` at `(ColdAxis + 120, line bottom +
     60)`. Screenshot `scenario-1-built`.
  2. `dragPartOver` a `check-valve` between the meter and the reducer:
     - the reducer, gauge, tee and manifold items sit at their
       `layoutIfAdded` rects;
     - the project and the undo count are unchanged.

     Screenshot `scenario-2-making-room`.
  3. Drop at the same point: every item's rect equals what step 2 showed.
     Screenshot `scenario-3-dropped`.
  4. `dragPartOver` a `meter` into a cold gap, then `moveDrag` off the board,
     then `leaveDrag`: `nothingLifted()`.
  5. Press on the meter and move it, held, over the empty hot line:
     - the cold parts below its old spot have moved up to their
       `layoutIfMoved` rects. Screenshot `scenario-4-cold-closes-up`;
     - Esc: nothing lifted.
  6. Onto the empty hot line, `dropPart` a `manifold-4` at `(HotAxis + 120,
     300)`, a `manifold-3` right of it, a `manifold-cap`, then the
     `leak-controller` at `(400, 600)`:
     - no two part rects intersect;
     - each hot manifold rect's top is at least the controller's bottom plus
       `Board::JointGap`.

     Screenshot `scenario-5-hot-manifold-clear`.

  Run it: it passes (Tasks 1–4 built the behaviour), and the screenshots are
  written.
- [ ] **Step 2: Write ADR 0020**, "Editor layout and the live preview", from
  the template, Accepted, 2026-12-09:
  - the preview drawn from the model's "as it would be" layout, on a scratch
    copy with the real layout code;
  - `spotAt` reading the model, not the shifted items;
  - the floor 80 mm under the board and the frame without the overhang;
  - the labels at 20 and 23;
  - the hot manifold's clearance and its formula, catalog-driven and
    independent of what's on the manifold.

  Rejected alternatives:
  - the scene shifting pictures itself;
  - a real insert undone after;
  - a wider board for the controller;
  - accepting the overlap.

  It amends ADRs 0015 and 0019, which stay as written. In
  `docs/adr/README.md`: add the 0020 row, and set the 0015 and 0019 status to
  "Accepted; amended by [0020](0020-editor-layout-and-live-preview.md)".
- [ ] **Step 3: Update `docs/roadmap.md`:** F05a to ☑ in the status table
  (its Design and Plan links are already there).
- [ ] **Step 4: Run the full suite** (`ctest --test-dir build
  --output-on-failure`): every test passes.
- [ ] **Step 5: Run the quality gates:** `scripts/quality_gates.sh` ends with
  "All quality gates passed". Then
  `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
- [ ] **Step 6: Look at every `build/screenshots/f05a-*.png`**, and at the F05
  screenshots the suite rewrote (`f05-*.png`), for labels overlapping parts or
  the board edge at the new sizes.
- [ ] **Step 7: Smoke-test the release binary with a real drag held mid-way:**
  ```bash
  cmake --preset release && cmake --build build-release
  xvfb-run -a -s "-screen 0 1600x900x24" sh -c '
    ./build-release/hydrobench & sleep 3
    # coordinates from a first screenshot; drop a ball valve and a meter first, then:
    xdotool mousemove <checkValveRowX> <checkValveRowY> mousedown 1 mousemove <midX> <midY> sleep 0.3 \
      mousemove <gapX> <gapY> sleep 0.5
    import -window root build/screenshots/app-f05a-mid-drag.png
    xdotool mouseup 1; sleep 1; import -window root build/screenshots/app-f05a-dropped.png; kill $!'
  ```
  Expected:
  - mid-drag, the meter has moved down and the faded check valve sits in the
    gap;
  - after the drop, the check valve is there, and the cabinet fills the
    canvas with readable labels.

  If the first launch shows the language dialog, point `XDG_CONFIG_HOME` at a
  folder with a saved language.
- [ ] **Step 8: Commit** `F05a: scenario test, ADR 0020; mark F05a done`.
