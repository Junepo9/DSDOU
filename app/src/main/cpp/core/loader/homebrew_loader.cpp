#include "homebrew_loader.h"
#include "../rom/rom_image.h"
#include <cstdint>
#include <utility>
#if defined(__ANDROID__)
#include <android/log.h>
#endif
namespace dsdou::loader{
namespace{
LoadResult fail(LoaderError e,const char*m,rom::HeaderError h=rom::HeaderError::None){
#if defined(__ANDROID__)
 __android_log_print(ANDROID_LOG_ERROR,"DSDOU/ROM","load rejected (%u): %s",unsigned(e),m?m:"unspecified failure");
#endif
 LoadResult r;r.error=e;r.headerError=h;r.message=m?m:"unspecified ROM load failure";return r;
}
bool rangesOverlap(uint32_t a,uint32_t as,uint32_t b,uint32_t bs){return uint64_t(a)<uint64_t(b)+bs&&uint64_t(b)<uint64_t(a)+as;}
bool copySection(const uint8_t*image,const rom::ArmBinarySection&s,memory::MemoryBus&bus,memory::AccessKind k){
 for(uint32_t i=0;i<s.size;++i)if(!bus.write8(s.loadAddress+i,image[s.romOffset+i],k))return false;return true;
}
}
HomebrewMachine::HomebrewMachine():memoryMap(std::make_shared<memory::DsMemoryMap>()){
 arm9MainRam=memoryMap->mainRam();arm7PrivateWram=memoryMap->arm7Wram();
}
LoadResult loadHomebrewImage(const uint8_t*image,std::size_t size,HomebrewMachine&destination,const std::filesystem::path&saveDirectory){
 const auto parsed=rom::parseNdsHeader(image,size);
 if(!parsed)return fail(LoaderError::InvalidHeader,parsed.message.c_str(),parsed.error);
 const auto&h=parsed.header;
 const auto encryption=rom::inspectEncryption(image,size);
 std::string securityWarning;
 if(encryption.secureAreaPresent){
  if(encryption.secureAreaIdPlaintext)securityWarning="Secure Area ID is plaintext; no KEY1 ID decryption is required. ";
  else if(encryption.secureAreaIdDestroyed)securityWarning="Secure Area ID has the BIOS-processed marker. ";
  else if(encryption.secureAreaZeroFillBypass)securityWarning+=encryption.secureAreaBypassEntrySafe?"Secure Area zero-fill BIOS-safe bypass detected; ARM9 entry is beyond the destroyed prefix. ":"Secure Area is zero-filled but ARM9 entry overlaps the BIOS-destroyed prefix. ";
  else if(encryption.key1MayBeRequired)securityWarning="Secure Area ID is not plaintext; KEY1 may be required. No decryption/bypass was performed; use a legally decrypted/normalized image. ";
 }
 if(encryption.key2TransportRelevant)securityWarning+="KEY2 is per-session cartridge transport; static ROM data cannot confirm session negotiation. ";
 if(encryption.dsiModcryptAdvertised)securityWarning+=encryption.modcryptRangesValid?"DSi Modcrypt metadata is bounded; AES-CTR decryption is not implemented. ":"DSi Modcrypt metadata has invalid bounds; no decryption was attempted. ";
 if(!securityWarning.empty()){
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_WARN,"DSDOU/ROM","ROM security: %s",securityWarning.c_str());
#endif
 }
 if(!parsed.message.empty()){
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_WARN,"DSDOU/ROM","ROM compatibility: %s",parsed.message.c_str());
#endif
 }
 if(rangesOverlap(h.arm9.loadAddress,h.arm9.size,h.arm7.loadAddress,h.arm7.size))
  return fail(LoaderError::OverlappingLoadRegions,"ARM9 and ARM7 load destinations overlap");
 HomebrewMachine candidate;
 if(!candidate.ready())return fail(LoaderError::MemoryMapFailure,"Could not initialize DS memory map");
 bool highStackLiteral=false;
 constexpr uint32_t dsiStackLiteralOffsets[]={0x274u,0x278u,0x27Cu};
 for(uint32_t offset:dsiStackLiteralOffsets){
  if(uint64_t(offset)+4u>h.arm9.size)continue;
  const uint64_t fileOffset=uint64_t(h.arm9.romOffset)+offset;
  if(fileOffset+4u>size)continue;
  const uint32_t value=uint32_t(image[fileOffset])|(uint32_t(image[fileOffset+1])<<8)|(uint32_t(image[fileOffset+2])<<16)|(uint32_t(image[fileOffset+3])<<24);
  if(value>=0x02400000u&&value<0x03000000u){highStackLiteral=true;break;}
 }
 const auto inDsiRam=[](uint32_t address,uint32_t length){const uint64_t end=uint64_t(address)+length;return address>=0x02000000u&&address<0x03000000u&&end>0x02400000ull&&end<=0x03000000ull;};
 const bool dsiMainRam=h.unitCode>=2u||highStackLiteral||inDsiRam(h.arm9.loadAddress,h.arm9.size)||inDsiRam(h.arm7.loadAddress,h.arm7.size);
 candidate.memoryMap->setDsiMainRamCompatibility(dsiMainRam);
 candidate.memoryMap->setSaveDirectory(saveDirectory);
 bool hasOutOfRangeStackLiteral=false;
 // These are the three ARM9 CRT stack-bank literals observed in the Anguna
 // image. Do not scan arbitrary code/data words: P15 deliberately tests a
 // non-stack 0x0B pointer and must continue to exercise the Data Abort path.
 constexpr uint32_t kCrtStackLiteralOffsets[]={0x274u,0x278u,0x27Cu};
 for(uint32_t offset:kCrtStackLiteralOffsets){
  if(uint64_t(offset)+4u>h.arm9.size)continue;
  const uint64_t fileOffset=uint64_t(h.arm9.romOffset)+offset;
  if(fileOffset+4u>size)continue;
  const uint32_t value=uint32_t(image[fileOffset])|(uint32_t(image[fileOffset+1])<<8)|
      (uint32_t(image[fileOffset+2])<<16)|(uint32_t(image[fileOffset+3])<<24);
  if((value&0xFFF00000u)==0x0B000000u&&(value&3u)==0){hasOutOfRangeStackLiteral=true;break;}
 }
 if(hasOutOfRangeStackLiteral){
  if(!candidate.memoryMap->enableHomebrewStackCompatibility())
   return fail(LoaderError::MemoryMapFailure,"Could not map isolated ARM9 homebrew compatibility stack window");
  const char*warning="ARM9 homebrew compatibility: detected aligned 0x0B00xxxx stack literal; mapped isolated 1 MiB backing at 0x0B000000.";
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_WARN,"DSDOU/ROM","%s",warning);
#endif
 }
 if(!candidate.memoryMap->loadCartridgeImage(image,size,!encryption.key1MayBeRequired&&(!encryption.secureAreaZeroFillBypass||encryption.secureAreaBypassEntrySafe)&&!encryption.dsiModcryptAdvertised)){
  const auto&reason=candidate.memoryMap->cartridgeLoadError();
  return fail(LoaderError::CartridgeLoadFailure,reason.empty()?"cartridge initialization failed without a device sub-reason":reason.c_str());
 }
 if(!copySection(image,h.arm9,candidate.arm9Bus(),memory::CpuArm9))
  return fail(LoaderError::SectionCopyFailure,"Could not copy ARM9 image section into guest memory");
 if(!copySection(image,h.arm7,candidate.arm7Bus(),memory::CpuArm7))
  return fail(LoaderError::SectionCopyFailure,"Could not copy ARM7 image section into guest memory");
 // Deterministic direct-entry profile. Stack pointers are emulator policy, not BIOS state.
 candidate.arm9.resetForHomebrew(h.arm9.entryAddress,dsiMainRam?0x03000000u:0x02400000u,0);
 candidate.arm7.resetForHomebrew(h.arm7.entryAddress,0x03810000u,0);
 std::string warning=parsed.message+securityWarning;
 if(h.fnt.size>=8&&image[h.fnt.offset+6]!=0){
  p7::NitroRom optionalFilesystem;
  std::vector<uint8_t> romImage(image,image+size);
  if(optionalFilesystem.open(std::move(romImage)))candidate.nitroRom=std::move(optionalFilesystem);
  else warning+="optional NitroROM filesystem metadata is malformed; filesystem and overlays disabled. ";
 }
 candidate.header=h;
 destination=std::move(candidate);
 LoadResult result;result.message=std::move(warning);return result;
}
const char*loaderErrorMessage(LoaderError e){switch(e){
 case LoaderError::None:return "No error";case LoaderError::InvalidHeader:return "NDS header validation failed";
 case LoaderError::MemoryMapFailure:return "DS memory map initialization failed";
 case LoaderError::OverlappingLoadRegions:return "ARM9 and ARM7 load destinations overlap";
 case LoaderError::SectionCopyFailure:return "Could not copy a program section into guest memory";
 case LoaderError::CartridgeLoadFailure:return "Could not initialize cartridge ROM device";
 }return "Unknown loader error";}
}

namespace dsdou::loader {
bool HomebrewMachine::loadOverlay(uint32_t overlayId){
 const auto overlay=nitroRom.loadOverlay(overlayId);
 if(!overlay||!memoryMap)return false;
 const uint64_t end=uint64_t(overlay->ramAddress)+overlay->ramSize;
 if(overlay->ramAddress<0x02000000u||end>(memoryMap->dsiMainRamCompatibility()?0x03000000ull:0x02400000ull)||end<=overlay->ramAddress)return false;
 for(size_t i=0;i<overlay->bytes.size();++i)
  if(!arm9Bus().write8(overlay->ramAddress+uint32_t(i),overlay->bytes[i],memory::CpuArm9))return false;
 for(uint32_t i=uint32_t(overlay->bytes.size());i<overlay->ramSize;++i)
  if(!arm9Bus().write8(overlay->ramAddress+i,0,memory::CpuArm9))return false;
 return true;
}
}

namespace dsdou::loader {
bool HomebrewMachine::loadArm7Overlay(uint32_t overlayId){
 const auto overlay=nitroRom.loadArm7Overlay(overlayId);
 if(!overlay||!memoryMap)return false;
 const uint64_t end=uint64_t(overlay->ramAddress)+overlay->ramSize;
 const bool mainRam=overlay->ramAddress>=0x02000000u&&end<=(memoryMap->dsiMainRamCompatibility()?0x03000000ull:0x02400000ull);
 const bool privateWram=overlay->ramAddress>=0x03800000u&&end<=0x03810000ull;
 if((!mainRam&&!privateWram)||end<=overlay->ramAddress)return false;
 for(size_t i=0;i<overlay->bytes.size();++i)
  if(!arm7Bus().write8(overlay->ramAddress+uint32_t(i),overlay->bytes[i],memory::CpuArm7))return false;
 for(uint32_t i=uint32_t(overlay->bytes.size());i<overlay->ramSize;++i)
  if(!arm7Bus().write8(overlay->ramAddress+i,0,memory::CpuArm7))return false;
 return true;
}
}
