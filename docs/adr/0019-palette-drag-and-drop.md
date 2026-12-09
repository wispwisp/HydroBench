# 0019. Palette drag and drop

- **Status:** Accepted
- **Date:** 2026-12-08

## Context

The user builds the unit by dragging parts from the Components dock onto the
cabinet board. The palette's rows are not selectable: a click on a row means
nothing. Fixtures are listed in the palette, but nothing places them until
F07. The model refuses only what can't be built and has a reason for each
refusal, which the `Editor` turns into a plain-language hint
([ADR 0015](0015-plumbing-model.md), [ADR 0018](0018-user-actions-and-the-gate.md)).
GUI tests run on Qt's offscreen platform, whose drag ends as soon as it
starts: `QDrag::exec` returns at once and no drag events reach a widget.

## Decision

- **MIME type** `application/x-hydrobench-part`. The data is the part id in
  UTF-8. `PaletteWidget::mimeData` returns it for the first part row it is
  given, and `nullptr` for fixture and group rows.
- **The palette starts the drag itself.** A left press on a part row, then a
  move past `QApplication::startDragDistance`, starts a copy `QDrag`. The
  cursor marks the part's centre, where the preview shows, so the drag icon
  stays off it: the row's icon at 0.7 of its size and 75 % opacity, 20 px
  right of and below the hot spot at the pixmap's top-left corner.
- **Fixtures don't drag until F07.** Their rows start no drag and give no
  data.
- **Where a part goes** comes from `EditorScene::spotAt(type, centre)`, by
  the part's mount. The line is cold left of `Board::ColdManifoldLimit` and
  hot right of it. A line part goes after the parts whose centre is above the
  point, a section after the sections whose centre is left of it; both need
  the point on the board. A cap or vent takes the line's free end. A side
  part takes the nearest free side port within `Board::SideHostReach`, or
  else the nearest taken one, so the model can say the port is taken. The
  controller takes its fixed place from anywhere on the board. A sensor
  dropped in the floor band is centred on the point, kept on the floor. With
  no spot, `spotAt` gives the reason: no side port, off the floor, or outside
  the board.
- **A preview** shows where the part lands while it is dragged over the
  canvas: one `PartItem` with an empty id, opacity 0.6, above the placed
  parts, at the rect the model gives for the spot. It is tinted red when the
  model's placement isn't `Fits`. It is hidden where there is no spot, or
  where the model gives the spot no rect, as for a cap over a line without a
  manifold. It goes on leave and on drop.
- **Drops are always accepted**, wherever the part can't go, so the drop
  arrives and the hint can explain the refusal. With a spot, the scene calls
  `Editor::place`, which asks the gate and the model. Without one, it calls
  `Editor::refuse` with the reason. The main window shows each hint in the
  status bar for 6 seconds, or until an edit goes through.
- **Headless tests send the drag events.** Test helpers send the canvas
  viewport the drag enter, move, leave and drop events Qt delivers during a
  drag, carrying the palette's own `mimeData`. The palette's drag start is
  tested by a press and a move on a row, and by the `QDrag` the palette
  creates.
- **One real drag** runs in the Xvfb smoke test: `xdotool` drags a palette
  row onto the cold line of the real binary, and the screenshot is checked.

## Rejected alternatives

- **Selectable rows with `QAbstractItemView`'s drag** — the view drags only
  selected items, so every drag would leave a highlighted row whose selection
  means nothing in the palette.
- **A home-made drag** (a scene item that follows the mouse from the dock) —
  it would rebuild what `QDrag` already does across widgets, with the cursor
  feedback and Esc to cancel.
- **Accepting only moves where the part fits** — the cursor would show "no
  drop", the drop would never arrive, and the user would never learn why.

## Consequences

- Moving a placed part reuses `spotAt` and the preview's tint.
- F07 gives fixtures a drag of their own.
- The offscreen tests check the drag's pixmap and hot spot, but not the
  platform drag itself: how the platform shows the pixmap and the view
  accepting drops. The scenario test checks that the canvas accepts drops;
  the rest shows only in the smoke run.
