#pragma once
#include "../interrupts/irq_controller.h"
#include <array>
#include <cstdint>
#include <functional>

namespace dsdou::peripherals {

class TimerBank {
public:
    using OverflowCallback = std::function<void(unsigned)>;

    explicit TimerBank(interrupts::CpuId cpu, OverflowCallback onOverflow = {});

    void writeReload(unsigned timer, uint16_t value);
    void writeControl(unsigned timer, uint16_t value);
    uint16_t readCounter(unsigned timer) const;
    uint16_t readReload(unsigned timer) const;
    uint16_t readControl(unsigned timer) const;

    // Input is measured in scheduler master ticks; one timer tick is two master ticks.
    void advanceMasterTicks(uint64_t masterTicks);

private:
    struct Timer {
        uint16_t reload = 0;
        uint16_t counter = 0;
        uint16_t control = 0;
        uint32_t prescalerPhase = 0;
    };
    interrupts::CpuId cpu_;
    OverflowCallback onOverflow_;
    std::array<Timer, 4> timers_{};
    uint8_t masterPhase_ = 0;

    static uint32_t prescaler(uint16_t control);
    bool increment(unsigned timer);
    void tick();
};

} // namespace dsdou::peripherals
