# SPDX-License-Identifier: GPL-3.0-or-later
# Build-time tools. Kept out of hydrocore, which depends on Qt Core only (ADR 0006).
add_library(icofile STATIC icofile.cpp icofile.h)
target_link_libraries(icofile PUBLIC Qt6::Gui Qt6::Svg)
target_include_directories(icofile PUBLIC ${PROJECT_SOURCE_DIR}/src)

qt_add_executable(makeico makeico.cpp)
target_link_libraries(makeico PRIVATE icofile)
qt_import_plugins(makeico NO_DEFAULT)
set_target_properties(makeico PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
