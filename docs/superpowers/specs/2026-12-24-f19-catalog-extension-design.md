# F19: catalog extension (design)

Date: 2026-12-24 · Roadmap: [F19](../../roadmap.md#f19-catalog-extension).
Product design: [HydroBench](2026-12-04-hydrobench-design.md), "Components
mirror what is sold on the local market".
Builds on:
- [ADR 0013](../../adr/0013-component-catalog.md): the catalog's files, keys,
  pictures, products and their source rules;
- [ADR 0014](../../adr/0014-plumbing-reference-data.md): reference values,
  each with its kind and source;
- [ADR 0023](../../adr/0023-hydraulic-simulation-engine.md): the reducer's
  three states, pipes by inner diameter, fixtures as orifices;
- [ADR 0027](../../adr/0027-riser-events-water-hammer-and-clogging.md): the
  first mesh from the riser catches the dirt; Clean strainer;
- [ADR 0033](../../adr/0033-engineering-values.md): every number that
  changes what the simulation computes is an engineering value;
- [ADR 0034](../../adr/0034-reading-the-results.md): conditions and the
  event log;
- [ADR 0035](../../adr/0035-parts-list.md): products picked by exact item;
- [ADR 0037](../../adr/0037-unit-schematic.md): the catalog's `symbol` key
  and the design warnings.

Ported from: Electricity's catalog extension, only its **More group**: a
palette group flagged in the data and shown only while engineering details
are on ([ADR 0007](../../adr/0007-porting-from-electricity.md)). Its comb
busbar, presets and file version have no counterpart here.

## Intent

The catalog has one of most things. A person in Kazakhstan standing in a
plumbing shop meets several: a cheap piston reducer beside a dearer
diaphragm one, a self-cleaning strainer with a gauge beside the plain
Y-strainer, 20 mm pipe beside 16 mm. F19 adds them so the user can **build
from what the shop sells and see why one choice beats another**, while the
beginner's palette and the tutorial stay exactly as they are.

Each new choice that differs in use must show its difference in the
simulation, or it is only a name in the parts list:

- a **piston reducer** that dirt reaches stops holding its setting; a
  diaphragm one keeps its set point;
- a **self-cleaning strainer** is flushed with the water on; a Y-strainer
  must have its water shut off before its mesh comes out;
- a **20 mm** pipe gives the far fixture more water than a 16 mm one.

## The owner's choice (2026-12-24)

The first message read the roadmap back and offered three ways for the
self-cleaning strainer: **A** data only; **B** flushed with the water on,
while the Y-strainer's Clean then needs the water shut off first; **C** a
drain tap that runs water while open. It recommended B and stated its
readings: a piston reducer that dirt reaches sticks open after a set amount
of water and lets the riser's pressure through; it is fixed by replacing it,
as a clogged meter is; the extras sit in the More group. The owner answered
"Just start, I rely on your judgment." This design is B with those readings.
Everything else is a builder's call, listed at the end.

The research (2026-12-24, makers' sites and SP 30.13330.2020 only) changed
three of the first message's readings; each is a builder's call below:

- **No maker says a piston "sticks".** Every maker's fault table, for both
  types, says that dirt on the seat makes the reducer stop holding its
  setting: at rest the pressure after it creeps up to the pressure before
  it, and Valtec says it "turns into a plain throttle" («превращается в
  обычный дроссель»). Valtec says diaphragm reducers depend less on dirt
  than piston ones; Caleffi says the opposite. The roadmap's "sticks" is
  built as that fault.
- **There is no plain strainer with a gauge** from the catalog's brands: the
  gauge comes with the self-cleaning strainer (Valtec VT.389 and VT.390),
  and it reads the pressure **before** the mesh. One item covers both of the
  roadmap's strainers.
- **No more manifold sizes exist in the catalog's form** (¾″ body, ½″ male
  outlets each with a ball valve): makers sell 2, 3 and 4 outlets, all in
  the catalog already. F19 adds none (builder's call 9).

## Goals

1. A piston reducer that stops holding its setting once dirt reaches it,
   beside the diaphragm reducer that keeps its set point.
2. A self-cleaning strainer with its own gauge, flushed with the water on;
   the Y-strainer's Clean needs its water shut off first.
3. A water meter with a pulse output.
4. PPR 25 and metal-plastic 20 pipes with their ½″ end fittings.
5. A bidet and a separate shower.
6. Products for every new item, from the makers' own sites only, and the
   two existing reducer products their makers call piston types moved to
   the new item.
7. The More group in the palette, shown while engineering details are on.
8. An original picture for every new part and fixture.
9. The schematic draws the piston reducer and warns where dirt reaches it.

## Non-goals

- **Anything reading the pulse output.** Gidrolock's and Neptun's Smart
  controllers can count pulses (their makers say so), but no controller in
  the app reads a meter; the meter with a pulse output counts as the meter
  does.
- **Cleaning a fouled piston reducer in place.** Valtec says cleaning the
  seat fixes it; here it is replaced, as a clogged meter is (ADR 0027).
- **Where the flushing water goes.** A flush makes no puddle and no pour.
- **Dirt fouling the diaphragm reducer, scale and hard water, fine
  particles getting through a strainer.** Only the riser's dirt, as in F11,
  caught whole by the first mesh.
- **1″ manifolds, sections without valves, eurocone outlets.** They exist
  (the research lists them) but are other forms, and 1″ brings a new thread
  size into every joint.
- **The tutorial.** Its unit, pages and palette are unchanged.
- **New products for the existing items.** Only the two reducer products
  move. Data the research found doubtful for existing items is listed under
  "Found, not changed".
- **A gauge port on the strainer for any gauge.** The self-cleaning
  strainer's gauge is its own, as its products ship it.

## Anti-goals

- The basic palette or the tutorial getting longer.
- An invented product, article or value: what can't be verified on a
  maker's site is left out and recorded.
- A new part that behaves exactly like an old one under another name, when
  its maker's data or the reason it is sold says otherwise.
- A piston reducer that fouls where the strainer above it would have caught
  the dirt.

## What is added

The research notes, with every quote and URL (accessed 2026-12-24), are
copied into `docs/research/f19/` (builder's call 15) and summarised in ADR
0038 and the amended ADRs 0013 and 0014, so nothing depends on the
scratchpad.

### Parts: the More group

| Id | Name | Form | Data | Products |
|---|---|---|---|---|
| `piston-reducer` | Piston pressure reducer | as `reducer`: line, `PRV`, ½″ F `in` and `out`, ¼″ F `side` gauge port, directional | `setPoint` 3; rated 16; ζ 30; new key `fouls`; symbol `piston-reducer` | Stout SVS-1010-000015 (moved), SVS-1008-000015 (PN 25); Giacomini R153PX003 (moved), R153CX003 |
| `self-cleaning-strainer` | Self-cleaning strainer | line, `F`, ½″ F `in` and `out`, directional; its own 0–10 bar gauge | `mesh` `flushable`; `scale` 10; rated 10; ζ 9.0; symbol `strainer` | Valtec VT.389.N.04, VT.390.N.04 |
| `pulse-meter` | Water meter with pulse output | as `meter`: line, `WM`, ¾″ M both ends, 110 mm, directional | as `meter`: `counts`, `mesh` `sealed`, rated 16, ζ 9.0; symbol `meter` | Valtec VLF-15U-IL.110 |

- **Piston reducer.** Its form is the one Stout and Giacomini sell (Stout's
  passport: «1/2" вн/вн», «Гнездо для аксиального манометра 1/4"»; PN 16 and
  25; factory set to 3 bar). Their gauge socket is in the bottom of the
  body; the picture puts it on the right edge, where the catalog's side
  ports are (ADR 0013), and draws it as a generic device. **Rated 16 bar**,
  the lowest of its products. **ζ 30** from Valtec's piston reducer VT.083
  («Пропускная способность при падении давления от настроечного 1,2 бара —
  1,8» m³/h → 81·1.2/1.8²): the products of this form publish curves only,
  and VT.083's figure is Valtec's own droop measure, the one the diaphragm
  reducer's 45 comes from (VT.089), so the two compare like for like.
- **Self-cleaning strainer.** Valtec's flushing cascade strainer: in-line
  body, bowl and drain tap below, ½″ female ends without unions, a 0–10 bar
  gauge on a G¼ port in the box, Kv 3.0 (ζ 81/3.0² = 9.0). **Rated 10 bar:**
  the passport's table says PN 1.6 MPa but its §1.1 says «давлении до
  1,0 МПа»; the lower is taken, as ADR 0013 takes the lowest rating. Its
  gauge **reads before the mesh**: «давление до фильтра в динамическом
  режиме». The picture is to scale from the passport's table 4 (A 90, B 198
  mm), drawn upright with in at the top and the bowl to one side.
- **Water meter with pulse output.** Valtec's VLF-15U-IL.110: the same body
  and passport as the catalog's meter (VLF-15U-L.110), with a reed switch
  giving one pulse per 10 L on a 1 m cable. Its picture is the meter's with
  the cable.

### Fixtures: the Fixtures group, after the dishwasher

| Id | Name | Inlets | Flow | Min. pressure | Pipe length | Fast closing |
|---|---|---|---|---|---|---|
| `bidet` | Bidet or hygienic shower | hot, cold | 4.8 L/min | 1.96 bar | 2 m | yes |
| `shower` | Shower cabin | hot, cold | 7.2 L/min | 1.96 bar | 3 m | yes |

- Flows from SP 30.13330.2020, Annex A, table A.1, the copy ADR 0014 read:
  row 13 «Гигиенический душ (биде) со смесителем и аэратором» q0 0.08 l/s,
  and rows 10 and 11 «Душевая кабина с мелким (глубоким) душевым поддоном
  и смесителем» q0 0.12 l/s. The norm gives the bidet and the hygienic
  shower one row, so one fixture stands for both: a hygienic shower beside
  the toilet is common in Kazakhstan. The table has no per-fixture free
  head, so 1.96 bar stands (ADR 0014).
- Both are lever mixers, fast closing as the other mixers are. Pipe lengths
  are practice values for fixtures in the bathroom beside the cabinet, as
  the washbasin's 2 m and the bath's 3 m (ADR 0022).
- Their pictures fit under the board (`everyFixtureFitsUnderTheBoard`).

### Pipes and their end fittings

| Id | Name | Outer × wall | Inner | Rated | Joining | Products |
|---|---|---|---|---|---|---|
| `ppr-25` | PPR pipe 25 | 25 × 3.5 | 18.0 | 20 | welded | Valtec VTp.700.FB20.25 |
| `mp-20` | Metal-plastic pipe 20 | 20 × 2.0 | 16.0 | 10 | compression | Valtec V2020.100; Stout SPM-0001-102020 |

| Id | Ends | Pipe | Rated | Products |
|---|---|---|---|---|
| `ppr-25-male`, `ppr-25-female` | ½″ M, ½″ F | `ppr-25` | 20 | Valtec VTp.701.0.02504, VTp.702.0.02504 |
| `mp-20-male`, `mp-20-female` | ½″ M, ½″ F | `mp-20` | 10 | Valtec VTm.301.N.002004, VTm.302.N.002004; Stout SFS-0001-001220, SFS-0002-001220 |

- Each comes after the catalog's last pipe or fitting, so `ppr-20` stays the
  default and catalog order breaks no tie it broke before. A fitting takes
  its pipe's rating (ADR 0013); a product carries the rating its series
  carries in the catalog today (Valtec's fittings 25, Stout's SFS 10).
- Every pipe is in the toolbar's and the properties panel's pipe lists,
  always: a pipe is chosen by everyone, not only with details on.

### Products moved

Their makers call two of today's `reducer` products piston types: Stout's
passport «Редуктор давления поршневого типа STOUT, SVS-10xx-0000xx», and
Giacomini's "R153P Piston pressure reducer". Both move to `piston-reducer`.
Stout then has no diaphragm reducer (its site sells only piston ones), so
the parts list's diaphragm reducer row has no Stout article; Giacomini keeps
R153MY003 there. Valtec VT.089 and Caleffi 5334 are diaphragm types and
stay.

## The simulation

### A piston reducer that dirt reaches

- **Dirt reaches a line part** when no part above it on its line has a mesh:
  the line's catcher (ADR 0027) is below it, or there is none. A strainer or
  a meter above it catches all the dirt first.
- A part whose type **`fouls`** (the piston reducer only) takes in the
  litres of its flow down the line while dirt reaches it, over each moment,
  as a catcher takes in its dirt. Water running back toward the riser brings
  none. The litres stay with it if a strainer is later put above it.
- At **`FoulLitres`** litres (an engineering value; default 600 L, a
  practice value sped up as the mesh's 300 L step is) it is **fouled**, and
  the moment is cut there. While fouled it **no longer holds its setting:**
  it is a plain loss both ways with its own ζ, the reducer's *open* state of
  ADR 0023, and it neither holds nor shuts. At rest the pressure after it
  equals the riser's; at night 7.5 bar reaches the fixtures. Its gauge port
  still reads after it.
- **Fouled follows the value, as a mesh's clogging does:** it is fouled
  while its litres are at least the current `FoulLitres`. Lowering the value
  below its litres fouls it at the edit; raising it above ends the fouling,
  logged as "Unclogged" is for a mesh.
- **The knock's reach doesn't change:** a knock from below still ends at a
  reducer, fouled or not, by ADR 0027's rule by type. Letting it through
  would need its own reach rule for one rare case.
- It is **live state** by part id, as a mesh's dirt is: kept after the part
  is deleted, so Undo brings back the fouled reducer; not saved, not
  undoable; New and Open forget it. A newly placed piston reducer is clean;
  Replace with a new one (ADR 0032, when it is also broken) makes it clean.
- **Condition `Fouled`** (the part's id), while fouled, after `Clogged` in
  the order: "PRV1 no longer holds its setting: dirt from the riser got into
  it". The event log logs it once when it happens, and its end when the
  value is raised; deleting the part ends it by ADR 0034's rule. The
  results table shows it in the reducer's row, as it shows a clogged mesh.
- The **diaphragm reducer** has no `fouls`: dirt passes it with no effect,
  as today. This follows Valtec's «мембранные редукторы менее зависят от
  загрязненности воды, чем поршневые», with "less" taken as "not". Caleffi's
  design guide says the opposite; ADR 0038 records both.

### Cleaning and flushing a strainer

- A mesh is `cleanable` (the Y-strainer: taken apart), `flushable` (the
  self-cleaning strainer: flushed through its drain tap) or `sealed` (the
  meter). Each catches dirt as ADR 0027 says.
- **Clean strainer** (a `cleanable` mesh) needs the **water off at the
  strainer:** the pressure at both its ports below 0.05 bar, what a gauge
  shows as 0.0. Both makers' passports say to shut the inlet valve and drain
  the section before the cap comes off (Valtec VT.190–192 §8.2: «перекрыть
  входное запорное устройство системы, слить жидкость из участка
  трубопровода с фильтром»). In the model a section cut off by a shut valve
  reads 0 bar, so shutting the ball valve above it is enough, unless water
  reaches it from below (through a running mixer from the other line, or
  the pressure test's pump). With water on, the click is refused after the
  gate, changes nothing, and the status bar says "Shut the water above F1
  first". The menu item stays enabled once the strainer has caught
  something, so the refusal explains itself (ADR 0019's rule). A
  Y-strainer with no valve above it can't be cleaned; the refusal is the
  same, and the lesson is the makers' (valves before and after a strainer).
- **Flush strainer** (a `flushable` mesh) works at any time, under pressure
  too, as Clean strainer did before. Valtec's simple flush keeps the riser's
  water on and opens the drain tap (it shuts the valve after the strainer
  meanwhile); Resideo's keeps the flat supplied. Where the water goes isn't
  modelled.
- Both ask the gate with `CleanStrainer`, as today, and log
  `StrainerCleaned`; the log line says "cleaned" or "flushed" by the mesh.

### A part with its own gauge

- The self-cleaning strainer's `scale` is its own gauge's. Its needle and
  reading show as a gauge's, from the pressure at its `in`, before the mesh.
- It is not a gauge part: the pressure test's "gauges and arrestors off"
  check and the results table's "a gauge carries nothing" skip mean
  side-mounted gauges only, so the strainer stays in the test and has its
  results row. Its gauge reads to 10 bar and the test pressure is 9.

## In the app

- **The palette.** `palette.json` gains a group "More" flagged
  `"engineering": true`, after "Leak protection" and before "Fixtures", with
  the three parts above in that order. The palette shows a flagged group
  only while the existing Show engineering details action (Settings menu)
  is checked, and turning the
  details on or off shows or hides it at once. A More part already placed
  stays and works when the details are hidden. With details off the palette
  is exactly today's plus the two fixtures.
- **Menus.** The self-cleaning strainer's right-click menu has "Flush
  strainer" (`flushStrainerAction`) where the Y-strainer has "Clean
  strainer", enabled once it has caught something. The pulse meter's menu
  is the meter's.
- **Properties.** The piston reducer shows the reducer's set point and
  rows, and with details on a "Fouls after" row (`FoulLitres`, L, 10 to
  100,000 in steps of 10). The self-cleaning strainer shows its gauge's
  scale as a gauge does, and the mesh rows of a strainer.
- **Texts.** Every new name, description, purpose, condition, log line,
  refusal and menu item in Russian and Kazakh, as ADR 0011 asks.
- **The schematic** (ADR 0037).
  - `piston-reducer` gets its own symbol: the reducer's triangle with a
    piston drive in place of the diaphragm drive (ГОСТ 21.205-2016 table 5
    or ГОСТ 2.785-70; if neither figure can be read, a small cylinder on the
    stem with the piston across it, under 3.8's real-shape footnote,
    recorded in ADR 0038).
  - The self-cleaning strainer draws as a strainer and the pulse meter as a
    meter. The self-cleaning strainer counts as a strainer for "no strainer
    before the meter" (today the check looks for a `cleanable` mesh only),
    and the pulse meter is checked as a meter is.
  - **An eighth warning:** "PRV1: dirt reaches the piston reducer, no
    strainer before it", for a part that `fouls` with no mesh above it on
    its line, the same rule the simulation fouls it by.
- **The parts list** needs nothing new: products are picked by exact item
  (ADR 0035), so the new items and the moved products fall in place.

## Constraints

- Catalog schema version stays 1; new keys (`fouls`, mesh `flushable`, a
  palette group's `engineering`) are optional, as F05's `mount` was.
- Project files: new catalog ids are new values, not a new format; live
  state isn't saved; the file version stays.
- Pictures: original SVGs, upright, to scale, readable at 32 px on both
  themes, a `port-<name>` element per port, `arrow` on directional parts,
  `needle` on the strainer's gauge drawn at zero (ADR 0012, 0013).
- `docs/windows-ci.md`'s MSVC rules; red/green TDD; the six quality gates.
- Every product passes ADR 0013's source rules: the maker's own site,
  https, an access date; nothing unverified.

## Approaches considered

### Where the extras go

- **A More group shown with engineering details** (chosen): Electricity's
  pattern; the beginner's palette and the tutorial don't change.
- **Into today's groups** (Pressure, Filter and meter): every user sees
  three more rows, and the beginner's choice of reducer gets harder.
- **A separate catalog window:** a second place to look for parts
  (Electricity rejected it too).

The two fixtures go in the basic Fixtures group: a shower cabin or a
hygienic shower is in most flats, not an engineering choice.

### The self-cleaning strainer (first message)

- **A, data only:** cheapest, but the two strainers would differ only in
  name.
- **B, flushed with the water on; the Y-strainer's Clean needs the water
  off** (chosen): the difference a person meets in a real cabinet, in both
  makers' passports, for one rule.
- **C, a drain tap that runs water:** the most faithful, and the most
  simulation: a new outlet that pours without a puddle, and a mesh cleaned
  by litres.

### The piston reducer's fault

- **Stops holding its setting, a plain loss** (chosen): the makers' own
  fault (Caleffi: "the downstream pressure being equal to the upstream
  pressure"; Valtec: «превращается в обычный дроссель»), and the open state
  the solver already has.
- **Stuck where it was:** at rest a holding reducer is shut, so it would
  mostly stick shut, which no maker describes.
- **Only a bigger droop:** data, no fault; it would not show the roadmap's
  comparison.

### The strainer's gauge

- **Its own gauge** (chosen): the products ship one; the parts list stays
  right.
- **A gauge port for any gauge:** the parts list would add a gauge the
  product already includes.

## Existing tests that change (for the owner's approval)

1. **Catalog spec tests list every item** and gain the new ones; nothing
   about an existing item changes: `tst_catalog` `partsMatchSpec`,
   `symbolDataMatchesSpec`, `fixturesMatchSpec`, `connectionsMatchSpec`,
   `simulationDataMatchesSpec` (only `meter` counts → the two meters),
   `knockAndMeshDataMatchesSpec` (the meshes; the fast-closing fixtures).
   `tst_engineeringvalues` gains data rows for the new objects and
   `foulLitres`.
2. **`tst_palette`:** the Fixtures group gains the bidet and the shower in
   its expected groups.
3. **Cleaning with the water on** (goal 2): `tst_events`
   `cleaningRestoresTheStrainer`; `tst_eventlog`'s "strainer cleaned" row
   and its clogging test; `tst_waterevents` `strainerMenuCleansIt` and
   `scenarioStrainerClogsAndIsCleaned`. Each shuts the ball valve above the
   strainer before Clean and opens it again before it checks the flow; no
   assertion changes.

Any other existing test that turns out to need a change goes to the owner
first.

## Scenario test

A new GUI test, `tst_catalogextension`, drives the window as a user would:

1. **The More group.** Details off: the palette's groups are today's.
   Details on: More appears after Leak protection with its three parts and
   their tooltips. A piston reducer dragged from it lands on the cold line;
   details off again: More is gone, the reducer stays. Screenshots in
   English, Russian and Kazakh.
2. **Piston against diaphragm.** Cold line: ball valve, piston reducer with
   a 0–10 gauge, Y-strainer, meter, check valve, a manifold and the washing
   machine. Running the machine past 600 L: the status bar names PRV1 as no
   longer holding its setting. The machine's flow is stopped by its
   manifold outlet's valve before the machine is switched off, so no knock
   (about 11.5 bar through a fouled reducer) breaks the unit's 10 bar parts.
   Night pressure on: the reducer's gauge reads 7.5 bar. Deleting it and dropping a diaphragm
   reducer in its place, then running past 600 L: at night its gauge reads
   3.0 bar. A piston reducer below the strainer, run past 600 L, still holds
   3.0 at night. The schematic shows the eighth warning for the first build
   and not for the last.
3. **16 against 20 mm.** The kitchen mixer on its 8 m pipes in
   metal-plastic 16 gives a flow; switching both pipes to metal-plastic 20
   in the properties panel gives it more.
4. **Strainers.** A dirty Y-strainer with the water on: Clean strainer is
   refused with "Shut the water above F1 first" and its dirt stays; with the
   ball valve above shut it is cleaned. A dirty self-cleaning strainer is
   flushed with the water on; its gauge reads the pressure at its inlet.
5. **Fixtures and the parts list.** The bidet and the shower placed and
   piped, each giving water; the parts list with Valtec lists VT.389.N.04,
   VLF-15U-IL.110, VTp.700.FB20.25 and V2020.100 for those items.

`tst_catalogart` shows every new picture at 32 px on both themes with no
change. Screenshots are looked at; the real binary is smoke-tested.

## Builder's calls (for the owner to check)

1. **The piston reducer's fault is "no longer holds its setting"** (a plain
   loss both ways), the makers' fault, not a jam no maker describes.
2. **Only a piston reducer fouls**, and only when dirt reaches it; the
   makers disagree on which type minds dirt more (Valtec against Caleffi),
   and Valtec, the market's main brand here, is followed.
3. **600 L until it fouls**, a practice value sped up as the mesh is, so it
   fouls before the strainer below it clogs (1,500 L) and the cause is
   clear.
4. **ζ 30 for the piston reducer**, from Valtec's VT.083: the matching
   products publish curves only.
5. **Stout SVS-1010-000015 and Giacomini R153PX003 move** to the piston
   item, as their makers name them.
6. **One self-cleaning strainer with its gauge** stands for both of the
   roadmap's strainers; Itap 189 (two gauges, no Kv) and Resideo F76S and
   FF06 (male ends; FF06 has no gauge) are left out and recorded.
7. **Rated 10 bar**, the lower of VT.389's two figures.
8. **Water off is below 0.05 bar at both ports**, and the refusal names the
   strainer.
9. **No new manifold sizes:** the catalog has all the market sells in its
   form; 1″ bodies would bring a new thread size into every joint.
10. **The bidet stands for the hygienic shower too**, as the norm's row
    does; both new fixtures are fast closing; 2 m and 3 m pipes.
11. **The new fixtures are in the basic palette**, the new pipes in the
    pipe lists always; only the three parts are in More.
12. **The eighth schematic warning** for a piston reducer that dirt
    reaches.
13. **The strainer's own gauge isn't a gauge part** for the pressure test
    and the results table.
14. **The More group sits after Leak protection** and before Fixtures, as
    Electricity's sits before its loads.
15. **The research notes go in `docs/research/f19/`**, so ADR 0038's
    quotes stay checkable without the scratchpad.
16. **Fouled follows `FoulLitres`** as clogging follows `ClogLitres`, with
    an end line when the value is raised.
17. **A fouled reducer still ends a knock's reach**, by ADR 0027's rule by
    type.
18. **The results table shows the fouled state** in the reducer's row.
19. **The scenario stops the machine by its outlet valve** before switching
    it off, so the comparison isn't hidden by a knock's damage; the knock
    itself is real and stays in the simulation.

## Found, not changed

The research found three doubtful values for existing items. They are not
F19's, so they stay and are reported to the owner:

- Stout's Y-strainer SFW-0011-000015 has Kvs 3.80 (ζ 5.6) in its passport;
  the item's ζ 8.2 is Valtec VT.192's.
- Stout's SFS fittings: the passport says 10 bar, the product pages 16.
- Valtec's VTm.300 fittings: the passport gives PN 2.5 MPa and a working
  pressure of 1.0 MPa; the catalog's products say 25.

## Left to the builder

- The exact English texts of names, descriptions, purposes, the condition,
  the log lines and the refusal, and the Russian and Kazakh.
- The pictures' drawing within the constraints, and the piston reducer's
  size from Stout's dimension table.
- Where the "water off" check and the fouling sit in the code, and the
  ADR's wording.
- Which Itap piston products to add: only those whose gauge port gender the
  maker states or draws (ADR 0013, "Thread ends shown, not written").
