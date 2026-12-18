#pragma once
#include "../interrupts/irq_controller.h"
#include "../memory/memory_bus.h"
#include <array>
#include <cstdint>
#include <functional>

namespace dsdou::peripherals {

enum class DmaStartEvent : uint8_t { VBlank, HBlank, Cartridge };

class DmaController {
public:
    using CompletionCallback = std::function<void(unsigned)>;

    DmaController(interrupts::CpuId cpu, memory::MemoryBus& bus,
                  CompletionCallback onCompletion = {});

    void writeSource(unsigned channel, uint32_t address);
    void writeDestination(unsigned channel, uint32_t address);
    void writeControl(unsigned channel, uint32_t value);
    uint32_t readSource(unsigned channel) const;
    uint32_t readDestination(unsigned channel) const;
    uint32_t readControl(unsigned channel) const;

    void trigger(DmaStartEvent event);
    uint64_t completedTransfers() const { return completed_; }
    uint64_t failedTransfers() const { return failed_; }

private:
    struct Channel {
        uint32_t source = 0;
        uint32_t destination = 0;
        uint32_t control = 0;
    };
    interrupts::CpuId cpu_;
    memory::MemoryBus& bus_;
    CompletionCallback onCompletion_;
    std::array<Channel, 4> channels_{};
    uint64_t completed_ = 0;
    uint64_t failed_ = 0;

    unsigned startTiming(uint32_t control) const;
    bool eventMatches(uint32_t control, DmaStartEvent event) const;
    bool transfer(unsigned channel);
};

} // namespace dsdou::peripherals
