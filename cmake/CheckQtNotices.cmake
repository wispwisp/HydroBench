# SPDX-License-Identifier: GPL-3.0-or-later
# Fails if a third-party package that Qt's SBOM lists for a Qt library or plugin linked into the
# app has no notice, that is no "(<package name>)" in the notices file (ADR 0002).
# Usage: cmake -DSBOM_DIR=<dir> -DNOTICES=<file> -P CheckQtNotices.cmake
file(GLOB sboms "${SBOM_DIR}/qtbase-*.spdx" "${SBOM_DIR}/qtsvg-*.spdx")
if(NOT sboms)
    message(FATAL_ERROR "no Qt SBOM in ${SBOM_DIR}")
endif()
set(qtbase_sboms ${sboms})
list(FILTER qtbase_sboms INCLUDE REGEX "/qtbase-[^/]*$")
if(NOT qtbase_sboms)
    message(FATAL_ERROR "no qtbase SBOM in ${SBOM_DIR}")
endif()

# The Qt modules and plugins linked into hydrobench on Linux and Windows.
set(linked_targets Core Gui Widgets Svg PrintSupport DBus XcbQpaPrivate QXcbIntegrationPlugin
    QXcbEglIntegrationPlugin QXcbGlxIntegrationPlugin QWindowsIntegrationPlugin
    QModernWindowsStylePlugin)
list(JOIN linked_targets "|" linked_regex)

set(packages "")
foreach(sbom IN LISTS sboms)
    file(STRINGS "${sbom}" lines REGEX "^PackageName: ")
    foreach(line IN LISTS lines)
        string(REGEX REPLACE "^PackageName: " "" name "${line}")
        if(name MATCHES "^(${linked_regex})_Attribution_"
           OR name MATCHES "^Bundled[A-Za-z0-9]+(_Attribution_.+)?$")
            list(APPEND packages "${name}")
        endif()
    endforeach()
endforeach()
# Only the jpeg image format plugin links libjpeg, and the app excludes image format plugins.
list(FILTER packages EXCLUDE REGEX "^BundledLibjpeg")
if(NOT packages)
    message(FATAL_ERROR "no linked Qt packages in ${SBOM_DIR}")
endif()

file(READ "${NOTICES}" notices)
set(missing "")
foreach(name IN LISTS packages)
    string(FIND "${notices}" "(${name})" position)
    if(position EQUAL -1)
        list(APPEND missing "${name}")
    endif()
endforeach()
if(missing)
    message(FATAL_ERROR "missing: ${missing}")
endif()
list(LENGTH packages count)
message(STATUS "${count} Qt packages covered")
