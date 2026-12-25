# 0038. Catalog extension

- **Status:** Accepted
- **Date:** 2026-12-24

## Context

F19 ([design](../superpowers/specs/2026-12-24-f19-catalog-extension-design.md),
[plan](../superpowers/plans/2026-12-24-f19-catalog-extension.md)) adds what a
person meets in a plumbing shop in Kazakhstan beside the items the catalog
already has:
- a cheap piston reducer beside the diaphragm one;
- a self-cleaning strainer with a gauge beside the plain Y-strainer;
- a meter with a pulse output;
- 20 mm pipe beside 16 mm;
- a bidet and a shower cabin.

A choice that differs in use must show the difference in the simulation, or it
is only a name in the parts list. The beginner's palette and the tutorial must
not change. The owner chose way B for the strainer (flushed with the water on,
while the Y-strainer's Clean needs the water off) and left the rest to the
builder ("Just start, I rely on your judgment", 2026-12-24).

The research (2026-12-24, makers' sites and SP 30.13330.2020 only) is kept in
[docs/research/f19/](../research/f19/) with every quote and URL. Three of its
findings shaped the decisions below:
- no maker describes a piston that "sticks";
- the only strainer with a gauge from the catalog's brands is the
  self-cleaning one;
- the catalog already has every manifold size sold in its form.

## Decision

### The More group

`palette.json` gains a group "More" flagged `"engineering": true`. It sits after
Leak protection and before Fixtures, and holds the piston reducer, the
self-cleaning strainer and the pulse meter. `PaletteWidget` builds a flagged
group only while Settings → Show engineering details is checked. It inserts the
group at its catalog position when the details go on and removes it when they go
off: the group is not created and hidden. So with details off the palette is
exactly the earlier one plus the two fixtures (ruling R2). A More part already
placed stays and works when the details go off. The palette wraps its rows,
because the Russian pulse meter's name is wider than a row. This is
Electricity's More group, ported without its comb busbar or presets
([ADR 0007](0007-porting-from-electricity.md)).

The two fixtures go in the basic Fixtures group, after the dishwasher: a shower
cabin or a hygienic shower is in most flats, not an engineering choice. Both new
pipes are always in the toolbar's and the properties panel's pipe lists.

### A piston reducer that dirt reaches fouls

**The rule.**
- **Dirt reaches a line part** when no part above it on its line has a mesh
  (`Simulation::dirtReaches`): the line's catcher
  ([ADR 0027](0027-riser-events-water-hammer-and-clogging.md)) is below it, or
  there is none.
- **Litres.** A type whose new catalog key **`fouls`** is true takes in the
  litres of its flow *down* the line while dirt reaches it. Only the piston
  reducer has the key. Water running back toward the riser brings no dirt, and
  a reversed reducer (no water down through it) never fouls.
- **Fouled.** At **`FoulLitres`** litres it is fouled, and the step's moment is
  cut there, as a mesh step is. The litres stay with it if a strainer is later
  put above it.
- **Fouled follows the value**, as clogging follows `ClogLitres`: a part is
  fouled while its litres are at least the current `FoulLitres`.
- **Live state.** The litres are live state by part id
  ([ADR 0024](0024-live-state-beside-the-design.md)): kept after the part is
  removed, so Undo brings the fouled reducer back. They are not saved and not
  undoable. New and Open forget them, and Replace
  ([ADR 0032](0032-pipes-and-fittings-break-and-replacing.md)) makes the
  reducer clean.

**The fault.** A fouled reducer *no longer holds its setting*: it is a plain
loss both ways with its own ζ, the reducer's open state of
[ADR 0023](0023-hydraulic-simulation-engine.md). It neither holds nor shuts, so
at rest the pressure after it is the riser's, and at night 7.5 bar reaches the
fixtures. Its gauge port still reads after it. This is the makers' own fault:
- Caleffi, "Pressure reducing valves for domestic water systems", p.35: "This
  condition results in the downstream pressure being equal to the upstream
  pressure since the two zones are connected via the imperfect seal";
- Valtec, article by В.И. Поляков: «Редуктор, тем самым превращается в обычный
  дроссель».

The knock's reach doesn't change. A knock from below still ends at a reducer,
fouled or not, by ADR 0027's rule by type.

**`FoulLitres`** is a new engineering value
([ADR 0033](0033-engineering-values.md)), key `foulLitres`, right after
`ClogLitres` (ruling R11). Its default is **600 L**, 10 to 100,000 in steps of
10, and the piston reducer's properties show it as "Fouls after". 600 L is a
practice value, sped up as the mesh's 300 L step is. It fouls before the
strainer below it clogs (1,500 L), so the cause shows first.

**Only the piston reducer fouls.** The diaphragm reducer has no `fouls`: dirt
passes it with no effect. The makers disagree on which type minds dirt more:
- Valtec's VT.085 page: «мембранные редукторы менее зависят от загрязненности
  воды, чем поршневые», taken here as "not";
- Caleffi's guide, p.7, says the diaphragm type is "More susceptible to dirt",
  and the piston type is "Robust against stresses".

Valtec, the market's main brand here, is followed. Every maker tells the
installer to fit a strainer before the reducer, for either type.

**Condition, log and results.**
- **Condition `Fouled`** (the part's id) comes after `Clogged`: "PRV1 no longer
  holds its setting: dirt from the riser got into it".
- **Log.** `SimulationEvent::Fouled` and `Unfouled` come after `Unclogged`. The
  fouling is logged once. Raising the value ends it ("PRV1 holds its setting
  again"), and Replace ends it with its `Replaced` line.
- **Results.** `ResultState::Fouled` comes before `Clogged` and is a warning
  mark: "no longer holds its setting" in the reducer's row.

**ζ 30 for the piston reducer** is maker data, derived. Valtec's piston reducer
VT.083 gives «Пропускная способность при падении давления от настроечного
1,2 бара — 1,8» m³/h, so ζ = 81 · 1.2 / 1.8² ≈ 30. The products of this form
publish curves only, and VT.083's figure is the same droop measure that the
diaphragm reducer's 45 comes from (VT.089), so the two compare like for like.

### Clean needs the water off; Flush works at any time

A mesh is `cleanable` (the Y-strainer, taken apart), **`flushable`** (the
self-cleaning strainer, flushed through its drain tap; a new value of the
catalog's `mesh` key) or `sealed` (the meters). Each catches dirt as ADR 0027
says.

**Clean strainer** cleans a cleanable mesh only with the **water off**
(`Simulation::isWaterOff`): both its ports below `WaterOffPressure` = 0.05 bar,
what a gauge shows as 0.0. Both makers' passports say to shut the inlet valve
and drain the section before the cap comes off:
- Valtec VT.190–192, §8.2: «Для прочистки фильтра необходимо перекрыть входное
  запорное устройство системы, слить жидкость из участка трубопровода с
  фильтром, после чего отвернуть пробку фильтра»;
- Stout SFW-0011, §5: «Для прочистки фильтра необходимо перекрыть входной
  запорный кран системы, опорожнить участок трубопровода с фильтром».

A section cut off by a shut valve reads 0 bar, so shutting the ball valve above
is enough, unless water reaches the strainer from below: through a running mixer
from the other line, or from the pressure test's pump. With water on:
- the click is refused after the gate (it is asked once, with `CleanStrainer`);
- nothing changes;
- the status bar says "Shut the water above F1 first".

The menu item stays enabled once the strainer has caught something, so the
refusal explains itself ([ADR 0019](0019-palette-drag-and-drop.md)).

**Flush strainer** (`flushStrainerAction`, where the Y-strainer has Clean)
cleans a flushable mesh at any time, under pressure too. The makers flush with
the water on:
- Valtec VT.389/390, §7.3: «Перекрыть выходной кран. Открыть сливной кран и
  слить осадок в канализацию вместе с каким-то количеством сетевой воды», with
  the inlet left open;
- Resideo F76S: "Filtered water supplied even during reverse rinsing".

Where the flushing water goes isn't modelled. Flush asks the gate with
`CleanStrainer` too. Both log `StrainerCleaned`, which now carries the part's
mesh, so the line still says "F1 cleaned" or "F1 flushed" after the part is
deleted (ruling R13). "%1 flushed" for a strainer is a translation entry of its
own, apart from the cistern's.

### A part's own gauge

The self-cleaning strainer's `scale` (10) is its own gauge's. Its needle and
reading show as a gauge's, from the pressure at its **`in`**, before the mesh.
That is Valtec's older VT.389 passport (ПС-46056,
VT.389-0916.pdf, 2016): «давление до фильтра в динамическом режиме».
`gaugeReading` already read `in` for any part with a scale.

It is not a gauge part. The pressure test's "gauges and arrestors off" check
(`TestChecks::fitted`) and the results table's "a gauge carries nothing" skip
now take a part with a `scale` *and* `Mount::Side`, so they mean side-mounted
gauges only. The strainer stays in the test and keeps its results row. Its
gauge reads to 10 bar and the test pressure is 9.

### The new items

| Id | Data | Picture |
|---|---|---|
| `piston-reducer` | as `reducer`: line, `PRV`, ½″ F `in` and `out`, ¼″ F `side`; set point 3; rated 16, the lowest of its products; ζ 30; `fouls`; symbol `piston-reducer` | 84 × 49 mm, from Stout's SVS-10xx dimension table; the makers' gauge socket is in the bottom of the body, drawn on the right edge where the catalog's side ports are (ADR 0013) |
| `self-cleaning-strainer` | line, `F`, ½″ F `in` and `out`, directional; mesh `flushable`; scale 10; rated 10; ζ 81 / 3.0² = 9.0; symbol `strainer` | 198 × 54 mm, see below |
| `pulse-meter` | as `meter`: line, `WM`, ¾″ M both ends, `counts`, mesh `sealed`, rated 16, ζ 9.0; symbol `meter` | 72 × 110 mm, the meter's with a cable |
| `bidet`, `shower` | fixtures, hot and cold, fast closing; ADR 0014's rows | under the board |
| `ppr-25`, `mp-20` and their ½″ `-male`, `-female` fittings | ADR 0014's rows; a fitting takes its pipe's rating; each after the catalog's last pipe or fitting, so `ppr-20` stays the default | |

- **The self-cleaning strainer's picture** is to scale from the Valtec VT.389
  passport, VT.389-390-1225.pdf p.4: C 54 mm along the pipe, A 90, B 198. It is
  drawn upright, 198 × 54, with the pipe running down at 121 mm from the left
  (ruling R7; the plan had misread the letters as 198 × 90). The axis's place is
  the implementer's own measurement of the drawing: 77 mm from the gauge's top
  and 121 mm from the drain's hose barb. The dial sits 50 mm from the axis
  instead of the measured 52, so that it fits the 198 mm width.
- **Rated 10 bar, not 16:** VT.389/390's table says PN 1.6 MPa, but its §1.1
  limits use to «давлении до 1,0 МПа». The lower is taken, as ADR 0013 takes
  the lowest rating.
- **The pulse meter** is Valtec's VLF-15U-IL.110: the catalog meter's body and
  passport (VLF-0824) with a reed switch, one pulse per 10 L. Nothing in the
  app reads the pulses; Gidrolock's and Neptun's Smart controllers can, but no
  controller here reads a meter.

### Products

New products, all accessed 2026-12-24 on the makers' own sites:
- Stout SVS-1008-000015, piston, 25. Its model, «Редуктор давления поршневого
  типа STOUT 1/2” вн/вн под манометр», joins two fragments of its passport
  («поршневого типа» and «1/2” вн/вн под манометр»). There is no product page.
- Giacomini R153CX003, piston, 16.
- Valtec VT.389.N.04 and VT.390.N.04, 10.
- Valtec VLF-15U-IL.110, 16.
- Valtec VTp.700.FB20.25, VTp.701.0.02504 and VTp.702.0.02504.
- Valtec V2020.100, VTm.301.N.002004 and VTm.302.N.002004.
- Stout SPM-0001-102020, SFS-0001-001220 and SFS-0002-001220.

**Moved:** two of the `reducer` products are piston types by their makers'
words, and move to `piston-reducer`:
- Stout SVS-1010-000015: «Редуктор давления поршневого типа STOUT»;
- Giacomini R153PX003: "R153P Piston pressure reducer".

The Giacomini series is split by model (ruling R8):
- "R153M diaphragm pressure reducer" keeps R153MY003 and its own source;
- a piston series "R153P and R153C piston pressure reducers" holds R153PX003
  and R153CX003, with the R153P and R153C pages and the R153C data sheet.

Stout then has no diaphragm reducer (its site sells only piston ones), so the
parts list's diaphragm row has no Stout article. Valtec VT.089 and Caleffi 5334
are diaphragm types and stay. Itap's piston reducers are left out: the maker
doesn't state its gauge port's gender. The parts list needs nothing new: it
picks products by exact item ([ADR 0035](0035-parts-list.md)).

### No new manifold sizes

The catalog's form is a ¾″ body with ½″ male outlets, each with a ball valve.
Makers sell it with 2, 3 and 4 outlets (Valtec VTc.580.N with 2 or 3, Stout SMB
62xx with 2, 3 or 4), and all three are in the catalog. No 5- or 6-outlet
section was found. 1″ bodies, sections without valves and eurocone outlets are
other forms, and 1″ would bring a new thread size into every joint. F19 adds
none.

### The schematic

[ADR 0037](0037-unit-schematic.md)'s warnings gain an **eighth**,
`DirtReachesReducer`: "PRV1: dirt reaches the piston reducer, no strainer before
it". It applies to a part that `fouls` with no mesh above it on its line, the
rule the simulation fouls it by. NoStrainer now also accepts a flushable mesh,
so the self-cleaning strainer counts before a meter. The pulse meter is checked
as a meter is.

`piston-reducer` gets its own symbol, a new `Symbol::PistonReducer`. It is the
reducer's triangle with a **fallback piston drive**: a small cylinder on the
stem with the piston across it, under the real-shape footnote of 3.8. Neither
standard figure could be used:
- ГОСТ 2.785-70 was read: its item 7 is a different reducing valve (a triangle
  in a rectangle), it has no piston drive, and hydraulic and pneumatic drives
  are out of its scope;
- ГОСТ 21.205-2016 table 5 was not found.

### Existing tests

**Changed with the owner's approval** (2026-12-24, the design's list):
- `tst_catalog`: `partsMatchSpec`, `symbolDataMatchesSpec`, `fixturesMatchSpec`,
  `connectionsMatchSpec`, `simulationDataMatchesSpec` and
  `knockAndMeshDataMatchesSpec` gain the new items. Nothing about an existing
  item changes.
- `tst_engineeringvalues`: the new items' defaults are a new test with its own
  project (`newItemsHaveTheirDefaults`, ruling R5), and `FoulLitres`'s spec is a
  new `foulLitresAreChecked` (ruling R9). The existing data-row tests are
  unchanged.
- `tst_palette`: the Fixtures group gains `bidet` and `shower` at the end.
- Cleaning with the water on:
  - `tst_events::cleaningRestoresTheStrainer`;
  - `tst_eventlog`'s "strainer cleaned" row and `cleaningSaysItAll`;
  - `tst_waterevents::strainerMenuCleansIt` and
    `scenarioStrainerClogsAndIsCleaned`.

  Each shuts the ball valve above the strainer before Clean and opens it again
  before it checks a flow. No assertion changes. The "strainer cleaned" row's
  prepare also runs the line for 5 s before it shuts BV1 (ruling R12).

**Changed because the build needs it, with no assertion changed:**
- `tst_protection`'s `named()` helper gains the `Fouled` case (ruling R10), for
  `-Wswitch`;
- `tst_schematic`'s `describe()` helper gains the new warning's name;
- `tst_schematicdrawing`'s `showImage` is split, so the new test can save under
  `f19`.

**Other edits to existing test files, with no assertion changed:**
- `tst_palette` gains a `cleanup()` slot that resets the engineering details and
  the language; it runs after every existing `tst_palette` test too;
- `tst_palette`'s CMake target gains the source `editorhelpers.cpp`;
- `tst_engineering::everyValueHasItsTexts` gains a line for `FoulLitres`.

**Still waiting for the owner's decision.** These six existing guard tests fail
because of F19's additions, and they are left untouched:
1. `tst_catalogart::everyPictureFollowsArtRules`: its picture counts, 20 and 6,
   are now 23 and 8.
2. `tst_piping::theToolbarHasThePipeTool`: the toolbar lists five pipes.
3. `tst_engineeringvalues::extremeValuesStillSettle(alternating)`: `FoulLitres`
   shifts the enum's parity.
4. `tst_projectfile::valuesRoundTrip`: its unit has no part that fouls.
5. `tst_engineering::detailsOffShowsNothingNew`: 15 value rows, not 14.
6. `tst_resultsgui::everyKindHasACase`: no log cases for `Fouled` and
   `Unfouled`.

So the suite is not green until the owner rules on them.

## Rejected alternatives

- **Extras in today's groups** (Pressure, Filter and meter) — every user would
  see three more rows, and the beginner's choice of reducer would get harder.
- **A separate catalog window** — a second place to look for parts; Electricity
  rejected it too.
- **The self-cleaning strainer as data only (A)** — the two strainers would
  differ only in name.
- **A drain tap that runs water (C)** — the most faithful, and the most
  simulation: a new outlet that pours without a puddle, and a mesh cleaned by
  litres.
- **A piston stuck where it was** — at rest a holding reducer is shut, so it
  would mostly stick shut, which no maker describes.
- **A piston with only a bigger droop** — data, not a fault; it would not show
  the roadmap's comparison.
- **A gauge port on the strainer for any gauge** — the parts list would add a
  gauge that the product already includes.
- **Letting a knock through a fouled reducer** — it would need its own reach
  rule for one rare case.

## Consequences

- A palette group can be made engineering-only by data; a later extra goes
  there without touching the beginner's palette or the tutorial.
- Any type can foul by data (`fouls`). Fouling a diaphragm reducer, scale, and
  fine particles getting through a strainer stay out.
- A Y-strainer with no valve above it can't be cleaned; the refusal is the same,
  and the lesson is the makers' (valves before and after a strainer).
- "Side gauge" now means a part with a scale *and* a side mount. A later part
  with a gauge of its own falls in place.
- The research found three doubtful values for existing items (design, "Found,
  not changed"). They are not F19's and wait for the owner:
  - Stout SFW-0011-000015's Kvs 3.80 (ζ 5.6) against the item's 8.2;
  - Stout's SFS fittings: 10 bar in the passport, 16 on the pages;
  - Valtec's VTm.300: PN 2.5 MPa, but a working pressure of 1.0 MPa.
- The six guard tests above need the owner's rulings before the suite is green.
