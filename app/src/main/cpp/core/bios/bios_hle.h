#pragma once
#include "../interrupts/irq_controller.h"
#include "../memory/memory_bus.h"
#include <array>
#include <cstdint>

namespace dsdou::bios {

enum class HleStatus : uint8_t {
    Handled, Waiting, Unimplemented, InvalidMemory, InvalidArgument, DivideByZero
};
struct HleResult {
    HleStatus status = HleStatus::Unimplemented;
    uint64_t guestCycles = 0;
};

class BiosHle {
public:
    static HleResult pollInterruptWait(uint32_t mask, interrupts::IrqController& irq, interrupts::CpuId cpu);
    static HleResult execute(uint8_t swi, std::array<uint32_t, 16>& registers,
                             memory::MemoryBus& bus, memory::AccessKind access,
                             interrupts::IrqController& irq);
private:
    static HleResult cpuSet(std::array<uint32_t,16>&, memory::MemoryBus&,
                            memory::AccessKind, bool fast);
    static HleResult waitInterrupt(std::array<uint32_t,16>&,
                                   interrupts::IrqController&, interrupts::CpuId,
                                   bool vblank);
};

} // namespace dsdou::bios
