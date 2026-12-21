#include <catch2/catch_test_macros.hpp>
#include "emulator.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <cstdint>
#include <vector>

namespace {
void put16(std::vector<uint8_t>& bytes, std::size_t at, uint16_t value) { bytes[at] = uint8_t(value); bytes[at + 1] = uint8_t(value >> 8); }
void put32(std::vector<uint8_t>& bytes, std::size_t at, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[at + i] = uint8_t(value >> (i * 8));
}
uint16_t crc16(const uint8_t* data, std::size_t size) {
    uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc & 1u) ? uint16_t((crc >> 1) ^ 0xA001u) : uint16_t(crc >> 1);
    }
    return crc;
}
}

TEST_CASE("P15 diagnostics retain the instruction that first loads an invalid ARM9 SP", "[p15][cpu][diagnostics]") {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    put32(image, 0x4000, 0xE59FD004u); // LDR sp, [pc, #4] -> literal at 0x0200000C
    put32(image, 0x4004, 0xE28DD010u); // ADD sp, sp, #16 (second invalid SP write)
    put32(image, 0x4008, 0xE24DD010u); // SUB sp, sp, #16 (restore the original bad SP)
    put32(image, 0x400C, 0x0B003D00u);
    put32(image, 0x4010, 0xE59F0004u); // LDR r0, [pc, #4] -> Thumb entry | 1
    put32(image, 0x4014, 0xE12FFF10u); // BX r0
    put32(image, 0x4018, 0xE1A00000u);
    put32(image, 0x401C, 0x02000021u);
    put16(image, 0x4020, 0xB570u); // Thumb PUSH {r4,r5,r6,lr}; must abort using the bad SP
    put16(image, 0x4022, 0xE7FEu);
    put32(image, 0x15E, 0);
    const uint16_t crc = crc16(image.data(), 0x15E);
    image[0x15E] = uint8_t(crc);
    image[0x15F] = uint8_t(crc >> 8);

    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    REQUIRE(diagnostics.find("ARM9_RESET_SP=0x02400000") != std::string::npos);
    REQUIRE(diagnostics.find("ARM9_SP_CHANGE_RING count=3") != std::string::npos);
    REQUIRE(diagnostics.find("ARM9_LAST_BAD_SP_CHANGE=pc=0x2000000 opcode=0xE59FD004") != std::string::npos);
    REQUIRE(diagnostics.find("pc=0x2000000 opcode=0xE59FD004 mode=0x13 thumb=0 old_sp=0x2400000 new_sp=0xB003D00") != std::string::npos);
    REQUIRE(diagnostics.find("pc=0x2000004 opcode=0xE28DD010 mode=0x13 thumb=0 old_sp=0xB003D00 new_sp=0xB003D10") != std::string::npos);
    REQUIRE(diagnostics.find("pc=0x2000008 opcode=0xE24DD010 mode=0x13 thumb=0 old_sp=0xB003D10 new_sp=0xB003D00") != std::string::npos);
    REQUIRE(diagnostics.find("ARM9_INSTRUCTION_TRACE") != std::string::npos);
    REQUIRE(diagnostics.find("ARM9_ABORT_ORIGIN_OPCODE=0x0000B570") != std::string::npos);
    REQUIRE(diagnostics.find("ARM9_ABORT_ORIGIN_THUMB=1") != std::string::npos);
    REQUIRE(diagnostics.find("ARM9_ABORT_ADDRESS=0x0B003CF0") != std::string::npos);
    REQUIRE(diagnostics.find("pc=0x2000020 opcode=0xB570 mode=0x13 sp=0xB003D00 thumb=1") != std::string::npos);
    emulator.stop();
    emulator.shutdown();
}
