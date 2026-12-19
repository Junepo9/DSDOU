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
    bool thumbSmokePassed = false;
    uint32_t thumbInstructionsExecuted = 0;
    uint32_t thumbFinalPc = 0;
    uint32_t thumbStoredValue = 0;
};
HomebrewSmokeResult runHomebrewBootSmokeTest();
bool runP7IntegrationSmoke();
bool runP8IntegrationSmoke();
bool runP9IntegrationSmoke(uint64_t* topHash=nullptr,uint64_t* bottomHash=nullptr);
bool runP10LifecycleSmoke();
bool nativeSmokeTestCore();
}
