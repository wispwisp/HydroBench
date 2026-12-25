# SPDX-License-Identifier: GPL-3.0-or-later
qt_add_library(hydrobench_lib STATIC mainwindow.cpp theme.cpp appsetup.cpp language.cpp qtstrings.cpp settings.cpp languagedialog.cpp
    svgpixmap.cpp readings.cpp palettewidget.cpp editcommands.cpp editor.cpp editorscene.cpp canvasview.cpp
    sceneitems.cpp propertiespanel.cpp objectlabel.cpp conditiontext.cpp eventtext.cpp filesuffix.cpp pressuretesttext.cpp pressuretestpanel.cpp
    tutorialtext.cpp tutorialpanel.cpp tutorialcontroller.cpp ringoverlay.cpp
    engineeringtext.cpp valuerow.cpp resultstext.cpp resultstable.cpp eventlog.cpp resultspanel.cpp
    partslisttext.cpp partslistpanel.cpp cabinetprint.cpp
    schematictext.cpp schematicdrawing.cpp schematicprint.cpp schematicwindow.cpp
    aboutdialog.cpp)
target_link_libraries(hydrobench_lib PUBLIC hydrocore Qt6::Widgets Qt6::Svg Qt6::PrintSupport)
qt_add_resources(hydrobench_lib "fonts" PREFIX "/fonts"
    BASE "${PROJECT_SOURCE_DIR}/resources/fonts"
    FILES "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans.ttf"
          "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans-Bold.ttf")

set_source_files_properties("${PROJECT_SOURCE_DIR}/LICENSE" PROPERTIES QT_RESOURCE_ALIAS GPL-3.0.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/licenses/LGPL-3.0.txt" PROPERTIES QT_RESOURCE_ALIAS LGPL-3.0.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/fonts/LICENSE-DejaVu.txt" PROPERTIES QT_RESOURCE_ALIAS DejaVu.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/licenses/qt-third-party.txt" PROPERTIES QT_RESOURCE_ALIAS qt-third-party.txt)
set_source_files_properties("${PROJECT_SOURCE_DIR}/resources/licenses/linux-libraries.txt" PROPERTIES QT_RESOURCE_ALIAS linux-libraries.txt)
qt_add_resources(hydrobench_lib "licenses" PREFIX "/licenses"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES "${PROJECT_SOURCE_DIR}/LICENSE"
          "${PROJECT_SOURCE_DIR}/resources/licenses/LGPL-3.0.txt"
          "${PROJECT_SOURCE_DIR}/resources/fonts/LICENSE-DejaVu.txt"
          "${PROJECT_SOURCE_DIR}/resources/licenses/qt-third-party.txt"
          "${PROJECT_SOURCE_DIR}/resources/licenses/linux-libraries.txt")

set(part_pictures
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/air-vent.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/arrestor.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/ball-valve.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/ball-valve-union.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/check-valve.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/floor-sensor.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/gauge.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/leak-controller.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/manifold-2.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/manifold-3.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/manifold-4.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/manifold-cap.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/meter.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/meter-spacer.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/motorized-valve.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/piston-reducer.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/plug.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/plug-1-4.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/pulse-meter.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/reducer.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/self-cleaning-strainer.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/tee.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/parts/y-strainer.svg")
set(fixture_pictures
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/bath-mixer.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/bidet.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/dishwasher.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/kitchen-mixer.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/shower.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/toilet-cistern.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/washbasin-mixer.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/fixtures/washing-machine.svg")
set(ui_pictures
    "${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/ui/hand-pump.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/ui/night-pressure.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/ui/pause.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/ui/pipe.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/ui/pressure-drop.svg"
    "${PROJECT_SOURCE_DIR}/resources/svg/ui/pressure-test.svg")
qt_add_resources(hydrobench_lib "pictures" PREFIX "/" BASE "${PROJECT_SOURCE_DIR}/resources"
    FILES ${part_pictures} ${fixture_pictures} ${ui_pictures})

qt_add_executable(hydrobench WIN32 main.cpp)
target_link_libraries(hydrobench PRIVATE hydrobench_lib)
if(WIN32)
    # The executable's icon is made from the same SVG as the window icon.
    add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/hydrobench.ico
        COMMAND makeico ${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg
                ${CMAKE_CURRENT_BINARY_DIR}/hydrobench.ico
        DEPENDS makeico ${PROJECT_SOURCE_DIR}/resources/svg/ui/app-icon.svg
        VERBATIM)
    configure_file(hydrobench.rc.in ${CMAKE_CURRENT_BINARY_DIR}/hydrobench.rc @ONLY)
    target_sources(hydrobench PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/hydrobench.rc)
    set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/hydrobench.rc PROPERTIES
        OBJECT_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/hydrobench.ico)
endif()
# Release binary carries its own C++ runtime (ADR 0009).
target_link_options(hydrobench PRIVATE
    "$<$<AND:$<CXX_COMPILER_ID:GNU>,$<CONFIG:Release>>:-static-libstdc++;-static-libgcc>")
# Qt links its Wayland helper plugins by default; without the Wayland platform
# plugin they are dead weight that adds libwayland-* runtime dependencies.
# The default image format, icon engine and EglFS plugins are unused in F01 and
# would add codecs and their license notices (ADR 0009).
qt_import_plugins(hydrobench EXCLUDE_BY_TYPE
    wayland-decoration-client wayland-graphics-integration-client wayland-shell-integration
    imageformats iconengines egldeviceintegrations)
set_target_properties(hydrobench PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

qt_add_translations(TARGETS hydrobench_lib
    SOURCE_TARGETS hydrobench_lib hydrobench hydrocore
    TS_FILES ${PROJECT_SOURCE_DIR}/translations/hydrobench_ru.ts
             ${PROJECT_SOURCE_DIR}/translations/hydrobench_kk.ts
    PLURALS_TS_FILE ${PROJECT_SOURCE_DIR}/translations/hydrobench_en.ts)
