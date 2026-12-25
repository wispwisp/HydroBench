# SPDX-License-Identifier: GPL-3.0-or-later
function(add_core_test name)
    qt_add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE hydrocore Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES LABELS core)
endfunction()

function(add_gui_test name)
    qt_add_executable(${name} ${ARGN} gui/screenshot.cpp)
    target_link_libraries(${name} PRIVATE hydrobench_lib Qt6::Test)
    target_compile_definitions(${name} PRIVATE SCREENSHOT_DIR="${CMAKE_BINARY_DIR}/screenshots")
    qt_import_plugins(${name} INCLUDE Qt::QOffscreenIntegrationPlugin)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        LABELS gui
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/gui
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=offscreen.json")
endfunction()

add_core_test(tst_version core/tst_version.cpp)
add_core_test(tst_catalog core/tst_catalog.cpp)
add_core_test(tst_project core/tst_project.cpp)
add_core_test(tst_joints core/tst_joints.cpp)
add_core_test(tst_piperouter core/tst_piperouter.cpp)
add_core_test(tst_pipes core/tst_pipes.cpp)
add_core_test(tst_nodalsolver core/tst_nodalsolver.cpp)
add_core_test(tst_hydraulics core/tst_hydraulics.cpp)
add_core_test(tst_simulation core/tst_simulation.cpp)
add_core_test(tst_leakcontroller core/tst_leakcontroller.cpp)
add_core_test(tst_floor core/tst_floor.cpp)
add_core_test(tst_protection core/tst_protection.cpp)
add_core_test(tst_events core/tst_events.cpp)
add_core_test(tst_pressuretest core/tst_pressuretest.cpp)
add_core_test(tst_engineeringvalues core/tst_engineeringvalues.cpp)
add_core_test(tst_results core/tst_results.cpp)
add_core_test(tst_partslist core/tst_partslist.cpp)
add_core_test(tst_schematic core/tst_schematic.cpp)
add_core_test(tst_eventlog core/tst_eventlog.cpp)
add_core_test(tst_projectfile core/tst_projectfile.cpp)
add_core_test(tst_tutorial core/tst_tutorial.cpp)
add_core_test(tst_tutorialscript core/tst_tutorialscript.cpp)
# Replays the embedded script's pressure test hours: kept out of the ASan gate's -L core run.
set_tests_properties(tst_tutorialscript PROPERTIES LABELS script)
target_compile_definitions(tst_projectfile PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/core/data")
add_gui_test(tst_mainwindow gui/tst_mainwindow.cpp gui/testsettings.cpp)
add_gui_test(tst_about gui/tst_about.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_preferences gui/tst_preferences.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_catalogart gui/tst_catalogart.cpp gui/testsettings.cpp)
add_gui_test(tst_palette gui/tst_palette.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_editcommands gui/tst_editcommands.cpp gui/testsettings.cpp)
target_include_directories(tst_editcommands PRIVATE core) # designcompare.h
add_gui_test(tst_canvas gui/tst_canvas.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
target_compile_definitions(tst_canvas PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/core/data")
add_gui_test(tst_placing gui/tst_placing.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_editing gui/tst_editing.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_properties gui/tst_properties.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_engineering gui/tst_engineering.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
target_include_directories(tst_engineering PRIVATE core) # designcompare.h
add_gui_test(tst_resultsgui gui/tst_resultsgui.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
target_include_directories(tst_resultsgui PRIVATE core) # tutorialunit.h
add_gui_test(tst_partslistgui gui/tst_partslistgui.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
target_include_directories(tst_partslistgui PRIVATE core) # tutorialunit.h
add_gui_test(tst_printout gui/tst_printout.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
target_include_directories(tst_printout PRIVATE core) # tutorialunit.h
add_gui_test(tst_schematicdrawing gui/tst_schematicdrawing.cpp gui/testsettings.cpp)
target_include_directories(tst_schematicdrawing PRIVATE core) # tutorialunit.h
add_gui_test(tst_schematicgui gui/tst_schematicgui.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
target_include_directories(tst_schematicgui PRIVATE core) # tutorialunit.h
add_gui_test(tst_gate gui/tst_gate.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_jointing gui/tst_jointing.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_fixtures gui/tst_fixtures.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_piping gui/tst_piping.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_simulating gui/tst_simulating.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_pressuretesting gui/tst_pressuretesting.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_protecting gui/tst_protecting.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_waterevents gui/tst_waterevents.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_catalogextension gui/tst_catalogextension.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
target_include_directories(tst_catalogextension PRIVATE core)
add_gui_test(tst_tutorialapp gui/tst_tutorialapp.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
add_gui_test(tst_tutoriallaunch gui/tst_tutoriallaunch.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
add_gui_test(tst_tutorialrings gui/tst_tutorialrings.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
add_gui_test(tst_tutorialwalk gui/tst_tutorialwalk.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp gui/tutorialhelpers.cpp)
# The whole walk is one test function of about 190 s in Debug, near Qt Test's 300 s watchdog.
set_property(TEST tst_tutorialwalk APPEND PROPERTY ENVIRONMENT QTEST_FUNCTION_TIMEOUT=900000)
add_gui_test(tst_files gui/tst_files.cpp gui/editorhelpers.cpp gui/testsettings.cpp gui/menuclicks.cpp)
target_include_directories(tst_files PRIVATE core) # designcompare.h
target_compile_definitions(tst_files PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/core/data")

add_test(NAME qt_version_pin_accepts_pinned
         COMMAND ${CMAKE_COMMAND} -DQt6_VERSION=6.12.0 -P ${PROJECT_SOURCE_DIR}/cmake/QtVersion.cmake)
add_test(NAME qt_version_pin_rejects_other
         COMMAND ${CMAKE_COMMAND} -DQt6_VERSION=6.13.0 -P ${PROJECT_SOURCE_DIR}/cmake/QtVersion.cmake)
set_tests_properties(qt_version_pin_rejects_other PROPERTIES
                     PASS_REGULAR_EXPRESSION "Qt 6.12.0 is required")
set_tests_properties(qt_version_pin_accepts_pinned qt_version_pin_rejects_other PROPERTIES LABELS cmake)

# The CI Qt build (scripts/build_qt.cmake) must build the version QtVersion.cmake requires.
set(ci_qt_script ${PROJECT_SOURCE_DIR}/scripts/build_qt.cmake)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${ci_qt_script})
file(STRINGS ${ci_qt_script} ci_qt_line REGEX "^set\\(QT_VERSION ")
string(REGEX REPLACE "^set\\(QT_VERSION ([^)]*)\\)$" "\\1" ci_qt_version "${ci_qt_line}")
add_test(NAME qt_version_pin_matches_ci
         COMMAND ${CMAKE_COMMAND} -DQt6_VERSION=${ci_qt_version} -P ${PROJECT_SOURCE_DIR}/cmake/QtVersion.cmake)
set_tests_properties(qt_version_pin_matches_ci PROPERTIES LABELS cmake)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # tst_version links libstdc++ dynamically (only the app gets -static-libstdc++),
    # so the release dependency check must reject it.
    add_test(NAME linux_deps_check_rejects_dynamic_cxx
             COMMAND ${PROJECT_SOURCE_DIR}/scripts/check_linux_deps.sh $<TARGET_FILE:tst_version>)
    set_tests_properties(linux_deps_check_rejects_dynamic_cxx PROPERTIES
        LABELS scripts PASS_REGULAR_EXPRESSION "not allowed: libstdc\\+\\+\\.so\\.6")
endif()

# Strings must be extracted before scanning: the fixture .ts has no unfinished entries,
# only the fixture source has a new one (ADR 0011).
add_test(NAME translations_check_extracts_new_text
         COMMAND ${CMAKE_COMMAND} -DLUPDATE=$<TARGET_FILE:Qt6::lupdate>
                 -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/translations
                 -DTS_DIR=${CMAKE_CURRENT_SOURCE_DIR}/translations
                 -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/translations_check_fixture
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckTranslations.cmake)
set_tests_properties(translations_check_extracts_new_text PROPERTIES
    LABELS translations PASS_REGULAR_EXPRESSION "untranslated_ru\\.ts: 1 unfinished")

add_test(NAME translations_complete
         COMMAND ${CMAKE_COMMAND} -DLUPDATE=$<TARGET_FILE:Qt6::lupdate>
                 -DSOURCE_DIR=${PROJECT_SOURCE_DIR}/src
                 -DTS_DIR=${PROJECT_SOURCE_DIR}/translations
                 -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/translations_check
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckTranslations.cmake)
set_tests_properties(translations_complete PROPERTIES LABELS translations)

# Every bundled or attributed Qt package linked into the app needs its notice (ADR 0002).
add_test(NAME qt_notices_check_reports_missing
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${CMAKE_CURRENT_SOURCE_DIR}/notices
                 -DNOTICES=${CMAKE_CURRENT_SOURCE_DIR}/notices/notices.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
set_tests_properties(qt_notices_check_reports_missing PROPERTIES
    PASS_REGULAR_EXPRESSION "missing: Gui_Attribution_md4c"
    FAIL_REGULAR_EXPRESSION "BundledLibjpeg|catch2|Gui_Attribution_zlib")
add_test(NAME qt_notices_check_needs_sbom
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${CMAKE_CURRENT_BINARY_DIR}/no-sbom
                 -DNOTICES=${CMAKE_CURRENT_SOURCE_DIR}/notices/notices.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
set_tests_properties(qt_notices_check_needs_sbom PROPERTIES PASS_REGULAR_EXPRESSION "no Qt SBOM")
add_test(NAME qt_notices_cover_sbom
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${QT6_INSTALL_PREFIX}/sbom
                 -DNOTICES=${PROJECT_SOURCE_DIR}/resources/licenses/qt-third-party.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
set_tests_properties(qt_notices_check_reports_missing qt_notices_check_needs_sbom
                     qt_notices_cover_sbom PROPERTIES LABELS licenses)

# The regex tests above ignore the exit code, so these check that the failure is a real one.
add_test(NAME qt_notices_check_fails_on_missing
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${CMAKE_CURRENT_SOURCE_DIR}/notices
                 -DNOTICES=${CMAKE_CURRENT_SOURCE_DIR}/notices/notices.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
add_test(NAME qt_notices_check_reports_missing_bundled
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${CMAKE_CURRENT_SOURCE_DIR}/notices/bundled
                 -DNOTICES=${CMAKE_CURRENT_SOURCE_DIR}/notices/bundled/notices.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
set_tests_properties(qt_notices_check_reports_missing_bundled PROPERTIES
    PASS_REGULAR_EXPRESSION "missing: BundledHarfbuzz")
add_test(NAME qt_notices_check_fails_on_missing_bundled
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${CMAKE_CURRENT_SOURCE_DIR}/notices/bundled
                 -DNOTICES=${CMAKE_CURRENT_SOURCE_DIR}/notices/bundled/notices.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
set_tests_properties(qt_notices_check_fails_on_missing
                     qt_notices_check_fails_on_missing_bundled PROPERTIES WILL_FAIL TRUE)
set_tests_properties(qt_notices_check_fails_on_missing qt_notices_check_reports_missing_bundled
                     qt_notices_check_fails_on_missing_bundled PROPERTIES LABELS licenses)

# Without these two failures the check would pass while checking nothing.
add_test(NAME qt_notices_check_needs_qtbase_sbom
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${CMAKE_CURRENT_SOURCE_DIR}/notices/svg-only
                 -DNOTICES=${CMAKE_CURRENT_SOURCE_DIR}/notices/notices.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
set_tests_properties(qt_notices_check_needs_qtbase_sbom PROPERTIES
    LABELS licenses PASS_REGULAR_EXPRESSION "no qtbase SBOM in")
add_test(NAME qt_notices_check_needs_packages
         COMMAND ${CMAKE_COMMAND} -DSBOM_DIR=${CMAKE_CURRENT_SOURCE_DIR}/notices/no-packages
                 -DNOTICES=${CMAKE_CURRENT_SOURCE_DIR}/notices/notices.txt
                 -P ${PROJECT_SOURCE_DIR}/cmake/CheckQtNotices.cmake)
set_tests_properties(qt_notices_check_needs_packages PROPERTIES
    LABELS licenses PASS_REGULAR_EXPRESSION "no linked Qt packages in")

# Neither a core nor a GUI test: it checks the build tool that makes the Windows icon.
qt_add_executable(tst_icofile tools/tst_icofile.cpp)
target_link_libraries(tst_icofile PRIVATE icofile Qt6::Test)
target_compile_definitions(tst_icofile PRIVATE
    APP_ICON_SVG="${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg")
add_test(NAME tst_icofile COMMAND tst_icofile)
set_tests_properties(tst_icofile PROPERTIES LABELS tools)
add_test(NAME makeico_rejects_missing_svg
         COMMAND makeico ${CMAKE_CURRENT_BINARY_DIR}/nonexistent.svg ${CMAKE_CURRENT_BINARY_DIR}/out.ico)
set_tests_properties(makeico_rejects_missing_svg PROPERTIES LABELS tools WILL_FAIL TRUE)
# A failed write must stop the Windows build, or it would link a stale icon.
add_test(NAME makeico_rejects_unwritable_output
         COMMAND makeico ${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg
                 ${CMAKE_CURRENT_BINARY_DIR}/no-such-folder/out.ico)
set_tests_properties(makeico_rejects_unwritable_output PROPERTIES LABELS tools WILL_FAIL TRUE)
add_test(NAME makeico_writes_app_icon
         COMMAND makeico ${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg
                 ${CMAKE_CURRENT_BINARY_DIR}/app-icon-test.ico)
add_test(NAME makeico_output_is_an_ico
         COMMAND ${CMAKE_COMMAND} -DFILE=${CMAKE_CURRENT_BINARY_DIR}/app-icon-test.ico
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_ico_header.cmake)
set_tests_properties(makeico_output_is_an_ico PROPERTIES DEPENDS makeico_writes_app_icon)
set_tests_properties(makeico_writes_app_icon makeico_output_is_an_ico PROPERTIES LABELS tools)

# The release job refuses a tag that is not v<project version> before it creates anything.
set(release_notes_script ${PROJECT_SOURCE_DIR}/scripts/release_notes.cmake)
add_test(NAME release_notes_accept_matching_tag
         COMMAND ${CMAKE_COMMAND} -DTAG=v${PROJECT_VERSION} -P ${release_notes_script})
set_tests_properties(release_notes_accept_matching_tag PROPERTIES
    PASS_REGULAR_EXPRESSION "github.com/wispwisp/HydroBench/tree/v${PROJECT_VERSION}"
    FAIL_REGULAR_EXPRESSION "does not match")
add_test(NAME release_notes_dry_run COMMAND ${CMAKE_COMMAND} -P ${release_notes_script})
set_tests_properties(release_notes_dry_run PROPERTIES
    PASS_REGULAR_EXPRESSION "qtbase-everywhere-src-${HYDROBENCH_QT_VERSION}\\.tar\\.xz"
    FAIL_REGULAR_EXPRESSION "does not match")
add_test(NAME release_notes_reject_other_tag
         COMMAND ${CMAKE_COMMAND} -DTAG=v9.9.9 -P ${release_notes_script})
add_test(NAME release_notes_reject_tag_without_v
         COMMAND ${CMAKE_COMMAND} -DTAG=${PROJECT_VERSION} -P ${release_notes_script})
add_test(NAME release_notes_reject_suffix
         COMMAND ${CMAKE_COMMAND} -DTAG=v${PROJECT_VERSION}-rc1 -P ${release_notes_script})
set_tests_properties(release_notes_reject_other_tag release_notes_reject_tag_without_v
                     release_notes_reject_suffix PROPERTIES
    PASS_REGULAR_EXPRESSION "does not match the project version")
# The regex tests ignore the exit code; the twins check it. The last one is the CI path.
add_test(NAME release_notes_exit_nonzero_on_other_tag
         COMMAND ${CMAKE_COMMAND} -DTAG=v9.9.9 -P ${release_notes_script})
add_test(NAME release_notes_exit_nonzero_on_tag_without_v
         COMMAND ${CMAKE_COMMAND} -DTAG=${PROJECT_VERSION} -P ${release_notes_script})
add_test(NAME release_notes_exit_nonzero_on_suffix
         COMMAND ${CMAKE_COMMAND} -DTAG=v${PROJECT_VERSION}-rc1 -P ${release_notes_script})
set_tests_properties(release_notes_exit_nonzero_on_other_tag
                     release_notes_exit_nonzero_on_tag_without_v
                     release_notes_exit_nonzero_on_suffix PROPERTIES WILL_FAIL TRUE)
add_test(NAME release_notes_write_file_for_matching_tag
         COMMAND ${CMAKE_COMMAND} -DTAG=v${PROJECT_VERSION}
                 -DOUT=${CMAKE_CURRENT_BINARY_DIR}/release-notes-test.md -P ${release_notes_script})
set_tests_properties(release_notes_accept_matching_tag release_notes_dry_run
                     release_notes_reject_other_tag release_notes_reject_tag_without_v
                     release_notes_reject_suffix release_notes_exit_nonzero_on_other_tag
                     release_notes_exit_nonzero_on_tag_without_v
                     release_notes_exit_nonzero_on_suffix
                     release_notes_write_file_for_matching_tag PROPERTIES LABELS scripts)
