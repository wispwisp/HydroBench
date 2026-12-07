# F01 Project Skeleton Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** an empty, dark HydroBench main window built as one static binary, with
the core unit test, the offscreen GUI test with screenshots, the Xvfb smoke test
and all six quality gates working. The foundation ADRs come first.

**Architecture:** a CMake project with three targets:
- `hydrocore`: a static library that links Qt Core only;
- `hydrobench_lib`: a static library with every app source;
- `hydrobench`: the executable, `main.cpp` only.

Tests are Qt Test executables registered with CTest through `add_core_test` and
`add_gui_test`, which later features reuse. Most files are ported from the
Electricity reference app in `electricity/` (git-ignored), cut down to F01 and
renamed.

**Tech Stack:**
- C++20.
- Qt 6.12.0, static, in `/opt/qt`. `CMAKE_PREFIX_PATH` is already set in the
  container.
- CMake 3.28 and Ninja, GCC 13.3.
- Qt Test.
- clang-format and clang-tidy 18, cppcheck 2.13.
- Xvfb, ImageMagick `import`, gdb.

**Execution:** subagent-driven (owner, 2026-12-04).

**Spec:**
- `docs/superpowers/specs/2026-12-07-f01-project-skeleton-design.md`, the F01
  short design;
- `docs/roadmap.md`, section F01;
- `docs/superpowers/specs/2026-12-04-hydrobench-design.md`, especially
  "Building on Electricity" and "Builder's calls".

## Global Constraints

- **Language and build:** C++20 with `CMAKE_CXX_EXTENSIONS OFF`,
  `cmake_minimum_required(VERSION 3.22)`, and the Ninja generator.
- **Qt version:** exactly 6.12.0. Configuration fails on any other version.
- **Warnings** on every project target:
  - GCC/Clang: `-Wall -Wextra -Wpedantic -Wshadow -Werror`;
  - MSVC: `/W4 /WX /permissive-`;
  - `CMAKE_MSVC_RUNTIME_LIBRARY` = `MultiThreaded$<$<CONFIG:Debug>:Debug>`.
- **Layering:** `hydrocore` links only `Qt6::Core` and never includes app
  headers.
- **Includes** are rooted at `src/`: `#include "core/version.h"`,
  `#include "app/mainwindow.h"`.
- **SPDX headers:**
  - every C++ file starts with `// SPDX-License-Identifier: GPL-3.0-or-later`;
  - CMake, shell and YAML files start with
    `# SPDX-License-Identifier: GPL-3.0-or-later`;
  - JSON and Markdown files are exempt.
- **Strings:** user-visible strings use `tr()`, except the product name
  "HydroBench".
- **Qt modules:** link only `Qt6::Core`, `Qt6::Widgets`, and `Qt6::Test` for
  tests. Svg, PrintSupport and LinguistTools come with later features.
- **Window:**
  - title "HydroBench";
  - default size 1280×800;
  - a dock titled "Components", 300 px wide, on the left;
  - status bar "Ready";
  - no menus and no light theme (those are F03).
- **Linux runtime dependencies** of the release binary: no `libQt*`,
  `libstdc++`, `libgcc_s` or `libwayland-*`.
- **Build directories:** `build/` (preset `dev`), `build-asan/` (`asan`),
  `build-release/` (`release`). Executables go to the build directory's root,
  so `./build/hydrobench` works.
- **Red/green (CLAUDE.md):** a red test must fail on its assertion. A compile
  error is not red, so each task first adds a stub that compiles and returns
  the wrong value.
- **Porting (ADR 0007):**
  - read the Electricity file named in a step, then write the HydroBench
    version: renamed, cut to what F01 needs, and simple;
  - never copy a file in whole without reading it;
  - nothing in the repo links into or includes from `electricity/`.
- **Before every commit:** run `clang-format -i` on the touched C++ files.
- **Committing:** the container has no git identity. Commit as the latest
  commit's author, with `git -c user.name="$(git log -1 --format=%an)" -c
  user.email="$(git log -1 --format=%ae)" commit …`. Commit messages end with
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- **Branch:** work on the branch `f01-skeleton`, created from `main`.
- **Off limits:** never edit `CLAUDE.md`. Ignore
  `build_claudecode_isolation_container.sh`,
  `run_claudecode_isolation_container.sh` and `claudecode.dockerfile`.

## Review Focus

1. **A small laptop screen (1366×768, common in the target market).** A
   1280×800 window plus its frame doesn't fit, so it must start maximized
   there. Pinned by `startsMaximizedOnlyOnSmallScreens` (Task 3).
2. **The user closes the Components panel.** There is no View menu to bring
   it back, so the dock must not be closable or floatable. Pinned in
   `launchesMainWindow` (Task 3).
3. **A PC without DejaVu (any Windows machine).** The UI must use DejaVu Sans
   from the embedded resource. Pinned in
   `appliesDarkFusionThemeAndEmbeddedFont` (Task 4), which loads the fonts
   from `:/fonts/`. A system copy can't fake that.
4. **Kazakh text.** The app font must contain ә ғ қ ң ө ұ ү һ і. Pinned in
   `appliesDarkFusionThemeAndEmbeddedFont` (Task 4).
5. **The binary on another Linux desktop.** It must not need Qt, libstdc++
   or Wayland client libraries. Qt links its Wayland helper plugins by
   default, so they are excluded. Pinned by the `ldd` check (Task 5).

---

### Task 1: Foundation ADRs and the ignore rule that hides one of them

**Files:**
- Modify: `.gitignore`, line 31 (`*build-*`)
- Create: `docs/adr/README.md`, `docs/adr/0000-template.md`, and
  `docs/adr/0001-record-architecture-decisions.md` through
  `docs/adr/0009-build-ci-distribution.md` (names below)

**Interfaces:**
- Produces: ADR numbers that later tasks cite: 0003 (toolchain) in the Qt pin
  message, 0009 (build, CI, distribution) in the CMake comments, and 0008
  (testing and quality gates) in the gates script.

- [ ] **Step 1: Stop ignoring ADR 0009**

Replace `*build-*` with `/build-*/` in `.gitignore`.
Run: `git check-ignore -q docs/adr/0009-build-ci-distribution.md; echo $?` → `1`.
Run: `git check-ignore -q build-asan/x; echo $?` → `0`.

- [ ] **Step 2: Write the template and the nine ADRs**

Port `electricity/docs/adr/0000-template.md` as is. Each ADR uses that
template: Status `Accepted`, Date `2026-12-04`, and Context, Decision,
Rejected alternatives, Consequences. Each one stands alone and never links
into `electricity/`. Base each on the Electricity ADR named in brackets,
rewritten for HydroBench. Each must record:

| File | Must record |
|---|---|
| `0001-record-architecture-decisions.md` [0001] | ADRs in `docs/adr/`, numbered, indexed in `README.md` in the same commit; superseded, never rewritten; one for every non-obvious decision (CLAUDE.md). |
| `0002-license-gplv3.md` [0002] | The app is GPL-3.0-or-later (the repo's `LICENSE`), so statically linked LGPL Qt stays compliant; SPDX header rule from Global Constraints; About dialog notices come in F20. |
| `0003-toolchain.md` [0003, 0041] | C++20 without extensions or modules; Qt 6.12.0 static, pinned exactly in the container, `cmake/QtVersion.cmake` and (from F02) CI's Qt build; a patch bump changes all three at once; a new minor version needs an ADR (it drops Windows 10); CMake ≥ 3.22 + Ninja; GCC 13+ / MSVC 2022; warnings from Global Constraints, `-Wshadow` included so GCC catches what MSVC's C4458 does; static MSVC runtime; the source layout (`src/core`, `src/app`, `resources`, `translations`, `tests/core`, `tests/gui`, `scripts`, `cmake`, `docs`). |
| `0004-dependencies.md` [0004] | Runtime: only static Qt, with each module and the feature that brings it (Core, Widgets, Test now; Svg F04; PrintSupport F16–F17; LinguistTools F03); embedded DejaVu Sans 2.37 for Kazakh coverage and identical rendering; the build, quality and test tools; Linux libraries still linked dynamically; rejected: JSON/format/test libraries, Eigen (the hydraulic matrices are small), system fonts. |
| `0005-ui-qt-widgets-graphics-view.md` [0005] | Qt Widgets shell, the cabinet editor on a `QGraphicsScene` with SVG-rendered items; rejected Qt Quick (two languages, harder headless tests, heavier static build). |
| `0006-core-and-app-layering.md` [0006] | `hydrocore` (Qt Core only): model, catalog, simulation, files, tutorial logic; `hydrobench_lib` (Widgets): all UI; `hydrobench`: `main.cpp`; the app depends on core, never the reverse; includes rooted at `src/`. |
| `0007-porting-from-electricity.md` [none: new] | The rules from the design's "Building on Electricity": port per feature, rename, drop electrical parts, keep code simple; ported tests first, failing on an assertion against a stub; HydroBench docs never link into `electricity/`, which git ignores until F20 checks nothing refers to it; rejected: copy everything then convert, and a shared library. |
| `0008-testing-and-quality-gates.md` [0018, 0031's clang-tidy rule] | Qt Test; layers: core unit tests (label `core`), offscreen GUI scenario tests (label `gui`) on one 1600×900 screen at 96 dpi from `tests/gui/offscreen.json`, screenshots in `build/screenshots/<test>-<step>.png`, the Xvfb smoke test; red fails on an assertion; the six gates in order (build, ctest, clang-format, clang-tidy, cppcheck, asan core tests); clang-tidy checks every file when `CI=true` or without `origin/main`, otherwise the files changed since `origin/main` plus the `.cpp` beside each changed header. |
| `0009-build-ci-distribution.md` [0019] | Presets and build directories from Global Constraints; release binary with static libstdc++/libgcc; Wayland helper, image format, icon engine and EglFS plugins excluded; executables at the build root; the allowed Linux runtime libraries (glibc, libGL/libEGL, X11/xcb, xkbcommon, fontconfig, freetype); GitHub Actions on Linux and Windows with cached static Qt (F02); releases on tags (F20). |

`README.md` gets the index table (`| # | Decision | Summary | Status |`), with a
one-line summary per ADR, under one paragraph saying to read the index before
changing architecture.

- [ ] **Step 3: Check the links and the index**

Run: `cd docs/adr && grep -o '([0-9]\{4\}-[a-z0-9-]*\.md)' README.md | tr -d '()' | while read f; do [ -f "$f" ] || echo "missing $f"; done; ls 0*.md | wc -l; grep -rl '](\(\.\./\)*electricity' . ; cd -`
Expected: no `missing` lines, then `10`, and no file listed by the last grep,
which looks for links into `electricity/`. ADR 0007 may name the folder, but
it must not link into it.

- [ ] **Step 4: Commit**

```bash
git add .gitignore docs/adr
git commit -m "F01: foundation ADRs; stop ignoring docs named *build-*"
```

---

### Task 2: CMake skeleton, core library and core test

**Files:**
- Create: `CMakeLists.txt`, `CMakePresets.json`, `cmake/QtVersion.cmake`,
  `.clang-format`, `.clang-tidy`
- Create: `src/core/CMakeLists.txt`, `src/core/version.h`,
  `src/core/version.cpp`
- Create: `tests/CMakeLists.txt`, `tests/core/tst_version.cpp`

**Interfaces:**
- Produces: `QString appVersion();` in `src/core/version.h`. It returns
  `PROJECT_VERSION` from `project(hydrobench VERSION 0.1.0 LANGUAGES CXX)`,
  passed to `version.cpp` as the private definition
  `HYDROBENCH_VERSION="${PROJECT_VERSION}"`.
- Produces: target `hydrocore` (STATIC, `PUBLIC Qt6::Core`, `PUBLIC` include
  directory `${PROJECT_SOURCE_DIR}/src`).
- Produces: CMake function `add_core_test(name source...)` in
  `tests/CMakeLists.txt`. It calls `qt_add_executable`, links `hydrocore` and
  `Qt6::Test`, then `add_test(NAME name COMMAND name)` with label `core`.

- [ ] **Step 1: Port the formatting and analysis configs**

Port `electricity/.clang-format` and `electricity/.clang-tidy` unchanged
(the SPDX line stays). Change one comment, so that the format file's
reference reads "(ADR 0008)".

- [ ] **Step 2: Write the failing core test, the build files and a stub**

`tests/core/tst_version.cpp` is ported from Electricity's: class
`TestVersion`, run with `QTEST_APPLESS_MAIN`.

```cpp
void TestVersion::versionIsSemantic()
{
    static const QRegularExpression semver(QStringLiteral("^\\d+\\.\\d+\\.\\d+$"));
    QVERIFY2(semver.match(appVersion()).hasMatch(), qPrintable(appVersion()));
}
```

`tests/CMakeLists.txt` defines `add_core_test`, calls
`add_core_test(tst_version core/tst_version.cpp)`, and adds the pin checks:

```cmake
add_test(NAME qt_version_pin_accepts_pinned
         COMMAND ${CMAKE_COMMAND} -DQt6_VERSION=6.12.0 -P ${PROJECT_SOURCE_DIR}/cmake/QtVersion.cmake)
add_test(NAME qt_version_pin_rejects_other
         COMMAND ${CMAKE_COMMAND} -DQt6_VERSION=6.13.0 -P ${PROJECT_SOURCE_DIR}/cmake/QtVersion.cmake)
set_tests_properties(qt_version_pin_rejects_other PROPERTIES
                     PASS_REGULAR_EXPRESSION "Qt 6.12.0 is required")
set_tests_properties(qt_version_pin_accepts_pinned qt_version_pin_rejects_other PROPERTIES LABELS cmake)
```

The root `CMakeLists.txt` is a port of Electricity's root file, keeping only:
- `project(...)`;
- the C++20 settings and the MSVC runtime;
- `find_package(Qt6 REQUIRED COMPONENTS Core Widgets Test)`;
- `include(cmake/QtVersion.cmake)`;
- `qt_standard_project_setup()`;
- the warnings from Global Constraints;
- `enable_testing()`;
- `add_subdirectory(src/core)` and `add_subdirectory(tests)`.

`CMakePresets.json` is ported from Electricity's unchanged (`dev`, `asan`,
`release`; version 3).

The stubs:
- `cmake/QtVersion.cmake` holds only its SPDX line;
- `src/core/CMakeLists.txt` builds `hydrocore` as in Interfaces, but without
  the version definition;
- `version.cpp` returns `{}`.

- [ ] **Step 3: Run to verify it fails on the assertions**

Run: `cmake --preset dev && cmake --build build && ctest --test-dir build --output-on-failure`
Expected: two of three tests fail:
- `tst_version` FAILS on `QVERIFY2` with an empty message;
- `qt_version_pin_rejects_other` FAILS, because its regular expression isn't
  matched;
- `qt_version_pin_accepts_pinned` passes.

- [ ] **Step 4: Implement the pin and the version**

`cmake/QtVersion.cmake` is a port of Electricity's. It does the following:
- sets `HYDROBENCH_QT_VERSION 6.12.0`;
- fails with `message(FATAL_ERROR "Qt ${HYDROBENCH_QT_VERSION} is required (ADR 0003), found ${Qt6_VERSION}")`
  unless `Qt6_VERSION VERSION_EQUAL` it;
- carries a comment saying it is pinned together with the container and CI's
  Qt build (from F02), and that all of them change at once.

`src/core/CMakeLists.txt` adds the `HYDROBENCH_VERSION` definition, and
`version.cpp` returns `QStringLiteral(HYDROBENCH_VERSION)`.

- [ ] **Step 5: Run to verify it passes**

Run: `cmake --preset dev && cmake --build build && ctest --test-dir build --output-on-failure`
Expected: `100% tests passed, 0 tests failed out of 3`.

- [ ] **Step 6: Format and commit**

Run: `clang-format --dry-run --Werror src/core/*.{h,cpp} tests/core/*.cpp` → no output.

```bash
git add .clang-format .clang-tidy CMakeLists.txt CMakePresets.json cmake src/core tests
git commit -m "F01: CMake skeleton, hydrocore and the core test"
```

---

### Task 3: Main window and GUI test infrastructure

**Files:**
- Create: `src/app/CMakeLists.txt`, `src/app/mainwindow.h`,
  `src/app/mainwindow.cpp`, `src/app/main.cpp`
- Create: `tests/gui/tst_mainwindow.cpp`, `tests/gui/screenshot.h`,
  `tests/gui/screenshot.cpp`, `tests/gui/offscreen.json`
- Modify: `CMakeLists.txt` (add `src/app` before `tests`),
  `tests/CMakeLists.txt` (add `add_gui_test`)

**Interfaces:**
- Consumes: `hydrocore` (Task 2).
- Produces: `class MainWindow : public QMainWindow`, with
  `explicit MainWindow(QWidget *parent = nullptr);`, in
  `src/app/mainwindow.h`. Object names:
  - `mainWindow`;
  - child `QGraphicsView` `canvasView`, the central widget, owning a
    `QGraphicsScene` parented to the window;
  - `QDockWidget` `paletteDock`.
- Produces: `bool startsMaximized(const QSize &availableScreenSize);` in
  `src/app/mainwindow.h`. It is true when the available area is smaller than
  1300×860 in either direction: the 1280×800 default plus a 20×60 frame
  allowance.
- Produces: target `hydrobench_lib` (STATIC, `PUBLIC hydrocore Qt6::Widgets`),
  and the executable `hydrobench` (`WIN32`, output at `${CMAKE_BINARY_DIR}`).
- Produces: `bool saveScreenshot(QWidget &widget, const QString &test, const QString &step);`
  in `tests/gui/screenshot.h`. It writes `widget.grab()` to
  `SCREENSHOT_DIR "/<test>-<step>.png"` and creates the folder.
- Produces: CMake function `add_gui_test(name source...)`, ported from
  Electricity's. It does the following:
  - builds the sources plus `gui/screenshot.cpp`;
  - links `hydrobench_lib` and `Qt6::Test`;
  - defines `SCREENSHOT_DIR="${CMAKE_BINARY_DIR}/screenshots"`;
  - imports the offscreen plugin with
    `qt_import_plugins(<name> INCLUDE Qt::QOffscreenIntegrationPlugin)`;
  - sets label `gui` and `WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/gui`;
  - sets `ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=offscreen.json"`.
    The path is relative because Qt splits platform arguments on `:`.

- [ ] **Step 1: Write the failing GUI test**

`tests/gui/offscreen.json` is ported unchanged from Electricity's: one
1600×900 screen at 96 dpi, dpr 1. `screenshot.h` and `screenshot.cpp` are
ported with the `QWidget` overload only.

`tests/gui/tst_mainwindow.cpp` has class `TestMainWindow`, runs with
`QTEST_MAIN`, and ends with `#include "tst_mainwindow.moc"`.

```cpp
void TestMainWindow::startsMaximizedOnlyOnSmallScreens_data()
{
    QTest::addColumn<QSize>("available");
    QTest::addColumn<bool>("maximized");
    QTest::newRow("full HD") << QSize(1920, 1040) << false;
    QTest::newRow("1600x900 minus taskbar") << QSize(1600, 860) << false;
    QTest::newRow("1366x768 laptop") << QSize(1366, 728) << true;
    QTest::newRow("narrow 1280x1024") << QSize(1280, 984) << true;
}

void TestMainWindow::startsMaximizedOnlyOnSmallScreens()
{
    QFETCH(QSize, available);
    QFETCH(bool, maximized);
    QCOMPARE(startsMaximized(available), maximized);
}

void TestMainWindow::launchesMainWindow()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QCOMPARE(window.windowTitle(), QStringLiteral("HydroBench"));
    QCOMPARE(window.size(), QSize(1280, 800));
    QVERIFY(!(window.windowState() & Qt::WindowMaximized));

    auto *canvas = window.findChild<QGraphicsView *>(QStringLiteral("canvasView"));
    QVERIFY(canvas);
    QCOMPARE(window.centralWidget(), canvas);
    QVERIFY(canvas->scene());

    auto *dock = window.findChild<QDockWidget *>(QStringLiteral("paletteDock"));
    QVERIFY(dock);
    QVERIFY(dock->isVisible());
    QCOMPARE(window.dockWidgetArea(dock), Qt::LeftDockWidgetArea);
    QCOMPARE(dock->windowTitle(), QStringLiteral("Components"));
    QVERIFY(!dock->features().testFlag(QDockWidget::DockWidgetClosable));
    QVERIFY(!dock->features().testFlag(QDockWidget::DockWidgetFloatable));
    QVERIFY(dock->width() >= 200);

    QCOMPARE(window.statusBar()->currentMessage(), QStringLiteral("Ready"));

    QVERIFY(saveScreenshot(window, QStringLiteral("f01"), QStringLiteral("main-window")));
}
```

Register it with `add_gui_test(tst_mainwindow gui/tst_mainwindow.cpp)`.

The stubs:
- `MainWindow`'s constructor only calls the base constructor;
- `startsMaximized` returns `false`;
- `main.cpp` shows a `MainWindow`;
- `src/app/CMakeLists.txt` builds both targets as in Interfaces.

- [ ] **Step 2: Run to verify it fails on the assertions**

Run: `cmake --preset dev && cmake --build build && ctest --test-dir build -R tst_mainwindow --output-on-failure`
Expected: FAIL. The two `true` rows of `startsMaximizedOnlyOnSmallScreens`
fail on `QCOMPARE`, and `launchesMainWindow` fails on the title `QCOMPARE`.

- [ ] **Step 3: Implement the main window and the executable**

Port the constructor's window shell from Electricity's `mainwindow.cpp`
(lines 55–106 and 519–522): the named constants `kDefaultSize(1280, 800)`,
`kFrameAllowance(20, 60)` and `kPaletteWidth = 300`, and `startsMaximized`.
The constructor does the following:
- sets the object name and the title `QStringLiteral("HydroBench")`;
- creates the central `canvasView` with its scene;
- creates `paletteDock`, titled `tr("Components")`, holding an empty
  `QWidget`, docked left, with `DockWidgetMovable` as its only feature,
  resized to `kPaletteWidth` with `resizeDocks`;
- shows `statusBar()->showMessage(tr("Ready"))`;
- calls `resize(kDefaultSize)`, then maximizes if `startsMaximized(screen()->availableGeometry().size())`.

`src/app/CMakeLists.txt` adds Electricity's release options to `hydrobench`:
- `-static-libstdc++;-static-libgcc` for GNU Release;
- the `qt_import_plugins(... EXCLUDE_BY_TYPE wayland-decoration-client wayland-graphics-integration-client wayland-shell-integration imageformats iconengines egldeviceintegrations)`
  block with its comment, citing ADR 0009;
- `RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}`.

- [ ] **Step 4: Run to verify it passes**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: `100% tests passed, 0 tests failed out of 4`.

- [ ] **Step 5: Inspect the screenshot**

Open `build/screenshots/f01-main-window.png` with the Read tool. Expected:
- 1280×800;
- an empty "Components" dock about 300 px wide on the left, with no close or
  float buttons;
- an empty canvas;
- "Ready" in the status bar;
- still the default light colours.

- [ ] **Step 6: Format and commit**

```bash
clang-format -i src/app/*.{h,cpp} tests/gui/*.{h,cpp}
git add CMakeLists.txt src/app tests
git commit -m "F01: main window with canvas, palette dock and status bar; GUI test infrastructure"
```

---

### Task 4: Dark Fusion theme and embedded DejaVu Sans

**Files:**
- Create: `src/app/theme.h`, `src/app/theme.cpp`, `src/app/appsetup.h`,
  `src/app/appsetup.cpp`
- Create: `resources/fonts/DejaVuSans.ttf`, `resources/fonts/DejaVuSans-Bold.ttf`
  and `resources/fonts/LICENSE-DejaVu.txt`, copied from
  `electricity/resources/fonts/`. Check with `cmp` that the two `.ttf` files
  equal `/usr/share/fonts/truetype/dejavu/`'s.
- Modify: `src/app/CMakeLists.txt`, `src/app/main.cpp`,
  `tests/gui/tst_mainwindow.cpp`

**Interfaces:**
- Consumes: `MainWindow` and `add_gui_test` (Task 3), `appVersion()`
  (Task 2).
- Produces: `namespace Theme { QPalette darkPalette(); void apply(); }` in
  `src/app/theme.h`. `apply()` sets the Fusion style first, then the dark
  palette, both application-wide; `setStyle` resets the palette. F03 adds the
  light mode.
- Produces: `void setupApplication(QApplication &app);` in
  `src/app/appsetup.h`. It does the following:
  - registers both fonts from `:/fonts/`, with a `qWarning` on failure;
  - sets "DejaVu Sans" as the application font family, keeping the
    platform's point size;
  - calls `Theme::apply()` and `app.setApplicationVersion(appVersion())`.

- [ ] **Step 1: Write the failing test**

Add `initTestCase()` to `TestMainWindow`, calling `setupApplication(*qApp);`,
and add:

```cpp
void TestMainWindow::appliesDarkFusionThemeAndEmbeddedFont()
{
    QCOMPARE(QApplication::style()->name(), QStringLiteral("fusion"));

    MainWindow window;
    const QColor windowColor = window.palette().color(QPalette::Window);
    QCOMPARE(windowColor, Theme::darkPalette().color(QPalette::Window));
    QVERIFY(windowColor.lightness() < 80);
    QVERIFY(window.palette().color(QPalette::WindowText).lightness() > 180);
    auto *canvas = window.findChild<QGraphicsView *>(QStringLiteral("canvasView"));
    QVERIFY(canvas->palette().color(QPalette::Base).lightness() < 80);

    // Loading succeeds only from the embedded resource, never from a system copy.
    QVERIFY(QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/DejaVuSans.ttf")) != -1);
    QVERIFY(QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/DejaVuSans-Bold.ttf")) != -1);
    QCOMPARE(QApplication::font().family(), QStringLiteral("DejaVu Sans"));
    QCOMPARE(QFontInfo(window.font()).family(), QStringLiteral("DejaVu Sans"));

    const QFontMetrics metrics(window.font());
    for (char32_t letter : std::u32string_view(U"әғқңөұүһіЁё"))
        QVERIFY2(metrics.inFontUcs4(letter), qPrintable(QString::number(letter, 16)));
}
```

The stubs:
- `setupApplication` does nothing;
- `Theme::darkPalette()` returns `QPalette()`;
- `Theme::apply()` does nothing;
- `src/app/CMakeLists.txt` already gets the four new sources and Step 3's
  fonts block, so the test fails on the theme and not on a missing file.

- [ ] **Step 2: Run to verify it fails on the assertion**

Run: `cmake --build build && ctest --test-dir build -R tst_mainwindow --output-on-failure`
Expected: `appliesDarkFusionThemeAndEmbeddedFont` FAILS on a theme
assertion. Either the style isn't "fusion", or the window lightness check
fails: on Linux the default style may already be Fusion, and `QPalette()`
equals the application's palette, so the first two comparisons can pass.

- [ ] **Step 3: Implement the theme, the fonts and startup**

`theme.cpp`:
- port Electricity's colour constants (window, base, text, button, accent,
  disabled text);
- port the body of `darkPalette()`, including the Disabled group;
- port `apply()` without the mode;
- drop everything else, such as editor colours and `lightPalette()`.

`src/app/CMakeLists.txt` adds the four new sources to `hydrobench_lib` and
embeds the fonts. Both are done in Step 1:

```cmake
qt_add_resources(hydrobench_lib "fonts" PREFIX "/fonts"
    BASE "${PROJECT_SOURCE_DIR}/resources/fonts"
    FILES "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans.ttf"
          "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans-Bold.ttf")
```

`main.cpp` calls `setupApplication(app)` before creating `MainWindow`.

- [ ] **Step 4: Run to verify it passes**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: `100% tests passed, 0 tests failed out of 4`.

- [ ] **Step 5: Inspect the screenshot**

Open `build/screenshots/f01-main-window.png`. Expected: Task 3's layout, now
with a dark window and canvas, and light DejaVu text in the dock title and
the status bar.

- [ ] **Step 6: Format and commit**

```bash
clang-format -i src/app/*.{h,cpp} tests/gui/*.cpp
git add src/app resources tests
git commit -m "F01: dark Fusion theme and embedded DejaVu Sans"
```

---

### Task 5: Quality gates, release binary and smoke test

**Files:**
- Create: `scripts/quality_gates.sh` (executable)
- Modify: `docs/roadmap.md` (F01 status), and any source the gates flag

**Interfaces:**
- Consumes: the presets, the targets and the CTest labels `core`, `gui` and
  `cmake` (Tasks 2–4).
- Produces: `scripts/quality_gates.sh`. It runs from any directory (it `cd`s
  to the repo root), prints `== <n>/6 <gate>` before each gate, stops at the
  first failure, and ends with `All quality gates passed`.

- [ ] **Step 1: Port the gates script**

Port `electricity/scripts/quality_gates.sh` with its six gates and its
clang-tidy file selection (ADR 0008):
- every file when `CI=true` or there is no `origin/main`;
- otherwise, the files changed since `merge-base HEAD origin/main`, plus
  untracked files, plus the `.cpp` beside each changed header.

Keep `set -euo pipefail` and the SPDX line.

- [ ] **Step 2: Run the gates and fix what they report**

Run: `scripts/quality_gates.sh`

Fix findings in the code. If one check is pure noise for Qt code, exclude it
in `.clang-tidy` with a one-line comment saying why. Never disable a whole
category, never suppress a finding without such a comment, and never weaken a
test.
Expected: last line `All quality gates passed`, exit code 0.

- [ ] **Step 3: Build the release binary and check its runtime dependencies**

Run: `cmake --preset release && cmake --build build-release && ldd build-release/hydrobench | grep -E 'libQt|libstdc\+\+|libgcc_s|wayland'; echo "exit=$?"`
Expected: no matched lines, then `exit=1`.

- [ ] **Step 4: Smoke-test both binaries under Xvfb**

Run:
```bash
LANG=C.UTF-8 xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3; import -window root build/screenshots/app.png; kill $!'
LANG=C.UTF-8 xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build-release/hydrobench & sleep 3; import -window root build/screenshots/app-release.png; kill $!'
```
Open both PNGs. Expected: the dark 1280×800 window on the 1600×900 screen,
the dock on the left, and "Ready" in the status bar. On a crash, run
`gdb -batch -ex run -ex bt --args ./build/hydrobench`.

- [ ] **Step 5: Check the SPDX headers and that nothing refers to Electricity**

Run: `git ls-files -co --exclude-standard '*.cpp' '*.h' '*.cmake' '*CMakeLists.txt' '*.sh' .clang-format .clang-tidy | xargs grep -L 'SPDX-License-Identifier: GPL-3.0-or-later'`
Expected: no output.

Run: `git ls-files -co --exclude-standard src tests cmake scripts CMakeLists.txt CMakePresets.json | xargs grep -il 'electricity\|panelcore'`
Expected: no output.

- [ ] **Step 6: Mark F01 done and commit**

In `docs/roadmap.md`, change the F01 row from `☐` to `☑`.

```bash
git add scripts docs/roadmap.md .clang-tidy src tests
git commit -m "F01: quality gates script; mark F01 done"
```
