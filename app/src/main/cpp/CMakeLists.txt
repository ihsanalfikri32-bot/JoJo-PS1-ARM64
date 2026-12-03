cmake_minimum_required(VERSION 3.22.1)
project("jojo_ps1")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(
    jojo_ps1
    SHARED
    main_bridge.cpp
    ps1_engine.cpp
    gles3_renderer.cpp
    vulkan_renderer.cpp
)

find_library(log-lib log)
find_library(android-lib android)
find_library(egl-lib EGL)
find_library(gles3-lib GLESv3)
find_library(opensles-lib OpenSLES)
find_library(dl-lib dl)

target_link_libraries(
    jojo_ps1
    ${log-lib}
    ${android-lib}
    ${egl-lib}
    ${gles3-lib}
    ${opensles-lib}
    ${dl-lib}
)
