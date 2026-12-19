#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace dsdou::rom {
struct RomImage {
 std::vector<uint8_t> bytes;
 std::string sha256;
 std::filesystem::path canonicalPath;
 std::string diagnostics;
};
struct EncryptionInfo {
 bool secureAreaPresent=false;
 bool secureAreaIdPlaintext=false;
 bool secureAreaIdDestroyed=false;
 bool secureAreaZeroFillBypass=false;
 bool secureAreaBypassEntrySafe=false;
 bool key1MayBeRequired=false;
 bool key2TransportRelevant=false;
 bool dsiUnitCode=false;
 bool dsiModcryptAdvertised=false;
 bool modcryptRangesValid=false;
};
std::string sha256Hex(const uint8_t* data,std::size_t size);
EncryptionInfo inspectEncryption(const uint8_t* image,std::size_t size);
bool loadRomFile(const std::filesystem::path& source,
                 const std::filesystem::path& canonicalRomDirectory,
                 RomImage& result,std::string& error);
}
