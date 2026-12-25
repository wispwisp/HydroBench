# SPDX-License-Identifier: GPL-3.0-or-later
# Writes the release notes for the project version (the release job in CI uses them).
# Usage: cmake [-DTAG=<tag>] [-DOUT=<file>] -P scripts/release_notes.cmake
# A non-empty TAG must be v<project version>; without TAG it is a dry run.
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

file(READ "${root}/CMakeLists.txt" project_cmake)
string(REGEX MATCH "project\\(hydrobench VERSION ([0-9]+\\.[0-9]+\\.[0-9]+)" unused "${project_cmake}")
set(version "${CMAKE_MATCH_1}")
file(READ "${root}/cmake/QtVersion.cmake" qt_cmake)
string(REGEX MATCH "set\\(HYDROBENCH_QT_VERSION ([0-9.]+)\\)" unused "${qt_cmake}")
set(qt "${CMAKE_MATCH_1}")
if(version STREQUAL "" OR qt STREQUAL "")
    message(FATAL_ERROR "Could not read the project version or the Qt version")
endif()
string(REGEX MATCH "^[0-9]+\\.[0-9]+" qt_minor "${qt}")

if(NOT "${TAG}" STREQUAL "" AND NOT "${TAG}" STREQUAL "v${version}")
    message(FATAL_ERROR "Tag ${TAG} does not match the project version ${version}")
endif()

set(repo https://github.com/wispwisp/HydroBench)
set(qt_src https://download.qt.io/archive/qt/${qt_minor}/${qt}/submodules)
set(notes "HydroBench ${version}

- hydrobench-windows-x86_64.exe: Windows 10/11, 64-bit
- hydrobench-linux-x86_64: Linux x86_64, glibc 2.39 or newer (for example Ubuntu 24.04)

HydroBench is free software under the GNU GPL v3 or later.
Source code: ${repo}/tree/v${version}

The binaries contain Qt ${qt} under the GNU LGPL v3. Qt source code:
- ${qt_src}/qtbase-everywhere-src-${qt}.tar.xz
- ${qt_src}/qtsvg-everywhere-src-${qt}.tar.xz

Qt was built with ${repo}/blob/v${version}/scripts/build_qt.cmake
")
message("${notes}")
if(NOT "${OUT}" STREQUAL "")
    file(WRITE "${OUT}" "${notes}")
endif()
