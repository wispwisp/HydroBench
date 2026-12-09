# 0020. Editor layout and the live preview

- **Status:** Accepted
- **Date:** 2026-12-09

## Context

F05's final review left questions to the owner, settled in the
[F05a design](../superpowers/specs/2026-12-09-f05a-editor-questions-design.md)
before F06 builds on the editor. Three of them change what
[ADR 0015](0015-plumbing-model.md) and [ADR 0019](0019-palette-drag-and-drop.md)
decided:

- **The preview.** A part dragged from the palette, or a placed part being
  moved, showed one faded copy where it would land, but the parts below stayed
  put until the drop, so the copy sat on top of the next part. The owner chose
  a preview that makes room: the parts below the gap move to where the drop
  will put them.
- **The default view.** Fit framed the board, the floor 320 mm under it and
  the floor's 300 mm overhang on each side. At the default 1280×800 window
  that is about 0.4 px per mm: parts came out 10–30 px and designations about
  5–6 px, too small for the beginner the tutorial (F13) will address.
- **The hot manifold.** On an empty or short hot line the hot manifold hangs
  one joint gap below the line, across the leak controller's fixed place at
  (920, 70): parts on top of each other.

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends 0015 and
0019, which stay as written.

## Decision

### The preview draws the model's layout as it would be

- `Project::layoutIfAdded(type, spot)` and `Project::layoutIfMoved(id, to)`
  give every part's picture rect as it would be after the add or the move, the
  new part under the key `""`. They give an empty hash where the edit would be
  refused. Each copies the project's state into a scratch `Project` and runs
  the real `addPart` or `movePart` there, so the preview is laid out by the
  same code a drop runs. The project itself changes nothing and emits no
  `changed()`.
- While a part is dragged or moved over a spot where it fits,
  `EditorScene::placeItems(layout)` draws every placed part at that layout, and
  the faded copy of ADR 0019, or the part being moved, sits in the gap. A part
  moved to the other line closes up its old line and opens the new one. What
  is attached comes along: a side part with its host, the manifold and its cap
  with the line, the hot manifold's clearance (below) as it would be.
- Where there is no spot, the spot has no rect, or the edit would be refused,
  the layout is empty and every part stays where the model has it. As before,
  the copy turns red where the part doesn't fit and hides where it has no spot
  or no rect.
- While a layout is shown, a placed part the layout lacks is hidden, such as
  the cap a moved last section takes with it. It is shown again whenever the
  items go back to the model.
- Parts jump into place, with no animation. Designations keep their numbers
  until the drop.
- Leaving the canvas, Esc, a refused drop, or a project change during a move
  put every item back where the model has it. Nothing in the project changes,
  nothing asks the action gate
  ([ADR 0018](0018-user-actions-and-the-gate.md)), and no undo step is pushed
  before the drop.

### `spotAt` reads the model

`EditorScene::spotAt` works out the spot from the model's rects, not from the
items as they are drawn. The pictures that move aside under the cursor never
change the spot the cursor points at, so the preview can't feed back into
itself and flicker between two gaps.

### The floor and the frame

- The floor moves up: `Board::FloorY` 1400 → 1160, 80 mm under the board,
  enough for a floor sensor and its label between the board and the floor
  line. The floor band moves with it: `FloorBandTop` 1300 → 1080 (the board's
  bottom edge, `Board::Height`), `FloorBandBottom` 1440 → 1200 (40 mm under the
  floor, as before). `FloorLeft` −300 and `FloorRight` 1460 stay: the floor
  still overhangs the board by 300 mm on each side.
- `EditorScene::boardRect()`, what Fit shows, is
  `QRectF(0, 0, Board::Width, Board::FloorBandBottom)`: the board, its risers
  and the floor under it, without the side overhang. `CanvasView` keeps its
  40-unit margin around it and still refits on resize until the user zooms or
  pans. The overhang stays in the scene: sensors can go on it, and wheel zoom
  or scrolling shows it.
- At the default 1280×800 window the view shows the whole board and the floor
  line at no less than 0.55 px per mm (about 0.57).

### Labels

Designations (`PartItem::DesignationPixelSize`) grow from 14 to 20 scene
units, and the "Cold" and "Hot" riser labels (`kRiserLabelPixelSize`) from 16
to 23, the same ratio. At the default view a designation comes out about
11 px.

### The hot manifold keeps clear of the controller

The hot manifold's `in` port never sits above `m_hotManifoldPortTop`, which
the `Project` works out from the catalog when it is made:

```
ControllerY
  + the tallest Mount::Board picture's height
  + JointGap
  + the largest "in" port y among Mount::Manifold and Mount::ManifoldEnd pictures
```

With the embedded catalog that is 70 + 76 + 30 + 62 (the air vent) = 238.
`Project::manifoldPortY` takes whichever of this and the usual one joint gap
under the line's bottom is lower on the board, so once the hot line's own
length takes the manifold below it, nothing changes. Every section, cap or air
vent on the hot manifold then has its top at least one joint gap below the
controller's place.

- The rule is catalog-driven: a taller controller or a deeper end moves it
  with no code change.
- It doesn't depend on what is on the manifold: the depth is the largest over
  every section and end type, not the ones placed, so adding an air vent never
  moves the sections.
- It holds whether or not a controller is placed, so placing or deleting the
  controller never moves other parts.
- The cold line is unchanged. The controller keeps its place and size, and the
  board keeps its size.

### What this amends

- ADR 0015: `FloorY`, `FloorBandTop` and `FloorBandBottom` take the values
  above; on the hot line a manifold hangs one gap below the line's bottom or
  at the clearance, whichever is lower; a preview uses `layoutIfAdded` and
  `layoutIfMoved` as well as `placement` and `rectIfPlaced`.
- ADR 0019: the preview is still one faded `PartItem` with an empty id, but
  the placed parts now make room around it; where a part goes still comes from
  `spotAt`.

## Rejected alternatives

- **The scene shifting the pictures itself** by the dragged part's height — it
  would repeat the layout rules in the GUI (side parts, the manifold and its
  cap, sections, the controller clearance), drift from them, and show
  something other than what the drop produces.
- **A real insert during the drag, undone after** — every mouse move would go
  through the action gate and the undo history and emit `changed()`, so
  everything that follows the project would react to edits the user never
  made.
- **A wider board for the controller**, so that it sits clear of the hot
  manifold's reach — the board mirrors the cabinet and is a fixed constant
  (ADR 0015), and a wider frame would shrink the default view again, against
  the legibility this ADR is for.
- **Accepting the overlap** — parts on top of each other hide one another and
  the one underneath can't be clicked; a beginner can't tell what is built.

## Consequences

- A preview can't disagree with its drop: both run the same layout code. A
  new layout rule goes into `Project` only, and the preview follows it.
- Each drag move lays out a scratch copy of the project, which is cheap for
  the few dozen parts a sanitary unit has.
- `Project::copyStateFrom` must copy every piece of edit state (the hot
  manifold's clearance is derived in the scratch's constructor, not copied); a
  field it misses would make the preview wrong. The core tests compare each
  layout with the real edit's, with the controller and the sensors placed.
- On an empty or short hot line the hot manifold hangs lower than the cold
  one. The longer drop from the line to it stays empty in F05a, as joint gaps
  do; F06 draws the pipe piece there.
- F07 places fixtures and revisits the floor and the frame.
