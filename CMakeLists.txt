cmake_minimum_required(VERSION 3.21)
project(RPGMakePHP VERSION 0.8.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)

add_library(rpg_core STATIC
    src/scripts.cpp src/starter.cpp src/scripteditor.cpp
    src/project.cpp src/package.cpp src/storage.cpp src/tiles.cpp src/art.cpp
    src/editor.cpp src/canvas.cpp src/dialogs.cpp src/play.cpp src/icons.cpp
    src/effects.cpp src/effectseditor.cpp)
file(GLOB game_scripts CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.php")
qt_add_resources(rpg_core "game_scripts"
    PREFIX "/php" BASE "${CMAKE_CURRENT_SOURCE_DIR}/scripts" FILES ${game_scripts})
qt_add_resources(rpg_core "runtime"
    PREFIX "/runtime" BASE "${CMAKE_CURRENT_SOURCE_DIR}/src" FILES src/worker.php src/definitions.php)
target_include_directories(rpg_core PUBLIC src)
target_link_libraries(rpg_core PUBLIC Qt6::Widgets)
if(NOT MSVC)
    target_compile_options(rpg_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_executable(RPGMakePHP MACOSX_BUNDLE WIN32 src/main.cpp)
target_link_libraries(RPGMakePHP PRIVATE rpg_core)
set_target_properties(RPGMakePHP PROPERTIES OUTPUT_NAME "RPG Make PHP"
    MACOSX_BUNDLE_BUNDLE_NAME "RPG Make PHP"
    MACOSX_BUNDLE_GUI_IDENTIFIER "studio.rpgmakephp.editor")
add_executable(RPGPlayer MACOSX_BUNDLE WIN32 src/player.cpp)
target_link_libraries(RPGPlayer PRIVATE rpg_core)
set_target_properties(RPGPlayer PROPERTIES MACOSX_BUNDLE_BUNDLE_NAME "RPG Player"
    MACOSX_BUNDLE_GUI_IDENTIFIER "studio.rpgmakephp.player")
add_dependencies(RPGMakePHP RPGPlayer)
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(rpg_tests tests/tests.cpp)
    target_link_libraries(rpg_tests PRIVATE rpg_core Qt6::Test)
    add_dependencies(rpg_tests RPGPlayer)
    add_test(NAME rpg_make_php COMMAND rpg_tests -platform offscreen)
endif()

if(APPLE)
    set(php_cli "${CMAKE_CURRENT_BINARY_DIR}/runtime/php")
    set(php_notices "${CMAKE_CURRENT_BINARY_DIR}/runtime/PHP-Notices.txt")
    add_custom_command(OUTPUT "${php_cli}" "${php_notices}"
        COMMAND "${CMAKE_COMMAND}" "-Dcompiler=${CMAKE_C_COMPILER}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildPHP.cmake"
        DEPENDS cmake/BuildPHP.cmake VERBATIM)
    add_custom_target(php_runtime DEPENDS "${php_cli}" "${php_notices}")
    set_source_files_properties("${php_cli}" PROPERTIES MACOSX_PACKAGE_LOCATION Helpers)
    add_executable(rpg_icon tools/appicon.cpp src/art.cpp)
    target_include_directories(rpg_icon PRIVATE src)
    target_link_libraries(rpg_icon PRIVATE Qt6::Widgets)
    set(icon "${CMAKE_CURRENT_BINARY_DIR}/RPGMakePHP.icns")
    add_custom_command(OUTPUT "${icon}"
        COMMAND rpg_icon "${CMAKE_CURRENT_BINARY_DIR}/RPGMakePHP.iconset"
        COMMAND iconutil -c icns "${CMAKE_CURRENT_BINARY_DIR}/RPGMakePHP.iconset" -o "${icon}"
        DEPENDS rpg_icon VERBATIM)
    add_custom_target(icon_assets DEPENDS "${icon}")
    set_source_files_properties("${icon}" "${php_notices}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    foreach(app RPGMakePHP RPGPlayer)
        add_dependencies(${app} icon_assets php_runtime)
        target_sources(${app} PRIVATE "${icon}" "${php_cli}" "${php_notices}")
        set_target_properties(${app} PROPERTIES
            MACOSX_BUNDLE_ICON_FILE "RPGMakePHP.icns"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
    endforeach()
endif()
