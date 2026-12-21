# Windows CI: how MSVC fails differently

The Windows job builds with MSVC 2022 (`/W4 /WX /permissive-`); the development
container has only GCC and Clang. A Windows-only failure is therefore seen only
after a push, so it pays to find as much as possible locally first. The warning
flags are decided in [ADR 0003](adr/0003-toolchain.md).

The causes below come from Electricity, the earlier app HydroBench builds on.
Its Windows job was red for a long time, and each cause was found after a push.

## Compile errors

- **C4458, a local hides a data member** (also Qt's private ones, such as
  `QWidget::data`). GCC's `-Wshadow`, on for the Linux build, reports most of
  these.
- **C4715, not all control paths return a value**, in helpers that end in
  `qFatal()`. Qt leaves `noreturn` off `fatal()` on MSVC only. HydroBench does
  not switch this warning off yet. To list such places locally, compile with a
  copy of `QtCore/qlogging.h` whose `#if defined(Q_CC_MSVC_ONLY)` reads
  `#if 1`, passed with `-include`; `-Wreturn-type` then reports what MSVC would.
  If `/wd4715` is added later, it covers `tests/` only, so for `src/` this is
  the only way to catch C4715 before a push.
- **C4702, unreachable code**, after a Windows-only `QSKIP` at the start of a
  test. HydroBench does not switch this warning off yet either.

  When a test first ends a helper in `qFatal()` or starts with a Windows-only
  `QSKIP`, add this to `tests/CMakeLists.txt`:

  ```cmake
  if(MSVC)
      add_compile_options(/wd4702 /wd4715)
  endif()
  ```

- **C4702 inside `QtCore/qstringalgorithms.h`**, in a release build, when an
  empty raw `u""` is passed where a `QStringView` is expected. For a
  one-element array Qt's length helper returns early, but the call to its
  length loop after that return is still compiled, so the loop is
  unreachable; `/external:W0` doesn't silence warnings raised after inlining.
  HydroBench hit this in `tst_preferences` (F03) and `tst_project` (F05).
  Non-empty raw literals compiled in F05, but pass `QStringLiteral("…")` or
  `u"…"_s` for every literal, which build a `QString` without that loop. To
  find them before a push: `grep -rnP '(?<!\w)u""(?!_s)' src tests`.
- **C3688, invalid literal suffix `_s`**, on a `u"…"` literal split over two
  lines whose second piece has no `u`, such as `u"a " "b"_s`, when it sits in a
  braced list (F10, `tst_files`, a range-for over `Case{…}`). MSVC looked up
  `_s` for the narrow piece. The same split compiles as an operand of `<<`
  (`tst_placing`), and GCC and Clang accept both. Write such a literal unsplit,
  in a named `QString` before the list if the line gets long.

The Build step runs `cmake --build build-release -- -k 0`, so one log lists
every compile error instead of the first few.

## Test failures

- **The same code behaving differently by compiler.** Build the whole project
  with Clang in a scratch folder (`-DCMAKE_CXX_COMPILER=clang++`) and run
  ctest. This found `QJsonArray{ QJsonArray{ "1", "2" } }`, which nests with
  GCC but copies the inner array with Clang; `QJsonValue(QJsonArray{ … })`
  nests with both.
- **A failing test with no output.** Without a console, Qt Test on Windows
  writes to the debugger (`OutputDebugString`) instead of stdout. The Test
  step sets `QT_FORCE_STDERR_LOGGING=1` so the output reaches the log.
- **Timing in file dialogs.** Type into a `QFileDialog` only once its file name
  field has the focus. Keys sent earlier leave `/` selected, and Return opens it
  instead of saving. Locally this showed only under CPU load.
- **Line endings of test data.** With `core.autocrlf=true` a checkout has CRLF,
  and a test that compares a file's bytes fails; `.gitattributes` keeps
  `*.hydro` as committed.
- **Shared file dialog state.** `QSettings::setPath(QSettings::NativeFormat, …)`
  does nothing on Windows, where native settings live in the registry. GUI
  tests that isolate the file dialog's settings this way share them there.

## Before a push

Build and test the whole project with Clang in a scratch folder:

```bash
S=/tmp/hydrobench-clang
cmake -S . -B $S -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_COMPILER=clang++ && cmake --build $S && ctest --test-dir $S --output-on-failure
```
