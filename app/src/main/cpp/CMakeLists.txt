cmake_minimum_required(VERSION 3.22.1)
project("jojo_ps1")

add_library(
    jojo_ps1
    SHARED
    main_bridge.cpp
    gles3_renderer.cpp
    ps1_engine.cpp
)

find_library(log-lib log)
find_library(android-lib android)
find_library(gles3-lib GLESv3)
find_library(egl-lib EGL)
find_library(opensles-lib OpenSLES)

target_link_libraries(
    jojo_ps1
    ${android-lib}
    ${log-lib}
    ${gles3-lib}
    ${egl-lib}
    ${opensles-lib}
    dl
)
