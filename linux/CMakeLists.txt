# Linux daemon and shared library CMakeLists.txt
cmake_minimum_required(VERSION 3.16)
project(lullabyeyt_linux LANGUAGES C CXX)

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
find_package(Threads REQUIRED)

add_library(lullabyeyt SHARED
    ../android/jni_bridge.cpp
    ../api/innertube.cpp
    ../logic/ntoken.cpp
    ../logic/url_builder.cpp
    ../extrators/search_extractor.cpp
    ../extrators/player_extractor.cpp
    ../extrators/browse_extractor.cpp
    ../extrators/format_picker.cpp
    ../services/caption_fetcher.cpp
    ../services/downloader.cpp
    ../services/download_manager.cpp
    ../services/http_server.cpp
    ../main/lullabye.cpp
)
target_link_libraries(lullabyeyt PRIVATE CURL::libcurl Threads::Threads)

add_executable(lullabyeyt-daemon
    service_daemon.cpp
)
target_link_libraries(lullabyeyt-daemon PRIVATE lullabyeyt CURL::libcurl Threads::Threads)
