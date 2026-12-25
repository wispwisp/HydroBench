# 0013. Component catalog

- **Status:** Accepted
- **Date:** 2026-12-07

## Context

The editor offers parts (valves, filters, gauges, tees, manifolds, leak
protection), fixtures, pipes, fittings and sealings that mirror the local
market. Their data and pictures must ship inside the single static executable,
and the simulation (`hydrocore`, no GUI) needs the same data as the UI. The
design is ported from Electricity ([ADR 0007](0007-porting-from-electricity.md)).
Reference values for ratings and fixtures are in
[ADR 0014](0014-plumbing-reference-data.md).

## Decision

### Files

The catalog is five JSON files in `resources/catalog/`, embedded as
`:/catalog/<name>.json` and loaded by `loadCatalog` in `hydrocore`. Each has
`"schemaVersion": 1`; any other version is an error.

- `parts.json`: `parts` with id, name, description, picture, size in
  millimetres, optional `directional`, `ratedPressure`, `loss`, `scale`, and
  `ports` (name, x, y, thread, gender, optional `nut`, `separable`).
- `fixtures.json`: `fixtures` with the same text, size and ports, plus `flow`
  and `minPressure`.
- `connections.json`: `fittings`, `sealings` and `pipes`.
- `palette.json`: `groups` of entries, each naming one part or one fixture and
  a `purpose`. The palette is data, not code.
- `products.json`: `brands` (`name`, `domains`) and `series` (`brand`,
  `series`, `sources`, `products`). A source has a `url` and the date it was
  `accessed` (`YYYY-MM-DD`); a product has `model`, `article`, `item` and an
  optional `ratedPressure`.

### Rules

- One id space: ids are unique across parts, fixtures, fittings, sealings and
  pipes.
- Every error is collected and reported together; a broken file does not hide
  the others.
- Pictures are drawn upright in millimetres. A part with `in` and `out` has
  `in` on the top edge and `out` on the bottom edge; a side part's single port
  is on its left edge, a `side` port on the right edge. A manifold section has
  `in` on the left, `out` on the right and its outlets on the bottom. A
  fixture's inlets are on the top edge; a mixer's `hot` is left of its `cold`.
- Each port is an SVG element with id `port-<name>` whose bounds contain the
  catalog position.
- The three gauges share one picture, being the same size. The plugs do not:
  pictures are to scale, so `plug-1-4` has its own, with the gauge's ¼″
  (13.2 mm) thread.
- Pictures are rendered with `QSvgRenderer`; the `imageformats` and
  `iconengines` plugins stay excluded from the static build.
- The embedded catalog is part of the build: `embeddedCatalog()` loads it once
  and calls `qFatal` with every error if it is broken.
- Products: a source counts only on the maker's own site. Its URL is
  `https://`, and its host equals one of the brand's domains or ends with
  `.` and that domain (`www.valtec.ru` counts, `notvaltec.ru` and
  `valtec.ru.example.com` do not). A domain must contain a dot: `""` or `ru`
  would accept any host, or every shop under a top-level domain. Shops and
  marketplaces never count. The loader checks a source's host only against
  the brand's listed domains; that each listed domain is the maker's own site
  and not a shop's is checked by hand when the brand is added. Neptun's
  products cite teploluxe.ru: it is the manufacturer's own site, the
  products' passports and EAEU declaration name that manufacturer (ООО «Груп
  Атлантик Теплолюкс»), and neptun-mcs.ru was unreachable. Domains are
  compared in lower case, and an IDN domain is written in Unicode
  (`аквасторож.рф`, not its `xn--` form), as `QUrl::host()` returns it.
  Every source carries a valid date it was accessed, and a series needs at
  least one. A product is never invented: what cannot be verified on a
  maker's site is left out. Products carry no
  prices. A brand needs domains and is unique; a product is unique by brand
  and model. A product's `item` is a part, fitting, pipe or sealing id, never
  a fixture (fixtures are not sold as unit parts). A product has a rating
  exactly when its item has one (a sealing has none); the value may differ
  from the item's default, as its source states, and must be positive.
- A port element's bounds include its outline (Qt Svg's `boundsOnElement`),
  so a shape at a port is inset by half the outline width: the outline's
  outer edge lies on the picture edge and nothing is clipped.
- Elements a later feature moves have ids: `handle` on the ball valves (the
  wing handle, drawn open, along the pipe) and on the motorized valve (the
  drive's position knob, drawn open); `handle-<n>` on a manifold section, the
  lever of the ball valve on `outlet-<n>`, drawn open, along the outlet;
  `needle` on the gauge, drawn at zero and
  turning 270° clockwise about the dial centre (51, 30) to full scale;
  `arrow` on every directional part.
- Side parts are drawn as they sit on a horizontal side port, thread on the
  left. The text of a gauge's scale is not in the picture; F04 shows it in
  the entry's name.

### Part forms

Each part takes the market's most common form (F04's market research,
2026-12-07). Two points are not the first plan's:

- `air-vent` is ½″ male, not ¾″ female. The market sells ½″ male vents
  (Valtec VT.502.NH.04: "присоединения 1/2" (резьба - наружная)"; Stout's
  vents are ½″ and ¾″ male); no ¾″ female vent was found. It sits on the
  manifold's free ¾″ male end through a ¾″ F × ½″ F adapter
  (`adapter-3-4f-1-2f`, a fitting); the tutorial unit closes that end with
  `manifold-cap` instead (ADR 0014). The maker's note: Valtec's VT.502.NH
  page recommends the vent for closed heating systems and does not state
  drinking-water use.
- A manifold section has `in` ¾″ female on the left, `out` ¾″ male on the
  right and ½″ male outlets below, with a ball valve on each outlet: the F04
  design asks for one, and the products have them (Valtec VTc.580.N, Stout
  SMB-6200/6201). Both makers state only that the body has one female and one
  male end; which is the inlet is this unit's convention. `manifold-cap`
  (¾″ female) closes the male end. The picture is 71 mm tall, as
  VTc.580.N.0502 is (70.5 mm), so the outlets sit at y = 71.

### Default ratings

A part's or fitting's default rating is the lowest rating among its products
in that research: the conservative choice. A pipe-to-thread fitting takes its
pipe's rating, whatever its own products state. Three thread fittings have no
verified product and take the lowest rating of all thread-to-thread fittings
(R17). Gauges, the leak controller and the floor
sensor never leak from pressure and have none.

| Part | bar | Set by | Source |
|---|---|---|---|
| `ball-valve` | 40 | Valtec VT.123.N.04, VT.121.N.04 (PN 4.0 MPa) | [STANDART passport][valtec-standart] |
| `ball-valve-union` | 40 | Valtec VT.127.N.04 | [STANDART passport][valtec-standart] |
| `check-valve` | 10 | Caleffi 3047, 304740 (max. working) | [304740 page][caleffi-304740] |
| `y-strainer` | 20 | Valtec VT.192.N.04; Stout SFW-0011-000015 | [VT.190-192 passport][valtec-vt192] |
| `meter` | 16 | Valtec VLF-15U-L.110 (PN 1.6 MPa) | [VLF passport][valtec-vlf] |
| `meter-spacer` | 25 | Valtec VTp.789.110.04 | [VTp.789 passport][valtec-vtp789] |
| `reducer` | 16 | Valtec VT.089.N.04; Caleffi 533441 (Stout SVS-1010-000015, a piston type, moved to `piston-reducer` by [ADR 0038](0038-catalog-extension.md)) | [VT.089 passport][valtec-vt089] |
| `arrestor` | 10 | Valtec VT.CAR19.I.04001; Caleffi 525040 | [VT.CAR19 passport][valtec-car19] |
| `tee` | 16 | Stout SFT-0019-000012 | [SFT tee page][stout-tee], [SFT passport][stout-sft] |
| `manifold-2`, `-3`, `-4` | 10 | Valtec VTc.580.N.0502, .0503 (PN 1.0 MPa); Stout SMB-6200-341202/03/04, SMB-6201-341202/03/04 (10 bar working) | [VTc.580 passport][valtec-vtc580], [VTc.580.N page][valtec-vtc580-page], [SMB-62xx passport][stout-smb62] |
| `manifold-cap` | 40 | Valtec VTr.590.N.0005 | [VTr passport][valtec-vtr] |
| `air-vent` | 10 | Valtec VT.502.NH.04 (max. working) | [VT.502.NH passport][valtec-vt502] |
| `plug-1-2` | 16 | Stout SFT-0025-000012 | [SFT plug ½″ page][stout-plug-12], [SFT passport][stout-sft] |
| `plug-1-4` | 16 | Stout SFT-0025-000014 | [SFT plug ¼″ page][stout-plug-14], [SFT passport][stout-sft] |
| `motorized-valve` | 40 | Gidrolock 11011021; Neptun Bugatti Pro 12В ½″ | [ULTIMATE BUGATTI page][gidrolock-bugatti] |
| `nipple` (fitting) | 16 | Stout SFT-0004-001212 | [SFT passport][stout-sft] |
| `union` | 10 | Stout SFT-0041-000012 | [SFT passport][stout-sft] |
| `extension` | 16 | Stout SFT-0001-001250 | [SFT passport][stout-sft] |
| `adapter-3-4m-1-2f` | 16 | Stout SFT-0029-003412 | [SFT passport][stout-sft] |
| `bushing-1-2m-1-4f` | 16 | Stout SFT-0029-001214 | [SFT passport][stout-sft] |
| `elbow-3-4` | 16 | Stout SFT-0011-000034 | [SFT passport][stout-sft] |
| `adapter-3-4f-1-2m`, `adapter-3-4f-1-2f`, `nut-connector` | 10 | *Derived, no product:* the lowest rating among all thread-to-thread fittings' products, Stout SFT-0041-000012 | [SFT passport][stout-sft] |
| `ppr-20-male`, `-female` | 20 | The pipe's rating, `ppr-20` | [ADR 0014](0014-plumbing-reference-data.md), pipes table |
| `mp-16-male`, `-female` | 10 | The pipe's rating, `mp-16` | [ADR 0014](0014-plumbing-reference-data.md), pipes table |
| `pex-16-male`, `-female` | 16 | The pipe's rating, `pex-16` | [ADR 0014](0014-plumbing-reference-data.md), pipes table |
| `ppr-20` (pipe) | 20 | Valtec VTp.700.FB20 (PN 20) | [ADR 0014](0014-plumbing-reference-data.md), pipes table |
| `mp-16` (pipe) | 10 | Valtec V1620 (maximum working pressure) | [ADR 0014](0014-plumbing-reference-data.md), pipes table |
| `pex-16` (pipe) | 16 | Valtec VA1622.3.C (PN 16) | [ADR 0014](0014-plumbing-reference-data.md), pipes table |

### Fittings

`adapter-3-4f-1-2f` (¾″ F × ½″ F) is a fitting the first plan did not have. It
is needed because the ½″ male air vent must reach the manifold's ¾″ male free
end (see Part forms); no product was researched for it in F04, so its rating
is the derived one in the table. Sealings carry no rating; the pipes' sizes and
ratings are ADR 0014's.

### Loss coefficients

`loss` is ζ for water passing through the part from `in` (a tee and a
manifold section: along their run). Every ζ refers to the mean velocity in a
15 mm bore (DN15), so the simulation uses one area for all parts. A maker's
Kv (m³/h, the flow at 1 bar drop) converts as ζ = 2·10⁵·(3600·A)²/(ρ·Kv²)
= 0.0016·d⁴/Kv² with d in mm, which for d = 15 is **ζ = 81/Kv²**. A ζ for
a larger bore D is scaled to 15 mm by (15/D)⁴. Valtec's table of averaged
coefficients ([technical catalogue 2024][valtec-techcat], appendix 1, p. 758)
gives ζ by DN; the DN is taken as the bore. A value marked *typical handbook
value, not re-read* is a general handbook figure that was not checked against
a source in F04.

| Part | ζ | Source and working |
|---|---|---|
| `ball-valve`, `ball-valve-union` | 0.30 | Valtec STANDART passport, table 3 row 15.1: Kv ½″ = 16.5 → 81/16.5² = 0.30 |
| `check-valve` | 4.0 | Caleffi brochure 01005: Kv DN15 (304740) = 4.50 → 81/4.5² = 4.0 (Valtec's VT.161 passport gives only a curve) |
| `y-strainer` | 8.2 | Valtec VT.190-192 passport: Kv ½″ (clean mesh) = 3.15 → 81/3.15² = 8.2 |
| `meter` | 9.0 | Valtec VLF passport, table 2 row 8: 0.25 bar at 1.5 m³/h, 1.0 bar at 3.0 m³/h → Kv = 3.0 → 81/9 = 9.0 |
| `meter-spacer` | 0.20 | *Typical handbook value, not re-read*: a straight 110 mm tube, ζ = f·L/D = 0.027·110/15 = 0.20, with f for a ½″ steel pipe in full turbulence |
| `reducer` | 45 | *Approximation: the droop at nominal flow used as the open loss, likely high.* No maker publishes a Kvs: Valtec VT.089, Caleffi 5334 and Stout SVS-10xx give only how far the outlet falls below its setting while regulating. Valtec VT.089 passport: nominal flow 1.4 m³/h at 1.1 bar below the setting → Kv = 1.4/√1.1 = 1.33 → 81·1.1/1.4² = 45. Caleffi 01024 (5334 ½″): 0.8 bar below the setting at 1.26 m³/h → 41, also a droop |
| `tee` | 0.50 | Valtec technical catalogue 2024, appendix 1: "Тройник на проход", DN15 = 0.5 |
| `manifold-2`, `-3`, `-4` | 0.16 | Run, `in` to `out`: the same table, "Тройник на проход" = 0.5 at DN20, the section counted as one tee run → 0.5·(15/20)⁴ = 0.16. Outlet with its ball valve open, `in` to an outlet: see below |
| `motorized-valve` | 0.30 | Neither maker publishes a Kv; a full-bore ball valve turned by a drive, so the ball valve's value (assumption) |
| gauges, `arrestor`, `manifold-cap`, `air-vent`, plugs, `leak-controller`, `floor-sensor` | 0 | No water passes through |

A manifold outlet with its ball valve open: Valtec's VTc.580 passport
(technical data, row 8) gives one Kv, 2.7 m³/h, without naming the path. It
can only be the outlet's: a ¾″ run (ζ 0.5 at DN20) has Kv =
√(0.0016·20⁴/0.5) = 23. So the outlet's ζ is 81/2.7² = 11. Stout's SMB-62xx
passport gives "Пропускная способность отводов, Kvs" = 1.151 m³/h, so
81/1.151² = 61: the two makers differ fivefold. The catalog has one `loss`
per part, the run's. The outlet's ζ is recorded here for the simulation
(F08), which decides how to carry it and which maker's value to use.

The reducer's ζ stands for its loss when it is fully open, which no maker
publishes; the droop figure above is the nearest published value and is
likely higher. How it holds its setting is the simulation's (F08).

### Thread ends shown, not written

Most products state each end's thread kind in words. For these the gender
comes from the maker's drawing, photo or mating kit, or from one statement
for both ends (R8):

- Valtec VT.TM50.D.02 and VT.TM50.DC.02 gauges: the passport photo shows a
  male stem, and Valtec's kit VT.GP.31 pairs the gauge with a ½″ × ¼″
  bushing whose ¼″ thread is female.
- Valtec VTp.789.110.04 meter spacer: the passport photo shows a male thread
  on both ends.
- Valtec VT.CAR19.I.04001 arrestor: the passport's dimension drawing shows a
  male nipple.
- Neptun Bugatti Pro 12В ½″: the passport's figure 1 draws a female thread on
  both sides.
- Gidrolock 11011021 and Giacomini R60Y003: one statement of the thread
  kind ("Диаметр внутренней резьбы крана, дюйм: 1/2"; "G 1/2"F") covers
  both ends of a two-port valve of one size.
- Stout SFT-0029-003412 and SFT-0029-001214: which size is female comes from
  the columns of the SFT passport's table (G internal, G1 external); the
  pages say only "внутренняя/наружная".

### Products and gaps

`products.json` holds 98 verified products of 11 brands in 54 series, after
F19 ([ADR 0038](0038-catalog-extension.md)): Valtec 42, Stout 29, Giacomini 5,
Gidrolock 5, Unipak 4, Caleffi 3, Neptun 3, Itap 2, Loctite 2, Аквасторож 2,
Tangit 1.
The `flax-paste` item's Unipak products are flax alone (Unigarn) or paste
alone (Multipak), so F06 and F16 must pair them.
Items with no verifiable product:

- `gauge-16`: Valtec makes scales 0-4, 0-6 and 0-10 only; Stout's SIM-1010
  gauges do not state the thread gender; Wika, Росма, Watts and Henco could
  not be verified (gender not stated or site unreachable).
- `adapter-3-4f-1-2m`: Valtec's ¾″ × ½″ adapters always have the larger
  thread male; Stout's "ВН 3/4X1/2" does not say which size is female.
- `adapter-3-4f-1-2f`: not researched in F04.
- `nut-connector`: Valtec VTr.611.N.0004 matches the form but states no
  rating.
- `gasket`: none of Unipak, Tangit or Loctite makes one.

The tutorial unit (ADR 0014's list) against Valtec: Valtec has a product for
the ball valve, Y-strainer, meter, check valve, reducer, 0-10 gauge, tee,
arrestor, ¾″ elbow, 3-outlet manifold section and manifold cap. It has none
for the motorized valve (Neptun, Gidrolock), the nut connector, flax with
paste (Unipak) or the gasket; the nut connector and the gasket have no
product of any brand. So F04 does not reach the design's aim that at least
one brand covers the whole unit. Even in the design's narrower sense (line
parts, fittings and pipes; leak protection and sealing from their own
brands), Valtec lacks the nut connector: its only match, VTr.611.N.0004,
states no rating. No researched brand makes a gasket.

Brands without a product for an item, and why:

- **Premium picks not in the data**: Resideo D04FM, Caleffi 5330 and Itap
  Europa (the three reasons are on the Resideo, Caleffi and Itap lines
  below); Caleffi 525 is a product.
- **Tim**: no maker site, only marketplaces.
- **Bugatti**: the maker's site was unreachable; nothing verified.
- **Far**: its check valve, ball valves and reducer do not match the forms
  (3036C is F/F, 3047 has a built-in check, 2835 is M/F with its own gauge).
- **Resideo**: D04FM-1/2A's own data sheet was unavailable and its page does
  not settle the ends; VB550Y0015 states neither ends nor pressure.
- **Itap**: Europa 100 check valve (1000012) never states its ends; the 143
  Europress reducer does not state its gauge port's gender; no union valve or
  arrestor.
- **Caleffi**: 5330 does not state a gauge port (5334 is used instead); no
  plain or union ball valve (BALLSTOP has a built-in check).
- **Giacomini**: no union ball valve or arrestor; R60Y033 left out (page and
  data sheet disagree on the code).
- **Аквасторож**: no motorized valve (it sells only an electric drive for
  other makers' valves); its controller and sensor are model-only products
  because the site gives no article.
- **Gidrolock**: its other ½″ valves lack a verified article or ends.
- **Valtec**: no `gauge-16`, no `manifold-4` (no 4-outlet VTc.580 article),
  no ¾″ female air vent, no ¾″ F × ½″ M adapter;
  the union VTr.341.N (rating table unreadable), the arrestor VT.198.N.04
  (rating only from a photo) and the plain PP-R pipe VTp.700.0020.20 (not
  ADR 0014's wall) left out.
- **Stout**: no meter, spacer, arrestor, PP-R system, ¾″ female cap or air
  vent, or nut connector; SFT-0008-003412 left out (which end is female is
  not stated); its pipes could not be verified.

[valtec-standart]: https://valtec.ru/document/technical/VT.STANDART_PN40-0424.pdf
[caleffi-304740]: https://www.caleffi.com/international/en-int/catalogue/check-valve-non-controllable-female-connections-304740
[valtec-vt192]: https://valtec.ru/document/technical/VT.190-191-192-0825.pdf
[valtec-vlf]: https://valtec.ru/document/technical/VLF-0824.pdf
[valtec-vtp789]: https://valtec.ru/document/technical/VTp.789-1224.pdf
[valtec-vt089]: https://valtec.ru/document/technical/VT.089-0926.pdf
[valtec-car19]: https://valtec.ru/document/technical/VT.CAR19-0523.pdf
[stout-tee]: https://www.stout.ru/catalog/rezbovye-fitingi/rezbovye-fitingi-latunnye-bez-pokrytiya/stout-troynik-vv-12/
[stout-sft]: https://www.stout.ru/upload/iblock/3c5/57115p7np2f8gkp4k2ec2d9yr7ygb0v4/%D0%A4%D0%B8%D1%82%D0%B8%D0%BD%D0%B3%D0%B8%20%D0%BB%D0%B0%D1%82%D1%83%D0%BD%D0%BD%D1%8B%D0%B5%20%D1%80%D0%B5%D0%B7%D1%8C%D0%B1%D0%BE%D0%B2%D1%8B%D0%B5%20%D1%82%D0%B8%D0%BF%20SF%D0%A2%20%D0%A2%D0%B5%D1%85%20%D0%BF%D0%B0%D1%81%D0%BF%D0%BE%D1%80%D1%82%2013.02.2025.pdf
[valtec-vtc580]: https://valtec.ru/document/technical/VTc.580.pdf
[valtec-vtc580-page]: https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_otsekayushimi_kranami_vtc580n.html
[stout-smb62]: https://stout.ru/upload/iblock/013/246j390ngefgg4jg3ylv4z69ipkhlpxt/kollektory_tip_smb_62hh_teh_pasport_17_05_2021.pdf
[valtec-techcat]: https://valtec.ru/document/TechCat_2024_compressed.pdf
[valtec-vtr]: https://valtec.ru/document/technical/VTr-1025.pdf
[valtec-vt502]: https://valtec.ru/document/technical/VT.502.NH-NV-NA-0626.pdf
[stout-plug-12]: https://www.stout.ru/catalog/rezbovye-fitingi/rezbovye-fitingi-latunnye-nikelirovannye/stout-zaglushka-nr-nikelirovannaya-12/
[stout-plug-14]: https://www.stout.ru/catalog/rezbovye-fitingi/rezbovye-fitingi-latunnye-nikelirovannye/stout-zaglushka-nr-nikelirovannaya-14/
[gidrolock-bugatti]: https://gidrolock.ru/catalog/sharovye_krany_s_elektroprivodom/shep-ultimate-12v-bugatti-/

## Rejected alternatives

- **Catalog in code** - data edits would need a rebuild and review of C++;
  JSON is checked by one loader and tests.
- **Files next to the executable** - breaks the single-executable goal and
  lets a broken catalog reach users.
- **One picture per product** - brands and models are text; one generic
  picture per type keeps the art original and the count small.

## Consequences

- Adding an item is a JSON entry, a picture and translations.
- The loader validates structure only; physical sense of the values is
  covered by tests and ADR 0014.
