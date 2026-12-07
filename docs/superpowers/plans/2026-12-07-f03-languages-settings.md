# F03 Languages and Settings Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the UI switches between Русский, Қазақша and English, and the theme
between dark and light, at runtime and without a restart. Both choices persist
in an INI file, and the first launch asks for the language.

**Architecture:** everything is ported from Electricity (`electricity/`,
git-ignored), renamed and trimmed. Order of work:
1. The translation build and the check that fails on missing translations.
2. Installing a language at runtime.
3. Saved settings and the light theme.
4. The menus, with the `retranslateUi` pattern (the scenario test).
5. The first-launch dialog.
6. Acceptance on the real binary.

**Tech Stack:**
- C++20 and static Qt 6.12.0 in `/opt/qt`: Widgets, Test and LinguistTools
  (`lupdate`, `lrelease`, `qt_add_translations`);
- CMake script mode for the translation check;
- `QSettings` in INI format.

**Spec:**
- `docs/superpowers/specs/2026-12-07-f03-languages-settings-design.md`, the
  F03 short design;
- `docs/roadmap.md`, section F03;
- ADRs 0004, 0005, 0006, 0007 and 0008.

## Global Constraints

- **Languages,** in this order: Russian `ru`, Kazakh `kk`, English `en`. The
  native names are `Русский`, `Қазақша` and `English`. They are never
  translated.
- **Default language:** Kazakh when `QLocale::system().language()` is
  `QLocale::Kazakh`, otherwise Russian. English systems also get Russian.
- **Settings:** `QSettings(QSettings::IniFormat, QSettings::UserScope,
  "hydrobench", "hydrobench")`. The keys are `language` (`ru`, `kk`, `en`) and
  `theme` (`dark`, `light`). Any other value counts as not saved: no
  language, dark theme.
- **Translations:**
  - `translations/hydrobench_ru.ts` and `translations/hydrobench_kk.ts`;
  - `translations/hydrobench_en.ts` for plural forms only;
  - embedded as `:/i18n/hydrobench_<code>.qm`.
- **Source language:** English, through `tr()`. Context `MainWindow` for the
  window's texts.
- **Exact translations:**

  | Source | ru | kk |
  |---|---|---|
  | Components | Компоненты | Компоненттер |
  | Ready | Готово | Дайын |
  | Settings | Настройки | Баптаулар |
  | Theme | Тема | Тақырып |
  | Dark | Тёмная | Қараңғы |
  | Light | Светлая | Ашық |
  | Language | Язык | Тіл |
  | Cancel (context `QPlatformTheme`) | Отмена | Бас тарту |

- **objectNames:**
  - `settingsMenu`, `themeMenu`, `themeAction_dark`, `themeAction_light`;
  - `languageMenu`, `languageAction_ru`, `languageAction_kk`,
    `languageAction_en`;
  - `languageDialog`, `languageHeading`, `languageButton_ru`,
    `languageButton_kk`, `languageButton_en`.
- **Menu bar,** left to right: Settings (with the Theme submenu: Dark, Light),
  then Language.
- **First-launch dialog copy:**
  - window title `HydroBench`;
  - heading `Выберите язык · Тілді таңдаңыз · Language`;
  - buttons at least 140×48.
- **The window title** stays `HydroBench` in every language.
- **Porting (ADR 0007):**
  - read each Electricity file before writing the HydroBench version;
  - rename `electricity` to `hydrobench` and `Electricity` to `HydroBench`;
  - drop what F03 doesn't need: Electricity's editor and wire colours, and
    every setting except language and theme;
  - cite HydroBench's ADRs;
  - nothing links into `electricity/`.
- **SPDX:** every new source, CMake and fixture file starts with the
  `GPL-3.0-or-later` SPDX line, as the existing files do.
- **Committing:** the container has no git identity. Commit as the latest
  commit's author: `git -c user.name="$(git log -1 --format=%an)" -c
  user.email="$(git log -1 --format=%ae)" commit …`. Messages start with
  `F03: ` and end with `Co-Authored-By: Claude Opus 5.5
  <noreply@anthropic.com>`.
- **Branch:** `f03-languages-settings`, already created from `main`. Never
  push.
- **Off limits:**
  - never edit `CLAUDE.md`;
  - ignore `build_claudecode_isolation_container.sh`,
    `run_claudecode_isolation_container.sh` and `claudecode.dockerfile`.
- **Scratch files** go in `/tmp/claude-1000/s/057758369727/scratchpad`.

## Review Focus

1. **The shipped binary shows the translations, not only the tests.** The
   `.qm` resources must be linked into the static executable. Pinned by the
   Xvfb run of `dist/hydrobench-linux-x86_64` with `language=kk` saved
   (Task 6).
2. **A hand-edited settings file with a near miss** (`RU`, `ru_RU`, empty,
   `Light`). It counts as not saved, so the first-launch dialog shows and the
   theme is dark. Pinned by rows of `unknownSavedValuesAreIgnored` (Task 3).
3. **A fresh machine without the config folder.** The first save creates it.
   Pinned by `settingsRoundTripInIniFile` deleting the folder first (Task 3).
4. **The first-launch dialog opens before the main window.** It must still
   show the saved theme (dark by default), not Fusion's light default.
   Pinned by a palette check in `firstLaunchAsksForLanguageAndSavesChoice`
   (Task 5).
5. **The window title is a name, not a text.** It stays `HydroBench` after a
   switch. Pinned by a check after switching to Kazakh in the scenario test
   (Task 4).

---

### Task 1: The translation build and the translation check

**Files:**
- Create: `cmake/CheckTranslations.cmake` (from `electricity/cmake/CheckTranslations.cmake`)
- Create: `tests/translations/untranslated.h`, `tests/translations/untranslated_ru.ts` (from `electricity/tests/translations/`)
- Create: `translations/hydrobench_ru.ts`, `translations/hydrobench_kk.ts`, `translations/hydrobench_en.ts`
- Create: `docs/adr/0011-internationalization.md`
- Modify: `CMakeLists.txt` (add `LinguistTools` to `find_package(Qt6 …)`)
- Modify: `src/app/CMakeLists.txt` (`qt_add_translations`)
- Modify: `tests/CMakeLists.txt` (two translation tests)
- Modify: `docs/adr/README.md` (index row for 0011)
- Modify: `docs/roadmap.md` (F03 status ◐, links to the design and this plan)

**Interfaces:**
- Produces:
  - `cmake -DLUPDATE=<lupdate> -DSOURCE_DIR=<dir> -DTS_DIR=<dir> -DWORK_DIR=<dir> -P cmake/CheckTranslations.cmake`.
    It exits 0 with `All translations finished`, or fails with one
    `<file>.ts: <n> unfinished translation(s)` line per file. It fails with
    `no .ts files in <dir>` when there are none.
  - The `update_translations` build target, which writes new source texts
    into the `.ts` files.
  - The `.qm` files embedded at `:/i18n/hydrobench_{ru,kk,en}.qm`.

- [ ] **Step 1: Write the tests and a stub script**

  - Port the fixture files unchanged: `untranslated.h` holds
    `QT_TRANSLATE_NOOP("Fixture", "Untranslated text")` and is never
    compiled; `untranslated_ru.ts` is an empty `<TS language="ru_RU">`.
  - In `tests/CMakeLists.txt`, add `translations_check_extracts_new_text` and
    `translations_complete` exactly as in `electricity/tests/CMakeLists.txt`
    (label `translations`). The first expects
    `untranslated_ru\.ts: 1 unfinished`. The second checks
    `${PROJECT_SOURCE_DIR}/src` against `${PROJECT_SOURCE_DIR}/translations`.
  - Add `LinguistTools` to the top-level `find_package(Qt6 …)`.
  - Create `cmake/CheckTranslations.cmake` as a stub that only prints
    `All translations finished`.

- [ ] **Step 2: Run them and see the fixture test fail**

  Run: `cmake --preset dev && ctest --test-dir build -R translations --output-on-failure`

  Expected: `translations_check_extracts_new_text` fails, because its
  required regular expression isn't found.

- [ ] **Step 3: Port `cmake/CheckTranslations.cmake`**

  Port the script. It copies each `.ts` file into `WORK_DIR`, runs `lupdate`
  on the copy (`-pluralonly` for `_en.ts`) and counts `type="unfinished"`.
  Cite ADR 0011.

- [ ] **Step 4: Run them again**

  Run: `ctest --test-dir build -R translations --output-on-failure`

  Expected: the fixture test passes. `translations_complete` fails with
  `no .ts files in …/translations`.

- [ ] **Step 5: Add the translation build**

  - Create the three `.ts` files as empty `<TS version="2.1">` documents with
    `sourcelanguage="en"` and `language` set to `ru`, `kk` and `en`.
  - At the end of `src/app/CMakeLists.txt`, add:
    ```cmake
    qt_add_translations(TARGETS hydrobench_lib
        SOURCE_TARGETS hydrobench_lib hydrobench hydrocore
        TS_FILES ${PROJECT_SOURCE_DIR}/translations/hydrobench_ru.ts
                 ${PROJECT_SOURCE_DIR}/translations/hydrobench_kk.ts
        PLURALS_TS_FILE ${PROJECT_SOURCE_DIR}/translations/hydrobench_en.ts)
    ```
  - Run `cmake --build build --target update_translations`. The ru and kk
    files now hold `Components` and `Ready` as unfinished, and the en file
    stays empty.

- [ ] **Step 6: See the completeness check fail**

  Run: `cmake --build build && ctest --test-dir build -R translations_complete --output-on-failure`

  Expected: FAIL with `hydrobench_kk.ts: 2 unfinished translation(s)` and the
  same line for `hydrobench_ru.ts`.

- [ ] **Step 7: Translate**

  Fill `Components` and `Ready` from the Global Constraints table, and remove
  `type="unfinished"`.

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`

  Expected: every test passes.

- [ ] **Step 8: Write ADR 0011, its index row and the roadmap status**

  Title: "0011. Internationalization: Qt Linguist, English source, ru/kk/en,
  runtime switch". Use `docs/adr/0000-template.md`.

  **Decision:**
  - English source texts through `tr()`.
  - The `.ts` files, `qt_add_translations`, and `.qm` files embedded under
    `:/i18n/`. The en file holds plural forms only.
  - The runtime switch: one `QTranslator` is replaced. Every widget that
    shows text sets it in `retranslateUi()`, called from its constructor and
    on `QEvent::LanguageChange`.
  - The Language menu shows native names.
  - The default language: the saved one if any. Otherwise the first-launch
    dialog asks, preselecting Kazakh for a Kazakh locale and Russian for
    every other.
  - The static Qt has no translations of its own texts, so
    `src/app/qtstrings.cpp` lists them for our `.ts` files.
  - Kazakh in Cyrillic.
  - The translation check extracts strings before counting, through the
    two CTest tests. Translatable strings must live under `src/`, in a
    `SOURCE_TARGETS` target.
  - The workflow after changing UI text:
    `cmake --build build --target update_translations`, then translate the
    ru and kk entries.

  **Rejected alternatives:**
  - Russian as the source language, because English is Qt's norm and readable
    by any contributor;
  - restarting to switch, because a beginner would lose work;
  - scanning the `.ts` files without extracting, because it misses new text;
  - running `update_translations` in every build, because it rewrites
    tracked files;
  - per-language text files, because they bypass Linguist and hide missing
    translations.

  **Consequences:**
  - every feature ships its ru and kk text;
  - Kazakh needs a native speaker's review when possible;
  - a text removed from the code stays in the `.ts` files until someone
    deletes it.

  Add the row to `docs/adr/README.md`. In `docs/roadmap.md`, set F03 to ◐ and
  add the design and plan links under the F03 heading, as F02 has.

- [ ] **Step 9: Commit**

  ```bash
  git add CMakeLists.txt src/app/CMakeLists.txt tests/CMakeLists.txt cmake/CheckTranslations.cmake tests/translations translations docs/adr/0011-internationalization.md docs/adr/README.md docs/roadmap.md
  git commit -m "F03: translation build and the translation check, ADR 0011"
  ```

### Task 2: Installing a language

**Files:**
- Create: `src/app/language.h`, `src/app/language.cpp` (from `electricity/src/app/language.*`)
- Create: `src/app/qtstrings.cpp` (from `electricity/src/app/qtstrings.cpp`)
- Create: `tests/gui/tst_preferences.cpp` (from `electricity/tests/gui/tst_preferences.cpp`, in parts)
- Modify: `src/app/CMakeLists.txt` (the new sources)
- Modify: `tests/CMakeLists.txt` (`add_gui_test(tst_preferences gui/tst_preferences.cpp)`)
- Modify: `translations/hydrobench_ru.ts`, `translations/hydrobench_kk.ts`

**Interfaces:**
- Consumes: the embedded `.qm` files (Task 1).
- Produces, in `src/app/language.h`:
  ```cpp
  enum class Language : std::uint8_t { Russian, Kazakh, English };
  inline constexpr std::array<Language, 3> kAllLanguages{ Language::Russian, Language::Kazakh, Language::English };
  QString languageCode(Language language);                    // "ru", "kk", "en"
  std::optional<Language> languageFromCode(QStringView code); // exact match only
  QString nativeLanguageName(Language language);
  Language defaultLanguage(const QLocale &systemLocale);
  void installLanguage(Language language); // replaces the installed translation
  Language currentLanguage();              // English before the first install
  ```

- [ ] **Step 1: Write the tests**

  Create `tst_preferences.cpp` with `Q_DECLARE_METATYPE(Language)`.
  `initTestCase()` calls `setupApplication(*qApp)`, and `init()` calls
  `installLanguage(Language::English)`. Port these slots from Electricity's
  file unchanged:
  - `defaultLanguageFollowsSystemLocale` with the rows `ru_RU`, `ru_KZ`,
    `kk_KZ`, `en_US`, `de_DE` and `C`. Only `kk_KZ` gives Kazakh.
  - `languageCodesAndNames`: the codes, the native names, the round trip, and
    `de`, `RU` and the empty string are not codes.
  - `installsTranslationForEachLanguage`: kk, ru, then en. Check
    `currentLanguage()` and `QCoreApplication::translate("MainWindow",
    "Components")` against the table.

  Add one new slot:
  ```cpp
  void TestPreferences::translatesQtOwnTexts()
  {
      installLanguage(Language::Russian);
      QCOMPARE(QCoreApplication::translate("QPlatformTheme", "Cancel"), QStringLiteral("Отмена"));
      installLanguage(Language::Kazakh);
      QCOMPARE(QCoreApplication::translate("QPlatformTheme", "Cancel"), QStringLiteral("Бас тарту"));
  }
  ```

  Add `language.h` with the full interface, and a `language.cpp` stub that
  returns empty strings, `std::nullopt` and `Language::English`, and installs
  nothing.

- [ ] **Step 2: Run it and see it fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_preferences --output-on-failure`

  Expected: FAIL on assertions in every slot.

- [ ] **Step 3: Port `language.cpp`**

  Port it with the resource path `:/i18n/hydrobench_%1.qm`. Keep the comment
  on why removing the translator is what retranslates when switching to
  English.

- [ ] **Step 4: Run it again**

  Run: `cmake --build build && ctest --test-dir build -R tst_preferences --output-on-failure`

  Expected: only `translatesQtOwnTexts` fails, on `"Cancel"` versus
  `"Отмена"`.

- [ ] **Step 5: Port `qtstrings.cpp` and its translations**

  - Port `qtstrings.cpp` unchanged, except that its comment cites ADR 0011
    instead of Electricity's ADR. Add it to `hydrobench_lib`.
  - Run `cmake --build build --target update_translations`.
  - Fill the new entries of the five contexts `QFileDialog`,
    `QFileSystemModel`, `QAbstractFileIconProvider`, `QLineEdit` and
    `QPlatformTheme` from `electricity/translations/electricity_<code>.ts`.
    Match on context, source and comment, and remove `type="unfinished"`.
    Write the one-off script for this in the scratchpad, not in the repo.

- [ ] **Step 6: Run the full suite**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`

  Expected: every test passes, including `tst_preferences` and
  `translations_complete`.

- [ ] **Step 7: Commit**

  ```bash
  git add src/app/language.h src/app/language.cpp src/app/qtstrings.cpp src/app/CMakeLists.txt tests/gui/tst_preferences.cpp tests/CMakeLists.txt translations
  git commit -m "F03: install a language at runtime; Qt's own texts"
  ```

### Task 3: Saved settings and the light theme

**Files:**
- Create: `src/app/settings.h`, `src/app/settings.cpp` (from `electricity/src/app/settings.*`, language and theme only)
- Create: `tests/gui/testsettings.h`, `tests/gui/testsettings.cpp` (from `electricity/tests/gui/testsettings.*`)
- Create: `docs/adr/0012-dark-theme-and-svg-art.md`
- Modify: `src/app/theme.h`, `src/app/theme.cpp`
- Modify: `src/app/appsetup.h`, `src/app/appsetup.cpp`
- Modify: `src/app/CMakeLists.txt`, `tests/CMakeLists.txt` (`gui/testsettings.cpp` in `add_gui_test`)
- Modify: `tests/gui/tst_preferences.cpp`, `tests/gui/tst_mainwindow.cpp` (`initTestCase` only)
- Modify: `docs/adr/README.md` (index row for 0012)

**Interfaces:**
- Consumes: `language.h` (Task 2).
- Produces:
  ```cpp
  // theme.h
  namespace Theme {
  enum class Mode : std::uint8_t { Dark, Light };
  QPalette darkPalette();
  QPalette lightPalette();
  void apply(Mode mode); // Fusion if needed, then the mode's palette
  Mode currentMode();    // the mode last passed to apply()
  }
  // settings.h
  namespace Settings {
  std::optional<Language> savedLanguage(); // unknown or missing: nullopt
  void saveLanguage(Language language);
  Theme::Mode savedTheme();                // unknown or missing: Dark
  void saveTheme(Theme::Mode mode);
  }
  // appsetup.h
  void applySavedPreferences(); // the saved theme, then the saved or default language
  // tests/gui/testsettings.h
  QString useTemporarySettings(); // returns <temp>/hydrobench/hydrobench.ini
  void clearSettings();
  ```

- [ ] **Step 1: Write the tests**

  - Port `testsettings.*` with the INI path `<temp>/hydrobench/hydrobench.ini`,
    and add `gui/testsettings.cpp` to the sources in `add_gui_test`.
  - In `tst_preferences`, add an `m_iniPath` member. `initTestCase()` calls
    `m_iniPath = useTemporarySettings()` before `setupApplication`.
    `init()` first calls `clearSettings()` and
    `Theme::apply(Theme::Mode::Dark)`.
  - Port `settingsStartEmpty` and `appliesLightAndDarkPalettes` unchanged.
  - Port `settingsRoundTripInIniFile`, and make it start with
    `QDir(QFileInfo(m_iniPath).path()).removeRecursively()`.
  - Make `unknownSavedValuesAreIgnored` data-driven, with columns `language`
    and `theme` written raw into the INI. Rows: `de`/`blue`, `RU`/`Light`,
    `ru_RU`/`DARK`, empty/empty. Each row expects `!Settings::savedLanguage()`
    and `Theme::Mode::Dark`.
  - Add `appliesSavedPreferencesAtStartup`:
    1. Save Kazakh and Light, call `applySavedPreferences()`, and expect
       `currentLanguage() == Language::Kazakh` and
       `Theme::currentMode() == Theme::Mode::Light`.
    2. Then `clearSettings()`, call `applySavedPreferences()` again, and
       expect `defaultLanguage(QLocale::system())` and `Theme::Mode::Dark`.
  - Stubs so it compiles:
    - `settings.cpp` saves nothing and returns `std::nullopt` and `Dark`;
    - `lightPalette()` returns `darkPalette()`;
    - `apply(Mode)` applies the dark palette, and `currentMode()` returns
      `Dark`;
    - `applySavedPreferences()` is empty;
    - `setupApplication` calls `applySavedPreferences()` instead of
      `Theme::apply()`.

- [ ] **Step 2: Run it and see it fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_preferences --output-on-failure`

  Expected: FAIL on assertions in `settingsRoundTripInIniFile`,
  `appliesLightAndDarkPalettes` and `appliesSavedPreferencesAtStartup`.

- [ ] **Step 3: Implement**

  - Port `settings.cpp`: only the `open()` helper and the four language and
    theme functions, with `"hydrobench"` as organization and application.
  - Port `lightPalette()`, `apply(Mode)` and `currentMode()` from
    Electricity's `theme.cpp`. Keep `apply`'s comment on `setStyle`
    resetting the palette.
  - Port `applySavedPreferences()` from Electricity's `appsetup.cpp`.

- [ ] **Step 4: Run the full suite and see `tst_mainwindow` fail**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`

  Expected: `tst_preferences` passes. `tst_mainwindow` fails with
  `"Компоненты"` versus `"Components"`. Startup now installs the default
  language, Russian here, and the test still runs on the real settings file.

- [ ] **Step 5: Pin `tst_mainwindow` to English in temporary settings**

  `initTestCase()` becomes `useTemporarySettings();
  Settings::saveLanguage(Language::English); setupApplication(*qApp);`. Leave
  every assertion unchanged.

  Run: `ctest --test-dir build --output-on-failure`

  Expected: every test passes.

- [ ] **Step 6: Write ADR 0012 and its index row**

  Title: "0012. Dark theme via the Fusion palette; SVG art rules". Use the
  template.

  **Decision, theme:**
  - Fusion on every platform, with two palettes: dark (the default) and
    light, switched from the Settings menu and saved as `theme`.
  - Colours are defined once in `src/app/theme.cpp`.
  - Colours that carry meaning, like cold and hot water, leaks and the
    tutorial ring, are the same in both themes. Each is added there as a
    named function by the feature that needs it.
  - A style sheet only for what the palette can't express.

  **Decision, SVG art:**
  - Original drawings of generic devices: no logos, brand marks or copied
    catalog images. Brand and model are catalog text.
  - One file per part or fixture type, embedded through the Qt resource
    system.
  - Readable at 32 px on both themes: mid-to-light bodies with a dark outline
    at least 1.5 units wide.
  - No text baked in, since labels are drawn by the app and translated.
  - Connection points come from the catalog, not from the drawing.
  - Only the SVG Tiny 1.2 features Qt Svg supports: no filters, CSS or
    embedded raster.
  - A GUI test renders every picture at 32 px on both themes (F04).
  - The catalog's geometry and folder layout are F04's decision.

  **Rejected alternatives:**
  - native styles, because dark mode is inconsistent, especially on Windows
    10;
  - a full style-sheet theme, because it is large and fights the palette;
  - raster art, because it blurs when zoomed and adds weight.

  **Consequences:**
  - one look on Windows and Linux;
  - stable screenshots;
  - the art is reviewable as text.

  Add the row to `docs/adr/README.md`.

- [ ] **Step 7: Commit**

  ```bash
  git add src/app/settings.h src/app/settings.cpp src/app/theme.h src/app/theme.cpp src/app/appsetup.h src/app/appsetup.cpp src/app/CMakeLists.txt tests/CMakeLists.txt tests/gui/testsettings.h tests/gui/testsettings.cpp tests/gui/tst_preferences.cpp tests/gui/tst_mainwindow.cpp docs/adr/0012-dark-theme-and-svg-art.md docs/adr/README.md
  git commit -m "F03: saved language and theme, the light palette, ADR 0012"
  ```

### Task 4: The Settings and Language menus (scenario test)

**Files:**
- Create: `tests/gui/menuclicks.h`, `tests/gui/menuclicks.cpp` (from `electricity/tests/gui/menuclicks.*`)
- Modify: `src/app/mainwindow.h`, `src/app/mainwindow.cpp`
- Modify: `tests/CMakeLists.txt` (`gui/menuclicks.cpp` in `add_gui_test`)
- Modify: `tests/gui/tst_preferences.cpp`
- Modify: `translations/hydrobench_ru.ts`, `translations/hydrobench_kk.ts`

**Interfaces:**
- Consumes: `installLanguage`, `currentLanguage`, `kAllLanguages`,
  `languageCode`, `nativeLanguageName` (Task 2); `Theme::apply`,
  `Theme::currentMode`, `Settings::saveLanguage`, `Settings::saveTheme`,
  `applySavedPreferences` (Task 3).
- Produces:
  - the menus and actions under the objectNames in the Global Constraints;
  - `MainWindow::changeEvent(QEvent *)` (override) and a private
    `MainWindow::retranslateUi()`;
  - the test helpers `clickMenuBarItem(QMainWindow &, QMenu *)`,
    `clickMenuItem(QMenu *, QAction *)` and `openSubmenu(QMenu *, QMenu *)`.

- [ ] **Step 1: Write the scenario test**

  - Port `menuclicks.*` unchanged, and add `gui/menuclicks.cpp` to
    `add_gui_test`.
  - Port `switchesLanguageAndThemeAtRuntimeAndPersists` from Electricity's
    `tst_preferences`, with every assertion and screenshot (`f03-ru`,
    `f03-language-menu`, `f03-kk`, `f03-en`, `f03-light`, `f03-restarted`).
  - After the switch to Kazakh, also check
    `QCOMPARE(window.windowTitle(), QStringLiteral("HydroBench"))`.

- [ ] **Step 2: Run it and see it fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_preferences --output-on-failure`

  Expected: FAIL on the `QVERIFY` that the menus and actions exist.

- [ ] **Step 3: Add the menus and `retranslateUi`**

  Follow Electricity's `MainWindow` (the settings and language menus, and
  `changeEvent`) without the engineering-details action.
  - Theme and language actions are checkable, in one exclusive
    `QActionGroup` each, and checked from `Theme::currentMode()` and
    `currentLanguage()`.
  - A theme action applies and saves its mode. A language action installs
    and saves its language.
  - Keep the palette dock in a member. Set its title, the status bar's
    `Ready`, and every menu and theme text only in `retranslateUi()`, which
    the constructor calls once.

- [ ] **Step 4: Run it and see the translations missing**

  Run: `cmake --build build && ctest --test-dir build -R "tst_preferences|translations_complete" --output-on-failure`

  Expected: `tst_preferences` fails on `"Language"` versus `"Язык"`.
  `translations_complete` reports 5 unfinished per file.

- [ ] **Step 5: Translate**

  Run `cmake --build build --target update_translations`. Fill `Settings`,
  `Theme`, `Dark`, `Light` and `Language` from the table.

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`

  Expected: every test passes.

- [ ] **Step 6: Inspect the screenshots**

  Open `build/screenshots/f03-{ru,language-menu,kk,en,light,restarted}.png`.

  Expected:
  - the menu bar reads Settings and Language in each language;
  - the language menu shows the three native names, with one checked;
  - the dock title and the status bar are translated, and nothing is cut
    off;
  - `f03-light` and `f03-restarted` are light, with readable text;
  - the others are dark.

- [ ] **Step 7: Commit**

  ```bash
  git add src/app/mainwindow.h src/app/mainwindow.cpp tests/CMakeLists.txt tests/gui/menuclicks.h tests/gui/menuclicks.cpp tests/gui/tst_preferences.cpp translations
  git commit -m "F03: Settings and Language menus with runtime retranslation"
  ```

### Task 5: The first-launch language dialog

**Files:**
- Create: `src/app/languagedialog.h`, `src/app/languagedialog.cpp` (from `electricity/src/app/languagedialog.*`)
- Modify: `src/app/appsetup.h`, `src/app/appsetup.cpp`, `src/app/main.cpp`, `src/app/CMakeLists.txt`
- Modify: `tests/gui/tst_preferences.cpp`

**Interfaces:**
- Consumes: `Settings::savedLanguage`, `Settings::saveLanguage` (Task 3);
  `defaultLanguage`, `installLanguage` (Task 2).
- Produces:
  - `LanguageDialog(Language preselected, QWidget *parent = nullptr)` and
    `[[nodiscard]] Language chosenLanguage() const`;
  - `void askLanguageOnFirstLaunch()` in `appsetup.h`. It does nothing when a
    language is saved. Otherwise it runs the dialog, then installs and saves
    the chosen language.

- [ ] **Step 1: Write the tests**

  - Port the anonymous-namespace `onLanguageDialog` helper unchanged.
  - Port `firstLaunchAsksForLanguageAndSavesChoice`, with the expected title
    `HydroBench` and the screenshot `f03-first-launch`.
  - Port `dismissingFirstLaunchDialogKeepsPreselectedLanguage` (rows `Esc`
    and `close button`) and `firstLaunchDialogNotShownOnceLanguageSaved`.
  - In the first test's callback, also record
    `dialog.palette().color(QPalette::Window) ==
    Theme::darkPalette().color(QPalette::Window)`, and `QVERIFY` it after
    the call, like the other flags.
  - Declare `askLanguageOnFirstLaunch()` and stub it empty.

- [ ] **Step 2: Run it and see it fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_preferences --output-on-failure`

  Expected: `firstLaunchAsksForLanguageAndSavesChoice` and both rows of
  `dismissingFirstLaunchDialogKeepsPreselectedLanguage` fail on
  `QVERIFY(found)`. `firstLaunchDialogNotShownOnceLanguageSaved` already
  passes against the stub. It guards against the dialog showing when it
  shouldn't.

- [ ] **Step 3: Implement**

  - Port `LanguageDialog` with the title `HydroBench`.
  - Port `askLanguageOnFirstLaunch()`.
  - In `main.cpp`, call it right after `setupApplication(app)`, before the
    window is created.

- [ ] **Step 4: Run the full suite**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`

  Expected: every test passes.

- [ ] **Step 5: Inspect the screenshot**

  Open `build/screenshots/f03-first-launch.png`.

  Expected:
  - a dark dialog with the trilingual heading on one line;
  - three equal buttons with the native names;
  - the preselected button marked as default.

- [ ] **Step 6: Commit**

  ```bash
  git add src/app/languagedialog.h src/app/languagedialog.cpp src/app/appsetup.h src/app/appsetup.cpp src/app/main.cpp src/app/CMakeLists.txt tests/gui/tst_preferences.cpp
  git commit -m "F03: first-launch language dialog"
  ```

### Task 6: Acceptance on the real binary

**Files:**
- Modify: `docs/roadmap.md` (F03 status ☑)

**Interfaces:**
- Consumes: everything above; `scripts/build_linux_executable.sh` and
  `scripts/quality_gates.sh`.

- [ ] **Step 1: Build the shipped binary and run the release suite**

  Run: `scripts/build_linux_executable.sh && ctest --test-dir build-release --output-on-failure`

  Expected:
  - `Created dist/hydrobench-linux-x86_64`, and the dependency check passes;
  - every test passes.

- [ ] **Step 2: Smoke the first launch**

  With `S=/tmp/claude-1000/s/057758369727/scratchpad`, run:
  `cfg=$(mktemp -d -p $S) && XDG_CONFIG_HOME=$cfg xvfb-run -a -s "-screen 0 1600x900x24" sh -c './dist/hydrobench-linux-x86_64 & sleep 3; import -window root build/screenshots/app-first-launch.png; kill $!'`

  Open the PNG. Expected: the dark language dialog.

- [ ] **Step 3: Smoke a saved Kazakh**

  Run: `cfg=$(mktemp -d -p $S) && mkdir $cfg/hydrobench && printf '[General]\nlanguage=kk\n' > $cfg/hydrobench/hydrobench.ini && XDG_CONFIG_HOME=$cfg xvfb-run -a -s "-screen 0 1600x900x24" sh -c './dist/hydrobench-linux-x86_64 & sleep 3; import -window root build/screenshots/app.png; kill $!'`

  Open the PNG. Expected:
  - no dialog;
  - the dark window, with the menus `Баптаулар` and `Тіл`;
  - the dock `Компоненттер` and the status bar `Дайын`.

- [ ] **Step 4: Run the quality gates, as CI does**

  Run: `CI=true scripts/quality_gates.sh`

  Expected: the last line is `All quality gates passed`.

- [ ] **Step 5: Mark F03 done and commit**

  In `docs/roadmap.md`, set F03 to ☑.
  ```bash
  git add docs/roadmap.md
  git commit -m "F03: mark F03 done"
  ```
