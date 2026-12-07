# 0008. Testing and quality gates

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

Development uses red/green TDD. The container has no display. A feature is
done only when its scenario test and the full suite pass, the gates are
green and the screenshots have been inspected (CLAUDE.md).

## Decision

### Test layers (CTest runs them all)

1. **Core unit tests** in `tests/core/`, with Qt Test. Label `core`.
2. **GUI scenario tests** in `tests/gui/`, one per user-facing feature. They
   drive real widgets with `QTest` and find them by `objectName`. Label
   `gui`. They run with `QT_QPA_PLATFORM=offscreen` on one 1600x900 screen at
   96 dpi, set by `tests/gui/offscreen.json`. Each target imports
   `Qt::QOffscreenIntegrationPlugin`. Screenshots go to
   `build/screenshots/<test>-<step>.png`.
3. **Smoke test** of the real binary under Xvfb, with a screenshot.

A red test fails on an assertion. A compile error is not red, so a stub that
compiles and returns the wrong value comes first.

### Quality gates

`scripts/quality_gates.sh` runs six gates in this order:

1. Build with the `dev` preset, warnings as errors.
2. `ctest --test-dir build --output-on-failure`.
3. `clang-format --dry-run --Werror` on all project sources.
4. `clang-tidy` with the repo `.clang-tidy`.
5. `cppcheck` on `src/`.
6. The core unit tests in the `asan` build.

clang-tidy checks every file when `CI=true` or when there is no
`origin/main`. Otherwise it checks the files changed since `origin/main`
plus untracked files, and the `.cpp` beside each changed header.

## Rejected alternatives

- **GoogleTest or Catch2** — Qt Test is needed for the GUI anyway.
- **Pixel-comparison screenshot tests** — they break when fonts change.
  Screenshots are for people to look at. Assertions are on the model.
- **clang-tidy on uncommitted files only** — the local gate and CI would
  check different files.

## Consequences

- Every feature ends with green gates and inspected screenshots.
- Sanitizers run on core tests only, to keep GUI tests fast.
