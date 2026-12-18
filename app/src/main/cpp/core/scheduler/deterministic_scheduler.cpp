#include "deterministic_scheduler.h"
#include <limits>
#include <utility>

namespace dsdou::scheduler {

void DeterministicScheduler::addTickListener(TickListener listener) {
    if (listener) tickListeners_.push_back(std::move(listener));
}

void DeterministicScheduler::scheduleAt(uint64_t tick, EventCallback callback) {
    if (!callback) return;
    if (tick < now_) tick = now_;
    events_.push(Event{tick, nextSequence_++, std::move(callback)});
    dispatchDueEvents();
}

void DeterministicScheduler::stepInstructionPair(const Step& arm9Step, const Step& arm7Step) {
    // Defined interleave: ARM9 instruction, its events, ARM7 instruction, its events.
    if (arm9Step) advance(arm9Step());
    if (arm7Step) {
        const uint64_t cycles = arm7Step();
        advance(cycles > std::numeric_limits<uint64_t>::max() / 2
                    ? std::numeric_limits<uint64_t>::max()
                    : cycles * 2);
    }
}

void DeterministicScheduler::advance(uint64_t ticks) {
    const uint64_t max = std::numeric_limits<uint64_t>::max();
    now_ = ticks > max - now_ ? max : now_ + ticks;
    for (const auto& listener : tickListeners_) listener(ticks);
    dispatchDueEvents();
}

void DeterministicScheduler::dispatchDueEvents() {
    while (!events_.empty() && events_.top().tick <= now_) {
        Event event = events_.top();
        events_.pop();
        ++dispatchedEvents_;
        event.callback();
    }
}

} // namespace dsdou::scheduler
