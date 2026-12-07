# 0006. Core and app layering

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

Simulation and model code must be unit-testable fast, without a display.
CLAUDE.md requires it to live in a library with no GUI dependencies.

## Decision

Three CMake targets:

- **`hydrocore`** (static library, `src/core/`): links only `Qt6::Core`. It
  holds the model, the catalog, the simulation, project files and the
  tutorial logic. It never includes app headers.
- **`hydrobench_lib`** (static library, `src/app/`): links `hydrocore` and
  `Qt6::Widgets`. It holds all the UI.
- **`hydrobench`** (executable): only `main.cpp`.

The app depends on core, never the reverse. Includes are rooted at `src/`:
`#include "core/version.h"`, `#include "app/mainwindow.h"`. Core tests link
`hydrocore` and `Qt6::Test`. GUI tests link `hydrobench_lib`.

## Rejected alternatives

- **A core with no Qt** — it would need its own JSON and string code.
- **One target** — core tests would need a GUI and become slow.
- **More layers** — there is only one front end, so extra layers add
  indirection for nothing.

## Consequences

- Logic that is tempting to put in a scene item belongs in core, and the item
  reads it.
