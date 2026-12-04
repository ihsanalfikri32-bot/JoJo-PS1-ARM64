cmake_minimum_required(VERSION 3.22.1)
project("jojo_psx_native")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(
    native-lib
    SHARED
    native-lib.cpp
)

target_include_directories(
    native-lib
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

find_library(log-lib log)
find_library(glesv2-lib GLESv2)
find_library(opensles-lib OpenSLES)

target_link_libraries(
    native-lib
    ${log-lib}
    ${glesv2-lib}
    ${opensles-lib}
    dl
)
