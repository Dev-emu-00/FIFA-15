cmake_minimum_required(VERSION 3.22.1)

project(FIFA15Analyzer LANGUAGES CXX)

add_library(
    fifa15_analyzer
    SHARED
    native-lib.cpp
)

target_compile_features(
    fifa15_analyzer
    PRIVATE
    cxx_std_17
)

target_compile_options(
    fifa15_analyzer
    PRIVATE
    -Wall
    -Wextra
)
