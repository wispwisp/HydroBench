# F04 Catalog and Pictures Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the catalog of parts, fixtures, fittings, sealing, pipes and products
loads from embedded JSON, and the Components dock shows the parts and fixtures,
grouped, translated and drawn as original SVGs.

**Architecture:** Electricity's catalog (`electricity/`, git-ignored) is ported
test first and reshaped for plumbing: a loader in `hydrocore` that validates
five JSON files, a list of catalog texts for translation, an SVG renderer and a
`QTreeWidget` palette in `hydrobench_lib`. Two research tasks (norms, products)
run in the background while the loaders are written; the data tasks consume
their results. Order:
1. Research: plumbing reference data (ADR 0014) and products (draft data).
2. The loader: items and palette, then products.
3. Data with pictures: parts, fixtures, then fittings, sealing and pipes.
4. The palette in the window (the scenario test).
5. Products data.
6. Acceptance.

**Tech Stack:** C++20, static Qt 6.12.0 in `/opt/qt` (Core, Widgets, Svg,
Test, LinguistTools), `QJsonDocument`, `QSvgRenderer`, Qt resources, CTest.

**Spec:**
- `docs/superpowers/specs/2026-12-07-f04-catalog-and-pictures-design.md`
  (approved);
- `docs/roadmap.md`, section F04;
- ADRs 0004, 0006, 0007, 0011 and 0012.

## Global Constraints

- **Layers:** the loader, `catalogstrings.*` and the JSON live in `hydrocore`
  (Qt Core only). `svgpixmap.*`, `palettewidget.*` and the pictures live in
  `hydrobench_lib`.
- **Qt Svg:** add `Svg` to `find_package(Qt6 …)` in the root `CMakeLists.txt`
  and link `Qt6::Svg` to `hydrobench_lib` only. Render with `QSvgRenderer`;
  the `imageformats` and `iconengines` plugin exclusion in
  `src/app/CMakeLists.txt` stays as it is.
- **Resources:** JSON at `:/catalog/<name>.json` for `parts`, `fixtures`,
  `connections`, `palette`, `products`; part pictures at
  `:/svg/parts/<file>.svg`, fixture pictures at `:/svg/fixtures/<file>.svg`.
  Files in `resources/catalog/` and `resources/svg/{parts,fixtures}/`.
- **Every JSON file** has `"schemaVersion": 1` and no SPDX header.
- **Units:** millimetres for picture geometry and pipe sizes, bar for
  pressure, L/min for flow, a dimensionless loss coefficient ζ.
- **Threads** are the strings `"1/4"`, `"1/2"`, `"3/4"`; genders `"male"`,
  `"female"`.
- **Ids are unique across** parts, fixtures, fittings, sealings and pipes.
- **Picture rules (ADR 0012):** every SVG starts with
  `<!-- SPDX-License-Identifier: GPL-3.0-or-later -->`; none contains
  `<text`, `<style`, `style=`, `<image`, `<filter`, `<script` or
  `<foreignObject`; generic devices, no logos; mid-to-light bodies with a dark
  outline at least 1.5 units wide; each port drawn as an element with id
  `port-<name>` whose bounds contain the catalog position.
- **Orientation:** a part with `in` and `out` has `in` on the top edge (y = 0)
  and `out` on the bottom edge (y = height). A side part's single port is on
  its left edge (x = 0). A side port (`side`) is on the right edge. A manifold
  section has `in` on the left edge, `out` on the right edge and its outlets on
  the bottom edge. A fixture's inlets are on the top edge; a mixer's `hot` is
  left of its `cold`.
- **Translation:** context `Catalog`, English source. Every name,
  description, purpose and group name in the JSON is listed in
  `catalogTranslationSources()` and translated in `hydrobench_ru.ts` and
  `hydrobench_kk.ts`. Brands, series, models and articles are never
  translated. Exact translations the tests pin:

  | Source | ru | kk |
  |---|---|---|
  | Valves | Краны | Крандар |
  | Filter and meter | Фильтр и счётчик | Сүзгі және есептегіш |
  | Pressure | Давление | Қысым |
  | Tees and manifolds | Тройники и коллекторы | Үштіктер мен коллекторлар |
  | Leak protection | Защита от протечек | Ағудан қорғау |
  | Fixtures | Сантехприборы | Сантехникалық құралдар |
  | Ball valve | Шаровой кран | Шарлы кран |
  | shuts off the line | перекрывает линию | желіні жабады |

- **Products (owner):** a product belongs to a part, fitting, pipe or sealing
  only if its size and ends match exactly. A source is a page or published
  price list or catalog on the maker's own site (a domain listed for its
  brand), `https://`, with the date checked. Shops and marketplaces never
  count. A product is never invented; unverifiable means left out. No prices.
  A product has a rating exactly when its item has one.
- **Norms (owner):** where a norm states a value for the same case, the norm
  wins, and the roadmap's dependent numbers are updated and listed.
- **objectName:** the palette tree is `paletteTree`. Palette icon size
  `QSize(40, 44)`.
- **Screenshots:** `saveScreenshot(widget, "f04", "<step>")`.
- **Porting (ADR 0007):** read each Electricity file before writing the
  HydroBench version; drop poles, trip curves, voltage relays, enclosures,
  bars, busbars, three-phase, wire ratings, loads, the engineering group and
  drag and drop (F05); nothing links into or includes from `electricity/`.
- **SPDX:** every new C++, CMake and SVG file carries the
  `GPL-3.0-or-later` SPDX line.
- **Committing:** the container has no git identity. Commit as the latest
  commit's author: `git -c user.name="$(git log -1 --format=%an)" -c
  user.email="$(git log -1 --format=%ae)" commit …`. Messages start with
  `F04: ` and end with `Co-Authored-By: Claude Opus 5.5
  <noreply@anthropic.com>`.
- **Branch:** `f04-catalog-pictures`, created from `main` before Task 1.
  Never push.
- **Off limits:** never edit `CLAUDE.md`; ignore
  `build_claudecode_isolation_container.sh`,
  `run_claudecode_isolation_container.sh` and `claudecode.dockerfile`.
- **Scratch files** go in `/tmp/claude-1000/s/815726768602/scratchpad`.

## Review Focus

1. **A picture that fades into one theme**, a light body on the light window
   or a thin outline on the dark one. Each picture must stand out on both.
   Pinned by `everyPictureStandsOutOnBothThemes` (Task 5, extended in Task 6).
2. **A product source on a shop or a look-alike domain**
   (`https://valtec.ru.example.com/…`, `https://notvaltec.ru/…`, `http://…`).
   Rejected; `https://www.valtec.ru/…` is accepted. Pinned by rows of
   `rejectsInvalidProducts` and `acceptsSubdomainOfBrandDomain` (Task 4).
3. **A mixer's hot and cold inlets swapped** against the CIS convention (hot
   on the left). F07's red pipe would land on the cold inlet. Pinned by
   `fixturesMatchSpec` (Task 6).
4. **One id used by two kinds of item**, such as a fitting and a part both
   named `union`, so a product's item is ambiguous. Rejected. Pinned by the
   `duplicate id across kinds` row of `rejectsInvalidCatalog` (Task 3).
5. **A part drawn upside down or a side part facing the wrong way**, so F05
   joins it backwards. Pinned by `partsFollowOrientation` (Task 5).

---

### Task 1: Plumbing reference data (research, ADR 0014)

Independent of Tasks 3–4; may run in the background. Tasks 6 and 7 need its
table.

**Files:**
- Create: `docs/adr/0014-plumbing-reference-data.md`
- Modify: `docs/adr/README.md` (index row 0014)
- Modify: `docs/roadmap.md` (only numbers a norm changed)

**Interfaces:**
- Produces: ADR 0014's **values table**, read by Tasks 6, 7 and 10:
  - risers by day and at night (bar);
  - reducer set point, working pressure, test pressure (bar), hold time (min);
  - gauge scales (bar);
  - per fixture (`kitchen-mixer`, `washbasin-mixer`, `bath-mixer`,
    `toilet-cistern`, `washing-machine`, `dishwasher`): design flow (L/min,
    the norm's l/s × 60) and minimum inlet pressure (bar, the norm's metres
    × 0.0981, rounded to 0.01);
  - per pipe (`ppr-20`, `mp-16`, `pex-16`): outer diameter, wall (mm) and
    rated pressure at 20 °C (bar).

  Each row gives the value, its kind (**norm** or **practice** or **maker**),
  and its source: document, clause or table, URL, date checked.

- [ ] **Step 1: Find the texts**

  Web-search СН РК 4.01-01-2011 and its СП РК (4.01-101-2012), СП 30.13330
  (current edition) and the testing code they point to for test pressure and
  hold time (СП 73.13330 in Russia, and its Kazakh equivalent if any). Prefer
  official or full-text sources (adilet.zan.kz, online.zakon.kz,
  docs.cntd.ru, meganorm.ru). Record which texts could not be found.

- [ ] **Step 2: Fill the table**

  Starting values to check: risers 4 bar by day and 7.5 bar at night; reducer
  set point 3 bar; working pressure 6 bar; test pressure 9 bar held 30 min;
  gauges 0–6, 0–10, 0–16 bar; PPR 20 × 3.4 (PN20, glass-fibre reinforced),
  metal-plastic 16 × 2.0, PEX-a 16 × 2.2. Where a norm states a value for the
  same case, the norm's value goes in. Where the norms are silent (night
  pressure, the reducer setting, washing machine and dishwasher flow), the
  value is **practice** or **maker** with its source (a maker's installation
  manual or data sheet on the maker's own site).

- [ ] **Step 3: Write ADR 0014 from `docs/adr/0000-template.md`**

  Context, the values table, the texts not found, and **the tutorial unit**:
  both lines are ball valve, motorized valve, Y-strainer, meter with nut
  connectors, check valve, reducer with a 0–10 gauge, a tee with the arrestor,
  then a ¾″ elbow into the manifold. The cold line ends in two 3-outlet
  sections for the six fixtures, the hot line in one 3-outlet section for the
  three mixers; each manifold's free end has an air vent. Every joint has a
  correct fitting and sealing (flax with paste on threads, a gasket under
  nuts). F13 may refine it. Add the index row to `docs/adr/README.md`.

- [ ] **Step 4: Apply "the norm wins" to the roadmap**

  For each value the norm changed, update the numbers in `docs/roadmap.md`
  (F08's gauge readings, F11's night pressure, F12's test pressure and hold
  time, and any other) and list the changes at the end of ADR 0014 under
  "Roadmap numbers changed". If none changed, write "None".

- [ ] **Step 5: Commit**

  ```bash
  git add docs/adr/0014-plumbing-reference-data.md docs/adr/README.md docs/roadmap.md
  git commit -m "F04: ADR 0014 plumbing reference data"
  ```

---

### Task 2: Products research (draft data)

Independent of Tasks 3–4; may run in the background, split by brand group.
Task 5 needs the forms table; Task 9 needs the draft.

**Files:**
- Create: `/tmp/claude-1000/s/815726768602/scratchpad/f04-products.json`
  (draft in the `products.json` shape of Task 4)
- Create: `/tmp/claude-1000/s/815726768602/scratchpad/f04-forms.md`

**Interfaces:**
- Produces:
  - **the forms table** (`f04-forms.md`): for each part id of Task 5's table,
    the most common real ends among the articles found (thread and gender per
    port, union yes/no), and whether that confirms Task 5's default form;
  - **the draft products** in the Task 4 schema, each product's `item` an id
    from Tasks 5–7;
  - **the gaps:** which brand doesn't make which item, to go into ADR 0013.

- [ ] **Step 1: Brand domains**

  Find each brand's own site domains: Valtec, Stout, Tim, Bugatti, Itap,
  Giacomini, Far, Caleffi, Resideo, Neptun, Gidrolock, Аквасторож, Unipak,
  Tangit and Loctite (Henkel's domains count for the last two). Gap fillers
  (Watts, Wika, Росма, Henco) only if an item ends with no product.

- [ ] **Step 2: Verify products, brand group by brand group**

  Groups: (a) Valtec, full range for the unit; (b) Stout, every unit item it
  makes; (c) Tim, Bugatti, Itap, Giacomini, Far, Caleffi, Resideo: ball valves,
  check valves, reducers, arrestors, including Resideo D04FM, Caleffi 5330 and
  525 and Itap Europa where they match; (d) Neptun, Gidrolock, Аквасторож:
  motorized valves, controllers, floor sensors; (e) Unipak, Tangit, Loctite:
  sealing. For each product open the maker's page, price list or data sheet
  and confirm model, article, size and ends, and the pressure rating
  (`PN` or maximum working pressure). Record each URL with today's date. A
  series may cite several sources on the maker's site. Shops never count.
  Aim for 80–120 products.

- [ ] **Step 3: Write the forms table and the gaps**

  Confirm or change each Task 5 default form to the most common real form.
  Then drop every draft product whose ends don't match its item's final form.

---

### Task 3: The catalog loader: items and palette

**Files:**
- Create: `src/core/catalog.h`, `src/core/catalog.cpp` (from
  `electricity/src/core/catalog.*`)
- Create: `resources/catalog/{parts,fixtures,connections,palette,products}.json`
  with empty arrays
- Create: `tests/core/tst_catalog.cpp` (from `electricity/tests/core/tst_catalog.cpp`)
- Create: `docs/adr/0013-component-catalog.md`; modify `docs/adr/README.md`
- Modify: `src/core/CMakeLists.txt` (sources, `qt_add_resources(hydrocore "catalog" …)`),
  `tests/CMakeLists.txt` (`add_core_test(tst_catalog core/tst_catalog.cpp)`)

**Interfaces:**
- Produces, in `src/core/catalog.h`:

```cpp
enum class Gender : std::uint8_t { Male, Female };

struct EndSpec
{
    QString thread;          // "1/4", "1/2" or "3/4"
    Gender gender = Gender::Female;
    bool nut = false;        // a loose nut: seals with a gasket, not a winding
    bool separable = false;  // the item comes apart here at its own union
    friend bool operator==(const EndSpec &, const EndSpec &) = default;
};

struct PortSpec
{
    QString name;     // "in", "out", "side", "outlet-<n>", "cold", "hot"
    QPointF position; // picture units (mm)
    EndSpec end;
};

struct PartType
{
    QString id, name, description, picture;
    QSizeF size;                         // the picture's view box, mm
    QList<PortSpec> ports;               // catalog order
    bool directional = false;            // an arrow: flow runs from "in" to "out"
    std::optional<double> ratedPressure; // bar; none: never leaks from pressure
    double loss = 0;                     // ζ when open; 0 when water doesn't pass through
    std::optional<double> scale;         // bar, a gauge's full scale
    [[nodiscard]] const PortSpec *port(QStringView name) const; // nullptr if absent
};

struct FixtureType
{
    QString id, name, description, picture;
    QSizeF size;
    QList<PortSpec> ports;  // "cold", and "hot" for a mixer
    double flow = 0;        // L/min, design flow (ADR 0014)
    double minPressure = 0; // bar, at the inlet (ADR 0014)
};

struct FittingType
{
    QString id, name, description;
    QList<EndSpec> ends;      // threaded ends
    QString pipe;             // pipe-to-thread fittings: the pipe id; otherwise empty
    double ratedPressure = 0; // bar
};

struct SealingType
{
    QString id, name, description;
};

enum class PipeJoining : std::uint8_t { Welded, Compression, AxialSleeve };

struct PipeType
{
    QString id, name, description;
    double outerDiameter = 0, wall = 0; // mm
    PipeJoining joining = PipeJoining::Welded;
    double ratedPressure = 0;           // bar
};

struct PaletteEntry
{
    QString part, fixture; // exactly one is set
    QString purpose;
};

struct PaletteGroup
{
    QString name;
    QList<PaletteEntry> entries;
};

struct Catalog
{
    QList<PartType> parts;
    QList<FixtureType> fixtures;
    QList<FittingType> fittings;
    QList<SealingType> sealings;
    QList<PipeType> pipes;
    QList<PaletteGroup> palette;
    [[nodiscard]] const PartType *part(QStringView id) const;       // nullptr if absent
    [[nodiscard]] const FixtureType *fixture(QStringView id) const; // nullptr if absent
};

struct CatalogSources
{
    QByteArray parts, fixtures, connections, palette, products;
};

struct CatalogLoad
{
    Catalog catalog;
    QStringList errors;
};

CatalogLoad loadCatalog(const CatalogSources &sources);
CatalogSources embeddedCatalogSources(); // :/catalog/*.json
// Loaded on first use; a broken embedded catalog is a build defect: qFatal with every error.
const Catalog &embeddedCatalog();
```

- JSON shapes (fields not listed are rejected only where a rule below says so):
  - `parts.json` → `parts`: `id`, `name`, `description`, `picture`, `width`,
    `height`, optional `directional`, `ratedPressure`, `loss`, `scale`, and
    `ports`: `name`, `x`, `y`, `thread`, `gender`, optional `nut`, `separable`.
  - `fixtures.json` → `fixtures`: `id`, `name`, `description`, `picture`,
    `width`, `height`, `flow`, `minPressure`, `ports` as above.
  - `connections.json` → `fittings` (`id`, `name`, `description`,
    `ratedPressure`, `ends`: `thread`, `gender`, optional `nut`, `separable`;
    optional `pipe`), `sealings` (`id`, `name`, `description`), `pipes`
    (`id`, `name`, `description`, `outerDiameter`, `wall`, `joining`:
    `"welded"`, `"compression"` or `"axial-sleeve"`, `ratedPressure`).
  - `palette.json` → `groups`: `name`, `entries`: `part` or `fixture`,
    `purpose`.

- [ ] **Step 1: Write the failing tests**

  In `tst_catalog.cpp`, a helper builds `CatalogSources` from inline JSON (one
  valid part with `in`/`out`, one fixture, one fitting, sealing and pipe, one
  palette group with one part and one fixture entry; `products` empty with
  `"brands": [], "series": []`). Tests:
  - `loadsValidCatalog`: no errors; every field read back, including a port's
    `EndSpec` (`nut`, `separable`), `directional`, `scale`, an absent
    `ratedPressure` as `std::nullopt`, `PipeJoining::AxialSleeve`, the palette
    entry's `part`/`fixture`/`purpose`; `catalog.part(u"x")` and
    `catalog.fixture(u"y")` find them and return `nullptr` for unknown ids.
  - `rejectsInvalidCatalog_data` / `rejectsInvalidCatalog`: each row edits the
    valid JSON once and expects one error containing the given text:
    `not JSON` → "parts.json"; `schemaVersion 2` → "unsupported schema
    version"; `duplicate id` (two parts) → "duplicate id"; **`duplicate id
    across kinds`** (a fitting with a part's id) → "duplicate id"; `missing
    name`, `missing description`, `missing picture`; `zero width`; `port
    outside picture` (x > width); `unknown thread` (`"1"`); `unknown gender`;
    `duplicate port`; `directional without out`; `rating not positive` (0);
    `negative loss`; `scale not positive`; `fixture flow zero`; `fixture
    minPressure zero`; `fixture without cold`; `pipe wall too thick` (wall ≥
    outerDiameter / 2); `unknown joining`; `fitting without ends`; `fitting
    unknown pipe`; `palette unknown part`; `palette entry with both part and
    fixture`; `palette entry without purpose`; `palette group without name`;
    `palette entry twice`.
  - `embeddedCatalogLoadsWithoutErrors`: `loadCatalog(embeddedCatalogSources())`
    has no errors.

- [ ] **Step 2: Run the tests to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: `tst_catalog` compiles against a stub `loadCatalog` that returns
  an empty `CatalogLoad`, and fails on the assertions of `loadsValidCatalog`
  and `rejectsInvalidCatalog`.

- [ ] **Step 3: Implement the loader in `src/core/catalog.cpp`**

  Port `parseFile`, `checkUnique` and `requireText` from Electricity; one
  `load<Kind>` per array; one `QSet<QString>` of ids shared by every kind.
  Parse `products.json` for its schema version only (Task 4 reads it).
  `embeddedCatalog()` as in Electricity.

- [ ] **Step 4: Run the tests to see them pass**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Write ADR 0013 (component catalog)**

  From `docs/adr/0000-template.md`: the five files and their shapes; one id
  space; parts drawn upright in millimetres with the orientation rules above;
  `port-<name>` element ids; gauges and plugs share pictures; palette entries
  as data; `QSvgRenderer`, plugins excluded; `qFatal` on a broken embedded
  catalog; the products rules (filled in by Task 4) and the default ratings
  and losses (filled in by Task 5). Rejected: catalog in code, files next to
  the executable, one picture per product. Add the index row.

- [ ] **Step 6: Commit**

  ```bash
  git add src/core tests/core/tst_catalog.cpp tests/CMakeLists.txt resources/catalog docs/adr
  git commit -m "F04: catalog loader for parts, fixtures, connections and palette; ADR 0013"
  ```

---

### Task 4: The catalog loader: products

**Files:**
- Modify: `src/core/catalog.h`, `src/core/catalog.cpp`, `tests/core/tst_catalog.cpp`,
  `docs/adr/0013-component-catalog.md`

**Interfaces:**
- Consumes: Task 3's `Catalog`, `loadCatalog`.
- Produces, added to `catalog.h`:

```cpp
struct Brand
{
    QString name;
    QStringList domains; // the maker's own sites, e.g. "valtec.ru"
};

struct ProductSource
{
    QString url; // https:// on one of the brand's domains or a subdomain of one
    QDate accessed;
};

struct Product
{
    QString brand, series, model, article;
    QString item;                        // a part, fitting, pipe or sealing id
    std::optional<double> ratedPressure; // bar, as its source states
    QList<ProductSource> sources;        // its series' sources
};
// Catalog gains: QList<Brand> brands; QList<Product> products;
```

- `products.json`: `brands` (`name`, `domains`), `series` (`brand`,
  `series`, `sources`: `url`, `accessed` as `YYYY-MM-DD`; `products`:
  `model`, `article`, `item`, optional `ratedPressure`).

- [ ] **Step 1: Write the failing tests**
  - `loadsProducts`: one brand, one series with two sources and two products
    (a part with a rating, a sealing without); every field read back.
  - `acceptsSubdomainOfBrandDomain`: a source `https://www.valtec.ru/x` for a
    brand with domain `valtec.ru` loads without errors.
  - `rejectsInvalidProducts_data` / `rejectsInvalidProducts`, one error each:
    `unknown brand`; `brand without domains`; `duplicate brand`; `series
    without sources`; `http source` → "https://"; `look-alike domain`
    (`https://notvaltec.ru/x`) → "not on"; `suffix domain`
    (`https://valtec.ru.example.com/x`) → "not on"; `shop`
    (`https://market.yandex.ru/x`) → "not on"; `bad date` (`2026-13-01`);
    `missing model`; `duplicate product` (same brand and model); `unknown
    item`; `item is a fixture` → "unknown item"; `missing rating` (part with
    a rating, product without); `rating on sealing`; `rating not positive`.

- [ ] **Step 2: Run the tests to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: FAIL on `loadsProducts` and the rejection rows.

- [ ] **Step 3: Implement `loadProducts` in `catalog.cpp`**

  Products load last, after every item kind. A host matches a domain when it
  equals it or ends with `"." + domain` (use `QUrl::host()`).

- [ ] **Step 4: Run the tests to see them pass**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Add the products rules to ADR 0013 and commit**

  ```bash
  git add src/core tests/core/tst_catalog.cpp docs/adr/0013-component-catalog.md
  git commit -m "F04: products with verified sources on the maker's own domain"
  ```

---

### Task 5: Parts: data, pictures and the renderer

Needs Task 2's forms table.

**Files:**
- Modify: `resources/catalog/parts.json`
- Create: `resources/svg/parts/*.svg` (19 files)
- Create: `src/core/catalogstrings.h`, `src/core/catalogstrings.cpp` (from Electricity)
- Create: `src/app/svgpixmap.h`, `src/app/svgpixmap.cpp` (from Electricity, trimmed)
- Create: `tests/gui/tst_catalogart.cpp` (from Electricity)
- Modify: `CMakeLists.txt` (`Svg`), `src/app/CMakeLists.txt` (`Qt6::Svg`,
  `qt_add_resources(hydrobench_lib "pictures" PREFIX "/" BASE resources …)`),
  `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`
  (`add_gui_test(tst_catalogart gui/tst_catalogart.cpp gui/testsettings.cpp)`),
  `tests/core/tst_catalog.cpp`, `translations/hydrobench_{ru,kk}.ts`,
  `docs/adr/0013-component-catalog.md` (ratings, losses, gaps)

**Interfaces:**
- Consumes: Task 3's `PartType`, `embeddedCatalog()`.
- Produces:

```cpp
// src/core/catalogstrings.h
// Every catalog text shown to the user, translated in context "Catalog".
QStringList catalogTranslationSources();

// src/app/svgpixmap.h
QString partPicturePath(const QString &picture);    // ":/svg/parts/" + picture
QString fixturePicturePath(const QString &picture); // ":/svg/fixtures/" + picture
// The SVG at `height` logical pixels, keeping its aspect ratio, on transparency; null if the
// file is missing or invalid.
QPixmap svgPixmap(const QString &path, int height, qreal devicePixelRatio = 1.0);
// One renderer per path, created on first use and kept for the process.
QSvgRenderer &svgRenderer(const QString &path);
```

- **The parts** (default forms; Task 2 may change a form, and then this table
  and the tests change together with the reason in ADR 0013). F = female,
  M = male; ports in this order:

  | id | Name | Picture | Ports | Other |
  |---|---|---|---|---|
  | `ball-valve` | Ball valve | `ball-valve.svg` | in ½F, out ½M | |
  | `ball-valve-union` | Ball valve with union | `ball-valve-union.svg` | in ½F, out ½M separable | |
  | `check-valve` | Check valve | `check-valve.svg` | in ½F, out ½F | directional |
  | `y-strainer` | Y-strainer | `y-strainer.svg` | in ½F, out ½F | directional |
  | `meter` | Water meter | `meter.svg` | in ¾M, out ¾M | directional; height 110 |
  | `meter-spacer` | Meter spacer | `meter-spacer.svg` | in ¾M, out ¾M | height 110 |
  | `reducer` | Pressure reducer | `reducer.svg` | in ½F, out ½F, side ¼F | directional |
  | `gauge-6`, `gauge-10`, `gauge-16` | Pressure gauge 0–6 bar (0–10, 0–16) | `gauge.svg` | in ¼M | scale 6/10/16; no rating |
  | `arrestor` | Water-hammer arrestor | `arrestor.svg` | in ½M | |
  | `tee` | Tee | `tee.svg` | in ½F, out ½F, side ½F | |
  | `manifold-2`, `-3`, `-4` | Manifold, 2 (3, 4) outlets | `manifold-2.svg` (…) | in ¾F, out ¾M, outlet-1…N ½M | |
  | `manifold-cap` | Manifold cap | `manifold-cap.svg` | in ¾F | |
  | `air-vent` | Air vent | `air-vent.svg` | in ½M | Task 2: the market sells ½″ male vents (ADR 0013) |
  | `plug-1-2`, `plug-1-4` | Plug ½″ (¼″) | `plug.svg` | in ½M (¼M) | |
  | `motorized-valve` | Motorized valve | `motorized-valve.svg` | in ½F, out ½F | |
  | `leak-controller` | Leak controller | `leak-controller.svg` | none | no rating, loss 0 |
  | `floor-sensor` | Floor sensor | `floor-sensor.svg` | none | no rating, loss 0 |

  The three gauges share one picture with no text in it; in F04 the app shows
  the scale as text in the entry's name. Drawing it over the picture comes
  with the canvas (F05). The two plugs share a picture the same way; two plug
  sizes is the builder's call the design left open, one for a tee's ½″ branch
  and one for the reducer's ¼″ gauge port.

  **Ratings:** the lowest rating among the item's products in Task 2's draft
  (a conservative default); **losses:** a typical published ζ per device type.
  Both go in an ADR 0013 table with their sources. Side parts, gauges and
  plugs have loss 0.
- **Drawings:** to scale in millimetres; elements a later feature moves get
  ids: `handle` on the valves, `needle` on the gauge, `arrow` on directional
  parts.

- [ ] **Step 1: Write the failing tests**
  - In `tst_catalog`: `partsMatchSpec` checks every row of the table: ids in
    order, names, pictures, port names, threads, genders, `separable`,
    `directional`, `scale`, no rating on gauges, controller and sensor, a
    rating on every other part, meter and spacer heights 110.
    `partsFollowOrientation` checks the orientation rules of Global
    Constraints for every part. `catalogStringsAreRegisteredForTranslation`
    checks every part, fixture, fitting, sealing and pipe name and
    description, every palette purpose and group name is in
    `catalogTranslationSources()`.
  - In `tst_catalogart` (setup as Electricity's: `useTemporarySettings()`,
    `setupApplication`):
    - `everyPictureFollowsArtRules`: every distinct part picture exists, is a
      valid SVG, has the SPDX comment and none of the forbidden words, with
      `QTest::failOnWarning`.
    - `picturesMatchCatalog`: for every part, `viewBoxF() == QRectF({0, 0},
      size)`, and every port has an element `port-<name>` whose mapped bounds
      contain its position.
    - `rendersAtDevicePixelRatio`: `svgPixmap(partPicturePath("meter.svg"),
      44, 2.0)` has ratio 2.0 and height 88; a missing file gives a null pixmap.
    - `rendersEveryPictureAt32px`: every picture at 32 px is 32 high with an
      opaque pixel; screenshots `parts-32px-dark`, `parts-32px-light`,
      `parts-large-dark` (a row of all pictures on the theme's window colour).
    - **`everyPictureStandsOutOnBothThemes`:** each picture at 32 px, drawn on
      `Theme::darkPalette()` and `Theme::lightPalette()` window colours: at
      least 10 % of its opaque pixels differ from the background by ≥ 96 in
      `QColor::lightness()`.

- [ ] **Step 2: Run the tests to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R "tst_catalog|tst_catalogart" --output-on-failure`
  Expected: `partsMatchSpec` fails (no parts); `tst_catalogart` builds against
  stub `svgPixmap`/`svgRenderer` and fails (no pictures).

- [ ] **Step 3: Write the data, the pictures and the code**

  `parts.json` per the table; the 19 SVGs per Global Constraints; the
  `catalogstrings.cpp` list (`QT_TRANSLATE_NOOP("Catalog", …)`);
  `svgpixmap.cpp` ported, keeping only the four functions above.

- [ ] **Step 4: Translate**

  Run `cmake --build build --target update_translations`, translate every new
  `Catalog` entry in both `.ts` files (Kazakh wording to be reviewed by a
  native speaker later), and rebuild.

- [ ] **Step 5: Run the tests to see them pass, and look at the pictures**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: every test passes, `translations_complete` included. Open
  `build/screenshots/f04-parts-32px-dark.png`, `-light.png` and
  `-large-dark.png`: each part recognisable, outlines visible on both themes,
  no clipped drawing.

- [ ] **Step 6: Commit**

  ```bash
  git add CMakeLists.txt src resources tests translations docs/adr/0013-component-catalog.md
  git commit -m "F04: parts with their pictures; SVG rendering"
  ```

---

### Task 6: Fixtures: data and pictures

Needs Task 1's table.

**Files:**
- Modify: `resources/catalog/fixtures.json`, `src/core/catalogstrings.cpp`,
  `tests/core/tst_catalog.cpp`, `tests/gui/tst_catalogart.cpp`,
  `translations/hydrobench_{ru,kk}.ts`, `src/app/CMakeLists.txt` (pictures)
- Create: `resources/svg/fixtures/*.svg` (6 files)

**Interfaces:**
- Consumes: Task 3's `FixtureType`; Task 5's `fixturePicturePath`,
  `svgPixmap`; Task 1's values table.

- **The fixtures**, in order, all inlets ½F on the top edge:

  | id | Name | Picture | Ports |
  |---|---|---|---|
  | `kitchen-mixer` | Kitchen mixer | `kitchen-mixer.svg` | hot, cold |
  | `washbasin-mixer` | Washbasin mixer | `washbasin-mixer.svg` | hot, cold |
  | `bath-mixer` | Bath and shower mixer | `bath-mixer.svg` | hot, cold |
  | `toilet-cistern` | Toilet cistern | `toilet-cistern.svg` | cold |
  | `washing-machine` | Washing machine | `washing-machine.svg` | cold |
  | `dishwasher` | Dishwasher | `dishwasher.svg` | cold |

  `flow` and `minPressure` are ADR 0014's values. Fixtures are drawn at a size
  that reads next to the cabinet, not to scale.

- [ ] **Step 1: Write the failing tests**
  - `fixturesMatchSpec` (`tst_catalog`): ids, names, pictures in order;
    mixers have `hot` then `cold`, the others only `cold`; every inlet `"1/2"`
    female on the top edge; **a mixer's `hot` x is less than its `cold` x**;
    `flow` and `minPressure` equal ADR 0014's values (`qFuzzyCompare`).
  - `tst_catalogart`: extend the art-rule, view-box/port, 32 px and
    stands-out tests to fixture pictures; screenshots `fixtures-32px-dark`,
    `fixtures-32px-light`, `fixtures-large-dark`.

- [ ] **Step 2: Run the tests to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R "tst_catalog|tst_catalogart" --output-on-failure`
  Expected: FAIL on `fixturesMatchSpec` and the fixture picture checks.

- [ ] **Step 3: Write the data, pictures, strings and translations**

- [ ] **Step 4: Run the full suite and look at the pictures**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: PASS. Open the three `f04-fixtures-*.png`: each fixture
  recognisable at 32 px on both themes.

- [ ] **Step 5: Commit**

  ```bash
  git add resources src tests translations
  git commit -m "F04: fixtures with their pictures"
  ```

---

### Task 7: Fittings, sealing and pipes

Needs Task 1's pipe values and Task 2's forms table.

**Files:**
- Modify: `resources/catalog/connections.json`, `src/core/catalogstrings.cpp`,
  `tests/core/tst_catalog.cpp`, `translations/hydrobench_{ru,kk}.ts`

**Interfaces:**
- Consumes: Task 3's `FittingType`, `SealingType`, `PipeType`.

- **Fittings,** in order (ends in order):

  | id | Name | Ends | Pipe |
  |---|---|---|---|
  | `nipple` | Nipple | ½M, ½M | |
  | `union` | Union | ½F, ½M separable | |
  | `extension` | Extension | ½F, ½M | |
  | `adapter-3-4m-1-2f` | Adapter ¾″ M × ½″ F | ¾M, ½F | |
  | `adapter-3-4f-1-2m` | Adapter ¾″ F × ½″ M | ¾F, ½M | |
  | `bushing-1-2m-1-4f` | Bushing ½″ × ¼″ | ½M, ¼F | |
  | `elbow-3-4` | Elbow ¾″ | ¾F, ¾M | |
  | `nut-connector` | Meter nut connector | ¾F nut separable, ½M | |
  | `ppr-20-male`, `ppr-20-female` | PPR 20 × ½″ M (F) | ½M (½F) | `ppr-20` |
  | `mp-16-male`, `mp-16-female` | Metal-plastic 16 × ½″ M (F) | ½M (½F) | `mp-16` |
  | `pex-16-male`, `pex-16-female` | PEX 16 × ½″ M (F) | ½M (½F) | `pex-16` |

  A pipe-to-thread fitting's rating is its pipe's; the others take the lowest
  rating among their products in Task 2's draft.
- **Sealing,** in order: `flax-paste` Flax with paste, `sealing-thread`
  Sealing thread, `ptfe-tape` PTFE tape, `anaerobic-gel` Anaerobic gel,
  `gasket` Gasket.
- **Pipes,** in order: `ppr-20` PPR pipe 20 (welded), `mp-16` Metal-plastic
  pipe 16 (compression), `pex-16` PEX pipe 16 (axial sleeve); diameters,
  walls and ratings from ADR 0014.

- [ ] **Step 1: Write the failing test `connectionsMatchSpec`**

  Every row of the three tables: ids in order, names, ends (thread, gender,
  `nut`, `separable`), `pipe`, joining; pipe sizes and ratings equal
  ADR 0014's; each pipe-to-thread fitting's rating equals its pipe's.

- [ ] **Step 2: Run it to see it fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: FAIL on `connectionsMatchSpec`.

- [ ] **Step 3: Write the data, strings and translations**

- [ ] **Step 4: Run the full suite**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**

  ```bash
  git add resources src tests translations
  git commit -m "F04: fittings, sealing materials and pipes"
  ```

---

### Task 8: The palette (scenario test)

**Files:**
- Modify: `resources/catalog/palette.json`, `src/core/catalogstrings.cpp`,
  `src/app/mainwindow.cpp`, `src/app/CMakeLists.txt`,
  `translations/hydrobench_{ru,kk}.ts`, `tests/CMakeLists.txt`
  (`add_gui_test(tst_palette gui/tst_palette.cpp gui/testsettings.cpp gui/menuclicks.cpp)`)
- Create: `src/app/palettewidget.h`, `src/app/palettewidget.cpp` (from Electricity)
- Create: `tests/gui/tst_palette.cpp` (from Electricity)

**Interfaces:**
- Consumes: `embeddedCatalog()`, `PaletteGroup`, `PartType`, `FixtureType`;
  `partPicturePath`, `fixturePicturePath`, `svgPixmap`, `svgRenderer`;
  `clickMenuBarItem`, `clickMenuItem`, `openSubmenu`; `saveScreenshot`.
- Produces:

```cpp
// src/app/palettewidget.h
// The catalog's palette groups with their parts and fixtures; shown in the Components dock.
class PaletteWidget : public QTreeWidget
{
    Q_OBJECT
public:
    static constexpr int ItemIdRole = Qt::UserRole; // a part or fixture id
    explicit PaletteWidget(const Catalog &catalog, QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override; // LanguageChange → retranslate()

private:
    void retranslate();
    const Catalog &m_catalog;
};
```

- **The palette** (`palette.json`), groups and entries in this order:
  - Valves: `ball-valve`, `ball-valve-union`, `check-valve`
  - Filter and meter: `y-strainer`, `meter`, `meter-spacer`
  - Pressure: `reducer`, `gauge-6`, `gauge-10`, `gauge-16`, `arrestor`
  - Tees and manifolds: `tee`, `manifold-2`, `manifold-3`, `manifold-4`,
    `manifold-cap`, `air-vent`, `plug-1-2`, `plug-1-4`
  - Leak protection: `motorized-valve`, `leak-controller`, `floor-sensor`
  - Fixtures: `kitchen-mixer`, `washbasin-mixer`, `bath-mixer`,
    `toilet-cistern`, `washing-machine`, `dishwasher`

  `ball-valve`'s purpose is `shuts off the line`; the builder writes the
  rest, each short enough to fit.
- **A row:** the item's picture centred in a 40 × 44 cell (a wider picture
  shrinks to the cell's width, as Electricity's `iconCell`), text
  `"<name>\n<purpose>"`, tooltip `"<b><name></b><br><description>"`, both
  translated through `QCoreApplication::translate("Catalog", …)`. Groups are
  bold, expanded, not collapsible (`setItemsExpandable(false)`), no root
  decoration. Rows are enabled and not selectable; no drag (F05).
- **MainWindow:** the dock's widget is `new PaletteWidget(embeddedCatalog(), m_palette)`.

- [ ] **Step 1: Write the failing scenario test `tst_palette`**

  Setup as Electricity's (`useTemporarySettings()`, `Settings::saveLanguage(
  Language::English)`, `setupApplication`). Tests:
  - `showsGroupsAndEntriesWithTooltips`: a shown `MainWindow`;
    `paletteTree` has the six groups in order with their English names, each
    expanded, each with the entries above in order (`ItemIdRole`); every
    entry's text is `name + "\n" + purpose` from the catalog, its icon is not
    null and `actualSize(iconSize())` equals `QSize(40, 44)`; `ball-valve`'s
    text is `"Ball valve\nshuts off the line"`; its tooltip contains
    `"Ball valve"` and the part's description. Hovering it (mouse move and a
    `QHelpEvent`) shows `QToolTip` with that text. Screenshots `tooltip`,
    `palette-en-dark`, then scrolled to the last entry `palette-en-dark-end`.
  - `switchesLanguageAndTheme`: choosing Русский from the Language menu makes
    group 0 `Краны` and `ball-valve` `"Шаровой кран\nперекрывает линию"`, and
    every group name equals the table; Қазақша makes them `Крандар` and
    `"Шарлы кран\nжеліні жабады"`; screenshots `palette-ru-dark`,
    `palette-kk-dark`; then the light theme from Settings → Theme and
    screenshots `palette-kk-light`, `palette-ru-light`, `palette-en-light`;
    back to dark and English.
  - `textFitsInEveryLanguage`: in ru, kk and en, every line of every entry
    fits `visualItemRect(item).width() - iconSize().width() - 8` by
    `QFontMetrics::horizontalAdvance`.
  - `groupStaysExpandedOnDoubleClick`: as Electricity's.

- [ ] **Step 2: Run it to see it fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_palette --output-on-failure`
  Expected: compiles against a stub `PaletteWidget` with no items and fails
  on the group count.

- [ ] **Step 3: Write `palette.json`, `PaletteWidget`, the purposes and translations; wire `MainWindow`**

- [ ] **Step 4: Run the full suite and look at the screenshots**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: PASS, `tst_mainwindow` and `tst_preferences` included. Open every
  `f04-palette-*.png` and `f04-tooltip.png`: groups and rows readable in each
  language and theme, pictures crisp, no text cut off.

- [ ] **Step 5: Commit**

  ```bash
  git add resources src tests translations
  git commit -m "F04: palette of parts and fixtures in the Components dock"
  ```

---

### Task 9: Products data

Needs Task 2's draft and Tasks 5–7's final items.

**Files:**
- Modify: `resources/catalog/products.json`, `tests/core/tst_catalog.cpp`,
  `docs/adr/0013-component-catalog.md` (gaps and product count)

**Interfaces:**
- Consumes: Task 4's `Brand`, `Product`; Task 2's draft, forms and gaps.

- [ ] **Step 1: Write the failing tests**
  - `valtecCoversTheUnit`: Valtec has a product for each of `ball-valve`,
    `check-valve`, `y-strainer`, `meter`, `reducer`, `gauge-10`, `arrestor`,
    `tee`, `manifold-3`, `nipple`, `mp-16`.
  - `leakProtectionBrandsCoverTheKit`: Neptun, Gidrolock and Аквасторож each
    have products for `motorized-valve`, `leak-controller` and `floor-sensor`.
  - `sealingHasProducts`: `flax-paste`, `sealing-thread` and `anaerobic-gel`
    each have a product.
  - `premiumPicksArePresentOrRecorded`: for Resideo D04FM, Caleffi 5330,
    Caleffi 525 and Itap Europa, either a product whose model contains that
    name exists, or ADR 0013's gaps section names it (read the ADR file from
    `QT_TESTCASE_SOURCEDIR "/../docs/adr/0013-component-catalog.md"`).

- [ ] **Step 2: Run them to see them fail**

  Run: `cmake --build build && ctest --test-dir build -R tst_catalog --output-on-failure`
  Expected: FAIL on all four (`products.json` is empty).

- [ ] **Step 3: Move the verified draft into `products.json`**

  Spot-check five products by opening their sources again. If a test in
  Step 1 cannot pass because a product could not be verified, stop and report
  it; do not change the test.

- [ ] **Step 4: Record gaps and the count in ADR 0013; run the full suite**

  Run: `cmake --build build && ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**

  ```bash
  git add resources/catalog/products.json tests/core/tst_catalog.cpp docs/adr/0013-component-catalog.md
  git commit -m "F04: products from Valtec, Stout, premium and leak-protection brands"
  ```

---

### Task 10: Acceptance on the real binary

**Files:**
- Modify: `docs/roadmap.md` (F04 status ☑; design and plan links under F04)

**Interfaces:**
- Consumes: everything above; `scripts/build_linux_executable.sh`,
  `scripts/quality_gates.sh`.

- [ ] **Step 1: Build the shipped binary and run the release suite**

  Run: `scripts/build_linux_executable.sh && ctest --test-dir build-release --output-on-failure`
  Expected: `Created dist/hydrobench-linux-x86_64`, the dependency check
  passes (Qt Svg adds no shared library), every test passes.

- [ ] **Step 2: Smoke the binary in Russian**

  With `S=/tmp/claude-1000/s/815726768602/scratchpad`, run:
  `cfg=$(mktemp -d -p $S) && mkdir $cfg/hydrobench && printf '[General]\nlanguage=ru\n' > $cfg/hydrobench/hydrobench.ini && XDG_CONFIG_HOME=$cfg xvfb-run -a -s "-screen 0 1600x900x24" sh -c './dist/hydrobench-linux-x86_64 & sleep 3; import -window root build/screenshots/app.png; kill $!'`

  Open the PNG. Expected: the dark window; the Components dock shows Краны,
  Фильтр и счётчик, Давление … with pictures.

- [ ] **Step 3: Run the quality gates, as CI does**

  Run: `CI=true scripts/quality_gates.sh`
  Expected: the last line is `All quality gates passed`.

- [ ] **Step 4: Mark F04 done and commit**

  Under F04 in `docs/roadmap.md`, add the design and plan links as F03 has
  them, and set F04 to ☑.
  ```bash
  git add docs/roadmap.md
  git commit -m "F04: mark F04 done"
  ```
