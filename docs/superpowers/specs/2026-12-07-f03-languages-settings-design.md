# F03: languages and settings (short design)

Date: 2026-12-07 · Approved by the owner on 2026-12-07.
Roadmap: [F03](../../roadmap.md#f03-languages-and-settings).

## Intent

HydroBench ships in Russian, Kazakh and English for users in Kazakhstan and
the CIS, with a dark theme by default (product design). F03 lets the user
switch the language and the theme while the app runs, without a restart, so a
beginner exploring languages never loses work. Both choices persist. The first
launch asks for the language, and a test catches any UI text without a ru or
kk translation, so every later feature ships translated.

## Goals

- **Language menu:** Русский, Қазақша and English as checkable items, each
  always in its own script and never translated. A choice retranslates the open
  window at once (menus, dock title, status bar) and is saved.
- **Settings menu:** Theme → Dark / Light. A choice repaints the window at once
  and is saved.
- **First-launch dialog:** shown before the main window when no language is
  saved. It has the title "HydroBench", the fixed trilingual heading "Выберите
  язык · Тілді таңдаңыз · Language", and three large buttons with the native
  names. It preselects Kazakh on a Kazakh system locale and Russian on any
  other, English included, because the audience is in the CIS. Esc or closing
  the dialog keeps the preselected language, which is then saved.
- **Settings storage:** `QSettings` in INI format, organization and application
  `hydrobench`, so the file is `hydrobench/hydrobench.ini` in the user config
  folder. The keys are `language` (`ru`, `kk`, `en`) and `theme` (`dark`,
  `light`). Unknown or missing values count as not saved: no language, dark
  theme.
- **Translations:** English source strings in code, `translations/hydrobench_ru.ts`
  and `hydrobench_kk.ts`, plus `hydrobench_en.ts` for plural forms only. They
  are built with `qt_add_translations` and the `.qm` files are embedded.
  Electricity's ru and kk translations of the texts both apps share are ported.
- **Qt's own texts:** `qtstrings.cpp` lists the Qt dialog, button and text-field
  strings so they land in our `.ts` files, because the static Qt has no
  translations. Ported now, as the roadmap says. No Qt dialog appears in F03, so
  a test checks one of its texts through the translator.
- **Translation check:** `cmake/CheckTranslations.cmake` runs `lupdate` on
  copies of the `.ts` files and fails on any unfinished entry. CTest runs it on
  the real files (`translations_complete`) and on a fixture that proves it
  catches text that was never extracted (`translations_check_extracts_new_text`).
- **Light theme:** a light Fusion palette beside the dark one.
- **ADRs:** internationalization; dark theme and SVG art rules (the general
  drawing rules F04 follows; the catalog's geometry stays with F04).

## Non-goals

- Translating the catalog and the tutorial, which come in F04 and F13.
- Locale-specific number formatting, until numbers are shown (F08).
- A "follow the system" theme, and a Latin-script Kazakh.
- Settings for later features: engineering details, recent files, the tutorial
  step, the parts-list brand.

## Anti-goals

- A language switch that needs a restart or loses the open work.
- A UI text that reaches users untranslated without a failing test.
- Tests that write into the user's real settings file.

## Constraints

- Qt 6.12.0 static; `lupdate` and `lrelease` come from Qt LinguistTools, which
  the container's Qt and CI's Qt build already include (ADR 0004, ADR 0010).
- Porting rules as in ADR 0007.
- The F01 test `tst_mainwindow` asserts English texts. Startup now applies the
  saved language, which defaults to Russian, so its setup saves English into a
  temporary settings file first. Its expected values do not change.

## Approaches

- ***Port Electricity's pieces test first, renamed and trimmed:*** **chosen.**
  Electricity's `language.*`, `languagedialog.*`, `settings.*`, `qtstrings.cpp`,
  `CheckTranslations.cmake` and `tst_preferences` already work on the same Qt,
  and later features expect the `retranslateUi` pattern. Its editor and wire
  colours and its later-feature settings stay behind.
- *Write it from scratch.* Rejected: it throws away a working pattern.
- *Restart to change the language.* Rejected: the roadmap asks for a runtime
  switch.

## Done when

- The scenario test passes: pick Қазақша from the Language menu and the menu
  texts change without a restart; pick the light theme; restart the window and
  both persisted. First-launch tests pass: the choice is saved, Esc and close
  keep the preselected language, and the dialog stays hidden once a language is
  saved.
- The full suite, including both translation checks, and the quality gates are
  green.
- Screenshots in ru, kk and en, of the language menu, the light theme, the
  restarted window and the first-launch dialog have been inspected, along with
  the Xvfb smoke screenshot of the real binary.

## Left to the builder

The wording of the ADRs and of the Kazakh translations (to be reviewed by a
native speaker when possible), the light palette's exact colours (ported), and
the order of the work.
