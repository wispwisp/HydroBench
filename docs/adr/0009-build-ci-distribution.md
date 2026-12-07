# 0009. Build, CI and distribution of the static binary

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

The product is one statically linked executable for Windows and Linux. The
container is Linux only, so Windows builds need a Windows machine in CI.

## Decision

- **Presets:** `dev` builds in `build/`, `asan` in `build-asan/` and
  `release` in `build-release/`. The app executable goes to the root of the
  build directory, so `./build/hydrobench` works.
- **Linux release binary:** static Qt, with `-static-libstdc++
  -static-libgcc`. The Wayland helper, image format, icon engine and EglFS
  plugins are left out. The only runtime libraries allowed are glibc,
  libGL/libEGL, X11/xcb, xkbcommon, fontconfig and freetype. There is no
  `libQt*`, `libstdc++`, `libgcc_s` or `libwayland-*`.
  From F02 the xcb-util libraries are linked statically (roadmap F02), and the
  allowed list names each libxcb library the binary needs rather than a
  `libxcb*` pattern.
- **Windows:** MSVC 2022, static Qt with the static runtime, one `.exe` with
  no DLLs beyond the OS.
- **CI (F02):** GitHub Actions on Linux and Windows, with a cached static Qt
  build, the `release` preset and the full CTest suite.
- **Releases (F20):** a version tag makes CI attach both binaries to a GitHub
  release.

## Rejected alternatives

- **Installers or AppImage** — the product is a single executable.
- **Cross-compiling Windows from Linux** — MSVC is the Windows baseline, and
  a native runner avoids cross-toolchain problems.
- **A fully static Linux binary** — GL and X11 cannot be linked statically.

## Consequences

- The first Qt build in CI is long. Later runs use the cache.
- Windows problems show up only in CI.
