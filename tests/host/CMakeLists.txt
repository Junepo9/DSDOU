cmake_minimum_required(VERSION 3.22)
project(DSDOUHostTests LANGUAGES CXX)
include(FetchContent)
# Catch2 v3, Boost Software License 1.0 (BSL-1.0).
FetchContent_Declare(Catch2 URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.7.1.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
find_package(ZLIB REQUIRED)
set(CORE ../../app/src/main/cpp/core)
set(DSDOU_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
add_executable(dsdou_host_tests
 main.cpp
 p3_tests.cpp
 p4_tests.cpp
 p5_tests.cpp
 p6_tests.cpp
 p7_tests.cpp
 p8_tests.cpp
 p9_tests.cpp
 p10_tests.cpp
 p11_tests.cpp
 p13_tests.cpp
 p15_tests.cpp
 p24_tests.cpp
 p29_tests.cpp
 ${CORE}/peripherals/timer_bank.cpp ${CORE}/peripherals/dma_controller.cpp ${CORE}/bios/bios_hle.cpp
 ${DSDOU_ROOT}/tests/fixtures/synthetic_homebrew.cpp
 ${CORE}/cpu/arm9/arm9_state.cpp
 ${CORE}/cpu/arm7/arm7_state.cpp
 ${CORE}/memory/region.cpp ${CORE}/memory/mmio.cpp ${CORE}/memory/memory_bus.cpp ${CORE}/memory/ds_memory_map.cpp
 ${CORE}/rom/nds_header.cpp ${CORE}/rom/rom_image.cpp ${CORE}/loader/homebrew_loader.cpp
 ${CORE}/cpu/interpreter/arm_decode.cpp ${CORE}/cpu/interpreter/thumb_decode.cpp ${CORE}/cpu/interpreter/interpreter.cpp
 ${CORE}/scheduler/deterministic_scheduler.cpp ${CORE}/interrupts/irq_controller.cpp ${CORE}/interrupts/ipc_controller.cpp
 ${CORE}/emulator.cpp ${CORE}/smoke_test.cpp ${CORE}/audio/audio_backend.cpp ${CORE}/display/display_timing.cpp ${CORE}/gpu/software_renderer.cpp ${CORE}/gpu/geometry_engine.cpp)
target_include_directories(dsdou_host_tests PRIVATE ${CORE} ${DSDOU_ROOT})
target_compile_features(dsdou_host_tests PRIVATE cxx_std_17)
target_compile_definitions(dsdou_host_tests PRIVATE DSDOU_ENABLE_DIAGNOSTICS_DEFAULT=1)
target_link_libraries(dsdou_host_tests PRIVATE Catch2::Catch2WithMain ZLIB::ZLIB)
include(CTest)
include(Catch)
catch_discover_tests(dsdou_host_tests)
