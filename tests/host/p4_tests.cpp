#include <catch2/catch_test_macros.hpp>
#include "scheduler/deterministic_scheduler.h"
#include "interrupts/irq_controller.h"
#include "peripherals/timer_bank.h"
#include "peripherals/dma_controller.h"
#include "memory/memory_bus.h"
#include "memory/region.h"
#include "memory/ds_memory_map.h"
#include "cpu/cpu_boot_status.h"
#include "cpu/arm9/arm9_state.h"
#include "cpu/arm7/arm7_state.h"
#include "cpu/interpreter/interpreter.h"
#include "bios/bios_hle.h"

#include <cstdint>
#include <vector>
#include <algorithm>

using namespace dsdou;

class RecordingRegion final : public memory::Region {
public:
    explicit RecordingRegion(uint32_t size) : Region(size), bytes(size, 0) {}
    bool read(uint32_t offset, unsigned width, memory::AccessKind kind, uint32_t& value) override {
        accesses.push_back(kind);
        if (uint64_t(offset) + width > bytes.size()) return false;
        value = 0;
        for (unsigned i = 0; i < width; ++i) value |= uint32_t(bytes[offset + i]) << (i * 8);
        return true;
    }
    bool write(uint32_t offset, unsigned width, memory::AccessKind kind, uint32_t value) override {
        accesses.push_back(kind);
        if (uint64_t(offset) + width > bytes.size()) return false;
        for (unsigned i = 0; i < width; ++i) bytes[offset + i] = static_cast<uint8_t>(value >> (i * 8));
        return true;
    }
    std::vector<uint8_t> bytes;
    std::vector<memory::AccessKind> accesses;
};

TEST_CASE("P4 scheduler advances in a fixed ARM9 then ARM7 order") {
    scheduler::DeterministicScheduler clock;
    std::vector<int> order;
    auto arm9 = [&]() -> uint32_t { order.push_back(9); return 2; };
    auto arm7 = [&]() -> uint32_t { order.push_back(7); return 1; };

    clock.stepInstructionPair(arm9, arm7);

    REQUIRE(order == std::vector<int>{9, 7});
    REQUIRE(clock.now() == 4); // ARM9 cycles are 1 master tick; ARM7 cycles are 2.
}

TEST_CASE("P4 scheduler dispatches equal-timestamp events in insertion order") {
    scheduler::DeterministicScheduler clock;
    std::vector<int> events;
    clock.scheduleAt(2, [&] { events.push_back(1); });
    clock.scheduleAt(2, [&] { events.push_back(2); });
    clock.scheduleAt(4, [&] { events.push_back(3); });

    clock.stepInstructionPair([] { return 2u; }, [] { return 1u; });

    REQUIRE(events == std::vector<int>{1, 2, 3});
    REQUIRE(clock.now() == 4);
}

TEST_CASE("P4 scheduler produces identical event traces across repeated runs") {
    const auto run = [] {
        scheduler::DeterministicScheduler clock;
        std::vector<uint64_t> trace;
        clock.scheduleAt(1, [&] { trace.push_back(clock.now()); });
        clock.scheduleAt(3, [&] { trace.push_back(clock.now()); });
        clock.stepInstructionPair([] { return 1u; }, [] { return 1u; });
        clock.stepInstructionPair([] { return 1u; }, [] { return 1u; });
        return trace;
    };
    REQUIRE(run() == run());
}

TEST_CASE("IRQ controller requires IME and an enabled pending source") {
    interrupts::IrqController irq;
    constexpr uint32_t timer0 = 1u << 3;
    irq.raise(interrupts::CpuId::Arm9, timer0);
    irq.writeIe(interrupts::CpuId::Arm9, timer0);
    REQUIRE_FALSE(irq.irqAsserted(interrupts::CpuId::Arm9));
    irq.writeIme(interrupts::CpuId::Arm9, 1);
    REQUIRE(irq.irqAsserted(interrupts::CpuId::Arm9));
    irq.writeIe(interrupts::CpuId::Arm9, 0);
    REQUIRE_FALSE(irq.irqAsserted(interrupts::CpuId::Arm9));
}

TEST_CASE("IRQ IF is write-one-to-acknowledge and CPU controllers are isolated") {
    interrupts::IrqController irq;
    constexpr uint32_t timer0 = 1u << 3;
    constexpr uint32_t dma0 = 1u << 8;
    irq.raise(interrupts::CpuId::Arm9, timer0 | dma0);
    irq.raise(interrupts::CpuId::Arm7, dma0);
    irq.writeIf(interrupts::CpuId::Arm9, timer0);

    REQUIRE(irq.readIf(interrupts::CpuId::Arm9) == dma0);
    REQUIRE(irq.readIf(interrupts::CpuId::Arm7) == dma0);
    irq.writeIf(interrupts::CpuId::Arm7, dma0);
    REQUIRE(irq.readIf(interrupts::CpuId::Arm7) == 0);
    REQUIRE(irq.readIf(interrupts::CpuId::Arm9) == dma0);
}

TEST_CASE("IRQ controller reports the enabled pending bitmask per CPU") {
    interrupts::IrqController irq;
    constexpr uint32_t timer0 = 1u << 3;
    constexpr uint32_t timer1 = 1u << 4;
    irq.writeIme(interrupts::CpuId::Arm9, 1);
    irq.writeIe(interrupts::CpuId::Arm9, timer0 | timer1);
    irq.raise(interrupts::CpuId::Arm9, timer0 | timer1);
    irq.writeIe(interrupts::CpuId::Arm7, timer1);
    irq.raise(interrupts::CpuId::Arm7, timer1);

    REQUIRE(irq.pendingEnabled(interrupts::CpuId::Arm9) == (timer0 | timer1));
    REQUIRE(irq.pendingEnabled(interrupts::CpuId::Arm7) == timer1);
    REQUIRE(irq.irqAsserted(interrupts::CpuId::Arm9));
    REQUIRE_FALSE(irq.irqAsserted(interrupts::CpuId::Arm7));
}

TEST_CASE("P4 timers reload and overflow at the selected prescaler") {
    std::vector<unsigned> overflows;
    peripherals::TimerBank timers(interrupts::CpuId::Arm9,
        [&](unsigned index) { overflows.push_back(index); });
    timers.writeReload(0, 0xFFFE);
    timers.writeControl(0, 0x00C0); // enabled, IRQ, prescaler 1
    timers.advanceMasterTicks(4); // two 33.5 MHz timer ticks
    REQUIRE(timers.readCounter(0) == 0xFFFE);
    REQUIRE(overflows == std::vector<unsigned>{0});
}

TEST_CASE("P4 timer prescaler and cascade use peripheral clock ticks") {
    peripherals::TimerBank timers(interrupts::CpuId::Arm7);
    timers.writeReload(0, 0xFFFE);
    timers.writeReload(1, 0xFFFE);
    timers.writeControl(0, 0x0081); // enabled, prescaler 64
    timers.writeControl(1, 0x0084); // enabled, cascade from timer 0
    timers.advanceMasterTicks(2 * 63);
    REQUIRE(timers.readCounter(0) == 0xFFFE);
    REQUIRE(timers.readCounter(1) == 0xFFFE);
    timers.advanceMasterTicks(2);
    REQUIRE(timers.readCounter(0) == 0xFFFF);
    REQUIRE(timers.readCounter(1) == 0xFFFE);
    timers.advanceMasterTicks(2 * 64);
    REQUIRE(timers.readCounter(0) == 0xFFFE);
    REQUIRE(timers.readCounter(1) == 0xFFFF);
}

TEST_CASE("P4 timer overflow callback is suppressed unless its IRQ bit is set") {
    unsigned irqCount = 0;
    peripherals::TimerBank timers(interrupts::CpuId::Arm7,
        [&](unsigned) { ++irqCount; });
    timers.writeReload(2, 0xFFFF);
    timers.writeControl(2, 0x0080);
    timers.advanceMasterTicks(2);
    REQUIRE(irqCount == 0);
    timers.writeControl(2, 0x00C0);
    timers.advanceMasterTicks(2);
    REQUIRE(irqCount == 1);
}

TEST_CASE("P4 timers receive guest-time advancement from the central scheduler") {
    peripherals::TimerBank timers(interrupts::CpuId::Arm9);
    timers.writeReload(0, 0xFFFE);
    timers.writeControl(0, 0x0080);
    scheduler::DeterministicScheduler clock;
    clock.addTickListener([&](uint64_t ticks) { timers.advanceMasterTicks(ticks); });
    clock.stepInstructionPair([] { return 2u; }, [] { return 0u; });
    REQUIRE(timers.readCounter(0) == 0xFFFF);
    REQUIRE(clock.now() == 2);
}

TEST_CASE("P4 immediate DMA copies words through the DMA access kind") {
    auto ram = std::make_shared<RecordingRegion>(128);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    REQUIRE(bus.write32(0x02000000, 0x12345678, memory::CpuArm9));
    REQUIRE(bus.write32(0x02000004, 0xAABBCCDD, memory::CpuArm9));
    unsigned completed = 0;
    peripherals::DmaController dma(interrupts::CpuId::Arm9, bus,
        [&](unsigned) { ++completed; });
    dma.writeSource(0, 0x02000000);
    dma.writeDestination(0, 0x02000010);
    dma.writeControl(0, (1u << 31) | (1u << 30) | (1u << 26) | 2u);
    uint32_t a = 0, b = 0;
    REQUIRE(bus.read32(0x02000010, a, memory::CpuArm9));
    REQUIRE(bus.read32(0x02000014, b, memory::CpuArm9));
    REQUIRE(a == 0x12345678);
    REQUIRE(b == 0xAABBCCDD);
    REQUIRE(completed == 1);
    REQUIRE(dma.completedTransfers() == 1);
    REQUIRE_FALSE(ram->accesses.empty());
    REQUIRE(std::count(ram->accesses.begin(), ram->accesses.end(), memory::DmaArm9) == 4);
}

TEST_CASE("P4 DMA rejects unmapped source or destination without raising completion IRQ") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    unsigned completed = 0;
    peripherals::DmaController dma(interrupts::CpuId::Arm7, bus,
        [&](unsigned) { ++completed; });
    dma.writeSource(0, 0x03000000);
    dma.writeDestination(0, 0x02000000);
    dma.writeControl(0, (1u << 31) | (1u << 30) | (1u << 26) | 1u);
    REQUIRE(completed == 0);
    REQUIRE(dma.failedTransfers() == 1);
}

TEST_CASE("P4 event-triggered DMA waits for its matching scheduler event") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    REQUIRE(bus.write32(0x02000000, 0xCAFEBABE, memory::CpuArm7));
    peripherals::DmaController dma(interrupts::CpuId::Arm7, bus);
    dma.writeSource(0, 0x02000000);
    dma.writeDestination(0, 0x02000004);
    dma.writeControl(0, (1u << 31) | (1u << 26) | (2u << 21) | (2u << 23) | (1u << 28) | 1u);
    uint32_t value = 0;
    REQUIRE(bus.read32(0x02000004, value, memory::CpuArm7));
    REQUIRE(value == 0);
    dma.trigger(peripherals::DmaStartEvent::VBlank);
    REQUIRE(bus.read32(0x02000004, value, memory::CpuArm7));
    REQUIRE(value == 0xCAFEBABE);
}

TEST_CASE("P4 IRQ exception entry banks LR and SPSR and SUBS-PC return restores state") {
    cpu::Arm9State state;
    state.resetForHomebrew(0x02001000, 0x02008000);
    state.r[15] = 0x02001000;
    state.r[13] = 0x02007000;
    const uint32_t oldCpsr = state.getCpsr();
    REQUIRE(state.enterException(cpu::ExceptionKind::Irq) == cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.cpsr.mode() == cpu::ProcessorMode::Irq);
    REQUIRE(state.r[15] == 0x18);
    REQUIRE(state.r[14] == 0x02001004);
    REQUIRE(state.cpsr.i());
    REQUIRE(state.banked.spsr_irq == oldCpsr);
    REQUIRE(state.returnFromIrq() == cpu::ExceptionReturnStatus::Returned);
    REQUIRE(state.cpsr.mode() == cpu::ProcessorMode::Supervisor);
    REQUIRE(state.r[15] == 0x02001000);
    REQUIRE(state.getCpsr() == oldCpsr);
}

TEST_CASE("P4 SWI exception entry handles Thumb return address and enters ARM Supervisor mode") {
    cpu::Arm7State state;
    state.resetForHomebrew(0x02002000);
    state.setThumbMode(true);
    state.r[15] = 0x02002000;
    const uint32_t oldCpsr = state.getCpsr();
    REQUIRE(state.enterException(cpu::ExceptionKind::SoftwareInterrupt) == cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.cpsr.mode() == cpu::ProcessorMode::Supervisor);
    REQUIRE_FALSE(state.cpsr.t());
    REQUIRE(state.r[15] == 0x08);
    REQUIRE(state.r[14] == 0x02002002);
    REQUIRE(state.banked.spsr_svc == oldCpsr);
    REQUIRE(state.returnFromSwi() == cpu::ExceptionReturnStatus::Returned);
    REQUIRE(state.currentPc() == 0x02002002);
    REQUIRE(state.getCpsr() == oldCpsr);
}

TEST_CASE("P8 abort and undefined exception entry and return restore the saved state") {
    cpu::Arm9State state;
    state.resetForHomebrew(0x1000);
    REQUIRE(state.enterException(cpu::ExceptionKind::DataAbort) == cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.cpsr.mode() == cpu::ProcessorMode::Abort);
    REQUIRE(state.currentPc() == 0x10);
    REQUIRE(state.r[14] == 0x1008);
    REQUIRE(state.returnFromException(cpu::ExceptionKind::DataAbort) == cpu::ExceptionReturnStatus::Returned);
    REQUIRE(state.currentPc() == 0x1000);
    REQUIRE(state.enterException(cpu::ExceptionKind::UndefinedInstruction) == cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.cpsr.mode() == cpu::ProcessorMode::Undefined);
    REQUIRE(state.currentPc() == 0x04);
    REQUIRE(state.r[14] == 0x1004);
    REQUIRE(state.returnFromException(cpu::ExceptionKind::UndefinedInstruction) == cpu::ExceptionReturnStatus::Returned);
    REQUIRE(state.currentPc() == 0x1004);
}

TEST_CASE("P4 BIOS HLE Div returns signed quotient remainder and absolute quotient") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    interrupts::IrqController irq;
    std::array<uint32_t,16> r{};
    r[0] = static_cast<uint32_t>(-1234);
    r[1] = 10;
    auto result = bios::BiosHle::execute(0x09, r, bus, memory::CpuArm9, irq);
    REQUIRE(result.status == bios::HleStatus::Handled);
    REQUIRE(static_cast<int32_t>(r[0]) == -123);
    REQUIRE(static_cast<int32_t>(r[1]) == -4);
    REQUIRE(r[3] == 123);
}

TEST_CASE("P4 BIOS HLE Div by zero returns deterministic error without hanging") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    interrupts::IrqController irq;
    std::array<uint32_t,16> r{};
    r[0] = 99; r[1] = 0;
    auto result = bios::BiosHle::execute(0x09, r, bus, memory::CpuArm9, irq);
    REQUIRE(result.status == bios::HleStatus::DivideByZero);
    REQUIRE(r[0] == 99);
    REQUIRE(r[1] == 0);
}

TEST_CASE("P4 BIOS HLE Sqrt returns floor integer square root at boundaries") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    interrupts::IrqController irq;
    std::array<uint32_t,16> r{};
    r[0] = 0xFFFFFFFFu;
    REQUIRE(bios::BiosHle::execute(0x0D, r, bus, memory::CpuArm9, irq).status == bios::HleStatus::Handled);
    REQUIRE(r[0] == 65535);
    r[0] = 2;
    bios::BiosHle::execute(0x0D, r, bus, memory::CpuArm9, irq);
    REQUIRE(r[0] == 1);
}

TEST_CASE("P4 BIOS CpuSet copies words and fills halfwords") {
    auto ram = std::make_shared<memory::RamRegion>(128);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    interrupts::IrqController irq;
    REQUIRE(bus.write32(0x02000000, 0x12345678, memory::CpuArm9));
    REQUIRE(bus.write32(0x02000004, 0xAABBCCDD, memory::CpuArm9));
    std::array<uint32_t,16> r{};
    r[0]=0x02000000; r[1]=0x02000020; r[2]=(1u<<26)|2u;
    REQUIRE(bios::BiosHle::execute(0x0B,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Handled);
    uint32_t a=0,b=0;
    REQUIRE(bus.read32(0x02000020,a,memory::CpuArm9));
    REQUIRE(bus.read32(0x02000024,b,memory::CpuArm9));
    REQUIRE(a==0x12345678); REQUIRE(b==0xAABBCCDD);
    r[0]=0x02000000; r[1]=0x02000030; r[2]=(1u<<24)|2u;
    REQUIRE(bios::BiosHle::execute(0x0B,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Handled);
    uint16_t h0=0,h1=0;
    REQUIRE(bus.read16(0x02000030,h0,memory::CpuArm9));
    REQUIRE(bus.read16(0x02000032,h1,memory::CpuArm9));
    REQUIRE(h0==0x5678); REQUIRE(h1==0x5678);
}

TEST_CASE("P4 BIOS CpuFastSet supports non-multiple-of-eight NDS word counts") {
    auto ram = std::make_shared<memory::RamRegion>(128);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    interrupts::IrqController irq;
    REQUIRE(bus.write32(0x02000000,0xCAFEBABE,memory::CpuArm7));
    std::array<uint32_t,16> r{};
    r[0]=0x02000000; r[1]=0x02000004; r[2]=(1u<<24)|3u;
    REQUIRE(bios::BiosHle::execute(0x0C,r,bus,memory::CpuArm7,irq).status==bios::HleStatus::Handled);
    uint32_t a=0,b=0,c=0;
    REQUIRE(bus.read32(0x02000004,a,memory::CpuArm7));
    REQUIRE(bus.read32(0x02000008,b,memory::CpuArm7));
    REQUIRE(bus.read32(0x0200000C,c,memory::CpuArm7));
    REQUIRE(a==0xCAFEBABE); REQUIRE(b==a); REQUIRE(c==a);
}

TEST_CASE("P4 BIOS IntrWait and VBlankIntrWait enable IME and return or wait deterministically") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    interrupts::IrqController irq;
    std::array<uint32_t,16> r{};
    r[0]=0; r[1]=1u<<3;
    irq.raise(interrupts::CpuId::Arm9,1u<<3);
    REQUIRE(bios::BiosHle::execute(0x04,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Handled);
    REQUIRE(irq.readIme(interrupts::CpuId::Arm9)==1);
    r[0]=1; r[1]=1u;
    REQUIRE(bios::BiosHle::execute(0x05,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Waiting);
    irq.raise(interrupts::CpuId::Arm9,1u);
    REQUIRE(bios::BiosHle::pollInterruptWait(1u,irq,interrupts::CpuId::Arm9).status==bios::HleStatus::Handled);
}

TEST_CASE("P4 BIOS Halt, WaitByLoop, and unsupported SWIs have explicit outcomes") {
    auto ram = std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x02000000, ram));
    interrupts::IrqController irq;
    std::array<uint32_t,16> r{};
    REQUIRE(bios::BiosHle::execute(0x06,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Waiting);
    irq.raise(interrupts::CpuId::Arm9,1u<<3);
    irq.writeIe(interrupts::CpuId::Arm9,1u<<3);
    REQUIRE(bios::BiosHle::execute(0x06,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Handled);
    r[0]=20;
    auto wait=bios::BiosHle::execute(0x03,r,bus,memory::CpuArm9,irq);
    REQUIRE(wait.status==bios::HleStatus::Handled);
    REQUIRE(wait.guestCycles>0);
    REQUIRE(bios::BiosHle::execute(0x7F,r,bus,memory::CpuArm9,irq).status==bios::HleStatus::Unimplemented);
}

TEST_CASE("P4 IRQ registers are mapped per CPU and IF remains write-one-to-acknowledge") {
    memory::DsMemoryMap map;
    auto& bus9=map.arm9Bus(); auto& bus7=map.arm7Bus();
    REQUIRE(bus9.write32(0x04000208,1,memory::CpuArm9));
    REQUIRE(bus9.write32(0x04000210,1u<<3,memory::CpuArm9));
    map.irqController().raise(interrupts::CpuId::Arm9,1u<<3);
    uint32_t value=0;
    REQUIRE(bus9.read32(0x04000214,value,memory::CpuArm9));
    REQUIRE(value==(1u<<3));
    REQUIRE(map.irqController().irqAsserted(interrupts::CpuId::Arm9));
    REQUIRE(bus9.write32(0x04000214,1u<<3,memory::CpuArm9));
    REQUIRE(bus9.read32(0x04000214,value,memory::CpuArm9));
    REQUIRE(value==0);
    REQUIRE(bus7.read32(0x04000214,value,memory::CpuArm7));
    REQUIRE(value==0);
}

TEST_CASE("P4 timer MMIO is advanced by scheduler ticks and raises its CPU IRQ") {
    memory::DsMemoryMap map;
    REQUIRE(map.arm9Bus().write16(0x04000100,0xFFFE,memory::CpuArm9));
    REQUIRE(map.arm9Bus().write16(0x04000102,0x00C0,memory::CpuArm9));
    scheduler::DeterministicScheduler clock;
    clock.addTickListener([&](uint64_t ticks){map.arm9Timers().advanceMasterTicks(ticks);});
    clock.stepInstructionPair([]{return 4u;},[]{return 0u;});
    uint16_t value=0;
    REQUIRE(map.arm9Bus().read16(0x04000100,value,memory::CpuArm9));
    REQUIRE(value==0xFFFE);
    REQUIRE(map.irqController().readIf(interrupts::CpuId::Arm9)==(1u<<3));
}

TEST_CASE("P4 DMA MMIO copies through ARM9 DMA access and raises channel IRQ") {
    memory::DsMemoryMap map;
    auto& bus=map.arm9Bus();
    REQUIRE(bus.write32(0x02000000,0x12345678,memory::CpuArm9));
    REQUIRE(bus.write32(0x02000004,0xAABBCCDD,memory::CpuArm9));
    REQUIRE(bus.write32(0x040000B0,0x02000000,memory::CpuArm9));
    REQUIRE(bus.write32(0x040000B4,0x02000010,memory::CpuArm9));
    REQUIRE(bus.write32(0x040000B8,(1u<<31)|(1u<<30)|(1u<<26)|2u,memory::CpuArm9));
    uint32_t a=0,b=0;
    REQUIRE(bus.read32(0x02000010,a,memory::CpuArm9));
    REQUIRE(bus.read32(0x02000014,b,memory::CpuArm9));
    REQUIRE(a==0x12345678); REQUIRE(b==0xAABBCCDD);
    REQUIRE(map.irqController().readIf(interrupts::CpuId::Arm9)==(1u<<8));
}

TEST_CASE("P4 interpreter reports ARM and Thumb SWI as exception traps for external HLE dispatch") {
    auto ram=std::make_shared<memory::RamRegion>(64);
    memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
    REQUIRE(bus.map(0x1000,ram));
    REQUIRE(bus.write32(0x1000,0xEF000900,memory::CpuArm9));
    REQUIRE(bus.write16(0x1004,0xDF09,memory::CpuArm9));
    cpu::Arm9State arm;
    arm.r[15]=0x1000;
    auto armResult=cpu::interp::stepArm(arm,bus,memory::CpuArm9);
    REQUIRE(armResult.status==cpu::interp::StepStatus::Exception);
    REQUIRE(arm.currentPc()==0x1000);
    arm.setThumbMode(true);
    arm.r[15]=0x1004;
    auto thumbResult=cpu::interp::stepArm(arm,bus,memory::CpuArm9);
    REQUIRE(thumbResult.status==cpu::interp::StepStatus::Exception);
    REQUIRE(arm.currentPc()==0x1004);
}

TEST_CASE("P4 ARM SWI return restores saved CPSR and resumes after the instruction") {
    cpu::Arm9State state;
    state.resetForHomebrew(0x02003000);
    const uint32_t oldCpsr=state.getCpsr();
    REQUIRE(state.enterException(cpu::ExceptionKind::SoftwareInterrupt)==cpu::ExceptionEntryStatus::Entered);
    REQUIRE(state.currentPc()==0x08);
    REQUIRE(state.r[14]==0x02003004);
    REQUIRE(state.returnFromSwi()==cpu::ExceptionReturnStatus::Returned);
    REQUIRE(state.currentPc()==0x02003004);
    REQUIRE(state.getCpsr()==oldCpsr);
}

TEST_CASE("P4 IRQ dispatch requires IME IE IF and an unmasked CPU CPSR") {
    interrupts::IrqController irq;
    constexpr uint32_t timer0=1u<<3;
    irq.writeIme(interrupts::CpuId::Arm9,1);
    irq.writeIe(interrupts::CpuId::Arm9,timer0);
    irq.raise(interrupts::CpuId::Arm9,timer0);
    bool entered=false;
    REQUIRE_FALSE(irq.dispatchIfUnmasked(interrupts::CpuId::Arm9,true,[&]{entered=true;}));
    REQUIRE_FALSE(entered);
    REQUIRE(irq.dispatchIfUnmasked(interrupts::CpuId::Arm9,false,[&]{entered=true;}));
    REQUIRE(entered);
}
