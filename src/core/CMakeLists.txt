# SPDX-License-Identifier: GPL-3.0-or-later
add_library(hydrocore STATIC version.cpp version.h)
target_link_libraries(hydrocore PUBLIC Qt6::Core)
target_include_directories(hydrocore PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(hydrocore PRIVATE HYDROBENCH_VERSION="${PROJECT_VERSION}")
