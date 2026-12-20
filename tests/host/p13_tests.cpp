#include <catch2/catch_test_macros.hpp>
#include "cpu/interpreter/interpreter.h"
#include "emulator.h"
#include "loader/homebrew_loader.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <cstdint>
#include <vector>

namespace {
void put16(std::vector<uint8_t>& bytes, std::size_t at, uint16_t value) {
    bytes[at] = uint8_t(value);
    bytes[at + 1] = uint8_t(value >> 8);
}
void put32(std::vector<uint8_t>& bytes, std::size_t at, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[at + i] = uint8_t(value >> (i * 8));
}
uint16_t headerCrc(const uint8_t* bytes, std::size_t size) {
    uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc & 1u) ? uint16_t((crc >> 1) ^ 0xA001u) : uint16_t(crc >> 1);
    }
    return crc;
}
std::vector<uint8_t> makeArm7ThumbVblankWaitImage() {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    image.resize(0x8040, 0);
    put32(image, 0x3C, 0x40);
    put32(image, 0x80, uint32_t(image.size()));
    const uint32_t armCode[] = {
        0xE59F0018u, // LDR r0, [pc, #24] -> DISPSTAT7
        0xE3A01008u, // MOV r1, #8 (VBlank IRQ enable)
        0xE1C010B0u, // STRH r1, [r0]
        0xE59F0010u, // LDR r0, [pc, #16] -> IE
        0xE3A01001u, // MOV r1, #1 (VBlank IRQ)
        0xE5801000u, // STR r1, [r0]
        0xE59F0008u, // LDR r0, [pc, #8] -> Thumb entry | 1
        0xE12FFF10u, // BX r0
        0x04000004u, // DISPSTAT7
        0x04000210u, // IE
        0x0380002Du, // Thumb code at 0x0380002C
    };
    for (std::size_t i = 0; i < sizeof(armCode) / sizeof(armCode[0]); ++i)
        put32(image, 0x8000 + i * 4, armCode[i]);
    put16(image, 0x8000 + 0x2C, 0xDF05u); // Thumb SWI VBlankIntrWait
    put16(image, 0x8000 + 0x2E, 0xE7FEu); // B .
    put16(image, 0x15E, headerCrc(image.data(), 0x15E));
    return image;
}
}

TEST_CASE("P13 default homebrew stacks support Thumb PUSH on both CPUs", "[p13][cpu][stack]") {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    image[0x4000] = 0x70; image[0x4001] = 0xB5; // PUSH {r4,r5,r6,lr}
    image[0x8000] = 0x70; image[0x8001] = 0xB5;

    dsdou::loader::HomebrewMachine machine;
    REQUIRE(dsdou::loader::loadHomebrewImage(image.data(), image.size(), machine));
    REQUIRE(machine.arm9.r[13] == 0x02400000u);
    REQUIRE(machine.arm7.r[13] == 0x03810000u);

    auto verifyPush = [](auto& cpu, dsdou::memory::MemoryBus& bus,
                         dsdou::memory::AccessKind access, uint32_t expectedTop) {
        cpu.setThumbMode(true);
        cpu.r[15] = expectedTop == 0x02400000u ? 0x02000000u : 0x03800000u;
        cpu.r[4] = 0x44444444u; cpu.r[5] = 0x55555555u;
        cpu.r[6] = 0x66666666u; cpu.r[14] = 0xEEEEEEEEu;
        const auto step = dsdou::cpu::interp::stepArm(cpu, bus, access);
        REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Ok);
        REQUIRE(cpu.r[13] == expectedTop - 16u);
        uint32_t value = 0;
        REQUIRE(bus.read32(expectedTop - 16u, value, access)); REQUIRE(value == 0x44444444u);
        REQUIRE(bus.read32(expectedTop - 12u, value, access)); REQUIRE(value == 0x55555555u);
        REQUIRE(bus.read32(expectedTop - 8u, value, access)); REQUIRE(value == 0x66666666u);
        REQUIRE(bus.read32(expectedTop - 4u, value, access)); REQUIRE(value == 0xEEEEEEEEu);
    };
    verifyPush(machine.arm9, machine.arm9Bus(), dsdou::memory::CpuArm9, 0x02400000u);
    verifyPush(machine.arm7, machine.arm7Bus(), dsdou::memory::CpuArm7, 0x03810000u);
}

TEST_CASE("P13 Thumb data abort retains origin CPSR and stack pointer", "[p13][cpu][abort]") {
    using namespace dsdou;
    auto ram = std::make_shared<memory::RamRegion>(16);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x2000u, ram));
    REQUIRE(bus.write16(0x2000u, 0x6001u, memory::CpuArm7)); // STR r1, [r0]
    cpu::Arm7State cpu;
    cpu.cpsr.value = 0x3Fu; // System mode, Thumb state
    cpu.r[15] = 0x2000u;
    cpu.r[0] = 0x0B003CF0u;
    cpu.r[1] = 0x12345678u;
    cpu.r[13] = 0x0B003D00u;
    const auto step = cpu::interp::stepArm(cpu, bus, memory::CpuArm7);
    REQUIRE(step.status == cpu::interp::StepStatus::Abort);
    REQUIRE((step.originCpsr & (1u << 5)) != 0);
    REQUIRE((step.originCpsr & 0x1Fu) == uint32_t(cpu::ProcessorMode::System));
    REQUIRE(step.originSp == 0x0B003D00u);
}

TEST_CASE("P13 Thumb VBlankIntrWait wakes ARM7 without trapping at IRQ vector", "[p13][irq][bios][thumb]") {
    auto image = makeArm7ThumbVblankWaitImage();
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    REQUIRE(diagnostics.find("ARM7 pc=0x00000018") == std::string::npos);
    REQUIRE(diagnostics.find("ARM7 mode=0x12") == std::string::npos);
    REQUIRE(diagnostics.find("ARM7 halted=0 waiting=0") != std::string::npos);
    REQUIRE(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    REQUIRE(emulator.debugArm7Instructions() > 100u);
    emulator.stop();
    emulator.shutdown();
}
