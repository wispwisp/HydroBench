# SPDX-License-Identifier: GPL-3.0-or-later
qt_add_library(hydrobench_lib STATIC mainwindow.cpp theme.cpp appsetup.cpp language.cpp qtstrings.cpp settings.cpp languagedialog.cpp)
target_link_libraries(hydrobench_lib PUBLIC hydrocore Qt6::Widgets)
qt_add_resources(hydrobench_lib "fonts" PREFIX "/fonts"
    BASE "${PROJECT_SOURCE_DIR}/resources/fonts"
    FILES "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans.ttf"
          "${PROJECT_SOURCE_DIR}/resources/fonts/DejaVuSans-Bold.ttf")

qt_add_executable(hydrobench WIN32 main.cpp)
target_link_libraries(hydrobench PRIVATE hydrobench_lib)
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
