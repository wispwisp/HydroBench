# F07 Pipes and Fixtures Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the six fixtures stand on the floor under the cabinet, and the user
runs pipes from manifold outlets to fixture inlets with a Pipe tool on a new
toolbar. Each pipe has a system, a length that starts at its fixture's
default, a route the app draws, and an automatic fitting at each end. All of
it is undoable and asks the action gate.

**Architecture:** fixtures and pipes live in `Project` (`hydrocore`) beside the
parts. A fixture stores its type and its x on the floor. A pipe stores its two
ends (a section's outlet, a fixture's inlet), its system and its length.
Everything else is worked out on demand, as positions and joints already are:
colour from the outlet's line, end fittings by rule, routes by a router ported
from Electricity (`piperouter.*`). Commands capture the pipes an edit takes
along, so undo restores them. The scene draws fixtures as `PartItem`s, pipes as
`PipeItem`s, and runs the pipe tool. The main window gets a toolbar, and the
panel shows a pipe or a fixture. Order:
1. The catalog: default lengths, and the pipe fitting for a port.
2. Core: the router, ported.
3. Core: fixtures on the floor, and the floor moves down.
4. Core: pipes.
5. Core: routes.
6. Edits: commands, the editor and the gate.
7. Fixtures on the board: drag, drop, move, select, delete, Fit.
8. Pipes on the board: drawn, selected, deleted.
9. The toolbar and the pipe tool, and the default view.
10. The properties panel: a pipe and a fixture.
11. Acceptance: the scenario, ADR 0022, the roadmap, smoke test and gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg, Test,
LinguistTools), Graphics View, Qt Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-10-f07-pipes-and-fixtures-design.md`
  (approved on 2026-12-10; read it first, every task argues from it);
- `docs/roadmap.md`, section F07;
- ADRs 0006, 0007, 0008, 0013, 0015, 0016, 0017, 0018, 0019, 0020 and 0021;
- the port's source: `electricity/src/core/wirerouter.*` and
  `electricity/tests/core/tst_wirerouter.cpp` (read them; never link to
  `electricity/` from HydroBench files).

## Global Constraints

- **Layers:** fixtures, pipes, routes, `piperouter.*`, `joints.*`,
  `project.*`, `useraction.h` and the catalog live in `hydrocore` (Qt Core
  only; the router returns `QList<QPointF>`, never `QPolygonF`). Commands, the
  editor, the scene, items, the panel and the toolbar live in
  `hydrobench_lib`.
- **Red/green TDD (CLAUDE.md):** each test is written first, run, and seen to
  fail *on its assertion*; a compile error is not red. A new function first
  gets a stub that compiles and returns an empty or default value. Ported code
  goes in test first too (ADR 0007). Never delete, skip or weaken a test, or
  change its expected values, to make it pass. **The only existing expected
  values that change** are the ones the owner approved with the design:
  - `tst_catalog::fixturesMatchSpec` gains each fixture's `pipeLength`, and
    the inline catalog of `tst_catalog`'s `fixture()` helper gains
    `"pipeLength": 2` (Task 1);
  - `tst_project::sensorsLieOnTheFloor`: `QRectF(0, 1160 - 36, 70, 36)`
    becomes `QRectF(0, 1240 - 36, 70, 36)` (Task 3);
  - `tst_canvas::defaultViewIsReadable`: `m11() >= 0.55` becomes
    `m11() >= 0.52` (Task 3);
  - `tst_placing::paletteProvidesPartDragData`: the kitchen mixer's row now
    gives drag data under the fixture MIME type and starts a drag (Task 7).

  `tst_placing::foreignDragsAreIgnored` keeps its assertions (only its
  comment "fixtures don't drag until F07" changes), and `tst_project`'s
  `refusesBadIndexAndTypes` and `emitsChangedOncePerEdit`, which check that a
  fixture sent through the part functions is refused, keep theirs: fixtures
  get functions of their own. If any other existing test fails, the code is
  wrong: stop and report.
- **MSVC rules (`docs/windows-ci.md`):** the container has only GCC and Clang,
  so these breaks show only after a push:
  - no raw `u"…"` literal where a `QStringView` is expected, and never an empty
    raw `u""`; use `u"…"_s` or `QStringLiteral("…")`. Before the last commit,
    `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing;
  - no local that hides a data member (C4458; GCC's `-Wshadow` reports most);
  - no `qFatal()` at the end of a non-void helper, and no Windows-only `QSKIP`
    at the start of a test (C4715, C4702).
- **Every `switch` on an enum** handles every value (warnings are errors), so
  a new `Placement`, `PipeCheck` or `UserAction::Kind` value is handled in the
  same task in every switch over it.
- **Values the design pins:**
  - `Board::FloorY` 1240, `Board::FloorBandBottom` 1270; `FloorBandTop`
    (1080), `FloorLeft` (−300) and `FloorRight` (1460) stay.
  - Default pipe lengths in m (`pipeLength` in `fixtures.json`):
    `kitchen-mixer` 8, `washbasin-mixer` 2, `bath-mixer` 3, `toilet-cistern`
    1.5, `washing-machine` 3, `dishwasher` 8.
  - `MinPipeLength` 0.5, `MaxPipeLength` 50 (m); the panel steps by 0.1 with
    one decimal.
  - New pipes use the toolbar's system, the catalog's first pipe (`ppr-20`)
    by default, for the session only (not saved).
  - `PartItem::DesignationPixelSize` 20 → 22; `kRiserLabelPixelSize`
    (`sceneitems.cpp`) 23 → 25. At the default 1280×800 window,
    `canvas->transform().m11() >= 0.52` and
    `DesignationPixelSize * m11() >= 11`. If 0.52 can't be reached with the
    toolbar, stop and ask.
- **Ids:** fixtures `f<n>`, pipes `pipe<n>`, each from its own counter that
  only grows; an id is never reused, and undo restores the old id (as parts,
  ADR 0016). A fixture has no designation.
- **The fixtures' MIME type:** `application/x-hydrobench-fixture`, the data the
  fixture id in UTF-8 (`PaletteWidget::FixtureMimeType`).
- **Router constants** (`piperouter.cpp`): `Pitch` 9 mm, `Clearance` 4.5 mm,
  `BoundsPadding` 10 pitches, `BendCost` 3 × Pitch, `SharedLaneCost` 40 ×
  Pitch, `CrossingCost` 1 × Pitch, every step costing one Pitch (the
  preferred area of the original is dropped).
- **Pipes drawn:** `PipeItem::Width` 6 mm, `PipeItem::ClickWidth` 14 mm,
  `PipeItem::PipeZ` −0.4 (above the joints' −0.5, below the parts' 0). Colour
  `Theme::coldWaterColor()` or `Theme::hotWaterColor()` by the outlet's line.
  The port ring and the pipe-in-progress line sit at z 2, above a lifted part.
- **Object names** tests use, new in F07: toolbar `mainToolBar`, actions
  `pipeAction`, `pipeEscapeAction`, combo `newPipeSystemCombo`; panel
  `pipeTitle`, `pipeEnds`, `pipeSystemLabel`, `pipeSystemCombo`,
  `pipeLengthLabel`, `pipeLengthSpin`, `pipeFittings`, `fixtureInlets`. Scene
  overlays carry `data(PartItem::IdKey)` `portRing` and `pipePreview`; a
  `PipeItem` carries its pipe id there.
- **Texts** (English source, context in the last column), with ru and kk. kk
  follows the existing `hydrobench_kk.ts` vocabulary (шығыс, құбыр, суық,
  ыстық) and is reviewed by a native speaker after F20:

  | English | ru | kk | Context |
  |---|---|---|---|
  | Something already stands there on the floor. | На этом месте пола уже что-то стоит. | Еденнің бұл жерінде бір нәрсе тұр. | Editor |
  | That outlet already has a pipe. | К этому выходу уже подведена труба. | Бұл шығысқа құбыр жалғанып қойған. | Editor |
  | That inlet already has a pipe. | К этому входу уже подведена труба. | Бұл кіріске құбыр жалғанып қойған. | Editor |
  | A pipe runs from a manifold outlet to a fixture inlet. | Труба идёт от выхода коллектора к входу прибора. | Құбыр коллектор шығысынан құралдың кірісіне тартылады. | EditorScene |
  | Click a manifold outlet or a fixture inlet to start a pipe. | Щёлкните выход коллектора или вход прибора, чтобы начать трубу. | Құбырды бастау үшін коллектор шығысын немесе құралдың кірісін басыңыз. | EditorScene |
  | Click a fixture inlet. Esc cancels. | Щёлкните вход прибора. Esc — отмена. | Құралдың кірісін басыңыз. Esc — болдырмау. | EditorScene |
  | Click a manifold outlet. Esc cancels. | Щёлкните выход коллектора. Esc — отмена. | Коллектор шығысын басыңыз. Esc — болдырмау. | EditorScene |
  | Tools | Инструменты | Саймандар | MainWindow |
  | Pipe | Труба | Құбыр | MainWindow |
  | Run pipes: click a manifold outlet, then a fixture inlet. | Прокладка труб: щёлкните выход коллектора, затем вход прибора. | Құбыр тарту: коллектор шығысын, содан кейін құралдың кірісін басыңыз. | MainWindow |
  | The system of new pipes | Система новых труб | Жаңа құбырлардың жүйесі | MainWindow |
  | Pipe | Труба | Құбыр | PropertiesPanel |
  | %1 outlet %2 | %1, выход %2 | %1, %2-шығыс | PropertiesPanel |
  | %1, cold | %1, холодная | %1, суық | PropertiesPanel |
  | %1, hot | %1, горячая | %1, ыстық | PropertiesPanel |
  | System | Система | Жүйе | PropertiesPanel |
  | Length | Длина | Ұзындық | PropertiesPanel |
  | ` m` (spin box suffix, leading space) | ` м` | ` м` | PropertiesPanel |
  | End fittings: %1, %2 | Фитинги на концах: %1, %2 | Ұштардағы фитингтер: %1, %2 | PropertiesPanel |
  | Cold: %1 | Холодная: %1 | Суық: %1 | PropertiesPanel |
  | Hot: %1 | Горячая: %1 | Ыстық: %1 | PropertiesPanel |
  | %1, %2, %3 m | %1, %2, %3 м | %1, %2, %3 м | PropertiesPanel |
  | no pipe | нет трубы | құбыр жоқ | PropertiesPanel |

  Untranslated glue is built in code, never `tr()`: a pipe's ends are
  `"%1 → %2"`, a numbered fixture `"%1 %2"` (the translated type name, then
  the number). New strings get into the `.ts` files with `cmake --build build
  --target update_translations`; never run it as part of every build (ADR
  0011). `translations_complete` stays green.
- **Screenshots** go to `build/screenshots/f07-<step>.png` through the existing
  `saveScreenshot(window, u"f07"_s, u"<step>"_s)`. Look at each one.
- **Code style:** the existing files' style: SPDX header (also in new SVGs),
  `[[nodiscard]]` on getters, a one-line comment on each declaration whose
  meaning isn't plain, comments only where the logic isn't obvious,
  clang-format. Commands carry no undo text (ADR 0017's plain "Undo"/"Redo").
- **Commits:** each task ends with a commit `F07: <what>`. The body ends with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Author:
  `git -c user.name=wisp -c user.email=forworkandtravel@yandex.ru commit`, as
  the history uses; no git config is set. Never push.
- **Build and test:** `cmake --build build` and `ctest --test-dir build
  --output-on-failure` (the `dev` preset's `build/`). One test binary:
  `ctest --test-dir build -R tst_pipes --output-on-failure`, or
  `build/tests/tst_pipes <testFunction>` for one function (GUI tests need
  `QT_QPA_PLATFORM=offscreen` when run directly, from `tests/gui`).

## Review Focus

Five cases the spec implies but no scenario step names, most likely first.
Each has its test in the task named:

1. **An undo takes away the port a pipe in progress started from** (Ctrl+Z
   undoes the fixture's placement mid-pipe). The pipe in progress is
   cancelled, the preview line goes, nothing crashes. Task 9,
   `tst_piping::undoCancelsThePipeInProgress`.
2. **Deleting a manifold section that carries pipes, then undo,** including
   the last section, whose cap goes with it. Every pipe comes back with its
   id, system and length. Task 6,
   `tst_editcommands::removingASectionTakesItsPipes`.
3. **A selected pipe or fixture goes away** (its fixture is deleted, or an
   undo removes it). The selection and the panel clear; nothing points at the
   old id. Task 8, `tst_piping::selectedPipeThatEndsIsCleared`, and Task 10,
   `tst_properties::panelClearsWhenItsPipeGoes`.
4. **The gate refuses a pipe edit made in the panel.** The model stays, the
   combo or the spin box goes back to the model's value, the hint shows.
   Task 10, `tst_gate::refusedPipeEditPutsThePanelBack`.
5. **A language switch with the tool on and a pipe on show.** The toolbar's
   combo is re-translated and keeps its system; the panel's texts follow.
   Task 9, `tst_piping::toolbarFollowsLanguage`, and Task 10,
   `tst_properties::pipePanelFollowsLanguage`.

---

### Task 1: The catalog: default lengths, and the pipe fitting for a port

**Files:**
- Modify: `resources/catalog/fixtures.json`, `src/core/catalog.h`,
  `src/core/catalog.cpp`, `src/core/joints.h`, `src/core/joints.cpp`
- Test: `tests/core/tst_catalog.cpp`, `tests/core/tst_joints.cpp`

**Interfaces:**
- Produces: `double FixtureType::pipeLength = 0; // m, a new pipe's length
  (F07)`, required and positive in `fixtures.json`; in `joints.h`:

```cpp
// The pipe-to-thread fitting of that pipe whose one end mates the port: the same thread, the
// opposite gender; "" if the catalog has none.
[[nodiscard]] QString pipeFitting(const Catalog &catalog, const QString &pipe, const EndSpec &port);
```

- [ ] **Step 1: Change and add the catalog tests.**
  - `fixture()`'s inline fixture JSON: after `"minPressure": 0.5` add
    `"pipeLength": 2` (approved).
  - `fixturesMatchSpec`: `ExpectedFixture` gains `double pipeLength`, the
    values from Global Constraints, checked with `qFuzzyCompare` like `flow`
    (approved).
  - `rejectsInvalidCatalog_data`: a row `"fixture pipeLength zero"` that
    replaces `"pipeLength": 2` with `"pipeLength": 0`, expecting `pipeLength`;
    and `"fixture without pipeLength"` that removes `, "pipeLength": 2`,
    expecting `pipeLength`.
  - `everyPipeFitsEveryPort`: for every pipe in `embeddedCatalog().pipes`, and
    every port named `outlet-<n>` of every `Mount::Manifold` part and every
    port of every fixture, `!pipeFitting(c, pipe.id, port.end).isEmpty()`.
- [ ] **Step 2: Add `pipeFittingMatchesThePort` to `tst_joints`:** with `m12`
  and `f12` as there, `pipeFitting(c, u"ppr-20"_s, m12)` is `ppr-20-female`
  and with `f12` `ppr-20-male`; the same for `mp-16` and `pex-16`;
  `pipeFitting(c, u"ppr-20"_s, m34)` and `pipeFitting(c, u"nope"_s, m12)` are
  empty.
- [ ] **Step 3: Stub:** add the field (not loaded) and `pipeFitting` returning
  `{}`.
- [ ] **Step 4: Run `tst_catalog` and `tst_joints`:** `fixturesMatchSpec`, the
  two new reject rows, `everyPipeFitsEveryPort` and `pipeFittingMatchesThePort`
  fail on their assertions; every other test passes.
- [ ] **Step 5: Implement.** The loader reads `pipeLength` and reports
  `"%1: pipeLength must be positive"` unless `isPositive` (as `flow`).
  `fixtures.json` gets the six values. `pipeFitting`: the first fitting in
  catalog order with `pipe` equal to the pipe id, exactly one end, that end's
  thread equal to the port's and its gender opposite.
- [ ] **Step 6: Run `tst_catalog`, `tst_joints`, then the full suite:** all
  pass.
- [ ] **Step 7: Commit** `F07: fixtures' default pipe lengths, and the pipe
  fitting for a port`.

### Task 2: Core: the router, ported

**Files:**
- Create: `src/core/piperouter.h`, `src/core/piperouter.cpp`
- Modify: `src/core/CMakeLists.txt` (add `piperouter.cpp`),
  `tests/CMakeLists.txt` (`add_core_test(tst_piperouter core/tst_piperouter.cpp)`)
- Test: `tests/core/tst_piperouter.cpp`

**Interfaces:**
- Produces (`piperouter.h`):

```cpp
enum class Exit : std::uint8_t { Up, Down };

struct RouteEnd
{
    QPointF point; // the port
    Exit exit;     // the side the pipe leaves its own obstacle from
};

struct RouteRequest
{
    RouteEnd from;
    RouteEnd to;
};

// One polyline per request, in request order, from from.point to to.point, with only horizontal
// and vertical segments. Earlier requests claim their lanes first, so the same input always gives
// the same routes. No grid row lies below `bottom`. A request with no way through gets the
// straight fallback from, (from.x, to.y), to.
[[nodiscard]] QList<QList<QPointF>>
routePipes(const QList<QRectF> &obstacles, const QList<RouteRequest> &requests,
           double bottom = std::numeric_limits<double>::infinity());
```

- [ ] **Step 1: Port the tests.** Bring `tst_wirerouter.cpp` over as
  `tst_piperouter.cpp` (`TestPipeRouter`): the same helpers and coordinates,
  `routeWires(obstacles, Preferred, requests)` → `routePipes(obstacles,
  requests)`. Drop `Preferred` and `staysInsidePreferredArea` (water has no
  preferred area). Keep `endsOnTerminalsAndIsOrthogonal` (renamed
  `endsOnPortsAndIsOrthogonal`), `leavesDownwardFromBottomTerminals`
  (`leavesDownwardFromBottomPorts`), `avoidsObstacles`,
  `routesAroundOwnObstacle`, `parallelWiresDoNotOverlap`
  (`parallelPipesDoNotOverlap`), `isDeterministic`, `fallsBackWhenBoxedIn`.
  Add `staysAboveTheBottom`: `bottomToTopRoute`'s request with `bottom` 150:
  every point has `y <= 150`, the route ends on both ports and doesn't cross
  inside `DeviceA` or `DeviceB` (with the existing `crossesInside`).
- [ ] **Step 2: Stub** `routePipes` returning one empty list per request.
- [ ] **Step 3: Run `tst_piperouter`:** every test fails on an assertion.
- [ ] **Step 4: Port the code.** Read `wirerouter.cpp` and bring it over with
  the names above. Drop the preferred area: every step costs one `Pitch`, and
  the A* estimate is the Manhattan steps times `Pitch`. Clip the grid's last
  row to `bottom` in `makeGrid`. Constants from Global Constraints. Keep the
  rest as it is: the grid, the end nodes, the states by arrival axis, the
  lane costs, `markUsed`, `simplified`, the fallback.
- [ ] **Step 5: Run `tst_piperouter`:** all pass. If a ported test fails only
  because of the new pitch or clearance, stop and report; don't change its
  coordinates.
- [ ] **Step 6: Commit** `F07: the pipe router, ported`.

### Task 3: Core: fixtures on the floor, and the floor moves down

**Files:**
- Modify: `src/core/board.h`, `src/core/project.h`, `src/core/project.cpp`,
  `src/app/editor.cpp` (the new hint), `tests/CMakeLists.txt`
  (`add_core_test(tst_pipes core/tst_pipes.cpp)`), `translations/*.ts`
- Test: `tests/core/tst_pipes.cpp` (new), `tests/core/tst_project.cpp`,
  `tests/gui/tst_canvas.cpp`

**Interfaces:**
- Produces (`project.h`):

```cpp
struct PlacedFixture
{
    QString id;   // stable "f<n>"; empty until added
    QString type; // catalog fixture id
    double x = 0; // the picture's left edge; it stands on the floor
    friend bool operator==(const PlacedFixture &, const PlacedFixture &) = default;
};
```

  `Placement` gains `FloorTaken` after `OnSensor`: a fixture on a fixture or a
  sensor, or a sensor on a fixture. `Project` gains:

```cpp
[[nodiscard]] const QList<PlacedFixture> &fixtures() const; // in the order placed
[[nodiscard]] const PlacedFixture *fixture(QStringView id) const; // nullptr if absent
// Fits, OffFloor, FloorTaken or Invalid (an unknown fixture type), with movingId taken off first.
[[nodiscard]] Placement fixturePlacement(const QString &type, double x,
                                         QStringView movingId = {}) const;
QString addFixture(PlacedFixture fixture); // keeps a non-empty id; "" if refused
bool removeFixture(QStringView id);        // with its pipes (Task 4)
bool moveFixture(QStringView id, double x);
[[nodiscard]] QRectF fixtureRect(QStringView id) const; // empty if absent
[[nodiscard]] QRectF fixtureRectIfPlaced(const QString &type, double x) const;
// 0 when it is the only fixture of its type, else its place among them from left to right, from 1.
[[nodiscard]] int fixtureNumber(QStringView id) const;
```

  `portPosition(id, port)` also answers for a fixture's ports. `layout()`, and
  so `layoutIfAdded` and `layoutIfMoved`, include every fixture's rect under
  its id. `copyStateFrom` copies the fixtures and their counter.
- `Editor::placementHint(Placement::FloorTaken)` is "Something already stands
  there on the floor."

- [ ] **Step 1: Write the failing tests** in a new `tst_pipes.cpp`
  (`QTEST_APPLESS_MAIN`, `embeddedCatalog()`; a helper
  `fixtureAt(project, type, x)` returning `addFixture({ {}, type, x })`):
  - `fixturesStandOnTheFloor`: a kitchen mixer at x 100 is `f1`, its
    `fixtureRect` is `QRectF(100, 1240 - 120, 110, 120)`, its
    `portPosition(id, u"cold"_s)` is `(198, 1120)` and `hot` `(112, 1120)`;
    `fixtures()` holds it; `fixture(u"nope"_s)` is null.
  - `fixturesKeepOffEachOtherAndSensors`: with that mixer, a washing machine at
    x 150 is `FloorTaken` and at x 210 `Fits` (touching is fine); a floor
    sensor at x 180 is `FloorTaken` (`placement(u"floor-sensor"_s, { .x = 180
    })`); with a sensor at x 400, a toilet at 380 is `FloorTaken`; a kitchen mixer at
    x −301 or at x 1351 (its right edge past `FloorRight`) is `OffFloor`; an
    unknown type and a part id are
    `Invalid`; the mixer itself at x 120 with `movingId` its id `Fits`.
  - `movingAndRemovingFixtures`: `moveFixture` to a free x changes
    `fixtureRect`, onto another fixture returns false and changes nothing;
    `removeFixture` empties `fixtures()`; each edit emits one `changed()` (a
    `QSignalSpy`); after removing `f1` the next fixture is `f2`;
    `addFixture({ u"f7"_s, … })` keeps `f7` and the next is `f8`; adding an id
    that exists returns "".
  - `fixtureNumbersCountLeftToRight`: one washbasin mixer → 0; a second one
    placed left of it → the new one 1, the old one 2; a toilet → 0.
  - `everyFixtureFitsUnderTheBoard`: every catalog fixture's height is at most
    `Board::FloorY - Board::Height - Board::JointGap`.
  - `layoutsIncludeTheFixtures`: with a mixer placed,
    `layoutIfAdded(u"ball-valve"_s, { .line = Line::Cold })` holds the mixer's
    id with its `fixtureRect`, and so does a `layoutIfMoved` of that valve.
- [ ] **Step 2: Change the two approved tests:** `sensorsLieOnTheFloor`'s
  `1160 - 36` → `1240 - 36`; `defaultViewIsReadable`'s `0.55` → `0.52`.
- [ ] **Step 3: Stub** the new functions (empty, `Invalid`, false, 0) and add
  `FloorTaken` with its hint, so it compiles.
- [ ] **Step 4: Run `tst_pipes` and `tst_project`:** the new tests and
  `sensorsLieOnTheFloor` fail on their assertions.
- [ ] **Step 5: Implement.** `FloorY` 1240 and `FloorBandBottom` 1270 in
  `board.h` (update its comments). A fixture's rect is `(x, FloorY − h, w,
  h)`. `fixturePlacement`: `Invalid` for an unknown type; `OffFloor` outside
  `FloorLeft`..`FloorRight`; `FloorTaken` on a positive-width overlap with
  another fixture or a sensor. The sensors' floor check also returns
  `FloorTaken` on a fixture (keeping `OnSensor` for a sensor). Ids as in
  Global Constraints.
- [ ] **Step 6: Translate** the hint (`update_translations`, then the table).
- [ ] **Step 7: Run the full suite:** all pass. Look at
  `build/screenshots/f05a-default-view-dark.png`: the board, the lower floor
  and readable designations.
- [ ] **Step 8: Commit** `F07: fixtures stand on the floor, which moves down`.

### Task 4: Core: pipes

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`
- Test: `tests/core/tst_pipes.cpp`

**Interfaces:**
- Consumes: `pipeFitting` (Task 1), fixtures (Task 3).
- Produces (`project.h`):

```cpp
struct PortRef
{
    QString id;   // a manifold section's or a fixture's id
    QString port; // "outlet-<n>", or a fixture's "cold" or "hot"
    friend bool operator==(const PortRef &, const PortRef &) = default;
};

inline constexpr double MinPipeLength = 0.5, MaxPipeLength = 50; // m

struct Pipe
{
    QString id;        // stable "pipe<n>"; empty until added
    PortRef outlet;    // a manifold section's outlet
    PortRef inlet;     // a fixture's inlet
    QString system;    // catalog pipe id
    double length = 0; // m, MinPipeLength..MaxPipeLength
    friend bool operator==(const Pipe &, const Pipe &) = default;
};

enum class PipeCheck : std::uint8_t { Fits, OutletTaken, InletTaken, Invalid };
```

  `Project` gains:

```cpp
[[nodiscard]] const QList<Pipe> &pipes() const; // in the order added
[[nodiscard]] const Pipe *pipe(QStringView id) const; // nullptr if absent
[[nodiscard]] const Pipe *pipeOn(const PortRef &port) const; // at an outlet or inlet; nullptr if free
// Invalid: not an outlet and an inlet, an unknown system, or a length out of range (NaN too).
[[nodiscard]] PipeCheck pipeCheck(const Pipe &pipe) const;
QString addPipe(Pipe pipe); // keeps a non-empty id; "" unless pipeCheck is Fits
bool removePipe(QStringView id);
// Replaces system and length; false if the pipe is unknown, its ends differ, or pipeCheck of the
// result isn't Fits apart from its own ports. One changed() if anything differs.
bool updatePipe(const Pipe &update);
[[nodiscard]] QList<PortRef> outlets() const; // board order: cold sections, then hot, outlets 1..n
[[nodiscard]] QList<PortRef> inlets() const;  // fixtures in the order placed, ports in catalog order
[[nodiscard]] bool isOutlet(const PortRef &port) const;
[[nodiscard]] bool isInlet(const PortRef &port) const;
// The outlet or inlet nearest the point within reach; nullopt if none.
[[nodiscard]] std::optional<PortRef> portNear(QPointF point, double reach) const;
[[nodiscard]] Line pipeLine(QStringView id) const; // its outlet's manifold line
[[nodiscard]] QStringList pipeEndFittings(QStringView id) const; // outlet end, inlet end
```

  `removeFixture` and `removePart` of a section take the pipes on their ports
  in the same `changed()`. `copyStateFrom` copies the pipes and their counter.

- [ ] **Step 1: Write the failing tests** in `tst_pipes.cpp` (a helper builds a
  cold `manifold-3` at index 0 and a hot one, ids `cold` and `hot`, and a
  kitchen mixer `f1` at x 100):
  - `pipesJoinAnOutletToAnInlet`: `addPipe({ {}, { cold, u"outlet-1"_s }, {
    f1, u"cold"_s }, u"ppr-20"_s, 8 })` is `pipe1`; `pipe(id)` holds the same
    fields; `pipeOn` of either end gives it; `pipeLine` is `Line::Cold`;
    `pipeEndFittings` is `{ ppr-20-female, ppr-20-male }`; a pipe from `hot`'s
    `outlet-1` to the mixer's `hot` has `Line::Hot`.
  - `pipeChecksRefuseWhatCantBeBuilt`: a second pipe on the same outlet →
    `OutletTaken`; on the same inlet from another outlet → `InletTaken`;
    `Invalid` for `outlet-4` of a `manifold-3`, a line part's `out`, a fixture
    port as the outlet, `hot` on a toilet, system `nope`, lengths 0.4, 50.1 and
    NaN; `Fits` at 0.5 and 50, and for a cold outlet to the mixer's `hot`
    inlet (the model refuses only what can't be built). `addPipe` returns ""
    for each refusal and changes nothing.
  - `updatingAPipe`: system `pex-16` and length 5 change it with one
    `changed()`, and `pipeEndFittings` follow; the same values again emit
    nothing and return true; an unknown id, other ends, system `nope` or
    length 60 return false.
  - `removingTakesThePipesAlong`: two pipes to the mixer; `removeFixture`
    removes both in one `changed()`; a pipe from `cold`'s outlet, then
    `removePart(cold)`, removes it; removing a line part keeps every pipe; the
    last section with a cap removed takes its pipes too.
  - `movingKeepsThePipes`: `moveFixture` and a `movePart` of `cold` to index 1
    keep every pipe; `cold` moved to the hot line (`{ .line = Line::Hot,
    .index = 1 }`) makes its pipe's `pipeLine` `Hot`.
  - `outletsInletsAndTheNearestPort`: `outlets()` is `cold`'s 1..3 then
    `hot`'s 1..3; `inlets()` is `{ f1, hot }, { f1, cold }`; `portNear` 5 mm
    beside `cold`'s `outlet-2` with reach 14 gives it, and 20 mm away nothing.
  - `pipeIdsNeverReused`: after removing `pipe1` the next is `pipe2`;
    `addPipe` with `pipe9` keeps it and the next is `pipe10`.
- [ ] **Step 2: Stub** the new functions so it compiles.
- [ ] **Step 3: Run `tst_pipes`:** the new tests fail on their assertions.
- [ ] **Step 4: Implement** as the interface says. A section's outlets are its
  type's ports named `outlet-<n>`, positions from `portPosition`.
- [ ] **Step 5: Run the full suite:** all pass.
- [ ] **Step 6: Commit** `F07: pipes from outlets to inlets`.

### Task 5: Core: routes

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`
- Test: `tests/core/tst_pipes.cpp`

**Interfaces:**
- Consumes: `routePipes` (Task 2), pipes and outlets (Task 4).
- Produces: `[[nodiscard]] QHash<QString, QList<QPointF>> pipeRoutes() const;
  // every pipe's route by id, from its outlet to its inlet`.

- [ ] **Step 1: Write the failing tests** on an **ordinary unit** helper: the
  tutorial's cold line (as `tst_jointing`'s `coldUnit`) with two `manifold-3`
  and a cap; the same hot line with one `manifold-3` and a cap; the
  controller; a floor sensor at x 900; kitchen mixer x 20, washbasin mixer
  160, bath mixer 300, toilet 480, washing machine 610, dishwasher 750; nine
  pipes: the three mixers' cold and hot, the other three cold, cold outlets in
  board order to the fixtures left to right, hot outlets to the mixers left to
  right. Reuse the router tests' `orthogonal`, `crossesInside` (stubs skipped)
  and `overlaps` helpers.
  - `routesEndAtTheirPorts`: each route starts at its outlet's
    `portPosition`, ends at its inlet's, is orthogonal, and its second point is
    below the outlet and its second-last above the inlet.
  - `routesKeepOutOfPartsJointsAndFixtures`: no route crosses inside any
    rect of `layout()` (parts, sensors, the controller, fixtures).
  - `routesStayAboveTheFloor`: every point has `y <= Board::FloorY`.
  - `pipesOfAnOrdinaryUnitDoNotShareAStretch`: no two routes `overlaps`.
  - `routesDoNotDependOnTheOrderDrawn`: the same unit with the pipes added in
    reverse order gives the same route for each outlet.
  - `routesFollowAMovedFixture`: after `moveFixture` of the toilet to x 1000,
    its route ends at its inlet's new place.
- [ ] **Step 2: Stub** `pipeRoutes` returning `{}`.
- [ ] **Step 3: Run `tst_pipes`:** the new tests fail on their assertions.
- [ ] **Step 4: Implement.** One request per pipe, ordered by its outlet's
  index in `outlets()` (so the drawing order never matters): from the outlet,
  `Exit::Down`, to the inlet, `Exit::Up`. Obstacles: every rect of `layout()`,
  and each joint's piece as a rect 8 mm wide (as `JointItem` draws it) along
  `from` → the drop's turn `(from.x, to.y)` → `to`. `bottom` is
  `Board::FloorY`.
- [ ] **Step 5: Run the full suite:** all pass. If
  `pipesOfAnOrdinaryUnitDoNotShareAStretch` can't pass without changing the
  router's costs, report it with the routes printed, and don't change the
  test.
- [ ] **Step 6: Commit** `F07: pipe routes around the unit`.

### Task 6: Edits: commands, the editor and the gate

**Files:**
- Modify: `src/core/useraction.h`, `src/app/editcommands.h`,
  `src/app/editcommands.cpp`, `src/app/editor.h`, `src/app/editor.cpp`,
  `translations/*.ts`
- Test: `tests/gui/tst_editcommands.cpp`, `tests/gui/tst_gate.cpp`

**Interfaces:**
- Consumes: Tasks 3 and 4.
- Produces: `UserAction::Kind` gains `PlaceFixture`, `MoveFixture`,
  `DeleteFixture`, `AddPipe`, `DeletePipe`, `EditPipe` (after `EditJoint`), and
  `UserAction` gains `PortRef outlet{}, inlet{}; // AddPipe`. `PlaceFixture`
  carries `type` and `spot.x`, `MoveFixture` `id` and `spot.x`, the others
  `id`. `Editor` gains:

```cpp
bool placeFixture(const QString &type, double x);
bool moveFixture(const QString &id, double x);
bool removeFixture(const QString &id); // with its pipes
// With the inlet's fixture's default length.
bool addPipe(const PortRef &outlet, const PortRef &inlet, const QString &system);
bool removePipe(const QString &id);
// These two return false without asking the gate when they would change nothing.
bool setPipeSystem(const QString &id, const QString &system);
bool setPipeLength(const QString &id, double metres);
[[nodiscard]] static QString pipeHint(PipeCheck reason); // OutletTaken, InletTaken; else ""
```

  Commands (`editcommands.h`), each asserting its model call, as the others:
  `AddFixtureCommand(Project &, PlacedFixture)` with `fixtureId()`;
  `MoveFixtureCommand(Project &, const QString &id, double x)`;
  `RemoveFixtureCommand(Project &, const QString &id)`, capturing its pipes;
  `AddPipeCommand(Project &, Pipe)` with `pipeId()`;
  `RemovePipeCommand(Project &, const QString &id)`;
  `UpdatePipeCommand(Project &, Pipe after)`. `RemovePartCommand` also
  captures the pipes on a section's outlets; every undo re-adds pipes under
  their ids after what they attach to.

- [ ] **Step 1: Write the failing tests** in `tst_editcommands` (a project, a
  `QUndoStack` and an `Editor`, as its other tests):
  - `fixtureEditsUndoAndRedo`: place, move and remove a fixture through the
    editor; each undo and redo puts the fixture back exactly, under its id.
  - `removingAFixtureTakesItsPipes`: a mixer with two pipes, one PEX at 5 m;
    `removeFixture`, undo: both pipes back with their ids, systems and
    lengths; redo removes all three.
  - `removingASectionTakesItsPipes`: the same for a section with two pipes,
    and for the last section, whose cap goes and comes back too.
  - `pipeEditsUndoAndRedo`: `addPipe` makes a pipe with the given system and
    the fixture's `pipeLength` (8 for the kitchen mixer); `setPipeSystem`,
    `setPipeLength` and `removePipe` each push one step, and undo and redo
    restore each state; the same system or length again pushes nothing.
  - `refusedPipesPushNothing`: `addPipe` to a taken outlet returns false,
    pushes nothing and emits `hint("That outlet already has a pipe.")`; a taken
    inlet emits "That inlet already has a pipe."; `placeFixture` onto another
    fixture emits "Something already stands there on the floor.".
- [ ] **Step 2: Add to `tst_gate`** `fixtureAndPipeEditsAskTheGate`: with its
  recording gate, each of the six new edits asks once with its kind and fields
  (`PlaceFixture` type and `spot.x`; `MoveFixture` id and `spot.x`;
  `DeleteFixture`, `DeletePipe` and `EditPipe` the id; `AddPipe` the outlet and
  the inlet); refused, the model doesn't change and the gate's text is the
  hint; a no-op `setPipeLength` asks nothing.
- [ ] **Step 3: Stub** the editor's new functions (return false) and the
  commands' bodies, so it compiles.
- [ ] **Step 4: Run `tst_editcommands` and `tst_gate`:** the new tests fail on
  their assertions.
- [ ] **Step 5: Implement**, as `place`, `move` and `remove` do: the gate,
  then the model's check (`fixturePlacement`, `pipeCheck`), then the command.
  Translate the two pipe hints.
- [ ] **Step 6: Run the full suite:** all pass.
- [ ] **Step 7: Commit** `F07: fixture and pipe edits, undoable, through the
  gate`.

### Task 7: Fixtures on the board

**Files:**
- Modify: `src/app/palettewidget.h`, `src/app/palettewidget.cpp`,
  `src/app/editorscene.h`, `src/app/editorscene.cpp`,
  `src/app/mainwindow.cpp`, `tests/CMakeLists.txt` (`add_gui_test(tst_fixtures
  gui/tst_fixtures.cpp gui/editorhelpers.cpp gui/testsettings.cpp
  gui/menuclicks.cpp)`)
- Test: `tests/gui/tst_fixtures.cpp` (new), `tests/gui/tst_placing.cpp`

**Interfaces:**
- Consumes: Tasks 3 and 6.
- Produces: `PaletteWidget::FixtureMimeType` (Global Constraints);
  `mimeData` gives a fixture row's id under it, a part row's under
  `PartMimeType`, and `mimeTypes()` lists both; fixture rows start a drag like
  part rows. `EditorScene` gains
  `[[nodiscard]] double fixtureXAt(const QString &type, QPointF centre) const;
  // the left edge a fixture centred at the point gets, kept on the floor`.
  Fixture items are `PartItem`s with the fixture picture and no designation,
  kept with the parts by id: `select(id)`, `selectedPartId()` and
  `selectionChangedTo` cover fixtures (one thing selected at a time).
  `boardRect()` is the board and floor rect united with every fixture's rect.
  The editor helpers' `dragPartOver` and `dropPart` work for fixture ids as
  they are.

- [ ] **Step 1: Change the approved test.** In
  `paletteProvidesPartDragData`, the mixer's `mimeData` now holds
  `FixtureMimeType` data `"kitchen-mixer"` and no `PartMimeType`; after the
  press and the long move on the mixer a `QDrag` exists whose data is that.
  Release, then `QCoreApplication::sendPostedEvents(nullptr,
  QEvent::DeferredDelete)` so it is gone before the meter's part of the test.
  In `foreignDragsAreIgnored`, only the comment changes ("a fixture id under
  the part type").
- [ ] **Step 2: Write the failing tests** in `tst_fixtures` (a `MainWindow`, its
  canvas, scene and palette, as `tst_placing`):
  - `droppingAFixtureStandsItOnTheFloor`: `dropPart` of `washing-machine` at
    scene `(400, 600)` (over the board) adds a fixture with `x` within 1 of
    345 and `fixtureRect` bottom on `FloorY`. Past the floor's end (off the
    default view, so through the scene):
    `fixtureXAt(u"washing-machine"_s, { 1600, 1150 })` is `FloorRight − 110`
    and at `{ -600, 0 }` `FloorLeft`.
  - `thePreviewShowsWhereItStands`: `dragPartOver` a dishwasher: one preview
    at `fixtureRectIfPlaced`, not refused; over a placed fixture it is
    refused; `leaveDrag` removes it and adds nothing.
  - `aRefusedDropSaysWhy`: a drop onto a placed fixture adds nothing and the
    status bar shows "Something already stands there on the floor.".
  - `movingAFixtureAlongTheFloor`: `mouseDrag` of a placed fixture from its
    centre to its centre + (200, 0) in scene units moves its x by 200 (within
    1); a drag onto another fixture leaves it and shows the hint; Esc during a
    drag puts it back.
  - `selectingAndDeletingAFixture`: a click selects it (`selectedPartId()`),
    Flip is disabled and Delete enabled; Delete (on the canvas) removes it and
    its pipe (added through the model); Ctrl+Z brings both back.
  - `fitIncludesTheFixtures`: with fixtures under the board, `boardRect()` is
    `QRectF(0, 0, Board::Width, Board::FloorBandBottom)`; a fixture at x 1300
    is inside `boardRect()`, and after Fit `fullyVisible`.
  - `aPartDragKeepsTheFixturesShown`: while a ball valve is dragged over the
    cold line, every fixture item stays visible at its `fixtureRect`.
  - Screenshots `fixtures-dragged` and `fixtures-placed`.
- [ ] **Step 3: Run `tst_fixtures` and `tst_placing`:** the new and changed
  tests fail on their assertions.
- [ ] **Step 4: Implement.** The palette gives and drags fixture rows. The
  scene: fixture items in `sync()`; `dragMoveEvent` and `dropEvent` take the
  fixture MIME type (preview at `fixtureRectIfPlaced(type, fixtureXAt(…))`,
  tinted where `fixturePlacement` isn't `Fits`; the drop calls
  `Editor::placeFixture`); a press on a fixture starts a move whose lift shows
  it at its floor spot, and whose release calls `Editor::moveFixture` when the
  x differs; `placeItems` puts an item the layout lacks at its model rect.
  The main window: Delete enabled for a part or a fixture and calling
  `removeFixture` for a fixture; Flip only for a directional part.
- [ ] **Step 5: Run the full suite:** all pass. Look at both screenshots.
- [ ] **Step 6: Commit** `F07: fixtures on the board`.

### Task 8: Pipes on the board

**Files:**
- Modify: `src/app/sceneitems.h`, `src/app/sceneitems.cpp`,
  `src/app/editorscene.h`, `src/app/editorscene.cpp`,
  `src/app/mainwindow.cpp`, `tests/CMakeLists.txt` (`add_gui_test(tst_piping
  gui/tst_piping.cpp gui/editorhelpers.cpp gui/testsettings.cpp
  gui/menuclicks.cpp)`)
- Test: `tests/gui/tst_piping.cpp` (new)

**Interfaces:**
- Consumes: Tasks 5, 6 and 7.
- Produces (`sceneitems.h`):

```cpp
// A pipe (F07): its route as a polyline in its line's water colour, read at paint time; a
// selection outline. Its shape, which takes clicks, is ClickWidth wide along the route.
class PipeItem : public QGraphicsItem
{
public:
    static constexpr qreal PipeZ = -0.4;    // above the joints, below the parts
    static constexpr qreal Width = 6;       // mm
    static constexpr qreal ClickWidth = 14; // mm
    explicit PipeItem(const QString &id);   // data(PartItem::IdKey) is the id
    void setRoute(const QList<QPointF> &route, Line line);
    void setSelectedLook(bool selected);
    [[nodiscard]] QList<QPointF> route() const;
    [[nodiscard]] Line line() const;
    [[nodiscard]] bool isSelectedLook() const;
    // boundingRect, shape, paint
};
```

  `EditorScene` gains `[[nodiscard]] QString selectedPipeId() const;`, `void
  selectPipe(const QString &id); // "" clears; an unknown id is ignored`, and
  the signal `pipeSelectionChangedTo(const QString &id)`. One thing is
  selected at a time across parts and fixtures, joints and pipes; the cleared
  one's signal comes first, with "". Pipes are hidden while a part or a
  fixture is dragged from the palette or lifted, as the joints are.

- [ ] **Step 1: Write the failing tests** in `tst_piping` (the ordinary unit
  of Task 5 built through the model; a helper finds a `PipeItem` by id with
  `sceneItem`):
  - `pipesAreDrawnOnTheirRoutes`: one `PipeItem` per pipe, `route()` equal to
    `pipeRoutes()`'s, `line()` the pipe's `pipeLine`, z `PipeItem::PipeZ`.
  - `clickingAPipeSelectsIt`: a click on the middle of a pipe's longest segment
    selects it and clears a selected part; a click on a part then clears the
    pipe, and `pipeSelectionChangedTo("")` comes first.
  - `deletingAPipe`: Delete removes the selected pipe; Ctrl+Z brings it back; a
    right-click on a pipe selects it and its menu has Delete enabled and Flip
    disabled.
  - `pipesHideWhileDragging`: during `dragPartOver` of a valve, and while a
    fixture is lifted, every `PipeItem` is hidden; after `leaveDrag` or the
    release they show again.
  - `pipesFollowAMovedFixture`: after a fixture is dragged along the floor, its
    pipes' routes end at its inlets.
  - `selectedPipeThatEndsIsCleared`: select a pipe, remove its fixture through
    the editor: `selectedPipeId()` is "" and the signal came with "".
  - Screenshots `pipes-dark` and `pipes-light` (the theme switched as
    `tst_canvas` does).
- [ ] **Step 2: Stub** `PipeItem` and the scene's new functions so it compiles.
- [ ] **Step 3: Run `tst_piping`:** the new tests fail on their assertions.
- [ ] **Step 4: Implement.** `sync()` keeps one `PipeItem` per pipe on
  `pipeRoutes()`, dropping the selection of one that went; a press finds a
  pipe after parts and joints; the context menu shows for a pipe as for a
  part; Delete with a pipe selected calls `Editor::removePipe`, and
  `pipeSelectionChangedTo` enables Delete and disables Flip.
- [ ] **Step 5: Run the full suite:** all pass. Look at both screenshots: the
  pipes in blue and red, side by side, around the parts, into the fixtures
  from above, the mixers' pipes crossing just above them.
- [ ] **Step 6: Commit** `F07: pipes drawn on the board, selectable`.

### Task 9: The toolbar and the pipe tool, and the default view

**Files:**
- Create: `resources/svg/ui/pipe.svg` (an original icon: a pipe run with a
  bend, readable on dark and light at 24 px, SPDX header)
- Modify: `src/app/CMakeLists.txt` (the icon in the `pictures` resources),
  `src/app/mainwindow.h`, `src/app/mainwindow.cpp`,
  `src/app/editorscene.h`, `src/app/editorscene.cpp`,
  `src/app/sceneitems.h`, `src/app/sceneitems.cpp` (label sizes),
  `translations/*.ts`
- Test: `tests/gui/tst_piping.cpp`, `tests/gui/tst_canvas.cpp`

**Interfaces:**
- Consumes: Tasks 4, 6 and 8.
- Produces (`EditorScene`):

```cpp
void setPipeTool(bool on); // off cancels a pipe in progress; a move in progress is cancelled
[[nodiscard]] bool pipeTool() const;
void setPipeSystem(const QString &system); // for new pipes
[[nodiscard]] QString pipeSystem() const;
[[nodiscard]] std::optional<PortRef> pipeStart() const; // the pipe in progress's first port
void escapePipeTool(); // cancels the pipe in progress, or else turns the tool off
signals:
void pipeToolChanged(bool on);
void hint(const QString &text); // the tool's instructions and refusals, for the status bar
```

  The main window: `mainToolBar` (not movable) with `pipeAction` (checkable,
  the icon, text "Pipe", the tooltip from the table) and `newPipeSystemCombo`
  (the catalog's pipes by translated name, in catalog order, data the id);
  `pipeEscapeAction` (Esc, a window shortcut, enabled only while the tool is
  on); the scene's `hint` shown like the editor's.

- [ ] **Step 1: Write the failing tests** in `tst_piping` (the ordinary
  unit's manifolds and fixtures, no pipes; clicks with `QTest::mouseClick` on
  the viewport at `viewportPoint(canvas, project.portPosition(…))`; the button
  by `toolbar->widgetForAction(pipeAction)`):
  - `theToolbarHasThePipeTool`: the toolbar and the action exist, the action
    is checkable and off; the combo's data are `ppr-20`, `mp-16`, `pex-16`, the
    first current.
  - `drawingAPipe`: Pipe on, a cold outlet, then the kitchen mixer's cold
    inlet: a pipe with `ppr-20` and 8 m, selected (`selectedPipeId()`), the
    tool still on; with `pex-16` chosen in the combo, the mixer's hot inlet,
    then a hot outlet (the reverse order) makes a PEX pipe.
  - `thePortRingFollowsTheCursor`: a mouse move 5 mm from a free outlet shows
    `portRing` there in the palette's highlight colour; near a taken one in
    `Theme::refusedColor()`; far from every port it is hidden. After a first
    click, `pipePreview` runs from the start port to the cursor.
  - `refusedEndsSayWhy`: a first click on a taken outlet shows "That outlet
    already has a pipe." and starts nothing; outlet then outlet shows "A pipe
    runs from a manifold outlet to a fixture inlet." and keeps the start; a
    taken inlet as the end shows "That inlet already has a pipe." and keeps the
    start. Screenshot `tool-refused`.
  - `escapeAndCancel`: Esc cancels the pipe in progress and keeps the tool;
    Esc again unchecks the action; a click on the start port cancels; a
    right-click cancels; clicking the button turns the tool off.
  - `underTheToolNothingMovesOrSelects`: with the tool on, dragging a part or a
    fixture moves nothing and selects nothing; a palette drop still places a
    part and leaves the tool on.
  - `undoCancelsThePipeInProgress`: place a fixture through the editor, start a
    pipe at its inlet, Ctrl+Z: `pipeStart()` is empty and `pipePreview` hidden.
  - `toolbarFollowsLanguage`: with `pex-16` chosen, switch to Russian: the
    combo shows "Труба PEX 16 (аксиальная гильза)" and keeps `pex-16`; the
    action's text is "Труба".
  - In `tst_canvas::defaultViewIsReadable`, after the `m11()` check, add
    `QVERIFY(PartItem::DesignationPixelSize * canvas->transform().m11() >=
    11);` and save `f07-default-view` too.
- [ ] **Step 2: Stub** the scene's tool functions and an empty toolbar so it
  compiles.
- [ ] **Step 3: Run `tst_piping` and `tst_canvas`:** the new tests and the
  added assertion fail on their assertions.
- [ ] **Step 4: Implement**, after Electricity's wire tool
  (`electricity/src/app/editorscene.cpp`, `pressWireTool` to
  `updateWireOverlays`, and its main window's wire action and Esc action):
  with the tool on, a left press goes to the tool (a port within 14 mm, by
  `portNear`) and nothing else; a right press cancels a pipe in progress, or
  else opens the menu as usual; a move with no button pressed updates the
  ring and the preview line (`QGraphicsView` turns on its viewport's mouse
  tracking, so the scene sees those moves);
  `sync()` cancels a pipe in progress whose start port is gone. A finished
  pipe calls `Editor::addPipe` with the outlet first and selects the new pipe
  (`pipeOn(outlet)`). The hints are the table's. `DesignationPixelSize` 22 and
  `kRiserLabelPixelSize` 25.
- [ ] **Step 5: Run the full suite:** all pass. If `m11()` is under 0.52 with
  the toolbar, stop and ask. Look at `f07-tool-refused` and
  `f07-default-view`.
- [ ] **Step 6: Commit** `F07: the toolbar and the pipe tool`.

### Task 10: The properties panel: a pipe and a fixture

**Files:**
- Modify: `src/app/propertiespanel.h`, `src/app/propertiespanel.cpp`,
  `src/app/mainwindow.cpp` (`pipeSelectionChangedTo` → `showPipe`),
  `translations/*.ts`
- Test: `tests/gui/tst_properties.cpp`, `tests/gui/tst_gate.cpp`

**Interfaces:**
- Consumes: Tasks 4, 6 and 8.
- Produces: `void PropertiesPanel::showPipe(const QString &id); // "" shows the
  placeholder; showing a pipe clears the part or joint`; `showPart` shows a
  fixture for a fixture id.
  - A pipe: `pipeTitle` "Pipe"; `pipeEnds` "<section designation> outlet
    <n> → <fixture name>, cold|hot"; `pipeSystemCombo` (the catalog's pipes by
    translated name, data the id); `pipeLengthSpin` (`MinPipeLength` to
    `MaxPipeLength`, step 0.1, one decimal, suffix " m"); `pipeFittings` "End
    fittings: <outlet end>, <inlet end>" by catalog name.
  - A fixture: the picture and `propertiesName` with its name (the translated
    type name, then `fixtureNumber` when it isn't 0); `fixtureInlets` one line
    per inlet in catalog order, "Hot: <section> outlet <n>, <pipe name>, <length
    with one decimal> m" or "Hot: no pipe".
  - The combo commits on `activated`, the spin box on `editingFinished`; each
    refreshes after, so a refused or unchanged value goes back to the model's.

- [ ] **Step 1: Write the failing tests** in `tst_properties` (the ordinary
  unit with its nine pipes, built through the model; the canvas clicked to
  select):
  - `showsAPipe`: the kitchen mixer's cold pipe shows "Pipe", "M1 outlet 1 →
    Kitchen mixer, cold", the combo at "PPR pipe 20 (welded)", the spin box at
    8.0, and "End fittings: PPR 20 × ½″ F, PPR 20 × ½″ M".
  - `changesThePipesSystemAndLength`: `chooseComboItem` "PEX pipe 16 (axial
    sleeve)" changes the model and the fittings line; typing 5 in the spin box
    and Enter sets 5.0 m; Ctrl+Z twice puts both back and the panel follows.
  - `showsAFixture`: the washbasin mixer shows "Washbasin mixer" and its two
    inlets' lines; with a second washbasin mixer placed right of it, it shows
    "Washbasin mixer 1"; an unpiped toilet shows "Cold: no pipe".
  - `pipePanelFollowsLanguage`: switched to Russian, the pipe's panel shows
    "Труба", "M1, выход 1 → Смеситель для кухни, холодная" and the Russian
    pipe name.
  - `panelClearsWhenItsPipeGoes`: the pipe shown, its fixture removed through
    the editor: the placeholder shows.
  - Screenshots `panel-pipe`, `panel-fixture`, `panel-ru`.
- [ ] **Step 2: Add `refusedPipeEditPutsThePanelBack` to `tst_gate`:** a gate
  refusing `EditPipe`; choosing PEX in the combo and typing 5 in the spin box
  change nothing, the combo and the spin box show the model's values again,
  and the status bar shows the gate's text.
- [ ] **Step 3: Stub** `showPipe` and the new widgets so it compiles.
- [ ] **Step 4: Run `tst_properties` and `tst_gate`:** the new tests fail on
  their assertions.
- [ ] **Step 5: Implement** and translate (the table).
- [ ] **Step 6: Run the full suite:** all pass. Look at the three screenshots.
- [ ] **Step 7: Commit** `F07: the panel shows a pipe and a fixture`.

### Task 11: Acceptance: the scenario, ADR 0022, the roadmap, smoke test and gates

**Files:**
- Create: `docs/adr/0022-pipes-and-fixtures.md`
- Modify: `docs/adr/README.md`, `docs/roadmap.md`
- Test: `tests/gui/tst_piping.cpp`

- [ ] **Step 1: Write `tst_piping::scenario`,** the design's seven steps,
  driven by the UI: the manifolds built through the editor (cold: two
  `manifold-3` and a cap; hot: one and a cap; a ball valve on each line is
  enough above them); the mixer and the machine dropped from the palette;
  the Pipe button, clicks on ports, Esc, a click on a pipe, the panel's combo
  and spin box, Delete and Ctrl+Z on the canvas, a drag of the mixer along
  the floor. Assert each step in the model as the design says (three pipes,
  `ppr-20`, 8, 8 and 3 m; the refused port changes nothing; PEX 16 and 5 m and
  their end fittings; two pipes, then three with PEX and 5 m back; the routes'
  ends at the mixer's new inlets). Screenshots `scenario-1-fixtures` to
  `scenario-7-moved`, and `all-six-dark`, `all-six-light` with the ordinary
  unit.
- [ ] **Step 2: Run it.** It should pass on the code of Tasks 1–10. If it
  fails, the code is wrong: find the cause with
  superpowers:systematic-debugging and fix the code, not the test.
- [ ] **Step 3: Write ADR 0022, "Pipes and fixtures",** in the template's form
  (Context, Decision, Rejected alternatives, Consequences), standing on its
  own: fixtures on the floor by x, sharing it with sensors, nothing
  overlapping, a drop anywhere landing on the floor; the floor's new values
  and the frame with fixtures; names instead of designations; pipes stored by
  their two ends, with what ends them (deleting the fixture or the section)
  and what keeps them (moves); colour by the outlet's line; routes computed
  after each change, never stored, by the ported router (its rules, the
  drawing order not mattering, side by side as a target and never a reason to
  refuse, staying above the floor); end fittings by rule with the catalog
  test; `pipeLength` as catalog data with the practice values and no norm;
  the new user actions and commands; the fixture MIME type; the toolbar and
  its cost to the default view (0.52 px per mm, labels 22 and 25). Rejected:
  fixtures anywhere around the cabinet; a fixed-shape route; stored, editable
  routes; the pipe controls in the Components dock. It amends ADRs 0013,
  0015, 0016, 0017, 0018, 0019 and 0020, as the design lists. Add its row to
  `docs/adr/README.md`, and "amended by 0022" to those rows' status.
- [ ] **Step 4: Update the roadmap's F07 entry** with its design and plan
  links, as F06's has.
- [ ] **Step 5: Smoke-test the real binary:** `cmake --build build` then
  `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3;
  import -window root build/screenshots/app-f07.png; kill $!'`. Look at it:
  the toolbar with the Pipe button and the system combo, the board and the
  lower floor. With `xdotool` in the same session, drag the kitchen mixer row
  onto the canvas and check a second screenshot `app-f07-fixture.png`.
- [ ] **Step 6: Run the gates:** `scripts/quality_gates.sh`,
  `grep -rnP '(?<!\w)u""(?!_s)' src tests` (prints nothing), and the full
  `ctest --test-dir build --output-on-failure`. All green. Look at every
  `f07-*` screenshot once more.
- [ ] **Step 7: Commit** `F07: scenario test, ADR 0022; mark F07 done`, with
  the roadmap's F07 status set to ☑.
