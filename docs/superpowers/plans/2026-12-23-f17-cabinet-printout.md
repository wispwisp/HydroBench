# F17 Cabinet Printout Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** File → Export cabinet picture… (PDF or PNG) and File → Print… put the design on one
A4 page: the cabinet drawn for paper, fixtures numbered, reducers' set points, a fixtures-and-pipes
table and a title block.

**Architecture:**
- **Print look:** `EditorScene` gets `SceneLook::Print`. It never reads the simulation, prints black
  on white, and adds a number under each fixture and the set point under each reducer.
- **The page:** `cabinetprint.{h,cpp}` holds the table rows, the table and title block painting,
  the page layout, the PDF, PNG and printer writers, and `CabinetPrint`. `CabinetPrint` owns a
  throwaway print scene of the live project, with its own undo stack, editor and simulation.
- **The window:** two File menu actions call it.

**Order:** 1 the print look; 2 the table and the title block; 3 the page and its writers; 4 the
File menu; 5 scenario, ADR, roadmap and gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Widgets, Svg, PrintSupport), Qt Test
offscreen, CTest, Ninja; `build/`.

**Spec:** `docs/superpowers/specs/2026-12-23-f17-cabinet-printout-design.md`. Read it first. Its
"The page", "Commands", "Existing tests that change" and "Scenario test" are the requirements, and
this plan doesn't repeat them all. Also read ADRs 0012, 0016, 0022, 0024 and 0026. The port
sources are git-ignored; read them before writing, and never copy a file whole:
- `electricity/src/app/panelprint.{h,cpp}`;
- `electricity/src/app/editorscene.cpp` (`SceneLook::Print`);
- `electricity/src/app/mainwindow.cpp` (`chooseAndExportPicture`, `exportPanelPicture`,
  `printPanel`);
- `electricity/tests/gui/tst_printout.cpp`.

**Branch:** `f17-cabinet-printout`, which already exists, with the design at 5977fb0. Commit this
plan there first.

## Global Constraints

- **Layers (ADR 0006).** All of F17 is drawing and lives in `hydrobench_lib`. `hydrocore` doesn't
  change.
- **TDD (CLAUDE.md).**
  - Write the test first and see it fail *on its assertion*. A compile error is not red, so a new
    function first gets a stub that returns an empty value.
  - Fix the code, never the test.
- **Existing tests.** Only `tst_files::fileMenuItemsInOrder` changes, and only in Task 4, as the
  spec says (the owner approved it on 2026-12-23). If any other existing test fails, stop and
  report it with the reason; the owner decides.
- **The live canvas is never touched.** No change to the live `EditorScene`'s behaviour in the
  Screen look, the simulation, the undo stack or the unsaved mark.
- **MSVC (`docs/windows-ci.md`).**
  - Write literals as `u"…"_s` or `QStringLiteral`.
  - `grep -rnP '(?<!\w)u""(?!_s)' src tests` must print nothing.
  - Never split a `u"…"_s` literal over two lines.
  - No local may hide a member, and every path of a helper returns.
  - Test file names contain none of `< > : " | ? *`.
  - Type into a file dialog only once its name field has the focus.
  - A Windows-only skip is written `#ifdef Q_OS_WIN QSKIP(…); #else … #endif`, as in
    `tst_files::failedSaveKeepsUntitled`, so that no code follows the `QSKIP`.
- **Style.**
  - New files get the SPDX header.
  - Run `clang-format -i` on every changed C++ file in each task, then
    `clang-format --dry-run --Werror` on them.
  - Comments only where the logic isn't obvious.
- **Translations.** Every new text gets ru, kk and en in the task that adds it. Run
  `cmake --build build --target update_translations`, fill in
  `translations/hydrobench_{ru,kk,en}.ts`, and keep `translations_complete` green. Use these
  words:

  | Context | en | ru | kk |
  |---|---|---|---|
  | MainWindow | Export cabinet picture… | Экспорт изображения шкафа… | Шкаф суретін экспорттау… |
  | MainWindow | Export cabinet picture | Экспорт изображения шкафа | Шкаф суретін экспорттау |
  | MainWindow | Print… | Печать… | Басып шығару… |
  | MainWindow | PDF files (*.pdf) | Файлы PDF (*.pdf) | PDF файлдары (*.pdf) |
  | MainWindow | PNG images (*.png) | Изображения PNG (*.png) | PNG суреттері (*.png) |
  | MainWindow | %1 - cabinet | %1 - шкаф | %1 - шкаф |
  | MainWindow | Couldn't print the cabinet. | Не удалось напечатать шкаф. | Шкафты басып шығару мүмкін болмады. |
  | CabinetPrint | No. | № | № |
  | CabinetPrint | Fixture | Сантехприбор | Құрал |
  | CabinetPrint | Line | Линия | Желі |
  | CabinetPrint | Pipe | Труба | Құбыр |
  | CabinetPrint | Length | Длина | Ұзындық |
  | CabinetPrint | Cold | Холодная | Суық |
  | CabinetPrint | Hot | Горячая | Ыстық |
  | CabinetPrint | %1 m | %1 м | %1 м |
  | CabinetPrint | the page couldn't be drawn | не удалось нарисовать страницу | бетті салу мүмкін болмады |
  | CabinetPrint | the image couldn't be written | не удалось записать изображение | суретті жазу мүмкін болмады |
- **GUI tests.**
  - `tests/gui/tst_printout.cpp`, a `TestPrintout` class, added with
    `add_gui_test(tst_printout gui/tst_printout.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)`
    and `target_include_directories(tst_printout PRIVATE core)` for `tutorialunit.h`.
  - Offscreen, with `useTemporarySettings()` in `initTestCase` and `clearSettings()`,
    `installLanguage(Language::English)` and `Theme::apply(Theme::Mode::Dark)` in `init`.
  - The unit is `tutorialUnit()` (`tests/core/tutorialunit.h`) copied into a test-owned
    `Project` with `replace()`. Find parts with `partNamed()` and fixtures with `fixtureOf()`.
  - Reuse `onModal<T>` and `typeInFileDialog` from `tst_partslistgui.cpp`, copied into
    `tst_printout.cpp`'s anonymous namespace.
  - Real clicks and keys for the feature's actions. Live state may be set up through
    `MainWindow::simulation()`.
  - Screenshots through `saveScreenshot(widget, u"f17"_s, u"<step>"_s)`. A page image goes in a
    `QLabel` first, as `savePages` does in `tst_partslistgui`. Open each one and look at it.
- **Shells.** Run in the foreground with a timeout; no `pgrep -f` loops; stop every shell you
  started, by PID. Commands:
  - `cmake --build build`
  - `ctest --test-dir build --output-on-failure -R '^tst_printout$'`
- **Commits.** Commit by path: `git add -- <paths> && git commit -m "<msg>" -- <paths>`, ending
  with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. Never push. Never edit
  `CLAUDE.md`.

## Review Focus

1. **An empty unit** (File → New): the export and the print still write one white A4 page with the
   title block and no table. Task 3 `emptyProjectExports`.
2. **A crowded floor:** many fixtures, unpiped ones included, give a long table. The picture,
   table and title block stay on one page and don't overlap. Task 3 `manyFixturesFitOnePage`.
3. **Kazakh and Russian names** longer than their column wrap inside the table and draw nothing
   outside it. Task 2 `tableStaysInsideItsRect`.
4. **The light theme:** the page is pixel for pixel the same as in the dark theme. Task 1
   `printSceneIsTheSameInBothThemes`, Task 3 `pageIsTheSameInBothThemes`.
5. **A set point the user changed** prints as changed, and two fixtures of one type are told
   apart in the table. Task 1 `printSceneShowsSetPoints`, Task 2 `twoOfATypeAreNumberedByName`.

---

### Task 1: The scene's print look

**Files:**
- Modify `src/app/editorscene.{h,cpp}`, `src/app/sceneitems.{h,cpp}`,
  `src/app/objectlabel.{h,cpp}`, `tests/CMakeLists.txt`.
- Create `tests/gui/tst_printout.cpp`.

**Interfaces (produces):**
```cpp
// objectlabel.h: placed fixtures' ids by floor x, left to right (fixtures never overlap there).
[[nodiscard]] QStringList fixturesLeftToRight(const Project &project);

// editorscene.h
enum class SceneLook : std::uint8_t { Screen, Print };
EditorScene(Project &project, Editor &editor, Simulation &simulation, QObject *parent = nullptr,
            SceneLook look = SceneLook::Screen);
[[nodiscard]] SceneLook look() const;

// sceneitems.h
void BoardItem::setPrinted(bool printed); // a white board with a dark edge; labels, floor and hatch black
void PartItem::setPrinted(bool printed);  // the designation in Qt::black
[[nodiscard]] const TextItem *PartItem::designationItem() const;
void JointItem::setPrinted(bool printed); // ink Qt::black instead of the palette's Text
[[nodiscard]] QColor TextItem::color() const; // invalid: the palette's Text colour
```

**What the print look does** (the spec's "The picture"):
- In the constructor, with the print look:
  - don't connect `Simulation::solved` or `Simulation::advanced`;
  - set the board, every part and fixture item and every joint item printed.
- `sync()` doesn't call `showWater()`, so the handles, needles, readings, buttons, arrows, leaks,
  puddles, alarm and pump are never set.
- `sync()` adds the two kinds of print text below. Both are `TextItem`s of
  `PartItem::ReadingPixelSize` in `Qt::black`, with mouse buttons off:
  - **A fixture's number,** `data(PartItem::IdKey) == "number:" + id`. Its text is the 1-based
    place in `fixturesLeftToRight()`. It is centred under the fixture's picture, with its top at
    `Board::FloorY + PartItem::ReadingGap`.
  - **A set point,** `data(PartItem::IdKey) == "setPoint:" + id`, for each part with
    `setPoint > 0`. Its text is `pressureText(part->setPoint)`. Its right edge is level with the
    designation's right edge, and its top sits on the designation's bottom, in scene coordinates.
- The Screen look is unchanged.

- [ ] **Step 1: Add the test target and write the failing tests.** Fixture: a `Project` holding
  the tutorial unit; a live `Simulation sim(project)`, an `QUndoStack`, an
  `Editor editor(project, stack)`; scenes built with `EditorScene(project, editor, sim, nullptr, look)`.
  - `fixturesNumberLeftToRight`:
    - On the tutorial unit, `fixturesLeftToRight` gives the ids of kitchen-mixer, washbasin-mixer,
      bath-mixer, toilet-cistern, washing-machine and dishwasher, in that order.
    - On an empty project, add a dishwasher at x 700, then a kitchen mixer at x −250 (y as the
      catalog places them). The order is the kitchen mixer, then the dishwasher.
  - `printSceneShowsDesignNotWater`:
    - Set up the water: `openEverything(project, sim)`, `sim.setOn(kitchen, true)`,
      `sim.setOpen(BV2, 0, false)`, `sim.setFault(washing machine, FixtureFault::BurstHose)`,
      `sim.step(30)`. BV2 is the hot inlet, so the washing machine's cold hose still pours.
    - Sanity check: a Screen scene of the same sim shows BV2's handle 0 closed, and at least one
      `DropsItem`.
    - The Print scene shows none of it:
      - every `PartItem` has no handle closed (handles 0–6), `button()` is nullopt, the reading
        is null or empty, it isn't wet, alarm is false, opacity is 1 and it isn't flagged;
      - there are no `DropsItem` and no `PuddleItem`;
      - no item's IdKey starts with `litres:` or `drops:`;
      - every `PipeItem` has `arrowCount() == 0` and isn't capped or flagged.
  - `printSceneShowsNoTestOrPump`: `project.removePipe(<dishwasher's pipe>)`,
    `sim.setTestMode(true)`, `sim.plugOutlets()`, then
    `QVERIFY(sim.attachPump(sim.pumpPorts().first()))`.
    - The Screen scene has the items with IdKey `pump` and `pump-hose`.
    - The Print scene has neither. Every fixture has opacity 1, and every pipe is uncapped.
  - `printSceneIgnoresLaterWater`: build the Print scene, then `sim.setOn(kitchen, true)` and
    `sim.step(10)`. No `PartItem` has a non-empty reading.
  - `printSceneNumbersFixtures`:
    - Six `number:` items with texts "1"…"6" in the order of `fixturesLeftToRight`.
    - Each is horizontally centred on its fixture's `sceneBoundingRect()` (±0.5), its top is
      ≥ `Board::FloorY`, and its `color()` is `Qt::black`.
    - The Screen scene has no `number:` item.
  - `printSceneShowsSetPoints`:
    - PRV1's and PRV2's `setPoint:` items read "3.0 bar". The right edge and the top are as
      above (±0.5) against `partItem(id)->designationItem()`, mapped to scene coordinates.
    - After `project.updatePart` with PRV1's `setPoint = 2.5`, a new Print scene shows
      "2.5 bar".
    - With `installLanguage(Language::Russian)`, a new Print scene shows "3,0 бар".
    - The Screen scene has no `setPoint:` item.
  - `printLookIsBlackOnWhite`:
    - Every `PartItem`'s `designationItem()->color()` is `Qt::black` in the Print scene, and
      invalid in the Screen scene.
    - Render the Print scene's `QRectF(1100, 1000, 40, 40)` (an empty corner of the board) into a
      white 40×40 `QImage`. Every pixel is white.
  - `printSceneIsTheSameInBothThemes`:
    - Render the Print scene's `boardRect()` at 0.5 px/mm in the dark theme, then again after
      `Theme::apply(Theme::Mode::Light)`, each from a new Print scene. The two images are equal.
    - Sanity check: two Screen-scene renders of the same rect differ.
- [ ] **Step 2: Run** `tst_printout` and see each test fail on an assertion. Stubs:
  `fixturesLeftToRight` returns `{}`, and `look` is accepted but ignored.
- [ ] **Step 3: Implement** the print look as described above. Keep the Screen path exactly as it
  is.
- [ ] **Step 4: Run** `tst_printout`, `tst_canvas`, `tst_placing`, `tst_piping`, `tst_simulating`
  and `tst_waterevents`; all pass.
- [ ] **Step 5: Commit:** "F17: the cabinet's print look".

### Task 2: The fixtures table and the title block

**Files:**
- Create `src/app/cabinetprint.{h,cpp}`.
- Modify `src/app/CMakeLists.txt`, the translations, `tests/gui/tst_printout.cpp`.

**Interfaces (produces), in `cabinetprint.h`:**
```cpp
// One table row in the current language. number and fixture are "" on a fixture's second row;
// line, pipe and length are "—" for a fixture with no pipe.
struct FixtureRow
{
    QString number, fixture, line, pipe, length;
    friend bool operator==(const FixtureRow &, const FixtureRow &) = default;
};
// Fixtures in fixturesLeftToRight() order; a fixture's pipes by line, cold first, then by inlet in
// the catalog's port order. fixture is objectName() of the fixture's objectLabel(); line
// CabinetPrint::tr("Cold"/"Hot") of pipeLine(); pipe the system's catalog name translated in
// context "Catalog"; length tr("%1 m").arg(oneDecimal(length)). Empty without fixtures.
[[nodiscard]] QList<FixtureRow> fixtureRows(const Project &project);
[[nodiscard]] QStringList fixtureTableHeader(); // No., Fixture, Line, Pipe, Length
// The project name, then the date in languageLocale(currentLanguage())'s short format.
[[nodiscard]] QStringList titleBlockLines(const QString &projectName, QDate date);
[[nodiscard]] QSizeF titleBlockSize(const QStringList &lines); // mm: 80 × (lines × 6 + 4)
// The frame and the lines (the first bold 11 pt, the rest 9 pt); unit = device units per mm.
void paintTitleBlock(QPainter &painter, const QRectF &frame, const QStringList &lines, qreal unit);

// The table measured for one paint device: 8 pt text, the header bold, 1 mm cell padding, a
// 0.2 mm black grid. Columns No. 8 mm, Line 16 mm, Length 16 mm; Fixture and Pipe share the rest
// equally. Cells wrap at word boundaries.
class FixtureTable
{
public:
    FixtureTable(QList<FixtureRow> rows, const QPaintDevice &device);
    [[nodiscard]] qreal height(qreal width) const; // device units; 0 without rows
    void paint(QPainter &painter, const QRectF &rect) const; // rect.height() == height(rect.width())
};
```
`CabinetPrint` is declared in Task 3. Declare
`class CabinetPrint { Q_DECLARE_TR_FUNCTIONS(CabinetPrint) … }` here already if the tr context is
needed now. Otherwise put the texts in a `Q_DECLARE_TR_FUNCTIONS(CabinetPrint)` holder that
Task 3 turns into the class. The context name must be `CabinetPrint`.

- [ ] **Step 1: Write the failing tests:**
  - `fixtureRowsForTheTutorialUnit`: exactly these nine rows, with `P = "PPR pipe 20 (welded)"`:
    `{1, Kitchen mixer, Cold, P, 8.0 m}`, `{"", "", Hot, P, 8.0 m}`,
    `{2, Washbasin mixer, Cold, P, 2.0 m}`, `{"", "", Hot, P, 2.0 m}`,
    `{3, Bath and shower mixer, Cold, P, 3.0 m}`, `{"", "", Hot, P, 3.0 m}`,
    `{4, Toilet cistern, Cold, P, 1.5 m}`, `{5, Washing machine, Cold, P, 3.0 m}`,
    `{6, Dishwasher, Cold, P, 8.0 m}`. The header is `{No., Fixture, Line, Pipe, Length}`.
  - `unpipedFixtureGetsDashes`: after `removePipe` of the dishwasher's pipe, row 6 is
    `{6, Dishwasher, —, —, —}`.
  - `twoOfATypeAreNumberedByName`: add a second kitchen mixer on a free stretch of the floor (pick
    an x where `addFixture` succeeds, right of the dishwasher). The rows name "Kitchen mixer 1"
    and "Kitchen mixer 2", in floor order.
  - `noFixturesNoRows`: on an empty project the rows are empty, and `FixtureTable` height is 0.
  - `rowsInRussianAndKazakh`: the header and row 1 in ru are `{№, Сантехприбор, Линия, Труба, Длина}`
    and `{1, <ru catalog name of the kitchen mixer>, Холодная, <ru PPR name>, 8,0 м}`; in kk,
    `{№, Құрал, Желі, Құбыр, Ұзындық}` and "Суық", "8,0 м". The catalog names come from the `.ts`
    files: read them there, don't invent them.
  - `titleBlockLinesFollowTheLanguage`: for date 2026-12-23, en gives
    `{"Flat 12", QLocale(u"en"_s)'s short date}`, ru gives `{"Flat 12", "23.12.2026"}`, and kk
    gives the kk locale's short date. `titleBlockSize` of two lines is 80 × 16.
  - `tableWrapsLongCells`: with the kk rows on a 300 dpi `QImage` device, the height at 95 mm is
    greater than at 180 mm.
  - `tableStaysInsideItsRect`:
    - Paint the kk table at 95 mm wide, on a 300 dpi white image 20 mm larger on each side, at an
      offset of 10 mm.
    - Every non-white pixel lies inside the table's rect grown by 0.5 mm.
    - The table's rect has dark pixels in each of its five columns' header cells.
- [ ] **Step 2: Run** and see them fail on assertions (stubs return empty).
- [ ] **Step 3: Implement** the rows, the header, the title block (ported) and `FixtureTable`.
  Measure with `QFontMetricsF(font, &device)`, with `Qt::TextWordWrap` bounding rects per cell. A
  row is as tall as its tallest cell plus the padding. Add the translations.
- [ ] **Step 4: Run** `tst_printout` and `translations_complete`; all pass.
- [ ] **Step 5: Commit:** "F17: the fixtures table and the title block".

### Task 3: The page: layout, PDF, PNG and printer

**Files:**
- Modify `CMakeLists.txt` (`find_package(Qt6 … PrintSupport)`), `src/app/CMakeLists.txt` (link
  `Qt6::PrintSupport`), `src/app/cabinetprint.{h,cpp}`, the translations,
  `tests/gui/tst_printout.cpp`.

**Interfaces (produces), in `cabinetprint.h`:**
```cpp
struct PageLayout
{
    QRectF picture;    // aspect kept, centred horizontally, at the top
    QRectF table;      // the band's left: printable.width − titleBlock.width − gap wide
    QRectF titleBlock; // the lower-right corner
};
// All in one unit. The band under the picture is max(tableHeight, titleBlock.height) high, with gap
// above it; the table at the band's top-left (height tableHeight; empty when 0); the picture scaled
// to fit the rest.
[[nodiscard]] PageLayout layoutPage(QSizeF printable, QSizeF picture, qreal tableHeight,
                                    QSizeF titleBlock, qreal gap);
using PagePainter = std::function<void(QPainter &painter, const QRectF &printable)>;
// A4, 15 mm margins, 300 dpi, through QSaveFile; "" on success, else the reason.
[[nodiscard]] QString writeA4Pdf(const QString &path, QPageLayout::Orientation orientation,
                                 const PagePainter &paint);
// 200 dpi, white, RGB32, 7874 dots per metre, printable = the image less 118 px a side.
[[nodiscard]] QString writeA4Png(const QString &path, QPageLayout::Orientation orientation,
                                 const PagePainter &paint);

// The cabinet drawn for paper (ADR 0036): a print scene of the project, never the live one.
class CabinetPrint
{
    Q_DECLARE_TR_FUNCTIONS(CabinetPrint)
public:
    CabinetPrint(Project &project, QString projectName, QDate date);
    [[nodiscard]] const EditorScene &scene() const;
    // boardRect() united with every visible top-level item's scene rect, its children's included,
    // except the board's own; 20 mm more on every side.
    [[nodiscard]] QRectF pictureRect() const;
    // A4 with 15 mm margins: whichever gives the picture the larger scale in layoutPage, with a 5 mm
    // gap and the table measured on a 300 dpi QImage; portrait on a tie.
    [[nodiscard]] QPageLayout::Orientation orientation() const;
    // The layout in device units for that device's printable rect (mm × logicalDpiX / 25.4).
    [[nodiscard]] PageLayout layout(const QPaintDevice &device, const QRectF &printable) const;
    void paint(QPainter &painter, const QRectF &printable);
    [[nodiscard]] QString writePdf(const QString &path);
    [[nodiscard]] QString writePng(const QString &path);
    bool print(QPrinter &printer); // on the printer's page as it is set now
private:
    Project &m_project;
    QUndoStack m_undoStack; // before m_editor
    Editor m_editor;
    Simulation m_simulation;
    EditorScene m_scene; // SceneLook::Print
    QString m_projectName;
    QDate m_date;
};
```

- [ ] **Step 1: Write the failing tests** (`near` compares rects to 0.01):
  - `layoutPutsThePictureAboveTheBand`: `layoutPage({180, 267}, {1400, 1300}, 50, {80, 16}, 5)`
    gives picture `(0, 0, 180, 167.1429)`, table `(0, 217, 95, 50)` and title block
    `(100, 251, 80, 16)`.
  - `layoutWithoutTable`: with table height 0, the table is empty, the band is 16 high, and the
    picture fits `180 × 246`.
  - `tutorialUnitPrintsPortraitAndReadable`:
    - `CabinetPrint` of the tutorial unit gives `orientation() == Portrait`.
    - The picture's scale in mm (layout picture width / `pictureRect()` width) is ≥ 0.114, so the
      22 mm designations print at ≥ 2.5 mm.
    - `pictureRect()` contains every fixture's and every part's rect.
  - `pngIsA4At200Dpi`:
    - `writePng` to a temporary folder returns "".
    - The image is 1654 × 2339, pixel (0, 0) is white, and `dotsPerMeterX() == 7874`.
    - The title block's and the table's rects, from `layout()` on that image less 118 px a side,
      each hold ≥ 100 dark pixels.
    - Save it as the screenshot `f17-page-en`.
  - `pdfIsA4`: the file starts with `%PDF`, and its `/MediaBox` is 595.28 × 841.89 (±1),
    swapped for landscape.
  - `printPaintsThePage`: a `QPrinter` with `PdfFormat` and an output file in the folder;
    `print()` returns true; the file starts with `%PDF`.
  - `writeFailureReturnsError`: `writePng` and `writePdf` to `<temp>/missing/x.*` return non-empty
    texts.
  - `emptyProjectExports`: on an empty `Project`, both writers return "". Pixel (0, 0) is white,
    and the title block's rect has dark pixels.
  - `manyFixturesFitOnePage`:
    - Add fixtures across the floor from x −300 to 1460 until `addFixture` refuses, alternating
      the six types, with no pipes, at least ten in all.
    - In both orientations' layouts (call `layoutPage` with each A4 printable size and the
      table measured as `CabinetPrint` does), picture, table and title block lie inside the
      printable area and pairwise don't intersect.
    - The PNG writes.
  - `pageIsTheSameInBothThemes`: `writePng` in the dark theme, then in the light theme, with
    two new `CabinetPrint`s. The images are equal.
- [ ] **Step 2: Run** and see them fail on assertions (stubs return empty layouts and "").
- [ ] **Step 3: Implement.**
  - Port the writers and the layout from `panelprint.cpp`. `paint()` renders
    `m_scene.render(&painter, picture, pictureRect(), Qt::KeepAspectRatio)` with antialiasing,
    then the table, then the title block.
  - Link PrintSupport. ADR 0004 already lists it, so no new ADR is needed for the dependency.
  - Add the two error texts' translations.
- [ ] **Step 4: Run** `tst_printout` and `translations_complete`. Then build the release binary
  (`cmake --preset release && cmake --build build-release`) and run
  `scripts/check_linux_deps.sh build-release/hydrobench` to show that PrintSupport adds no shared
  library.
- [ ] **Step 5: Commit:** "F17: the page, its PDF, PNG and printer".

### Task 4: File → Export cabinet picture… and Print…

**Files:**
- Modify `src/app/mainwindow.{h,cpp}`, the translations, `tests/gui/tst_files.cpp` (the
  approved change only), `tests/gui/tst_printout.cpp`.

**Interfaces (produces), on `MainWindow`:**
```cpp
public:
    // PNG when the path ends ".png" (any case), else PDF; the file error box on failure.
    bool exportCabinetPicture(const QString &path);
private:
    [[nodiscard]] QString projectName() const; // the file's completeBaseName(), or tr("Untitled")
    void chooseAndExportPicture(); // the dialog, then exportCabinetPicture; remembers the folder
    void printCabinet();           // QPrinter(HighResolution), A4, the orientation, QPrintDialog
    QAction *m_exportPictureAction = nullptr; // "exportPictureAction", no shortcut
    QAction *m_printAction = nullptr;         // "printAction", Ctrl+P
```
- The dialog is `QFileDialog`:
  - object name `exportPictureDialog`;
  - title `tr("Export cabinet picture")`;
  - name filters `{tr("PDF files (*.pdf)"), tr("PNG images (*.png)")}`;
  - the start path `Settings::savedFileFolder() + '/' + tr("%1 - cabinet").arg(projectName()) + ".pdf"`.
- The suffix comes from Electricity's `chooseAndExportPicture`. A typed `.pdf` or `.png` decides;
  otherwise the selected filter does. Then `withSuffix()`.
- The print dialog's object name is `printDialog`; the printer's doc name is
  `tr("%1 - cabinet")`. A failed paint shows `showFileError(tr("Couldn't print the cabinet."))`.
- A write failure shows `showFileError(tr("Can't save %1: %2").arg(fileName, error))`, the text
  Save already uses.
- The menu: after Save As… add a separator, then Export cabinet picture… and Print…, before the
  existing separator and Quit.

- [ ] **Step 1: Change `tst_files::fileMenuItemsInOrder`** exactly as the spec approves:
  - the expected list becomes `newAction, openAction, recentMenu, -, saveAction, saveAsAction, -,
    exportPictureAction, printAction, -, quitAction`;
  - the loop gains `{exportPictureAction, "Export cabinet picture…", QKeySequence()}` and
    `{printAction, "Print…", QKeySequence(Qt::CTRL | Qt::Key_P)}`.
- [ ] **Step 2: Write the failing tests in `tst_printout`.** A window holds the tutorial unit,
  and a `clickFileItem(name)` clicks File, then the item.
  - `exportPdfByDialog`:
    - Type `<temp>/dlg.pdf` in the dialog.
    - The file starts with `%PDF`.
    - `isWindowModified()` and `undoStack().count()` are unchanged.
    - `Settings::savedFileFolder()` is the temp folder.
  - `exportPngByFilter`: choose "PNG images (*.png)" in `fileTypeCombo` (as Electricity's test
    does) and type `<temp>/byfilter`. `byfilter.png` is a valid 1654 × 2339 image.
  - `typedPngSuffixWritesPng`: typing `typed.png` with the PDF filter writes a PNG, and no
    `typed.png.pdf`.
  - `exportSuggestsProjectName`:
    - The name field first shows `Untitled - cabinet.pdf`.
    - After `saveTo` / Save As as `flat.hydro` (through the dialog, as `tst_files` does), it
      shows `flat - cabinet.pdf`.
  - `exportCancelledWritesNothing`: Escape in the dialog. The folder holds no new file, and
    `savedFileFolder()` is unchanged.
  - `missingFolderShowsTheError`:
    - `exportCabinetPicture(<temp>/missing/unit.png)` returns false.
    - The modal is `fileErrorBox`, and its text starts with "Can't save unit.png: " and has more
      after it.
    - The same goes for `.pdf`.
  - `exportLeavesCanvasAlone`:
    - Set up the water as in the scenario, step 1, below, with time paused by a click on
      `pauseAction`, so that no reading moves while the dialog is open.
    - Export a PNG by the dialog.
    - The live scene still has PRV1 selected and M1's outlet-1 valve shown closed.
    - The kitchen mixer's `button()` is still true, and its reading text is unchanged.
    - The sim's state is unchanged, and so are the undo count and the modified mark.
  - `printByDialog`: not on Windows. In `printDialog`, fill `filename` with `<temp>/p.pdf`
    (Electricity's `printTo`) and accept. The file starts with `%PDF`.
  - `printCancelledWritesNothing`: not on Windows. Reject the dialog. No file, and no modal left.
  - `exportAndPrintWorkDuringTutorial`:
    - `startTutorial(pageOf(u"cold-manifold"_s))`.
    - Note the tutorial's current page and the board rings (`sceneRings`).
    - Export a PNG by the dialog, and print by the dialog (not on Windows).
    - Both files exist, and the page and the rings are unchanged.
  - `commandsTranslate`: in ru, the texts are "Экспорт изображения шкафа…" and "Печать…"; in kk,
    "Шкаф суретін экспорттау…" and "Басып шығару…".
- [ ] **Step 3: Run** `tst_printout` and `tst_files`; see the new tests fail on assertions.
- [ ] **Step 4: Implement** the actions, the handlers, `retranslateUi()` lines and the
  translations.
- [ ] **Step 5: Run** `tst_printout`, `tst_files`, `tst_tutorialapp` and `translations_complete`;
  all pass.
- [ ] **Step 6: Commit:** "F17: Export cabinet picture and Print in the File menu".

### Task 5: Scenario, ADR 0036, roadmap, gates

**Files:**
- Modify `tests/gui/tst_printout.cpp`, `docs/roadmap.md`, `docs/adr/README.md`.
- Create `docs/adr/0036-cabinet-printout.md`.

- [ ] **Step 1: Write `scenario`** (the spec's "Scenario test", steps 1–7) in `tst_printout`:
  1. Open the window with the tutorial unit and set up the water:
     - `openEverything`, the kitchen mixer on, M1's outlet-1 valve closed;
     - `simulation().step(20)`;
     - time paused by a click on `pauseAction`;
     - PRV1 selected by a click on the canvas.

     Take the screenshot `f17-scenario-live`.
  2. PNG by the dialog:
     - The image is 1654 × 2339, and its corner is white.
     - The canvas is unchanged, checked as in `exportLeavesCanvasAlone`.
     - Show the PNG and take the screenshot `f17-scenario-page-en`.
  3. PDF by the dialog: `%PDF`, A4.
  4. Print by the dialog to a PDF (not on Windows).
  5. A missing folder gives the error box.
  6. ru and kk: a PNG each, with the screenshots `f17-scenario-page-ru` and
     `f17-scenario-page-kk`, and the window `f17-scenario-menu-ru` and `-kk` with the File menu
     open.
  7. During the tutorial, both commands leave the page unchanged.
- [ ] **Step 2: Run it and look at every screenshot.** Check on the page:
  - the numbers 1–6 under the fixtures, in floor order;
  - "3.0 bar" under PRV1 and PRV2 ("3,0 бар" in ru);
  - every valve drawn open;
  - no readings, arrows, buttons or puddles;
  - a white board with black designations;
  - the nine table rows and the title block, with today's date in the language's format;
  - text that is readable and overlaps nothing.

  Report what you see. Fix code, never tests.
- [ ] **Step 3: Write ADR 0036,** "Cabinet printout", from the spec and Electricity's ADR 0037 (read
  it; don't link it).
  - The print look on `SceneLook::Print`, with what it leaves out and adds.
  - `CabinetPrint` owning its own undo stack, editor and simulation.
  - The page: A4, 15 mm, orientation by scale, the band with the table and the title block,
    300 dpi PDF and 200 dpi PNG.
  - Printing through `QPrinter` and `QPrintDialog`; no CUPS on Linux.
  - Not tutorial actions.
  - Rejected: the live scene switched for a moment; drawing from the model; labels under the
    fixtures (they don't fit); CUPS.
  - Consequences: a new scene item needs a print look; the print-dialog tests are skipped on
    Windows; Qt's own Linux print dialog stays English.
  - Add it to the index. Update the roadmap's F17: Design and Plan links, ADR 0036, and status ☑
    in both the table and the section, as F16's entry has them.
- [ ] **Step 4: Smoke-test the real binary.** Run
  `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3; xdotool key ctrl+p; sleep 1; import -window root build/screenshots/app-f17.png; kill $!'`.
  The print dialog should be open over the window; look at the screenshot.
- [ ] **Step 5: Run the full suite and the six gates:** `ctest --test-dir build --output-on-failure`,
  then `scripts/quality_gates.sh`, then the MSVC grep. All green.
- [ ] **Step 6: Commit:** "F17: the scenario, ADR 0036 and the roadmap".
