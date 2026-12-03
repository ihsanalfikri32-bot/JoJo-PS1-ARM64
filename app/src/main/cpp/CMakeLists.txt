cmake_minimum_required(VERSION 3.22.1)
project("jojops1port")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(
    jojops1port
    SHARED
    VideoDriver.cpp
    GraphicsSettings.cpp
    EngineState.cpp
    CheatManager.cpp
    JniBridge.cpp
)

find_library(log-lib log)
find_library(android-lib android)
find_library(egl-lib EGL)
find_library(gles3-lib GLESv3)
find_library(vulkan-lib vulkan)

target_link_libraries(
    jojops1port
    ${log-lib}
    ${android-lib}
    ${egl-lib}
    ${gles3-lib}
    ${vulkan-lib}
)
