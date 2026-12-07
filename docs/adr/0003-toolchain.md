# 0003. Toolchain: C++20, Qt 6.12.0 static, CMake

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

HydroBench targets Windows 10/11 and Linux desktops as one statically linked
executable. Qt 6.12 is an LTS release and the last one that supports
Windows 10. C++20 is the newest standard that GCC 13 and MSVC 2022 both
support well.

## Decision

- **Language:** C++20 with `CMAKE_CXX_STANDARD_REQUIRED ON` and
  `CMAKE_CXX_EXTENSIONS OFF`. No C++20 modules, no C++23, no compiler
  extensions.
- **Qt:** exactly 6.12.0, built from source as a static library. The version
  is pinned in three places: the container, `cmake/QtVersion.cmake` (which
  fails configuration on any other version) and, from F02, the Qt build in
  CI. A patch bump changes all three in one commit. A new minor version needs
  an ADR, because it drops Windows 10.
- **Build system:** CMake 3.22 or newer, with the Ninja generator.
- **Compilers:** GCC 13 or newer on Linux, MSVC 2022 on Windows. Clang is
  used for tooling only.
- **Warnings** on project targets only: `-Wall -Wextra -Wpedantic -Wshadow
  -Werror` on GCC and Clang, `/W4 /WX /permissive-` on MSVC. `-Wshadow` lets
  GCC catch what MSVC reports as C4458.
- **Windows runtime:** static MSVC runtime, set with
  `CMAKE_MSVC_RUNTIME_LIBRARY` to `MultiThreaded$<$<CONFIG:Debug>:Debug>`.
- **Source layout:**
  ```
  CMakeLists.txt
  cmake/          QtVersion.cmake and helpers
  src/core/       model and simulation library (no GUI)
  src/app/        Qt Widgets application
  resources/      pictures, catalog, fonts
  translations/   .ts files
  tests/core/     unit tests
  tests/gui/      GUI scenario tests
  scripts/        quality gates and helpers
  docs/
  ```

## Rejected alternatives

- **C++23** — not fully supported by the GCC 13 and MSVC 2022 baseline.
- **C++17** — loses concepts, ranges, `std::span` and designated
  initializers, and gains nothing on these compilers.
- **qmake** — Qt 6 treats CMake as its main build system.
- **Prebuilt Qt from the online installer** — it is not static.

## Consequences

- The Qt source build is slow, so CI must cache it.
- A Qt patch upgrade is a deliberate single commit.
