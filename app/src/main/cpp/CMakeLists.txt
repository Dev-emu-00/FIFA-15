cmake_minimum_required(VERSION 3.22.1)

project(FIFA15 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(FIFA15_NATIVE_SOURCES
    native-lib.cpp
    runtime/arm64_runtime.cpp
    runtime/xbox_kernel.cpp
    runtime/xex_loader.cpp
    graphics/vulkan_renderer.cpp
    audio/audio_runtime.cpp
)

add_library(
    fifa15
    SHARED
    ${FIFA15_NATIVE_SOURCES}
)

target_include_directories(
    fifa15
    PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime
    ${CMAKE_CURRENT_SOURCE_DIR}/graphics
    ${CMAKE_CURRENT_SOURCE_DIR}/audio
)

target_compile_options(
    fifa15
    PRIVATE
    -Wall
    -Wextra
)

find_library(
    android-lib
    android
)

find_library(
    log-lib
    log
)

target_link_libraries(
    fifa15
    PRIVATE
    ${android-lib}
    ${log-lib}
)
