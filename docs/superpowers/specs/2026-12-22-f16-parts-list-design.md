# F16: parts list (design)

Date: 2026-12-22 · Roadmap: [F16](../../roadmap.md#f16-parts-list).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Outputs"
(devices, fittings, sealing materials, metres of pipe and fixture hookups; no
prices; PDF and CSV with a choice of brand).
Builds on:
- [ADR 0006](../../adr/0006-core-and-app-layering.md): rows in the core, text
  in the app;
- [ADR 0011](../../adr/0011-internationalization.md): ru, kk and en, switched
  live;
- [ADR 0013](../../adr/0013-component-catalog.md): the products, their
  sources and the exact-match rule;
- [ADR 0016](../../adr/0016-placed-parts-and-designations.md): designations;
- [ADR 0021](../../adr/0021-joints.md): joints, their fittings, seals and the
  user's choices; wrong sealing never shown before water;
- [ADR 0022](../../adr/0022-pipes-and-fixtures.md): pipes, systems, lengths
  and end fittings by rule;
- [ADR 0026](../../adr/0026-project-files.md): the last folder, the title's
  project name;
- [ADR 0029](../../adr/0029-tutorial.md) and
  [ADR 0030](../../adr/0030-the-tutorial-unit.md): the tutorial's pages and
  its unit;
- [ADR 0034](../../adr/0034-reading-the-results.md): the Results panel at the
  bottom.

Ported from: Electricity's parts list (`partslist.*`, `partslistpanel.*`,
`partslisttext.*`, `tst_partslist` core and GUI, the tutorial's
`openPartsList` action and its panel button), per
[ADR 0007](../../adr/0007-porting-from-electricity.md).

## Intent

A unit drawn on the board has to become something to buy: a list someone takes
to a shop or hands to a plumber. Today the catalog holds 83 verified products
of 11 brands (F04), and nothing reads them.

The makers split by kind. Valtec and Stout (and Itap, Giacomini and Caleffi
for a few valves) make the valves, fittings, manifolds and pipes. Gidrolock,
Neptun and Аквасторож make only leak protection. Unipak, Tangit and Loctite
make only sealing materials. So a single brand can never fill a whole list.

The tutorial's finished unit has 27 joints with 43 thread seals wound with
flax and paste (32 at ½″, 7 at ¾″, 4 at ¼″) and 12 gaskets (8 at ½″, 4 at
¾″). It has 10 nipples, 8 unions, 4 meter nut connectors, 2 adapters, 2
bushings and 2 elbows. Its 9 pipes total 38.5 m of PPR 20, with 18 end
fittings, each of whose threads is wound too in a real flat. One 10 m roll of
PTFE tape seals roughly a dozen ½″ joints, so the number of packs matters.

## The owner's choices (2026-12-22)

- **Three brand choices** (B): Plumbing, Leak protection and Sealing, each
  filling its own rows. This replaces the roadmap's "one brand per list". Not
  one brand with blank rows (A), and not one brand with the other groups
  filled in silently (C).
- **Sealing packs from how much one joint uses** (A), by thread size: the
  makers' own figures where they publish them, otherwise a practical figure
  labelled as one. Not one pack of each material (B), and not joints only (C).
- **Nut connectors and their gaskets are listed** (B). The catalog's only
  meter, Valtec VLF-15U-L, is sold without nut connectors («без сгонов»), so
  the played-back "the meter comes with them" was wrong. The nut connectors
  get a row of their own, and so do their ¾″ gaskets, in case loose
  connectors come without. Not the connectors alone (A).
- Approved as played back ("all ok"):
  - the panel along the bottom, opened from View → Parts list, for everyone,
    tabbed with Results when both are open, following every edit;
  - the columns Item, Designation, Qty, Unit, Brand, Model and Article;
  - the row order: parts in board order sharing a row when identical, then the
    joints' fittings with the user's union and extension choices, then the
    fixture hookups, then pipe metres per system as the exact sum with no
    margin, then the sealing packs;
  - fixtures are not listed (F04);
  - each selector starts at "Any brand" and is remembered by the app, not
    saved in the project file; a row whose brand doesn't make it stays blank,
    and nothing is borrowed from another brand;
  - a union's gasket comes in the box with it, so it is not a row (the
    meter's nut connectors were in this item too, until the choice above);
  - when a brand has two products for one item, the first in the catalog is
    used, except Stout's manifolds: red handles on the hot line, blue on the
    cold;
  - CSV and PDF are written in the current language, with the project name,
    the date and the three brands;
  - a tutorial page "The parts list" just before "Your water unit is ready",
    done when the learner opens the list.

## Goals

- A **Parts list** panel that turns the board into what to buy, live, in
  Russian, Kazakh and English.
- Three brand selectors that put each brand's model and article on the rows it
  makes.
- Sealing materials counted in packs that are enough for the joints.
- Export to **CSV** (`;`, BOM) and to an **A4 PDF**.
- A tutorial page that shows the list.

## Non-goals

- Prices, shops or ordering (product non-goal).
- A brand per row, editing rows by hand, or rows for things not on the board.
- Fixtures and their own hoses (F04: the list counts their hookups), the hand
  pump, tools and the stand (product non-goal).
- A reserve margin on pipe, or rounding pipe up to sticks or coils.
- Sorting, filtering, `.xlsx`, and printing (F17 adds printing).
- New products or brands (F19).

## Anti-goals

- A list that tells someone to buy the wrong thing: a product whose item or
  ends differ from the part's (F04's exact match), or a product of a brand the
  user didn't choose.
- Too few packs of a sealing material.
- A pack figure presented as the maker's when it is a practical one.
- A list that reveals a wrongly sealed joint before the water is on (ADR
  0021): sealing is totalled per material, never per joint.
- The basic flow made harder: the panel opens only when asked for.

## The panel

```
Parts list
Plumbing: [Valtec ▾]  Leak protection: [Gidrolock ▾]  Sealing: [Unipak ▾]   [Save as PDF…] [Save as CSV…]
Item                          Designation  Qty   Unit  Brand      Model            Article
Ball valve ½″                 BV1, BV2     2     pcs   Valtec     VT.123.N         VT.123.N.04
Motorized valve ½″            MV1, MV2     2     pcs   Gidrolock  ШЭП ULTIMATE…    11011021
Water meter ¾″               WM1, WM2     2     pcs   Valtec     VLF-15U-L        VLF-15U-L.110
…
Nipple ½″                                  10    pcs   Valtec     VTr.582.N        VTr.582.N.0004
Union ½″                                   8     pcs
PPR 20 × ½″ F                              9     pcs   Valtec     VTp.702.0        VTp.702.0.02004
PPR 20 × ½″ M                              9     pcs   Valtec     VTp.701.0        VTp.701.0.02004
PPR pipe 20                                38.5  m     Valtec     VTp.700.FB20     VTp.700.FB20.20
Flax                                       1     pack  Unipak     Unigarn 100 g    1500950
Sealing paste                              1     pack  Unipak     Multipak 50 g…   5520005
```

- A dock along the bottom titled **Parts list**, opened and closed by a
  checkable **View → Parts list**. It is part of the basic UI, shown whether
  "Show engineering details" is on or off. When the Results panel is also
  shown, the two share the bottom as tabs.
- Closable with its ✕. Not open at launch.
- It follows every change to the board and every language switch.
- The top row holds the three brand selectors, **Save as PDF…** and **Save as
  CSV…**.

## Rows

Five groups, in this order. Each row has a quantity and a unit (pieces,
metres or packs).

1. **Parts**, in board order (`Project::partIds()`), the leak controller and
   floor sensors included. Parts of the same catalog type share one row, with
   every designation ("BV1, BV2") and the count, except manifold sections,
   which get one row per line (cold, then hot) whatever the brands. Flipping,
   set points and engineering values don't split a row.
2. **The joints' fittings**: every fitting of every joint, riser joints
   included, following the way the user chose (plain, union, extension),
   counted per catalog fitting, nut connectors included. No brand in the
   catalog has a verified nut connector (ADR 0013), so that row stays blank.
3. **Fixture hookups**: the pipes' end fittings (ADR 0022), counted per
   catalog fitting.
4. **Pipe**: one row per system (each system has one diameter), in metres:
   the exact sum of the pipes' lengths, one decimal.
5. **Sealing**: the thread windings, totalled per material (see Sealing
   packs). Then one gasket row per thread size for the nut connectors' nuts
   (on today's catalog, ¾″), one gasket per nut connector, with no brand:
   none makes one. A gasket under a union's nut is not a row; it comes with
   the union. A gasket chosen on any other seal is not a row either, so the
   list never shows a wrong choice.

The item text is the catalog name, translated, with the thread size where the
name doesn't already carry one ("Ball valve ½″"). Fixtures, the hand pump and
anything drawn only while the water runs are not listed. The list follows the
board as it is, so during a pressure test it shows the meter spacer and the
plugs that are on the board.

## Brands

- Three selectors: **Plumbing**, **Leak protection** and **Sealing**.
  - Leak protection: the motorized valve, the leak controller and the floor
    sensor (the palette's Leak protection group).
  - Sealing: the sealing materials.
  - Plumbing: every other part, fitting and pipe.
- Each lists **"Any brand"** first, then the brands with products in its
  group, sorted alphabetically.
- "Any brand" is the default. Each choice is an app setting, not stored in the
  project file. A remembered brand that is no longer in the catalog falls back
  to "Any brand". No file format change.
- A row gets the chosen brand's product whose `item` is the row's catalog id
  (exact match, F04). With two or more, the first in catalog order is used,
  except for manifolds that name a line (Stout's red- and blue-handled ones),
  which go only on that line's manifold row.
- With no product of that brand for a row, the Brand, Model and Article cells
  stay empty. A product is never borrowed from another brand.
- Engineering values (F14) never change matching.

## Sealing packs

- Each thread seal uses an amount of its sealing material that depends on its
  thread size (¼″, ½″, ¾″). Flax with paste uses two materials, flax and
  paste, which are bought separately and get a row each.
- The seals counted are those of every joint, with the sealing the user
  chose, and one ½″ thread wound with the default sealing (flax with paste)
  where each pipe end fitting screws on: a manifold outlet and a fixture
  inlet. ADR 0022 shows no seal there, because it can't be got wrong, but a
  real fitting there is wound. On the tutorial unit that is 50 seals at ½″,
  7 at ¾″ and 4 at ¼″.
- The figures are catalog data with their sources. A maker's own figure needs
  a source on the maker's site, as F04's products do. Where no maker publishes
  one, a practical figure is used, and the catalog and the ADR label it as
  practical, the way ADR 0022 labels the default pipe lengths.
- The amount needed is the sum over the seals; the packs are that amount over
  the chosen product's pack size, rounded up.
- With "Any brand", or a sealing brand without a product for that material,
  there is no pack size: the row gives the amount itself (grams, metres or
  millilitres).
- The research is part of the build. The pack sizes are already in the
  products' models (Unigarn 100 g, Multipak 50 g and 200 g, PTFE tape 10 m,
  Uni-Lock and Loctite 55 160 m, Loctite 577 50 ml).

## Exports

- **CSV:** in the current language, UTF-8 with a BOM, `;` between fields,
  CRLF after each row, the language's decimal sign; a field with `;`, `"`, CR
  or LF quoted, its `"` doubled. It opens with the same heading the PDF has,
  as two-field lines: "Parts list", then "Project;<name>", "Date;<date>" and
  one line per selector ("Plumbing;Valtec"). An empty line follows, then the
  table's header row and its rows.
- **PDF:** A4 portrait, black on white whatever the theme. It has a title
  ("Parts list"), the project name (the file name, or "Untitled"), the date,
  the three brands, then the table, which continues onto further pages.
- With all three selectors on "Any brand", both leave out the Brand, Model
  and Article columns.
- The save dialog starts in the last used folder with a name made from the
  project's ("Untitled - parts list.pdf"). Exporting doesn't mark the project
  changed. A failed write shows a message box naming the file and the error.

## The tutorial page

- A new page, **"The parts list"** (id `parts-list`), between "Running water"
  and "Your water unit is ready". Its text says what the list is for (what to
  buy for this unit), that the three selectors fill in real models and that it
  can be saved as PDF or CSV.
- One expected action, `openPartsList`, which the app ticks off. A **Parts
  list** button on the tutorial panel, shown only while that action is next,
  is ringed. Opening the list from View → Parts list also ticks it off.
- The tutorial goes from 30 to 31 pages. Pages from "Your water unit is
  ready" on move one place later.

## Approaches considered

- ***Port Electricity's parts list:*** **chosen.** The core works out the
  rows as data (testable without a window), the app makes their text, shows
  them in a bottom dock and writes CSV and a `QTextDocument` printed to
  `QPdfWriter`. The new figures are catalog data.
- *Rows worked out in the panel's code:* the logic would sit where the core
  tests can't reach it (ADR 0006).
- *A hand-drawn PDF:* page breaks and the table's layout by hand.
- *Qt PrintSupport for the PDF:* a module that F17 brings with printing.
- *Pack figures in code:* catalog facts are data with their sources (ADR
  0013).

## Existing tests that change

The owner's approval of this design approves exactly this change:

- `tst_tutorialscript::embeddedScriptLoads` lists the main path's page ids:
  `parts-list` goes in before `stop`, and `pageOf("stop")` becomes 24
  instead of 23.
- The page counter counts up to "Your water unit is ready", so its total goes
  from 24 to 25 in eleven checks of `tutorialStepLabel`, and nothing else in
  them changes:
  - `tests/gui/tst_tutorialapp.cpp` lines 396, 463, 475, 672 and 685 ("Page N
    of 24" becomes "of 25"), 598 ("Page 24 of 24" becomes "Page 25 of 25"),
    and 714 («Страница 5 из 24» becomes «из 25»);
  - `tests/gui/tst_tutoriallaunch.cpp` lines 180, 202, 242 and 260 ("of 24"
    becomes "of 25").

Any other change to an existing test goes to the owner first.

## Constraints

- Red/green TDD; the core test is ported first against an empty stub.
- No new Qt module: `QPdfWriter` and `QTextDocument` are in Qt Gui.
- New texts in ru, kk and en, checked by the translation check.
- `docs/windows-ci.md`'s rules (no empty raw `u""` as `QStringView`, file
  names legal on Windows) and clang-format.
- Every product and figure keeps F04's sourcing rules.
- An ADR (0035) for the parts list, amending 0013 for the new catalog data,
  indexed in the same commit.

## Scenario test

`tst_partslistgui::scenario`, driven by real clicks:

1. The tutorial's finished unit. View → Parts list opens the panel. Assert the
   parts rows with their designations and counts, the 10 nipples and 8 unions,
   the 18 end fittings, 38.5 m of PPR 20, and the flax and paste rows in
   amounts (all "Any brand"). Assert 4 nut connectors and 4 ¾″ gaskets,
   and no ½″ gasket row.
2. Choose Valtec for Plumbing and Unipak for Sealing. Assert the ball valves'
   model and article, the union row blank (Valtec makes none), the pipe's
   product, and the flax and paste in packs.
3. Delete a fixture: its pipes' metres and end fittings leave the list.
4. Save CSV and PDF into a temporary folder by the dialogs. Assert the CSV's
   BOM, `;`, heading lines (project, date, brands), header and rows, and that
   the PDF is one A4 page with the title.
   A write into a missing folder shows the error box.
5. Screenshots of the panel in Russian, Kazakh and English, and of the
   tutorial page with its ring.

The tutorial walk (`tst_tutorialwalk`) walks the new page by its ring.

## Builder's calls (for the owner to check)

- With "Any brand" (or a sealing brand without that material) a sealing row
  shows the amount (g, m, ml) instead of packs.
- During a pressure test the list shows what is on the board: the spacer and
  plugs.
- The panel isn't open at launch and its open state isn't remembered, as in
  Electricity. (Results remembers its own, by ADR 0034.)
- Exports leave out Brand, Model and Article only when all three selectors are
  on "Any brand".
- Engineering values (F14) never change matching or rows. A raised rating can
  therefore sit above a listed product's rating.
- Manifold sections get a row per line, whatever the brands, so the rows
  don't change with the brand.
- Each pipe end fitting's thread counts as one ½″ seal wound with flax and
  paste, so the packs are enough for a real unit.
- The CSV opens with the PDF's heading lines (project, date, brands) and an
  empty line before the table, as the approved "CSV and PDF … with the project
  name, the date and the three brands" asks.

## Left to the builder

- The catalog keys for the figures, the pack sizes, the flax/paste split and
  the manifolds' line, and how the group of an item is known.
- The ru and kk wording, the exact item texts and the tutorial page's text.
- Column widths and wrapping, and the PDF's fonts and margins.
- How the rows are typed in the core, and the tests' names.
