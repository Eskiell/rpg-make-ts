cmake_minimum_required(VERSION 3.21)
project(RPGMakeTS VERSION 0.17.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(RPG_SERVER_ONLY "Build the dedicated server without Qt Widgets or editor tools" OFF)
option(RPG_PLAYER_ONLY "Build only the standalone game client" OFF)
if(RPG_PLAYER_ONLY AND RPG_SERVER_ONLY)
    message(FATAL_ERROR "Select either RPG_PLAYER_ONLY or RPG_SERVER_ONLY.")
endif()
option(RPG_WITH_POSTGRES "Enable PostgreSQL world storage via libpq" OFF)
find_package(Qt6 6.5 REQUIRED COMPONENTS Gui Network)

add_library(rpg_core STATIC
    src/scripts.cpp src/starter.cpp src/project.cpp src/storage.cpp
    src/online.h src/online.cpp)
if(RPG_PLAYER_ONLY)
    target_compile_definitions(rpg_core PUBLIC RPG_PLAYER_ONLY)
else()
    target_sources(rpg_core PRIVATE src/worldserver.cpp src/worldstore.cpp src/administration.cpp)
endif()
set_target_properties(rpg_core PROPERTIES AUTOMOC ON)
file(GLOB game_scripts CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.ts")
qt_add_resources(rpg_core "game_scripts"
    PREFIX "/scripts" BASE "${CMAKE_CURRENT_SOURCE_DIR}/scripts" FILES ${game_scripts})
qt_add_resources(rpg_core "runtime"
    PREFIX "/runtime" BASE "${CMAKE_CURRENT_SOURCE_DIR}/src" FILES src/compiler.js)
include(cmake/TypeScript.cmake)
target_include_directories(rpg_core PUBLIC src)
target_link_libraries(rpg_core PUBLIC Qt6::Gui Qt6::Network)
if(RPG_WITH_POSTGRES AND NOT RPG_PLAYER_ONLY)
    find_package(PostgreSQL REQUIRED)
    target_compile_definitions(rpg_core PRIVATE RPG_WITH_POSTGRES)
    target_link_libraries(rpg_core PRIVATE PostgreSQL::PostgreSQL)
endif()
if(NOT MSVC)
    target_compile_options(rpg_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(UNIX AND NOT RPG_PLAYER_ONLY)
    add_executable(RPGMakeTSServer src/servermain.cpp)
    target_link_libraries(RPGMakeTSServer PRIVATE rpg_core)
    install(TARGETS RPGMakeTSServer RUNTIME DESTINATION bin)
    install(PROGRAMS server/panel.py DESTINATION bin RENAME rpg-server)
    install(DIRECTORY server/web DESTINATION share/rpg-make-ts)
    install(FILES "${notices}" DESTINATION share/rpg-make-ts)
endif()
include(CTest)
if(BUILD_TESTING AND NOT RPG_PLAYER_ONLY)
    add_executable(rpg_store_tests tests/worldstore.cpp)
    target_link_libraries(rpg_store_tests PRIVATE rpg_core)
    add_test(NAME world_store COMMAND rpg_store_tests)
    if(UNIX)
        find_package(Python3 3.10 COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_test(NAME server_administration COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/server_admin.py" $<TARGET_FILE:RPGMakeTSServer>)
            add_test(NAME server_dashboard COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/server_panel.py" $<TARGET_FILE:RPGMakeTSServer>)
        endif()
    endif()
endif()
if(RPG_SERVER_ONLY)
    if(NOT UNIX)
        message(FATAL_ERROR "The dedicated server requires Linux or macOS.")
    endif()
    return()
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
target_sources(rpg_core PRIVATE src/tiles.cpp src/art.cpp src/play.cpp src/effects.cpp src/touch.cpp)
target_link_libraries(rpg_core PUBLIC Qt6::Widgets)
add_executable(RPGPlayer MACOSX_BUNDLE WIN32 src/player.cpp src/onlineplay.cpp)
target_compile_definitions(RPGPlayer PRIVATE RPG_PLAYER_ONLY)
target_link_libraries(RPGPlayer PRIVATE rpg_core)
set_target_properties(RPGPlayer PROPERTIES MACOSX_BUNDLE_BUNDLE_NAME "RPG Player"
    MACOSX_BUNDLE_GUI_IDENTIFIER "studio.rpgmakets.player")

set(desktop_apps RPGPlayer)
if(NOT RPG_PLAYER_ONLY)
    # Only the editor carries the dedicated server source kit and the developer lobby.
    add_library(rpg_editor STATIC src/scripteditor.cpp src/package.cpp src/exportdialog.cpp src/touchdialog.cpp
        src/editor.cpp src/canvas.cpp src/layerbar.cpp src/prefabs.cpp src/dialogs.cpp src/icons.cpp
        src/effectseditor.cpp src/onlineplay.cpp src/onlinecli.cpp)
    target_link_libraries(rpg_editor PUBLIC rpg_core)
    target_compile_definitions(rpg_editor PUBLIC RPG_VERSION="${PROJECT_VERSION}")
    if(NOT MSVC)
        target_compile_options(rpg_editor PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS cmake/ServerFiles.txt)
    file(STRINGS cmake/ServerFiles.txt server_files)
    qt_add_resources(rpg_editor server_kit PREFIX "/server-kit" BASE "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${server_files} ${game_scripts})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS cmake/MobileFiles.txt)
    file(STRINGS cmake/MobileFiles.txt mobile_files)
    qt_add_resources(rpg_editor mobile_player PREFIX "/mobile-kit" BASE "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${mobile_files} ${game_scripts})
    qt_add_resources(rpg_editor mobile_project PREFIX "/mobile-kit" BASE "${CMAKE_CURRENT_SOURCE_DIR}/mobile"
        FILES mobile/CMakeLists.txt mobile/README.md mobile/Build.command mobile/AppIcon.json
              mobile/AndroidManifest.xml.in mobile/Info.plist.in)
    qt_add_resources(rpg_editor mobile_vendor PREFIX "/mobile-kit/vendor" BASE "${CMAKE_CURRENT_BINARY_DIR}/downloads"
        FILES "${CMAKE_CURRENT_BINARY_DIR}/downloads/quickjs.tar.xz")
    add_executable(RPGMakeTS MACOSX_BUNDLE WIN32 src/main.cpp)
    target_link_libraries(RPGMakeTS PRIVATE rpg_editor)
    set_target_properties(RPGMakeTS PROPERTIES OUTPUT_NAME "RPG Make TS"
        MACOSX_BUNDLE_BUNDLE_NAME "RPG Make TS"
        MACOSX_BUNDLE_GUI_IDENTIFIER "studio.rpgmakets.editor")
    add_dependencies(RPGMakeTS RPGPlayer)
    list(APPEND desktop_apps RPGMakeTS)
    if(BUILD_TESTING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        add_executable(rpg_tests tests/tests.cpp tests/online.cpp tests/onlinegui.cpp tests/login.cpp
            tests/export.cpp tests/touch.cpp)
        set_target_properties(rpg_tests PROPERTIES AUTOMOC ON)
        target_link_libraries(rpg_tests PRIVATE rpg_editor Qt6::Test)
        add_dependencies(rpg_tests RPGPlayer)
        add_test(NAME rpg_make_ts COMMAND rpg_tests -platform offscreen)
        if(UNIX AND Python3_Interpreter_FOUND)
            add_test(NAME player_accounts COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/accounts.py" $<TARGET_FILE:RPGMakeTSServer> $<TARGET_FILE:RPGMakeTS>)
        endif()
    endif()
endif()

if(APPLE)
    add_executable(rpg_icon tools/appicon.cpp src/art.cpp)
    target_include_directories(rpg_icon PRIVATE src)
    target_link_libraries(rpg_icon PRIVATE Qt6::Widgets)
    set(icon "${CMAKE_CURRENT_BINARY_DIR}/RPGMakeTS.icns")
    add_custom_command(OUTPUT "${icon}"
        COMMAND rpg_icon "${CMAKE_CURRENT_BINARY_DIR}/RPGMakeTS.iconset"
        COMMAND iconutil -c icns "${CMAKE_CURRENT_BINARY_DIR}/RPGMakeTS.iconset" -o "${icon}"
        DEPENDS rpg_icon VERBATIM)
    add_custom_target(icon_assets DEPENDS "${icon}")
    set_source_files_properties("${icon}" "${notices}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    foreach(app IN LISTS desktop_apps)
        add_dependencies(${app} icon_assets)
        target_sources(${app} PRIVATE "${icon}" "${notices}")
        set_target_properties(${app} PROPERTIES
            MACOSX_BUNDLE_ICON_FILE "RPGMakeTS.icns"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
    endforeach()
endif()
