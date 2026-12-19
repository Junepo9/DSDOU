#pragma once
#include "../cpu/arm7/arm7_state.h"
#include "../cpu/arm9/arm9_state.h"
#include "../memory/ds_memory_map.h"
#include "../rom/nds_header.h"
#include "../p7/p7_components.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
namespace dsdou::loader {
enum class LoaderError:uint8_t{None,InvalidHeader,MemoryMapFailure,OverlappingLoadRegions,SectionCopyFailure,CartridgeLoadFailure};
struct HomebrewMachine{
 std::shared_ptr<memory::DsMemoryMap> memoryMap;
 std::shared_ptr<memory::RamRegion> arm9MainRam;
 std::shared_ptr<memory::RamRegion> arm7PrivateWram;
 cpu::Arm9State arm9;cpu::Arm7State arm7;rom::NdsHeader header{};
 p7::NitroRom nitroRom;
 bool loadOverlay(uint32_t overlayId);\n bool loadArm7Overlay(uint32_t overlayId);
 HomebrewMachine();
 bool ready()const{return memoryMap&&memoryMap->ready();}
 memory::MemoryBus& arm9Bus(){return memoryMap->arm9Bus();}
 memory::MemoryBus& arm7Bus(){return memoryMap->arm7Bus();}
};
struct LoadResult{LoaderError error=LoaderError::None;rom::HeaderError headerError=rom::HeaderError::None;std::string message;explicit operator bool()const{return error==LoaderError::None;}};
LoadResult loadHomebrewImage(const uint8_t*,std::size_t,HomebrewMachine&,const std::filesystem::path& saveDirectory="files/dsdou/saves");
const char* loaderErrorMessage(LoaderError);
}
