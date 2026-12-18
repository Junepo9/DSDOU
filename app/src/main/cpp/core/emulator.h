#pragma once

#include <cstdint>
#include <mutex>
#include <string>

namespace dsdou {

class Emulator final {
public:
    Emulator() = default;
    ~Emulator();

    Emulator(const Emulator&) = delete;
    Emulator& operator=(const Emulator&) = delete;

    bool init();
    void shutdown();

    bool start(const std::string& romPath);
    void stop();

    // P0 placeholder: returns a monotonically increasing frame counter.
    // No guest instructions are executed in this milestone.
    std::uint32_t runFrame();

    bool isRunning() const;

private:
    mutable std::mutex mutex_;
    bool initialized_ = false;
    bool running_ = false;
    std::uint32_t frameCount_ = 0;
    std::string romPath_;
};

} // namespace dsdou
