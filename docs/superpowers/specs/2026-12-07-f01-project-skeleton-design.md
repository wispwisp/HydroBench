# F01: project skeleton, test infrastructure, dark main window (short design)

Date: 2026-12-07 · Approved by the owner on 2026-12-07.
Roadmap: [F01](../../roadmap.md#f01-project-skeleton-test-infrastructure-dark-main-window).
Plan: [2026-12-04-f01-project-skeleton.md](../plans/2026-12-04-f01-project-skeleton.md).

## Intent

Every later feature needs the same base: an empty, dark HydroBench window built
as one static binary, with every test layer and quality gate working. F01 lays
that base, so that F02 onwards only add plumbing.

## Goals

- The CMake project: `hydrocore` (Qt Core only), `hydrobench_lib` and
  `hydrobench`, with the `dev`, `asan` and `release` presets, warnings as
  errors, `-Wshadow`, and Qt pinned to 6.12.0.
- The window shell:
  - an empty canvas (`canvasView`);
  - a "Components" dock (`paletteDock`), docked left, that can't be closed or
    floated, because there's no View menu yet to bring it back;
  - "Ready" in the status bar;
  - 1280×800 by default, and maximized when the screen is smaller than that
    plus its frame (1366×768 laptops).
- A dark Fusion theme and the embedded DejaVu Sans, which has the Kazakh
  letters on any PC.
- Tests: the core test (`tst_version`), the Qt pin checks, and the offscreen
  GUI test (`tst_mainwindow`) with the `saveScreenshot` helper.
- The six quality gates in `scripts/quality_gates.sh`, the `.clang-format`
  and `.clang-tidy` files, and SPDX headers.
- The foundation ADRs 0001–0009.

## Non-goals

Menus, the light theme and languages (F03), CI (F02), and anything about
plumbing (F04 on).

## Anti-goals

- Electricity copied in whole.
- A binary that needs Qt, libstdc++ or Wayland libraries on the user's machine.
- A UI font that comes from the system and so is missing on Windows.

## Constraints

As in the plan's Global Constraints. The Qt version is pinned exactly to
6.12.0, which is the container's version. The roadmap's "6.12.x" means the
minor series. A patch bump changes the container, CI and the pin together,
and a new minor version needs an ADR. ADR 0003 records this (builder's call).

## Approaches

- ***Port Electricity's skeleton piece by piece, test first:*** **chosen.**
  The setup already works, and later features expect its shape
  (`add_core_test`, `add_gui_test`, the presets, the gates).
- *Write the skeleton from scratch.* Rejected: it throws away a setup that's
  known to work, including its static-build fixes.
- *Copy Electricity's skeleton whole.* Rejected: the porting rules (ADR 0007)
  forbid copying a file without reading it, and copying would bring in parts
  that are electrical or not needed yet.

## Done when

- `tst_mainwindow`, the full CTest suite and all six gates pass.
- `build/screenshots/f01-main-window.png` and both Xvfb smoke screenshots show
  the dark window, and they have been inspected.
- `ldd build-release/hydrobench` lists no `libQt*`, `libstdc++`, `libgcc_s` or
  `libwayland-*`.

## Left to the builder

Everything the plan doesn't fix, such as the exact colour values ported from
Electricity's theme and the wording of the ADRs.
