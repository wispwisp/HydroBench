# F10 Project Files Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the user saves a unit to a versioned `.hydro` file and opens it
again later, from the File menu, from Open Recent or through "Open with" at
launch. The app asks before throwing away unsaved edits, and New and Open
start the water fresh.

**Architecture:** `projectfile.*` in `hydrocore` writes the design as JSON
and reads it back into a fresh `Project` by placing each thing through the
model's own `add…` calls, so the model refuses what can't be built. After a
successful read, the window's project takes the new design over with
`Project::replace`, then `Simulation::reset` starts the water fresh. The
File menu, the dialogs, the unsaved prompt, the title, the recent list and
the launch path live in `MainWindow`, and follow Electricity's tested
pattern. The scene rebuilds a part's picture when a reused id names a
different part.
Order:
1. Core: a project takes over another's design.
2. Core: the water starts fresh.
3. Core: the project file, ported.
4. Core: the version-1 upgrade scaffold.
5. The board follows a replaced design.
6. Save, Save As and the title.
7. The unsaved prompt, close and Quit.
8. New and Open.
9. Open Recent.
10. Opening a file at launch.
11. Acceptance: the scenario, ADR 0026, the roadmap, smoke test and gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg,
Test, LinguistTools), Qt JSON, `QSaveFile`, `QFileDialog`, `QSettings`, Qt
Test offscreen, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-15-f10-project-files-design.md`
  (approved on 2026-12-15). Read it first: every task argues from it.
- `docs/roadmap.md`, section F10.
- ADRs 0006, 0007, 0008, 0011, 0016 (ids), 0017 (undo), 0018 (the gate),
  0021 (joint choices and keys), 0022, 0024 (live state, not saved).
- The port's source:
  - `electricity/src/core/projectfile.*` and
    `electricity/tests/core/tst_projectfile.cpp`;
  - `electricity/src/app/filesuffix.*`;
  - in `electricity/src/app/mainwindow.cpp`: the File menu, `maybeSave`,
    `newProject`, `openFile`, `takeOver`, `clearTransientState`, `save`,
    `saveAs`, `saveTo`, `chooseFile`, `showFileError`, `addRecentFile`,
    `rebuildRecentMenu` and `closeEvent`;
  - the `fileFolder` and `recentFiles` settings in
    `electricity/src/app/settings.cpp`;
  - `sendTypedValues` in `electricity/src/app/propertiespanel.cpp`;
  - `electricity/tests/gui/tst_files.cpp`: its helpers `onModal`,
    `answerQuestion`, `typeText`, `fileNameField`, `typeInFileDialog`,
    `clickFileAction`, `chooseFile`, `clickRecent` and `recentTexts`, and
    the tests named below.

  Read them; never link to `electricity/` from HydroBench files.

## Global Constraints

- **Layers:** `projectfile.*`, `Project::replace` and `Simulation::reset`
  live in `hydrocore` (Qt Core only). The menu, dialogs, prompt, title,
  settings, recent list and launch path live in `hydrobench_lib`, plus one
  line in `main.cpp`.
- **Red/green TDD (CLAUDE.md):**
  - Write each test first, run it, and see it fail *on its assertion*. A
    compile error is not red.
  - A new function first gets a stub that compiles and returns an empty or
    default value.
  - Ported code goes in test first too (ADR 0007): `tst_projectfile`
    against stub functions before the code comes over.
  - Never delete, skip or weaken a test, or change its expected values, to
    make it pass. If any existing test fails, the code is wrong: stop and
    report.
- **Existing tests (owner, 2026-12-15):** exactly two existing assertions
  change, both in Task 6. No other existing test changes.
  - `tests/gui/tst_mainwindow.cpp:59` expects `"Untitled — HydroBench"`.
  - `tests/gui/tst_preferences.cpp:268` expects `"Атаусыз — HydroBench"`.
- **MSVC rules (`docs/windows-ci.md`):** the container has only GCC and
  Clang, so these breaks show only after a push:
  - No raw `u"…"` literal where a `QStringView` is expected, and never an
    empty raw `u""`. Use `u"…"_s` or `QStringLiteral("…")`. Before the last
    commit, `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
  - No local that hides a data member (C4458). GCC's `-Wshadow` reports
    most of them.
  - No `qFatal()` at the end of a non-void helper, and no Windows-only
    `QSKIP` at the start of a test (C4715, C4702).
  - Type into a `QFileDialog` only once its file name field has the focus
    (the ported `fileNameField` helper).
  - Nest JSON arrays with `QJsonValue(QJsonArray{ … })`, never
    `QJsonArray{ QJsonArray{ … } }`.
  - Task 11 runs the doc's Clang build.
- **Every `switch` on an enum** handles every value (warnings are errors),
  including the new `UserAction::Kind` values and `OpenResult::Status`.
- **The file format,** version 1 (`ProjectFileVersion = 1`), written with
  `QJsonDocument::Indented`:

  ```
  root   { "format": "hydrobench-project", "version": 1,
           "lines": { "cold": LINE, "hot": LINE },
           "sides": [ PART + "host": <host part id> ],  // in partIds() order of the hosts
           "controller": PART,                           // absent when none
           "sensors": [ PART + "x": <mm> ],              // in sensors() order
           "fixtures": [ { "id", "type", "x": <mm> } ],   // in fixtures() order
           "pipes": [ { "id", "outlet": { "id", "port" }, "inlet": { "id", "port" },
                        "system", "length": <m> } ],      // in pipes() order
           "joints": [ { "key", "way", "sealings": [ <sealing id>… ] } ] }  // sorted by key
  LINE   { "parts": [ PART… ] top to bottom, "manifold": [ PART… ] left to right,
           "end": PART }                                 // end absent when none
  PART   { "id", "type", "flipped": <bool>, "setPoint": <bar, 0 without one> }  // all four, always
  way    "plain" | "union" | "extension"
  ```

  - **Required:** `format`, `version`, and `lines` with both lines, each with
    its `parts` and `manifold` arrays. Also the `sides`, `sensors`,
    `fixtures`, `pipes` and `joints` arrays, and every key shown inside an
    item.
  - **Optional:** `end` and `controller`.
  - **Unknown keys** anywhere are ignored.
  - **Ids:** parts `p<n>`, fixtures `f<n>`, pipes `pipe<n>`, where n
    matches `^[1-9][0-9]{0,8}$`.
- **Reading order:**
  1. Cold line parts top to bottom, then the hot line's: `addPart` at
     `{ .line, .index = i }`.
  2. Each line's manifold sections left to right, at `{ .line, .index = i }`.
  3. Each line's end, at `{ .line }`.
  4. Sides, at `{ .host }`.
  5. The controller, at `{}`.
  6. Sensors, at `{ .x }`.
  7. Fixtures, with `addFixture`.
  8. Pipes, with `addPipe`.
  9. Joint choices, with `setJointChoice`.

  Each part is added as read, flipped and set point included. It must then
  pass `Project::canUpdate` with the same values, which is the model's rule
  for flips and set points. A part's type must be of its list's mount:
  `Line`, `Manifold`, `ManifoldEnd`, `Side`, `Board` or `Floor`. Anything
  refused refuses the whole file.
- **Messages** (`objectName` in brackets), all from `MainWindow`:
  - the prompt (`saveChangesBox`): buttons `saveChangesSave` (the default),
    `saveChangesDiscard` and `saveChangesCancel` (also Esc);
  - every error (`fileErrorBox`), one OK button, titled "HydroBench";
  - the replace question (`replaceBox`, from `withSuffix`), using Qt's own
    `QFileDialog` text "%1 already exists.\nDo you want to replace it?",
    which is already in `qtstrings.cpp` and translated.
- **Object names** tests use:
  - menu `fileMenu`, first in the menu bar;
  - actions `newAction` (Ctrl+N), `openAction` (Ctrl+O), `saveAction`
    (Ctrl+S), `saveAsAction` (Ctrl+Shift+S) and `quitAction` (Ctrl+Q), each
    with its shortcut set explicitly;
  - submenu `recentMenu`;
  - dialogs `openDialog` and `saveDialog`.
- **The title** is exactly what is shown: the file name, or "Untitled" for
  a unit never saved, then `*` while the undo stack isn't clean, then
  `" — HydroBench"` (U+2014 between spaces).
  - Examples: `Untitled — HydroBench`, `Untitled* — HydroBench`,
    `kitchen.hydro — HydroBench`.
  - Never use Qt's `[*]` placeholder or `setWindowModified`: Qt warns when
    the title lacks `[*]`.
  - Only "Untitled" is translated, and the title is rebuilt on a language
    change.
- **Settings** (`app/settings.h`):

  ```cpp
  // The last folder a file was opened from or saved to, if it still exists; else Documents, else
  // the home folder.
  QString savedFileFolder();
  void saveFileFolder(const QString &folder);
  QStringList savedRecentFiles(); // absolute paths, newest first
  void saveRecentFiles(const QStringList &files);
  ```

  INI keys `fileFolder` and `recentFiles`. The recent list holds at most 8,
  deduplicated by `QFileInfo::absoluteFilePath`.
- **Texts** (English source, context `MainWindow`), with ru and kk. kk is
  reviewed by a native speaker after F20.

  | English | ru | kk |
  |---|---|---|
  | File | Файл | Файл |
  | New | Создать | Жаңа |
  | Open… | Открыть… | Ашу… |
  | Open Recent | Недавние файлы | Соңғы файлдар |
  | Save | Сохранить | Сақтау |
  | Save As… | Сохранить как… | Басқаша сақтау… |
  | Quit | Выход | Шығу |
  | Untitled | Без имени | Атаусыз |
  | Open | Открыть | Ашу |
  | Save As | Сохранить как | Басқаша сақтау |
  | HydroBench projects (*.hydro) | Проекты HydroBench (*.hydro) | HydroBench жобалары (*.hydro) |
  | Save changes to the new project? | Сохранить изменения в новом проекте? | Жаңа жобадағы өзгерістерді сақтау керек пе? |
  | Save changes to %1? | Сохранить изменения в %1? | %1 файлындағы өзгерістерді сақтау керек пе? |
  | Don't Save | Не сохранять | Сақтамау |
  | Cancel | Отмена | Бас тарту |
  | Can't save %1: %2 | Не удалось сохранить %1: %2 | %1 сақталмады: %2 |
  | Can't find %1; it was moved or deleted. | Не удаётся найти %1: файл перемещён или удалён. | %1 табылмады: файл жылжытылған немесе жойылған. |
  | %1 was saved by a newer version of HydroBench. Update the app to open it. | %1 сохранён более новой версией HydroBench. Обновите программу, чтобы открыть его. | %1 HydroBench бағдарламасының жаңарақ нұсқасында сақталған. Оны ашу үшін бағдарламаны жаңартыңыз. |
  | %1 is not a HydroBench project file, or it is damaged. | %1 — не файл проекта HydroBench, или он повреждён. | %1 — HydroBench жобасының файлы емес немесе ол бүлінген. |

  `%1` is the file name, never the path.
  - Get new strings into the `.ts` files with `cmake --build build --target
    update_translations`. Never run it as part of every build (ADR 0011).
  - `translations_complete` stays green.
- **Screenshots** go to `build/screenshots/f10-<step>.png` through
  `saveScreenshot(widget, u"f10"_s, u"<step>"_s)`. Look at each one.
- **Code style:** follow the existing files.
  - SPDX header, and `[[nodiscard]]` on getters.
  - A one-line comment on each declaration whose meaning isn't plain, and
    comments elsewhere only where the logic isn't obvious.
  - clang-format.
- **Commits:**
  - Each task ends with a commit `F10: <what>`, whose body ends with
    `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
  - Never push.
- **Build and test:** `cmake --build build` and `ctest --test-dir build
  --output-on-failure`.
  - To run one binary: `ctest --test-dir build -R tst_files
    --output-on-failure`, or `build/tests/tst_files <testFunction>`. GUI
    tests run directly need `QT_QPA_PLATFORM=offscreen`, from `tests/gui`.
  - Run ctest and `scripts/quality_gates.sh` in the foreground with a long
    timeout, or in the background and wait for its completion notice.
  - Never wait with a `pgrep -f` loop. Give every wait loop a deadline.
  - Stop every background shell you started, by PID, before reporting.
- **GUI tests and modals:**
  - Every prompt, file dialog and message box is answered through the
    ported `onModal`. No test may leave one waiting.
  - In `initTestCase`, `tst_files` points the native settings at a
    temporary folder (`QSettings::setPath(QSettings::NativeFormat,
    QSettings::UserScope, …)`), as Electricity's does, so Qt's file dialog
    state stays out of the user's.
  - Each test gets a fresh `QTemporaryDir` and sets
    `Settings::saveFileFolder` to it.
  - Each test clears the recent list.
  - Click Pause first wherever time would change what a test reads.

## Review Focus

Five cases the spec implies but no scenario step names, most likely first.
Each has its test in the task named:

1. **A reused id names a different part.** The board shows `p1` as a ball
   valve, and the opened file's `p1` is a meter: the board shows the meter's
   picture and its reading, with no valve handle left over.
   - Task 5, `tst_files::replacedIdGetsItsOwnPicture`.
2. **Hand-edited or corrupted values.** A string where a number belongs, an
   id with ten digits, a set point as text, a part of the wrong mount for
   its list: each is refused with the damaged message, never a crash or a
   half-read unit.
   - Task 3, rows of `tst_projectfile::refuses`.
3. **The same design saved twice gives identical files**, whatever order
   the joint choices were made in, so a synced or versioned folder doesn't
   see a change that isn't one.
   - Task 3, `tst_projectfile::writingIsStable`.
4. **"Open with" passes a relative path** and the user later saves the same
   file: Open Recent lists it once, by its absolute path.
   - Task 10, `tst_files::launchWithARelativePathJoinsRecentOnce`.
5. **Ctrl+Z right after Open or New** does nothing: the Undo action is
   disabled, and the opened design stays as opened.
   - Task 8, `tst_files::undoAfterOpenDoesNothing`.

---

### Task 1: Core: a project takes over another's design

**Files:**
- Modify: `src/core/project.h`, `src/core/project.cpp`
- Test: `tests/core/tst_project.cpp`

**Interfaces:**
- Produces (`project.h`, public in `Project`):

```cpp
// Takes the other project's design and id counters, as they are; it must use the same catalog.
// One changed().
void replace(const Project &other);
```

- [ ] **Step 1: Write the tests in `tst_project`:**
  - `replaceTakesTheDesign`: `other` holds parts on both lines, a manifold
    section with a cap, a side part, the controller, a sensor at x 300, a
    fixture, a pipe and a joint choice. After `project.replace(other)`, the
    following all equal `other`'s:
    - `lineParts` and `manifold` of both lines;
    - `manifoldEnd`, `sidePart` of the host, `controller()` and `sensors()`;
    - `spot()` of the sensor;
    - `fixtures()`, `pipes()` and `jointChoices()`.
  - `replaceEmitsChangedOnce`: a `QSignalSpy` on `changed` counts 1.
  - `replaceTakesTheIdCounters`: `other` adds `p1`, `p2` and `p3` and
    removes `p3`, adds `f1`, and adds and removes `pipe1`. After the
    replace, the next `addPart` gets `p4`, `addFixture` gets `f2` and
    `addPipe` gets `pipe2`.
  - `replaceWithAnEmptyProjectEmpties`: every list is empty, and the next
    part is `p1`.
- [ ] **Step 2: Stub** `replace` as empty. Run `tst_project`: the four new
  tests fail on their assertions, and every other test passes.
- [ ] **Step 3: Implement it** with the existing `copyStateFrom`, then
  `notifyChanged()`.
- [ ] **Step 4: Run `tst_project`, then the full suite:** all pass.
- [ ] **Step 5: Commit** `F10: a project takes over another's design`.

### Task 2: Core: the water starts fresh

**Files:**
- Modify: `src/core/simulation.h`, `src/core/simulation.cpp`
- Test: `tests/core/tst_protection.cpp`

**Interfaces:**
- Produces (`simulation.h`, public in `Simulation`):

```cpp
// Back to the starting state, as on launch: every valve, fixture, fault, damage, tank, meter,
// puddle, controller alarm and condition forgotten, both risers at RiserPressure, time 0. Solves.
void reset();
```

- [ ] **Step 1: Write `resetStartsTheWaterFresh` in `tst_protection`,**
  with its existing helpers. Use a unit with an opened ball valve, a meter
  that has counted, a cistern flushed part way, a burst hose on a fixture,
  a puddle that wets a sensor, the controller's alarm shut, a riser set to
  6 bar, and a part damaged above its rating.
  - After `reset()`:
    - `isOpen` and `isOn` are the catalog's starting states;
    - `fault` is None;
    - `damagePressure` is 0;
    - `tankLevel` is the full tank;
    - `meterLitres` is 0;
    - `puddles()` is empty, and the sensor is dry;
    - `alarmState()` is Watching;
    - `conditions()` is empty;
    - `elapsed()` is 0;
    - `riserPressure` is `RiserPressure` on both lines.
  - `solved` was emitted once.
  - Stepping 10 s afterwards counts again from 0.
- [ ] **Step 2: Stub** `reset` as empty. Run `tst_protection`: the new test
  fails on its assertions.
- [ ] **Step 3: Implement it:** clear every live-state member, set the
  risers and time, then `solve()`.
- [ ] **Step 4: Run `tst_protection`, then the full suite:** all pass.
- [ ] **Step 5: Commit** `F10: the water starts fresh`.

### Task 3: Core: the project file, ported

**Files:**
- Create: `src/core/projectfile.h`, `src/core/projectfile.cpp`,
  `tests/core/designcompare.h`, `tests/core/tst_projectfile.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_core_test(tst_projectfile core/tst_projectfile.cpp)`)

**Interfaces:**
- Produces (`projectfile.h`):

```cpp
inline constexpr int ProjectFileVersion = 1;

struct OpenResult
{
    enum class Status : std::uint8_t { Opened, NotProjectFile, NewerVersion, Refused };
    Status status = Status::Opened;
    QString reason; // "<where>: <what>", English, for tests and debugging, never shown; "" if Opened
};

// Reads a file's contents into project, which must be new. Unless Opened, project holds part of
// the file and is to be thrown away.
[[nodiscard]] OpenResult readProject(const QByteArray &data, Project &project);
// The same from a file; a file that can't be read is NotProjectFile.
[[nodiscard]] OpenResult openProject(const QString &path, Project &project);
[[nodiscard]] QByteArray writeProject(const Project &project);
// Atomic (QSaveFile). On failure: false, error = the system's reason, an existing file unchanged.
bool saveProject(const QString &path, const Project &project, QString &error);
```

  - `where` is the JSON path: `format`, `version`, `lines`,
    `lines.cold.parts[2]`, `lines.hot.manifold[0]`, `lines.cold.end`,
    `sides[0]`, `controller`, `sensors[1]`, `fixtures[0]`, `pipes[1]` or
    `joints[0]`.
  - The upgrade steps are a list of functions, each turning the root of
    version n into version n + 1, run before reading. In F10 the list is
    empty, with a comment saying so.
- Produces (`tests/core/designcompare.h`, header only, used by
  `tst_projectfile` and `tst_files`):

```cpp
// QCOMPAREs every list a file holds: both lines' parts, manifolds and ends, the side part of every
// part id, the controller, the sensors and their spots, the fixtures, the pipes, the joint choices.
inline void compareDesigns(const Project &actual, const Project &expected);
```

- [ ] **Step 1: Write `tst_projectfile`,** ported from Electricity's and
  adapted.
  - **Shared unit:** `buildEveryKind(Project &)` makes a unit with at least
    one of each of the following. If something doesn't fit on the board,
    drop extras, never a kind.
    - a flipped `check-valve`;
    - a `reducer` with set point 3.5 and a `gauge-6` on its side;
    - a `tee` with an `arrestor`;
    - `manifold-3` with `manifold-cap` on cold, `manifold-2` with
      `air-vent` on hot;
    - the `leak-controller`, and two `floor-sensor`s;
    - a `kitchen-mixer` and a `washing-machine`;
    - pipes of two systems with non-default lengths;
    - one joint set to the union way with non-default sealings, and one
      plain joint with only a sealing changed.
  - **Tests:**
    - `roundTripKeepsTheDesign`: `writeProject`, then `readProject` into a
      new project, is Opened, and `compareDesigns` passes.
    - `writesTheFormatAndVersion`: `format` is `"hydrobench-project"` and
      `version` is 1. Every PART has all four keys.
    - `writingIsStable`: two projects with the same design, whose joint
      choices were set in opposite orders, write identical bytes. The
      reread project writes the same bytes as the original.
    - `idCountersGoPastTheFile`: a hand-written file with parts `p2` and
      `p7`, fixture `f3` and pipe `pipe5`. The next ids are `p8`, `f4` and
      `pipe6`.
    - `ignoresUnknownKeys`: an extra root key and an extra key in a part,
      a pipe and a joint: Opened.
    - `refuses_data` / `refuses`: columns `json`, `status` and `where`, the
      reason's prefix before `": "`. The rows are listed after this list.
      Each row's file is the valid small unit with one thing changed.
    - `savesAndOpensCyrillicPath`: `ул. Абая 10.hydro` in a
      `QTemporaryDir`, ported.
    - `saveFailsWithoutFolder`, `saveFailureKeepsExistingFile` and
      `openMissingFileIsNotAProjectFile`: ported as in Electricity.

    | Row | json | status | where |
    |---|---|---|---|
    | not JSON | `"{"` | NotProjectFile | `format` |
    | wrong format | `format` is `"electricity-panel"` | NotProjectFile | `format` |
    | version missing | no `version` key | NotProjectFile | `version` |
    | version 0 | `version` is 0 | NotProjectFile | `version` |
    | version 1.5 | `version` is 1.5 | NotProjectFile | `version` |
    | version as text | `version` is `"1"` | NotProjectFile | `version` |
    | newer | `version` is 2 | NewerVersion | `version` |
    | lines missing | no `lines` key | Refused | `lines` |
    | unknown type | an unknown part type | Refused | `lines.cold.parts[0]` |
    | bad id | part id `x1` | Refused | `lines.cold.parts[0]` |
    | ten-digit id | part id `p1234567890` | Refused | `lines.cold.parts[0]` |
    | duplicate id | two parts `p1` | Refused | `lines.cold.parts[1]` |
    | wrong mount | `manifold-2` in `parts` | Refused | `lines.cold.parts[0]` |
    | flip without arrow | a ball valve with `flipped` true | Refused | `lines.cold.parts[0]` |
    | set point out of range | a reducer with `setPoint` 9 | Refused | `lines.cold.parts[1]` |
    | set point as text | a reducer with `setPoint` `"3"` | Refused | `lines.cold.parts[1]` |
    | set point without one | a ball valve with `setPoint` 2 | Refused | `lines.cold.parts[0]` |
    | unknown host | a side part with `host` `p99` | Refused | `sides[0]` |
    | sensor x as text | a sensor with `x` `"120"` | Refused | `sensors[0]` |
    | fixtures overlap | two fixtures at the same x | Refused | `fixtures[1]` |
    | taken outlet | two pipes on one outlet | Refused | `pipes[1]` |
    | short pipe | `length` 0.1 | Refused | `pipes[0]` |
    | unknown joint | `key` `p1\|p99` | Refused | `joints[0]` |
    | unknown way | `way` `"bogus"` | Refused | `joints[0]` |
    | wrong seal count | one sealing fewer | Refused | `joints[0]` |

- [ ] **Step 2: Stub** the four functions: `readProject` and `openProject`
  return a default `OpenResult` (Opened) and `writeProject` returns `{}`.
  Write `designcompare.h`. Run `tst_projectfile`: every test fails on its
  assertions, and none crashes.
- [ ] **Step 3: Port and adapt the code** from Electricity's
  `projectfile.cpp`: `isInteger`, `readInt`, `hasId`, the upgrade loop and
  `saveProject`. Then add the read and write of the format above, in the
  reading order of the Global Constraints.
- [ ] **Step 4: Run `tst_projectfile`, then the full suite:** all pass.
- [ ] **Step 5: Commit** `F10: the project file, ported`.

### Task 4: Core: the version-1 upgrade scaffold

**Files:**
- Create: `tests/core/data/v1-unit.hydro`
- Modify: `tests/core/tst_projectfile.cpp`, `tests/CMakeLists.txt`
  (`target_compile_definitions(tst_projectfile PRIVATE
  TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/core/data")`)

- [ ] **Step 1: Make the fixture once.** Write `buildEveryKind`'s unit with
  `saveProject` to `tests/core/data/v1-unit.hydro`, from a throwaway call
  that is not committed. Read the file, and check every kind is in it.
- [ ] **Step 2: Write `opensVersion1Fixture`.** It opens
  `TEST_DATA_DIR "/v1-unit.hydro"`: the result is Opened. It then checks
  item by item against values written out in the test, not built by
  `buildEveryKind`:
  - every part's id, type, flip and set point, line by line;
  - the sides with their hosts, the controller, and the sensors with x;
  - the fixtures with x;
  - the pipes' ends, systems and lengths;
  - the joint choices' keys, ways and sealings.

  Above the test, write: "The file is never edited or regenerated. When
  version 2 arrives, this test proves the upgrade from 1, and a version-2
  fixture joins it."
- [ ] **Step 3: Run it; it passes** (the code is Task 3's). Then change one
  expected value by hand, run it, see it fail, and put the value back. This
  proves the test reads the file.
- [ ] **Step 4: Commit** `F10: the version-1 upgrade scaffold`.

### Task 5: The board follows a replaced design

**Files:**
- Modify: `src/app/sceneitems.h`, `src/app/sceneitems.cpp`,
  `src/app/editorscene.h`, `src/app/editorscene.cpp`, `tests/CMakeLists.txt`
  (`add_gui_test(tst_files gui/tst_files.cpp gui/editorhelpers.cpp
  gui/testsettings.cpp gui/menuclicks.cpp)`)
- Create: `tests/gui/tst_files.cpp` (with the ported helpers, which later
  tasks use)

**Interfaces:**
- Produces:

```cpp
// sceneitems.h, PartItem
[[nodiscard]] const QString &path() const; // the picture it was made with
// editorscene.h, EditorScene
// Before the design is replaced: clears the selection and cancels a move and a pipe in progress;
// the pipe tool stays as it is.
void dropTransientState();
```

`sync()` deletes and recreates the item of a kept id whose picture path
differs from the item's `path()`, for parts and fixtures alike.

- [ ] **Step 1: Write the tests in `tst_files`:**
  - `replacedIdGetsItsOwnPicture`:
    - The window's `p1` is a `ball-valve` on the cold line, and its `f1` a
      `kitchen-mixer`. Another project has `p1` as a `meter` and `f1` as a
      `washing-machine`.
    - After `window->project().replace(other)`, the scene's `p1` item has
      the meter picture's path and shows a litres reading. It has no
      handle: `handleTarget(0)` is empty.
    - The scene's `f1` has the washing machine's path.
  - `dropTransientStateClearsSelectionAndPipe`:
    - Select a part through a click, and turn the Pipe tool on with an
      outlet clicked.
    - `dropTransientState()` emits `selectionChangedTo("")`. The
      properties panel shows nothing, `pipeTool()` stays true, and the pipe
      instruction is back to its first step.
- [ ] **Step 2: Stubs:** `path()` returns `{}`, and `dropTransientState()`
  is empty. Run `tst_files`: both fail on their assertions.
- [ ] **Step 3: Implement** the getter, the recreation in `sync()`, and
  `dropTransientState()` with the existing `cancelMove`, `cancelPipe` and
  `select(QString())`, and the joint and pipe selections cleared.
- [ ] **Step 4: Run `tst_files`, then the full suite:** all pass.
  Screenshot `f10-replaced-picture` and look at it.
- [ ] **Step 5: Commit** `F10: the board follows a replaced design`.

### Task 6: Save, Save As and the title

**Files:**
- Create: `src/app/filesuffix.h`, `src/app/filesuffix.cpp` (ported)
- Modify: `src/app/CMakeLists.txt`, `src/app/mainwindow.h`,
  `src/app/mainwindow.cpp`, `src/app/settings.h`, `src/app/settings.cpp`,
  `src/app/propertiespanel.h`, `src/app/propertiespanel.cpp`,
  `src/core/useraction.h`, `translations/*.ts`
- Test: `tests/gui/tst_files.cpp`, `tests/gui/tst_gate.cpp`,
  `tests/gui/tst_mainwindow.cpp:59`, `tests/gui/tst_preferences.cpp:268`

**Interfaces:**
- Produces:

```cpp
// useraction.h, UserAction::Kind, after Redo
New,  // File > New
Open, // File > Open… and Open Recent
Save, // File > Save and Save As…
// filesuffix.h, ported unchanged but for the title "HydroBench"
[[nodiscard]] QString withSuffix(QWidget *parent, const QString &path, const QString &suffix);
// propertiespanel.h, public
// Sends a value typed into the set point or length box but not yet confirmed, as Enter would.
void sendTypedValues();
// mainwindow.h, public
[[nodiscard]] QString filePath() const; // "" until the unit is saved or opened
```

- The settings above (`savedFileFolder` and `saveFileFolder`).
- The useraction.h comment "Selecting, viewing, language and theme never
  ask" gains "nor does Quit".

- [ ] **Step 1: Change the two approved assertions** to the new titles
  (Global Constraints).
- [ ] **Step 2: Write the tests in `tst_files`:**
  - `fileMenuComesFirst`: the first menu bar action is `fileMenu`'s.
  - `saveAsWritesTheFileAndNamesTheWindow`:
    - Place a ball valve through the editor. The title is
      `Untitled* — HydroBench`.
    - Save As, typing `kitchen` in `saveDialog`: `kitchen.hydro` exists in
      the folder, and `openProject` of it gives a design that passes
      `compareDesigns` with the window's.
    - The title is `kitchen.hydro — HydroBench`, and the undo stack is
      clean.
    - Screenshot `f10-saved`.
  - `saveWritesToTheSameFile`: after that, place a second part and click
    Save. No dialog shows, the file holds two parts, and the title has no
    `*`.
  - `saveOnUntitledIsSaveAs`: Save on a new unit opens `saveDialog`.
  - Ported from Electricity's tests of the same name, adapted to `.hydro`:
    `saveAsAddsSuffixBeforeAskingToReplace`,
    `saveAsAddsSuffixToNameWithDot` (`ул. Абая 10` becomes
    `ул. Абая 10.hydro`), `saveAsAsksBeforeReplacingDottedName` and
    `failedSaveKeepsUntitled`.
    - In `failedSaveKeepsUntitled`, `fileErrorBox`'s text starts with
      `Can't save `, and the title stays `Untitled* — HydroBench`.
  - `saveWritesTypedValue`:
    - On a saved unit with a reducer, select the reducer and type `3.5`
      into `setPointSpin` without Enter.
    - Ctrl+S: the file's reducer has set point 3.5, and the undo stack is
      clean.
  - `undoBackToTheSavedPointClearsTheStar`: after a save, one edit gives
    `*`, and Undo takes it away.
  - `titleFollowsLanguage`: in ru the title is `Без имени — HydroBench`,
    in kk `Атаусыз — HydroBench`, and back to English.
  - `saveAsUsesTheLastFolder`: `saveDialog`'s directory is
    `Settings::savedFileFolder()`. After a save to a subfolder, that
    subfolder is saved as the folder.

  In `tst_gate`, `saveAsksTheGate`: with the gate refusing, Save and
  Save As each ask once with `Kind::Save` through the existing `askedOnce`.
  No dialog shows, and the status bar shows the refusal.
- [ ] **Step 3: Stubs:** `withSuffix` returning `path`, `sendTypedValues`
  empty, the settings functions returning `{}`, the Kind values and
  `filePath()` returning `{}`. Add no menu or actions yet; the tests find
  them by name with `QVERIFY`, so they fail rather than crash. Run
  `tst_files`, `tst_gate`, `tst_mainwindow` and `tst_preferences`: the new
  and changed tests fail on their assertions.
- [ ] **Step 4: Implement:**
  - The File menu first in the bar, with Save and Save As and a separator
    above them. Later tasks add the rest.
  - `save`, `saveAs`, `saveTo` and `chooseFile` ported:
    - the filter "HydroBench projects (*.hydro)";
    - the default suffix `hydro`, and the system's dialog where there is
      one;
    - the dialog starts in `savedFileFolder()`;
    - `saveFileFolder` after a successful save.
  - `showFileError` ported.
  - `updateTitle`, called on `cleanChanged`, on a file path change and in
    `retranslateUi`.
  - The gate through `m_editor->allowed`.
  - `sendTypedValues` before saving.
  - Run `update_translations`, and fill in ru and kk from the table.
- [ ] **Step 5: Run those four tests, then the full suite:** all pass. Look
  at `f10-saved` and the dialogs' screenshots.
- [ ] **Step 6: Commit** `F10: Save, Save As and the title`.

### Task 7: The unsaved prompt, close and Quit

**Files:**
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`,
  `translations/*.ts`
- Test: `tests/gui/tst_files.cpp`

**Interfaces:**
- Produces (`mainwindow.h`):
  - `void closeEvent(QCloseEvent *event) override;` (protected);
  - a private `bool maybeSave(); // false if the user cancelled, or chose
    Save and it didn't happen`, which Task 8 and Task 9 call.

- [ ] **Step 1: Write the tests in `tst_files`,** each closing through
  `window->close()` inside `onModal`:
  - `closeWithoutEditsDoesNotAsk`: no prompt, and the window closes.
  - `closeAsksAboutUnsavedChanges`:
    - After an edit, the prompt's text is `Save changes to the new
      project?`. Screenshot `f10-prompt`.
    - Cancel: `close()` returns false, and the window stays visible.
    - Esc does the same.
    - Don't Save: the window closes, and no file was written.
  - `closeAsksWithTheFileName`: on a saved, then edited `kitchen.hydro`,
    the text is `Save changes to kitchen.hydro?`.
  - `valveClickIsNotAChange`: on a saved unit, a click on a ball valve's
    handle opens it (`isOpen`). The undo stack stays clean, the title has
    no `*`, and close doesn't ask.
  - Ported from Electricity's tests of the same names:
    `saveFromQuestionOnUntitledOpensSaveAs` (the file is written, and the
    window closes), `saveFromQuestionSavesThenContinues`,
    `cancelledSaveAsCancelsClose` and `failedSaveCancelsClose`.
  - `closeAsksAboutTypedValue`: on a saved unit, type `3.5` into
    `setPointSpin` without Enter, then close: the prompt shows.
  - `quitClosesTheWindow`: `quitAction` (Ctrl+Q) on a modified unit shows
    the prompt. Don't Save closes the window.
- [ ] **Step 2: Stubs:** `closeEvent` accepts, `maybeSave` returns true,
  and `quitAction` is added with no connection. Run `tst_files`: the new
  tests fail on their assertions.
- [ ] **Step 3: Implement:**
  - `maybeSave`, ported:
    - `sendTypedValues` first, then the clean check;
    - Save, Don't Save and Cancel with the object names above, Save the
      default and Esc as Cancel.
  - `closeEvent`.
  - Quit, with a separator above it, connected to `close()`.
  - Translations.
- [ ] **Step 4: Run `tst_files`, then the full suite:** all pass. Look at
  `f10-prompt`.
- [ ] **Step 5: Commit** `F10: the unsaved prompt, close and Quit`.

### Task 8: New and Open

**Files:**
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`,
  `translations/*.ts`
- Test: `tests/gui/tst_files.cpp`, `tests/gui/tst_gate.cpp`

**Interfaces:**
- Consumes: `Project::replace` (Task 1), `Simulation::reset` (Task 2),
  `openProject` (Task 3), `EditorScene::dropTransientState` (Task 5),
  `maybeSave` (Task 7).
- Produces (`mainwindow.h`, public):

```cpp
// Opens the file as File > Open… does, without asking about unsaved changes; false, after a
// message, if it is missing, newer or damaged, with everything left as it was.
bool openFile(const QString &path);
```

  - A missing file shows "Can't find %1; it was moved or deleted."
  - On success, `saveFileFolder` gets the file's folder.
  - The takeover order:
    1. `m_scene->dropTransientState()`;
    2. `m_simulation->reset()`;
    3. `m_project->replace(source)`;
    4. `m_undoStack->clear()`;
    5. set the file path and the title;
    6. `statusBar()->clearMessage()`.
  - New is the same takeover with an empty project and no path.

- [ ] **Step 1: Write the tests in `tst_files`:**
  - `newStartsEmptyAndFresh`:
    - Build a unit and Save As, so the undo stack is clean. Click Pause,
      open a valve so a meter counts, step time with ×1 and Pause, and
      choose New. It doesn't ask: the valve click is no change.
    - Every list of the design is empty, and the undo stack's count is 0.
    - The title is `Untitled — HydroBench`.
    - `elapsed()` is 0, and `puddles()` is empty.
    - Pause is still checked.
    - Screenshot `f10-new`.
  - `openRestoresTheDesign`:
    - Save the unit, keep a snapshot (`Project snapshot(catalog);
      snapshot.replace(window->project())`), choose New, and Open the file
      through `openDialog`.
    - `compareDesigns(window->project(), snapshot)` passes, the title names
      the file without `*`, and the undo stack's count is 0.
    - Screenshot `f10-opened`.
  - `openedPartsGetFreshIds`: after Open, a placed part's id is past every
    part id in the file.
  - `openRefusesDamagedAndNewerFiles`:
    - With a modified window, write `newer.hydro` (version 2) and
      `damaged.hydro` (`"{"`) by hand, and open each with Don't Save.
    - `fileErrorBox` reads `newer.hydro was saved by a newer version of
      HydroBench. Update the app to open it.`, then `damaged.hydro is not a
      HydroBench project file, or it is damaged.`.
    - The design, the undo count, the title (still `*`) and `filePath()`
      are unchanged.
    - Screenshot `f10-damaged`.
  - `openNeverLoadsHalfAUnit`: a file whose parts are fine but whose second
    pipe takes a taken outlet. The window's design is unchanged.
  - `newAndOpenDropSelectionAndPipe`: with a part selected and a pipe in
    progress, New clears the selection and the properties panel. The Pipe
    tool stays on with nothing started.
  - `newAsksAboutUnsavedChanges`: after an edit, New shows the prompt.
    Cancel keeps the design, and Don't Save empties it.
  - `failedOpenAfterDontSaveKeepsEdits`: ported. The edits stay, and the
    title keeps `*`.
  - `dialogsStartInTheLastFolder`: ported. `openDialog` starts in the folder
    of the last save.
  - `undoAfterOpenDoesNothing`: after Open, `undoAction` is disabled, and
    Ctrl+Z on the canvas leaves the design equal to the snapshot.

  In `tst_gate`, `newAndOpenAskTheGate`: refused, New and Open each ask
  once with their kind, show no prompt or dialog, and change nothing.
- [ ] **Step 2: Stubs:** the New and Open actions with no connections, and
  `openFile` returning false. Run `tst_files` and `tst_gate`: the new tests
  fail on their assertions.
- [ ] **Step 3: Implement:**
  - New and Open in the menu above Save, with the gate, `maybeSave` and
    `chooseFile(false)` (the dialog `openDialog`, `ExistingFile`).
  - `openFile` and the takeover, ported.
  - Translations.
- [ ] **Step 4: Run `tst_files` and `tst_gate`, then the full suite:** all
  pass. Look at `f10-new`, `f10-opened` and `f10-damaged`.
- [ ] **Step 5: Commit** `F10: New and Open`.

### Task 9: Open Recent

**Files:**
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`,
  `src/app/settings.h`, `src/app/settings.cpp`, `translations/*.ts`
- Test: `tests/gui/tst_files.cpp`, `tests/gui/tst_gate.cpp`

**Interfaces:**
- Produces: `savedRecentFiles` and `saveRecentFiles` (Global Constraints).
- `openFile` and `saveTo` both put the file at the top of the list.

- [ ] **Step 1: Write the tests in `tst_files`:**
  - `fileMenuItemsInOrder`: the menu bar titles are `File, Edit, View,
    Settings, Language`.
    - The File menu holds `newAction`, `openAction`, `recentMenu`'s action,
      a separator, `saveAction`, `saveAsAction`, a separator and
      `quitAction`.
    - The shortcuts are as in Global Constraints.
    - Screenshot `f10-file-menu`.
  - `recentMenuDisabledWhenEmpty`.
  - `recentListsOpenedAndSavedFiles`:
    - Save `a.hydro`, Save As `b.hydro`, and Open `a.hydro`. The entries
      read `a.hydro, b.hydro`.
    - Each status tip is the native absolute path.
    - After saving ten files, the list holds eight, newest first.
  - `openRecentOpensTheFile`.
  - `openRecentAsksAboutUnsavedChanges`: Cancel keeps the design.
  - `missingRecentFileIsRemoved`:
    - Delete the file on disk, then choose its entry on a modified window.
      No prompt shows.
    - `fileErrorBox` reads `Can't find a.hydro; it was moved or deleted.`
    - The entry is gone, and the design is unchanged.
  - `damagedRecentFileStays`: the damaged message shows, and the entry
    stays.

  In `tst_gate`, `openRecentAsksTheGate`: refused, it asks once with
  `Kind::Open` and changes nothing.
- [ ] **Step 2: Stubs:** `recentMenu` empty and enabled, and the settings
  returning `{}`. Run `tst_files` and `tst_gate`: the new tests fail on
  their assertions.
- [ ] **Step 3: Implement:**
  - `addRecentFile` and `rebuildRecentMenu`, ported, with the existence
    check before `maybeSave`.
  - The settings.
  - Translations.
- [ ] **Step 4: Run `tst_files` and `tst_gate`, then the full suite:** all
  pass. Look at `f10-file-menu`.
- [ ] **Step 5: Commit** `F10: Open Recent`.

### Task 10: Opening a file at launch

**Files:**
- Modify: `src/app/appsetup.h`, `src/app/appsetup.cpp`, `src/app/main.cpp`
- Test: `tests/gui/tst_files.cpp`

**Interfaces:**
- Consumes: `MainWindow::openFile` (Task 8).
- Produces (`appsetup.h`):

```cpp
// Opens arguments[1], when there is one, as File > Open… would; the rest are ignored. arguments
// is QApplication::arguments(), which Windows gives in Unicode; never argv.
void openFileOnLaunch(MainWindow &window, const QStringList &arguments);
```

  - `main.cpp` calls `openFileOnLaunch(window,
    QApplication::arguments())` right after `window.show()`.

- [ ] **Step 1: Write the tests in `tst_files`,** each on a fresh,
  unmodified window:
  - `launchOpensTheFile`: `{ "hydrobench", <abs path to kitchen.hydro> }`.
    The design equals the saved one, the title is `kitchen.hydro —
    HydroBench`, and the file is first in Open Recent.
  - `launchWithoutAFileStartsEmpty`: `{ "hydrobench" }`. No modal shows,
    and the title is `Untitled — HydroBench`.
  - `launchWithAMissingFileSaysSo`: the "Can't find" message, the board
    empty and the title untitled.
  - `launchWithADamagedFileSaysSo`.
  - `launchOpensOnlyTheFirstFile`: two paths. The first is open, and only
    it is in Open Recent.
  - `launchWithACyrillicPath`: `ул. Абая 10.hydro` opens.
  - `launchWithARelativePathJoinsRecentOnce`:
    - Set the current directory to the temporary folder, and launch with
      `kitchen.hydro`. Then Save: the file path is absolute.
    - Open Recent holds the file once, as its absolute path.
    - Restore the current directory.
- [ ] **Step 2: Stub** `openFileOnLaunch` as empty. Run `tst_files`: the
  new tests fail on their assertions, all but
  `launchWithoutAFileStartsEmpty`.
- [ ] **Step 3: Implement it** and the line in `main.cpp`.
- [ ] **Step 4: Run `tst_files`, then the full suite:** all pass.
- [ ] **Step 5: Commit** `F10: opening a file at launch`.

### Task 11: Acceptance: the scenario, ADR 0026, the roadmap, smoke test and gates

**Files:**
- Create: `docs/adr/0026-project-files.md`
- Modify: `docs/adr/README.md`, `docs/roadmap.md`
- Test: `tests/gui/tst_files.cpp`

- [ ] **Step 1: Write `roadmapScenario` in `tst_files`,** the design's
  scenario, through the UI.
  - **The unit:**
    - Placed through the editor: a cold line of `ball-valve`, `reducer`
      and `check-valve`, `manifold-2` and `manifold-cap`.
    - The reducer's set point set to 3.5 in `setPointSpin`, and the check
      valve flipped with `flipAction`.
    - One joint selected and set in the panel to the union way
      (`jointWayCombo`) with a non-default sealing (`sealCombo_1`).
    - A `kitchen-mixer` piped from cold outlet 1 with the Pipe tool; the
      pipe's system and length changed in the panel.
  - **The steps:**
    1. Save As `scenario.hydro`. The title names it.
    2. Click Pause, open the ball valve, and run 5 s at ×1. New: the
       design and the water are fresh.
    3. Open the file: `compareDesigns` with the snapshot taken after the
       save passes, and a part placed next gets an id past every id in the
       file. Undo that placement.
    4. Move a part: the title has `*`. Close: the prompt names
       `scenario.hydro`. Cancel keeps the window open. Close again and
       answer Save: the window closes, and the file reopened with
       `openProject` has the moved part.
    5. The v1 fixture opens through `openFile`.
  - Screenshots `scenario-1-saved`, `scenario-2-new`, `scenario-3-opened`,
    `scenario-4-prompt`, plus the File menu and the prompt in `ru` and
    `kk`.
- [ ] **Step 2: Run it.** It should pass on the code of Tasks 1–10. If it
  fails, the code is wrong: find the cause with
  superpowers:systematic-debugging and fix the code, not the test.
- [ ] **Step 3: Write ADR 0026, "Project files",** in the template's form,
  standing on its own. It covers:
  - the format and version 1, with the layout above;
  - catalog ids, never names, so a file doesn't depend on the language;
    catalog ids become part of the format, and later features add ids but
    never rename or remove one without an upgrade step;
  - ids kept, and counters past the file's;
  - the upgrade steps and the frozen v1 fixture;
  - reading through the model's own `add…` calls into a fresh project,
    then `Project::replace`; a refused file changes nothing;
  - atomic saves;
  - unknown keys ignored, everything written always;
  - the design only, never live state; New and Open reset it with
    `Simulation::reset`, the undo stack is emptied, and the scene drops its
    transient state and recreates an item whose id now names a different
    part;
  - only the undo stack counts as a change, and typed values count;
  - the title built by hand, not with `[*]`;
  - the recent list (8, absolute paths) and the last folder;
  - the launch path from `QApplication::arguments()`;
  - New, Open and Save as user actions.

  Rejected: copying the model's internals with a separate validator; a
  binary format; Qt's `[*]` placeholder; a command-line parser. It amends
  ADR 0018 (the new user actions). Add its row to `docs/adr/README.md`, and
  "amended by 0026" to 0018's row.
- [ ] **Step 4: Update the roadmap:**
  - F10's entry gets its design and plan links, as F09's has.
  - F13's entry gains "From F10: a file given at launch opens over the
    empty board; decide whether the tutorial starts then."
  - F10's status becomes ☑.
- [ ] **Step 5: Smoke-test the real binary:**
  - `cmake --build build`, then `xvfb-run -a -s "-screen 0 1600x900x24" sh
    -c './build/hydrobench tests/core/data/v1-unit.hydro & sleep 3; import
    -window root build/screenshots/app-f10.png; kill $!'`.
  - Use a settings folder with a saved language
    (`XDG_CONFIG_HOME=<scratch>`, holding `hydrobench/hydrobench.ini` with
    `language=en`), so the first-launch chooser doesn't cover the window.
  - Look at the screenshot: the fixture's unit is on the board.
- [ ] **Step 6: Run the gates:**
  - `scripts/quality_gates.sh` is green.
  - `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
  - The Clang build of `docs/windows-ci.md` ("Before a push") builds and
    passes ctest.
  - The full suite passes.
  - Look at every `f10-*.png`.
- [ ] **Step 7: Commit** `F10: scenario test, ADR 0026; mark F10 done`.
