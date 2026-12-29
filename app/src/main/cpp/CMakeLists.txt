cmake_minimum_required(VERSION 3.22.1)

project(FIFA15Native)

add_library(
    fifa15
    SHARED
    native-lib.cpp
)

target_compile_features(fifa15 PRIVATE cxx_std_17)
