# F20: release: About, licenses, packaging (design)

Date: 2026-12-25 · Roadmap: [F20](../../roadmap.md#f20-release-about-licenses-packaging).
Product design: [HydroBench](2026-12-04-hydrobench-design.md).
Builds on:
- [ADR 0002](../../adr/0002-license-gplv3.md): GPL-3.0-or-later with static
  LGPL Qt; the About dialog and the release notes are part of license
  compliance;
- [ADR 0004](../../adr/0004-dependencies.md): only static Qt and the
  embedded DejaVu Sans;
- [ADR 0009](../../adr/0009-build-ci-distribution.md): one static binary per
  OS, the allowed Linux libraries, "a version tag makes CI attach both
  binaries to a GitHub release";
- [ADR 0010](../../adr/0010-ci-qt-build-and-static-xcb.md): the cached CI Qt
  build and the static xcb-util libraries;
- [ADR 0011](../../adr/0011-internationalization.md): English source texts,
  ru/kk/en, the translation check;
- [ADR 0012](../../adr/0012-dark-theme-and-svg-art.md): the accent blue and
  the SVG art rules.

Ported from Electricity ([ADR 0007](../../adr/0007-porting-from-electricity.md)),
as the roadmap lists: `aboutdialog.*`, `src/tools/` (`makeico`, `icofile`),
`electricity.rc.in`, `cmake/CheckQtNotices.cmake`,
`scripts/release_notes.cmake`, `resources/licenses/`, `tests/notices/`,
`tst_about`, `tst_icofile`, and the CTest entries and the CI steps that go
with them.

## Intent

F20 is the last roadmap feature. Its purpose is the **first public
download**: a person in Kazakhstan gets one file from a GitHub release,
runs it, and every license obligation of that file is met inside it.

That needs:
- **Help → About**, which says what the program is and which version it is,
  and carries every notice the static binary owes (the app's GPL, Qt's LGPL
  with a link to Qt's source, the font's license, the third-party code
  inside Qt, the libraries linked on Linux);
- **an app icon**, so the window and the Windows `.exe` look like a product;
- **a Windows version resource**, so the `.exe`'s Properties show the name
  and version;
- **an English README** with what the app is, how to run it and how to build
  it;
- **a release job** that turns a version tag into a draft GitHub release
  with both binaries and release notes;
- **cleanup**: confirm that nothing refers to `electricity/`, so the owner
  can delete it; delete `sanitary_node.pdf`.

### Goals

- About opens from the Help menu at any time, the tutorial included, and
  changes nothing: not the project, not the tutorial's page, not the
  modified mark.
- Every Qt package that Qt's SBOM lists for a linked module or plugin has a
  notice, and a CTest check fails when one goes missing.
- The icon reads at 16 px on the dark and the light theme.
- A release tag that doesn't match `project(VERSION)` creates nothing.

### Non-goals

- Installers, AppImage, a Linux `.desktop` entry (ADR 0009: one file).
- Code signing. Windows shows "Windows protected your PC" on the first run;
  the README says how to run it anyway.
- License texts in Russian or Kazakh: the licenses are English legal texts.
  Only the dialog's own labels are translated.
- A README in Russian or Kazakh (Electricity's owner decision, carried over:
  English only).
- A version bump: the version stays **0.1.0**.
- Pushing the tag or publishing the release: the owner does both.

### Anti-goals

- A release whose binary carries third-party code without its notice.
- Released files that are not the ones CI tested.
- An icon or a `.ico` that drifts from the SVG.
- Anything in About that changes the tutorial or the project.

## The owner's choices (2026-12-25)

- **Icon A:** a white water drop above a short pipe with a ball-valve lever,
  on an accent-blue tile. Chosen over B (a plain drop: clearest at 16 px but
  says only "water", and is common) and C (a manifold with a blue and a red
  outlet: echoes the board but muddies at small sizes). At 16 px the lever
  may shrink to a speck; the drop and the pipe must stay readable. The
  owner reviews the icon at every size in the screenshot before it is final.
- **Port Electricity's release pieces as the roadmap lists them** (see
  Approaches).
- No objection to the first message's readings: About goes under Help after
  Tutorial; version 0.1.0; the release is a **draft** the owner publishes;
  `sanitary_node.pdf` is deleted at the end (it is not in git, so this is
  final); the `electricity/` line stays in `.gitignore` until the owner
  deletes the folder.

## Approaches

1. **Port Electricity's release pieces (chosen).** About with an About tab
   and a Licenses tab; the third-party notices stored in the repository and
   checked in CTest against the SBOM of the Qt the machine built; the `.ico`
   generated at build time from the same SVG as the window icon by a small
   build tool; the release job inside the existing `ci.yml`, publishing the
   artifacts the tests ran on, with release notes from a script that
   refuses a tag that doesn't match the version. HydroBench links the same
   Qt modules and plugins and the same Linux libraries as Electricity, built
   by the same `build_qt.cmake`, so the notice texts carry over as they are.
2. **About with only the three licenses the roadmap's About line names**
   (GPL, LGPL, DejaVu). Rejected: static Qt contains PCRE2, HarfBuzz, zlib,
   md4c and more, whose licenses require their notice with every binary. The
   release would not be compliant.
3. **A committed `.ico`, or a separate release workflow.** Rejected: a
   committed `.ico` drifts from the SVG unnoticed; a separate workflow
   builds the binaries again, so the released files are not the tested
   ones.

## The design

### About

- **Help menu:** a separator after Tutorial, then **About HydroBench**
  (`aboutAction`). The menu-bar order stays File, Edit, View, Settings,
  Language, Help.
- **The dialog** (`aboutDialog`, title "About HydroBench", modal, 720 × 480
  as in Electricity) has two tabs (`aboutTabs`) and a Close button
  (`aboutButtons`).
- **About tab:** the icon at 64 px (`aboutIcon`); "HydroBench 0.1.0" in
  bold, larger (`aboutVersion`, from `appVersion()`); then one rich-text
  label (`aboutText`) with links that open in the browser:
  - "Design and test an apartment's water unit" (translated);
  - "© 2026 the HydroBench contributors" (not translated);
  - "Free software under the GNU GPL v3 or later. It comes with ABSOLUTELY
    NO WARRANTY." (translated);
  - "Source code: https://github.com/wispwisp/HydroBench/tree/v0.1.0" (the
    tag of the running version);
  - "Uses Qt 6.12.0 under the GNU LGPL v3.", "Qt source code:
    https://download.qt.io/archive/qt/6.12/6.12.0/submodules/" (both from
    `qVersion()`), and "Qt: Copyright (C) The Qt Company Ltd. and other
    contributors." (not translated);
  - "Font: DejaVu Sans, DejaVu Fonts License".
- **Licenses tab:** a list (`licenseList`) of five entries on the left,
  the selected text read-only in a monospace font on the right
  (`licenseText`), the first selected on opening:
  1. GNU General Public License v3: `LICENSE`;
  2. GNU Lesser General Public License v3: `resources/licenses/LGPL-3.0.txt`;
  3. DejaVu Fonts License: `resources/fonts/LICENSE-DejaVu.txt`;
  4. Third-party code in Qt (translated): `resources/licenses/qt-third-party.txt`;
  5. Libraries linked on Linux (translated): `resources/licenses/linux-libraries.txt`,
     with the GCC runtime and its Runtime Library Exception.
  All five are embedded under `:/licenses/`. The MSVC runtime is not listed:
  the GPL's system-library exception covers it and its terms ask for no
  notice.
- **During the tutorial** About opens and closes like anywhere else. It is
  not a user action and doesn't pass through the gate; the tutorial's page,
  the project and the modified mark stay as they were.
  **Designer's call:** About doesn't pause the simulation. The simulation
  timer keeps running behind every modal dialog (Open, Print and the
  others), and About behaves the same; so the tutorial test opens About on
  a page that doesn't wait on simulated time.
- **Translations:** every label in ru and kk; the texts must fit the dialog
  in Kazakh (the widest). The Kazakh and Russian wording is provisional
  until the native review after F20.

### The icon

- `resources/svg/ui/app-icon.svg`, original, 256 × 256 viewBox, SPDX header
  and a comment saying what it shows, SVG Tiny 1.2 as ADR 0012 requires.
- **Icon A:** a rounded tile in the accent blue `#2a82da` (a light tile:
  Electricity's dark tile vanished on the dark window); a large white drop
  in the upper part; below it a short horizontal light pipe with a ball
  valve's lever on top. Few large shapes, so the drop and the pipe read at
  16 px.
- `appIcon()` renders it at 16, 24, 32, 48, 64, 128 and 256 px through
  `QSvgRenderer` (the icon-engine plugins stay excluded, ADR 0009), and the
  app sets it as the window icon at start-up.
- **Windows:** the `.ico` (16, 24, 32, 48, 64 and 256 px, each stored as
  PNG) is made at build time under `if(WIN32)` by `makeico`, a build tool
  in `src/tools/` with its `icofile` library (Qt Gui and Svg, outside
  `hydrocore`, ADR 0006). No `.ico` in git. The tool and its tests build and
  run on Linux too.

### The Windows version resource

`src/app/hydrobench.rc.in`, configured from `project(VERSION)`: the icon,
FileVersion and ProductVersion 0.1.0, CompanyName "the HydroBench
contributors", FileDescription "HydroBench: design and test an apartment's
water unit", LegalCopyright "© 2026 the HydroBench contributors",
OriginalFilename `hydrobench.exe`, ProductName "HydroBench". A Windows CI
step, "Check version resource", fails unless the built `.exe`'s
ProductVersion equals `project(VERSION)`.

### The notices and their check

- `resources/licenses/qt-third-party.txt` and `linux-libraries.txt` come
  over from Electricity after reading them; each section names the code,
  its version and its SBOM package or Ubuntu package, then its copyright and
  license. `LGPL-3.0.txt` is the FSF text.
- `cmake/CheckQtNotices.cmake` reads the qtbase and qtsvg SBOMs and fails if
  a package of a linked target has no "(<package>)" in the notices file, or
  if the SBOM, the qtbase SBOM or every package is missing. The linked
  targets are checked against HydroBench's release link line before the
  list is ported.
- CTest runs it against the installed Qt's SBOM (`<Qt prefix>/sbom`, present
  in the container and in CI) and against the fixtures in `tests/notices/`,
  which prove that it fails for a missing notice, a missing SBOM, a missing
  qtbase SBOM and an SBOM with no packages.

### Releasing

- `scripts/release_notes.cmake` reads the version from
  `project(hydrobench VERSION …)` and Qt's from `HYDROBENCH_QT_VERSION`,
  fails unless a given tag is `v` + the version, and writes the notes:
  the two files (`hydrobench-windows-x86_64.exe` for Windows 10/11 64-bit,
  `hydrobench-linux-x86_64` for Linux x86_64 with glibc 2.39 or newer, such
  as Ubuntu 24.04), the GPL with the source link for the tag, Qt 6.12.0 under
  the LGPL with the qtbase and qtsvg source tarballs, and the link to the
  `build_qt.cmake` that built Qt. CTest checks a matching tag, the dry run,
  another version's tag and a tag without `v`.
- **The `release` job** in `ci.yml` needs both build jobs, downloads only the
  `hydrobench-*` artifacts and:
  - on a pushed `v*` tag, writes the notes and creates a **draft** release
    with both binaries (`gh release create --draft --verify-tag`);
  - on a manual run (`workflow_dispatch`), even on a tag, is a **dry run**:
    it writes the notes and uploads them as an artifact, and creates
    nothing.
  Only this job gets `contents: write`. It adds
  `actions/download-artifact@v8` to the official actions CI uses.

### README

English, short: what HydroBench is (two or three sentences from the
product design); **Download and run** (the Releases page; on Windows, "More
info → Run anyway" past SmartScreen because the binary isn't signed; on
Linux, `chmod +x` and the glibc requirement); **Build** (requirements, the
static Qt from `scripts/build_qt.cmake`, `CMAKE_PREFIX_PATH`, the `dev` and
`release` presets, `ctest`, `scripts/build_linux_executable.sh`);
**License** (GPL-3.0-or-later, Qt under the LGPL).

### Cleanup

- **Electricity:** confirm with `git grep` that no code, build file or
  script refers to `electricity/`, and that the docs only name Electricity
  as history and link to ADR 0007, never into the folder. Report to the
  owner that the folder can be deleted. The `.gitignore` line stays until
  the owner deletes it.
  **Designer's call:** the earlier plans in `docs/superpowers/plans/` and the
  product design name paths such as `electricity/scripts/…` as plain text,
  never as links. They are left as the record of what was ported, and the
  report to the owner says so.
- **The reference PDF:** delete `sanitary_node.pdf` once the feature is
  done (gates green, screenshots checked), as the roadmap says, and drop
  its `.gitignore` line in the same commit.

### ADR

A new ADR **0039, Release: licenses, icon, draft release**, recording the
decisions above (the embedded texts, the notices checked against the SBOM,
the runtimes listed and not listed, the icon and its tile, the build-time
`.ico` and the version resource, the draft-release job and the dry run, the
English README) and its consequences (re-checking the notices after a Qt
upgrade or a new linked module; the `.rc`, the `.exe` icon, the Windows
notice coverage and the release job first run on the owner's push and tag;
unsigned binaries). The index notes that it amends 0002 (the About dialog
now exists) and 0009 (the release is a draft).

### Tests

- **`tst_about` (GUI, the scenario):** opens About through the Help menu
  with mouse clicks and checks the version, the links, the Qt copyright, all
  five license texts (by clicking each list entry), Close, opening during
  the tutorial, and Kazakh fitting. Screenshots: the About tab, the Licenses
  tab, the Kazakh About tab, and an icon sheet at 16, 24, 32, 48 and 256 px
  on the window colour.
- **`tst_icofile`** and the `makeico` CTest entries (rejects a missing SVG,
  writes the app icon, the output starts with an ICO header).
- **The notices checks** and **the release notes checks** above.
- **Smoke test:** the real binary under `xvfb-run`, About opened by hand
  with `xdotool`, a screenshot looked at.
- **The CI release dry run** happens when the owner runs the workflow by
  hand after pushing; it can't run in the container.

## Left to the builder

- The icon's exact shapes and the lever's colour, within "icon A" and the
  readability rules; the owner then judges the screenshot.
- Class and file layout, and how `tst_about` waits for the modal dialog.
- The Kazakh and Russian wording of the new labels.
- Whether the roadmap's "Porting from Electricity" paragraph needs a line
  saying the port is finished.
