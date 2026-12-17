# Keep compiler sources and the game VM in the build directory.
function(fetch_source name url sha256 root)
    set(archive "${CMAKE_CURRENT_BINARY_DIR}/downloads/${name}")
    if(NOT EXISTS "${archive}")
        file(DOWNLOAD "${url}" "${archive}.part" TLS_VERIFY ON EXPECTED_HASH "SHA256=${sha256}")
        file(RENAME "${archive}.part" "${archive}")
    endif()
    file(SHA256 "${archive}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Unexpected checksum for ${archive}")
    endif()
    if(NOT EXISTS "${root}/.source-${sha256}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/deps")
        file(TOUCH "${root}/.source-${sha256}")
    endif()
endfunction()

set(qjs "${CMAKE_CURRENT_BINARY_DIR}/deps/quickjs-2025-09-13")
set(ts "${CMAKE_CURRENT_BINARY_DIR}/deps/package")
fetch_source(quickjs.tar.xz https://bellard.org/quickjs/quickjs-2025-09-13-2.tar.xz
    996c6b5018fc955ad4d06426d0e9cb713685a00c825aa5c0418bd53f7df8b0b4 "${qjs}")
fetch_source(typescript.tgz https://registry.npmjs.org/typescript/-/typescript-5.9.3.tgz
    10e108c9cf7d5f2879053dff18515fb405abf2ccef63eaaf017d9c571687a1d3 "${ts}")

add_library(quickjs STATIC "${qjs}/quickjs.c" "${qjs}/libregexp.c" "${qjs}/libunicode.c"
    "${qjs}/cutils.c" "${qjs}/dtoa.c")
# Isolate the public header so QuickJS's VERSION file cannot shadow C++ <version>.
configure_file("${qjs}/quickjs.h" "${CMAKE_CURRENT_BINARY_DIR}/include/quickjs.h" COPYONLY)
target_include_directories(quickjs SYSTEM PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_definitions(quickjs PRIVATE _GNU_SOURCE CONFIG_VERSION="2025-09-13")
if(NOT MSVC)
    target_compile_options(quickjs PRIVATE -fwrapv -funsigned-char)
endif()
target_link_libraries(rpg_core PRIVATE quickjs)

file(GLOB ts_libs "${ts}/lib/lib.es*.d.ts" "${ts}/lib/lib.decorators*.d.ts")
qt_add_resources(rpg_core compiler PREFIX "/ts" BASE "${ts}/lib" FILES "${ts}/lib/typescript.js" ${ts_libs})
file(READ "${qjs}/LICENSE" qjs_license)
file(READ "${ts}/LICENSE.txt" ts_license)
file(READ "${ts}/ThirdPartyNoticeText.txt" ts_notices)
set(notices "${CMAKE_CURRENT_BINARY_DIR}/ThirdPartyNotices.txt")
file(CONFIGURE OUTPUT "${notices}" CONTENT "QuickJS\n@qjs_license@\nTypeScript\n@ts_license@\n@ts_notices@" @ONLY)
