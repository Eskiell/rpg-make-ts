# Build a private CLI for both bundles. Never install into the user's system.
cmake_minimum_required(VERSION 3.21)
set(version "8.5.14")
set(hash "1aa2b57cb65747377cb76c54c21780b6fb5b1906af431f8e2812e5ab3435e17e")
set(root "${CMAKE_CURRENT_BINARY_DIR}/php-${version}")
set(archive "${root}.tar.xz")
file(DOWNLOAD "https://www.php.net/distributions/php-${version}.tar.xz" "${archive}"
    EXPECTED_HASH "SHA256=${hash}" TLS_VERIFY ON)
if(NOT EXISTS "${root}/configure")
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
endif()
set(options --disable-all --enable-cli --disable-phpdbg --disable-cgi
    --disable-opcache-jit --without-pcre-jit --without-pear
    --enable-mbstring --disable-mbregex --enable-tokenizer)
if(NOT EXISTS "${root}/Makefile")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "CC=${compiler}" "CFLAGS=-O2 -g0"
        ./configure ${options} WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY)
endif()
find_program(make_tool NAMES gmake make REQUIRED)
execute_process(COMMAND "${make_tool}" -j 7 cli WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY)

file(MAKE_DIRECTORY runtime)
file(COPY "${root}/sapi/cli/php" DESTINATION runtime)
set(notices "PHP ${version}\nhttps://www.php.net/distributions/php-${version}.tar.xz\n")
foreach(path LICENSE Zend/LICENSE Zend/asm/LICENSE TSRM/LICENSE ext/date/lib/LICENSE.rst
             ext/mbstring/libmbfl/LICENSE ext/lexbor/LICENSE ext/standard/libavifinfo/LICENSE)
    file(READ "${root}/${path}" license)
    string(APPEND notices "\n${path}\n\n${license}\n")
endforeach()
file(READ "${root}/ext/pcre/pcre2lib/pcre2_compile.c" pcre LIMIT 4096)
string(FIND "${pcre}" "#ifdef" end)
string(SUBSTRING "${pcre}" 0 ${end} license)
file(WRITE runtime/PHP-Notices.txt "${notices}\n${license}")
