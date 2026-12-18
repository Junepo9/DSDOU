#include <catch2/catch_test_macros.hpp>
#include "memory/ds_memory_map.h"
#include <cstdint>

using namespace dsdou;

TEST_CASE("P6 VRAM bank A moves between Engine A BG and LCDC address windows") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t value = 0;

    // A bank is not visible to the BG engine while disabled.
    REQUIRE_FALSE(bus.read16(0x06000000, value, memory::CpuArm9));

    REQUIRE(bus.write8(0x04000240, 0x81, memory::CpuArm9)); // A: enabled, MST=1, BG-A, OFS=0
    REQUIRE(bus.write16(0x06000000, 0x1357, memory::CpuArm9));
    REQUIRE(bus.read16(0x06000000, value, memory::CpuArm9));
    REQUIRE(value == 0x1357);

    // Remapping the same physical bank to LCDC removes it from BG space.
    REQUIRE(bus.write8(0x04000240, 0x80, memory::CpuArm9)); // A: enabled, MST=0, LCDC
    REQUIRE_FALSE(bus.read16(0x06000000, value, memory::CpuArm9));
    REQUIRE(bus.read16(0x06800000, value, memory::CpuArm9));
    REQUIRE(value == 0x1357);
}

TEST_CASE("P6 VRAM banks A and B occupy distinct Engine A BG offsets") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t a = 0, b = 0;

    REQUIRE(bus.write8(0x04000240, 0x81, memory::CpuArm9)); // A -> BG offset 0
    REQUIRE(bus.write8(0x04000241, 0x89, memory::CpuArm9)); // B -> BG offset 1
    REQUIRE(bus.write16(0x06000000, 0xAAAA, memory::CpuArm9));
    REQUIRE(bus.write16(0x06020000, 0xBBBB, memory::CpuArm9));
    REQUIRE(bus.read16(0x06000000, a, memory::CpuArm9));
    REQUIRE(bus.read16(0x06020000, b, memory::CpuArm9));
    REQUIRE(a == 0xAAAA);
    REQUIRE(b == 0xBBBB);
}

TEST_CASE("P6 Engine B BG and OBJ windows require their documented physical banks") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t value = 0;

    REQUIRE_FALSE(bus.read16(0x06200000, value, memory::CpuArm9));
    REQUIRE_FALSE(bus.read16(0x06600000, value, memory::CpuArm9));

    REQUIRE(bus.write8(0x04000242, 0x84, memory::CpuArm9)); // C: enabled, MST=4, Engine B BG
    REQUIRE(bus.write8(0x04000243, 0x84, memory::CpuArm9)); // D: enabled, MST=4, Engine B OBJ
    REQUIRE(bus.write16(0x06200000, 0x2468, memory::CpuArm9));
    REQUIRE(bus.write16(0x06600000, 0x369C, memory::CpuArm9));
    REQUIRE(bus.read16(0x06200000, value, memory::CpuArm9));
    REQUIRE(value == 0x2468);
    REQUIRE(bus.read16(0x06600000, value, memory::CpuArm9));
    REQUIRE(value == 0x369C);
}

TEST_CASE("P6 unsupported VRAM bank function does not alias a graphics window") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t value = 0;

    REQUIRE_FALSE(bus.write8(0x04000240, 0x87, memory::CpuArm9)); // A: reserved MST=7 is rejected
    REQUIRE_FALSE(bus.read16(0x06000000, value, memory::CpuArm9));
    REQUIRE_FALSE(bus.read16(0x06800000, value, memory::CpuArm9));
}

TEST_CASE("P6 Engine B display control remains isolated from Engine A") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    constexpr uint32_t engineA = (1u << 16) | (1u << 8);
    constexpr uint32_t engineB = (1u << 16) | (1u << 9);
    uint32_t a = 0, b = 0;

    REQUIRE(bus.write32(0x04000000, engineA, memory::CpuArm9));
    REQUIRE(bus.write32(0x04001000, engineB, memory::CpuArm9));
    REQUIRE(bus.read32(0x04000000, a, memory::CpuArm9));
    REQUIRE(bus.read32(0x04001000, b, memory::CpuArm9));
    REQUIRE(a == engineA);
    REQUIRE(b == engineB);
}
