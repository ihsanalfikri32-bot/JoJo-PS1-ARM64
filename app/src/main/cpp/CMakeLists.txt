cmake_minimum_required(VERSION 3.18.1)
project("native-lib")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(
    native-lib
    SHARED
    native-lib.cpp
)

# Dukungan halaman memori 16 KB untuk Android 15 / 16+ sekaligus tetap kompatibel dengan Android lama (4 KB)
target_link_options(native-lib PRIVATE "-Wl,-z,max-page-size=16384")

find_library(log-lib log)
find_library(android-lib android)
find_library(egl-lib EGL)
find_library(gles3-lib GLESv3)
find_library(opensles-lib OpenSLES)

# libvulkan.so tidak di-link secara statis agar APK tetap berjalan lancar di Android 5.0/6.0 tanpa Vulkan
target_link_libraries(
    native-lib
    ${log-lib}
    ${android-lib}
    ${egl-lib}
    ${gles3-lib}
    ${opensles-lib}
)
