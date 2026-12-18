#pragma once

#include "../cpu/arm7/arm7_state.h"
#include "../cpu/arm9/arm9_state.h"
#include "../memory/memory_bus.h"
#include "../memory/region.h"
#include "../rom/nds_header.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace dsdou::loader {

enum class LoaderError : uint8_t {
    None,
    InvalidHeader,
    MemoryMapFailure,
    OverlappingLoadRegions,
    SectionCopyFailure
};

struct HomebrewMachine {
    // These are intentionally synthetic P2 mappings, not a complete DS memory map.
    // 0x02000000 is a 4 MiB main-RAM placeholder visible to both CPU buses.
    // 0x037F8000 is a separate 4 MiB test placeholder for ARM7-WRAM-range loads;
    // real DS ARM7 WRAM size/aliasing is not represented here.
    memory::MemoryBus arm9Bus{memory::AlignmentPolicy::Allow};
    memory::MemoryBus arm7Bus{memory::AlignmentPolicy::Allow};
    std::shared_ptr<memory::RamRegion> arm9MainRam;
    std::shared_ptr<memory::RamRegion> sharedRamPlaceholder;
    cpu::Arm9State arm9;
    cpu::Arm7State arm7;
    rom::NdsHeader header{};

    HomebrewMachine();
    bool ready() const { return mappingsReady_; }

private:
    bool mappingsReady_ = false;
};

struct LoadResult {
    LoaderError error = LoaderError::None;
    rom::HeaderError headerError = rom::HeaderError::None;
    std::string message;

    explicit operator bool() const { return error == LoaderError::None; }
};

LoadResult loadHomebrewImage(const uint8_t* image, std::size_t imageSize,
                             HomebrewMachine& destination);
const char* loaderErrorMessage(LoaderError error);

} // namespace dsdou::loader
