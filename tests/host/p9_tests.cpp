#include <catch2/catch_test_macros.hpp>
#include "gpu/software_renderer.h"
#include "memory/ds_memory_map.h"
#include <cstdint>

using namespace dsdou;

namespace {
void solid8bppTile(memory::MemoryBus& bus,uint32_t address,uint8_t index){
 const uint32_t packed=uint32_t(index)*0x01010101u;
 for(unsigned y=0;y<8;++y){
  REQUIRE(bus.write32(address+y*8u,packed,memory::CpuArm9));
  REQUIRE(bus.write32(address+y*8u+4u,packed,memory::CpuArm9));
 }
}
void enableEngineABgVram(memory::MemoryBus& bus){
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
}
}

TEST_CASE("P9 affine BG uses signed 8.8 matrix and scanline reference stepping","[p9][2d][affine]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();enableEngineABgVram(bus);
 REQUIRE(bus.write32(0x04000000,2u|(1u<<16)|(1u<<10),memory::CpuArm9)); // Mode 2, BG2
 REQUIRE(bus.write16(0x0400000C,(1u<<2)|(1u<<8),memory::CpuArm9)); // BG2 char/map base
 REQUIRE(bus.write16(0x04000020,0x0100,memory::CpuArm9)); // BG2PA = +1.0
 REQUIRE(bus.write16(0x04000022,0,memory::CpuArm9));      // BG2PB = 0
 REQUIRE(bus.write16(0x04000024,0,memory::CpuArm9));      // BG2PC = 0
 REQUIRE(bus.write16(0x04000026,0x0100,memory::CpuArm9)); // BG2PD = +1.0
 REQUIRE(bus.write32(0x04000028,0,memory::CpuArm9));      // BG2X
 REQUIRE(bus.write32(0x0400002C,0,memory::CpuArm9));      // BG2Y
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9)); // palette[1] red
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9)); // palette[2] green
 REQUIRE(bus.write16(0x06000800,0,memory::CpuArm9));       // affine map tile 0
 solid8bppTile(bus,0x06004000,1);
 REQUIRE(bus.write32(0x06004008u,0x02020202u,memory::CpuArm9));
  REQUIRE(bus.write32(0x0600400Cu,0x02020202u,memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.pixels[1]==0xFFFF0000u);
 REQUIRE(frame.pixels[256]==0xFFFF0000u);
 REQUIRE(frame.pixels[256u*8u]==0xFFFF0000u);
}

TEST_CASE("P9 affine BG reference point supports signed offsets and area overflow wrap","[p9][2d][affine]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();enableEngineABgVram(bus);
 REQUIRE(bus.write32(0x04000000,2u|(1u<<16)|(1u<<10),memory::CpuArm9));
 REQUIRE(bus.write16(0x0400000C,(1u<<2)|(1u<<8)|(1u<<13),memory::CpuArm9)); // wrap enabled
 REQUIRE(bus.write16(0x04000020,0x0100,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000022,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000024,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000026,0x0100,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000028,0xFFFFFF00u,memory::CpuArm9)); // signed -1.0
 REQUIRE(bus.write32(0x0400002C,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
 REQUIRE(bus.write8(0x06000800,0,memory::CpuArm9));
 REQUIRE(bus.write8(0x06000801,0,memory::CpuArm9));
 solid8bppTile(bus,0x06004000,1);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u); // wraps to source pixel 127 of the 128px BG
}
