# 0004. Dependencies: Qt only, plus build and test tools

- **Status:** Accepted
- **Date:** 2026-12-04

## Context

Every third-party library makes a static single binary and GPL compliance
harder. The development container defines the tools that sessions build and
test with.

## Decision

### Runtime (linked into the binary)

Only Qt 6.12.0, static. No other library. Each module comes with the feature
that needs it.

| Qt module | Used for | Feature |
|-----------|----------|---------|
| Qt6::Core | model, catalog, simulation, files | F01 |
| Qt6::Widgets | main window, editor, dialogs | F01 |
| Qt6::Test | unit and GUI tests only, never in the app | F01 |
| Qt6::Svg | pictures of components | F04 |
| Qt6::PrintSupport | parts list and cabinet printout | F16, F17 |
| Qt6::LinguistTools | `lupdate` and `lrelease`, build time only | F03 |

**Embedded font:** DejaVu Sans 2.37. It covers Russian and Kazakh letters and
renders the same on Windows, Linux and in offscreen tests.

### Build, quality and test tools

- Build: GCC 13, CMake, Ninja, pkg-config.
- Quality: clang-format, clang-tidy, cppcheck, the GCC sanitizers.
- Test: Qt Test with CTest, Xvfb, ImageMagick `import`, gdb. `xdotool` is for
  ad-hoc exploration only, never in tests.

Some Linux libraries stay dynamic, because a fully static glibc, X11 and GL
binary is not feasible ([0009](0009-build-ci-distribution.md)).

## Rejected alternatives

- **nlohmann/json, fmt, spdlog, GoogleTest, Catch2** — each repeats
  something Qt already has.
- **Eigen** — the hydraulic matrices are small, and a short dense solver is
  enough.
- **System fonts** — Kazakh coverage and rendering would differ by machine,
  and screenshots would not be stable.

## Consequences

- A new runtime dependency needs an ADR.
- The core library needs only Qt Core, so unit tests link only that.
