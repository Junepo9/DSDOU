#include <catch2/catch_test_macros.hpp>
#include "emulator.h"
#include "bios/bios_hle.h"
#include "cpu/interpreter/interpreter.h"
#include "loader/homebrew_loader.h"
#include "memory/ds_memory_map.h"
#include "rom/rom_image.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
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


namespace {
std::vector<uint8_t> makeArm7SoundBiasImage(bool thumb, uint8_t swi = 0x08u) {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    image.resize(0x8018, 0);
    put32(image, 0x34, 0x03800000u);
    put32(image, 0x38, 0x03800000u);
    put32(image, 0x3C, thumb ? 0x18u : 16u);
    put32(image, 0x80, uint32_t(image.size()));
    if (thumb) {
        put32(image, 0x8000, 0xE3A00001u); // MOV r0,#1
        put32(image, 0x8004, 0xE3A01003u); // MOV r1,#3
        put32(image, 0x8008, 0xE59F2000u); // LDR r2,[pc,#0] -> Thumb entry literal
        put32(image, 0x800C, 0xE12FFF12u); // BX r2
        put32(image, 0x8010, 0x03800015u); // Thumb entry | 1
        put16(image, 0x8014, uint16_t(0xDF00u | swi)); // Thumb ARM7 BIOS SWI
        put16(image, 0x8016, 0xE7FEu); // B .
    } else {
        put32(image, 0x8000, 0xE3A00001u); // MOV r0,#1
        put32(image, 0x8004, 0xE3A01003u); // MOV r1,#3
        put32(image, 0x8008, 0xEF000000u | (uint32_t(swi) << 16)); // ARM BIOS SWI
        put32(image, 0x800C, 0xEAFFFFFEu); // B .
    }
    put16(image, 0x15E, crc16(image.data(), 0x15E));
    return image;
}
}

TEST_CASE("P17 loader detects 0B00 stack literals and ARM9 Thumb PUSH/POP use isolated backing", "[p17][arm9][stack][compat]") {
    auto standardImage = dsdou::testdata::makeSyntheticHomebrewImage();
    dsdou::loader::HomebrewMachine standardMachine;
    REQUIRE(dsdou::loader::loadHomebrewImage(standardImage.data(), standardImage.size(), standardMachine));
    uint32_t untouched = 0;
    CHECK_FALSE(standardMachine.arm9Bus().read32(0x0B003D00u, untouched, dsdou::memory::CpuArm9));
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    put32(image, 0x20, 0x200); put32(image, 0x24, 0x020000A0u);
    put32(image, 0x28, 0x02000000u); put32(image, 0x2C, 0x300u);
    put32(image, 0x200 + 0x274, 0x0B003E00u);
    put32(image, 0x200 + 0x278, 0x0B003F00u);
    put32(image, 0x200 + 0x27C, 0x0B003D00u);
    put16(image, 0x15E, crc16(image.data(), 0x15E));
    dsdou::loader::HomebrewMachine machine;
    REQUIRE(dsdou::loader::loadHomebrewImage(image.data(), image.size(), machine));
    auto& bus = machine.arm9Bus();
    REQUIRE(bus.write32(0x02000000u, 0xE59FD274u, dsdou::memory::CpuArm9)); // LDR sp,[pc,#0x274] -> literal at 0x0200027C
    REQUIRE(bus.write16(0x02000004u, 0xB570u, dsdou::memory::CpuArm9));
    REQUIRE(bus.write16(0x02000006u, 0xBD70u, dsdou::memory::CpuArm9));
    auto& cpu = machine.arm9;
    cpu.setThumbMode(false); cpu.r[15] = 0x02000000u;
    const auto loadSp = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(loadSp.status == dsdou::cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[13] == 0x0B003D00u);
    cpu.setThumbMode(true); cpu.r[15] = 0x02000004u;
    cpu.r[4] = 0x44444444u; cpu.r[5] = 0x55555555u; cpu.r[6] = 0x66666666u; cpu.r[14] = 0x02000020u;
    const auto push = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(push.status == dsdou::cpu::interp::StepStatus::Ok);
    CHECK(cpu.r[13] == 0x0B003CF0u);
    uint32_t value = 0;
    REQUIRE(bus.read32(0x0B003CF0u, value, dsdou::memory::CpuArm9)); CHECK(value == 0x44444444u);
    REQUIRE(bus.read32(0x0B003CF4u, value, dsdou::memory::CpuArm9)); CHECK(value == 0x55555555u);
    REQUIRE(bus.read32(0x0B003CF8u, value, dsdou::memory::CpuArm9)); CHECK(value == 0x66666666u);
    REQUIRE(bus.read32(0x0B003CFCu, value, dsdou::memory::CpuArm9)); CHECK(value == 0x02000020u);
    cpu.r[4] = cpu.r[5] = cpu.r[6] = 0; cpu.r[15] = 0x02000006u;
    const auto pop = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(pop.status == dsdou::cpu::interp::StepStatus::Branch);
    CHECK(cpu.r[4] == 0x44444444u); CHECK(cpu.r[5] == 0x55555555u); CHECK(cpu.r[6] == 0x66666666u);
    CHECK(cpu.r[13] == 0x0B003D00u); CHECK(cpu.currentPc() == 0x02000020u);
}

TEST_CASE("P17 ARM7 ARM SWI 08 executes SoundBias and exposes SOUNDBIAS readback", "[p17][bios][arm7][arm]") {
    auto image = makeArm7SoundBiasImage(false);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init()); REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics(); INFO(diagnostics);
    CHECK(diagnostics.find("SOUNDBIAS=0x0200") != std::string::npos);
    CHECK(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    CHECK(diagnostics.find("ARM7 pc=0x00000008") == std::string::npos);
    emulator.stop(); emulator.shutdown();
}

TEST_CASE("P17 ARM7 Thumb SWI 08 executes SoundBias and continues", "[p17][bios][arm7][thumb]") {
    auto image = makeArm7SoundBiasImage(true);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init()); REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics(); INFO(diagnostics);
    CHECK(diagnostics.find("SOUNDBIAS=0x0200") != std::string::npos);
    CHECK(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    CHECK(diagnostics.find("halted=0") != std::string::npos);
    emulator.stop(); emulator.shutdown();
}

TEST_CASE("P17 DS9 rejects ARM7-only SoundBias while DS7 SWI 0D Sqrt remains available", "[p17][bios][swi-table]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    std::array<uint32_t, 16> registers{};
    registers[0] = 0xFFFFFFFEu;
    auto arm9 = dsdou::bios::BiosHle::execute(0x08u, registers, map.arm9Bus(), dsdou::memory::CpuArm9, map.irqController());
    CHECK(arm9.status == dsdou::bios::HleStatus::Unimplemented);
    registers[0] = 0xFFFFFFFEu;
    auto arm7 = dsdou::bios::BiosHle::execute(0x0Du, registers, map.arm7Bus(), dsdou::memory::CpuArm7, map.irqController());
    CHECK(arm7.status == dsdou::bios::HleStatus::Handled);
    CHECK(registers[0] == 65535u);
}


TEST_CASE("P17 SoundBias HLE preserves upper register bits and accounts for r1 delay steps", "[p17][bios][sound][delay]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm7Bus();
    REQUIRE(bus.write16(0x04000504u, 0xA120u, dsdou::memory::CpuArm7));
    std::array<uint32_t, 16> registers{};
    registers[0] = 0u; registers[1] = 5u;
    auto result = dsdou::bios::BiosHle::execute(0x08u, registers, bus, dsdou::memory::CpuArm7, map.irqController());
    REQUIRE(result.status == dsdou::bios::HleStatus::Handled);
    CHECK(result.guestCycles == uint64_t(0x120u * 5u * 2u));
    uint16_t bias = 0;
    REQUIRE(bus.read16(0x04000504u, bias, dsdou::memory::CpuArm7));
    CHECK(bias == 0xA000u);
    registers[0] = 1u; registers[1] = 2u;
    result = dsdou::bios::BiosHle::execute(0x08u, registers, bus, dsdou::memory::CpuArm7, map.irqController());
    REQUIRE(result.status == dsdou::bios::HleStatus::Handled);
    CHECK(result.guestCycles == uint64_t(0x200u * 2u * 2u));
    REQUIRE(bus.read16(0x04000504u, bias, dsdou::memory::CpuArm7));
    CHECK(bias == 0xA200u);
}


TEST_CASE("P18 ARM9 Thumb STR word splits VRAMCNT lanes and updates WRAMCNT", "[p18][mmio][vram]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm9Bus();
    REQUIRE(bus.write16(0x02000000u, 0x601Au, dsdou::memory::CpuArm9)); // STR r2,[r3]
    dsdou::cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x02000000u;
    cpu.r[2] = 0x80808180u;
    cpu.r[3] = 0x04000240u;
    const auto step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Ok);
    uint32_t value = 0;
    REQUIRE(bus.read32(0x04000240u, value, dsdou::memory::CpuArm9));
    CHECK(value == 0x80808180u);
    CHECK(map.wramCnt() == 0u);

    REQUIRE(bus.write32(0x04000244u, 0x03808080u, dsdou::memory::CpuArm9));
    REQUIRE(bus.read32(0x04000244u, value, dsdou::memory::CpuArm9));
    CHECK(value == 0x03808080u);
    CHECK(map.wramCnt() == 3u);
    REQUIRE(bus.write32(0x04000248u, 0x00008180u, dsdou::memory::CpuArm9));
    REQUIRE(bus.read32(0x04000248u, value, dsdou::memory::CpuArm9));
    CHECK(value == 0x00008180u);

    REQUIRE(bus.write32(0x04000000u, 0x12345678u, dsdou::memory::CpuArm9));
    uint16_t half = 0;
    REQUIRE(bus.read16(0x04000000u, half, dsdou::memory::CpuArm9)); CHECK(half == 0x5678u);
    REQUIRE(bus.read16(0x04000002u, half, dsdou::memory::CpuArm9)); CHECK(half == 0x1234u);
    REQUIRE(bus.write32(0x04000008u, 0xABCD1234u, dsdou::memory::CpuArm9));
    REQUIRE(bus.read32(0x04000008u, value, dsdou::memory::CpuArm9)); CHECK(value == 0xABCD1234u);
    REQUIRE(bus.write32(0x04000204u, 0xBEEFCAFEu, dsdou::memory::CpuArm9));
    REQUIRE(bus.read16(0x04000204u, half, dsdou::memory::CpuArm9)); CHECK(half == 0xCAFEu);
}

TEST_CASE("P18 ARM7 Thumb SPICNT poll and SPIDATA halfword transfer complete without abort", "[p18][mmio][spi]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm7Bus();
    constexpr uint32_t code = 0x037FA7C4u;
    const uint16_t program[] = {
        0x8011u, // STRH r1,[r2,r0] -> SPICNT
        0x8813u, // LDRH r3,[r2,#0] -> SPICNT
        0x2080u, // MOVS r0,#0x80
        0x4218u, // TST r3,r0
        0xD1FEu, // BNE . (must not branch: Busy=0)
        0x3202u, // ADDS r2,#2 -> SPIDATA
        0x2355u, // MOVS r3,#0x55
        0x8013u, // STRH r3,[r2,#0] -> SPIDATA
        0xE7FEu
    };
    for (unsigned i = 0; i < sizeof(program) / sizeof(program[0]); ++i)
        REQUIRE(bus.write16(code + i * 2u, program[i], dsdou::memory::CpuArm7));

    dsdou::cpu::Arm7State cpu;
    cpu.setMode(dsdou::cpu::ProcessorMode::System);
    cpu.setThumbMode(true);
    cpu.r[15] = code;
    cpu.r[2] = 0x040001C0u;
    cpu.r[0] = 0;
    cpu.r[1] = 0x8A00u;
    for (unsigned i = 0; i < 8; ++i) {
        const auto step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm7);
        INFO("instruction " << i << " status=" << unsigned(step.status) << " pc=0x" << std::hex << step.pc);
        REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Ok);
    }
    uint16_t control = 0, data = 0;
    REQUIRE(bus.read16(0x040001C0u, control, dsdou::memory::CpuArm7));
    REQUIRE(bus.read16(0x040001C2u, data, dsdou::memory::CpuArm7));
    CHECK(control == 0x8A00u);
    CHECK((control & 0x80u) == 0u);
    CHECK(data == 0u); // touchscreen stub completes immediately with its current receive value
}


TEST_CASE("P19 ARM7 SWI 07 Sleep returns safely in ARM state", "[p19][bios][arm7][arm]") {
    auto image = makeArm7SoundBiasImage(false, 0x07u);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init()); REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics(); INFO(diagnostics);
    CHECK(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    CHECK(diagnostics.find("ARM7 pc=0x00000008") == std::string::npos);
    CHECK(diagnostics.find("halted=0") != std::string::npos);
    emulator.stop(); emulator.shutdown();
}

TEST_CASE("P19 ARM7 SWI 07 Sleep returns safely in Thumb state", "[p19][bios][arm7][thumb]") {
    auto image = makeArm7SoundBiasImage(true, 0x07u);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init()); REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics(); INFO(diagnostics);
    CHECK(diagnostics.find("ARM7_LAST_FAULT=none") != std::string::npos);
    CHECK(diagnostics.find("ARM7 pc=0x00000008") == std::string::npos);
    CHECK(diagnostics.find("halted=0") != std::string::npos);
    emulator.stop(); emulator.shutdown();
}

TEST_CASE("P19 ARM9 BLX Thumb PUSH POP PC restores ARM return state and full compat-stack word", "[p19][arm9][interworking][compat]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.enableHomebrewStackCompatibility());
    auto& bus = map.arm9Bus();
    REQUIRE(bus.write32(0x0200013Cu, 0xE12FFF33u, dsdou::memory::CpuArm9)); // BLX r3
    REQUIRE(bus.write16(0x0201C1B0u, 0xB500u, dsdou::memory::CpuArm9)); // PUSH {LR}
    REQUIRE(bus.write16(0x0201C1B2u, 0xBD00u, dsdou::memory::CpuArm9)); // POP {PC}
    REQUIRE(bus.write32(0x02000140u, 0xE3A00042u, dsdou::memory::CpuArm9)); // ARM MOV r0,#0x42

    dsdou::cpu::Arm9State cpu;
    cpu.r[13] = 0x0B003D00u;
    cpu.r[3] = 0x0201C1B1u;
    cpu.r[15] = 0x0200013Cu;
    auto step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Branch);
    CHECK(cpu.r[14] == 0x02000140u);
    CHECK(cpu.currentPc() == 0x0201C1B0u);
    CHECK(cpu.cpsr.t());

    step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Ok);
    CHECK(cpu.r[13] == 0x0B003CFCu);
    uint32_t savedLr = 0;
    REQUIRE(bus.read32(0x0B003CFCu, savedLr, dsdou::memory::CpuArm9));
    CHECK(savedLr == 0x02000140u);

    step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Branch);
    CHECK(cpu.r[13] == 0x0B003D00u);
    CHECK(cpu.currentPc() == 0x02000140u);
    CHECK_FALSE(cpu.cpsr.t());

    step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
    REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Ok);
    CHECK(cpu.r[0] == 0x42u);
    CHECK(cpu.currentPc() == 0x02000144u);
    CHECK_FALSE(cpu.cpsr.t());
}

TEST_CASE("P19 ARM9 rejects DS7-only SWI 07 while ARM7 accepts it", "[p19][bios][swi-table]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    std::array<uint32_t, 16> registers{};
    const auto arm7 = dsdou::bios::BiosHle::execute(0x07u, registers, map.arm7Bus(),
        dsdou::memory::CpuArm7, map.irqController());
    const auto arm9 = dsdou::bios::BiosHle::execute(0x07u, registers, map.arm9Bus(),
        dsdou::memory::CpuArm9, map.irqController());
    CHECK(arm7.status == dsdou::bios::HleStatus::Handled);
    CHECK(arm9.status == dsdou::bios::HleStatus::Unimplemented);
}


TEST_CASE("P19 ARM7 ARMv4T Thumb POP PC does not interwork on bit zero", "[p19][arm7][interworking]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm7Bus();
    REQUIRE(bus.write16(0x03800000u, 0xBD00u, dsdou::memory::CpuArm7));
    REQUIRE(bus.write32(0x03801000u, 0x02000141u, dsdou::memory::CpuArm7));
    dsdou::cpu::Arm7State cpu;
    cpu.setMode(dsdou::cpu::ProcessorMode::System);
    cpu.setThumbMode(true);
    cpu.r[13] = 0x03801000u;
    cpu.r[15] = 0x03800000u;
    const auto step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm7);
    REQUIRE(step.status == dsdou::cpu::interp::StepStatus::Branch);
    CHECK(cpu.currentPc() == 0x02000140u);
    CHECK(cpu.cpsr.t());
}


TEST_CASE("P19 NDS7 CustomHalt SWI 1F uses IE and IF with IME clear", "[p19][bios][arm7][customhalt]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& irq = map.irqController();
    constexpr uint32_t spiIrq = 1u << 22;
    irq.writeIme(dsdou::interrupts::CpuId::Arm7, 0u);
    irq.writeIe(dsdou::interrupts::CpuId::Arm7, spiIrq);
    std::array<uint32_t, 16> registers{};
    registers[2] = 0x12340080u; // CustomHalt parameter is the low byte: 0x80 = Halt
    auto result = dsdou::bios::BiosHle::execute(0x1Fu, registers, map.arm7Bus(),
        dsdou::memory::CpuArm7, irq);
    CHECK(result.status == dsdou::bios::HleStatus::Waiting);
    CHECK(irq.pendingEnabled(dsdou::interrupts::CpuId::Arm7) == 0u);

    irq.raise(dsdou::interrupts::CpuId::Arm7, spiIrq);
    result = dsdou::bios::BiosHle::execute(0x1Fu, registers, map.arm7Bus(),
        dsdou::memory::CpuArm7, irq);
    CHECK(result.status == dsdou::bios::HleStatus::Handled);
    CHECK(irq.pendingEnabled(dsdou::interrupts::CpuId::Arm7) == spiIrq);

    registers[2] = 0xC0u; // 0xC0 = Sleep; power/lid wake state remains unmodeled
    result = dsdou::bios::BiosHle::execute(0x1Fu, registers, map.arm7Bus(),
        dsdou::memory::CpuArm7, irq);
    CHECK(result.status == dsdou::bios::HleStatus::Handled);

    result = dsdou::bios::BiosHle::execute(0x1Fu, registers, map.arm9Bus(),
        dsdou::memory::CpuArm9, irq);
    CHECK(result.status == dsdou::bios::HleStatus::Unimplemented);
    registers[2] = 0x40u; // Reserved mode; do not fake success or enter GBA mode
    result = dsdou::bios::BiosHle::execute(0x1Fu, registers, map.arm7Bus(),
        dsdou::memory::CpuArm7, irq);
    CHECK(result.status == dsdou::bios::HleStatus::Unimplemented);
}


TEST_CASE("P20 ARM9 Thumb STRB STRH and STR to CARD_CMD do not abort", "[p20][arm9][mmio][cartridge]") {
    const uint16_t stores[] = {0x701Au, 0x801Au, 0x601Au};
    for (const uint16_t opcode : stores) {
        dsdou::memory::DsMemoryMap map;
        REQUIRE(map.ready());
        auto& bus = map.arm9Bus();
        constexpr uint32_t code = 0x02000000u;
        REQUIRE(bus.write16(code, opcode, dsdou::memory::CpuArm9));
        dsdou::cpu::Arm9State cpu;
        cpu.setMode(dsdou::cpu::ProcessorMode::System);
        cpu.setThumbMode(true);
        cpu.r[15] = code;
        cpu.r[0] = 0;
        cpu.r[2] = 0x20u;
        cpu.r[3] = 0x040001A8u;
        const auto step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
        INFO("opcode=0x" << std::hex << opcode);
        CHECK(step.status == dsdou::cpu::interp::StepStatus::Ok);
        CHECK_FALSE(bus.lastFault().valid);
        CHECK(cpu.currentPc() == code + 2u);
    }
}

TEST_CASE("P20 cartridge MMIO accepts byte halfword and word access widths", "[p20][mmio][cartridge]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm9Bus();
    uint8_t byte = 0;
    uint16_t half = 0;
    uint32_t word = 0;

    CHECK(bus.write8(0x040001A4u, 0x00u, dsdou::memory::CpuArm9));
    CHECK(bus.write16(0x040001A4u, 0x0000u, dsdou::memory::CpuArm9));
    CHECK(bus.write32(0x040001A4u, 0x00000000u, dsdou::memory::CpuArm9));
    CHECK(bus.read8(0x040001A4u, byte, dsdou::memory::CpuArm9));
    CHECK(bus.read16(0x040001A4u, half, dsdou::memory::CpuArm9));
    CHECK(bus.read32(0x040001A4u, word, dsdou::memory::CpuArm9));

    CHECK(bus.write8(0x040001A0u, 0x80u, dsdou::memory::CpuArm9));
    CHECK(bus.write16(0x040001A0u, 0x8000u, dsdou::memory::CpuArm9));
    CHECK(bus.read8(0x040001A0u, byte, dsdou::memory::CpuArm9));
    CHECK(bus.read16(0x040001A0u, half, dsdou::memory::CpuArm9));

    CHECK(bus.write8(0x040001A2u, 0x00u, dsdou::memory::CpuArm9));
    CHECK(bus.read8(0x040001A2u, byte, dsdou::memory::CpuArm9));
    CHECK(bus.read8(0x040001A8u, byte, dsdou::memory::CpuArm9));
    CHECK(bus.read16(0x040001A8u, half, dsdou::memory::CpuArm9));
    CHECK(bus.read32(0x040001A8u, word, dsdou::memory::CpuArm9));
    CHECK(bus.write8(0x040001A8u, 0x20u, dsdou::memory::CpuArm9));
    CHECK(bus.write16(0x040001A8u, 0x0020u, dsdou::memory::CpuArm9));
    CHECK(bus.write32(0x040001A8u, 0x00000020u, dsdou::memory::CpuArm9));
    CHECK(bus.write32(0x040001A0u, 0x00000000u, dsdou::memory::CpuArm9));
    CHECK(bus.read32(0x040001A0u, word, dsdou::memory::CpuArm9));
    CHECK(bus.write16(0x040001A2u, 0x0000u, dsdou::memory::CpuArm9));
    CHECK(bus.read16(0x040001A2u, half, dsdou::memory::CpuArm9));
    CHECK_FALSE(bus.lastFault().valid);

    auto& arm7Bus = map.arm7Bus();
    CHECK(arm7Bus.write8(0x040001A4u, 0x00u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write16(0x040001A4u, 0x0000u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write32(0x040001A4u, 0x00000000u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read8(0x040001A4u, byte, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read16(0x040001A4u, half, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read32(0x040001A4u, word, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write8(0x040001A0u, 0x00u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write16(0x040001A0u, 0x0000u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write32(0x040001A0u, 0x00000000u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read8(0x040001A0u, byte, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read16(0x040001A0u, half, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read32(0x040001A0u, word, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write8(0x040001A8u, 0x20u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write16(0x040001A8u, 0x0020u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write32(0x040001A8u, 0x00000020u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read8(0x040001A8u, byte, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read16(0x040001A8u, half, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read32(0x040001A8u, word, dsdou::memory::CpuArm7));
    CHECK_FALSE(arm7Bus.lastFault().valid);
}



TEST_CASE("P20 CARD_DATA accepts byte halfword and word transfers", "[p20][mmio][cartridge-data]") {
    std::vector<uint8_t> image(0x9000u, 0xA5u);
    image[0] = 0x11u; // Distinguish an unissued transfer at ROM offset 0 from B7 address 0x8000.
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.loadCartridgeImage(image.data(), image.size()));
    auto& bus = map.arm9Bus();
    REQUIRE(bus.write32(0x040001A4u, 0x81000000u, dsdou::memory::CpuArm9));
    REQUIRE(bus.write32(0x040001A8u, 0x800000B7u, dsdou::memory::CpuArm9));
    REQUIRE(bus.write32(0x040001ACu, 0x00000000u, dsdou::memory::CpuArm9));

    uint8_t byte = 0;
    uint16_t half = 0;
    uint32_t word = 0;
    CHECK(bus.read8(0x04100010u, byte, dsdou::memory::CpuArm9));
    CHECK(byte == 0xA5u);
    CHECK(bus.read16(0x04100012u, half, dsdou::memory::CpuArm9));
    CHECK(half == 0xA5A5u);
    CHECK(bus.read8(0x04100011u, byte, dsdou::memory::CpuArm9));
    CHECK(byte == 0xA5u);
    CHECK(bus.read32(0x04100010u, word, dsdou::memory::CpuArm9));
    CHECK(word == 0xA5A5A5A5u);

    CHECK(bus.write8(0x04100010u, 0x11u, dsdou::memory::CpuArm9));
    CHECK(bus.write16(0x04100010u, 0x2211u, dsdou::memory::CpuArm9));
    CHECK(bus.write32(0x04100010u, 0x44332211u, dsdou::memory::CpuArm9));
    CHECK_FALSE(bus.lastFault().valid);

    auto& arm7Bus = map.arm7Bus();
    const uint8_t command[8] = {0xB7u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u};
    for (int i = 7; i >= 0; --i)
        REQUIRE(arm7Bus.write8(0x040001A8u + uint32_t(i), command[i], dsdou::memory::CpuArm7));
    REQUIRE(arm7Bus.write32(0x040001A4u, 0x81000000u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.read8(0x04100010u, byte, dsdou::memory::CpuArm7));
    CHECK(byte == 0xA5u);
    CHECK(map.cardCommandWrittenMask() == 0xFFu);
    CHECK(map.cardCommandDispatched());
    CHECK_FALSE(map.romCtrlStartPending());
    CHECK(map.cardCommand()[0] == 0xB7u);
    CHECK(map.lastCardCommandError().empty());
    CHECK(arm7Bus.write8(0x04100010u, 0x11u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write16(0x04100010u, 0x2211u, dsdou::memory::CpuArm7));
    CHECK(arm7Bus.write32(0x04100010u, 0x44332211u, dsdou::memory::CpuArm7));
    CHECK_FALSE(arm7Bus.lastFault().valid);
}


TEST_CASE("P20 ARM7 IRQ epilogue restores SPSR and resumes the interrupted PC", "[p20][arm7][irq][exception-return]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm7Bus();
    constexpr uint32_t code = 0x02000000u;
    constexpr uint32_t irqStack = 0x03801000u;
    REQUIRE(bus.write32(code, 0xE129F003u, dsdou::memory::CpuArm7));       // MSR CPSR_fc,r3
    REQUIRE(bus.write32(code + 4u, 0xE8BD400Bu, dsdou::memory::CpuArm7)); // LDMIA SP!,{r0,r1,r3,LR}
    REQUIRE(bus.write32(code + 8u, 0xE25EF004u, dsdou::memory::CpuArm7)); // SUBS PC,LR,#4
    REQUIRE(bus.write32(irqStack, 0x11111111u, dsdou::memory::CpuArm7));
    REQUIRE(bus.write32(irqStack + 4u, 0x22222222u, dsdou::memory::CpuArm7));
    REQUIRE(bus.write32(irqStack + 8u, 0x6000001Fu, dsdou::memory::CpuArm7));
    REQUIRE(bus.write32(irqStack + 12u, 0x02000104u, dsdou::memory::CpuArm7));

    dsdou::cpu::Arm7State cpu;
    cpu.setCpsr(0x6000001Fu);
    cpu.r[13] = 0x03802000u;
    cpu.r[15] = code;
    cpu.r[3] = 0x60000092u;
    cpu.banked.irq_sp_lr[0] = irqStack;
    cpu.banked.spsr_irq = 0x6000001Fu;

    const auto enter = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm7);
    REQUIRE(enter.status == dsdou::cpu::interp::StepStatus::Ok);
    CHECK(cpu.cpsr.mode() == dsdou::cpu::ProcessorMode::Irq);
    CHECK(cpu.currentPc() == code + 4u);
    CHECK(cpu.r[13] == irqStack);

    const auto restore = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm7);
    REQUIRE(restore.status == dsdou::cpu::interp::StepStatus::Ok);
    CHECK(cpu.r[13] == irqStack + 16u);
    CHECK(cpu.r[14] == 0x02000104u);

    const auto irqReturn = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm7);
    REQUIRE(irqReturn.status == dsdou::cpu::interp::StepStatus::Branch);
    CHECK(cpu.cpsr.mode() == dsdou::cpu::ProcessorMode::System);
    CHECK(cpu.getCpsr() == 0x6000001Fu);
    CHECK(cpu.currentPc() == 0x02000100u);
}

TEST_CASE("P20 diagnostics retain the ARM7 instructions and LR that branch into vector 0x0C", "[p20][arm7][diagnostics]") {
    auto image = makeArm7SoundBiasImage(false);
    put32(image, 0x8000u, 0xE3A0F00Cu); // MOV PC,#0x0C: synthetic vector-entry probe

    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    REQUIRE(emulator.runFrame() > 0);
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    CHECK(diagnostics.find("ARM7_LAST_VECTOR_ENTRY=from_pc=0x3800000 opcode=0xE3A0F00C") != std::string::npos);
    CHECK(diagnostics.find("target_pc=0xC") != std::string::npos);
    CHECK(diagnostics.find("ARM7_PRE_VECTOR_TRACE count=1") != std::string::npos);
    CHECK(diagnostics.find("ARM7_PRE_VECTOR_TRACE[0]=pc=0x3800000 opcode=0xE3A0F00C") != std::string::npos);
    emulator.stop();
    emulator.shutdown();
}



TEST_CASE("P20 unsupported CARD_CMD payload remains a protocol error without Data Abort", "[p20][mmio][cartridge]") {
    std::vector<uint8_t> image(0x9000u, 0xA5u);
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.loadCartridgeImage(image.data(), image.size()));
    auto& bus = map.arm9Bus();
    const uint8_t command[8] = {0x20u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u};
    for (int i = 7; i >= 0; --i)
        REQUIRE(bus.write8(0x040001A8u + uint32_t(i), command[i], dsdou::memory::CpuArm9));
    REQUIRE(bus.write32(0x040001A4u, 0x81000000u, dsdou::memory::CpuArm9));
    CHECK(map.cardCommandWrittenMask() == 0xFFu);
    CHECK(map.cardCommandDispatched());
    CHECK(map.lastCardCommandError().find("KEY1") != std::string::npos);
    CHECK_FALSE(bus.lastFault().valid);
}



TEST_CASE("P21 GBA Slot ROM and SRAM regions return CPU-selected open bus and accept writes", "[p21][memory][gba-slot]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& arm9 = map.arm9Bus();
    auto& arm7 = map.arm7Bus();
    uint16_t half = 0;
    uint32_t word = 0;

    CHECK(arm9.read16(0x08000000u, half, dsdou::memory::CpuArm9));
    CHECK(half == 0xFE08u); // Default 10-cycle open bus: (address / 2) | 0xFE08.
    CHECK(arm9.read16(0x08000002u, half, dsdou::memory::CpuArm9));
    CHECK(half == 0xFE09u);
    CHECK(arm9.read32(0x08000000u, word, dsdou::memory::CpuArm9));
    CHECK(word == 0xFE09FE08u);
    CHECK(arm9.read16(0x0A000000u, half, dsdou::memory::CpuArm9));
    CHECK(half == 0xFFFFu);
    CHECK(arm9.read16(0x0A010000u, half, dsdou::memory::CpuArm9)); // SRAM mirror across the whole 16 MiB window.
    CHECK(half == 0xFFFFu);
    uint8_t sramTail = 0;
    CHECK(arm9.read8(0x0AFFFFFFu, sramTail, dsdou::memory::CpuArm9));
    CHECK(sramTail == 0xFFu);
    CHECK(arm9.write8(0x0A000000u, 0x12u, dsdou::memory::CpuArm9));
    CHECK(arm9.write16(0x0A000000u, 0x3456u, dsdou::memory::CpuArm9));
    CHECK(arm9.write32(0x0A000000u, 0x789ABCDEu, dsdou::memory::CpuArm9));

    CHECK(arm9.write8(0x09060000u, 0x5Au, dsdou::memory::CpuArm9));
    CHECK(arm9.write16(0x09060000u, 0xA55Au, dsdou::memory::CpuArm9));
    CHECK(arm9.write32(0x09060000u, 0xA55A1234u, dsdou::memory::CpuArm9));
    CHECK(arm9.read16(0x09060000u, half, dsdou::memory::CpuArm9));
    CHECK(half == 0xFE08u); // Writes are ignored when no Slot-2 cartridge is present.

    CHECK(arm7.read16(0x08000000u, half, dsdou::memory::CpuArm7));
    CHECK(half == 0u); // ARM7 is deselected by the reset EXMEMCNT slot-owner bit.
    CHECK(arm7.read16(0x0A000000u, half, dsdou::memory::CpuArm7));
    CHECK(half == 0u);
    CHECK(arm7.write16(0x09060000u, 0x1234u, dsdou::memory::CpuArm7));

    REQUIRE(arm9.write16(0x04000204u, 0x0080u, dsdou::memory::CpuArm9)); // Select ARM7.
    CHECK(arm9.read16(0x09060000u, half, dsdou::memory::CpuArm9));
    CHECK(half == 0u);
    CHECK(arm7.read16(0x09060000u, half, dsdou::memory::CpuArm7));
    CHECK(half == 0xFE08u);
    CHECK(arm7.read16(0x0A000000u, half, dsdou::memory::CpuArm7));
    CHECK(half == 0xFFFFu);

    REQUIRE(arm9.write16(0x04000204u, 0x008Cu, dsdou::memory::CpuArm9)); // 18-cycle ROM access.
    CHECK(arm7.read16(0x08000000u, half, dsdou::memory::CpuArm7));
    CHECK(half == 0xFFFFu);
    CHECK_FALSE(arm9.lastFault().valid);
    CHECK_FALSE(arm7.lastFault().valid);
}

TEST_CASE("P21 Anguna SuperCard CF Thumb SCCF_Unlock STRH probe does not Data Abort", "[p21][arm9][gba-slot][thumb]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm9Bus();
    constexpr uint32_t code = 0x02000000u;
    const uint16_t sequence[] = {
        0x23FFu, // MOVS r3,#0xFF
        0x880Au, // LDRH r2,[r1]  (CF_REG_LBA1)
        0x4393u, // BICS r3,r2
        0x800Bu  // STRH r3,[r1]
    };
    for (unsigned i = 0; i < 4; ++i)
        REQUIRE(bus.write16(code + i * 2u, sequence[i], dsdou::memory::CpuArm9));

    dsdou::cpu::Arm9State cpu;
    cpu.setMode(dsdou::cpu::ProcessorMode::System);
    cpu.setThumbMode(true);
    cpu.r[1] = 0x09060000u;
    cpu.r[15] = code;
    for (unsigned i = 0; i < 4; ++i) {
        const auto step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
        INFO("instruction index=" << i);
        CHECK(step.status == dsdou::cpu::interp::StepStatus::Ok);
        CHECK(cpu.currentPc() == code + (i + 1u) * 2u);
    }
    CHECK(cpu.r[3] == uint32_t(0xFFu & ~0xFE08u));
    CHECK_FALSE(bus.lastFault().valid);
}

TEST_CASE("P21 CARD_CMD SECURE_READ supports one-byte command staging and raw unencrypted data", "[p21][mmio][cartridge]") {
    std::vector<uint8_t> image(0x9000u, 0xA5u);
    image[0] = 0x11u; image[1] = 0x22u; image[2] = 0x33u; image[3] = 0x44u;
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.loadCartridgeImage(image.data(), image.size(), true));
    auto& bus = map.arm9Bus();

    REQUIRE(bus.write8(0x040001A8u, 0x20u, dsdou::memory::CpuArm9)); // Zero-padded command: 20 00 00 00 00 00 00 00.
    REQUIRE(bus.write32(0x040001A4u, 0x81000000u, dsdou::memory::CpuArm9));
    CHECK(map.cardCommandWrittenMask() == 0x01u);
    CHECK(map.cardCommandDispatched());
    CHECK(map.cardCommand()[0] == 0x20u);
    for (unsigned i = 1; i < 8; ++i) CHECK(map.cardCommand()[i] == 0u);
    CHECK(map.lastCardCommandError().empty());
    CHECK(map.cartridge().error().empty());

    uint32_t data = 0;
    REQUIRE(bus.read32(0x04100010u, data, dsdou::memory::CpuArm9));
    CHECK(data == 0x44332211u);
    CHECK(map.cartridge().error().empty());
    CHECK_FALSE(bus.lastFault().valid);

    // A valid raw-homebrew secure command whose block lies beyond EOF returns erased FFh, not a fatal error.
    REQUIRE(bus.write8(0x040001A8u, 0x20u, dsdou::memory::CpuArm9));
    REQUIRE(bus.write8(0x040001A9u, 0x00u, dsdou::memory::CpuArm9));
    REQUIRE(bus.write8(0x040001AAu, 0xF0u, dsdou::memory::CpuArm9)); // Secure block 0x000F => ROM offset 0xF000.
    REQUIRE(bus.write32(0x040001A4u, 0x81000000u, dsdou::memory::CpuArm9));
    REQUIRE(bus.read32(0x04100010u, data, dsdou::memory::CpuArm9));
    CHECK(data == 0xFFFFFFFFu);
    CHECK(map.cartridge().error().empty());
}

TEST_CASE("P21 potential retail KEY1 Secure Area remains unsupported", "[p21][rom][cartridge][encryption]") {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    std::fill(image.begin() + 0x4000, image.begin() + 0x4800, 0x5Au);
    put16(image, 0x15Eu, crc16(image.data(), 0x15Eu));

    dsdou::loader::HomebrewMachine machine;
    REQUIRE(dsdou::loader::loadHomebrewImage(image.data(), image.size(), machine));
    auto& bus = machine.arm9Bus();
    REQUIRE(bus.write8(0x040001A8u, 0x20u, dsdou::memory::CpuArm9));
    REQUIRE(bus.write32(0x040001A4u, 0x81000000u, dsdou::memory::CpuArm9));
    CHECK(machine.memoryMap->cardCommandDispatched());
    CHECK(machine.memoryMap->lastCardCommandError().find("KEY1") != std::string::npos);
    CHECK_FALSE(bus.lastFault().valid);
}

namespace {
std::vector<uint8_t> makeArm9SecureReadHomebrewImage() {
    auto image = dsdou::testdata::makeSyntheticHomebrewImage();
    image.resize(0x884Cu, 0);
    std::fill(image.begin() + 0x4000u, image.begin() + 0x4800u, 0u);
    put32(image, 0x20, 0x4000u);
    put32(image, 0x24, 0x02000800u); // Enter at the first instruction after the all-zero Secure Area.
    put32(image, 0x28, 0x02000000u);
    put32(image, 0x2C, 0x84Cu);
    put32(image, 0x80, uint32_t(image.size()));
    const uint32_t code[] = {
        0xE59F1024u, // LDR r1,[pc,#0x24] -> CARD_CMD
        0xE3A00020u, // MOV r0,#0x20
        0xE5C10000u, // STRB r0,[r1]
        0xE59F1020u, // LDR r1,[pc,#0x20] -> ROMCTRL
        0xE59F0020u, // LDR r0,[pc,#0x20] -> ROMCTRL start / 0x200-byte block
        0xE5810000u, // STR r0,[r1]
        0xE59F1024u, // LDR r1,[pc,#0x24] -> CARD_DATA
        0xE5912000u, // LDR r2,[r1]
        0xE59F3020u, // LDR r3,[pc,#0x20] -> result marker
        0xE5832000u, // STR r2,[r3]
        0xEAFFFFFEu  // B .
    };
    for (unsigned i = 0; i < sizeof(code) / sizeof(code[0]); ++i)
        put32(image, 0x4800u + i * 4u, code[i]);
    put32(image, 0x482Cu, 0x040001A8u);
    put32(image, 0x4834u, 0x040001A4u);
    put32(image, 0x4838u, 0x81000000u);
    put32(image, 0x4844u, 0x04100010u);
    put32(image, 0x4848u, 0x02000900u);
    put16(image, 0x15Eu, crc16(image.data(), 0x15Eu));
    return image;
}
}

TEST_CASE("P21 homebrew CARD_CMD SECURE_READ returns raw data and emulator continues", "[p21][android][cartridge][lifecycle]") {
    const auto root = std::filesystem::temp_directory_path() / "dsdou-p21-secure-read";
    std::filesystem::remove_all(root);
    dsdou::Emulator emulator;
    REQUIRE(emulator.init());
    emulator.setSaveDirectory((root / "saves").string());
    const auto image = makeArm9SecureReadHomebrewImage();
    const auto encryption = dsdou::rom::inspectEncryption(image.data(), image.size());
    REQUIRE(encryption.secureAreaPresent);
    REQUIRE(encryption.secureAreaZeroFillBypass);
    REQUIRE(encryption.secureAreaBypassEntrySafe);
    CHECK_FALSE(encryption.key1MayBeRequired);
    CHECK_FALSE(encryption.dsiModcryptAdvertised);
    INFO(emulator.lastError());
    REQUIRE(emulator.startImage(image.data(), image.size()));
    const auto frames = emulator.runFrame();
    INFO(emulator.debugDiagnostics());
    INFO(emulator.lastError());
    REQUIRE(frames > 0u);
    CHECK(emulator.isRunning());
    CHECK(emulator.lastError().empty());
    uint32_t result = 0;
    REQUIRE(emulator.debugReadArm9Memory32(0x02000900u, result));
    CHECK(result == 0x4F445344u); // Raw ROM header bytes: "DSDO".
    const auto diagnostics = emulator.debugDiagnostics();
    INFO(diagnostics);
    CHECK(diagnostics.find("CARD_CMD_BYTES=2000000000000000") != std::string::npos);
    CHECK(diagnostics.find("CARD_CMD_DISPATCHED=1") != std::string::npos);
    CHECK(diagnostics.find("CARD_CMD_ERROR=none") != std::string::npos);
    CHECK(diagnostics.find("CARD_DATA_ERROR=none") != std::string::npos);
    emulator.stop();
    emulator.shutdown();
    std::filesystem::remove_all(root);
}

TEST_CASE("P23 ARM9 GBA Slot-2 no-cartridge poll reaches its countdown timeout", "[p23][arm9][gba-slot][poll]") {
    dsdou::memory::DsMemoryMap map;
    REQUIRE(map.ready());
    auto& bus = map.arm9Bus();
    constexpr uint32_t code = 0x02000000u;
    const uint16_t program[] = {
        0x3A01u, // SUBS r2,#1
        0x2A00u, // CMP r2,#0
        0xD002u, // BEQ exit
        0x880Bu, // LDRH r3,[r1] -> 0x09800000
        0x4218u, // TST r3,r0
        0xD0F9u, // BEQ poll
        0x2455u, // exit: MOVS r4,#0x55
        0xE7FEu  // B .
    };
    for (unsigned i = 0; i < sizeof(program) / sizeof(program[0]); ++i)
        REQUIRE(bus.write16(code + i * 2u, program[i], dsdou::memory::CpuArm9));

    dsdou::cpu::Arm9State cpu;
    cpu.setMode(dsdou::cpu::ProcessorMode::System);
    cpu.setThumbMode(true);
    cpu.r[0] = 1u;
    cpu.r[1] = 0x09800000u;
    cpu.r[2] = 2u;
    cpu.r[15] = code;
    for (unsigned i = 0; i < 10; ++i) {
        const auto step = dsdou::cpu::interp::stepArm(cpu, bus, dsdou::memory::CpuArm9);
        INFO("poll instruction index=" << i);
        REQUIRE((step.status == dsdou::cpu::interp::StepStatus::Ok ||
                 step.status == dsdou::cpu::interp::StepStatus::Branch));
    }
    CHECK(cpu.r[2] == 0u);
    CHECK(cpu.r[3] == 0xFE08u);
    CHECK(cpu.r[4] == 0x55u);
    CHECK(cpu.currentPc() == code + 14u);
    CHECK_FALSE(bus.lastFault().valid);
}

