# SPDX-License-Identifier: GPL-3.0-or-later
add_library(hydrocore STATIC version.cpp version.h catalog.cpp catalog.h board.h project.cpp
                             project.h catalogstrings.cpp catalogstrings.h joints.cpp joints.h
                             piperouter.cpp piperouter.h nodalsolver.cpp nodalsolver.h
                             hydraulics.cpp hydraulics.h simulation.cpp simulation.h pressuretest.h
                             simulationevent.h simulationlog.cpp
                             leakcontroller.cpp leakcontroller.h leaks.cpp leaks.h
                             projectfile.cpp projectfile.h tutorial.cpp tutorial.h
                             tutorialstrings.cpp tutorialstrings.h engineering.cpp engineering.h results.cpp results.h
                             partslist.cpp partslist.h
                             schematic.cpp schematic.h)
target_link_libraries(hydrocore PUBLIC Qt6::Core)
target_include_directories(hydrocore PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(hydrocore PRIVATE HYDROBENCH_VERSION="${PROJECT_VERSION}")

qt_add_resources(hydrocore "catalog" PREFIX "/" BASE "${PROJECT_SOURCE_DIR}/resources"
    FILES "${PROJECT_SOURCE_DIR}/resources/catalog/parts.json"
          "${PROJECT_SOURCE_DIR}/resources/catalog/fixtures.json"
          "${PROJECT_SOURCE_DIR}/resources/catalog/connections.json"
          "${PROJECT_SOURCE_DIR}/resources/catalog/palette.json"
          "${PROJECT_SOURCE_DIR}/resources/catalog/products.json")
qt_add_resources(hydrocore "tutorial" PREFIX "/" BASE "${PROJECT_SOURCE_DIR}/resources"
    FILES "${PROJECT_SOURCE_DIR}/resources/tutorial/apartment.json")
