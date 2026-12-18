cmake_minimum_required(VERSION 3.22.1)
project(DSDOU LANGUAGES CXX)

add_library(dsdou SHARED
    jni/jni_bridge.cpp
    core/emulator.cpp
)

target_include_directories(dsdou PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)

target_compile_features(dsdou PRIVATE cxx_std_17)
target_compile_options(dsdou PRIVATE -Wall -Wextra -Wpedantic)

find_library(log-lib log)
find_library(android-lib android)

target_link_libraries(dsdou PRIVATE
    ${log-lib}
    ${android-lib}
)
