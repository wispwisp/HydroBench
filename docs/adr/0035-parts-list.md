# 0035. The parts list

- **Status:** Accepted
- **Date:** 2026-12-23

## Context

A unit drawn on the board has to become something to buy. The catalog holds
verified products ([ADR 0013](0013-component-catalog.md)) that nothing reads.
F16 ([design](../superpowers/specs/2026-12-22-f16-parts-list-design.md)) adds
a Parts list panel with CSV and A4 PDF export. The makers split by kind:
plumbing, leak protection and sealing materials come from different brands, so
one brand can never fill a whole list. Sealing is bought in packs, and the
catalog didn't say how much one joint uses.

## Decision

**Rows are data in the core** (ADR 0006). `partsList(project, brands)` returns
`PartsRow`s in five groups: parts in board order, the joints' fittings, the
pipes' end fittings, pipe metres per system, then sealing materials and
gaskets. `partslisttext` words them; the panel, the CSV and the PDF share that.
Parts of one type share a row, except manifold sections, which get one row per
line, cold then hot, whatever the brands. Fitting, hookup and pipe rows are in
catalog order within their group. An item's name carries its thread size where
it has none: a part's from its `in` port, a fitting's from its first end, a
gasket's its own; parts without ports, pipe and sealing get none.

**Three brand groups, kept as app settings.** Plumbing, Leak protection (the
parts flagged so) and Sealing each have a selector. "Any brand" is the default,
and a remembered brand that is gone from the catalog falls back to it. The
project file doesn't change.

**Matching is exact, first in catalog order.** A row takes the chosen brand's
product with the same `item` (and material, for sealing). A manifold product
that names a line goes only on that line's row. Nothing is borrowed from another
brand, and engineering values never change matching.

**Sealing packs come from the use per seal.** Each winding lists its materials
with the amount one seal takes per thread size; flax with paste has two. The
packs are the sum over the seals divided by the product's pack size, rounded
up; without a product the row gives the amount (g, m, ml). The seals are every
joint's, with the sealing chosen, and one ½″ thread of flax with paste for each
pipe end fitting, so the packs are enough for a real unit. Sealing is totalled
per material, so the list never shows which joint is sealed wrongly (ADR 0021).

**All five figures are practical,** and the catalog labels them so: none is a
maker's figure. No maker states a use per seal on a domain listed for its brand
(pages accessed 2026-12-22); each was chosen a little generous.

| Material | ¼″ | ½″ | ¾″ |
|---|---|---|---|
| Flax, g | 0.5 | 1 | 1.5 |
| Paste, g | 0.5 | 1 | 1.5 |
| PTFE tape, m | 0.5 | 0.8 | 1.0 |
| Sealing thread, m | 0.3 | 0.55 | 0.75 |
| Anaerobic gel, ml | 0.15 | 0.3 | 0.4 |

**Nut connectors and their gaskets are listed** (the owner's choice). The
catalog's meter, Valtec VLF-15U-L, is sold without nut connectors, so they are
a fitting row, and the gaskets are one row per thread size, with one gasket per
nut connector of that size. A union's gasket comes with the union. A gasket
chosen as the sealing on any other seal is not a row, and gasket rows never take
a brand's product.

**New catalog keys,** which amend ADR 0013:

- `connections.json`: a sealing's `uses`, each with `material`, `name`, `unit`
  (`g`, `m`, `ml`), `perSeal` for ¼″, ½″ and ¾″, and either `"practical": true`
  or `sources` on the site of a brand that sells the material;
- `products.json`: `material` and `packAmount` on a sealing's product, `line`
  (`cold`, `hot`) on a manifold's;
- `parts.json`: `leakProtection`.

**The panel** is a bottom dock opened by View → Parts list, not open at launch
and not remembered, tabbed with Results. It always shows all seven columns.
While it shows, alone or tabbed, the bottom area spans the window's width, as
the columns need it; otherwise
[ADR 0034](0034-reading-the-results.md)'s rule stands, and Results lies under
the board only. This amends ADR 0034.

**Exports** carry the project name, the date and the three brands, in the
current language. The CSV is UTF-8 with a BOM, `;` and CRLF. The PDF is a
`QTextDocument` written to `QPdfWriter` (Qt Gui, no new module): A4 portrait,
black on white, 7 pt with set column shares, as the automatic layout squeezed
the item column. The tutorial unit's full list fits one A4 page in en, ru and kk
with all three brands chosen (pinned by `pdfIsA4`) and in the scenario's export
(pinned by the scenario); longer lists or longer translations continue onto
further pages, the header repeating. The app embeds DejaVu Sans
(`setupApplication`), so the layout does not depend on the system's fonts; the
7 pt table leaves roughly 30 pt of slack in ru. Both exports leave out Brand,
Model and Article only when all three selectors are on "Any brand".

**The tutorial** ([ADR 0029](0029-tutorial.md)) has a new action,
`openPartsList`, on a page "The parts list" between "Running water" and "Your
water unit is ready". The app ticks it off when the list opens, from the
tutorial panel's "Parts list" button or View → Parts list; Next on that page
opens the list. Opening a panel isn't a `UserAction`, so the gate doesn't see
it.

## Rejected alternatives

- **One brand per list** — no brand makes all three kinds.
- **Rows worked out in the panel** — out of reach of the core tests.
- **Pack figures in code** — they are catalog facts with their sources.
- **One pack of each material, or counting joints only** — a flat could run out.
- **Qt PrintSupport or a hand-drawn PDF** — a module F17 brings, or page
  breaks and table layout by hand.

## Consequences

- A new sealing material needs its use per seal and each of its products a
  pack; a new leak protection part needs the flag.
- `tst_partslist` pins the rows and the CSV text in the core; `tst_partslistgui`
  covers the panel, the exports, the tutorial page and the spec's scenario.
- The pipe is the exact sum of the lengths, with no reserve.
- A rating raised by hand can sit above the listed product's rating.
- **Open question for the owner:** Henkel's data sheet for Tangit Uni-Lock
  (`datasheets.tdx.henkel.com/TANGIT-Unilock-en_DE.pdf`) gives ½″ 6–8 wraps and
  400 joints per 160 m, ¾″ 7–9 wraps and 275 joints, and twice the wraps on
  plastic threads (the catalog's threads are all metal). `henkel.com` is not
  among the domains ADR 0013 accepts for Tangit or Loctite, so the figure is
  not used as a source and the domain is not added.
