# 0010. CI: the static Qt build, its cache, and static xcb-util

- **Status:** Accepted
- **Date:** 2026-12-07

## Context

[ADR 0009](0009-build-ci-distribution.md) asks CI to build and test on Linux
and Windows with a cached static Qt. Qt's official binaries are shared, so CI
must build Qt itself, and that takes hours. The Windows job cannot be run in the
development container. Both workflow and build script are ported from
Electricity, whose workflow went green with the same Qt, runners and compilers
([ADR 0007](0007-porting-from-electricity.md)).

## Decision

- **Qt build script:** `scripts/build_qt.cmake` downloads every archive and
  checks its SHA-256 before building anything, so a bad mirror fails early. It
  builds qtbase, qtsvg and qttools now, so that F03 and F04 do not change the
  cache key. The Qt version is pinned together with the container and
  `cmake/QtVersion.cmake` ([ADR 0003](0003-toolchain.md)).
- **Linux flags:** the `-no-feature-*` flags pin what configure would otherwise
  detect from the runner's packages. `-no-pch` keeps the build within the
  runner's disk.
- **Packages and script change together:** the apt list in `ci.yml` and
  `build_qt.cmake` are edited in the same commit, which gives a new cache key.
- **Cache:** the key is the image plus the script's hash
  (`qt-static-<image>-<hash>`). The cache is saved right after a successful
  build, so a later failing step keeps it, and a failed build is never saved. A
  cache made on a branch is not visible from `main`, so `main` builds Qt again
  once. The other direction works: a branch reads the cache of `main`.
- **Cache eviction:** GitHub deletes a cache that has not been used for 7 days.
  After a pause the next push builds Qt again, which takes hours on Windows.
- **Static xcb-util:** `cmake/StaticXcbUtil.cmake` repoints Qt's XCB targets at
  the static archives of the xcb-util libraries, so the Linux binary does not
  need them installed ([ADR 0009](0009-build-ci-distribution.md)).
- **Dependency checks:** `scripts/check_linux_deps.sh` compares the binary's
  needed libraries with the allowlist; `build_linux_executable.sh` runs it, so
  the Linux job runs it in "Build executable". `scripts/check_windows_deps.ps1`
  runs `dumpbin /dependents` in the Windows job and rejects any DLL that is not
  a system DLL, any C/C++ runtime DLL and any `Qt6*` DLL.
- **Windows job:** a step loads the MSVC environment (`vcvars64.bat`) into the
  later steps. Qt is built in the short work dir `C:/qw`, to stay under the path
  length limit. The Test step sets `QT_FORCE_STDERR_LOGGING=1` and the Build step
  uses `-k 0`; the reasons are in [windows-ci.md](../windows-ci.md).
- **Linux quality gates:** they run with `CI=true` and clang 18
  (`PATH=/usr/lib/llvm-18/bin:$PATH scripts/quality_gates.sh`).
- **Triggers:** every push and a manual run (`workflow_dispatch`).

## Rejected alternatives

- **Prebuilt Qt** — Qt's binaries are not static.
- **A Linux container image with Qt** — it needs a registry, and Windows still
  builds Qt.
- **Shipping the xcb-util `.so` files beside the binary** — it is no longer one
  file.
- **`pull_request` triggers** — the roadmap says every push.

## Consequences

- The first run takes hours on Windows.
- A change to the script or the apt list rebuilds Qt.
- Windows problems show up only after a push.
