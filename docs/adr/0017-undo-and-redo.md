# 0017. Undo and redo

- **Status:** Accepted
- **Date:** 2026-12-08

## Context

Beginners make mistakes while assembling a cabinet; undo is expected in any
editor. Deleting a tee also removes the gauge or arrestor on its port, and
moving or deleting the last manifold section also removes the cap
([ADR 0015](0015-plumbing-model.md)), so one edit can change several parts. The
interface language can change at any time, and the properties panel has text
fields where Delete and Backspace must edit text.

## Decision

- Every edit of the cabinet is a `QUndoCommand` on one `QUndoStack`, in the
  app layer: add, remove, move and update (flip, set point) a part. The stack
  lives outside `Project`, so the core library has no command framework.
- Commands call the model's methods and nothing else; the scene follows the
  model's `changed()` signal. A command never touches scene items.
- Callers check `Project::placement` first; a command asserts that its model
  call worked.
- A command captures what a cascade removes. Remove records the part, its
  spot, the host's side part and, for the last manifold section, the cap. Move
  records the from-spot and the cap of the line the section leaves. Undo adds
  the part back, then the dependants, each under its old id, so the model
  compares equal to the one before.
- Selecting, viewing, language and theme are not edits and are not undoable.
- Undo is `QKeySequence::Undo`. Redo is Ctrl+Shift+Z and Ctrl+Y on every
  platform.
- The Undo and Redo actions are our own, with the plain texts "Undo" and
  "Redo", enabled from `canUndoChanged` and `canRedoChanged`. We do not use
  `createUndoAction`, because it adds the command name, which would stay in the
  old language after a switch.
- Delete is `QKeySequence::Delete` with `Qt::WidgetShortcut` on the canvas, so
  it works only while the canvas has focus. It is also in the Edit menu.

## Rejected alternatives

- **Snapshot the whole model per edit** — memory-heavy, and the scene would
  have to rebuild on every undo.
- **Undo inside core** — core would duplicate `QUndoStack`, which lives in Qt
  Gui.
- **`createUndoAction` and `createRedoAction`** — the command names in their
  texts go stale on a language switch.
- **A window-wide Delete shortcut** — it would delete a part while the user
  types in the properties panel.
- **Redo on Ctrl+Y only on Windows** — the same keys on every platform are
  simpler to teach and to test.

## Consequences

- Every new editing feature ships a command and an undo/redo test.
- A change to what `Project` cascades must change the commands that capture it.
- Menus show no hint of what will be undone.
