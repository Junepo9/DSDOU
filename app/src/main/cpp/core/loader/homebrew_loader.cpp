#include "homebrew_loader.h"
#include <cstdint>
#include <utility>
namespace dsdou::loader{
namespace{
LoadResult fail(LoaderError e,const char*m,rom::HeaderError h=rom::HeaderError::None){LoadResult r;r.error=e;r.headerError=h;r.message=m;return r;}
bool rangesOverlap(uint32_t a,uint32_t as,uint32_t b,uint32_t bs){return uint64_t(a)<uint64_t(b)+bs&&uint64_t(b)<uint64_t(a)+as;}
bool copySection(const uint8_t*image,const rom::ArmBinarySection&s,memory::MemoryBus&bus,memory::AccessKind k){
 for(uint32_t i=0;i<s.size;++i)if(!bus.write8(s.loadAddress+i,image[s.romOffset+i],k))return false;return true;
}
}
HomebrewMachine::HomebrewMachine():memoryMap(std::make_shared<memory::DsMemoryMap>()){
 arm9MainRam=memoryMap->mainRam();arm7PrivateWram=memoryMap->arm7Wram();
}
LoadResult loadHomebrewImage(const uint8_t*image,std::size_t size,HomebrewMachine&destination){
 const auto parsed=rom::parseNdsHeader(image,size);
 if(!parsed)return fail(LoaderError::InvalidHeader,parsed.message.c_str(),parsed.error);
 const auto&h=parsed.header;
 if(rangesOverlap(h.arm9.loadAddress,h.arm9.size,h.arm7.loadAddress,h.arm7.size))
  return fail(LoaderError::OverlappingLoadRegions,"ARM9 and ARM7 load destinations overlap");
 HomebrewMachine candidate;
 if(!candidate.ready())return fail(LoaderError::MemoryMapFailure,"Could not initialize DS memory map");
 if(!candidate.memoryMap->loadCartridgeImage(image,size))
  return fail(LoaderError::CartridgeLoadFailure,"Could not initialize cartridge ROM device");
 if(!copySection(image,h.arm9,candidate.arm9Bus(),memory::CpuArm9))
  return fail(LoaderError::SectionCopyFailure,"Could not copy ARM9 image section into guest memory");
 if(!copySection(image,h.arm7,candidate.arm7Bus(),memory::CpuArm7))
  return fail(LoaderError::SectionCopyFailure,"Could not copy ARM7 image section into guest memory");
 // Deterministic direct-entry profile. Stack pointers are emulator policy, not BIOS state.
 candidate.arm9.resetForHomebrew(h.arm9.entryAddress,0x02400000u,0);
 candidate.arm7.resetForHomebrew(h.arm7.entryAddress,0x03810000u,0);
 candidate.header=h;destination=std::move(candidate);return {};
}
const char*loaderErrorMessage(LoaderError e){switch(e){
 case LoaderError::None:return "No error";case LoaderError::InvalidHeader:return "NDS header validation failed";
 case LoaderError::MemoryMapFailure:return "DS memory map initialization failed";
 case LoaderError::OverlappingLoadRegions:return "ARM9 and ARM7 load destinations overlap";
 case LoaderError::SectionCopyFailure:return "Could not copy a program section into guest memory";
 case LoaderError::CartridgeLoadFailure:return "Could not initialize cartridge ROM device";
 }return "Unknown loader error";}
}
