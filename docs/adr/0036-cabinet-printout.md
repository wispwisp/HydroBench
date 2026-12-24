# 0036. Cabinet printout

- **Status:** Accepted
- **Date:** 2026-12-23

## Context

A finished unit has to leave the screen for the plumber who builds it. F17
([design](../superpowers/specs/2026-12-23-f17-cabinet-printout-design.md))
exports the cabinet as a PDF or PNG and prints it. The screen shows the water
and the editing overlays, which must stay off paper, and it shows a pipe's type
and length, a fixture's name and a reducer's set point only in Properties,
which paper doesn't have.

## Decision

This is drawing, so all of it is in the app (ADR 0006); the core doesn't change.

**A print look on the scene.** `EditorScene` takes `SceneLook::Print`. It
never reads the water: every valve is drawn as its picture is, open, and
there are no readings, arrows, buttons, leaks, puddles, pressure-test pieces or
pump. Text, floor and hatch are black, the board is white with a thin dark
edge, and joint pieces are mid-grey with black nuts, the same in both themes.
The board edge leaves a gap wherever a text (a riser label, a designation, a set
point, a fixture number) reaches within 1 mm of it, and the dashed guides of
empty lines are not printed: on paper they would read as pipes.
Pictures, risers and pipes keep their colours (ADR 0012), and a joint no
fitting can make stays broken in red. It adds a number under each fixture,
below the floor hatch, counted by floor x, and each reducer's set point under
its designation.

**`CabinetPrint` owns a throwaway print scene** of the live project, with its
own undo stack, editor and simulation, so the live canvas, water, undo history
and unsaved mark are never touched. The scene follows `Project::changed`.
Export and Print commit nothing themselves: a value still being typed is
committed by leaving the field, as everywhere in the app.

**The page** is A4 with 15 mm margins, portrait or landscape, whichever prints
the picture larger (portrait on a tie). The picture is centred at the top. The
band under it has the fixtures and pipes table at the left and the title block
(project name, date in the language's short format) in the lower-right corner.
The table's No., Line and Length columns are measured on the device, each as
its widest text plus 1 mm of padding a side; Fixture and Pipe share the rest
and wrap. The PDF is written at 300 dpi through `QPdfWriter`, the PNG is the
same page at 200 dpi, both through `QSaveFile`.

**Printing** is `QPrinter` and `QPrintDialog`, preset to A4 and the page's
orientation. Whatever paper the dialog leaves, the A4 page is laid out and
scaled, centred, to fit it; that layout's orientation follows the paper's shape. Export is always A4. `Qt6::PrintSupport` is linked
(ADR 0004). Our Qt is built without CUPS, so on Linux printing goes to a PDF
file only; a Linux user prints the exported PDF.

**Not tutorial actions:** they change nothing in the design, so they don't ask
the gate (ADR 0018).

## Rejected alternatives

- **Switching the live scene into the print look for a moment** — it changes
  the board the user is looking at, and a failure midway leaves it wrong.
- **Drawing the page from the model** — a second copy of all part, joint and
  pipe drawing that drifts from the canvas.
- **Names and pipes written under the fixtures** — they don't fit: the
  fixtures stand 150 mm apart, so the picture numbers them and a table names
  them.
- **CUPS** — a new library in the Linux binary and a changed Qt build in CI
  (ADR 0009, 0010).

## Consequences

- A new scene item needs a print look.
- The print-dialog tests are skipped on Windows, where the dialog is native;
  printing to a PDF printer without the dialog is still tested there.
- Qt's own Linux print dialog stays English.
- `tst_printout` covers the print look, the table, the page, the commands and
  the design's scenario.
