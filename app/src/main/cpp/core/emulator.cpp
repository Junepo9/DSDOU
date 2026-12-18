#include "emulator.h"

#include <android/log.h>

#define LOG_TAG "DSDOU"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

namespace dsdou {

Emulator::~Emulator() {
    shutdown();
}

bool Emulator::init() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialized_) {
        return true;
    }

    initialized_ = true;
    running_ = false;
    frameCount_ = 0;
    LOGI("P0 native core initialized");
    return true;
}

void Emulator::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
    romPath_.clear();
    initialized_ = false;
    frameCount_ = 0;
}

bool Emulator::start(const std::string& romPath) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || romPath.empty()) {
        return false;
    }

    // P0 only stores the requested path. ROM parsing/loading is not implemented.
    romPath_ = romPath;
    frameCount_ = 0;
    running_ = true;
    LOGI("P0 placeholder started; no ROM execution is implemented");
    return true;
}

void Emulator::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
}

std::uint32_t Emulator::runFrame() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || !running_) {
        return 0;
    }
    return ++frameCount_;
}

bool Emulator::isRunning() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return running_;
}

} // namespace dsdou
