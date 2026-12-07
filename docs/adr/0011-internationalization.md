# 0011. Internationalization: Qt Linguist, English source, ru/kk/en, runtime switch

- **Status:** Accepted
- **Date:** 2026-12-07

## Context

HydroBench ships in Russian, Kazakh and English, and a beginner must be able to
switch language without losing work. The app is built against a static Qt,
which carries no translations of its own texts. A missing translation should
fail the build checks, not reach a user. The approach is ported from
Electricity ([ADR 0007](0007-porting-from-electricity.md)).

## Decision

- **Source texts:** English, through `tr()`.
- **Files:** the `.ts` files in `translations/`, built by `qt_add_translations`
  into `.qm` files embedded under `:/i18n/`. `hydrobench_ru.ts` and
  `hydrobench_kk.ts` hold translations; `hydrobench_en.ts` holds plural forms
  only.
- **Runtime switch:** one `QTranslator` is replaced. Every widget that shows
  text sets it in `retranslateUi()`, called from its constructor and on
  `QEvent::LanguageChange`.
- **Language menu:** it shows native names (Русский, Қазақша, English), which
  are never translated.
- **Default language:** the saved one if any. Otherwise the first-launch dialog
  asks, preselecting Kazakh for a Kazakh locale and Russian for every other.
- **Saved choices:** the language and the theme persist in `QSettings` in INI
  format, organization and application `hydrobench`, in the user config folder
  (`hydrobench/hydrobench.ini`), under the keys `language` (`ru`, `kk`, `en`)
  and `theme` (`dark`, `light`). An unknown or missing value counts as not
  saved: no language (so the first-launch dialog asks), and the dark theme.
  INI rather than the native format (the registry on Windows), so that tests
  can redirect it to a temporary folder with `QSettings::setPath`.
- **Qt's own texts:** the static Qt has none, so `src/app/qtstrings.cpp` lists
  them for our `.ts` files.
- **Kazakh:** in Cyrillic.
- **Translation check:** it extracts strings before counting unfinished ones,
  through two CTest tests (`translations_check_extracts_new_text` and
  `translations_complete`, script `cmake/CheckTranslations.cmake`).
  Translatable strings must live under `src/`, in a `SOURCE_TARGETS` target.
- **Workflow after changing UI text:**
  `cmake --build build --target update_translations`, then translate the ru
  and kk entries.

## Rejected alternatives

- **Russian as the source language** — English is Qt's norm and is readable by
  any contributor.
- **Restarting to switch** — a beginner would lose work.
- **Scanning the `.ts` files without extracting** — it misses new text.
- **Running `update_translations` in every build** — it rewrites tracked files.
- **Per-language text files** — they bypass Linguist and hide missing
  translations.

## Consequences

- Every feature ships its ru and kk text.
- Kazakh needs a native speaker's review when possible.
- A text removed from the code stays in the `.ts` files until someone deletes
  it.
