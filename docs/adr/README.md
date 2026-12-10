# Architecture decisions

Read this index before changing architecture. Add an ADR for every new
decision, and update the index in the same commit. The template is
[0000-template.md](0000-template.md).

| # | Decision | Summary | Status |
|---|----------|---------|--------|
| [0001](0001-record-architecture-decisions.md) | Record decisions as ADRs | Numbered files in `docs/adr/`, indexed here, superseded and never rewritten. | Accepted |
| [0002](0002-license-gplv3.md) | License | GPL-3.0-or-later, so static LGPL Qt stays compliant; SPDX headers. | Accepted |
| [0003](0003-toolchain.md) | Toolchain | C++20, Qt 6.12.0 static, CMake 3.22 and Ninja, strict warnings, source layout. | Accepted |
| [0004](0004-dependencies.md) | Dependencies | Only static Qt, each module with its feature; embedded DejaVu Sans. | Accepted |
| [0005](0005-ui-qt-widgets-graphics-view.md) | UI | Qt Widgets shell, cabinet editor on a `QGraphicsScene`. | Accepted |
| [0006](0006-core-and-app-layering.md) | Layering | `hydrocore` without GUI, `hydrobench_lib` for the UI, app depends on core. | Accepted |
| [0007](0007-porting-from-electricity.md) | Porting from Electricity | Port per feature, test first, read before writing, no links into `electricity/`. | Accepted |
| [0008](0008-testing-and-quality-gates.md) | Testing and quality gates | Qt Test, core and offscreen GUI layers, six gates. | Accepted |
| [0009](0009-build-ci-distribution.md) | Build, CI, distribution | Presets and build dirs, static release binary, allowed Linux libraries, CI and releases. | Accepted |
| [0010](0010-ci-qt-build-and-static-xcb.md) | CI: Qt build and static xcb-util | Cached static Qt built by `build_qt.cmake`, cache key from the script's hash, static xcb-util, dependency checks. | Accepted |
| [0011](0011-internationalization.md) | Internationalization | Qt Linguist, English source, ru/kk/en, runtime switch, translation check in CTest. | Accepted |
| [0012](0012-dark-theme-and-svg-art.md) | Dark theme and SVG art | Fusion with dark and light palettes, SVG art rules. | Accepted |
| [0013](0013-component-catalog.md) | Component catalog | Five embedded JSON files, one id space, upright pictures with `port-<name>` elements, palette as data. | Accepted; amended by [0021](0021-joints.md) and [0022](0022-pipes-and-fixtures.md) |
| [0014](0014-plumbing-reference-data.md) | Plumbing reference data | Pressures, fixture flows and minimums, pipe sizes checked against the norms, tutorial unit. | Accepted |
| [0015](0015-plumbing-model.md) | Plumbing model | Lines as ordered lists, spots, computed layout and `Board` constants, catalog `mount` and `setPoint`; the model refuses only what can't be built. | Accepted; amended by [0020](0020-editor-layout-and-live-preview.md) and [0022](0022-pipes-and-fixtures.md) |
| [0016](0016-placed-parts-and-designations.md) | Placed parts and designations | Ids `p<n>`, what a placed part stores, designations worked out in board order from the catalog prefix. | Accepted; amended by [0022](0022-pipes-and-fixtures.md) |
| [0017](0017-undo-and-redo.md) | Undo and redo | Commands for edits only, the scene follows `changed()`, commands capture what a cascade removes, plain texts, Redo on Ctrl+Shift+Z and Ctrl+Y, Delete as a canvas shortcut. | Accepted; amended by [0021](0021-joints.md) and [0022](0022-pipes-and-fixtures.md) |
| [0018](0018-user-actions-and-the-gate.md) | User actions and the gate | `UserAction` in core, `ActionGate` in the app, the `Editor` as the single path for edits, no gate means everything passes. | Accepted; amended by [0021](0021-joints.md) and [0022](0022-pipes-and-fixtures.md) |
| [0019](0019-palette-drag-and-drop.md) | Palette drag and drop | MIME type `application/x-hydrobench-part`, the palette starts the drag, fixtures don't drag until F07, a preview tinted where the part can't go, drops always accepted so the hint explains a refusal, headless tests send the drag events. | Accepted; amended by [0020](0020-editor-layout-and-live-preview.md) and [0022](0022-pipes-and-fixtures.md) |
| [0020](0020-editor-layout-and-live-preview.md) | Editor layout and the live preview | The preview draws the model's layout as it would be after the drop, from a scratch copy; `spotAt` reads the model; the floor 80 mm under the board and Fit without the overhang; labels 20 and 23; the hot manifold keeps a joint gap below the controller's place. | Accepted; amended by [0022](0022-pipes-and-fixtures.md) |
| [0021](0021-joints.md) | Joints | Joints worked out from the lines and keyed by their two sides; only the user's choices stored, dropped by the edits that end a joint and restored by their undo; the plain fitting search (nut connectors only on ¾″ male line ends, the elbow on the drop, catalog order breaks ties) and union or extension ways where they add no size-changing fitting; seals, the thread and sealing checks; the servicing rule; wrong sealing never shown before water; joints hidden during the drag preview; the coupling, the union's nut, the riser's ½″ male end. | Accepted |
| [0022](0022-pipes-and-fixtures.md) | Pipes and fixtures | Fixtures on the floor by x, nothing overlapping there, named not designated; the floor at 1240 and Fit framing the fixtures; pipes stored by their two ends, ended only by deleting them, their fixture or their section; colour by the outlet's line; routes computed after every change by the ported router, side by side as a target, never a reason to refuse; end fittings by rule; `pipeLength` as catalog data; new user actions and commands; MIME type `application/x-hydrobench-fixture`; the toolbar, 0.52 px per mm, labels 22 and 25. | Accepted |
