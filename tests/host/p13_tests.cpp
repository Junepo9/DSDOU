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
std::vector<uint8_t> makeArm7ThumbVblankWaitImage(bool installHandler = false, uint8_t swi = 0x05, uint32_t ieMask = 1, uint32_t dispstatInstruction = 0xE3A01008u) {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    image.resize(0x8100, 0);
    put32(image, 0x3C, 0x100);
    put32(image, 0x80, uint32_t(image.size()));
    const uint32_t armCode[] = {
        0xE59F0024u, // LDR r0, [pc, #36] -> DISPSTAT7
        dispstatInstruction, // MOV r1, #DISPSTAT IRQ enables
        0xE1C010B0u, // STRH r1, [r0]
        0xE59F001Cu, // LDR r0, [pc, #28] -> IE
        0xE3A01000u | ieMask, // MOV r1, #IE mask
        0xE5801000u, // STR r1, [r0]
        0xE59F0014u, // LDR r0, [pc, #20] -> IRQ handler pointer slot
        0xE59F1014u, // LDR r1, [pc, #20] -> optional guest handler
        0xE5801000u, // STR r1, [r0]
        0xE59F0010u, // LDR r0, [pc, #16] -> Thumb entry | 1
        0xE12FFF10u, // BX r0
        0x04000004u, // DISPSTAT7
        0x04000210u, // IE
        0x0380FFFCu, // ARM7 BIOS IRQ handler pointer
        installHandler ? 0x03800080u : 0u,
        0x03800041u, // Thumb code at 0x03800040
    };
    for (std::size_t i = 0; i < sizeof(armCode) / sizeof(armCode[0]); ++i)
        put32(image, 0x8000 + i * 4, armCode[i]);
    if (swi == 0x04) {
        put16(image, 0x8000 + 0x40, 0x2001u); // MOVS r0, #1 (discard old flags)
        put16(image, 0x8000 + 0x42, 0x2101u); // MOVS r1, #1 (VBlank mask)
        put16(image, 0x8000 + 0x44, 0xDF04u); // Thumb SWI IntrWait
        put16(image, 0x8000 + 0x46, 0xE7FEu); // B .
    } else {
        put16(image, 0x8000 + 0x40, uint16_t(0xDF00u | swi)); // Thumb BIOS SWI
        put16(image, 0x8000 + 0x42, 0xE7FEu); // B .
    }

    const uint32_t handlerCode[] = {
        0xE92D400Fu, // STMFD sp!, {r0-r3,lr}
        0xE59F002Cu, // LDR r0, [pc, #44] -> BIOS IRQ check bits
        0xE59F102Cu, // LDR r1, [pc, #44] -> IF
        0xE5912000u, // LDR r2, [r1]
        0xE5812000u, // STR r2, [r1] (write-one-to-clear)
        0xE5903000u, // LDR r3, [r0]
        0xE1833002u, // ORR r3, r3, r2
        0xE5803000u, // STR r3, [r0]
        0xE59F4018u, // LDR r4, [pc, #24] -> marker
        0xE3A05055u, // MOV r5, #0x55
        0xE5845000u, // STR r5, [r4]
        0xE8BD400Fu, // LDMFD sp!, {r0-r3,lr}
        0xE25EF004u, // SUBS pc, lr, #4
        0xE1A00000u, // NOP
        0x0380FFF8u, // ARM7 BIOS IRQ check bits
        0x04000214u, // IF
        0x02000100u, // shared marker
    };
    for (std::size_t i = 0; i < sizeof(handlerCode) / sizeof(handlerCode[0]); ++i)
        put32(image, 0x8080 + i * 4, handlerCode[i]);
    put16(image, 0x15E, headerCrc(image.data(), 0x15E));
    return image;
}
}

TEST_CASE("P13 homebrew reset provides mapped Supervisor, System and IRQ stacks", "[p13][cpu][stack]") {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    image[0x4000] = 0x70; image[0x4001] = 0xB5; // PUSH {r4,r5,r6,lr}
    image[0x8000] = 0x70; image[0x8001] = 0xB5;

    dsdou::loader::HomebrewMachine machine;
    REQUIRE(dsdou::loader::loadHomebrewImage(image.data(), image.size(), machine));
    REQUIRE(machine.arm9.r[13] == 0x02400000u);
    REQUIRE(machine.arm7.r[13] == 0x03810000u);
    REQUIRE(machine.arm9.banked.user_sp_lr[0] == 0x023FF000u);
    REQUIRE(machine.arm9.banked.irq_sp_lr[0] == 0x023FE000u);
    REQUIRE(machine.arm7.banked.user_sp_lr[0] == 0x0380F000u);
    REQUIRE(machine.arm7.banked.irq_sp_lr[0] == 0x0380E000u);

    auto verifyPush = [](auto& cpu, dsdou::memory::MemoryBus& bus,
                         dsdou::memory::AccessKind access, dsdou::cpu::ProcessorMode mode,
                         uint32_t expectedTop, uint32_t pc) {
        cpu.setMode(mode);
        cpu.setThumbMode(true);
        cpu.r[15] = pc;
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
    verifyPush(machine.arm9, machine.arm9Bus(), dsdou::memory::CpuArm9, dsdou::cpu::ProcessorMode::Supervisor, 0x02400000u, 0x02000000u);
    verifyPush(machine.arm9, machine.arm9Bus(), dsdou::memory::CpuArm9, dsdou::cpu::ProcessorMode::System, 0x023FF000u, 0x02000000u);
    verifyPush(machine.arm7, machine.arm7Bus(), dsdou::memory::CpuArm7, dsdou::cpu::ProcessorMode::Supervisor, 0x03810000u, 0x03800000u);
    verifyPush(machine.arm7, machine.arm7Bus(), dsdou::memory::CpuArm7, dsdou::cpu::ProcessorMode::System, 0x0380F000u, 0x03800000u);
}

TEST_CASE("P13 Thumb PUSH abort retains the pre-exception CPSR and SP", "[p13][cpu][abort]") {
    using namespace dsdou;
    auto ram = std::make_shared<memory::RamRegion>(16);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x2000u, ram));
    REQUIRE(bus.write16(0x2000u, 0xB570u, memory::CpuArm7)); // PUSH {r4,r5,r6,lr}
    cpu::Arm7State cpu;
    cpu.cpsr.value = 0x3Fu; // System mode, Thumb state
    cpu.r[15] = 0x2000u;
    cpu.r[13] = 0x0B003D00u;
    cpu.r[4] = 0x44444444u; cpu.r[5] = 0x55555555u;
    cpu.r[6] = 0x66666666u; cpu.r[14] = 0xEEEEEEEEu;
    const auto step = cpu::interp::stepArm(cpu, bus, memory::CpuArm7);
    REQUIRE(step.status == cpu::interp::StepStatus::Abort);
    REQUIRE(step.raw == 0xB570u);
    REQUIRE(step.faultAddress == 0x0B003CF0u);
    REQUIRE((step.originCpsr & (1u << 5)) != 0);
    REQUIRE((step.originCpsr & 0x1Fu) == uint32_t(cpu::ProcessorMode::System));
    REQUIRE(step.originSp == 0x0B003D00u);
}

TEST_CASE("P13 ARM9 BIOS IRQ words resolve through the configured DTCM window", "[p13][memory][irq]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.arm9Bus().write32(0x027C3FF8u, 0x00000005u, dsdou::memory::CpuArm9));
    REQUIRE(map.arm9Bus().write32(0x027C3FFCu, 0x02000101u, dsdou::memory::CpuArm9));
    uint32_t check = 0, handler = 0;
    REQUIRE(map.dtcm()->read(0x3FF8u, 4, dsdou::memory::CpuArm9, check));
    REQUIRE(map.dtcm()->read(0x3FFCu, 4, dsdou::memory::CpuArm9, handler));
    REQUIRE(check == 0x5u);
    REQUIRE(handler == 0x02000101u);
}

TEST_CASE("P13 Thumb VBlankIntrWait wakes ARM7 without an installed IRQ handler", "[p13][irq][bios][thumb]") {
    auto image = makeArm7ThumbVblankWaitImage(false);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    REQUIRE(diagnostics.find("ARM7 pc=0x00000018") == std::string::npos);
    REQUIRE(diagnostics.find("ARM7 mode=0x12") == std::string::npos);
    REQUIRE(diagnostics.find("halted=0 waiting=0") != std::string::npos);
    REQUIRE(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    REQUIRE(emulator.debugArm7Instructions() > 100u);
    emulator.stop();
    emulator.shutdown();
}

TEST_CASE("P13 Thumb IntrWait dispatches through BIOS flags and resumes ARM7", "[p13][irq][bios][thumb]") {
    auto image = makeArm7ThumbVblankWaitImage(false, 0x04);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    REQUIRE(diagnostics.find("ARM7 pc=0x00000018") == std::string::npos);
    REQUIRE(diagnostics.find("ARM7 mode=0x12") == std::string::npos);
    REQUIRE(diagnostics.find("halted=0 waiting=0") != std::string::npos);
    REQUIRE(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    REQUIRE(emulator.debugArm7Instructions() > 100u);
    emulator.stop();
    emulator.shutdown();
}

TEST_CASE("P13 Thumb Halt wakes on IE and IF without requiring IME", "[p13][irq][bios][halt]") {
    auto image = makeArm7ThumbVblankWaitImage(false, 0x06);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    REQUIRE(diagnostics.find("ARM7 pc=0x00000018") == std::string::npos);
    REQUIRE(diagnostics.find("ARM7 mode=0x12") == std::string::npos);
    REQUIRE(diagnostics.find("halted=0 waiting=0") != std::string::npos);
    REQUIRE(diagnostics.find("ARM7_IRQ IE=0x00000001 IME=0x00000000") != std::string::npos);
    REQUIRE(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    emulator.stop();
    emulator.shutdown();
}

TEST_CASE("P15 ARM7 IntrWait with IE=5 resumes and keeps BIOS IME enabled", "[p15][irq][bios][intrwait]") {
    auto image = makeArm7ThumbVblankWaitImage(false, 0x04, 5u, 0xE3A01F4Au);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    REQUIRE(diagnostics.find("ARM7_IRQ IE=0x00000005 IME=0x00000001") != std::string::npos);
    REQUIRE(diagnostics.find("halted=0 waiting=0") != std::string::npos);
    REQUIRE(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    REQUIRE(emulator.debugArm7Instructions() > 100u);
    emulator.stop();
    emulator.shutdown();
}

TEST_CASE("P13 BIOS IRQ dispatch calls an installed ARM7 handler on a mapped IRQ stack", "[p13][irq][bios][handler]") {
    auto image = makeArm7ThumbVblankWaitImage(true);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    REQUIRE(diagnostics.find("ARM7 pc=0x00000018") == std::string::npos);
    REQUIRE(diagnostics.find("ARM7 mode=0x12") == std::string::npos);
    REQUIRE(diagnostics.find("halted=0 waiting=0") != std::string::npos);
    REQUIRE(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    uint32_t marker = 0;
    REQUIRE(emulator.debugReadArm9Memory32(0x02000100u, marker));
    REQUIRE(marker == 0x55u);
    emulator.stop();
    emulator.shutdown();
}


TEST_CASE("P15 ARM7 Halt wakes and continues with IE=5 IF=5 and IME=0", "[p15][irq][bios][halt]") {
    auto image = makeArm7ThumbVblankWaitImage(false, 0x06, 5u, 0xE3A01F4Au);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    REQUIRE(diagnostics.find("ARM7_IRQ IE=0x00000005 IME=0x00000000 IF=0x00000005 pending=0x00000005") != std::string::npos);
    REQUIRE(diagnostics.find("halted=0 waiting=0") != std::string::npos);
    REQUIRE(emulator.debugArm7Instructions() > 100u);
    emulator.stop();
    emulator.shutdown();
}
