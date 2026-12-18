cmake_minimum_required(VERSION 3.22)
project(DSDOUHostTests LANGUAGES CXX)
include(FetchContent)
# Catch2 v3, Boost Software License 1.0 (BSL-1.0).
FetchContent_Declare(Catch2 URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.7.1.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(Catch2)
set(CORE ../../app/src/main/cpp/core)
add_executable(dsdou_host_tests
 main.cpp
 ${CORE}/cpu/arm9/arm9_state.cpp
 ${CORE}/cpu/arm7/arm7_state.cpp
 ${CORE}/memory/region.cpp ${CORE}/memory/mmio.cpp ${CORE}/memory/memory_bus.cpp
 ${CORE}/cpu/interpreter/arm_decode.cpp ${CORE}/cpu/interpreter/thumb_decode.cpp ${CORE}/cpu/interpreter/interpreter.cpp
 ${CORE}/smoke_test.cpp)
target_include_directories(dsdou_host_tests PRIVATE ${CORE})
target_compile_features(dsdou_host_tests PRIVATE cxx_std_17)
target_link_libraries(dsdou_host_tests PRIVATE Catch2::Catch2WithMain)
include(CTest)
include(Catch)
catch_discover_tests(dsdou_host_tests)
