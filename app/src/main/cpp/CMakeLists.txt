cmake_minimum_required(VERSION 3.22.1)

project("psxcore" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(
    psxcore
    SHARED
    psx_bios_loader.cpp
    psx_renderer.cpp
    psx_audio.cpp
    native_bridge.cpp
)

target_include_directories(
    psxcore
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(
    psxcore
    PRIVATE
    -Wall
    -Wextra
    $<$<CONFIG:Release>:-O3>
)

find_library(log-lib log)
find_library(android-lib android)
find_library(gles2-lib GLESv2)
find_library(aaudio-lib aaudio)

target_link_libraries(
    psxcore
    ${log-lib}
    ${android-lib}
    ${gles2-lib}
    ${aaudio-lib}
    dl
)
