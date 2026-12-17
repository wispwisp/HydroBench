# 0018. User actions and the gate

- **Status:** Accepted
- **Date:** 2026-12-08

## Context

The app starts with a tutorial that walks the user through assembling a basic
sanitary unit. To keep the user on the path, the tutorial must be able to
refuse a step that is not the current one, with a text that says why, without
the editing code knowing the tutorial exists. Edits arrive from several
places: drag and drop, the Edit menu, shortcuts and the properties panel.

## Decision

- `UserAction` (in `hydrocore`, no GUI) describes what the user tries: place,
  move, delete, flip or edit a part, undo, redo. It carries the part type, the
  part id and the spot as the kind needs. Selecting, viewing, language and
  theme never ask.
- `ActionGate` (in the app layer) has one method, `refusal(action)`. An empty
  text lets the action through; any other text is the reason to show.
- `Editor` is the single path for edits. For each edit it asks the gate first;
  on a refusal it emits `hint` with the gate's text and stops. Then it checks
  the model (`Project::placement`) and emits the matching plain-language
  `hint` if the edit does not fit. Then it pushes the command
  ([ADR 0017](0017-undo-and-redo.md)).
- The UI never changes the model or the undo stack directly. It calls the
  `Editor` and shows `hint` in the status bar.
- With no gate set, everything passes. The free-editing mode runs without one.
- An edit that would change nothing (a part that isn't there, the same set
  point, a set point on a part without one, a flip of a part with no arrow)
  stops before the gate is asked: it pushes no command and says nothing.
- The tutorial (F13) brings the gate that holds the user to the current step.
  [ADR 0029](0029-tutorial.md) adds `Speed` and the AddPipe system.

## Rejected alternatives

- **The tutorial filters events in the UI** — each entry point (drop, menu,
  shortcut, panel) would need its own filter, and one would be missed.
- **A gate inside `Project`** — the model would depend on tutorial state, and
  its tests would need a tutorial to edit anything.
- **A gate that returns only a yes or no** — the user would see a refusal with
  no reason.

## Consequences

- A new kind of edit adds a `UserAction::Kind`, an `Editor` method and a
  command, and nothing else has to change for the gate to see it.
- The gate sees an action before the model has checked it, so a gate may
  refuse something the model would also refuse; the gate's text wins.
