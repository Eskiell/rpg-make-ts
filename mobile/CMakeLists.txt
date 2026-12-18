cmake_minimum_required(VERSION 3.21)
project(RPGPlayer LANGUAGES C CXX)
include(GameConfig.cmake)
option(RPG_MOBILE_PREVIEW "Run this mobile project with a desktop Qt kit" OFF)
set(RPG_BUILD_NUMBER 1 CACHE STRING "Increment for each published build")

if((IOS AND NOT RPG_PLATFORM STREQUAL "ios") OR (ANDROID AND NOT RPG_PLATFORM STREQUAL "android"))
    message(FATAL_ERROR "This export targets ${RPG_PLATFORM}. Select the matching Qt kit or export again.")
elseif(NOT IOS AND NOT ANDROID AND NOT RPG_MOBILE_PREVIEW)
    message(FATAL_ERROR "Use the Qt for ${RPG_PLATFORM} qt-cmake script. See README.md.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network)

add_library(rpg_core STATIC
    src/scripts.cpp src/starter.cpp src/project.cpp src/storage.cpp src/online.cpp src/online.h
    src/tiles.cpp src/art.cpp src/effects.cpp src/play.cpp src/touch.cpp)
set_target_properties(rpg_core PROPERTIES AUTOMOC ON)
target_include_directories(rpg_core PUBLIC src)
target_compile_definitions(rpg_core PUBLIC RPG_PLAYER_ONLY RPG_MOBILE_BUILD)
target_link_libraries(rpg_core PUBLIC Qt6::Widgets Qt6::Network)
file(GLOB game_scripts CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/*.ts")
qt_add_resources(rpg_core game_scripts PREFIX "/scripts"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/scripts" FILES ${game_scripts})
# The editor has already emitted JavaScript and line maps for each TypeScript section and event.
set(RPG_PRECOMPILED_SCRIPTS ON)
configure_file(vendor/quickjs.tar.xz downloads/quickjs.tar.xz COPYONLY)
include(cmake/TypeScript.cmake)

qt_add_executable(RPGPlayer src/player.cpp src/onlineplay.cpp)
target_link_libraries(RPGPlayer PRIVATE rpg_core)
qt_add_resources(RPGPlayer game PREFIX "/" FILES Game.rpgw Scripts.json)
qt_add_resources(RPGPlayer licenses PREFIX "/" BASE "${CMAKE_CURRENT_BINARY_DIR}" FILES "${notices}")

# Keep the display name out of target names, paths, and Xcode build settings.
string(REPLACE "&" "&amp;" title "${RPG_GAME_TITLE}")
string(REPLACE "<" "&lt;" title "${title}")
string(REPLACE ">" "&gt;" title "${title}")
if(RPG_PLATFORM STREQUAL "ios")
    # Qt and the Xcode generator each process the plist as a template.
    string(REPLACE "$" "&#36;" title "${title}")
    string(REPLACE "@" "&#64;" title "${title}")
    if(RPG_ONLINE)
        set(local_network "<key>NSLocalNetworkUsageDescription</key><string>Connect to your game server on the local network.</string>")
    endif()
    configure_file(Info.plist.in Info.plist @ONLY)
    set(assets "${CMAKE_CURRENT_BINARY_DIR}/Assets.xcassets")
    configure_file(AppIcon.json "${assets}/AppIcon.appiconset/Contents.json" COPYONLY)
    configure_file(Icon.png "${assets}/AppIcon.appiconset/Icon.png" COPYONLY)
    if(IOS)
        set_source_files_properties("${assets}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        target_sources(RPGPlayer PRIVATE "${assets}")
        set_target_properties(RPGPlayer PROPERTIES
            MACOSX_BUNDLE TRUE
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Info.plist"
            MACOSX_BUNDLE_GUI_IDENTIFIER "${RPG_APP_ID}"
            XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${RPG_APP_ID}"
            XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
            XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
    endif()
elseif(RPG_PLATFORM STREQUAL "android")
    set(package "${CMAKE_CURRENT_BINARY_DIR}/android-package")
    if(RPG_ONLINE)
        # Qt's generic permissions also include external storage. The game is embedded.
        set(permissions [[<uses-permission android:name="android.permission.INTERNET"/>
    <uses-permission android:name="android.permission.ACCESS_NETWORK_STATE"/>]])
    endif()
    configure_file(AndroidManifest.xml.in "${package}/AndroidManifest.xml" @ONLY)
    configure_file(Icon.png "${package}/res/drawable-nodpi/game_icon.png" COPYONLY)
    string(REPLACE "\\" "\\\\" title "${title}")
    string(REPLACE "\"" "\\\"" title "${title}")
    file(MAKE_DIRECTORY "${package}/res/values")
    file(CONFIGURE OUTPUT "${package}/res/values/game.xml"
        CONTENT [[<resources><string name="game_title" formatted="false">"@title@"</string></resources>]] @ONLY)
    if(ANDROID)
        target_link_libraries(quickjs PRIVATE m)
        set(RPG_ANDROID_OPENSSL_DIR "" CACHE PATH "Android OpenSSL 3 shared libraries for this ABI")
        set_target_properties(RPGPlayer PROPERTIES
            QT_ANDROID_PACKAGE_SOURCE_DIR "${package}"
            QT_ANDROID_PACKAGE_NAME "${RPG_APP_ID}"
            QT_ANDROID_VERSION_NAME "${RPG_VERSION}"
            QT_ANDROID_VERSION_CODE "${RPG_BUILD_NUMBER}")
        if(RPG_ONLINE)
            foreach(lib IN ITEMS libcrypto_3.so libssl_3.so)
                if(NOT EXISTS "${RPG_ANDROID_OPENSSL_DIR}/${lib}")
                    message(FATAL_ERROR "Online login requires ${lib}. Set RPG_ANDROID_OPENSSL_DIR for ${ANDROID_ABI}. See README.md.")
                endif()
                set_property(TARGET RPGPlayer APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "${RPG_ANDROID_OPENSSL_DIR}/${lib}")
            endforeach()
        endif()
    endif()
else()
    message(FATAL_ERROR "Unknown mobile platform in GameConfig.cmake.")
endif()
