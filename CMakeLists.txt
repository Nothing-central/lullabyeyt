cmake_minimum_required(VERSION 3.16)
project(lullabyeyt VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Find Dependencies
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

# Vendored JavaScript engine (quickjs-ng). The yt-dlp challenge solver runs
# inside it, so the shared library can decode `sig`/`n` without Python/Node.
add_library(lby-quickjs STATIC
    thirdparty/quickjs/quickjs.c
    thirdparty/quickjs/libregexp.c
    thirdparty/quickjs/libunicode.c
    thirdparty/quickjs/cutils.c
    thirdparty/quickjs/xsum.c
)
target_include_directories(lby-quickjs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/quickjs)
target_link_libraries(lby-quickjs PUBLIC m)
if(NOT WIN32)
    target_link_libraries(lby-quickjs PUBLIC Threads::Threads)
endif()

# Embed yt-dlp's bundled solver script into the binary.
set(LBY_SOLVER_JS ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/js/yt_solver.bundle.js)
set(LBY_SOLVER_CPP ${CMAKE_CURRENT_BINARY_DIR}/gen/yt_solver_bundle.cpp)
add_custom_command(
    OUTPUT ${LBY_SOLVER_CPP}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/gen
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.py
            ${LBY_SOLVER_JS} ${LBY_SOLVER_CPP} lby_yt_solver_bundle
    DEPENDS ${LBY_SOLVER_JS} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.py
    COMMENT "Embedding yt-dlp JS solver bundle"
)

# Include Directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/main
    ${CMAKE_CURRENT_SOURCE_DIR}/api
    ${CMAKE_CURRENT_SOURCE_DIR}/logic
    ${CMAKE_CURRENT_SOURCE_DIR}/extrators
    ${CMAKE_CURRENT_SOURCE_DIR}/services
    ${CMAKE_CURRENT_SOURCE_DIR}/hooks
    ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty
)

# Core Sources
set(CORE_SOURCES
    api/innertube.cpp
    api/player_js.cpp
    logic/js_solver.cpp
    logic/stream_resolver.cpp
    logic/ntoken.cpp
    logic/url_builder.cpp
    extrators/search_extractor.cpp
    extrators/player_extractor.cpp
    extrators/browse_extractor.cpp
    extrators/playlist_extractor.cpp
    extrators/format_picker.cpp
    services/caption_fetcher.cpp
    services/downloader.cpp
    services/download_manager.cpp
    services/http_server.cpp
    main/lullabye.cpp
    android/jni_bridge.cpp
    ${LBY_SOLVER_CPP}
)

# 1. Shared Library (liblullabyeyt.so / lullabyeyt.dll)
add_library(lullabyeyt SHARED
    ${CORE_SOURCES}
    win/dll_exports.cpp
)
target_link_libraries(lullabyeyt PRIVATE lby-quickjs CURL::libcurl Threads::Threads)
target_compile_definitions(lullabyeyt PRIVATE LBY_BUILD_DLL)

# 2. Static Library (liblullabyeyt.a)
add_library(lullabyeyt-static STATIC
    ${CORE_SOURCES}
)
target_link_libraries(lullabyeyt-static PUBLIC lby-quickjs CURL::libcurl Threads::Threads)

# 3. Linux / Desktop Service Daemon
add_executable(lullabyeyt-daemon
    linux/service_daemon.cpp
)
target_link_libraries(lullabyeyt-daemon PRIVATE lullabyeyt-static CURL::libcurl Threads::Threads)

# 4. Verification / Test CLI executable
add_executable(lullabye-cli
    main/cli_main.cpp
)
target_link_libraries(lullabye-cli PRIVATE lullabyeyt-static CURL::libcurl Threads::Threads)

# 5. Unit Tests
add_executable(unit-tests
    tests/unit_tests.cpp
)
target_link_libraries(unit-tests PRIVATE lullabyeyt-static CURL::libcurl Threads::Threads)


# Installation targets
include(GNUInstallDirs)
install(TARGETS lullabyeyt lullabyeyt-static lullabyeyt-daemon
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(FILES android/jni_bridge.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/lullabyeyt)
install(DIRECTORY main/ api/ logic/ extrators/ services/ hooks/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/lullabyeyt
    FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h"
)

# CPack configuration for .deb generation
set(CPACK_PACKAGE_NAME "lullabyeyt")
set(CPACK_PACKAGE_VENDOR "LullabyeYT")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Cross-platform native YouTube client and scraping library")
set(CPACK_PACKAGE_VERSION "1.0.0")
set(CPACK_GENERATOR "DEB")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Moonbug")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libcurl4")
include(CPack)
