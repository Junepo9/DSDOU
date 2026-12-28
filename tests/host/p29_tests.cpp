#include <catch2/catch_test_macros.hpp>
#include "emulator.h"
#include "gpu/software_renderer.h"
#include "loader/homebrew_loader.h"
#include "memory/ds_memory_map.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <cstdint>
#include <string>
#include <vector>

namespace {
void putWord(std::vector<uint8_t>& image,std::size_t offset,uint32_t value){
 for(unsigned byte=0;byte<4;++byte)image[offset+byte]=uint8_t(value>>(byte*8));
}

std::vector<uint8_t> makeScfgReadHomebrew(){
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();
 image[0x12]=2u; // DSi/TWL unit code
 // ARM9: LDR r0,=0x04004008; LDR r1,[r0]; LDR r2,=0x02000100;
 // STR r1,[r2]; B . The LDR at instruction 1 must not take a Data Abort.
 const uint32_t code[]={
  0xE59F0018u,0xE5901000u,0xE59F200Cu,0xE5821000u,0xEAFFFFFEu,
  0u,0u,0x02000100u,0x04004008u
 };
 for(unsigned i=0;i<sizeof(code)/sizeof(code[0]);++i)putWord(image,0x4000u+i*4u,code[i]);
 return image;
}
}

TEST_CASE("P29 DSi SCFG_EXT9 is readable and undefined ARM9 extended I/O is zero-filled", "[p29][dsi][mmio][open-bus]"){
 dsdou::memory::DsMemoryMap map;
 map.setDsiMainRamCompatibility(true);
 uint32_t value=0;
 REQUIRE(map.arm9Bus().read32(0x04004008u,value,dsdou::memory::CpuArm9));
 CHECK(value==0x8307F100u);
 const uint32_t writeValue=0x80000001u;
 REQUIRE(map.arm9Bus().write32(0x04004008u,writeValue,dsdou::memory::CpuArm9));
 REQUIRE(map.arm9Bus().read32(0x04004008u,value,dsdou::memory::CpuArm9));
 constexpr uint32_t scfgWritableMask=0x8007F19Fu;
 CHECK(value==((0x8307F100u&~scfgWritableMask)|(writeValue&scfgWritableMask)));

 for(const uint32_t address:{0x04002000u,0x0400400Cu,0x04005000u,0x040FFFFCu}){
  REQUIRE(map.arm9Bus().read32(address,value,dsdou::memory::CpuArm9));
  CHECK(value==0u);
  REQUIRE(map.arm9Bus().write32(address,0xA5A5A5A5u,dsdou::memory::CpuArm9));
  REQUIRE(map.arm9Bus().read32(address,value,dsdou::memory::CpuArm9));
  CHECK(value==0u);
 }
 uint8_t byte=0xFF;
 REQUIRE(map.arm9Bus().read8(0x04005001u,byte,dsdou::memory::CpuArm9));
 CHECK(byte==0u);
 uint16_t half=0xFFFF;
 REQUIRE(map.arm9Bus().read16(0x040FFFFEu,half,dsdou::memory::CpuArm9));
 CHECK(half==0u);

 // Existing DS display registers remain mapped and writable.
 REQUIRE(map.arm9Bus().write32(0x04000000u,0x00010101u,dsdou::memory::CpuArm9));
 REQUIRE(map.arm9Bus().read32(0x04000000u,value,dsdou::memory::CpuArm9));
 CHECK(value==0x00010101u);
}

TEST_CASE("P29 ARM9 guest LDR from DSi SCFG_EXT9 completes and stores the register value", "[p29][dsi][interpreter][data-abort]"){
 const auto image=makeScfgReadHomebrew();
 dsdou::Emulator emulator;
 REQUIRE(emulator.init());
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.runFrame()>0);
 uint32_t value=0;
 REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,value));
 CHECK(value==0x8307F100u);
 const std::string diagnostics=emulator.debugDiagnostics();
 CHECK(diagnostics.find("ARM9 pc=0x02000010")!=std::string::npos);
 CHECK(diagnostics.find("ARM9_ABORT_ORIGIN_ADDRESS=0x04004008")==std::string::npos);
 emulator.stop();
 emulator.shutdown();
}

TEST_CASE("P29 DS-mode synthetic homebrew 3D demo renders a visible triangle and clear plane", "[p29][ds][3d][homebrew]"){
 auto image=dsdou::testdata::makeSyntheticHomebrewImage();
 dsdou::loader::HomebrewMachine machine;
 REQUIRE(dsdou::loader::loadHomebrewImage(image.data(),image.size(),machine));
 REQUIRE(machine.header.unitCode==0u);
 REQUIRE_FALSE(machine.memoryMap->dsiMainRamCompatibility());
 auto& bus=machine.arm9Bus();
 REQUIRE(bus.write8(0x04000240u,0x81u,dsdou::memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000u,(1u<<16)|(1u<<8)|(1u<<3),dsdou::memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350u,(31u<<16)|0x7C00u,dsdou::memory::CpuArm9));
 REQUIRE(bus.write16(0x04000354u,0x7FFFu,dsdou::memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400u,word,dsdou::memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x20u);fifo(0x001Fu);
 fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 fifo(0x40u);fifo(0u);
 auto vertex=[&](uint32_t xy){fifo(0x23u);fifo(xy);fifo(0u);};
 vertex(0xFFF8FFF8u);vertex(0xFFF80008u);vertex(0x00080000u);
 fifo(0x41u);
 dsdou::gpu::SoftwareRenderer renderer;
 dsdou::gpu::Framebuffer frame;
 REQUIRE(renderer.render(*machine.memoryMap,frame)==dsdou::gpu::RenderStatus::Rendered);
 CHECK(frame.pixels[96u*256u+128u]==0xFFFF0000u);
 CHECK(frame.pixels[0]==0xFF0000FFu);
}

TEST_CASE("P29 diagnostics report KEYINPUT and hardware-button transitions", "[p29][input][diagnostics]"){
 const auto image=dsdou::testdata::makeSyntheticHomebrewImage();
 dsdou::Emulator emulator;
 REQUIRE(emulator.init());
 REQUIRE(emulator.startImage(image.data(),image.size()));
 emulator.setInput(0x0009u,0u,false,0x800u,0x800u); // A + START
 std::string diagnostics=emulator.debugDiagnostics();
 CHECK(diagnostics.find("KEYINPUT=0xFFF6")!=std::string::npos);
 CHECK(diagnostics.find("KEY_TRANSITIONS=1 KEY_DOWN=0x0009 KEY_UP=0x0000")!=std::string::npos);
 emulator.setInput(0x0001u,0u,false,0x800u,0x800u); // release START, keep A
 diagnostics=emulator.debugDiagnostics();
 CHECK(diagnostics.find("KEYINPUT=0xFFFE")!=std::string::npos);
 CHECK(diagnostics.find("KEY_TRANSITIONS=2 KEY_DOWN=0x0000 KEY_UP=0x0008")!=std::string::npos);
 emulator.stop();
 emulator.shutdown();
}
