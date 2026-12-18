#pragma once
#include <array>
#include <cstdint>
namespace dsdou {
struct HomebrewSmokeResult {
    bool success = false;
    uint32_t instructionsExecuted = 0;
    uint32_t finalPc = 0;
    uint32_t arm7Entry = 0;
    uint32_t storedValue = 0;
    std::array<uint32_t, 6> arm9Registers{};
};
HomebrewSmokeResult runHomebrewBootSmokeTest();
bool nativeSmokeTestCore();
}
