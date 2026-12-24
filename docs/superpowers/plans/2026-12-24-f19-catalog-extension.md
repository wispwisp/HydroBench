# F19 Catalog Extension Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The catalog gains a piston reducer that fouls where dirt reaches it, a self-cleaning
strainer with its own gauge that is flushed with the water on (while the Y-strainer's Clean now
needs the water off), a meter with a pulse output, PPR 25 and metal-plastic 20 pipes with their
fittings, a bidet and a shower cabin, and their products. The three new parts show in a More
palette group only while engineering details are on.

**Architecture:**
- **Core:** the loader reads four new keys (mesh `flushable`, `fouls`, a palette group's
  `engineering`, symbol `piston-reducer`). `Simulation` tracks the dirty litres through a part
  that fouls and turns a fouled reducer into a plain loss. It refuses to clean a `cleanable` mesh
  with water at it. The schematic gains an eighth warning.
- **App:** the palette hides flagged groups without details. The strainer menu gains Flush. Texts
  are added for the fouled state, the refusal and the flush, and the schematic draws the piston
  symbol.
- **Data:** the new entries, five original SVGs, products from `docs/research/f19/`.

**Order:**
1. Loader keys.
2. Catalog data and pictures.
3. Fouling.
4. Cleaning and flushing, own gauge.
5. The More group.
6. Schematic.
7. Scenario, ADR 0038, roadmap, gates.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt`, Qt Test offscreen, CTest, Ninja; `build/`.

**Spec:** `docs/superpowers/specs/2026-12-24-f19-catalog-extension-design.md`. Read it first:
- its "What is added", "The simulation", "In the app" and "Scenario test" sections are the
  requirements;
- its builder's calls are decided; follow them.

Also read ADRs 0013, 0014, 0023, 0027, 0033, 0034 and 0037. The research notes with every quote
and URL are in `docs/research/f19/`. Products, ratings, sizes and sources come only from there.
Port source: `electricity/src/app/palettewidget.cpp` and `electricity/tests/gui/tst_palette.cpp`
(the More group). Read them; never copy a file whole.

**Branch:** `f19-catalog-extension`, with the design at c3e7af3. Commit this plan there first.

## Global Constraints

- **Layers (ADR 0006).** Everything in `src/core` uses Qt Core only. Texts, drawing and widgets
  are in `hydrobench_lib`.
- **TDD (CLAUDE.md).**
  - Write the test first and see it fail on its assertion. A compile error is not red, so a new
    function first gets a stub returning an empty value.
  - Fix the code, never the test.
- **Existing tests: only these change, and only after the owner has approved them** (spec,
  "Existing tests that change"):
  - `tst_catalog`: `partsMatchSpec`, `symbolDataMatchesSpec`, `fixturesMatchSpec`,
    `connectionsMatchSpec`, `simulationDataMatchesSpec`, `knockAndMeshDataMatchesSpec`. They
    gain the new items; nothing about an existing item changes.
  - `tst_engineeringvalues`: new data rows only.
  - `tst_palette`: its expected Fixtures group gains `bidet` and `shower` at the end.
  - Cleaning with the water on: `tst_events::cleaningRestoresTheStrainer`, `tst_eventlog`'s
    "strainer cleaned" row and its clogging test, `tst_waterevents::strainerMenuCleansIt` and
    `::scenarioStrainerClogsAndIsCleaned`. Each shuts the ball valve above the strainer before
    Clean and opens it again before checking a flow; no assertion changes.

  If any other existing test fails, stop and report it with the reason; the owner decides.
- **MSVC (`docs/windows-ci.md`).**
  - Write literals as `u"…"_s` or `QStringLiteral`, never split over two lines.
  - `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
  - No local hides a member; every path of a helper returns.
  - A new enum value is added to every `switch` on that enum (`-Wswitch` is an error).
- **Style.**
  - SPDX header on new files.
  - `clang-format -i` on every changed C++ file in each task, then
    `clang-format --dry-run --Werror` on them.
  - Comments only where the logic isn't obvious.
- **Catalog rules (ADR 0013).**
  - Ids are unique across the files.
  - Pictures are upright and to scale, with `port-<name>` elements, `arrow` on directional
    parts, and `needle` (drawn at zero) on the strainer's gauge.
  - A source is https on the maker's own domain, with `accessed` `2026-12-24`.
  - Every name, description and purpose is registered in `src/core/catalogstrings.cpp`.
- **Translations.** Every new text gets ru, kk and en in the task that adds it:
  - run `cmake --build build --target update_translations`;
  - fill in `translations/hydrobench_{ru,kk,en}.ts`;
  - keep `translations_complete` green.

  Use these words (`%1` is a designation):

  | Context | en | ru | kk |
  |---|---|---|---|
  | Catalog | More | Ещё | Тағы |
  | Catalog | Piston pressure reducer | Поршневой редуктор давления | Поршеньді қысым редукторы |
  | Catalog | cheaper, minds dirt | дешевле, боится грязи | арзанырақ, ластан қорқады |
  | Catalog | Self-cleaning strainer | Промывной фильтр | Жуылатын сүзгі |
  | Catalog | flushed with the water on | промывается без отключения воды | суды жаппай жуылады |
  | Catalog | Water meter with pulse output | Счётчик воды с импульсным выходом | Импульстік шығысы бар су есептегіш |
  | Catalog | counts and sends pulses | считает и передаёт импульсы | санайды, импульс жібереді |
  | Catalog | Bidet or hygienic shower | Биде или гигиенический душ | Биде немесе гигиеналық душ |
  | Catalog | by the toilet | рядом с унитазом | унитаздың жанында |
  | Catalog | Shower cabin | Душевая кабина | Душ кабинасы |
  | Catalog | shower with its own mixer | душ со своим смесителем | өз араластырғышы бар душ |
  | Catalog | PPR pipe 25 (welded) | Труба PPR 25 (сварка) | PPR құбыры 25 (дәнекерлеу) |
  | Catalog | Metal-plastic pipe 20 (compression) | Металлопластиковая труба 20 (обжим) | Металл-пластик құбыры 20 (қысып жалғау) |
  | Condition | %1 no longer holds its setting: dirt from the riser got into it | %1 больше не держит настройку: в него попала грязь из стояка | %1 енді баптауды ұстамайды: оған тік құбырдан лас түсті |
  | Log | %1 holds its setting again | %1 снова держит настройку | %1 қайтадан баптауды ұстайды |
  | Log | %1 flushed | %1: промывка | %1: жуылды |
  | Results | no longer holds its setting | не держит настройку | баптауды ұстамайды |
  | Engineering | Fouls after | Загрязняется через | Ластану шегі |
  | PressureTest | Shut the water above %1 first | Сначала перекройте воду выше %1 | Алдымен %1 жоғарысындағы суды жабыңыз |
  | EditorScene | Flush strainer | Промыть фильтр | Сүзгіні жуу |
  | Schematic | %1: dirt reaches the piston reducer, no strainer before it | %1: грязь попадает в поршневой редуктор, перед ним нет фильтра | %1: поршеньді редукторға лас түседі, алдында сүзгі жоқ |

  - Descriptions are the implementer's English, in the style of the existing ones (short
    sentences, what it does, then its pipes or ports). Their ru and kk follow the existing
    entries' vocabulary: «косой фильтр», «сетка», «стояк», «настройка».
  - The four new fittings' names follow the existing pattern, `PPR 25 × ½″ M`, and so do their
    translations.
- **Tests.**
  - Core tests are `tests/core/tst_*.cpp`, as registered in `tests/CMakeLists.txt`. A new GUI test
    is registered with
    `add_gui_test(tst_catalogextension gui/tst_catalogextension.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)`
    and `target_include_directories(tst_catalogextension PRIVATE core)`.
  - GUI tests use `useTemporarySettings()` in `initTestCase`, and `clearSettings()`,
    `installLanguage(Language::English)` and `Theme::apply(Theme::Mode::Dark)` in `init`.
  - Screenshots go through `saveScreenshot(widget, u"f19"_s, u"<step>"_s)`. Open each one and look
    at it.
- **Shells.**
  - Run commands in the foreground with a timeout. No `pgrep -f` loops; stop every shell you
    started, by PID.
  - Build with `cmake --build build`; run a test with
    `ctest --test-dir build --output-on-failure -R '^tst_<name>$'`.
- **Commits.**
  - Commit by path: `git add -- <paths> && git commit -m "<msg>" -- <paths>`, ending with
    `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
  - Never push. Never edit `CLAUDE.md`.

## Review Focus

1. **A fouled reducer at night with fixtures off.** The pressure after it reaches the riser's 7.5
   bar exactly, the solve settles, and nothing above it changes. Covered by Task 3
   `fouledReducerPassesTheRisersPressure`.
2. **Water reaching a strainer from below.** A running mixer can feed the hot line's Y-strainer
   from the cold line when there is no check valve; then Clean stays refused with the ball valve
   above it shut. Covered by Task 4 `waterFromBelowKeepsCleanRefused`.
3. **The engineering details toggled with a More part on the board, and New and Open.** The part
   stays and works, the palette follows the toggle, and New clears the fouling. Covered by Task 5
   `placedMorePartStaysWhenDetailsTurnOff` and Task 3 `resetForgetsFouling`.
4. **A piston reducer flipped against the flow.** It blocks the line as a reversed reducer does
   (ADR 0023). Dirt reaches it only from the riser's side, so no water down through it means no
   fouling. Covered by Task 3 `reversedPistonReducerDoesntFoul`.
5. **Kazakh and Russian texts in the palette's More group and the new condition,** longer than
   English, elided or wrapped as the others are. Covered by Task 5's three-language screenshots
   and Task 7's scenario screenshots.

---

### Task 1: Loader: the new keys

**Files:**
- Modify `src/core/catalog.h`, `src/core/catalog.cpp`, `src/app/schematicdrawing.cpp`.
- Test `tests/core/tst_catalog.cpp`.

**Interfaces:**
- Produces:
  - `enum class Mesh { None, Cleanable, Flushable, Sealed }`, where JSON `"mesh": "flushable"`
    is `Flushable`;
  - `bool PartType::fouls`, from JSON `"fouls": true`, default false;
  - `bool PaletteGroup::engineering`, from JSON `"engineering": true` on a group, default false;
  - `Symbol::PistonReducer`, right after `Symbol::Reducer`, from `"symbol": "piston-reducer"`.

- [ ] **Step 1: Write the failing tests** in `TestCatalog`, built on `loadsValidCatalog`'s
  minimal sources with `replace()`:
  - `loadsFlushableMesh`: a part with `"mesh": "flushable"` loads with `Mesh::Flushable`.
  - `loadsFouls`: `"fouls": true` gives `fouls == true`, and a part without it gives false.
  - `loadsEngineeringGroup`: a group with `"engineering": true` gives `engineering == true`;
    the first group without it gives false.
  - `loadsPistonReducerSymbol`: `"symbol": "piston-reducer"` gives `Symbol::PistonReducer`.
  - `rejectsInvalidCatalog_data` gains a row: `"mesh": "washable"` gives one error containing
    `mesh must be cleanable, flushable or sealed`.
- [ ] **Step 2: Run `tst_catalog`.** The new tests fail on their assertions.
- [ ] **Step 3: Implement** the keys in `catalog.{h,cpp}`, and update the mesh error text.
  - In `schematicdrawing.cpp`, `Symbol::PistonReducer` falls through to `Symbol::Reducer`'s size
    and path for now (Task 6 gives it its own).
- [ ] **Step 4: Run `tst_catalog` and `tst_schematicdrawing`.** Both pass.
- [ ] **Step 5: Commit:** "F19: the loader reads fouls, flushable meshes, engineering groups and
  the piston symbol".

### Task 2: The catalog data and pictures

**Files:**
- Modify:
  - `resources/catalog/{parts,fixtures,connections,palette,products}.json`;
  - `src/core/catalogstrings.cpp`;
  - the resource list that embeds `resources/svg/` (find it with `grep -rn "y-strainer.svg"`);
  - `translations/*.ts`.
- Create `resources/svg/parts/{piston-reducer,self-cleaning-strainer,pulse-meter}.svg` and
  `resources/svg/fixtures/{bidet,shower}.svg`.
- Test:
  - `tests/core/tst_catalog.cpp` (approved changes and new tests);
  - `tests/gui/tst_palette.cpp` (approved change);
  - `tests/core/tst_engineeringvalues.cpp` (new rows).

**Interfaces:**
- Consumes: Task 1's keys.
- Produces:
  - catalog ids `piston-reducer`, `self-cleaning-strainer`, `pulse-meter`, `bidet`, `shower`,
    `ppr-25`, `mp-20`, `ppr-25-male`, `ppr-25-female`, `mp-20-male`, `mp-20-female`;
  - palette group `"More"` (`engineering: true`).

Every value below is the spec's "What is added".

- [ ] **Step 1: Change the approved spec tests in `tst_catalog`** to expect the new items. Where
  a list is in catalog order, the new entries go where Step 3 puts them:
  - `partsMatchSpec`: the three parts after `floor-sensor`. Their ports:
    - `piston-reducer`: `in`, `out` ½″ F, `side` ¼″ F;
    - `self-cleaning-strainer`: `in`, `out` ½″ F;
    - `pulse-meter`: `in`, `out` ¾″ M.

    All three are directional and rated.
  - `symbolDataMatchesSpec`: `PistonReducer`, `Strainer`, `Meter`.
  - `fixturesMatchSpec`, after `dishwasher`:
    - `bidet`, "Bidet or hygienic shower", `bidet.svg`, inlets hot and cold, flow 4.8,
      minimum 1.96, pipe length 2;
    - `shower`, "Shower cabin", `shower.svg`, inlets hot and cold, flow 7.2, minimum 1.96, pipe
      length 3.
  - `connectionsMatchSpec`:
    - the fittings `ppr-25-male`, `ppr-25-female`, `mp-20-male`, `mp-20-female` after
      `pex-16-female`, each with one ½″ end of its gender and its pipe;
    - the pipes `ppr-25` (25 × 3.5, welded, 20) and `mp-20` (20 × 2.0, compression, 10) after
      `pex-16`.
  - `simulationDataMatchesSpec`: `counts` for `meter` and `pulse-meter`.
  - `knockAndMeshDataMatchesSpec`:
    - `Flushable` for `self-cleaning-strainer` and `Sealed` for `pulse-meter`;
    - the fast-closing list gains `bidet` and `shower`.
- [ ] **Step 2: Write the new tests.**
  - `tst_catalog`:
    - `newPartsMatchSpec`:
      - `piston-reducer`: `setPoint` 3, rated 16, `loss` 30, `fouls`, designation `PRV`.
      - `self-cleaning-strainer`: `scale` 10, rated 10, `loss` 9.0, designation `F`, mount
        `Line`.
      - `pulse-meter`: rated 16, `loss` 9.0, designation `WM`.
      - Only `piston-reducer` `fouls`.
    - `pistonProductsMoved`:
      - Stout `SVS-1010-000015` and `SVS-1008-000015`, and Giacomini `R153PX003` and
        `R153CX003`, have item `piston-reducer`;
      - Valtec `VT.089.N.04`, Caleffi `533441` and Giacomini `R153MY003` have item `reducer`.
    - `newItemsHaveProducts`: each new part, pipe and fitting has at least one product. The
      articles include `VT.389.N.04`, `VT.390.N.04`, `VLF-15U-IL.110`, `VTp.700.FB20.25`,
      `V2020.100`, `SPM-0001-102020`, `VTp.701.0.02504`, `VTp.702.0.02504`,
      `VTm.301.N.002004`, `VTm.302.N.002004`, `SFS-0001-001220` and `SFS-0002-001220`.
    - `moreGroupHoldsTheNewParts`: the palette's groups in order are Valves, Filter and meter,
      Pressure, Tees and manifolds, Leak protection, More, Fixtures. Only More is
      `engineering`, and it lists `piston-reducer`, `self-cleaning-strainer` and `pulse-meter`.
  - `tst_engineeringvalues` `defaultsAreTheCatalogsAndTheNorms_data` gains rows:
    - `self-cleaning-strainer`: rated 10, loss 9, clog 300;
    - `pulse-meter`: rated 16, loss 9, clog 300;
    - `ppr-25`: rated 20, inner 18, friction 0.03;
    - `mp-20`: rated 10, inner 16, friction 0.03;
    - `bidet`: flow 4.8, minimum 1.96, closing 0;
    - `shower`: flow 7.2, minimum 1.96, closing 0.

    Follow how the existing rows name a fixture object.
- [ ] **Step 3: Run the two core tests.** They fail on their assertions.
- [ ] **Step 4: Add the data.**
  - `parts.json`: the three parts after `floor-sensor`, as the spec's table. Pictures:
    - `piston-reducer.svg`: the size from Stout's dimension drawing (URL in
      `docs/research/f19/reducers.md`), with the length along the pipe as the height;
    - `self-cleaning-strainer.svg`: about 198 × 90, from VT.389's table 4, with the bowl and
      drain tap to one side and the gauge with a `needle` to the other;
    - `pulse-meter.svg`: the meter's 72 × 110 with a cable.
  - `fixtures.json`: the two fixtures after `dishwasher`. Pictures fit under the board: at most
    130 mm tall, with the mixer's `hot` left of its `cold`.
  - `connections.json`: the fittings and pipes in the places Step 1 names.
  - `palette.json`: the More group between Leak protection and Fixtures, purposes from the
    translation table. The two fixtures go at the end of Fixtures.
  - `products.json`:
    - Move `SVS-1010-000015` and `R153PX003` to `piston-reducer`. Split Giacomini's series by
      model if the series' sources differ.
    - Add the new products with their series, sources and ratings from `docs/research/f19/`:
      - Valtec's fittings 25 and Stout's SFS 10, as their series carry today;
      - VT.389 and VT.390 at 10;
      - the piston reducers at their PN (16 or 25).
    - Add Itap piston products only if the maker states or draws the gauge port's gender.
  - Register every new text in `catalogstrings.cpp` and translate it.
- [ ] **Step 5: Change `tst_palette`'s expected Fixtures group** (the approved change): it gains
  `bidet` and `shower` at the end.
- [ ] **Step 6: Run** `tst_catalog`, `tst_engineeringvalues`, `tst_palette`, `tst_catalogart`
  and `tst_pipes`. All pass.
  - Look at `build/screenshots/` for the five new pictures at 32 px on both themes: readable,
    generic, no logos.
- [ ] **Step 7: Run the full suite.** Only Task 1's and this task's changes are in; everything
  passes. Report any other failure; don't fix it in a test.
- [ ] **Step 8: Commit:** "F19: the new parts, fixtures, pipes, fittings and products".

### Task 3: A piston reducer that dirt reaches fouls

**Files:**
- Modify:
  - `src/core/engineering.{h,cpp}`, `src/core/project.cpp` (`partDefaults`);
  - `src/core/simulation.{h,cpp}`, `src/core/simulationlog.cpp`, `src/core/simulationevent.h`;
  - `src/core/results.{h,cpp}`;
  - `src/app/conditiontext.cpp`, `src/app/eventtext.cpp`, `src/app/resultstext.cpp`,
    `src/app/engineeringtext.cpp`;
  - `translations/*.ts`.
- Test:
  - `tests/core/tst_events.cpp`, `tests/core/tst_eventlog.cpp`, `tests/core/tst_results.cpp`,
    `tests/core/tst_engineeringvalues.cpp` (new tests and rows);
  - `tests/gui/tst_engineering.cpp` (a new text check).

**Interfaces:**
- Produces:
  - `EngineeringValue::FoulLitres`, right after `ClogLitres`, with key `"foulLitres"`, range 10 to
    100000, step 10, 0 decimals;
  - `inline constexpr double FoulingLitres = 600;` in `engineering.h`;
  - `partDefaults` gives `FoulLitres` to a type that `fouls`;
  - `Simulation`:
    - `[[nodiscard]] bool dirtReaches(QStringView partId) const`: a line part with no mesh part
      above it on its line;
    - `[[nodiscard]] double fouling(QStringView partId) const`: litres of dirty water down
      through it;
    - `[[nodiscard]] bool isFouled(QStringView partId) const`: its type `fouls` and
      `fouling >= value(FoulLitres)`;
  - `Condition::Kind::Fouled`, appended after `Clogged`, keyed by the part's id;
  - `SimulationEvent::Kind::Fouled` and `Unfouled`, right after `Unclogged`, paired as Clogged
    and Unclogged are;
  - `ResultState::Kind::Fouled`, right before `Clogged`, so `mark()` gives a warning.

- [ ] **Step 1: Write the failing core tests** in `tst_events`. Use `machineLine` with
  `{ ball-valve, piston-reducer, y-strainer, meter }` unless a test says otherwise, the machine
  on, stepping a minute at a time as `clogPast` does:
  - `pistonReducerFoulsWhereDirtReachesIt`:
    - `dirtReaches(prv)` is true; `isFouled` is false before 600 L and true after.
    - The step ends at 600 L exactly: `fouling(prv) == 600` at the moment it fouls.
    - `conditions()` contains `{ Fouled, prv }`.
  - `fouledReducerPassesTheRisersPressure`: fouled, machine off, night pressure on.
    `pressure(prv, "out")` is 7.5 within 1e-6, and `isSettled()`.
  - `diaphragmReducerKeepsItsSetPoint`: the same line with `reducer`, past 600 L, night on,
    machine off. `pressure(prv, "out")` is 3.0, and there is no `Fouled` condition.
  - `pistonReducerBelowAStrainerNeverFouls`: the order `{ ball-valve, y-strainer,
    piston-reducer, meter }`, past 1,500 L. `dirtReaches(prv)` is false and `fouling(prv)` is 0.
  - `meterAboveKeepsItClean`: `{ ball-valve, meter, piston-reducer }`. `dirtReaches` is false.
  - `reversedPistonReducerDoesntFoul`: flipped, the line blocked. `fouling` stays 0.
  - `fouledFollowsFoulLitres`: fouled at 600. Raising the value to 1000 un-fouls it, and the
    condition ends; lowering it to 500 fouls it again at the edit.
  - `fouledIsKeptAfterRemoval`: remove the part and add it back with `Project`'s add path (the
    way `tst_events`' removal tests do). It is still fouled. A newly added piston reducer is
    clean.
  - `resetForgetsFouling`: `reset()` makes `fouling` 0.
  - `fouledComesAfterClogged` in `conditions()`, when both start in one step.
  - In `tst_eventlog`, two rows in the style of the Clogged and Unclogged ones: Fouled at 600 L,
    and Unfouled when the value is raised. Use `setValue(…, FoulLitres, 10)` to make it quick.
  - In `tst_results`, the fouled reducer's row has a `Fouled` state and a warning mark.
  - In `tst_engineeringvalues`, add rows: the `piston-reducer` defaults (rated 16, loss 30, foul
    600), and the spec row `foulLitres` for `piston-reducer` with 10, 100000, 10, 0.
- [ ] **Step 2: Run them.** They fail on their assertions (stubs return 0 and false).
- [ ] **Step 3: Implement.**
  - `m_fouling` is a `QHash<QString, double>` by part id, live state. Clear it in `reset()`, and
    for the object in `makeNew()`. Removal keeps it.
  - In `step()`:
    - for each line part that `fouls` and `dirtReaches`, with flow down along its arrow, cut the
      moment where it reaches `FoulLitres`, as the catcher's next step is cut;
    - add `flow * moment / 60` after the moment.
  - In `build()`, a fouled part's element is `ElementKind::Loss`, not `Reducer`.
  - `conditions()` appends fouled parts in `partIds()` order after the clogged ones.
  - Log `Fouled` and `Unfouled` as Clogged and Unclogged are found and ended. Their end pairing is
    in `simulationlog.cpp`. `Replaced` also ends a `Fouled` problem.
  - The knock's reach doesn't change.
  - Texts:
    - the condition and the event (Fouled: the condition's words; Unfouled: "%1 holds its
      setting again");
    - the result state;
    - the engineering label, with the unit as `ClogLitres` has it.
- [ ] **Step 4: Run** `tst_events`, `tst_eventlog`, `tst_results`, `tst_engineeringvalues`,
  `tst_projectfile` and `tst_engineering`. All pass.
  - In `tst_engineering`, add `QCOMPARE(valueText(Value::FoulLitres, 600), u"600 L"_s)` next to
    the ClogLitres check. Add `pistonReducerShowsFoulsAfter`: with details on, a selected piston
    reducer's properties show a "Fouls after" row reading 600 L. A selected self-cleaning
    strainer shows "Scale: 0–10 bar", as a gauge does.
- [ ] **Step 5: Commit:** "F19: a piston reducer that dirt reaches stops holding its setting".

### Task 4: Clean needs the water off, Flush doesn't; a part's own gauge

**Files:**
- Modify:
  - `src/core/simulation.{h,cpp}`, `src/core/results.cpp`;
  - `src/app/pressuretesttext.cpp` (`testRefusal`), `src/app/editorscene.{h,cpp}`,
    `src/app/eventtext.cpp`;
  - `translations/*.ts`.
- Test:
  - `tests/core/tst_events.cpp`, `tests/core/tst_eventlog.cpp`, `tests/core/tst_pressuretest.cpp`,
    `tests/core/tst_results.cpp`;
  - `tests/gui/tst_waterevents.cpp`.

**Interfaces:**
- Consumes: `Mesh::Flushable` (Task 1); `self-cleaning-strainer` (Task 2).
- Produces:
  - `inline constexpr double WaterOffPressure = 0.05;` in `simulation.h`: below it at both
    ports, a part's water is off;
  - `[[nodiscard]] bool Simulation::isWaterOff(QStringView partId) const`;
  - `cleanStrainer(id)`: false for a `Cleanable` mesh unless `isWaterOff(id)`. A `Flushable` mesh
    with dirt is cleaned at any time.
  - `EditorScene`'s `flushStrainerAction`.

- [ ] **Step 1: Make the approved changes to the five existing tests.** Each shuts the ball
  valve above the strainer (`setOpen(bv, 0, false)`, or a click on it in the GUI tests) right
  before Clean. Where it then checks a flow, it opens the valve again first. No assertion
  changes.
- [ ] **Step 2: Write the failing tests.**
  - `tst_events`:
    - `cleaningNeedsTheWaterOff`: a dirty Y-strainer with the machine on. `isWaterOff` is false
      and `cleanStrainer` returns false; the dirt stays. With the ball valve shut it returns true.
    - `flushingWorksWithTheWaterOn`: a dirty `self-cleaning-strainer` with the machine on.
      `cleanStrainer` returns true and `caught` is 0.
    - `waterFromBelowKeepsCleanRefused`: a kitchen mixer fed by both lines, no check valve on
      the hot line, the hot Y-strainer dirty, the hot ball valve shut, the mixer on.
      `isWaterOff(hotStrainer)` is false and Clean is refused.
    - `ownGaugeReadsBeforeTheMesh`: `gaugeReading(scs)` equals `pressure(scs, "in")`, and is
      above `pressure(scs, "out")` while water runs.
  - `tst_eventlog`: a flushed self-cleaning strainer logs `StrainerCleaned`.
  - `tst_pressuretest`: a unit with a `self-cleaning-strainer`. `testChecks().fitted` doesn't
    contain it, and does still contain a side `gauge-10`.
  - `tst_results`: the self-cleaning strainer has its own row, with its rating limit.
  - `tst_waterevents`:
    - `cleanWithTheWaterOnIsRefused`: Clean on a dirty, running line. The status bar says
      "Shut the water above F1 first", `caught` is unchanged, and the gate was asked once.
    - `selfCleaningStrainerMenuFlushes`: the menu is Flip, Delete, separator, "Flush strainer"
      (`flushStrainerAction`). A click with the water on cleans it. The log's last line is
      "F1 flushed".
    - Screenshots `strainer-refused` and `flush-menu`.
- [ ] **Step 3: Run them.** They fail on their assertions.
- [ ] **Step 4: Implement.**
  - `isWaterOff` and the `cleanStrainer` rule.
  - `testRefusal`'s `CleanStrainer` case returns the refusal text for a `Cleanable` mesh holding
    dirt with the water on.
  - The pressure test's `fitted` check and the results' gauge skip take
    `type.scale && type.mount == Mount::Side`.
  - The flush action in the menu for a `Flushable` mesh, enabled once it has caught something.
  - The "%1 flushed" log text for a `StrainerCleaned` on a `Flushable` mesh.
- [ ] **Step 5: Run** `tst_events`, `tst_eventlog`, `tst_pressuretest`, `tst_results`,
  `tst_waterevents` and `tst_tutorial`. All pass. Look at the two screenshots.
- [ ] **Step 6: Commit:** "F19: a Y-strainer is cleaned with its water off, a self-cleaning one
  flushed with it on".

### Task 5: The More group

**Files:**
- Modify `src/app/palettewidget.{h,cpp}`, `src/app/mainwindow.cpp`.
- Test `tests/gui/tst_palette.cpp` (new tests).

**Interfaces:**
- Consumes: `PaletteGroup::engineering` (Task 1); the More group (Task 2).
- Produces: `void PaletteWidget::setEngineeringDetails(bool shown)`, which hides every top-level
  item of an `engineering` group while `shown` is false. It is false at construction.
  `MainWindow` calls it with the action's state at start and on `toggled`.

- [ ] **Step 1: Write the failing tests** in `tst_palette`, as Electricity's palette tests do:
  - `moreGroupFollowsEngineeringDetails`:
    - Details off: no visible More group, and the visible groups are today's.
    - Clicking `engineeringDetailsAction` shows More after Leak protection, with its three
      parts, icons and tooltips.
    - Clicking it again hides More.
    - Screenshots `palette-more-en`, `-ru` and `-kk`, with details on.
  - `placedMorePartStaysWhenDetailsTurnOff`: with details on, `dropPart` a `piston-reducer` onto
    the cold line. Details off: the part is still in the project, and its properties still show
    its set point.
  - `detailsAtStartShowMore`: with the setting saved on, a new window shows More at once.
- [ ] **Step 2: Run `tst_palette`.** It fails on its assertions.
- [ ] **Step 3: Implement** `setEngineeringDetails` and the `MainWindow` wiring.
- [ ] **Step 4: Run** `tst_palette`, `tst_tutorialapp` and `tst_mainwindow`. All pass. Look at
  the three screenshots.
- [ ] **Step 5: Commit:** "F19: the More group shows with engineering details".

### Task 6: The schematic

**Files:**
- Modify:
  - `src/core/schematic.{h,cpp}`;
  - `src/app/schematictext.cpp`, `src/app/schematicdrawing.cpp`;
  - `translations/*.ts`.
- Test `tests/core/tst_schematic.cpp`, `tests/gui/tst_schematicdrawing.cpp`.

**Interfaces:**
- Produces: `SchematicWarning::Kind::DirtReachesReducer`, appended last.

- [ ] **Step 1: Write the failing tests.**
  - `tst_schematic`:
    - `pistonReducerWithoutStrainerIsWarned`:
      - `{ ball-valve, piston-reducer, y-strainer, meter, check-valve }` gives
        `{ DirtReachesReducer, prv }`;
      - `{ ball-valve, y-strainer, piston-reducer, meter, check-valve }` gives none;
      - a diaphragm `reducer` in the first order gives none.
    - `selfCleaningStrainerCountsBeforeTheMeter`: `{ ball-valve, self-cleaning-strainer, meter,
      check-valve, reducer }` gives no `NoStrainer`.
  - `tst_schematicdrawing`: `pistonReducerHasItsOwnSymbol`. The piston reducer and the diaphragm
    reducer paint different images in the same rect. Save a screenshot `symbols-reducers`.
- [ ] **Step 2: Run them.** They fail on their assertions.
- [ ] **Step 3: Implement.**
  - The rule: a part whose type `fouls`, with no mesh part above it on its line, which is the
    rule `dirtReaches` uses.
  - `NoStrainer` accepts a `Flushable` mesh.
  - The text.
  - The piston symbol: the reducer's triangle with a piston drive on the right in place of the
    diaphragm arc. Look for the piston drive in ГОСТ 21.205-2016 table 5 or ГОСТ 2.785-70. If no
    figure can be read, draw a small rectangle on the stem with a line across it (the piston),
    and say so in ADR 0038.
- [ ] **Step 4: Run** `tst_schematic`, `tst_schematicdrawing` and `tst_schematicgui`. All pass.
  Look at the screenshot.
- [ ] **Step 5: Commit:** "F19: the schematic draws the piston reducer and warns where dirt
  reaches it".

### Task 7: Scenario, ADR 0038, roadmap and gates

**Files:**
- Create `tests/gui/tst_catalogextension.cpp` and `docs/adr/0038-catalog-extension.md`.
- Modify:
  - `tests/CMakeLists.txt`;
  - `docs/adr/README.md`;
  - ADRs 0013, 0014, 0023, 0027, 0033 and 0037: their "amended by" lines, and 0013's product
    counts;
  - `docs/roadmap.md`.

- [ ] **Step 1: Write `tst_catalogextension`**, the spec's "Scenario test" 1–5, with real clicks,
  drags and keys:
  - Palette drags with `dropPart`. The menus as `tst_waterevents` opens them. The pipe system
    through `pipeSystemCombo` with `chooseComboItem`. Night pressure with
    `nightPressureAction`'s tool button.
  - In step 2, the piston reducer carries a `gauge-10` on its side port, as `tst_waterevents`
    fits a gauge. Stop the machine with its manifold outlet's valve handle before switching it
    off.
  - In step 5, the parts list is opened and Valtec chosen as `tst_partslistgui` does.
  - Screenshots:
    - `more-en`, `more-ru` and `more-kk`;
    - `piston-fouled`, `piston-night` and `diaphragm-night`;
    - `pipes-16` and `pipes-20`;
    - `strainer-refused` and `strainer-flushed`;
    - `fixtures` and `partslist-valtec`;
    - `schematic-warning`.
- [ ] **Step 2: Run it.** It should pass on the first run. If it doesn't, find the task whose
  behaviour is wrong, write a failing test in that task's file, and fix the code.
- [ ] **Step 3: Look at every screenshot.** Check the pictures, the labels, the gauge needles,
  the status bar texts and the palette in three languages. Fix anything wrong test-first.
- [ ] **Step 4: Write ADR 0038** from `docs/adr/0000-template.md`. Record:
  - the More group;
  - fouling: the rule, `FoulLitres` 600, the makers' fault words, and Valtec against Caleffi;
  - water off for Clean and flush at any time, with both makers' passport words;
  - a part's own gauge read at `in`, and the side-gauge meaning of the test's and the results'
    checks;
  - the products moved;
  - no new manifold sizes;
  - the eighth warning and the piston symbol;
  - the rejected alternatives from the spec's "Approaches considered".

  Add its row to `docs/adr/README.md` and the "amended by" entries. Add to ADR 0014 the
  reference rows: the two fixtures' flows (norm), the two pipes (maker), `FoulLitres` (practice)
  and the piston ζ (maker, derived).
- [ ] **Step 5: Update the roadmap.**
  - F19 becomes ☑, with links to the design, this plan and ADR 0038.
  - The text notes:
    - the strainer with a gauge is the self-cleaning one;
    - no new manifold sizes exist in the catalog's form;
    - the scenario's "sticks" is "no longer holds its setting".
- [ ] **Step 6: Run the full suite and the gates.**
  - `ctest --test-dir build --output-on-failure` and `scripts/quality_gates.sh`, in the
    foreground with a 600000 ms timeout. Both are green.
  - `grep -rnP '(?<!\w)u""(?!_s)' src tests` prints nothing.
- [ ] **Step 7: Smoke-test the binary.** Run
  `xvfb-run -a -s "-screen 0 1600x900x24" sh -c './build/hydrobench & sleep 3; xdotool …; import -window root build/screenshots/f19-app.png; kill $!'`.
  Use xdotool to turn on Settings → Show engineering details, and look at the screenshot: the
  More group is in the palette.
- [ ] **Step 8: Commit:** "F19: the scenario, ADR 0038 and the roadmap".
