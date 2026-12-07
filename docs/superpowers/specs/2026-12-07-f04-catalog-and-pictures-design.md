# F04: catalog and pictures (design)

Date: 2026-12-07 · Approved by the owner on 2026-12-07 · Roadmap: [F04](../../roadmap.md#f04-catalog-and-pictures).
Product design: [HydroBench](2026-12-04-hydrobench-design.md).

## Intent

Everything the user builds from comes out of the catalog: the parts on the
cold and hot lines, the fittings and sealing at each joint, the pipes and the
fixtures. F04 turns that list into embedded data and puts the parts and
fixtures in the Components dock, grouped, translated and drawn, so that F05
has something to drag. Each part carries what the later features need to judge
a unit: its thread ends, its flow direction, its pressure rating and its loss.

Products tie real brands and models sold in Kazakhstan and the CIS to the part
types. F16 prints a parts list for one brand at a time, so at least one brand
must cover the whole unit. Every product has a verified source, because people
buy from the list.

A reference-data ADR checks the starting pressures, the fixture flows and the
pipe sizes against the norms, so the simulation's defaults have a source.

## Goals

### The catalog

Part types, each with fixed sizes as listed, and each a palette entry:

| Palette group | Entries |
|---|---|
| Valves | ball valve ½″; ball valve with union ½″; check valve ½″ |
| Filter and meter | Y-strainer ½″; meter DN15 110 mm (¾″ body with its nut connectors to ½″); spacer for the meter (DN15 110 mm, ¾″ male both ends) |
| Pressure | pressure reducer ½″ with a ¼″ gauge port; gauges 0–6, 0–10 and 0–16 bar (¼″); water-hammer arrestor ½″ |
| Tees and manifolds | tee ½″; manifold sections with 2, 3 and 4 outlets (¾″ through, ½″ outlets, a ball valve on each outlet), joined end to end; manifold cap ¾″; air vent ¾″; plug |
| Leak protection | motorized valve ½″; leak controller; floor sensor |
| Fixtures | kitchen mixer; washbasin mixer; bath/shower mixer; toilet cistern; washing machine; dishwasher |

Not in the palette, catalog data only (owner):

- **Fittings:** nipple, union, extension, ½″–¾″ adapters (both genders), the
  ½″ × ¼″ bushing that seats a gauge in a tee, the ¾″ elbow where a line turns
  into its manifold, the meter's nut connectors (¾″ nut × ½″ male tail, with a
  gasket), and the pipe-to-thread fittings for each pipe system (male and
  female ½″). F06 picks fittings by itself.
- **Sealing materials:** flax with paste, sealing thread, PTFE tape, anaerobic
  gel, gasket. F06 chooses them per seal.
- **Pipes:** PPR 20 (PN20, glass-fibre reinforced), metal-plastic 16 × 2.0,
  PEX-a 16 × 2.2. F07 draws them with a tool.

What each entry records:

- **Parts:** each end's thread size and kind (male, female, union nut, the
  meter's nut connector); a flow direction for the parts with an arrow
  (strainer, meter, check valve, reducer); side ports (the reducer's gauge port,
  the tee's branch, the manifold's outlets and free end); a default pressure
  rating; a default loss coefficient; the picture and the positions of its
  connection points.
- **Fixtures:** a cold inlet, and a hot one for the mixers; a design flow; a
  minimum pressure; the picture and its inlet positions.
- **Pipes:** system, outer diameter, wall thickness, how it joins (welded;
  compression or press; axial sleeve) and its pressure rating.
- **Fittings:** their ends. **Sealing materials:** a name and a description.
- Every shown text (names, palette purpose lines, descriptions, group names) is
  translated into Russian and Kazakh, with English as the source.

### Products (owner chose option A)

- **Valtec:** its full range for the unit: valves, strainer, meter (VLF-15U,
  110 mm), check valve, reducer, gauges, arrestor (VT.CAR19), tee, manifold
  sections, cap, air vent, plug, fittings and the three pipe systems where it
  makes them. Its yearly price list on valtec.ru gives article numbers for the
  whole range.
- **Stout:** every unit part it makes. A first search found manifolds with
  valves, reducers, fittings and PEX pipe, but no meter and no arrestor. Gaps
  are recorded in the ADR, never filled with guesses.
- **Leak protection:** Neptun, Gidrolock and Аквасторож supply the motorized
  valves, controllers and sensors. Neither Valtec nor Stout seems to make a
  motorized valve.
- **Tim and the premium brands** (Bugatti, Itap, Giacomini, Far, Caleffi,
  Resideo): ball valves, check valves, reducers and arrestors, where each makes
  them, including the reference PDF's own picks (Resideo D04FM, Caleffi 5330
  and 525, Itap Europa) where they match their entry.
- **Sealing:** Unipak (flax, paste), Tangit (Uni-Lock thread) and Loctite (55
  thread, 577 gel), the reference PDF's brands, because the parts list counts
  sealing packs (builder's call, owner did not object).
- **Gap fillers:** Watts, Wika, Росма and Henco only if a part would otherwise
  have no product at all.
- About 80–120 products in total.

**Exact match (owner):** a product belongs to a palette entry, fitting or pipe
only if its size and ends match exactly. Each entry takes the most common real
form, so most articles fit. An article that differs, such as a reducer with
built-in unions, is left out until an entry for it exists (F19 could add one).
Choosing a brand therefore never changes the joints on the board.

Each product records brand, series, model, article number, its part type and
size, and the pressure rating its source states. A source is a page or a
published price list or catalog on the maker's own website (any country's
domain), with the date it was checked. Shops and marketplaces never count. A
product that cannot be verified is left out. There are no prices.

### The palette

```
┌ Components ──────────────────────┐
│ Valves                           │
│  [pic] Ball valve                │
│        shuts off the line        │
│  [pic] Ball valve with union     │
│  [pic] Check valve               │
│ Filter and meter                 │
│  [pic] Y-strainer                │
│  [pic] Meter                     │
│  [pic] Spacer for the meter      │
│ Pressure …                       │
│ Tees and manifolds …             │
│ Leak protection …                │
│ Fixtures …                       │
└──────────────────────────────────┘
```

- Groups follow the line from top to bottom, so the palette reads in building
  order. Each row has its picture, its name, and a short purpose line under it.
- Hovering a row shows the name and the full description. No hydraulic numbers
  appear there.
- The motorized valve sits in Leak protection with the controller and the
  sensor, so a beginner sees the kit together, though the valve goes on the
  line (builder's call, owner did not object).
- Sizes are fixed per entry; there is no size picker.
- The texts follow a language switch at once, like the rest of the window.

### The pictures

- One original SVG per palette entry, about 25 in all. The three gauges share
  one picture, and the app draws the scale as text.
- They follow [ADR 0012](../../adr/0012-dark-theme-and-svg-art.md): generic
  devices, mid-to-light bodies with a dark outline, readable at 32 px on both
  themes, no text in the drawing, only what Qt Svg supports.
- **Geometry (builder's call, ADR 0012 left it to F04):** picture units are
  millimetres. Line parts are drawn roughly to scale and upright, inlet at the
  top and outlet at the bottom, because the lines run downwards. Fixtures are
  drawn at a size that reads next to the cabinet, not to scale.
- **The manifold lies across the bottom of its line** with its outlets
  pointing down, as the product design's cabinet sketch shows. A section is
  drawn horizontally with its inlet at one end; sections join end to end
  sideways, and F05 may mirror them for the second line. The line reaches the
  manifold's inlet through the ¾″ elbow.
- The palette shrinks wide pictures (the fixtures) to fit the row, as
  Electricity does for its appliances.

### The ADRs

- **Component catalog:** data files and their schema, palette entries as data,
  products and the source rule, picture geometry and element names, rendering
  with `QSvgRenderer`, and a broken embedded catalog stopping the app. It
  refines ADR 0012's open points.
- **Plumbing reference data:** the starting values, each with its source, and
  the tutorial unit:
  - risers at 4 bar by day and 7.5 bar at night;
  - reducer set point 3 bar, working pressure 6 bar, test pressure 9 bar held
    for 30 minutes;
  - gauge scales 0–6, 0–10 and 0–16 bar;
  - each fixture's design flow and minimum pressure;
  - the three pipes' sizes.

  These are checked by web search against СН РК 4.01-01-2011 with its СП РК
  and against СП 30.13330, plus the testing code those norms point to for the
  test pressure. Where the norms are silent (washing machine, dishwasher), the
  value comes from a maker's installation manual and is marked so. A text that
  can't be found is said so in the session report.

  **The norm wins (owner):** where a norm states a value for the same case,
  the default takes the norm's value. The roadmap's later numbers that depend
  on it (F08's gauge readings, F11's night pressure, F12's test pressure and
  hold time) are updated in the same session and listed in the report. Where
  the norms are silent, as for night pressure and the reducer setting, the
  value stays as common practice and the ADR says where it comes from.

  **The tutorial unit:** both lines follow the product design's chain (ball
  valve, motorized valve, strainer, meter, check valve, reducer with a gauge, a
  tee with the arrestor, manifold). The cold line ends in two 3-outlet sections
  for the six fixtures; the hot line in one 3-outlet section for the three
  mixers. Each manifold's free end gets a cap or an air vent. Every joint has a
  correct fitting and sealing. F13 may refine it.

## Non-goals

- Dragging from the palette and placing parts (F05).
- Choosing a product for a placed part, and the properties panel (F05).
- Fitting pictures (F06, where joints first appear) and which sealing suits
  which joint (F06).
- Pipe default lengths, which F07 sets per fixture, and the pipe tool.
- Behaviour data that later features bring with them: the motorized valve's
  drive time (F09), clogging, the arrestor's capacity and fast-closing valves
  (F11), and editing any value (F14).
- The More group and its extra parts (F19).
- Products for fixtures. The parts list counts their hookups, not the mixers.
- Prices.

## Anti-goals

- A product without a verified source on the maker's own site, or one whose
  rating was guessed.
- A norm value presented as sourced when it wasn't found.
- A logo, a brand mark or a copied catalog image in any picture.
- A palette text that reaches users untranslated.
- A beginner facing loss coefficients or other hydraulic numbers in the
  palette.

## Constraints

- The catalog loader lives in `hydrocore` (Qt Core only) with its JSON
  embedded there. Pictures and the palette live in `hydrobench_lib`
  ([ADR 0006](../../adr/0006-core-and-app-layering.md)).
- Qt Svg joins with this feature ([ADR 0004](../../adr/0004-dependencies.md)).
  Pictures are drawn with `QSvgRenderer`, so the image-format and icon-engine
  plugins stay excluded, as F01 left them.
- Porting rules as in [ADR 0007](../../adr/0007-porting-from-electricity.md):
  `catalog.*`, `catalogstrings.*`, `svgpixmap.*`, `palettewidget.*`,
  `tst_catalog`, `tst_catalogart` and `tst_palette`, ported test first. The
  electrical half stays behind: poles, trip curves, voltage relays, enclosures,
  bars, busbars, three-phase, wire ratings and the engineering group.
- The translation check from F03 must stay green, so every new catalog text is
  registered for extraction and translated.

## Approaches

- ***Port Electricity's catalog, test first, reshaped for plumbing:***
  **chosen** (one sensible way; owner did not object). Its loader, validation,
  translation registration, renderer and palette already work on the same Qt,
  and F05's drag and drop is ported against that palette.
- *The catalog written into the C++ code.* Rejected: every product would be a
  code change, products are market data that must be easy to extend, and the
  roadmap asks for embedded data.
- *Writing it from scratch.* Rejected: it throws away a working, tested
  pattern.
- *Catalog files next to the executable.* Rejected: it breaks the single-file
  app.

**Products** (the owner chose A):

- ***A. Full ranges from Valtec and Stout, key items from the rest:***
  **chosen.** F16 can print a complete list for Valtec and a nearly complete
  one for Stout, at about 80–120 products.
- *B. Every brand, everything it makes.* Rejected: several hundred products,
  and the research would crowd out the palette and the pictures.
- *C. Only the models the reference PDF names.* Rejected: most single-brand
  lists would fall back to generic names until F19.

## Decided by the owner

- Products as option A.
- A product must match its entry's size and ends exactly.
- Where a norm states a different value, the norm wins, and the roadmap's
  dependent numbers follow.

## Proposed by the builder, accepted by the owner

- The brands and their roles in option A, including the sealing brands and the
  gap-filler rule.
- Fittings, sealing and pipes are catalog data without palette entries, and the
  fittings get their pictures in F06.
- The source rule: the maker's own site, any regional domain, with a date;
  never a shop; unverifiable products left out; a product's rating from its
  source; no prices; no products for fixtures.
- The palette groups and rows as sketched, the motorized valve in Leak
  protection, fixed sizes per entry.
- The picture rules and the shared gauge picture.
- What each part, fixture and pipe records.
- The reference-data scope and the tutorial unit as above.

## Builder's calls

- The approach: port Electricity's catalog.
- Products and norms are researched in the background while the code and the
  pictures are written.
- Loss coefficients are typical published values, recorded in the catalog ADR
  with where they came from.
- Picture units are millimetres, line parts upright with the inlet at the top.
- Pipe default lengths move to F07, which sets them per fixture as its roadmap
  entry says (the playback had put them on the pipes).
- **The meter's nut connectors belong to the line, not to the meter.** The
  meter and the spacer both have ¾″ male ends that take them, so when F12
  swaps the meter for the spacer the gasket joints stay, as in a real flat.
  The meter's products still name the kit when the source sells them together.
- **The ¾″ elbow** joins the fittings, because a horizontal manifold fed from
  a vertical line needs one and the parts list should count it.
- **"Valtec covers the whole unit"** means the line parts, fittings and pipes.
  Leak protection and sealing come from their own brands.
- **Ratings:** products of parts that hold pressure carry a rating. Sealing
  materials, controllers and sensors don't.
- **Sources:** a series may cite more than one page on the maker's site, for
  example the price list for the article numbers and the data sheet for the
  rating. Each brand lists its own domains, and a test checks every source
  against them.

## Done when

- **Scenario test** (`tst_palette`): the palette shows the six groups in order,
  each with its expected entries, and hovering an entry shows its description.
  The texts change when the language changes. Screenshots of the palette in
  Russian, Kazakh and English, dark and light.
- **Pictures** (`tst_catalogart`): every picture renders at 32 px on both
  themes, with a screenshot of each, inspected by eye.
- **Catalog** (`tst_catalog`): the embedded catalog loads with no errors; the
  loader rejects broken data (unknown types, duplicate ids, missing fields);
  every palette entry, product, fitting and pipe refers to something that
  exists; every product has a source on its brand's own domain, and every
  product of a part that holds pressure has a rating.
- The full suite, both translation checks and the quality gates are green, and
  the Xvfb smoke screenshot of the real binary shows the filled palette.
- Both ADRs are written and indexed, and the roadmap marks F04 done. Any
  roadmap number a norm changed is updated and listed in the report.

## Left to the builder

- The JSON file split and field names, and how variants (manifold outlets,
  gauge scales) are expressed.
- The drawings themselves, and the names of elements later features move (for
  example a valve's `handle` and a gauge's `needle`).
- Plug sizes for the side ports.
- The wording of every text and of both ADRs. Kazakh is to be reviewed by a
  native speaker when possible.
- Default ratings and loss coefficients per part type.
- The order of the work.
