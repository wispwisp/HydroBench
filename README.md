# HydroBench

HydroBench is an open-source desktop app for designing and simulating the water entry unit of an apartment: the cabinet where the cold and hot risers come into the flat, built from parts sold in Kazakhstan and the CIS. You put the unit together, run pipes to the taps and appliances, and watch how it behaves: pressure, flow, leaks and the pressure test. A tutorial walks beginners through their first unit, and the app is in Russian, Kazakh and English.

## Download and run

Download the file for your computer from the [GitHub Releases page](https://github.com/wispwisp/HydroBench/releases). There is nothing to install: the program is a single file.

### Windows 10 or 11 (64-bit)

1. Download `hydrobench-windows-x86_64.exe` and run it.
2. The file isn't signed, so Windows may show "Windows protected your PC". Choose **More info**, then **Run anyway**.

### Linux (x86_64)

You need glibc 2.39 or newer, for example Ubuntu 24.04. Download `hydrobench-linux-x86_64`, open a terminal in the folder where you saved it, and run:

```
chmod +x hydrobench-linux-x86_64
./hydrobench-linux-x86_64
```

## Build

Requirements:

- CMake 3.22 or newer, Ninja, and GCC 13 or newer (Linux) or MSVC 2022 (Windows).
- A static Qt 6.12.0 (qtbase, qtsvg, qttools), built with
  `cmake -DQT_PREFIX=<dir> -DQT_WORK_DIR=<new dir> -P scripts/build_qt.cmake`.
  This downloads the Qt sources. On Windows, use a short `QT_WORK_DIR` such as
  `C:/qw`: Qt's build paths are deep and must stay under the Windows path length limit.
- On Linux, the X11/xcb development packages listed in `.github/workflows/ci.yml`.
- On Windows, run all the commands, the Qt build included, from a Visual Studio x64 developer prompt.

Before configuring, set `CMAKE_PREFIX_PATH` to the Qt install prefix (`QT_PREFIX` above):
`export CMAKE_PREFIX_PATH=<dir>` on Linux, `set CMAKE_PREFIX_PATH=<dir>` in the
Windows prompt.

Configure, build and test on Linux:

```
cmake --preset dev
cmake --build build
ctest --test-dir build --output-on-failure
```

On Windows use the `release` preset: the static Qt is a release build only, so the `dev` preset does not link there.

```
cmake --preset release
cmake --build build-release
ctest --test-dir build-release --output-on-failure
```

Release build:

```
cmake --preset release
cmake --build build-release
```

On Linux, `scripts/build_linux_executable.sh` does the release build, checks the
libraries the binary needs and produces `dist/hydrobench-linux-x86_64`.

On Linux, `scripts/quality_gates.sh` runs the build, the tests and the code checks.
It also needs clang-format, clang-tidy and cppcheck (CI uses LLVM 18).

## License

HydroBench is free software under the GNU General Public License, version 3 or later
(GPL-3.0-or-later); see [LICENSE](LICENSE). The released binaries contain Qt under the
GNU Lesser General Public License v3. **Help → About HydroBench** lists every license notice.
