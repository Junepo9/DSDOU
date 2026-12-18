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

    // P2 placeholder: returns a frame counter only. The isolated homebrew
    // loader/interpreter smoke test is not connected to this frame path.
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
