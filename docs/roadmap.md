# Roadmap

Features are implemented **one per session, in this order**.

**Every session:**

- Start by reading `docs/adr/README.md` and the ADRs the feature lists.
- Write the feature's design and plan.
- Work red/green TDD.
- End only when:
  - the feature's scenario test and the full suite pass;
  - the quality gates are green;
  - the screenshots have been inspected.
- New architectural decisions get an ADR in the same session.

Product design:
[docs/superpowers/specs/2026-12-04-hydrobench-design.md](superpowers/specs/2026-12-04-hydrobench-design.md).

**Porting from Electricity.** The reference app lives in `electricity/`,
which git ignores, until F20. Each feature ports the pieces named under
**Ports** and adapts them:

- rename them;
- drop what water doesn't need;
- keep them simple;
- never copy a file in whole without reading what it does.

Ported code goes in test first: the ported test compiles against an empty
stub and fails on its assertion before the code comes over. HydroBench's
ADRs and docs stand on their own and never link into `electricity/`.

Status legend: ☐ not started · ◐ in progress · ☑ done

| # | Feature | Status |
|---|---------|--------|
| F01 | Project skeleton, test infrastructure, dark main window | ☑ |
| F02 | CI for Linux and Windows | ☑ |
| F03 | Languages and settings | ☑ |
| F04 | Catalog and pictures | ☑ |
| F05 | Cabinet editor: lines and parts | ☑ |
| F05a | Editor: open questions from F05 (brainstorm) | ☑ |
| F06 | Joints: fittings and sealing | ☑ |
| F07 | Pipes and fixtures | ☑ |
| F08 | Live simulation: pressure and flow | ☑ |
| F09 | Leaks and leak protection | ☑ |
| F10 | Project files | ☑ |
| F11 | Riser pressure events, water hammer, strainer clogging | ☑ |
| F12 | Pressure test | ☑ |
| F13 | Tutorial: the apartment water unit | ☑ |
| F14 | Engineering values | ☑ |
| F15 | Reading the results | ☑ |
| F16 | Parts list | ☑ |
| F17 | Cabinet printout | ☑ |
| F18 | Unit schematic | ☑ |
| F19 | Catalog extension | ☑ |
| F20 | Release: About, licenses, packaging | ☑ |

---

## F01. Project skeleton, test infrastructure, dark main window

Plan, ready to execute: [docs/superpowers/plans/2026-12-04-f01-project-skeleton.md](superpowers/plans/2026-12-04-f01-project-skeleton.md).

**Goal:** an empty, dark main window built as a static binary, with every
test layer and quality gate working.

- **CMake project:** `hydrocore` (Qt Core only, no GUI), `hydrobench_lib` and
  `hydrobench`; `cmake/QtVersion.cmake` pinning Qt 6.12.x; `CMakePresets.json`
  with `dev`, `asan` and `release`; `-Wshadow` and warnings as errors on every
  compiler.
- **Main window:** an empty canvas (`QGraphicsView`), an empty palette dock
  and a status bar. Fusion style with the dark palette and the embedded
  DejaVu Sans.
- **Test infrastructure:** one trivial core test, and one GUI test with the
  offscreen plugin and the `saveScreenshot` helper.
- **Quality gates:** `scripts/quality_gates.sh`, where local clang-tidy checks
  what CI checks; `.clang-format`; `.clang-tidy`; SPDX headers.
- **Foundation ADRs**, written for HydroBench:
  - recording decisions;
  - license (GPLv3);
  - toolchain;
  - dependencies;
  - UI on Qt Widgets with Graphics View;
  - core and app layering;
  - porting from Electricity;
  - testing and quality gates;
  - build, CI and distribution.
- **Ports:** `CMakeLists.txt` files, `CMakePresets.json`, `cmake/QtVersion.cmake`,
  `scripts/quality_gates.sh`, `.clang-format`, `.clang-tidy`,
  `src/core/version.*`, `src/app/theme.*` (dark palette only),
  `appsetup.*`, `main.cpp`, the window shell from `mainwindow.*` (a plain
  `QGraphicsView`; `CanvasView` comes in F05), `tests/gui/screenshot.*`,
  `offscreen.json`, `tst_version`, `tst_mainwindow`, and the fonts.

**Scenario test:** launch the main window offscreen. Assert the window title
"HydroBench", the dark window colour, and that `canvasView` and
`paletteDock` exist. Screenshot `f01-main-window`.
**Done also when:** `ldd` on the release binary shows no Qt libraries, and
the Xvfb smoke screenshot shows the dark window.

## F02. CI for Linux and Windows

Design: [docs/superpowers/specs/2026-12-07-f02-ci-design.md](superpowers/specs/2026-12-07-f02-ci-design.md). Plan, ready to execute: [docs/superpowers/plans/2026-12-07-f02-ci.md](superpowers/plans/2026-12-07-f02-ci.md).

**Goal:** every push builds and tests on Linux and Windows and produces both
binaries.

- **Workflow:** GitHub Actions with cached static Qt builds, the release
  preset, CTest offscreen, artifacts and the Linux quality gates.
- **Linux build:** `scripts/build_linux_executable.sh` builds
  `dist/hydrobench-linux-x86_64`. It uses the static xcb-util libraries and a
  dependency allowlist.
- **Windows:** Electricity's notes on its Windows CI failures go into a
  HydroBench doc first, so they aren't rediscovered.
- **Push:** the user pushes and confirms the run. The session prepares the
  workflow and checks the Linux parts locally.
- **Ports:** `.github/workflows/ci.yml`, `scripts/build_qt.cmake`,
  `scripts/build_linux_executable.sh`,
  `check_linux_deps.sh`, `check_windows_deps.ps1`, `cmake/StaticXcbUtil.cmake`,
  `docs/windows-ci.md`.

**Done when:** both jobs are green on the user's push, and the Windows
artifact is a single `.exe` that depends only on system DLLs.

## F03. Languages and settings

Design: [docs/superpowers/specs/2026-12-07-f03-languages-settings-design.md](superpowers/specs/2026-12-07-f03-languages-settings-design.md). Plan: [docs/superpowers/plans/2026-12-07-f03-languages-settings.md](superpowers/plans/2026-12-07-f03-languages-settings.md).

**Goal:** the UI switches between Русский, Қазақша and English at runtime,
and the theme switches between dark and light. The choices persist.

- Translation build, the `retranslateUi` pattern, Language and Settings
  menus, a first-run language chooser, `QSettings` (INI), and the
  translation check that extracts strings first.
- ADRs: internationalization; dark theme and SVG art rules.
- **Ports:** `language.*`, `languagedialog.*`, `settings.*`, `qtstrings.cpp`,
  `cmake/CheckTranslations.cmake`, `tests/translations/`, `tst_preferences`.

**Scenario test:** pick Қазақша and assert that the menu texts change
without a restart. Pick the light theme. Restart the window and assert both
persisted. Screenshots per language.

## F04. Catalog and pictures

Design: [docs/superpowers/specs/2026-12-07-f04-catalog-and-pictures-design.md](superpowers/specs/2026-12-07-f04-catalog-and-pictures-design.md). Plan: [docs/superpowers/plans/2026-12-07-f04-catalog-and-pictures.md](superpowers/plans/2026-12-07-f04-catalog-and-pictures.md).

**Goal:** the catalog is loaded from embedded JSON, and the palette shows the
plumbing parts and fixtures with their pictures.

- **Part types:**
  - ball valve (plain, with union);
  - motorized valve;
  - Y-strainer;
  - meter (DN15, 110 mm);
  - spacer for the meter;
  - check valve;
  - pressure reducer with a gauge port;
  - gauges 0–6, 0–10 and 0–16 bar;
  - water-hammer arrestor;
  - tee;
  - manifold sections with 2, 3 and 4 outlets, each with valves;
  - manifold cap and air vent;
  - plug.
- **Fittings and sealing:** nipple, union, extension, ½″–¾″ adapters, and
  pipe-to-thread fittings for each pipe system. Sealing materials: flax and
  paste, sealing thread, PTFE tape, anaerobic gel, gaskets.
- **Pipes:** PPR 20, metal-plastic 16, PEX 16.
- **Fixtures:** kitchen mixer, washbasin mixer, bath/shower mixer, toilet
  cistern, washing machine, dishwasher.
- **Leak protection:** controller and floor sensor.
- **Each part's data:** thread size and gender at each end, flow direction,
  rated pressure, and a loss coefficient.
- **Products:** brands from the PDF (Valtec, Tim, Stout, Bugatti, Itap,
  Giacomini, Far, Caleffi, Resideo; Neptun, Gidrolock, Аквасторож), with only
  a verified `source` per product.
- **Reference data ADR:** pressures, fixture flows and minimum pressures,
  pipe dimensions, and the tutorial unit's composition. Check the values
  against СН РК 4.01-01-2011 and СП 30.13330 by web search, and record the
  sources. If a text can't be found, say so in the session report.
- **Pictures:** an original SVG for every part and fixture. The palette is
  grouped and translated.
- **Ports:** `catalog.*` (loader, validation, presets, products),
  `catalogstrings.*`, `svgpixmap.*`, `palettewidget.*`, `tst_catalog`,
  `tst_catalogart`, `tst_palette`, and the catalog schema ADR.

**Scenario test:** the palette shows the expected groups and parts, and a
hover tooltip shows the description. Screenshots of the palette and of every
SVG at 32 px, dark and light.

## F05. Cabinet editor: lines and parts

Design: [docs/superpowers/specs/2026-12-08-f05-cabinet-editor-design.md](superpowers/specs/2026-12-08-f05-cabinet-editor-design.md). Plan: [docs/superpowers/plans/2026-12-08-f05-cabinet-editor.md](superpowers/plans/2026-12-08-f05-cabinet-editor.md).

**Goal:** the user drags parts from the palette onto the cold and hot lines
of the cabinet, top to bottom. Parts can be moved, flipped and deleted, with
undo and redo.

- **New project:** the cabinet board with the cold and hot risers at the
  top, and empty lines below them.
- **Dropping onto a line inserts the part** between its neighbours. The
  parts below move down, and delete closes the gap. A line that would run
  past the board's bottom is refused with a hint.
- **Placing parts:**
  - side parts (gauge, arrestor, plug) go onto a tee or the reducer's port;
  - manifold sections join end to end at the bottom of a line;
  - a leak controller goes on the board;
  - sensors go on the floor.
- **Direction and selection:** "Flip" turns an arrowed part against the flow.
  Automatic designations, zoom, pan and fit. A compact properties panel
  shows the basics: the product's rating, and the reducer's set point.
- **The action gate:** `UserAction` in core and `ActionGate` in the app. Every
  edit asks the gate from this feature on, so the tutorial never needs
  retrofitting.
- **ADRs:** the plumbing model (lines, ports, parts, the model never refuses
  a wrong unit); undo/redo; placed parts and designations; palette drag and
  drop.
- **Ports:** `editorscene.*`, `canvasview.*`, `sceneitems.*`, `editcommands.*`,
  `actiongate.h`, `useraction.h`, `propertiespanel.*`, the `Project` patterns
  (ids never reused, placement checks), `tst_placing`, `tst_editing`,
  `tst_editcommands`, `tst_gate`.

**Scenario test:** drag a ball valve, a strainer, a meter and a check valve
onto the cold line. Assert their order and designations in the model. Drop a
reducer between the meter and the check valve and assert it is inserted
there. Flip the meter. Undo and redo. Delete. Screenshots at each step.

## F05a. Editor: open questions from F05 (brainstorm)

Design: [docs/superpowers/specs/2026-12-09-f05a-editor-questions-design.md](superpowers/specs/2026-12-09-f05a-editor-questions-design.md). Plan: [docs/superpowers/plans/2026-12-09-f05a-editor-questions.md](superpowers/plans/2026-12-09-f05a-editor-questions.md).

**Goal:** settle the questions F05's final review left to the owner, before
F06 builds on the editor. The session starts with a brainstorm. Whatever is
decided gets a short design and is built like any feature: red/green tests,
screenshots, and an ADR if the decision is architectural.

- **Leak controller and the hot manifold.** On an empty or short hot line,
  the hot manifold's cap or air vent can overlap the leak controller at
  (920, 70). The overlap goes away once line parts are added. Accept it, or
  move the controller, or keep the manifold clear of it?
- **Legibility of the default view.** Fit shows the board and the floor band,
  including the floor's ±300 mm overhang and the strip down to the floor. At
  the default 1280×800 window, parts are 10–30 px and designations about
  5–6 px. Keep this, or zoom the default view in?
- **Flip in Russian.** The pinned "Развернуть" usually reads as "expand" or
  "maximize" in Russian interfaces; "Перевернуть" is the usual word. Check
  the Kazakh "Кері бұру" too.
- **Native review of the ru and kk texts.** "Уставка" for the set point is
  jargon for non-experts; the catalog says "заданное давление". Have a native
  speaker review every F05 hint and panel text.
- **The preview while inserting.** The drop preview and a part being moved
  show where the part will land, but the parts below don't shift until the
  drop, so the preview overlaps the next part. Shift the neighbours during
  the drag, show an insertion marker instead, or keep it as it is?

## F06. Joints: fittings and sealing

Design: [docs/superpowers/specs/2026-12-10-f06-joints-design.md](superpowers/specs/2026-12-10-f06-joints-design.md). Plan: [docs/superpowers/plans/2026-12-10-f06-joints.md](superpowers/plans/2026-12-10-f06-joints.md).

**Goal:** every joint between neighbours on a line is visible and editable.
The app chooses a fitting that fits.

- **Automatic fitting:** a nipple between two female threads, an adapter
  between ½″ and ¾″, a straight thread by default. It starts with the correct
  sealing (owner): flax and paste on threads, a gasket under nuts.
- **What the user changes:** select a joint to change the fitting (nipple,
  union, extension) and the sealing of each of its seals. The choice is
  undoable.
- **Joint checks in core:** threads match; the sealing suits the joint
  (winding on thread-in-thread, a gasket under a union nut or a meter's nut
  connector).
- **The servicing check:** the properties panel says whether a line part can
  come out for service: not when it has no union and no nut connector on
  either side (owner, 2026-12-10: a check, no command).
- **Ports:** the properties panel patterns. The joint checks are new core
  code with unit tests.

**Scenario test:** build the cold line from a fixture. Select a joint
between two female-threaded parts and assert a nipple was inserted. Select
the joint above the meter and assert it is the meter's nut connector with a
gasket. Choose flax there and assert the core reports the joint as wrongly
sealed. Select the reducer, which sits between nipples, and assert it can't
come out for service. Change the joint below it to a union and assert it can.
Undo. Screenshots.

## F07. Pipes and fixtures

Design: [docs/superpowers/specs/2026-12-10-f07-pipes-and-fixtures-design.md](superpowers/specs/2026-12-10-f07-pipes-and-fixtures-design.md). Plan: [docs/superpowers/plans/2026-12-10-f07-pipes-and-fixtures.md](superpowers/plans/2026-12-10-f07-pipes-and-fixtures.md).

**Goal:** the user places fixture pictures below and around the cabinet and
runs pipes from manifold outlets to them.

- **Fixtures:** kitchen mixer, washbasin mixer, bath/shower mixer, toilet
  cistern, washing machine, dishwasher. Mixers have a cold and a hot inlet.
- **The pipe tool:**
  - click a manifold outlet, then a fixture inlet;
  - choose the system and diameter (PPR 20, metal-plastic 16, PEX 16);
  - the route is drawn automatically, coloured blue or red by the line;
  - the length is editable, with a default per fixture;
  - pipe-to-thread fittings are added at both ends.
- **Limits:** one pipe per outlet and per inlet; a third end is refused with
  a hint. Pipes follow moved fixtures. Deleting a fixture deletes its pipes.
- **ADR:** pipes, routes and fixtures.
- **Ports:** the wire tool, `wirerouter.*`, terminal highlighting, load items
  and outlines, `tst_wires`, `tst_wirerouter`, `tst_wiring`, `tst_loading`.

**Scenario test:** place a kitchen mixer and a washing machine. Run cold and
hot pipes to the mixer and a cold pipe to the machine. Assert the pipes,
systems and lengths in the model. Delete one and undo. Screenshots.

## F08. Live simulation: pressure and flow

Design: [docs/superpowers/specs/2026-12-11-f08-live-simulation-design.md](superpowers/specs/2026-12-11-f08-live-simulation-design.md). Plan: [docs/superpowers/plans/2026-12-11-f08-live-simulation.md](superpowers/plans/2026-12-11-f08-live-simulation.md).

**Goal:** the unit is live. Opening valves and fixtures changes the gauges,
the flows and the meters.

- **Core:** the hydraulic solver is an iteration on the nodal solver with
  quadratic losses. It handles:
  - the riser as a pressure source;
  - check valves;
  - the reducer;
  - fixtures as orifices;
  - mixers joining cold and hot while open.

  Pressures at the nodes and flows in the elements. Extensive unit tests
  cover series, parallel draws, a closed valve, a reversed check valve, a
  reducer above and below its set point, and backflow through a mixer.
- **App:**
  - click a valve handle to open or close it;
  - click a fixture to turn it on or off;
  - gauges show bar, fixtures show L/min, meters show litres;
  - flow arrows on the pipes, with a toggle;
  - a Simulation toolbar with the time controls (paused, ×1, ×10, ×60),
    because meters count with time.

  Each riser has its own pressure. Backflow is covered by core tests here and
  shown in the app in F11.
- **ADRs:** hydraulic simulation engine; live state beside the design.
- **Ports:** `nodalsolver.*`, the `Simulation` shape (state by id, not
  undoable, solve after every change, time stepping), the Simulation toolbar,
  `tst_nodalsolver`, `tst_simulation`, `tst_simulating`.

**Scenario test:** on the cold-line fixture with a mixer, open the inlet
valve. Assert the gauge before the reducer reads about 4 bar and the one
after reads 3 bar. Open the mixer, assert its flow, and run 60 s: the meter
counts the litres. Fit the meter backwards and assert it counts down.
Screenshots.

## F09. Leaks and leak protection

Design: [docs/superpowers/specs/2026-12-14-f09-leaks-and-leak-protection-design.md](superpowers/specs/2026-12-14-f09-leaks-and-leak-protection-design.md). Plan: [docs/superpowers/plans/2026-12-14-f09-leaks-and-leak-protection.md](superpowers/plans/2026-12-14-f09-leaks-and-leak-protection.md).

**Goal:** wrong joints and faults leak water. Sensors and the controller
close the motorized valves.

From F08: open ports already pour; F09 adds their puddle as for any leak.

- **Core:**
  - a wrongly sealed joint leaks once it is under pressure;
  - a part above its rated pressure leaks;
  - fixture faults: burst hose, drip;
  - litres pile up on the floor where each leak is;
  - a sensor gets wet when its place has water;
  - the controller closes every motorized valve after its drive time.
- **App:**
  - a fault menu on fixtures;
  - drops and a puddle where water leaks;
  - the litres on the floor;
  - the controller's alarm;
  - status bar events;
  - reset: dry the sensor, then open the valves from the controller.
- **ADR:** leaks, the leak controller and events.
- **Ports:** the protection and fault patterns (faults by id, the event
  queue, reset by click), the voltage relay state machine as the
  controller's, `tst_protection`, `tst_protecting`.

**Scenario test:**
- flax on a union joint leaks as soon as the inlet is open;
- a burst hose under the washing machine wets its sensor, and both motorized
  valves close;
- the floor's litres stop rising;
- reset brings the water back;
- without a sensor next to the machine, water keeps piling up.

Screenshots per case.

## F10. Project files

Design: [docs/superpowers/specs/2026-12-15-f10-project-files-design.md](superpowers/specs/2026-12-15-f10-project-files-design.md). Plan: [docs/superpowers/plans/2026-12-15-f10-project-files.md](superpowers/plans/2026-12-15-f10-project-files.md).

**Goal:** New, Open, Save, Save As, recent files and the unsaved-changes
prompt.

- Versioned JSON `.hydro` files that store the design only, with atomic saves
  and upgrade steps from version 1. Id counters are set past every id in the
  file. New and Open reset the live state.
- ADR: project file format.
- **Ports:** `projectfile.*`, `filesuffix.*`, the open/replace pattern, recent
  files, the unsaved prompt, `tst_projectfile`, `tst_files`.

**Scenario test:** build a small unit with joints, pipes and fixtures. Save
it to a temporary file, choose New, open it back, and assert the model is
equal. Modify it and close: the prompt is shown. A fixture-based upgrade test
scaffold for version 1.

## F11. Riser pressure events, water hammer, strainer clogging

Design: [docs/superpowers/specs/2026-12-15-f11-riser-events-water-hammer-clogging-design.md](superpowers/specs/2026-12-15-f11-riser-events-water-hammer-clogging-design.md). Plan: [docs/superpowers/plans/2026-12-15-f11-riser-events-water-hammer-clogging.md](superpowers/plans/2026-12-15-f11-riser-events-water-hammer-clogging.md).

**Goal:** show why the reducer, the check valve, the arrestor and the
strainer are there.

From F09: parts above their rating are damaged in the core and keep leaking;
F11's spike is what shows it in the app.

- **Risers toolbar:**
  - a readout of each riser's pressure;
  - a "Night pressure" button, raising both risers to 7.5 bar until clicked
    off (owner, 2026-12-15);
  - a "Pressure drop" button, lowering the cold riser to about 1.5 bar until
    clicked off (owner, 2026-12-15).
- **Pressure drop:** with no cold check valve and an open mixer, hot water
  flows back through the cold meter, which counts down, into the cold riser.
- **Night pressure:**
  - without a reducer the fixtures get the full riser pressure, and parts
    rated below it leak;
  - a 0–6 gauge sticks at the end of its scale.
- **Water hammer:**
  - closing a fast fixture (washing machine, lever mixer) makes a spike
    estimated from its flow;
  - an arrestor upstream on the line softens it;
  - parts rated below the spike start to leak.
- **Strainer clogging:**
  - the loss grows with the litres passed;
  - "Clean strainer" restores it;
  - without a strainer the meter's loss grows instead.
- **ADR:** riser pressure events, water hammer and clogging.
- **Ports:** the surge pattern.

**Scenario test:**
- Night pressure with the reducer: the gauge after the reducer stays at 3
  bar.
- A pressure drop with no cold check valve and the kitchen mixer open: hot
  water flows into the cold riser and the cold meter counts down.
- With the check valve back, there is no backflow.
- Night pressure without the reducer: the 0–6 gauge sticks.
- Closing the washing machine with an arrestor makes a small spike.
- Closing it without one makes a large spike, and a 10-bar part leaks (on
  metal-plastic pipe behind the reducer, where the numbers put it).
- After a run of time the strainer's loss rises, and cleaning it restores
  the flow.

Screenshots, ru and kk.

## F12. Pressure test

Design: [docs/superpowers/specs/2026-12-16-f12-pressure-test-design.md](superpowers/specs/2026-12-16-f12-pressure-test-design.md). Plan: [docs/superpowers/plans/2026-12-16-f12-pressure-test.md](superpowers/plans/2026-12-16-f12-pressure-test.md).

**Goal:** the PDF's test, in the app: prepare the unit, pump, hold and read
the needle.

- **Preparing:** "Pressure test" mode on a toolbar of its own after the
  Risers toolbar (owner-approved). Every check must be ticked before the
  first stroke (owner, 2026-12-16). The checks ask the user to:
  - swap the meter for a spacer;
  - take off or plug the gauges and the arrestor;
  - close the inlet valves;
  - plug the fixtures' outlets.
- **Pumping and holding:**
  - the hand pump attaches at a port the user picks: a tee port near the top
    or a manifold outlet;
  - the user pumps stroke by stroke, about a bar a click (owner, 2026-12-16);
  - one line per test; the other line is reported as untested (owner,
    2026-12-16);
  - the check valve and the reducer still act;
  - pump to 1.5× working pressure (9 bar by default);
  - the test reports which sections reached that pressure, for example
    "below the reducer: 3 bar";
  - hold for 30 simulated minutes at the test pressure, then at least 30 at
    working pressure (SP 40-102-2000, cl. 8.5);
  - plastic pipes stretch in the first minutes and need a top-up;
  - any leak lowers the needle.
- **The result:** pass or fail, with the leaking joints shown at the end.
  Parts rated below the test pressure are reported before pumping.
- **ADR:** pressure test.

**Scenario test:**
- A clean unit pumped from the top holds after a top-up and reports the part
  below the reducer at its set point.
- A unit with flax on a union joint fails, and that joint is shown, both
  above and below the reducer.
- Pumped from a manifold outlet, the parts above the check valve are
  reported as untested.
- Fixing the joint and testing again passes.
- Starting with the meter still fitted is refused with a hint.

Screenshots.

## F13. Tutorial: the apartment water unit

Design: [docs/superpowers/specs/2026-12-16-f13-tutorial-design.md](superpowers/specs/2026-12-16-f13-tutorial-design.md). Plan: [docs/superpowers/plans/2026-12-16-f13-tutorial.md](superpowers/plans/2026-12-16-f13-tutorial.md).

**Goal:** first run opens the language chooser, then the tutorial. It walks
a beginner through the apartment unit step by step and gives the feel for
building their own.

From F08: on the tutorial unit both gauges sit after the reducers and read
3 bar; "4 and 3 bar" needs a gauge before the reducer.

From F10: a file given at launch opens over the empty board; decide whether
the tutorial starts then.

**Proposed steps,** refined with the owner at the start of F13:

1. The cabinet, the risers, and where "your zone" starts.
2. The learner builds the cold line, part by part, with what each part does:
   1. ball valve;
   2. motorized valve;
   3. strainer, sump down;
   4. meter, arrow with the flow;
   5. check valve;
   6. reducer with its gauge;
   7. arrestor on a tee;
   8. manifold.
3. The joints: unions around the meter and reducer, so they can be removed.
   Flax and paste on threads, a gasket under union nuts.
4. The tutorial fills in the hot line with a short explanation, and leaves
   one wrong joint in it.
5. The learner runs the kitchen mixer's two pipes. The tutorial fills in the
   other fixtures.
6. The pressure test fails on the hidden wrong joint. The learner finds it,
   fixes it and passes.
7. Water on: the gauges read 4 and 3 bar. Open the mixer and watch the meter
   count. Several fixtures at once lower the flow.
8. Night pressure: the reducer holds.
9. Water hammer from the washing machine, with and without the arrestor.
10. A burst hose: the sensor closes the valves, then reset.
11. A cold pressure drop without the cold check valve: hot water flows into
    the cold riser and the meter counts down. Put it back.
12. Summary, the parts list (added in F16), save.

- **The engine:** steps as ordered lists of expected actions, used as the
  filter, the completion check and Next. References by designation. A step
  starts by replaying from an empty project. Progress is kept in
  `QSettings`. Help → Tutorial restarts it, and Skip ends it.
- **ADR:** tutorial engine and steps.
- **Ports:** `tutorial.*`, `ringoverlay.*`, `tutorialstrings.*`,
  `tutorialcontroller.*`, `tutorialpanel.*`, `tutorialtext.*`,
  `resources/tutorial/`, `tst_tutorial` (core and GUI).

**Scenario test** (`tst_tutorialwalk`): walk the whole tutorial by real
clicks and drags on its rings, asserting each step's completion. A
screenshot of every step in Russian, and spot checks in Kazakh and English.

## F14. Engineering values

Design: [docs/superpowers/specs/2026-12-18-f14-engineering-values-design.md](superpowers/specs/2026-12-18-f14-engineering-values-design.md). Plan: [docs/superpowers/plans/2026-12-18-f14-engineering-values.md](superpowers/plans/2026-12-18-f14-engineering-values.md).

**Goal:** the "Show engineering details" setting reveals every value that
changes the simulation's results.

- **The values:**
  - each riser's pressure by day and at night, and the cold one's during a
    drop;
  - a part's rated pressure and loss coefficient, and a manifold section's
    for its outlets;
  - a joint's rated pressure;
  - a pipe's inner diameter, friction factor and rated pressure (its length
    is a basic value);
  - a fixture's flow and minimum pressure;
  - the litres that clog a strainer's or a meter's mesh by 10%;
  - the share of a knock an arrestor lets through;
  - the closing time of a motorized valve, and of a fixture that shuts at
    once;
  - the test pressure, the working pressure and the hold time.
- **Behaviour:** edits are undoable and affect the simulation. Files move to
  version 2. Pipes and fittings break above their rating too, and a right
  click replaces what is broken.
- **ADR:** [0033](adr/0033-engineering-values.md), progressive disclosure and
  engineering values; [0032](adr/0032-pipes-and-fittings-break-and-replacing.md),
  breaking and replacing.
- **Ports:** the override pattern (unset means the catalog default), range
  checks in `Project`, `tst_engineeringvalues` (core) and `tst_engineering`
  (GUI).

**Scenario test** (`tst_engineering`): with the setting off, assert the
advanced fields are hidden. Turn it on and lengthen the kitchen pipe: the
mixer's flow drops. Lower the riser pressure below the toilet's minimum: the
cistern fills slowly. Undo, save and open, and assert every value is equal.
Screenshots of both states, in Russian and Kazakh.

## F15. Reading the results

Design: [docs/superpowers/specs/2026-12-21-f15-reading-the-results-design.md](superpowers/specs/2026-12-21-f15-reading-the-results-design.md). Plan: [docs/superpowers/plans/2026-12-21-f15-reading-the-results.md](superpowers/plans/2026-12-21-f15-reading-the-results.md).

**Goal:** the event log and the results table, for reading results closely.

- With "Show engineering details" on, a Results panel lies under the board,
  with two tabs:
  - **Table:** fixtures, then their pipes, then each line from the riser
    down, with both sides' pressures, the pressure lost, the limit, the flow
    and the state; weak, leaking and broken ones marked;
  - **Log:** the user's actions on the running unit, what the unit did and
    each problem's start and end, with the simulated time.
- A click on a row or a line selects its object. The panel can be closed;
  View → Results brings it back, and whether it is open is remembered.
- The log records while the panel is hidden, starts over on New, Open and
  each tutorial page, and has a Clear button.
- **ADR:** [0034](adr/0034-reading-the-results.md), reading the results; it
  amends [0025](adr/0025-leaks-leak-controller-and-events.md)'s "no log of
  past events".
- **Ports:** `simulationevent.h`, `simulationlog.cpp` and `results.*` in the
  core; `eventtext.*`, `objectlabel.*`, `eventlog.*`, `resultstext.*`,
  `resultstable.*` and `resultspanel.*` in the app; `tst_eventlog` and
  `tst_results` (core) and `tst_resultsgui` (GUI).

**Scenario test** (`tst_resultsgui::scenario`): details off hides the panel,
and details on shows it. Three fixtures switched on by clicks show the
dishwasher below its minimum pressure, marked, and the reducer losing more
than the dishwasher's pipe. The log lists the openings in the order clicked,
the weak fixture, the night pressure, and the burst hose's fault, leak, wet
sensor, alarm and shut valves, each at its own time. A click on a row or a
line selects the object. Closed, the panel stays closed after a restart.
Russian and Kazakh screenshots on both themes, with every fixture's state in
view. Clear and New empty the log.

## F16. Parts list

Design: [docs/superpowers/specs/2026-12-22-f16-parts-list-design.md](superpowers/specs/2026-12-22-f16-parts-list-design.md). Plan: [docs/superpowers/plans/2026-12-22-f16-parts-list.md](superpowers/plans/2026-12-22-f16-parts-list.md).

**Goal:** a parts list generated from the design, exported to PDF and CSV,
with no prices.

- **The rows:** parts, fittings with the joints' choices, sealing materials
  in packs, metres of pipe per system and diameter, and fixture hookups.
- **Export:** three brands for Plumbing, Leak protection and Sealing. CSV uses
  `;` and a BOM. PDF is A4.
- The tutorial's parts-list step is added.
- **ADR:** [0035](adr/0035-parts-list.md), the parts list; it amends
  [0013](adr/0013-component-catalog.md) (new catalog keys) and
  [0034](adr/0034-reading-the-results.md) (the bottom area).
- **Ports:** `partslist.*`, `partslistpanel.*`, `partslisttext.*`,
  `tst_partslist` (core and GUI).

**Scenario test:** open the parts list for the tutorial unit and assert the
rows and the pipe totals. Pick two brands. Delete a fixture and see the table
follow. Export CSV and PDF to a temporary folder and assert the content and
the A4 page. Screenshots in three languages.

## F17. Cabinet printout

Design: [docs/superpowers/specs/2026-12-23-f17-cabinet-printout-design.md](superpowers/specs/2026-12-23-f17-cabinet-printout-design.md). Plan: [docs/superpowers/plans/2026-12-23-f17-cabinet-printout.md](superpowers/plans/2026-12-23-f17-cabinet-printout.md).

**Goal:** export the cabinet picture to PNG and PDF with a title block, and
print it.

- **ADR:** [0036](adr/0036-cabinet-printout.md), the cabinet printout.
- **Ports:** `panelprint.*`, the print look of the scene, `tst_printout`.

**Scenario test:** the tutorial unit with fixtures exports a PNG (A4 at 200
dpi) and a PDF (A4) by the dialog. Print to a file writes a PDF. The canvas
stays as it was. A write into a missing folder shows an error box.
Screenshots in three languages.

## F18. Unit schematic

Design: [docs/superpowers/specs/2026-12-24-f18-unit-schematic-design.md](superpowers/specs/2026-12-24-f18-unit-schematic-design.md). Plan: [docs/superpowers/plans/2026-12-24-f18-unit-schematic.md](superpowers/plans/2026-12-24-f18-unit-schematic.md).

**Goal:** generate the unit's schematic from the design, show it, and export
it to PDF and PNG.

- **Core trace:** riser → chain → manifold → outlets → fixtures, for both
  lines.
- **Drawing:** in the app, with CIS-style plumbing symbols (ГОСТ 21.205 as a
  guide).
- **Warnings:**
  - a meter without a strainer before it;
  - no check valve after the meter;
  - a reversed part;
  - no reducer;
  - a fixture with no feed;
  - backflow possible through a mixer.
- **ADR:** [0037](adr/0037-unit-schematic.md), the unit schematic.
- **Ports:** `diagram.*`, `diagramdrawing.*`, `diagrampanel.*`,
  `diagramprint.*`, `diagramtext.*`, `tst_diagram` (GUI). `diagramwalk.*` was
  dropped: the lines are ordered lists, so there is nothing to walk.

**Scenario test:** the tutorial unit shows both chains and the fixtures with
no warnings. Removing the cold check valve shows its warning, and Ctrl+Z
clears it. A pipe deleted from a fixture shows "no feed". The PDF and PNG
export. Screenshots of the window and the page in three languages.

## F19. Catalog extension

Design: [docs/superpowers/specs/2026-12-24-f19-catalog-extension-design.md](superpowers/specs/2026-12-24-f19-catalog-extension-design.md). Plan: [docs/superpowers/plans/2026-12-24-f19-catalog-extension.md](superpowers/plans/2026-12-24-f19-catalog-extension.md).

**Goal:** more parts and products used in Kazakhstan.

- A piston reducer to compare with the diaphragm one. Strainers with a gauge
  and self-cleaning strainers. Meters with a pulse output. More manifold
  sizes, PPR 25 and metal-plastic 20, more fixtures (bidet, separate shower),
  more products from verified sources, and new SVGs.
- **Ports:** the catalog extension patterns and the More group.
- **ADR:** [0038](adr/0038-catalog-extension.md), the catalog extension.
- **Notes:**
  - The strainer with a gauge is the self-cleaning one: no maker of the
    catalog's brands sells a plain ½″ strainer with a gauge.
  - No new manifold sizes: the catalog already has every size sold in its
    form (¾″ body, ½″ outlets with ball valves: 2, 3 and 4 outlets).
  - The scenario's "sticks" is "no longer holds its setting": no maker
    describes a stuck piston; dirt on the seat makes the reducer a plain
    loss, so the pressure after it follows the riser's.
- **Status:** done. Six existing guard tests failed because of F19's
  additions and were updated with the owner's approval on 2026-12-25:
  `tst_catalogart::everyPictureFollowsArtRules`,
  `tst_piping::theToolbarHasThePipeTool`,
  `tst_engineeringvalues::extremeValuesStillSettle`,
  `tst_projectfile::valuesRoundTrip`,
  `tst_engineering::detailsOffShowsNothingNew` and
  `tst_resultsgui::everyKindHasACase`.

**Scenario test:** a piston reducer sticks after clogging where a diaphragm
one keeps its set point. A 20 mm metal-plastic pipe gives the far fixture
more flow than a 16 mm one.

## F20. Release: About, licenses, packaging

Design: [docs/superpowers/specs/2026-12-25-f20-release-design.md](superpowers/specs/2026-12-25-f20-release-design.md). Plan: [docs/superpowers/plans/2026-12-25-f20-release.md](superpowers/plans/2026-12-25-f20-release.md).

**Goal:** a releasable build.

- **About dialog:** version, the GPL notice, the Qt LGPL notice and source
  link, and the DejaVu license.
- **Packaging:** an app icon (original SVG), a Windows version resource, an
  English README with build instructions, and a release workflow on tags.
- **Removing Electricity:** confirm that nothing in the repo refers to
  `electricity/`, then tell the owner it can be deleted.
- **Removing the reference PDF:** delete `sanitary_node.pdf`, which git
  ignores, once every other feature is done (owner, 2026-12-07).
- **Ports:** `aboutdialog.*`, `src/tools/` (`makeico`), `electricity.rc.in`,
  `cmake/CheckQtNotices.cmake`, `scripts/release_notes.cmake`,
  `resources/licenses/`, `tests/notices/`, `tst_about`, `tst_icofile`.
- **ADR:** [0039](adr/0039-release-licenses-icon.md), release: licenses, icon,
  draft release.
- **Notes:**
  - About doesn't pause the simulation: the simulation timer runs behind every
    modal dialog, and About behaves the same.
  - The earlier plans and the product design still name `electricity/` paths as
    plain text, never as links: the record of what was ported.
- **Status:** done. Open for the owner:
  - the CI release dry run (run the workflow by hand, `workflow_dispatch`)
    after the push;
  - the Windows `.exe` icon and version resource, first seen in CI;
  - the Windows notice coverage: `qt_notices_cover_sbom` runs against the
    Windows Qt's SBOM in CI, and a red result there means adding a notice
    section to `resources/licenses/qt-third-party.txt`, not fixing code;
  - the icon, judged from `build/screenshots/about-icon-sizes-*.png`.

**Scenario test:** open About and assert the license texts and version are
present. Screenshot. A CI release dry run.

## After F20: native review of the texts

**Goal:** a native speaker reviews every Russian and Kazakh UI text, hint
and catalog text, after the roadmap closes (owner, 2026-12-09). F05a changed
only the two Russian words the F05 review named: "Перевернуть" for Flip and
"Заданное давление" for the set point.
