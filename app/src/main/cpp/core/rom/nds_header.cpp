#include "nds_header.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace dsdou::rom {
namespace {

uint16_t read16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8));
}

uint32_t read32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
           (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

bool rangeWithin(uint32_t offset, uint32_t size, std::size_t limit) {
    return offset <= limit && size <= limit - offset;
}

bool hasNonStandardTitleByte(const char* text, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0x00 || c == 0x20 || (c >= 0x21 && c <= 0x7E)) continue;
        return true;
    }
    return false;
}

bool validMakerCode(const char* text, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0) continue;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
    }
    return true;
}

bool hasGameCodeControlByte(const char* text, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if ((c < 0x20 && c != 0x00) || c == 0x7F) return true;
    }
    return false;
}

HeaderParseResult fail(HeaderError error) {
    HeaderParseResult result;
    result.error = error;
    result.message = headerErrorMessage(error);
    return result;
}

bool validArm9LoadRange(uint32_t address, uint32_t size, bool dsiUnit) {
    const uint64_t end = uint64_t(address) + size;
    const uint64_t limit = dsiUnit ? 0x03000000ull : 0x023BFE00ull;
    return address >= 0x02000000u && end <= limit && end > address;
}

bool validArm7LoadRange(uint32_t address, uint32_t size, bool dsiUnit) {
    const uint64_t end = uint64_t(address) + size;
    const bool mainRam = address >= 0x02000000u && end <= (dsiUnit?0x03000000ull:0x023BFE00ull);
    const bool arm7WramWindow = address >= 0x037F8000u && end <= 0x03807E00ull;
    return end > address && (mainRam || arm7WramWindow);
}

bool validEntry(uint32_t entry, uint32_t load, uint32_t size) {
    const uint64_t end = uint64_t(load) + size;
    return (entry & 3u) == 0 && entry >= load && uint64_t(entry) < end;
}

bool normalizeOptionalSection(RomSection& section, std::size_t limit,
                             uint32_t minimumSize, uint32_t alignment) {
    if (section.offset == 0 && section.size == 0) return true;
    if (section.offset < kNdsHeaderBytes || section.size < minimumSize ||
        !rangeWithin(section.offset, section.size, limit) ||
        (alignment != 0 && section.size % alignment != 0)) {
        section = {};
        return false;
    }
    return true;
}

} // namespace

uint16_t ndsCrc16(const uint8_t* bytes, std::size_t size) {
    // BIOS GetCRC16-compatible reflected CRC-16 (initial 0xFFFF, polynomial 0xA001).
    uint16_t crc = 0xFFFF;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc & 1u) ? uint16_t((crc >> 1) ^ 0xA001u)
                             : uint16_t(crc >> 1);
        }
    }
    return crc;
}

HeaderParseResult parseNdsHeader(const uint8_t* image, std::size_t imageSize) {
    if (image == nullptr) return fail(HeaderError::NullInput);
    if (imageSize < kNdsHeaderBytes) return fail(HeaderError::TruncatedHeader);

    NdsHeader h{};
    std::memcpy(h.title.data(), image + 0x000, h.title.size());
    std::memcpy(h.gameCode.data(), image + 0x00C, h.gameCode.size());
    std::memcpy(h.makerCode.data(), image + 0x010, h.makerCode.size());
    h.unitCode = image[0x012];
    h.deviceType = image[0x013];
    h.deviceCapacity = image[0x014];
    h.regionCode = image[0x01D];
    h.romVersion = image[0x01E];
    h.flags = image[0x01F];

    h.arm9 = {read32(image + 0x020), read32(image + 0x024),
              read32(image + 0x028), read32(image + 0x02C)};
    h.arm7 = {read32(image + 0x030), read32(image + 0x034),
              read32(image + 0x038), read32(image + 0x03C)};
    h.fnt = {read32(image + 0x040), read32(image + 0x044)};
    h.fat = {read32(image + 0x048), read32(image + 0x04C)};
    h.arm9Overlay = {read32(image + 0x050), read32(image + 0x054)};
    h.arm7Overlay = {read32(image + 0x058), read32(image + 0x05C)};
    h.bannerOffset = read32(image + 0x068);
    h.romSize = read32(image + 0x080);
    h.headerSize = read32(image + 0x084);
    h.logoChecksum = read16(image + 0x15C);
    h.headerChecksum = read16(image + 0x15E);
    h.debugRomOffset = read32(image + 0x160);
    h.debugSize = read32(image + 0x164);
    h.debugRamAddress = read32(image + 0x168);

    const bool nonStandardTitleBytes = hasNonStandardTitleByte(h.title.data(), h.title.size());
    const bool gameCodeHasControlByte = hasGameCodeControlByte(h.gameCode.data(), h.gameCode.size());
    if (!validMakerCode(h.makerCode.data(), h.makerCode.size()))
        return fail(HeaderError::InvalidMakerCode);

    // Compatibility mode: DSi headers retain the DS-mode ARM binary fields in
    // the legacy header area. Keep unitCode for diagnostics, but do not reject it.
    // Header/logo CRCs are advisory for user-supplied patched/homebrew images.
    // The supplied byte count is authoritative for all subsequent bounds checks.
    if (h.romSize != 0 && h.romSize < kNdsHeaderBytes)
        return fail(HeaderError::InvalidRomSize);
    const std::size_t limit = imageSize;
    if (h.arm9.size == 0) return fail(HeaderError::EmptyArm9Binary);
    if (h.arm7.size == 0) return fail(HeaderError::EmptyArm7Binary);
    // Homebrew may place executable sections outside retail Secure Area
    // alignment conventions. Bounds and binary sizes remain authoritative.
    if (!rangeWithin(h.arm9.romOffset, h.arm9.size, limit))
        return fail(HeaderError::Arm9SectionOutOfBounds);
    if (!rangeWithin(h.arm7.romOffset, h.arm7.size, limit))
        return fail(HeaderError::Arm7SectionOutOfBounds);

    const auto extendsIntoDsiRam=[](uint32_t address,uint32_t size){
        const uint64_t end=uint64_t(address)+size;
        return address>=0x02000000u&&end>0x02400000ull&&end<=0x03000000ull;
    };
    const bool dsiUnit = h.unitCode >= 2u || extendsIntoDsiRam(h.arm9.loadAddress,h.arm9.size) ||
                         extendsIntoDsiRam(h.arm7.loadAddress,h.arm7.size);
    if (!validArm9LoadRange(h.arm9.loadAddress, h.arm9.size, dsiUnit))
        return fail(HeaderError::InvalidArm9LoadRange);
    if (!validArm7LoadRange(h.arm7.loadAddress, h.arm7.size, dsiUnit))
        return fail(HeaderError::InvalidArm7LoadRange);
    if (!validEntry(h.arm9.entryAddress, h.arm9.loadAddress, h.arm9.size))
        return fail(HeaderError::Arm9EntryOutsideSection);
    if (!validEntry(h.arm7.entryAddress, h.arm7.loadAddress, h.arm7.size))
        return fail(HeaderError::Arm7EntryOutsideSection);

    bool optionalMetadataDisabled = false;
    const bool fntValid = normalizeOptionalSection(h.fnt, limit, 8, 1);
    const bool fatValid = normalizeOptionalSection(h.fat, limit, 8, 8);
    if (!fntValid || !fatValid || ((h.fnt.size == 0) != (h.fat.size == 0))) {
        h.fnt = {};
        h.fat = {};
        h.arm9Overlay = {};
        h.arm7Overlay = {};
        optionalMetadataDisabled = true;
    } else {
        optionalMetadataDisabled |= !normalizeOptionalSection(h.arm9Overlay, limit, 1, 1);
        optionalMetadataDisabled |= !normalizeOptionalSection(h.arm7Overlay, limit, 1, 1);
    }
    if (h.bannerOffset != 0 &&
        (h.bannerOffset < kNdsHeaderBytes || h.bannerOffset >= limit)) {
        h.bannerOffset = 0;
        optionalMetadataDisabled = true;
    }
    if (h.debugSize != 0 &&
        (h.debugRomOffset < kNdsHeaderBytes ||
         !rangeWithin(h.debugRomOffset, h.debugSize, limit))) {
        h.debugRomOffset = 0;
        h.debugSize = 0;
        h.debugRamAddress = 0;
        optionalMetadataDisabled = true;
    }

    HeaderParseResult result;
    result.header = h;
    if (nonStandardTitleBytes)
        result.message += "NDS title contains non-standard bytes; preserving raw title field. ";
    if (gameCodeHasControlByte)
        result.message += "NDS game code contains control bytes; preserving raw game-code field. ";
    if (h.arm9.romOffset < 0x4000u || (h.arm9.romOffset & 0xFFFu) != 0)
        result.message += "ARM9 ROM offset is non-standard for retail Secure Area layout; accepting homebrew offset. ";
    if (h.arm7.romOffset < 0x8000u || (h.arm7.romOffset & 3u) != 0)
        result.message += "ARM7 ROM offset is non-standard for retail layout; accepting homebrew offset. ";
    if (optionalMetadataDisabled)
        result.message += "Malformed optional ROM metadata was disabled; ARM9/ARM7 executable sections retained. ";
    if (h.unitCode != 0) result.message += "DSi unit code detected; using legacy DS-mode ARM9/ARM7 header fields. ";
    if (h.logoChecksum != kNdsLogoChecksum || ndsCrc16(image + 0x0C0, 0x9C) != h.logoChecksum)
        result.message += "Logo checksum mismatch ignored in compatibility mode. ";
    if (ndsCrc16(image, 0x15E) != h.headerChecksum)
        result.message += "Header CRC-16 mismatch ignored in compatibility mode. ";
    if (h.headerSize != kNdsRomHeaderSize)
        result.message += "Unusual header-size field ignored; legacy DS fields retained. ";
    if (h.romSize > imageSize)
        result.message += "Declared ROM size exceeds supplied bytes; using supplied image bounds. ";
    return result;
}

const char* headerErrorMessage(HeaderError error) {
    switch (error) {
    case HeaderError::None: return "No error";
    case HeaderError::NullInput: return "ROM image pointer is null";
    case HeaderError::TruncatedHeader: return "ROM image is shorter than the 0x200-byte NDS header";
    case HeaderError::InvalidTitle: return "NDS title is not valid printable ASCII";
    case HeaderError::InvalidGameCode: return "NDS game code contains invalid characters";
    case HeaderError::InvalidMakerCode: return "NDS maker code contains invalid characters";
    case HeaderError::UnsupportedUnitCode: return "P2 supports standard NDS unit code 0 only; DSi is unsupported";
    case HeaderError::InvalidHeaderSize: return "NDS ROM header-size field is not 0x4000";
    case HeaderError::InvalidRomSize: return "NDS total ROM size is outside the supplied image";
    case HeaderError::InvalidArm9RomOffset: return "ARM9 ROM offset must be at least 0x4000 and 0x1000-aligned";
    case HeaderError::InvalidArm7RomOffset: return "ARM7 ROM offset must be at least 0x8000 and word-aligned";
    case HeaderError::EmptyArm9Binary: return "ARM9 binary size is zero";
    case HeaderError::EmptyArm7Binary: return "ARM7 binary size is zero";
    case HeaderError::Arm9SectionOutOfBounds: return "ARM9 ROM section exceeds the supplied image";
    case HeaderError::Arm7SectionOutOfBounds: return "ARM7 ROM section exceeds the supplied image";
    case HeaderError::InvalidArm9LoadRange: return "ARM9 load range is outside the supported main-RAM window";
    case HeaderError::InvalidArm7LoadRange: return "ARM7 load range is outside supported main-RAM and ARM7-WRAM windows";
    case HeaderError::Arm9EntryOutsideSection: return "ARM9 entry address is unaligned or outside its loaded binary";
    case HeaderError::Arm7EntryOutsideSection: return "ARM7 entry address is unaligned or outside its loaded binary";
    case HeaderError::FntSectionOutOfBounds: return "FNT section exceeds the supplied image";
    case HeaderError::FatSectionOutOfBounds: return "FAT section exceeds the supplied image";
    case HeaderError::Arm9OverlayOutOfBounds: return "ARM9 overlay table exceeds the supplied image";
    case HeaderError::Arm7OverlayOutOfBounds: return "ARM7 overlay table exceeds the supplied image";
    case HeaderError::BannerOffsetOutOfBounds: return "Banner offset is outside the supplied image";
    case HeaderError::DebugSectionOutOfBounds: return "Debug binary section exceeds the supplied image";
    case HeaderError::LogoChecksumMismatch: return "NDS logo checksum must match its 156-byte field and equal 0xCF56";
    case HeaderError::HeaderChecksumMismatch: return "NDS header CRC-16 does not match bytes 0x000-0x15D";
    }
    return "Unknown NDS header error";
}

} // namespace dsdou::rom
