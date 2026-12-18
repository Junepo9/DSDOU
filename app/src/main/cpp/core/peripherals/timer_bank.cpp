#include "timer_bank.h"
#include <algorithm>
#include <utility>

namespace dsdou::peripherals {

TimerBank::TimerBank(interrupts::CpuId cpu, OverflowCallback onOverflow)
    : cpu_(cpu), onOverflow_(std::move(onOverflow)) {}

uint32_t TimerBank::prescaler(uint16_t control) {
    static constexpr uint32_t divisors[] = {1, 64, 256, 1024};
    return divisors[control & 3u];
}

void TimerBank::writeReload(unsigned timer, uint16_t value) {
    if (timer >= timers_.size()) return;
    auto& t = timers_[timer];
    t.reload = value;
    if ((t.control & 0x80u) == 0) t.counter = value;
}

void TimerBank::writeControl(unsigned timer, uint16_t value) {
    if (timer >= timers_.size()) return;
    auto& t = timers_[timer];
    const bool wasEnabled = (t.control & 0x80u) != 0;
    t.control = value & 0x00C7u;
    const bool enabled = (t.control & 0x80u) != 0;
    if (!wasEnabled && enabled) t.counter = t.reload;
    if (!enabled || ((t.control ^ value) & 3u) != 0) t.prescalerPhase = 0;
}

uint16_t TimerBank::readCounter(unsigned timer) const {
    return timer < timers_.size() ? timers_[timer].counter : 0;
}
uint16_t TimerBank::readReload(unsigned timer) const {
    return timer < timers_.size() ? timers_[timer].reload : 0;
}
uint16_t TimerBank::readControl(unsigned timer) const {
    return timer < timers_.size() ? timers_[timer].control : 0;
}

bool TimerBank::increment(unsigned timer) {
    auto& t = timers_[timer];
    ++t.counter;
    if (t.counter != 0) return false;
    t.counter = t.reload;
    if ((t.control & 0x40u) && onOverflow_) onOverflow_(timer);
    return true;
}

void TimerBank::tick() {
    bool previousOverflow = false;
    for (unsigned i = 0; i < timers_.size(); ++i) {
        auto& t = timers_[i];
        const bool enabled = (t.control & 0x80u) != 0;
        const bool cascade = (t.control & 0x04u) != 0;
        if (!enabled) {
            previousOverflow = false;
            continue;
        }
        bool overflow = false;
        if (i != 0 && cascade) {
            if (previousOverflow) overflow = increment(i);
        } else {
            const uint32_t divisor = prescaler(t.control);
            if (++t.prescalerPhase >= divisor) {
                t.prescalerPhase = 0;
                overflow = increment(i);
            }
        }
        previousOverflow = overflow;
    }
}

void TimerBank::advanceMasterTicks(uint64_t masterTicks) {
    const uint64_t timerTicks = masterTicks / 2u + ((masterTicks & 1u) + masterPhase_) / 2u;
    masterPhase_ = static_cast<uint8_t>(((masterTicks & 1u) + masterPhase_) & 1u);
    for (uint64_t i = 0; i < timerTicks; ++i) tick();
}

} // namespace dsdou::peripherals
