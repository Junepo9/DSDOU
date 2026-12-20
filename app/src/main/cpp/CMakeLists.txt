cmake_minimum_required(VERSION 3.22.1)
project(DSDOU LANGUAGES CXX)
get_filename_component(DSDOU_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../.." ABSOLUTE)
add_library(dsdou SHARED
 jni/jni_bridge.cpp core/emulator.cpp core/smoke_test.cpp core/audio/audio_backend.cpp ${DSDOU_ROOT}/tests/fixtures/synthetic_homebrew.cpp
 core/cpu/arm9/arm9_state.cpp core/cpu/arm7/arm7_state.cpp
 core/memory/region.cpp core/memory/mmio.cpp core/memory/memory_bus.cpp core/memory/ds_memory_map.cpp
 core/rom/nds_header.cpp core/rom/rom_image.cpp core/loader/homebrew_loader.cpp
 core/cpu/interpreter/arm_decode.cpp core/cpu/interpreter/thumb_decode.cpp core/cpu/interpreter/interpreter.cpp
 core/scheduler/deterministic_scheduler.cpp core/display/display_timing.cpp core/gpu/software_renderer.cpp core/gpu/geometry_engine.cpp core/interrupts/irq_controller.cpp core/interrupts/ipc_controller.cpp core/peripherals/timer_bank.cpp core/peripherals/dma_controller.cpp core/bios/bios_hle.cpp)
target_include_directories(dsdou PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core ${DSDOU_ROOT})
target_compile_features(dsdou PRIVATE cxx_std_17)
target_compile_options(dsdou PRIVATE -Wall -Wextra -Wpedantic)
find_library(log-lib log)
find_library(android-lib android)
find_library(aaudio-lib aaudio)
find_library(z-lib z)
target_link_libraries(dsdou PRIVATE ${log-lib} ${android-lib} ${aaudio-lib} ${z-lib})
