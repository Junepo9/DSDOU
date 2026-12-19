#include "rom_image.h"
namespace dsdou::rom {
std::string sha256Hex(const uint8_t*,std::size_t){return {};}
EncryptionInfo inspectEncryption(const uint8_t*,std::size_t){return {};}
bool loadRomFile(const std::filesystem::path&,const std::filesystem::path&,RomImage&,std::string& error){error="ROM importer not implemented";return false;}
}
