# F18 Unit Schematic Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** View → Unit schematic opens a window with the unit drawn from riser to fixtures in
ГОСТ-style symbols, the seven design warnings listed above it and marked on it, and Save as PDF… /
Save as PNG… for one A4 page.

**Architecture:**
- **Core:** the catalog gains a `symbol` per part type, and `schematic.{h,cpp}` works out the
  warnings from the design. The trace is the project's own ordered lists, so it needs no
  structure of its own.
- **App:**
  - `schematictext` words everything.
  - `SchematicDrawing` lays the schematic out in millimetres and paints it with one `QPainter`
    routine, which the window and the page share.
  - `SchematicPrint` puts it on the A4 page through F17's writers.
  - `SchematicWindow` shows it, and `MainWindow` opens it from the View menu.

**Order:** 1 core: symbols and warnings; 2 texts; 3 drawing; 4 page; 5 window and menu; 6
scenario, ADR, roadmap, gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Widgets, Svg, PrintSupport), Qt Test
offscreen, CTest, Ninja; `build/`.

**Spec:** `docs/superpowers/specs/2026-12-24-f18-unit-schematic-design.md`. Read it first. Its
"What it shows", "The warnings", "In the app", "The page" and "Scenario test" are the
requirements; this plan doesn't repeat them all. Also read ADRs 0013, 0015, 0016, 0022, 0035 and
0036. The port sources are git-ignored; read them before writing, and never copy a file whole:
- `electricity/src/app/diagramdrawing.{h,cpp}`: the mm layout, the label measuring at a reference
  dpi, the single paint routine;
- `electricity/src/app/diagrampanel.{h,cpp}`: the fitted view and the exports;
- `electricity/src/app/diagramprint.{h,cpp}`: the page at `min(1, fit)`;
- `electricity/src/app/diagramtext.{h,cpp}`;
- `electricity/tests/gui/tst_diagram.cpp`: `overlappingLabels`, `labelOutside`,
  `labelsKeepTheirLinesAtAnyScale`, the export tests.

`electricity/src/core/diagram*.cpp` trace a wiring graph. Read them only for the shape of a
warning struct; nothing of the walk ports.

**Branch:** `f18-unit-schematic`, which already exists, with the design at f8d90dc. Commit this
plan there first.

## Global Constraints

- **Layers (ADR 0006).**
  - `src/core/schematic.*` and the catalog change use Qt Core only.
  - Everything that draws, words or shows is in `hydrobench_lib`.
- **Design only.** Nothing in F18 reads `Simulation`. Valves count as open, and broken parts,
  leaks and the pump play no part.
- **TDD (CLAUDE.md).**
  - Write the test first and see it fail *on its assertion*. A compile error is not red, so a new
    function first gets a stub that returns an empty value.
  - Fix the code, never the test.
- **Existing tests.** None is expected to change. Moving `fixturesLeftToRight` into the core
  (Task 1) must leave `tst_printout` compiling and passing as it is. If any existing test fails,
  stop and report it with the reason; the owner decides.
- **MSVC (`docs/windows-ci.md`).**
  - Write literals as `u"…"_s` or `QStringLiteral`.
  - `grep -rnP '(?<!\w)u""(?!_s)' src tests` must print nothing.
  - Never split a `u"…"_s` literal over two lines; hoist a long one into a named `QString`.
  - No local may hide a member, and every path of a helper returns.
  - Test file names contain none of `< > : " | ? *`.
  - Type into a file dialog only once its name field has the focus (`typeInFileDialog`).
  - A Windows-only skip is written `#ifdef Q_OS_WIN QSKIP(…); #else … #endif`, so no code follows
    the `QSKIP`.
- **Style.**
  - New files get the SPDX header.
  - Run `clang-format -i` on every changed C++ file in each task, then
    `clang-format --dry-run --Werror` on them.
  - Comments only where the logic isn't obvious.
- **Translations.** Every new text gets ru, kk and en in the task that adds it. Run
  `cmake --build build --target update_translations`, fill in
  `translations/hydrobench_{ru,kk,en}.ts`, and keep `translations_complete` green. Use these
  words. `%1` is a designation, a line name or a fixture name, and `%2` is a list of numbers.

  | Context | en | ru | kk |
  |---|---|---|---|
  | Schematic | Cold riser | Холодный стояк | Суық су тік құбыры |
  | Schematic | Hot riser | Горячий стояк | Ыстық су тік құбыры |
  | Schematic | Cold line | Холодная линия | Суық желі |
  | Schematic | Hot line | Горячая линия | Ыстық желі |
  | Schematic | %1: no strainer before the meter | %1: перед счётчиком нет фильтра | %1: есептегіштің алдында сүзгі жоқ |
  | Schematic | %1: no check valve after the meter | %1: после счётчика нет обратного клапана | %1: есептегіштен кейін кері клапан жоқ |
  | Schematic | %1: fitted against the flow | %1: установлен против потока | %1: ағысқа қарсы орнатылған |
  | Schematic | %1: no pressure reducer | %1: нет редуктора давления | %1: қысым редукторы жоқ |
  | Schematic | %1: no feed | %1: нет подводки | %1: құбыр жалғанбаған |
  | Schematic | %1: no hot feed | %1: нет подводки горячей воды | %1: ыстық су құбыры жалғанбаған |
  | Schematic | %1: no cold feed | %1: нет подводки холодной воды | %1: суық су құбыры жалғанбаған |
  | Schematic | %1: no check valve; water can flow back into the riser through fixtures %2 | %1: нет обратного клапана; вода может уйти обратно в стояк через приборы %2 | %1: кері клапан жоқ; су %2 құралдары арқылы тік құбырға кері ағуы мүмкін |
  | Schematic | %1: fed from the hot line | %1: подключён к горячей линии | %1: ыстық желіге жалғанған |
  | Schematic | %1: fed from the cold line | %1: подключён к холодной линии | %1: суық желіге жалғанған |
  | Schematic | %1: hot inlet fed from the cold line | %1: горячий вход подключён к холодной линии | %1: ыстық кірісі суық желіге жалғанған |
  | Schematic | %1: cold inlet fed from the hot line | %1: холодный вход подключён к горячей линии | %1: суық кірісі ыстық желіге жалғанған |
  | Schematic | No warnings | Замечаний нет | Ескертулер жоқ |
  | SchematicWindow | Unit schematic | Схема узла | Торап сызбасы |
  | SchematicWindow | Save as PDF… | Сохранить в PDF… | PDF ретінде сақтау… |
  | SchematicWindow | Save as PNG… | Сохранить в PNG… | PNG ретінде сақтау… |
  | SchematicWindow | Save as PDF | Сохранить в PDF | PDF ретінде сақтау |
  | SchematicWindow | Save as PNG | Сохранить в PNG | PNG ретінде сақтау |
  | SchematicWindow | %1 - schematic | %1 - схема | %1 - сызба |
  | SchematicWindow | PDF files (*.pdf) | Файлы PDF (*.pdf) | PDF файлдары (*.pdf) |
  | SchematicWindow | PNG images (*.png) | Изображения PNG (*.png) | PNG суреттері (*.png) |
  | SchematicWindow | Untitled | Без имени | Атаусыз |
  | SchematicWindow | Can't save %1: %2 | Не удалось сохранить %1: %2 | %1 сақталмады: %2 |
  | MainWindow | Unit schematic | Схема узла | Торап сызбасы |

  The catalog's names are already translated in context `Catalog`. Fixture numbers are joined
  with ", ", and a fixture is named `"%1 (%2)"` (name, number). That format isn't translated.
- **Tests.**
  - Core: `tests/core/tst_schematic.cpp`, class `TestSchematic`, registered with
    `add_core_test(tst_schematic core/tst_schematic.cpp)`.
  - App without the window: `tests/gui/tst_schematicdrawing.cpp`, class `TestSchematicDrawing`,
    registered with `add_gui_test(tst_schematicdrawing gui/tst_schematicdrawing.cpp gui/testsettings.cpp)`
    and `target_include_directories(tst_schematicdrawing PRIVATE core)`.
  - The window and the scenario: `tests/gui/tst_schematicgui.cpp`, class `TestSchematicGui`,
    registered with
    `add_gui_test(tst_schematicgui gui/tst_schematicgui.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)`
    and `target_include_directories(tst_schematicgui PRIVATE core)`.
  - The unit is `tutorialUnit()` (`tests/core/tutorialunit.h`) copied into a test-owned `Project`
    with `replace()`. Find parts with `partNamed()` and fixtures with `fixtureOf()`.
  - GUI tests use `useTemporarySettings()` in `initTestCase`, and `clearSettings()`,
    `installLanguage(Language::English)` and `Theme::apply(Theme::Mode::Dark)` in `init`. Copy
    `onModal<T>`, `typeInFileDialog` and `chooseFromMenu` from `tst_partslistgui.cpp` into the
    file's anonymous namespace.
  - Screenshots go through `saveScreenshot(widget, u"f18"_s, u"<step>"_s)`. A page image goes in
    a `QLabel` first. Open each one and look at it.
- **Shells.** Run commands in the foreground with a timeout. No `pgrep -f` loops. Stop every
  shell you started, by PID. Commands:
  - `cmake --build build`
  - `ctest --test-dir build --output-on-failure -R '^tst_schematic'`
- **Commits.** Commit by path: `git add -- <paths> && git commit -m "<msg>" -- <paths>`, ending
  with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never push. Never edit
  `CLAUDE.md`.

## Review Focus

1. **A crowded unit:** both lines full to the board's bottom, 4-outlet sections, every outlet
   piped, eight or more fixtures. No labels overlap, every route stays apart from the others, and
   the page is still one A4. Covered by Task 3 `crowdedUnitDoesntOverlap` and Task 4
   `crowdedUnitFitsOnePage`.
2. **Odd but buildable designs:** a manifold on a line with no parts, a line with parts and no
   manifold, an empty line, a fixture with no pipes, a fixture piped to the wrong line. They draw
   without overlap and inside `size()`, and only the rules' warnings appear. Covered by Task 1
   `oddUnits` and Task 3 `oddUnitsDraw`.
3. **Kazakh and Russian texts,** longer than English. Labels still don't overlap, and many
   warnings wrap above the drawing without running into it, in the window and on the page.
   Covered by Task 3 `labelsDontOverlapAndFit` (all three languages) and Task 4
   `manyWarningsWrapAboveTheDrawing`.
4. **New and Open while the window shows:** it follows the replaced project at once, with no
   stale ids or marks. Covered by Task 5 `followsNewAndOpen`.
5. **The light theme:** the window repaints in the light ink and warning colour, and the page is
   the same image in both themes. Covered by Task 5 `followsTheTheme` and Task 4
   `pageIsTheSameInBothThemes`.

---

### Task 1: Core: part symbols and the warnings

**Files:**
- Modify:
  - `src/core/catalog.{h,cpp}`
  - `resources/catalog/parts.json`
  - `src/core/project.{h,cpp}` (gains `fixturesLeftToRight`)
  - `src/app/objectlabel.{h,cpp}` (loses it)
  - `src/core/CMakeLists.txt`
  - `tests/core/tst_catalog.cpp` (new test functions only)
  - `tests/CMakeLists.txt`
- Create `src/core/schematic.{h,cpp}` and `tests/core/tst_schematic.cpp`.

**Interfaces (produces):**
```cpp
// catalog.h
// How the unit schematic draws a part (ADR 0037); None: a plain labelled box.
enum class Symbol : std::uint8_t {
    None, BallValve, MotorizedValve, CheckValve, Strainer, Meter, Spacer, Reducer, Gauge,
    Arrestor, Tee, Manifold, Cap, AirVent, Plug
};
// in PartType:
    Symbol symbol = Symbol::None; // parts.json "symbol"

// project.h, moved unchanged from objectlabel.h
// Placed fixtures' ids by floor x, left to right (fixtures never overlap there).
[[nodiscard]] QStringList fixturesLeftToRight(const Project &project);

// schematic.h
struct SchematicWarning
{
    enum class Kind : std::uint8_t {
        NoStrainer, NoCheckValve, Reversed, NoReducer, NoFeed, Backflow, CrossedFeed
    };
    Kind kind = Kind::NoFeed;
    // the meter (NoStrainer, NoCheckValve), the part (Reversed), riserId(line) (NoReducer,
    // Backflow), the fixture (NoFeed, CrossedFeed)
    QString object;
    // NoFeed: the empty inlet, "" when none of the fixture's inlets has a pipe; CrossedFeed: the
    // inlet fed from the other line
    QString port{};
    QStringList fixtures{}; // Backflow: the fixtures fed from both lines, left to right
    friend bool operator==(const SchematicWarning &, const SchematicWarning &) = default;
};
// The design's mistakes (ADR 0037), in the drawing's order. The water plays no part.
[[nodiscard]] QList<SchematicWarning> schematicWarnings(const Project &project);
```

**The `symbol` key:**
- Its values in `parts.json` are `ball-valve`, `motorized-valve`, `check-valve`, `strainer`,
  `meter`, `spacer`, `reducer`, `gauge`, `arrestor`, `tee`, `manifold`, `cap`, `air-vent` and
  `plug`.
- It is optional, so the test catalogs in `tst_catalog` stay valid.
- An unknown value is the error `"%1: symbol is unknown"`.
- The embedded catalog maps:
  - ball-valve and ball-valve-union → BallValve;
  - motorized-valve → MotorizedValve; check-valve → CheckValve; y-strainer → Strainer;
    meter → Meter; meter-spacer → Spacer; reducer → Reducer;
  - gauge-6, gauge-10 and gauge-16 → Gauge;
  - arrestor → Arrestor; tee → Tee;
  - manifold-2, manifold-3 and manifold-4 → Manifold;
  - manifold-cap → Cap; air-vent → AirVent;
  - plug-1-2 and plug-1-4 → Plug;
  - leak-controller and floor-sensor have no key.

**The rules** are the spec's table, "The warnings", with these terms:
- **A meter** is a part with `counts`. **A strainer** is a part with `Mesh::Cleanable`. **A check
  valve** is a part with `oneWay`. **A reducer** is a part whose type has a `setPoint`.
- **Above** and **below** mean the line's parts list (`lineParts`). Only line parts count; side
  parts and the manifold never do.
- **Reversed** means `type->directional && part.flipped`.
- **A check valve fitted with the flow** is one that is not flipped.
- **A line "has anything on it"** when its line parts or its manifold are non-empty.
- **A pipe's line** is `Project::pipeLine`.
- **A fixture is fed from both lines** when it has a pipe from each line.
- **Order:**
  - cold line parts top to bottom, then `riserId(Cold)`'s warnings;
  - the hot line's parts, then `riserId(Hot)`'s;
  - then fixtures in `fixturesLeftToRight` order;
  - on one object, in `Kind` order;
  - a mixer's two inlets in catalog port order (hot, then cold).

- [ ] **Step 1: Write the failing tests.**
  - In `tst_catalog`, new functions only:
    - `loadsSymbol`: the minimal valid catalog with `"symbol": "gauge"` added to a part gives
      `Symbol::Gauge`, and without the key `Symbol::None`.
    - `rejectsUnknownSymbol`: `"symbol": "kettle"` gives an error containing `symbol`.
    - `symbolDataMatchesSpec`: every embedded part has the mapping above.
  - In `tst_schematic`, every bullet below starts from a fresh copy of the tutorial unit
    ("instead" means a fresh copy, not the previous bullet's result):
    - `tutorialUnitHasNoWarnings`: the list is empty.
    - `noStrainer`:
      - remove F1: exactly `{NoStrainer, WM1}`;
      - put F1 back by moving it below WM1 instead: the same;
      - flip F1 where it was: exactly `{Reversed, F1}`.
    - `noCheckValve`:
      - remove CV1: exactly `{NoCheckValve, WM1}`, then `{Backflow, cold riser, fixtures = the
        kitchen, washbasin and bath mixers}`;
      - move CV1 above WM1 instead: `{NoCheckValve, WM1}` only;
      - flip CV1 where it was: `{NoCheckValve, WM1}`, `{Reversed, CV1}`, `{Backflow, cold
        riser, …}`, in that order.
    - `reversed`: flip WM2, then PRV1. Exactly `{Reversed, PRV1}`, `{Reversed, WM2}`: cold
      first.
    - `noReducer`: remove PRV2. Exactly `{NoReducer, hot riser}`, and the gauge on its side
      gives none. An empty project gives none. A project with only a `manifold-3` on the cold
      line gives `{NoReducer, cold riser}` only.
    - `noFeed`:
      - remove the toilet cistern's pipe: exactly `{NoFeed, toilet, ""}`;
      - instead remove the kitchen mixer's hot pipe: `{NoFeed, kitchen mixer, "hot"}` only;
      - remove both of its pipes: `{NoFeed, kitchen mixer, ""}`;
      - a newly added bath mixer with no pipes gives `{NoFeed, it, ""}`.
    - `backflow`:
      - remove CV2: `{NoCheckValve, WM2}`, `{Backflow, hot riser, the three mixers}`;
      - remove CV2 and the three mixers' hot pipes: no Backflow;
      - move CV2 above WM2 instead: `{NoCheckValve, WM2}` only;
      - remove CV1 and CV2: both lines' NoCheckValve and Backflow, cold line first.
    - `crossedFeed`:
      - remove the kitchen mixer's two pipes, then pipe cold section 1 outlet 1 to its hot
        inlet and hot outlet 1 to its cold inlet. Exactly `{CrossedFeed, kitchen mixer,
        "hot"}`, `{CrossedFeed, kitchen mixer, "cold"}`, with no Backflow;
      - in a fresh copy, remove the washbasin mixer's hot pipe and the toilet's pipe, then pipe
        hot outlet 2 to the toilet. Exactly `{NoFeed, washbasin mixer, "hot"}`,
        `{CrossedFeed, toilet, "cold"}`.
    - `everyMeterChecked`: add a second meter right below CV1. Exactly `{NoCheckValve, the new
      meter}`: F1 above it still counts.
    - `spacerIsNotAMeter`: on an empty project, a cold line of only a `meter-spacer` and a
      `reducer` gives no warning.
    - `placeOrder`: remove CV1 and PRV2 and the toilet's pipe. Exactly NoCheckValve WM1,
      Backflow cold, NoReducer hot, NoFeed toilet.
    - `oddUnits`:
      - cold line: only a `manifold-2` piped to a washing machine. Exactly `{NoReducer, cold
        riser}`;
      - cold line: a ball valve and a reducer and no manifold. None.
- [ ] **Step 2: Run** `tst_catalog` and `tst_schematic`, and see the new tests fail on
  assertions. Stubs: `schematicWarnings` returns `{}`, and the key isn't read yet.
- [ ] **Step 3: Implement** the key, the `parts.json` values, the move of
  `fixturesLeftToRight` (`objectlabel.h` already includes `core/project.h`), and
  `schematicWarnings`.
- [ ] **Step 4: Run** `tst_catalog`, `tst_schematic`, `tst_printout` and `tst_canvas`; all pass.
- [ ] **Step 5: Commit:** "F18: part symbols and the schematic's warnings".

### Task 2: The texts

**Files:**
- Create `src/app/schematictext.{h,cpp}` and `tests/gui/tst_schematicdrawing.cpp`.
- Modify `src/app/CMakeLists.txt`, `tests/CMakeLists.txt` and the translations.

**Interfaces (produces), `schematictext.h`, all in the current language, context `Schematic`:**
```cpp
[[nodiscard]] QString riserName(Line line); // "Cold riser"
[[nodiscard]] QString lineName(Line line);  // "Cold line"
// The catalog name; with a set point, ", " and pressureText() of the part's own: "Pressure
// reducer, 3.0 bar". "" for an unknown id.
[[nodiscard]] QString partName(const Project &project, const QString &id);
// "Toilet cistern (4)": the catalog name and the 1-based place in fixturesLeftToRight().
[[nodiscard]] QString fixtureName(const Project &project, const QString &id);
[[nodiscard]] QString warningText(const Project &project, const SchematicWarning &warning);
[[nodiscard]] QString noWarningsText(); // "No warnings"
```

How each kind is worded:
- NoStrainer, NoCheckValve and Reversed name the part's designation.
- NoReducer and Backflow name `lineName`. Backflow's `%2` is the fixtures' numbers joined with
  ", ".
- NoFeed and CrossedFeed name `fixtureName`:
  - NoFeed: `""` gives "no feed", `"hot"` "no hot feed", `"cold"` "no cold feed".
  - CrossedFeed on a fixture whose type has no hot port: "fed from the hot line".
  - CrossedFeed on a mixer: "hot inlet fed from the cold line" or "cold inlet fed from the hot
    line".

- [ ] **Step 1: Write the failing tests** in `tst_schematicdrawing`:
  - `warningTexts`: on the tutorial unit with each mistake made as in Task 1, these exact texts:
    - "WM1: no strainer before the meter"
    - "WM1: no check valve after the meter"
    - "CV1: fitted against the flow"
    - "Hot line: no pressure reducer"
    - "Toilet cistern (4): no feed"
    - "Kitchen mixer (1): no hot feed"
    - "Cold line: no check valve; water can flow back into the riser through fixtures 1, 2, 3"
    - "Toilet cistern (4): fed from the hot line"
    - "Kitchen mixer (1): hot inlet fed from the cold line"
    - "Kitchen mixer (1): cold inlet fed from the hot line"
  - `namesAndPartNames`: `riserName`, `lineName` in en; `partName(PRV1)` is "Pressure reducer,
    3.0 bar", and after `updatePart` with set point 2.5 it is "Pressure reducer, 2.5 bar";
    `partName(BV1)` is "Ball valve"; `fixtureName(dishwasher)` is "Dishwasher (6)".
  - `textsInRussianAndKazakh`: the NoCheckValve and NoFeed texts, `partName(PRV1)`
    ("Редуктор давления, 3,0 бар") and `noWarningsText()` in ru and kk, as in the table above.
    Read the catalog names from the `.ts` files; don't invent them.
- [ ] **Step 2: Run** and see them fail on assertions (stubs return "").
- [ ] **Step 3: Implement** them, and add the translations.
- [ ] **Step 4: Run** `tst_schematicdrawing` and `translations_complete`; both pass.
- [ ] **Step 5: Commit:** "F18: the schematic's texts".

### Task 3: The drawing

**Files:**
- Create `src/app/schematicdrawing.{h,cpp}`.
- Modify `src/app/CMakeLists.txt` and `tests/gui/tst_schematicdrawing.cpp`.

**Interfaces (produces), `schematicdrawing.h`:**
```cpp
struct SchematicColors
{
    QColor ink;     // symbols, labels, fixture boxes
    QColor cold;    // the cold line's pipes
    QColor hot;     // the hot line's pipes
    QColor warning; // marks
};
// ink = palette's WindowText, Theme::coldWaterColor(), Theme::hotWaterColor(), Theme::warningColor()
[[nodiscard]] SchematicColors screenColors(const QPalette &palette);
[[nodiscard]] SchematicColors paperColors(); // Qt::black, the same blue and red, #C00000

struct SchematicLabel
{
    QString text;
    QRectF rect; // mm
    bool bold = false;
    QString object{}; // the part, fixture or riserId it names; "" for none
};
struct SchematicSymbol
{
    QString object; // a part's id
    Symbol symbol = Symbol::None;
    QRectF rect;    // mm
    bool reversed = false; // drawn pointing up the line
};
struct SchematicRoute
{
    QString pipe;
    Line line = Line::Cold;  // Project::pipeLine
    QList<QPointF> points;   // mm, from the outlet's end to the inlet; axis-parallel segments
};

// The schematic laid out in mm (ADR 0037), texts made now in the current language. Top to
// bottom: the risers' names, the chains with side parts left and labels right, the manifolds,
// the pipes' lanes, the fixtures. No warning lines: the window and the page list them.
class SchematicDrawing
{
public:
    SchematicDrawing(const Project &project, QList<SchematicWarning> warnings);
    [[nodiscard]] const QList<SchematicWarning> &warnings() const;
    [[nodiscard]] QSizeF size() const; // mm, the bounds of everything drawn
    [[nodiscard]] const QList<SchematicLabel> &labels() const;
    // every line part, side part, manifold section and end; not the controller or sensors
    [[nodiscard]] const QList<SchematicSymbol> &symbols() const;
    [[nodiscard]] const QHash<QString, QRectF> &fixtures() const; // fixture id → box, mm
    [[nodiscard]] const QList<SchematicRoute> &routes() const;
    [[nodiscard]] const QHash<QString, QRectF> &marks() const; // each warned object → mark, mm
    // At scale min(target.width() / size().width(), target.height() / size().height()),
    // top-centred in target, in device coordinates.
    void paint(QPainter &painter, const QRectF &target, const SchematicColors &colors) const;
};
```

**Layout, as the spec's "What it shows" and its sketch:**
- Text is 2.5 mm high. Designations are bold, names regular, each its own label. Measure the
  labels as Electricity's drawing does: the app's font at a reference dpi, labels keep their
  lines at any scale.
- The riser's name is a label whose `object` is `riserId(line)`.
- **The chain:** one symbol per line part on the column's axis, evenly spaced, top to bottom.
  The designation, then `partName()`, sit right of the symbol on its row.
- **A side part:** its symbol is left of its host on the host's row, at the end of a branch. Its
  designation is under it. A tee is a dot with its labels.
- **The manifold:**
  - its sections run left to right, starting right of the axis and below the last part, with
    their outlets hanging down and the designation under each bar;
  - the end comes after the last section, with its designation;
  - a manifold on an empty line hangs from the riser's stub.
- **The hot column** starts right of every cold label, symbol and section.
- **The fixtures:**
  - one box per fixture, in `fixturesLeftToRight` order, all on one row below every route's
    lanes;
  - the number ("1"…) is centred in the box, and the catalog name is under it, wrapped to the
    pitch;
  - a mixer's inlets sit on the box's top edge, hot left of cold; a single inlet is centred.
- **A route** runs from its outlet's end down to a lane of its own, across, and down to its
  inlet. No two routes share a lane or a collinear stretch.
- **A mark:** a frame around each warned object's symbol, fixture box or riser name, in
  `colors.warning`, with a small warning sign.
- **The symbols** are the spec's table. A reversed symbol is turned 180°. `Symbol::None` is a box
  with the designation.

- [ ] **Step 1: Write the failing tests** in `tst_schematicdrawing`. Port Electricity's
  `overlappingLabels` and `labelOutside` helpers. On the tutorial unit:
  - `everyPartHasItsSymbol`:
    - `symbols()` holds every id of `partIds()` except the leak controller and the sensors, each
      once;
    - BV1 is BallValve, MV1 MotorizedValve, F1 Strainer, WM1 Meter, CV1 CheckValve, PRV1 Reducer,
      M1 Manifold and C1 Cap;
    - PG1 and WA1 are Gauge and Arrestor.
  - `chainsRunDown`:
    - each line's line-part symbols have increasing tops in list order, on one axis (equal centre
      x);
    - every hot-line symbol and label lies right of every cold-line symbol and label. A label
      belongs to a line when its `object` is one of that line's parts, sections or end, or its
      riser.
  - `sidePartsHangLeft`: each side part's symbol has its right edge left of its host's left edge,
    and its centre y equals its host's (±0.01).
  - `manifoldRunsRight`:
    - M1's left > the cold axis, and M2's left > M1's right;
    - both tops are below the cold chain's last symbol;
    - C1's left > M2's right.
  - `fixturesInARow`:
    - six boxes with equal tops and increasing lefts, in `fixturesLeftToRight` order;
    - each box's top is below every symbol;
    - the labels "1"…"6" lie inside their boxes, and each name label lies under its box.
  - `routesJoinOutletsToInlets`: nine routes, one per pipe, with axis-parallel segments.
    - Each first point is under its section, within its x range.
    - Each last point is on its fixture box's top edge.
    - For a mixer, the hot route's last x < the cold one's.
    - No two routes share a collinear stretch longer than 0.01 mm.
  - `labelsDontOverlapAndFit`: no two labels intersect, and every label, symbol, box and route
    point lies within `QRectF({0, 0}, size())`; in en, ru and kk.
  - `reversedSymbolIsTurned`: after flipping CV1, its symbol has `reversed`.
  - `warningsMarkTheirObjects`: after removing CV1, `marks()` has exactly WM1's id and
    `riserId(Line::Cold)` as keys, each containing its symbol or riser label.
  - `emptyProjectDrawsTheRisers`: an empty project gives two riser labels, no symbols, fixtures
    or routes, and a non-empty `size()`.
  - `paintsWithinTargetInItsColours`:
    - paint into a white 1000 × 1000 image, target `(100, 100, 800, 800)`, with
      `{black, #0000ff, #ff0000, #ff8000}`;
    - pixels within 40 per channel of the blue and of the red are present (lines are
      antialiased);
    - no non-white pixel lies outside the target;
    - with a warning (CV1 removed), pixels within 40 of the orange are present.
  - `crowdedUnitDoesntOverlap`: add a third cold section and a second hot section, and fixtures
    and pipes until every outlet is piped (at least eight fixtures). Labels don't overlap, and
    routes share no collinear stretch.
  - `oddUnitsDraw`: draw Task 1's `oddUnits` designs and an empty line. No overlaps, and
    everything lies inside `size()`.
- [ ] **Step 2: Run** and see them fail on assertions (the stub lays out nothing).
- [ ] **Step 3: Implement** the layout and `paint`. Paint the shapes in mm under one scale, and
  the labels as Electricity does.
- [ ] **Step 4: Run** `tst_schematicdrawing`; all pass. Paint the tutorial unit into a PNG under
  `build/screenshots/f18-drawing.png` from a test, and look at it.
- [ ] **Step 5: Commit:** "F18: the schematic's drawing".

### Task 4: The page

**Files:**
- Create `src/app/schematicprint.{h,cpp}`.
- Modify `src/app/CMakeLists.txt` and `tests/gui/tst_schematicdrawing.cpp`.

**Interfaces:**
- Consumes, from `cabinetprint.h`: `titleBlockLines`, `titleBlockSize`, `paintTitleBlock`,
  `layoutPage`, `writeA4Pdf` and `writeA4Png`.
- Produces, in `schematicprint.h`:
```cpp
// The schematic on one A4 page (ADR 0037): the warning lines at 9 pt at the top, the drawing in
// paperColors() at min(1, fit) under them, F17's title block in the lower-right corner.
class SchematicPrint
{
public:
    SchematicPrint(const Project &project, const QString &projectName, QDate date);
    [[nodiscard]] const SchematicDrawing &drawing() const;
    [[nodiscard]] QStringList warningLines() const; // the warnings' texts, or {noWarningsText()}
    struct Layout
    {
        QRectF warnings, drawing, titleBlock; // device units, in printable's coordinates
    };
    [[nodiscard]] Layout layout(const QPaintDevice &device, const QRectF &printable) const;
    // Whichever gives the drawing the larger scale on A4 with 15 mm margins; portrait on a tie.
    [[nodiscard]] QPageLayout::Orientation orientation() const;
    void paint(QPainter &painter, const QRectF &printable);
    [[nodiscard]] QString writePdf(const QString &path); // "" on success, else the reason
    [[nodiscard]] QString writePng(const QString &path);
};
```

**The layout:**
- The warning lines are word-wrapped to the printable width. A 3 mm gap follows them.
- `layoutPage(rest, drawing size, 0, title block, 5 mm)` lays out the rest.
- The drawing rect shrinks to true size when it would be larger, keeping its top and centre, as
  `DiagramPrint::paint` does.

- [ ] **Step 1: Write the failing tests:**
  - `tutorialUnitPrintsPortrait`: `orientation()` is Portrait.
  - `pngIsA4WhiteCorner`: `writePng` gives a 1654 × 2339 image with a white top-left pixel, and
    some non-white pixel inside the drawing's rect.
  - `pdfIsA4`: `writePdf` gives a file starting with `%PDF` whose page is 595 × 842 pt. Check it
    as `tst_printout` does.
  - `warningsSitAboveTheDrawing`:
    - with CV1 removed, `warningLines()` is the two texts, and `layout()` puts `warnings` above
      `drawing` without overlap, with `titleBlock` in the lower-right corner;
    - with no mistakes it is `{"No warnings"}`.
  - `drawingNeverAboveTrueSize`: for a project with one ball valve, the drawing rect's width is
    at most `drawing().size().width()` × device units per mm.
  - `manyWarningsWrapAboveTheDrawing`:
    - in kk, remove CV1, CV2, PRV1, PRV2 and every pipe;
    - the warnings rect is taller than one line per warning, and the three rects don't overlap;
    - everything lies inside the printable rect.
  - `crowdedUnitFitsOnePage`: Task 3's crowded unit gives the three rects inside the printable
    rect, without overlap.
  - `pageIsTheSameInBothThemes`: the PNG written in the dark theme equals the one written after
    `Theme::apply(Theme::Mode::Light)`.
  - `writeFailureReturnsError`: a path in a missing folder returns a non-empty reason and writes
    nothing.
- [ ] **Step 2: Run** and see them fail on assertions (stubs return empty).
- [ ] **Step 3: Implement** it.
- [ ] **Step 4: Run** `tst_schematicdrawing` and `tst_printout`; both pass. Save the tutorial
  unit's page with a warning as a screenshot, and look at it.
- [ ] **Step 5: Commit:** "F18: the schematic on an A4 page".

### Task 5: The window and View → Unit schematic

**Files:**
- Create `src/app/schematicwindow.{h,cpp}` and `tests/gui/tst_schematicgui.cpp`.
- Modify `src/app/mainwindow.{h,cpp}`, `src/app/CMakeLists.txt`, `tests/CMakeLists.txt` and the
  translations.

**Interfaces (produces), `schematicwindow.h`:**
```cpp
// The Unit schematic window (ADR 0037): Save as PDF… and Save as PNG…, the warnings, the drawing
// fitted at most twice its true size. A top-level window owned by the main window; follows every
// project change, the language and the theme.
class SchematicWindow : public QWidget
{
    Q_OBJECT
public:
    explicit SchematicWindow(const Project &project, QWidget *parent = nullptr);
    void setProjectName(const QString &name); // "" while untitled
    [[nodiscard]] const SchematicDrawing &drawing() const;
    bool savePdf(const QString &path); // false: exportErrorBox was shown
    bool savePng(const QString &path);

protected:
    void changeEvent(QEvent *event) override; // LanguageChange, PaletteChange
};
```

**What it holds:**
- **Object names:**
  - `schematicWindow`; its buttons `schematicPdfButton` and `schematicPngButton`;
  - the warnings `QLabel` `schematicWarnings`, its lines joined by "\n", each starting with "⚠ ";
  - the view `schematicView`;
  - the dialogs `exportSchematicPdfDialog` and `exportSchematicPngDialog`;
  - the error box `exportErrorBox`.
- **The window:**
  - It is a `QWidget` with `Qt::Window`, parented to the main window. Title: "Unit schematic".
  - It opens at `QSize(700, 800)`, bounded to 90 % of its screen's available size.
- **The warnings label** shows the warnings in `Theme::warningColor()`, or "No warnings" in the
  palette's text colour.
- **The exports** follow `PartsListPanel::chooseAndSave`, `showError` and `exportName`:
  - the suggested name is `tr("%1 - schematic")`, in `Settings::savedFileFolder()`;
  - the filters are "PDF files (*.pdf)" and "PNG images (*.png)";
  - a name without its suffix goes through `withSuffix`, and a successful save remembers the
    folder.
- **It follows** `Project::changed`.

**In `MainWindow`:**
- `m_schematicAction`, object name `schematicAction`, is checkable and goes right after
  `partsListAction` in the View menu. Its text is "Unit schematic".
- Toggled on, it shows, raises and activates the window. Toggled off, it hides it.
- The window's `QEvent::Close` unticks it, in the existing `eventFilter`.
- `setFilePath` also calls `m_schematic->setProjectName`.
- It is not a `UserAction` and the tutorial isn't told.

- [ ] **Step 1: Write the failing tests:**
  - `viewMenuOpensTheWindow`: before opening, the window is hidden.
    - `chooseFromMenu(viewMenu, schematicAction)` shows it, with the title "Unit schematic".
    - `close()` on the window unticks the action and hides it.
    - Ticking again shows it. Unticking hides it.
  - `showsNoWarningsForTheTutorialUnit`: with the tutorial unit loaded, the label reads
    "No warnings", and `drawing().symbols()` isn't empty.
  - `followsEditsAndUndo`: select CV1 on the canvas and press Delete. The label lists the two
    warnings, and `drawing().marks()` has WM1. Ctrl+Z gives "No warnings".
  - `followsNewAndOpen`:
    - File → New: no symbols and no marks;
    - File → Open of a saved tutorial unit: the symbols come back;
    - no mark names an id the project lacks.
  - `followsTheLanguage`: Language → Русский retitles the window "Схема узла", and the label
    reads "Замечаний нет".
  - `followsTheTheme`: with a warning showing, `Theme::apply(Light)` changes the label's colour
    to the light `Theme::warningColor()`, and the view's grab differs from before.
  - `exportPdfByDialog` and `exportPngByDialog`: click the button, and `typeInFileDialog` a name
    in a temporary folder.
    - The file is written: `%PDF`, or 1654 × 2339.
    - The undo stack's index and the unsaved mark are unchanged.
    - The folder is remembered.
  - `suggestsTheProjectName`: untitled offers "Untitled - schematic.pdf". After Save As "Flat
    12", it offers "Flat 12 - schematic.pdf".
  - `failedExportShowsMessage`: a name in a missing folder shows `exportErrorBox`, whose text
    starts with "Can't save", and writes nothing.
  - `worksDuringTutorial`: start the tutorial as `tst_printout` does. Opening the window and a
    PNG export work, and the tutorial's page is unchanged.
- [ ] **Step 2: Run** and see them fail on assertions. Stub: the action exists but does nothing.
- [ ] **Step 3: Implement** the window and the main window's part, and add the translations.
- [ ] **Step 4: Run** `tst_schematicgui`, `tst_partslistgui`, `tst_resultsgui`, `tst_files` and
  `translations_complete`; all pass.
- [ ] **Step 5: Commit:** "F18: the Unit schematic window".

### Task 6: Scenario, ADR 0037, roadmap and gates

**Files:**
- Modify `tests/gui/tst_schematicgui.cpp`, `docs/adr/README.md`, `docs/roadmap.md`.
- Create `docs/adr/0037-unit-schematic.md`.

- [ ] **Step 1: Write `scenarioTutorialUnit`**, the spec's "Scenario test" steps 1–7, with real
  clicks and keys. Take screenshots:
  - `window-clean` and `window-cv1-removed`;
  - `window-no-feed`;
  - `page-en`, `page-ru` and `page-kk` (each with CV1 removed);
  - `window-ru` and `window-kk`.

  To delete the toilet's pipe, click its route on the canvas, as `tst_piping` selects a pipe,
  then press Delete.
- [ ] **Step 2: Run** it. It should pass on the first run, since Tasks 1–5 built the parts. If it
  doesn't, find which task's behaviour is wrong, write a failing test in that task's file, and
  fix the code.
- [ ] **Step 3: Look at every screenshot.**
  - Both chains, side parts on the left, labels readable, six numbered fixtures, blue and red
    routes, the marks on WM1 and the cold riser.
  - The page black on white, with the title block, in each language.

  Fix anything wrong test-first.
- [ ] **Step 4: Write ADR 0037** from `docs/adr/0000-template.md`. Record:
  - the trace as the project's lists, and the warnings as core data;
  - the seven rules as Task 1 states them, with the overlap of 2 and 6;
  - the catalog's `symbol` key, amending 0013;
  - the window instead of a dock, and why;
  - one painter routine in mm;
  - the page layout and orientation;
  - not tutorial actions.

  It lists the rejected alternatives from the spec's "Approaches considered". Add its row to
  `docs/adr/README.md`, and add 0037 to 0013's "amended by".
- [ ] **Step 5: Update the roadmap:**
  - F18 becomes ☑, with links to the design, this plan and ADR 0037;
  - "Ports" notes that `diagramwalk.*` was dropped;
  - the scenario names the window instead of the tab.
- [ ] **Step 6: Run the full suite and the gates:**
  - `ctest --test-dir build --output-on-failure` and `scripts/quality_gates.sh`, in the foreground
    with a 600000 ms timeout. Both are green.
  - `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
- [ ] **Step 7: Smoke-test the binary.** Run
  `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3; xdotool …; import -window root build/screenshots/f18-app.png; kill $!'`.
  Use xdotool to open View → Unit schematic, and look at the screenshot. On a crash, get a
  backtrace with `gdb -batch -ex run -ex bt --args ./build/hydrobench`.
- [ ] **Step 8: Commit:** "F18: the scenario, ADR 0037 and the roadmap".
