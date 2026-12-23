# F17: cabinet printout (design)

Date: 2026-12-23 · Roadmap: [F17](../../roadmap.md#f17-cabinet-printout).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Outputs"
(cabinet printout: PNG, PDF and print).
Builds on:
- [ADR 0004](../../adr/0004-dependencies.md): `Qt6::PrintSupport` for the
  parts list and the printout;
- [ADR 0005](../../adr/0005-ui-qt-widgets-graphics-view.md) and
  [ADR 0006](../../adr/0006-core-and-app-layering.md): the cabinet is a
  `QGraphicsScene` in the app; drawing stays out of the core;
- [ADR 0011](../../adr/0011-internationalization.md): ru, kk and en;
- [ADR 0012](../../adr/0012-dark-theme-and-svg-art.md): the theme's colours
  and the SVG pictures;
- [ADR 0016](../../adr/0016-placed-parts-and-designations.md) and
  [ADR 0022](../../adr/0022-pipes-and-fixtures.md): designations, fixtures
  on the floor by x, pipes with a system and a length;
- [ADR 0024](../../adr/0024-live-state-beside-the-design.md): the water as
  live state beside the design;
- [ADR 0026](../../adr/0026-project-files.md): the last folder, the project
  name;
- [ADR 0029](../../adr/0029-tutorial.md): what the tutorial filters;
- [ADR 0035](../../adr/0035-parts-list.md): the parts list's A4 PDF, its
  suggested names and the suffix rule.

Ported from: Electricity's panel printout (`panelprint.*`, the print look of
its scene, `tst_printout`), per
[ADR 0007](../../adr/0007-porting-from-electricity.md).

## Intent

A finished unit has to leave the screen. The parts list (F16) says what to
buy; the printout says how it goes together. It is for handing the design to
the plumber who builds the cabinet, or for keeping it with the flat's papers.

On paper nothing can be clicked. Today a pipe's type and length, a fixture's
name and a reducer's set point show only in Properties, so the page has to
carry them. Most of what the canvas shows besides is the water, not the
design, and must stay off the page.

## The owner's choice (2026-12-23)

The owner asked to "just start" and left the choices to the builder. The
first message offered A (the picture only), B (the picture with the pipes'
types and lengths, the fixtures' names and the reducers' set points) and C
(B and a table of every joint's fittings and sealing), with B recommended.
This design is B. Everything below that the owner has not seen is a
builder's call, listed at the end.

B's pipe and fixture texts don't fit on the picture itself: the tutorial's
fixtures stand 150 mm apart, while "Bath and shower mixer" at the canvas's
text size is about 250 mm long, and the pipes leave the manifolds 30 mm
apart. So the picture numbers the fixtures, and a small table on the page
gives each fixture's name and its pipes.

## Goals

- **File → Export cabinet picture…** writes the page as a PDF (the default)
  or a PNG.
- **File → Print…** (Ctrl+P) prints the same page.
- The page is the design as a plumber needs it: every part with its
  designation, the joints, the pipes in their line's colour, the fixtures
  numbered, each reducer's set point, the table of fixtures and pipes, and a
  title block.
- Exporting or printing never changes the canvas, the water, the undo
  history or the unsaved mark.

## Non-goals

- A table of joints, their fittings and sealing (C).
- Pipe labels on the picture itself.
- Several pages, tiling, or other paper sizes from the export. The print
  dialog may still offer other paper; the page is laid out for what it
  leaves.
- Print preview, or printing the parts list.
- ГОСТ drawing frames and stamps (the product design's non-goals).
- A tutorial page.
- Printing on Linux to real printers (see Constraints).

## Anti-goals

- A page that disagrees with the design: a missing part or pipe, a wrong
  designation, a fixture under the wrong number, a wrong set point or length.
- A page that shows a moment of the water as if it were the design: a closed
  valve, a reading, a leak, a puddle, an alarm, the pump.
- Exporting that disturbs the user's canvas or simulation.
- Light text on white paper, or text too small to read on A4 for the
  tutorial unit.

## The page

```
┌──────────────── A4, 15 mm margins ────────────────┐
│ Cold                         Hot                  │
│  BV1 [▯]                      BV2 [▯]             │
│  …                            …                   │
│ PRV1 [▯]─(PG2)               PRV2 [▯]─(PG4)       │
│ 3.0 bar                      3.0 bar              │
│  M1 [▯▯▯] M2 [▯▯▯] C1         M3 [▯▯▯] C2         │
│      ││││││                        │││            │
│  [mixer][basin][bath][wc][washer]  [dishwasher]   │
│ ─────────────────────────────────────────────────  │
│     1      2      3     4     5         6         │
│                                                   │
│ No. Fixture            Line  Pipe           Length│
│ 1   Kitchen mixer      Cold  PPR pipe 20 …   8.0 m│
│                        Hot   PPR pipe 20 …   8.0 m│
│ 2   Washbasin mixer    Cold  …                    │
│ …                                                 │
│                              ┌──────────────────┐ │
│                              │ My flat          │ │
│                              │ 23.12.2026       │ │
│                              └──────────────────┘ │
└───────────────────────────────────────────────────┘
```

### The picture

What the canvas draws for the design:

- the board, the risers with their Cold and Hot labels, and the floor with
  its hatch;
- every part with its designation, the leak controller and its sensors;
- every joint, a nut where it comes apart, and a joint no fitting can make
  drawn broken in red, as on screen: that is the design's own state;
- every pipe along its route, in its line's blue or red.

Added for paper:

- **A number under each fixture**, below the floor line, centred: 1, 2, 3…
  by floor x from left to right. Fixtures never overlap on the floor
  (ADR 0022), so the order is always clear. The numbers exist only on the
  page.
- **Each reducer's set point** under its designation, as the readings write
  pressure ("3.0 bar", "3,0 бар"): the plumber sets the reducer to it. It is
  the part's own set point, the catalog's default unless the user changed it.

Left out, because it is the water or editing:

- valve handles as the water has them: every valve is drawn as its picture
  is, open; gauge needles at rest;
- readings (gauges, meters, flows), flow arrows, fixtures' on/off buttons;
- leaks, drops, puddles and their litres, wet sensors, the controller's
  alarm;
- the pressure test: the pump and its hose, plugged fixtures dimmed, capped
  pipes, flagged leaks;
- the selection, the pipe tool's ring and line, the pump pick's rings, the
  drag preview, the tutorial's rings.

**The print look**, the same in both themes: black text, a white board with
a thin dark edge instead of the screen's grey, joint pieces mid-grey with
black nuts, the floor and hatch black. Part and fixture pictures keep their
colours (ADR 0012 already makes them read on a light background), and so do
the risers' and pipes' blue and red.

The picture's area is what View → Fit shows (the board, the floor under it
and every fixture), widened to take any label or number that sticks out of
it.

### The table: fixtures and pipes

One row per pipe; a fixture with two pipes takes two rows, its number and
name on the first. Fixtures in number order, and a fixture's pipes cold
first, then hot.

| Column | Text |
|---|---|
| No. | the fixture's number on the picture |
| Fixture | its catalog name |
| Line | Cold or Hot: the line of the manifold outlet the pipe comes from |
| Pipe | the pipe system's catalog name |
| Length | the pipe's length, one decimal, "8.0 m" |

A fixture with no pipe yet gets one row with "—" in Line, Pipe and Length,
so every number on the picture is in the table. A unit with no fixtures has
no table. The table is the design only: a pipe broken in the water is still
listed as it was designed.

### The title block

In the lower-right corner, framed: the project name (the file name without
its extension, or "Untitled", as the parts list's exports have it) and the
export date in the language's short date format.

### Size and layout

- **One A4 page**, 15 mm margins, black on white whatever the theme.
- The table and the title block sit below the picture: the table at the
  left, the title block in the lower-right corner. Table cells wrap rather
  than cut text.
- **Portrait or landscape, whichever lets the picture print larger.** The
  picture keeps its proportions and is centred above the table.
- For the tutorial unit (about 1.4 × 1.3 m of board, floor and fixtures)
  that is portrait at about 1 : 8, so the canvas's 22 mm designations print
  near 2.8 mm (8 pt).
- **PDF:** A4 at 300 dpi through `QPdfWriter`, the embedded DejaVu Sans.
  **PNG:** the same page at 200 dpi, white, 1654 × 2339 px in portrait or
  2339 × 1654 in landscape.

### Commands

- **File → Export cabinet picture…** opens the save dialog with two types,
  PDF files (the default) and PNG files. It starts in the last used folder
  (ADR 0026) with the suggested name "<project name> - cabinet"
  (translated). The type chosen decides the format; a missing suffix is
  added, and an existing file asks before it is replaced, as the parts list's
  exports do (`withSuffix`). A successful save remembers the folder.
- **File → Print…** (Ctrl+P) opens the print dialog, preset to A4 and the
  page's orientation, and prints the page laid out for whatever page the
  dialog leaves. Cancelling prints nothing.
- The File menu becomes: New, Open…, Open Recent, —, Save, Save As…, —,
  Export cabinet picture…, Print…, —, Quit.
- A failed write shows the window's file error box with the text Save uses
  ("Can't save %1: %2").
- **Not tutorial actions:** they change nothing in the design, so they work
  on every tutorial page, during the pressure test and while time runs,
  without asking the gate (ADR 0018).

## Constraints

- **Layering (ADR 0006):** this is drawing, so it lives in the app. The core
  is not expected to change.
- **`Qt6::PrintSupport`** is linked for `QPrinter` and `QPrintDialog`
  (ADR 0004 already lists it for F17). Our Qt is built with
  `-no-feature-cups`, so on Linux the print dialog can only print to a PDF
  file and lists no printers. On Windows it prints to real printers. This
  stays as it is: CUPS would add `libcups` to the Linux binary and change
  the Qt build in CI (ADR 0009, 0010). A Linux user prints the exported PDF.
- **Windows CI:** `QPrintDialog` is native on Windows and can't be driven by
  a test, so the print-dialog tests are skipped there; printing to a PDF
  printer without the dialog is still tested there. The rules in
  `docs/windows-ci.md` apply to all new code and tests.
- Texts in ru, kk and en; the translation check passes (ADR 0011).
- Red/green TDD; an offscreen GUI scenario test with screenshots; the full
  suite and the six gates (ADR 0008).
- The new decisions get ADR 0036; the roadmap is updated.

## Approaches considered

- **A. A separate print copy of the cabinet. Chosen.** At export time the
  app builds a second, hidden scene of the same project in a print look:
  black text, no water, the numbers and set points added, no editing
  overlays. It is painted onto the page (PDF writer, image or printer) and
  thrown away. The live canvas and the simulation are never touched. This
  is how Electricity's printout works, so its code ports with renames.
- **B. Switch the live canvas into a print look for a moment.** Less code,
  but it changes the board the user is looking at, and a failure midway can
  leave the selection or the water's look wrong.
- **C. Draw the page separately from the model.** Duplicates all part,
  joint and pipe drawing in a second place that drifts out of step with the
  canvas. Rejected.

## Existing tests that change

- `tst_files::fileMenuItemsInOrder` checks the File menu's exact items. Its
  expected list gains `"exportPictureAction"`, `"printAction"` and a
  separator between Save As… and Quit:
  `newAction, openAction, recentMenu, -, saveAction, saveAsAction, -,
  exportPictureAction, printAction, -, quitAction`. Its text-and-shortcut
  loop gains the two new items. No other expected value changes. **This
  needs the owner's yes before it is made.**

No other existing test is expected to change. If one does, it goes to the
owner first.

## Scenario test

The roadmap's scenario made concrete, on the tutorial unit with its
fixtures (`tst_printout`, GUI):

1. Load the tutorial unit, open the inlet valves, run time, turn the kitchen
   mixer on, close one manifold outlet's valve, and select PRV1, so the
   canvas shows readings, flow, a closed valve and a selection.
2. File → Export cabinet picture…, choose PNG files and a name in a
   temporary folder (the dialog answered by the test). The file is
   1654 × 2339 (portrait, as the layout picks for this unit) and a corner
   pixel is white. The canvas still has PRV1 selected, the same valve
   closed, the mixer on and the same readings; the undo stack and the
   unsaved mark are unchanged. The PNG is copied to the screenshots and
   inspected: numbers 1–6 under the fixtures, "3.0 bar" under PRV1 and PRV2,
   no readings, every valve open, the table's nine pipe rows, the title
   block.
3. Export again as PDF: the file exists, starts with `%PDF`, and its page is
   A4 (595 × 842 pt).
4. File → Print…: the print dialog opens; the test points it at a PDF file
   in the temporary folder and accepts; the file exists and is a PDF.
   Skipped on Windows (native dialog).
5. Exporting into a folder that doesn't exist shows the error box and
   writes nothing.
6. Russian and Kazakh: export a PNG in each; the screenshots show the
   table's headings, the fixtures' names, "бар" and the decimal comma, and
   the date in that language's format.
7. During the tutorial, both commands work and the page doesn't change.

Unit tests (app library, no window) cover: the fixture numbers by floor x;
the table's rows (two for a mixer, "—" for an unpiped fixture, none
without fixtures); the set point text per language; the page layout
(orientation by the picture's shape, the picture above the table and the
title block, nothing outside the printable area); the print scene leaving
out the water for a project whose simulation has a valve closed, a fixture
on, a leak and the pump; the PNG and PDF sizes; and a write failure's
message.

## Builder's calls (for the owner to check)

1. Fixtures are numbered on the picture and named in a table, instead of
   being named under their pictures, because the names don't fit there (see
   "The owner's choice").
2. Pipes are not labelled on the picture; their type and length are in the
   table, one row per pipe, with the line it comes from.
3. Every valve prints open, as its picture is drawn, whatever the water has.
4. A joint no fitting can make prints broken in red, as on screen: it is the
   design's own state, and the page must not hide it.
5. The board prints white with a thin dark edge, not the screen's grey, to
   save ink and keep the joints and labels readable on a black-and-white
   printer.
6. One menu item for both formats, PDF the default; the suggested name is
   "<project name> - cabinet".
7. The title block holds the project name and the date only.
8. Export and Print aren't tutorial actions and work at any time.
9. The page doesn't follow "Show engineering details": the set point is
   always printed, since the plumber needs it, and nothing else of the
   details is.

## Left to the builder

How the scene gets its print look (a look passed to `EditorScene`, as
Electricity's `SceneLook::Print`, and what each item does in it); how the
print scene gets a simulation and an editor without disturbing the live
ones; the board's exact edge and the joints' grey; the numbers' and set
points' exact place and size; the table's fonts, column widths and row
heights within "cells wrap"; the title block's size; the picture's margin;
the suggested name's translations; ADR 0036; the roadmap update.
