# F05a: editor, the open questions from F05 (short design)

Date: 2026-12-09 · Approved by the owner on 2026-12-09.
Roadmap: [F05a](../../roadmap.md#f05a-editor-open-questions-from-f05-brainstorm).
Builds on: [F05 design](2026-12-08-f05-cabinet-editor-design.md).

## Intent

F05's final review left five questions to the owner. They are settled before
F06 builds on the editor, because each one shapes what a beginner sees while
building: whether the board can be read at all, whether parts land where the
preview said, and whether parts ever sit on top of each other. The tutorial
(F13) will sit on top of this view, so it has to read well at the default
window size.

## Decisions (the owner's, 2026-12-09)

1. **The preview makes room while dragging.** While a part is dragged over a
   line, the parts below the gap move down, and the faded copy sits in the gap
   where the part will land.
2. **The default view frames the cabinet.** Fit shows the board with the floor
   just under it. Labels get bigger.
3. **The hot manifold stays below the leak controller.** On a short hot line
   it hangs lower, so it never overlaps the controller.
4. **The native review of the Russian and Kazakh texts comes after the
   roadmap closes,** after F20. It is out of F05a.
5. **Two Russian words change now** (proposed, the owner did not object):
   "Flip" becomes "Перевернуть" instead of "Развернуть" (which reads as
   "maximize a window"), and "Set point" becomes "Заданное давление" instead
   of the jargon "Уставка", matching the reducer's catalog text. The Kazakh
   stays as it is until the review.

## Goals

### The preview makes room

```
  dragging a check valve            after the drop
  between WM1 and PRV1

   BV1 [ ]                           BV1 [ ]
   WM1 [ ]                           WM1 [ ]
       ░░░  ← faded copy, in place   CV1 [ ]
  PRV1 [ ]─PG1   ┐ moved down        PRV1 [ ]─PG1
   T1  [ ]       │ by one part        T1 [ ]
       └[ M1 ]   ┘                       └[ M1 ]
```

- **Dropping a line part from the palette:** while it is over a gap, the parts
  below the gap move down to where they will be after the drop, and the faded
  copy sits in the gap.
- **Moving a placed part works the same way.** Its old spot closes up as soon
  as it is lifted, and a gap opens under the cursor. The moved part sits in
  that gap. A part moved to the other line closes up its old line and opens
  the new one.
- **What is attached comes along:** a gauge, arrestor or plug with its tee or
  reducer, the manifold and its cap with the line, and the hot manifold's
  clearance from the controller (below) as it would be.
- **Manifold sections** dragged along a manifold make room the same way: the
  sections to the right and the cap move along.
- **Where the drop would be refused,** for example the line would run past the
  board's bottom, nothing moves. The copy turns red and the drop shows the
  hint, as today.
- **Parts jump into place,** with no sliding animation.
- **Labels keep their numbers until the drop,** so they don't flicker as the
  cursor crosses gaps.
- **Leaving the board, pressing Esc, or a refused drop puts everything back.**
  Nothing in the project changes before the drop, nothing asks the action gate
  during the drag, and a drag that doesn't land leaves no undo step.
- Side parts, caps and air vents, the controller and floor sensors push
  nothing aside. When one of them is dragged, only the parts its old spot
  leaves behind move (a host's side part never moves without its host).

### The default view frames the cabinet

- **The floor moves up,** from 320 mm under the board to about 80 mm, close
  enough that a floor sensor and its label fit between the board and the
  floor line. The floor band, where a sensor drop counts as "on the floor",
  moves with it. The floor still runs 300 mm past the board on each side.
- **Fit frames the board and the floor under it,** with a margin, and leaves
  the floor's side overhang outside the frame. The overhang is still there:
  sensors can go on it, and wheel zoom or scrolling shows it. The view still
  refits on resize until the user zooms or pans.
- **Designations grow from 14 to 20 mm,** and the "Cold" and "Hot" riser
  labels grow by the same ratio (builder's call).
- **Target,** at the default 1280×800 window: about 0.57 px per mm instead of
  about 0.4, so parts come out about 15–43 px and designations about 11 px.

### The hot manifold stays below the controller

```
  today, short hot line                F05a
   Hot ┃              [ LC1 ]           Hot ┃              [ LC1 ]
  BV2 [ ]                              BV2 [ ]
       └[  M3  ][ M4 ]C  ← on top           │
                                             └[  M3  ][ M4 ]C
```

- **The hot manifold, with its cap or air vent, keeps at least one joint gap
  below the controller's place.** On a short hot line it hangs lower than the
  usual one gap below the line. Once the line's own length takes the
  manifold below the controller, nothing changes from today.
- **The rule holds whether or not a controller has been placed** (builder's
  call), so placing or deleting a controller never moves other parts. The cost:
  on an empty board the hot manifold hangs a little lower than the cold one.
- The longer drop from the hot line to its manifold stays empty in F05a, as
  joint gaps do. F06 draws the pipe piece there.
- The controller keeps its place and size; the board keeps its size.

### Texts

- ru: "Flip" → "Перевернуть"; "Set point" → "Заданное давление".
- kk unchanged.
- The roadmap gets a line after F20: the native review of every Russian and
  Kazakh text (owner, 2026-12-09).

## Non-goals

- The native review of the Russian and Kazakh texts (after F20).
- Any Kazakh wording change.
- Room on the floor for fixtures: F07 places fixtures and revisits the floor
  and the frame.
- A larger default window, starting maximized, or narrower docks.
- A sliding animation in the preview.

## Anti-goals

- A preview that shows something other than what the drop produces.
- A drag that changes the project, asks the gate, or leaves an undo step
  before the drop.
- Parts on top of each other in any state of the hot line.
- A default view whose labels a beginner can't read at 1280×800.

## Constraints

- C++20, static Qt 6.12, Qt Widgets with Graphics View (ADR 0005). Layout
  rules live in `hydrocore`, with no GUI (ADR 0006).
- Red/green TDD (ADR 0008). GUI tests offscreen; the drag is driven by the
  same drag-event helpers F05 uses (ADR 0019).
- The MSVC rules in `docs/windows-ci.md`, starting with no raw `u"…"` literal
  where a `QStringView` is expected.
- **Two existing tests pin what the owner changed,** and change with it:
  - `tst_canvas::drawsTheEmptyBoard` asserts that the fitted frame includes
    the floor's side overhang. It will assert that the frame holds the board
    and the floor under it instead.
  - `tst_project`'s floor-sensor test pins the floor at y 1400 as a literal.
    It will use the new floor height.

  No other expected value changes. Approving this design approves these two
  changes.

## Approaches

**How the preview knows where parts go** (builder's pick, the code design is
the builder's):

- ***A. The project works out "the line as it would be":*** **chosen.** The
  model gives every part's position as if the dragged part were dropped at the
  spot (or moved there), without changing anything. The board draws the parts
  at those positions during the drag. A real drop uses the same layout code,
  so the preview can't disagree with the result.
- *B. The board shifts the pictures itself* by the dragged part's height.
  Rejected: it repeats the layout rules (side parts, the manifold, sections,
  the controller rule) and would drift from them.
- *C. A real insert during the drag, undone after.* Rejected: every mouse move
  would pass through the action gate and the undo history.

The other decisions have one sensible way each: the frame and the floor are
`Board` constants and the fit rectangle; the controller clearance is one
layout rule in the model; the words are the translation file.

## Tests

- **Core:**
  - the "as it would be" positions equal the positions after the real place or
    move, for line parts, sections, a host with its side part, and the
    manifold with its cap, on both lines;
  - asking for them changes nothing in the project and emits no `changed()`;
  - the hot manifold with a cap or an air vent keeps a joint gap below the
    controller's place on an empty and a short hot line, with and without a
    controller; a long hot line's manifold sits where it does today;
  - the floor sensor stands on the new floor.
- **Scenario test (F05a):** build BV, F, WM, PRV with a gauge, T and a
  manifold section on the cold line. Drag a check valve between the meter
  and the reducer and hold it there: the reducer, its gauge, the tee and the
  manifold have moved down to their after-drop positions, the project is
  unchanged, and the undo stack holds no new step. Drop it: the parts are
  exactly where the preview showed. Drag another part over the line, then
  off the board: everything is back. Lift the meter and hold it over the hot
  line: the cold line has closed up; press Esc: everything is back. Then put
  a 4-outlet section, a 3-outlet section and a cap on the empty hot line,
  and the controller on the board: no rects overlap. Screenshots at each
  step.
- **More GUI tests:**
  - a refused drag (past the board's bottom) moves nothing;
  - a section dragged along a manifold moves the sections to its right and
    the cap;
  - the default view at 1280×800 shows the whole board and the floor line, at
    no less than 0.55 px per mm;
  - Russian shows "Перевернуть" in the Edit menu and "Заданное давление" in
    the reducer's properties.

  Screenshots of the default view at 1280×800 (dark and light, Russian),
  the preview mid-drag, and the empty hot line with the controller.
- **Smoke:** the real binary under Xvfb at 1600×900, one real palette drag by
  `xdotool` held mid-drag for a screenshot, then dropped.

## ADR

One new ADR, 0020: *Editor layout and the live preview.* It records the
preview drawn from the model's "as it would be" positions, the floor under
the board and the fit frame, and the hot manifold's clearance from the
controller. It amends ADR 0015 (the layout rules and `Board` constants) and
ADR 0019 (the preview), which stay as written, as ADR 0001 requires; the
index notes the amendment.

## Left to the builder

The exact floor, band and margin values; the riser label size; the model's
function names and shapes; how the tests are split across files.
