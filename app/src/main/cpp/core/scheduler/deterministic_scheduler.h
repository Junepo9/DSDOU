#pragma once
#include <cstdint>
#include <functional>
#include <queue>
#include <vector>

namespace dsdou::scheduler {

// One scheduler tick is one ARM9 core cycle (approximately 67.027 MHz).
// ARM7 and DS peripheral cycles are normalized to two scheduler ticks.
class DeterministicScheduler {
public:
    using Step = std::function<uint32_t()>;
    using EventCallback = std::function<void()>;
    using TickListener = std::function<void(uint64_t)>;

    void addTickListener(TickListener listener);

    void scheduleAt(uint64_t tick, EventCallback callback);
    void stepInstructionPair(const Step& arm9Step, const Step& arm7Step);

    uint64_t now() const { return now_; }
    uint64_t dispatchedEvents() const { return dispatchedEvents_; }

private:
    struct Event {
        uint64_t tick;
        uint64_t sequence;
        EventCallback callback;
    };
    struct Later {
        bool operator()(const Event& a, const Event& b) const {
            if (a.tick != b.tick) return a.tick > b.tick;
            return a.sequence > b.sequence;
        }
    };

    uint64_t now_ = 0;
    uint64_t nextSequence_ = 0;
    uint64_t dispatchedEvents_ = 0;
    std::priority_queue<Event, std::vector<Event>, Later> events_;
    std::vector<TickListener> tickListeners_;

    void advance(uint64_t ticks);
    void dispatchDueEvents();
};

} // namespace dsdou::scheduler
