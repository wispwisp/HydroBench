# 0005. UI: Qt Widgets with a Graphics View editor

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

The main screen is a 2D editor of the cabinet: lines and parts placed on a
canvas, with a palette of components next to it. The simulation updates the
picture live. GUI tests must drive the real UI with `QTest::mouseClick` and
find widgets by `objectName`. The build is static.

## Decision

We use **Qt Widgets** for the application shell and a **`QGraphicsScene`**
with a `QGraphicsView` for the cabinet editor. Component pictures are SVG
files drawn by scene items. Items are thin views over core model objects and
never own the state.

## Rejected alternatives

- **Qt Quick** — two languages joined by a bridge, harder headless tests, and
  a heavier static build.
- **A Quick canvas inside a Widgets shell** — both stacks for a small visual
  gain.
- **A custom `paintEvent` canvas** — it repeats selection, hit testing and
  z-order that Graphics View already has.

## Consequences

- Every interactive widget gets a stable `objectName`, so tests can find it.
- Qt Quick stays out of the binary.
