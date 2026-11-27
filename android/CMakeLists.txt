# Standalone Android NDK CMakeLists.txt
cmake_minimum_required(VERSION 3.16)
project(lullabyeyt_android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_SOURCE_DIR}/../main
    ${CMAKE_CURRENT_SOURCE_DIR}/../api
    ${CMAKE_CURRENT_SOURCE_DIR}/../logic
    ${CMAKE_CURRENT_SOURCE_DIR}/../extrators
    ${CMAKE_CURRENT_SOURCE_DIR}/../services
    ${CMAKE_CURRENT_SOURCE_DIR}/../hooks
    ${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty
)

find_package(CURL REQUIRED)

# JavaScript engine for the yt-dlp signature/n solver. It is compiled into
# liblullabyeyt.so like any other source — no separate .so to ship, no JNI
# surface of its own, no external runtime on the device.
add_library(lby-quickjs STATIC
    ../thirdparty/quickjs/quickjs.c
    ../thirdparty/quickjs/libregexp.c
    ../thirdparty/quickjs/libunicode.c
    ../thirdparty/quickjs/cutils.c
    ../thirdparty/quickjs/xsum.c
)
target_include_directories(lby-quickjs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/quickjs)
target_link_libraries(lby-quickjs PUBLIC m)

# The solver script is embedded as a byte array generated at configure time.
set(LBY_SOLVER_JS ${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/js/yt_solver.bundle.js)
set(LBY_SOLVER_CPP ${CMAKE_CURRENT_BINARY_DIR}/gen/yt_solver_bundle.cpp)
add_custom_command(
    OUTPUT ${LBY_SOLVER_CPP}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/gen
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/embed_file.py
            ${LBY_SOLVER_JS} ${LBY_SOLVER_CPP} lby_yt_solver_bundle
    DEPENDS ${LBY_SOLVER_JS} ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/embed_file.py
    COMMENT "Embedding yt-dlp JS solver bundle"
)

add_library(lullabyeyt SHARED
    jni_bridge.cpp
    ../api/innertube.cpp
    ../api/player_js.cpp
    ../logic/js_solver.cpp
    ../logic/stream_resolver.cpp
    ../logic/ntoken.cpp
    ../logic/url_builder.cpp
    ../extrators/search_extractor.cpp
    ../extrators/player_extractor.cpp
    ../extrators/browse_extractor.cpp
    ../extrators/playlist_extractor.cpp
    ../extrators/format_picker.cpp
    ../services/caption_fetcher.cpp
    ../services/downloader.cpp
    ../services/download_manager.cpp
    ../main/lullabye.cpp
    ${LBY_SOLVER_CPP}
)

target_link_libraries(lullabyeyt PRIVATE lby-quickjs CURL::libcurl)
