#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace dsdou::rom {

constexpr std::size_t kNdsHeaderBytes = 0x200;
constexpr uint16_t kNdsLogoChecksum = 0xCF56;
constexpr uint32_t kNdsRomHeaderSize = 0x4000;

struct RomSection {
    uint32_t offset = 0;
    uint32_t size = 0;
};

struct ArmBinarySection {
    uint32_t romOffset = 0;
    uint32_t entryAddress = 0;
    uint32_t loadAddress = 0;
    uint32_t size = 0;
};

struct NdsHeader {
    std::array<char, 12> title{};
    std::array<char, 4> gameCode{};
    std::array<char, 2> makerCode{};
    uint8_t unitCode = 0;
    uint8_t deviceType = 0;
    uint8_t deviceCapacity = 0;
    uint8_t regionCode = 0;
    uint8_t romVersion = 0;
    uint8_t flags = 0;

    ArmBinarySection arm9{};
    ArmBinarySection arm7{};
    RomSection fnt{};
    RomSection fat{};
    RomSection arm9Overlay{};
    RomSection arm7Overlay{};

    uint32_t bannerOffset = 0;
    uint32_t romSize = 0;
    uint32_t headerSize = 0;
    uint32_t debugRomOffset = 0;
    uint32_t debugSize = 0;
    uint32_t debugRamAddress = 0;
    uint16_t logoChecksum = 0;
    uint16_t headerChecksum = 0;
};

enum class HeaderError : uint8_t {
    None,
    NullInput,
    TruncatedHeader,
    InvalidTitle,
    InvalidGameCode,
    InvalidMakerCode,
    UnsupportedUnitCode,
    InvalidHeaderSize,
    InvalidRomSize,
    InvalidArm9RomOffset,
    InvalidArm7RomOffset,
    EmptyArm9Binary,
    EmptyArm7Binary,
    Arm9SectionOutOfBounds,
    Arm7SectionOutOfBounds,
    InvalidArm9LoadRange,
    InvalidArm7LoadRange,
    Arm9EntryOutsideSection,
    Arm7EntryOutsideSection,
    FntSectionOutOfBounds,
    FatSectionOutOfBounds,
    Arm9OverlayOutOfBounds,
    Arm7OverlayOutOfBounds,
    BannerOffsetOutOfBounds,
    DebugSectionOutOfBounds,
    LogoChecksumMismatch,
    HeaderChecksumMismatch
};

struct HeaderParseResult {
    NdsHeader header{};
    HeaderError error = HeaderError::None;
    std::string message;

    explicit operator bool() const { return error == HeaderError::None; }
};

HeaderParseResult parseNdsHeader(const uint8_t* image, std::size_t imageSize);
const char* headerErrorMessage(HeaderError error);
uint16_t ndsCrc16(const uint8_t* bytes, std::size_t size);

} // namespace dsdou::rom
