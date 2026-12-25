# 0039. Release: licenses, icon, draft release

- **Status:** Accepted
- **Date:** 2026-12-25

## Context

F20 ([design](../superpowers/specs/2026-12-25-f20-release-design.md),
[plan](../superpowers/plans/2026-12-25-f20-release.md)) makes the first public
download: one file from a GitHub release that meets every license obligation
inside itself. The static binary owes the app's GPL, Qt's LGPL with Qt's
source, the embedded font's license, the notices of the third-party code inside
Qt (PCRE2, HarfBuzz, zlib and more) and of the libraries linked on Linux
([ADR 0002](0002-license-gplv3.md), [ADR 0009](0009-build-ci-distribution.md)).

The release pieces are ported from Electricity
([ADR 0007](0007-porting-from-electricity.md)). HydroBench links the same Qt
modules and plugins and the same Linux libraries, built by the same
`build_qt.cmake`, so the notice texts carry over.

## Decision

### About

- Help → About HydroBench, after Tutorial, opens a modal dialog with two tabs.
  **About** shows the icon, the version from `appVersion()`, the GPL notice,
  the source link for the version's tag, Qt's version and copyright with the
  LGPL notice and Qt's source link, and the font's license. **Licenses** shows
  five embedded texts under `:/licenses/`: GPL v3 (`LICENSE`), LGPL v3, DejaVu
  Fonts License, third-party code in Qt, and the libraries linked on Linux
  with the GCC runtime and its Runtime Library Exception.
- The MSVC runtime is **not listed**: the GPL's system-library exception covers
  it and its terms ask for no notice.
- Only the dialog's own labels are translated. The license texts stay English.
- About is not a user action and doesn't pass the gate
  ([ADR 0018](0018-user-actions-and-the-gate.md)). It doesn't pause the
  simulation, like every other modal dialog.

### Notices checked against Qt's SBOM

`cmake/CheckQtNotices.cmake` reads the qtbase and qtsvg SBOMs of the installed
Qt and fails when a package of a linked module or plugin has no "(<package>)"
in `resources/licenses/qt-third-party.txt`, or when the SBOM, the qtbase SBOM
or every package is missing. CTest (label `licenses`) runs it against the
machine's Qt and against fixtures in `tests/notices/` that prove it fails.

### Icon and Windows resources

- `resources/svg/ui/app-icon.svg`: a white water drop above a short pipe with a
  ball valve's lever, on a tile in the accent blue `#2a82da`
  ([ADR 0012](0012-dark-theme-and-svg-art.md)). `appIcon()` renders it through
  `QSvgRenderer` and the app sets it as the window icon.
- **A third source folder under `src/`, `src/tools/`**, added to the layout of
  [ADR 0003](0003-toolchain.md): build-time tools, outside `hydrocore`
  ([ADR 0006](0006-core-and-app-layering.md)), linking Qt Gui and Svg, never
  linked into the app. `makeico` with its `icofile`
  library builds the Windows `.ico` from the same SVG at build time. No `.ico`
  is in git. The tool and its tests build and run on Linux too.
- `src/app/hydrobench.rc.in` holds the icon and the version resource, filled
  from `project(VERSION)`. A Windows CI step fails unless the `.exe`'s
  ProductVersion equals it.

### Releasing

- `scripts/release_notes.cmake` writes the notes from the project's version
  and Qt's, and fails when a given tag is not `v` + the version.
- The `release` job in `ci.yml` needs both build jobs and publishes the
  binaries they tested. A pushed `v*` tag makes a **draft** release the owner
  publishes. A manual run (`workflow_dispatch`), even on a tag, is a **dry
  run** that only uploads the notes. Only this job has `contents: write`.
- The README is English only.

### What this amends

ADR 0001 says accepted ADRs are never rewritten, so this ADR amends ADRs 0002,
0003 and 0009:
- ADR 0002: the About dialog it promised now exists. It states the app license
  and Qt's LGPL with the source link, shows the license texts and names the
  embedded font.
- ADR 0003: `src/tools/` joins the source layout, for build-time tools that
  link Qt Gui and Svg and are not linked into the app.
- ADR 0009: a version tag creates a draft release the owner publishes. A manual
  run is a dry run.

## Rejected alternatives

- **About with only the GPL, LGPL and DejaVu licenses** — static Qt contains
  third-party code whose licenses require their notice with every binary.
- **A committed `.ico`** — it drifts from the SVG unnoticed.
- **A separate release workflow** — it builds the binaries again, so the
  released files are not the tested ones.
- **A dark icon tile** — Electricity's vanished on the dark window.

## Consequences

- After a Qt upgrade or a new linked module, the notices and the check's list
  of linked targets are re-checked.
- The `.rc`, the `.exe` icon, the Windows notice coverage and the release job
  first run on the owner's push and tag.
- The binaries are unsigned; Windows warns on the first run and the README
  says how to run it anyway.
- The static Qt from `scripts/build_qt.cmake` is release-only with the static
  runtime, so on Windows the app is built with the `release` preset: a Debug
  (`/MTd`) build can't link it.
