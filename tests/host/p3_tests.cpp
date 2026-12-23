#include <catch2/catch_test_macros.hpp>
#include "memory/ds_memory_map.h"
#include "cpu/arm9/arm9_state.h"
#include "cpu/arm7/arm7_state.h"
#include "cpu/interpreter/interpreter.h"
#include "cpu/interpreter/thumb_decode.h"

using namespace dsdou;

TEST_CASE("DS memory map shares main RAM and mirrors the documented windows") {
    memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.mainRam()->size == 0x00400000);
    REQUIRE(map.itcm()->size == 0x00008000);
    REQUIRE(map.dtcm()->size == 0x00004000);
    REQUIRE(map.arm7Wram()->size == 0x00010000);

    REQUIRE(map.arm9Bus().write32(0x02000000, 0x12345678, memory::CpuArm9));
    uint32_t value = 0;
    REQUIRE(map.arm7Bus().read32(0x02000000, value, memory::CpuArm7));
    REQUIRE(value == 0x12345678);
    REQUIRE(map.arm9Bus().read32(0x02400000, value, memory::CpuArm9));
    REQUIRE(value == 0x12345678);

    REQUIRE(map.arm9Bus().write32(0x00000000, 0xAABBCCDD, memory::CpuArm9));
    REQUIRE(map.arm9Bus().read32(0x01000000, value, memory::CpuArm9));
    REQUIRE(value == 0xAABBCCDD);
    REQUIRE_FALSE(map.arm7Bus().read32(0x00800000, value, memory::CpuArm7));
}

TEST_CASE("TCM and GBA Slot boundaries use the correct CPU views") {
    memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.arm9Bus().write32(0x00800000, 0xD7C0FFEE, memory::CpuArm9));
    uint32_t value = 0;
    REQUIRE(map.arm9Bus().read32(0x00803FFC, value, memory::CpuArm9));
    REQUIRE_FALSE(map.arm7Bus().read32(0x00800000, value, memory::CpuArm7));

    REQUIRE(map.arm9Bus().read32(0x08000000, value, memory::CpuArm9));
    REQUIRE(value == 0xFE09FE08u); // Selected ARM9 sees default 10-cycle GBA ROM open bus.
    REQUIRE(map.arm9Bus().write32(0x08000000, 1, memory::CpuArm9)); // Absent Slot-2 writes are ignored.
    REQUIRE(map.arm9Bus().write32(0x0A000000, 0x1234ABCD, memory::CpuArm9));
    REQUIRE(map.arm9Bus().read32(0x0A000000, value, memory::CpuArm9));
    REQUIRE(value == 0xFFFFFFFFu); // Selected SRAM open bus is FFh.
    REQUIRE(map.arm7Bus().read32(0x0A000000, value, memory::CpuArm7));
    REQUIRE(value == 0u); // Deselecting ARM7 exposes zero on the entire Slot-2 window.
    uint8_t boundary = 0;
    REQUIRE_FALSE(map.arm9Bus().read8(0x0B000000, boundary, memory::CpuArm9)); // Slot-2 window ends before 0x0B000000.
}

TEST_CASE("ARM9 and ARM7 see distinct physical memory at 0x03800000") {
    memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.arm7Bus().write32(0x03800000, 0x77777777, memory::CpuArm7));
    REQUIRE(map.arm9Bus().write32(0x03800000, 0x99999999, memory::CpuArm9));
    uint32_t arm7Value = 0, arm9Value = 0;
    REQUIRE(map.arm7Bus().read32(0x03800000, arm7Value, memory::CpuArm7));
    REQUIRE(map.arm9Bus().read32(0x03800000, arm9Value, memory::CpuArm9));
    REQUIRE(arm7Value == 0x77777777);
    REQUIRE(arm9Value == 0x99999999);
}

TEST_CASE("WRAMCNT routes the two physical 16 KiB banks for all four modes") {
    memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.wramBank(0)->size == 0x4000);
    REQUIRE(map.wramBank(1)->size == 0x4000);

    uint32_t bank0Value = 0x11111111, bank1Value = 0x22222222;
    REQUIRE(map.wramBank(0)->write(0, 4, memory::CpuArm9, bank0Value));
    REQUIRE(map.wramBank(1)->write(0, 4, memory::CpuArm9, bank1Value));

    uint32_t a9 = 0, a7 = 0;
    REQUIRE(map.arm9Bus().write8(0x04000247, 0, memory::CpuArm9));
    REQUIRE(map.arm9Bus().read32(0x03000000, a9, memory::CpuArm9));
    REQUIRE(map.arm7Bus().read32(0x03000000, a7, memory::CpuArm7));
    REQUIRE(a9 == 0x11111111);
    REQUIRE(map.arm7Bus().read32(0x03800000, a7, memory::CpuArm7));
    REQUIRE(a7 != a9);

    REQUIRE(map.arm9Bus().write8(0x04000247, 1, memory::CpuArm9));
    REQUIRE(map.arm9Bus().read32(0x03000000, a9, memory::CpuArm9));
    REQUIRE(map.arm7Bus().read32(0x03000000, a7, memory::CpuArm7));
    REQUIRE(a9 == 0x22222222);
    REQUIRE(a7 == 0x11111111);
    uint8_t status = 0xFF;
    REQUIRE(map.arm7Bus().read8(0x04000241, status, memory::CpuArm7));
    REQUIRE(status == 1);
    REQUIRE_FALSE(map.arm7Bus().write8(0x04000241, 2, memory::CpuArm7));
    uint8_t control = 0;
    REQUIRE(map.arm9Bus().read8(0x04000247, control, memory::CpuArm9));
    REQUIRE(control == 1);

    REQUIRE(map.arm9Bus().write8(0x04000247, 2, memory::CpuArm9));
    REQUIRE(map.arm9Bus().read32(0x03000000, a9, memory::CpuArm9));
    REQUIRE(map.arm7Bus().read32(0x03000000, a7, memory::CpuArm7));
    REQUIRE(a9 == 0x11111111);
    REQUIRE(a7 == 0x22222222);

    REQUIRE(map.arm9Bus().write8(0x04000247, 3, memory::CpuArm9));
    REQUIRE(map.arm7Bus().read32(0x03000000, a7, memory::CpuArm7));
    REQUIRE(a7 == 0x11111111);
    REQUIRE_FALSE(map.arm9Bus().read32(0x03000000, a9, memory::CpuArm9));
}

TEST_CASE("ARM7 private WRAM mirrors into the shared window when WRAMCNT allocates zero banks") {
    memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.arm7Bus().write32(0x03800000, 0xA1B2C3D4, memory::CpuArm7));
    uint32_t value = 0;
    REQUIRE(map.arm7Bus().read32(0x03000000, value, memory::CpuArm7));
    REQUIRE(value == 0xA1B2C3D4);
    REQUIRE(map.arm7Bus().read32(0x037F0000, value, memory::CpuArm7));
    REQUIRE(value == 0xA1B2C3D4);
}

TEST_CASE("VRAM address windows remain CPU-specific placeholders with separate boundaries") {
    memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.arm9Bus().write8(0x04000240, 0x81, memory::CpuArm9)); // A -> Engine A BG
    REQUIRE(map.arm9Bus().write8(0x04000242, 0x84, memory::CpuArm9)); // C -> Engine B BG
    REQUIRE(map.arm9Bus().write8(0x04000243, 0x82, memory::CpuArm9)); // D -> ARM7 VRAM
    REQUIRE(map.arm9Bus().write32(0x06000000, 0x11111111, memory::CpuArm9));
    REQUIRE(map.arm9Bus().write32(0x06200000, 0x22222222, memory::CpuArm9));
    REQUIRE(map.arm7Bus().write32(0x06000000, 0x33333333, memory::CpuArm7));
    uint32_t a = 0, b = 0, arm7 = 0;
    REQUIRE(map.arm9Bus().read32(0x06000000, a, memory::CpuArm9));
    REQUIRE(map.arm9Bus().read32(0x06200000, b, memory::CpuArm9));
    REQUIRE(map.arm7Bus().read32(0x06000000, arm7, memory::CpuArm7));
    REQUIRE(a == 0x11111111);
    REQUIRE(b == 0x22222222);
    REQUIRE(arm7 == 0x33333333);
}

TEST_CASE("shared WRAM aliases mirror the allocated bank across each CPU window") {
    memory::DsMemoryMap map;
    REQUIRE(map.ready());
    REQUIRE(map.arm9Bus().write8(0x04000247, 2, memory::CpuArm9));
    REQUIRE(map.arm9Bus().write32(0x03000000, 0xCAFEBABE, memory::CpuArm9));
    uint32_t value = 0;
    REQUIRE(map.arm9Bus().read32(0x03FFC000, value, memory::CpuArm9));
    REQUIRE(value == 0xCAFEBABE);
    REQUIRE(map.arm7Bus().read32(0x037FC000, value, memory::CpuArm7));
    REQUIRE(value != 0xCAFEBABE);
}

TEST_CASE("MMIO registry validates CPU, access kind, and width and logs unmodeled registers") {
    memory::MmioRegistry registry(0x1000);
    unsigned reads = 0, writes = 0, unmodeled = 0;
    REQUIRE(registry.registerRegister(
        0x100, memory::MmioWidth8 | memory::MmioWidth32,
        memory::MmioArm9, true, false,
        [&](unsigned, uint32_t, memory::AccessKind, uint32_t& value) {
            ++reads; value = 0x5A; return true;
        },
        [&](unsigned, uint32_t, memory::AccessKind, uint32_t) {
            ++writes; return true;
        }));
    registry.setUnmodeledAccessHandler(
        [&](uint32_t, unsigned, memory::AccessKind, bool) { ++unmodeled; });

    uint32_t value = 0;
    REQUIRE(registry.read(0x100, 1, memory::CpuArm9, value));
    REQUIRE(value == 0x5A);
    REQUIRE(registry.write(0x100, 4, memory::CpuArm9, 7));
    REQUIRE(reads == 1);
    REQUIRE(writes == 1);
    REQUIRE_FALSE(registry.read(0x100, 2, memory::CpuArm9, value));
    REQUIRE_FALSE(registry.read(0x100, 1, memory::CpuArm7, value));
    REQUIRE_FALSE(registry.write(0x100, 1, memory::DmaArm9, 1));
    REQUIRE(registry.read(0x200, 4, memory::CpuArm9, value));
    REQUIRE(value == 0);
    REQUIRE(unmodeled == 1);
}

TEST_CASE("memory bus reports alignment and bounds failures through invalid handler") {
    auto ram = std::make_shared<memory::RamRegion>(15);
    memory::MemoryBus bus(memory::AlignmentPolicy::Strict);
    REQUIRE(bus.map(0x1000, ram));
    unsigned invalidCount = 0;
    memory::BusError lastError = memory::BusError::None;
    bus.setInvalidAccessHandler([&](uint32_t, unsigned, memory::AccessKind,
                                    memory::BusError error) {
        ++invalidCount; lastError = error;
    });
    uint16_t half = 0;
    REQUIRE_FALSE(bus.read16(0x1001, half, memory::CpuArm9));
    REQUIRE(lastError == memory::BusError::Alignment);
    uint32_t word = 0;
    REQUIRE_FALSE(bus.read32(0x1010, word, memory::CpuArm9));
    REQUIRE(lastError == memory::BusError::Unmapped);
    REQUIRE(invalidCount == 2);
    REQUIRE_FALSE(bus.read16(0x100E, half, memory::CpuArm9));
    REQUIRE(lastError == memory::BusError::OutOfBounds);
    REQUIRE(invalidCount == 3);
}

TEST_CASE("instruction fetch enforces ARM word and Thumb halfword alignment") {
    auto ram = std::make_shared<memory::RamRegion>(16);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x1200, ram));
    memory::BusError error = memory::BusError::None;
    bus.setInvalidAccessHandler([&](uint32_t, unsigned, memory::AccessKind, memory::BusError e) { error = e; });
    uint32_t armOpcode = 0;
    uint16_t thumbOpcode = 0;
    REQUIRE_FALSE(bus.fetch32(0x1202, armOpcode, memory::CpuArm9));
    REQUIRE(error == memory::BusError::Alignment);
    REQUIRE_FALSE(bus.fetch16(0x1201, thumbOpcode, memory::CpuArm9));
    REQUIRE(error == memory::BusError::Alignment);
}

TEST_CASE("Thumb decoder recognizes common 16-bit instruction classes") {
    REQUIRE(cpu::interp::decodeThumb(0x2007).implemented);
    REQUIRE(cpu::interp::decodeThumb(0x2807).implemented);
    REQUIRE(cpu::interp::decodeThumb(0x1882).implemented);
    REQUIRE(cpu::interp::decodeThumb(0x4148).implemented); // P11 implements the complete Format 4 ALU class
    REQUIRE(cpu::interp::decodeThumb(0x6000).implemented);
    REQUIRE(cpu::interp::decodeThumb(0xD001).implemented);
    REQUIRE(cpu::interp::decodeThumb(0xB400).implemented);
}

TEST_CASE("Thumb MOV CMP ADD SUB immediate and register forms execute with PC plus four") {
    auto ram = std::make_shared<memory::RamRegion>(128);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x1000, ram));
    const uint16_t code[] = {
        0x2007, // MOV r0,#7
        0x2105, // MOV r1,#5
        0x1842, // ADD r2,r0,r1
        0x3A02, // SUB r2,#2
        0x3002, // ADD r0,#2
        0x2A0A  // CMP r2,#10
    };
    for (unsigned i = 0; i < 6; ++i)
        REQUIRE(bus.write16(0x1000 + i * 2, code[i], memory::CpuArm9));
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x1000;
    REQUIRE(cpu.readPc() == 0x1004);
    for (unsigned i = 0; i < 6; ++i)
        REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[0] == 9);
    REQUIRE(cpu.r[1] == 5);
    REQUIRE(cpu.r[2] == 10);
    REQUIRE(cpu.cpsr.z());
    REQUIRE(cpu.currentPc() == 0x100C);
}

TEST_CASE("Thumb word and byte memory operations use the selected memory bus") {
    auto ram = std::make_shared<memory::RamRegion>(256);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x2000, ram));
    const uint16_t code[] = {
        0x6008, // STR r0,[r1,#0]
        0x680A, // LDR r2,[r1,#0]
        0x7008, // STRB r0,[r1,#0]
        0x780B  // LDRB r3,[r1,#0]
    };
    for (unsigned i = 0; i < 4; ++i)
        REQUIRE(bus.write16(0x2000 + i * 2, code[i], memory::CpuArm9));
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x2000;
    cpu.r[0] = 0xA5;
    cpu.r[1] = 0x2080;
    for (unsigned i = 0; i < 4; ++i)
        REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[2] == 0xA5);
    REQUIRE(cpu.r[3] == 0xA5);
}

TEST_CASE("Thumb halfword load and store preserve width and bounds") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x2800, ram));
    REQUIRE(bus.write16(0x2800, 0x8008, memory::CpuArm9)); // STRH r0,[r1,#0]
    REQUIRE(bus.write16(0x2802, 0x880A, memory::CpuArm9)); // LDRH r2,[r1,#0]
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x2800;
    cpu.r[0] = 0xBEEF;
    cpu.r[1] = 0x2830;
    REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[2] == 0xBEEF);
}

TEST_CASE("Thumb register shifts handle 32-bit edge counts and carry") {
    auto ram = std::make_shared<memory::RamRegion>(32);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x2C00, ram));
    REQUIRE(bus.write16(0x2C00, 0x4088, memory::CpuArm9)); // LSL r0,r1
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x2C00;
    cpu.r[0] = 0x80000001;
    cpu.r[1] = 32;
    REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[0] == 0);
    REQUIRE(cpu.cpsr.z());
    REQUIRE(cpu.cpsr.c());
}

TEST_CASE("Thumb conditional and unconditional branches use current PC plus four") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x3000, ram));
    REQUIRE(bus.write16(0x3000, 0xD001, memory::CpuArm9)); // BEQ +2
    REQUIRE(bus.write16(0x3006, 0xE001, memory::CpuArm9)); // B +2
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x3000;
    cpu.cpsr.setFlag(1u << 30, true);
    auto branch = cpu::interp::stepArm(cpu, bus);
    REQUIRE(branch.status == cpu::interp::StepStatus::Branch);
    REQUIRE(cpu.currentPc() == 0x3006);
    branch = cpu::interp::stepArm(cpu, bus);
    REQUIRE(branch.status == cpu::interp::StepStatus::Branch);
    REQUIRE(cpu.currentPc() == 0x300C);
}

TEST_CASE("BX round trips between Thumb and ARM without changing banked registers") {
    auto ram = std::make_shared<memory::RamRegion>(0x1040);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x4000, ram));
    REQUIRE(bus.write16(0x4000, 0x4700, memory::CpuArm9)); // BX r0
    REQUIRE(bus.write32(0x5000, 0xE12FFF10, memory::CpuArm9)); // BX r0
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x4000;
    cpu.r[0] = 0x5000;
    cpu.r[13] = 0x11110000;
    cpu.banked.user_sp_lr[0] = 0x22220000;
    auto result = cpu::interp::stepArm(cpu, bus);
    REQUIRE(result.status == cpu::interp::StepStatus::Branch);
    REQUIRE_FALSE(cpu.cpsr.t());
    REQUIRE(cpu.currentPc() == 0x5000);
    REQUIRE(cpu.r[13] == 0x11110000);
    REQUIRE(cpu.banked.user_sp_lr[0] == 0x22220000);
    cpu.r[0] = 0x4001;
    result = cpu::interp::stepArm(cpu, bus);
    REQUIRE(result.status == cpu::interp::StepStatus::Branch);
    REQUIRE(cpu.cpsr.t());
    REQUIRE(cpu.currentPc() == 0x4000);
}

TEST_CASE("Thumb BLX register exists on ARM9 but is explicitly unimplemented on ARM7") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x6000, ram));
    REQUIRE(bus.write16(0x6000, 0x4780, memory::CpuArm9)); // BLX r0
    cpu::Arm9State arm9;
    arm9.setThumbMode(true);
    arm9.r[15] = 0x6000;
    arm9.r[0] = 0x7000;
    auto arm9Result = cpu::interp::stepArm(arm9, bus, memory::CpuArm9);
    REQUIRE(arm9Result.status == cpu::interp::StepStatus::Branch);
    REQUIRE_FALSE(arm9.cpsr.t());
    REQUIRE(arm9.r[14] == 0x6003);

    cpu::Arm7State arm7;
    arm7.setThumbMode(true);
    arm7.r[15] = 0x6000;
    arm7.r[0] = 0x7000;
    auto arm7Result = cpu::interp::stepArm(arm7, bus, memory::CpuArm7);
    REQUIRE(arm7Result.status == cpu::interp::StepStatus::Unimplemented);
    REQUIRE(arm7.currentPc() == 0x6000);
    REQUIRE(arm7.r[14] == 0);
}

TEST_CASE("Thumb SP-relative and PC-relative loads honor architectural alignment") {
    auto ram = std::make_shared<memory::RamRegion>(256);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x8000, ram));
    REQUIRE(bus.write16(0x8000, 0x9800, memory::CpuArm9)); // LDR r0,[SP,#0]
    REQUIRE(bus.write16(0x8002, 0x4800, memory::CpuArm9)); // LDR r0,[PC,#0]
    REQUIRE(bus.write32(0x8080, 0x12345678, memory::CpuArm9));
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x8000;
    cpu.r[13] = 0x8080;
    REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[0] == 0x12345678);
    cpu.r[15] = 0x8002;
    REQUIRE(bus.write32(0x8004, 0x87654321, memory::CpuArm9));
    REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[0] == 0x87654321);
}

TEST_CASE("Thumb PUSH and POP preserve registers and update stack pointer") {
    auto ram = std::make_shared<memory::RamRegion>(32);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x9000, ram));
    REQUIRE(bus.write16(0x9000, 0xB401, memory::CpuArm9)); // PUSH {r0}
    REQUIRE(bus.write16(0x9002, 0xBC01, memory::CpuArm9)); // POP {r0}
    cpu::Arm9State cpu;
    cpu.setThumbMode(true);
    cpu.r[15] = 0x9000;
    cpu.r[13] = 0x9010;
    cpu.r[0] = 0x12345678;
    REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.currentPc() == 0x9002);
    REQUIRE(cpu.r[13] == 0x900C);
    cpu.r[0] = 0;
    REQUIRE(cpu::interp::stepArm(cpu, bus).status == cpu::interp::StepStatus::Ok);
    REQUIRE(cpu.r[0] == 0x12345678);
    REQUIRE(cpu.r[13] == 0x9010);
}
