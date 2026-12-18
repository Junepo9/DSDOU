#include "homebrew_loader.h"

#include <cstdint>
#include <utility>

namespace dsdou::loader {
namespace {

constexpr uint32_t kMainRamBase = 0x02000000u;
constexpr uint32_t kPlaceholderSharedBase = 0x037F8000u;
constexpr uint32_t kPlaceholderRamSize = 0x00400000u;
constexpr uint64_t kMainRamIdentity = 0x4453444F4D41494Eull; // "DSDOMAIN"
constexpr uint64_t kSharedRamIdentity = 0x4453444F53485244ull; // "DSOSHRD"

LoadResult fail(LoaderError error, const char* message,
                rom::HeaderError headerError = rom::HeaderError::None) {
    LoadResult result;
    result.error = error;
    result.headerError = headerError;
    result.message = message;
    return result;
}

bool rangesOverlap(uint32_t a, uint32_t aSize, uint32_t b, uint32_t bSize) {
    const uint64_t aEnd = uint64_t(a) + aSize;
    const uint64_t bEnd = uint64_t(b) + bSize;
    return uint64_t(a) < bEnd && uint64_t(b) < aEnd;
}

bool copySection(const uint8_t* image, const rom::ArmBinarySection& section,
                 memory::MemoryBus& bus, memory::AccessKind access) {
    for (uint32_t i = 0; i < section.size; ++i) {
        if (!bus.write8(section.loadAddress + i,
                        image[section.romOffset + i], access)) {
            return false;
        }
    }
    return true;
}

} // namespace

HomebrewMachine::HomebrewMachine()
    : arm9MainRam(std::make_shared<memory::RamRegion>(
          kPlaceholderRamSize, kMainRamIdentity)),
      sharedRamPlaceholder(std::make_shared<memory::RamRegion>(
          kPlaceholderRamSize, kSharedRamIdentity)) {
    const bool arm9Main = arm9Bus.map(kMainRamBase, arm9MainRam);
    const bool arm9Shared = arm9Bus.map(kPlaceholderSharedBase, sharedRamPlaceholder);
    const bool arm7Main = arm7Bus.map(kMainRamBase, arm9MainRam);
    const bool arm7Shared = arm7Bus.map(kPlaceholderSharedBase, sharedRamPlaceholder);
    mappingsReady_ = arm9Main && arm9Shared && arm7Main && arm7Shared;
}

LoadResult loadHomebrewImage(const uint8_t* image, std::size_t imageSize,
                             HomebrewMachine& destination) {
    const rom::HeaderParseResult parsed = rom::parseNdsHeader(image, imageSize);
    if (!parsed) {
        return fail(LoaderError::InvalidHeader, parsed.message.c_str(), parsed.error);
    }

    const auto& h = parsed.header;
    if (rangesOverlap(h.arm9.loadAddress, h.arm9.size,
                      h.arm7.loadAddress, h.arm7.size)) {
        return fail(LoaderError::OverlappingLoadRegions,
                    "ARM9 and ARM7 load destinations overlap");
    }

    HomebrewMachine candidate;
    if (!candidate.ready()) {
        return fail(LoaderError::MemoryMapFailure,
                    "Could not map P2 placeholder RAM regions");
    }

    if (!copySection(image, h.arm9, candidate.arm9Bus, memory::CpuArm9)) {
        return fail(LoaderError::SectionCopyFailure,
                    "Could not copy ARM9 image section into guest memory");
    }
    if (!copySection(image, h.arm7, candidate.arm7Bus, memory::CpuArm7)) {
        return fail(LoaderError::SectionCopyFailure,
                    "Could not copy ARM7 image section into guest memory");
    }

    // Deterministic P2 direct-entry state. These stack tops belong to the
    // synthetic placeholder regions, not to a documented retail BIOS setup.
    candidate.arm9.resetForHomebrew(h.arm9.entryAddress, 0x02400000u, 0);
    candidate.arm7.resetForHomebrew(h.arm7.entryAddress, 0x03BF8000u, 0);
    candidate.header = h;

    destination = std::move(candidate);
    return {};
}

const char* loaderErrorMessage(LoaderError error) {
    switch (error) {
    case LoaderError::None: return "No error";
    case LoaderError::InvalidHeader: return "NDS header validation failed";
    case LoaderError::MemoryMapFailure: return "P2 placeholder memory mapping failed";
    case LoaderError::OverlappingLoadRegions: return "ARM9 and ARM7 load destinations overlap";
    case LoaderError::SectionCopyFailure: return "Could not copy a program section into guest memory";
    }
    return "Unknown loader error";
}

} // namespace dsdou::loader
