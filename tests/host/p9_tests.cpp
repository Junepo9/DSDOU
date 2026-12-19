#include <catch2/catch_test_macros.hpp>
#include "gpu/software_renderer.h"
#include "gpu/geometry_engine.h"
#include "smoke_test.h"
#include "memory/ds_memory_map.h"
#include <cstdint>
#include <vector>

using namespace dsdou;

namespace {
uint64_t hashFramebuffer(const std::vector<uint32_t>& pixels){
 uint64_t hash=1469598103934665603ull;
 for(uint32_t pixel:pixels){hash^=pixel;hash*=1099511628211ull;}
 return hash;
}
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

void submitTexturedTriangle(memory::MemoryBus& bus,uint32_t textureParam){
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x2Au);fifo(textureParam);fifo(0x2Bu);fifo(0u);
 fifo(0x20u);fifo(0x7FFFu);fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 fifo(0x40u);fifo(0u);
 auto vertex=[&](uint32_t xy,uint32_t uv){fifo(0x22u);fifo(uv);fifo(0x23u);fifo(xy);fifo(0u);};
 vertex(0xFFF8FFF8u,0u);vertex(0xFFF80008u,128u);vertex(0x00080000u,128u<<16);
 fifo(0x41u);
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
 REQUIRE(frame.pixels[256]==0xFF00FF00u);
 REQUIRE(frame.pixels[256u*8u]==0xFFFF0000u);
 REQUIRE(hashFramebuffer(frame.pixels)==0x965073faa3688383ull);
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
 REQUIRE(bus.write16(0x06000800,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x06000802,0,memory::CpuArm9));
 solid8bppTile(bus,0x06004000,1);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u); // wraps to source pixel 127 of the 128px BG
}

namespace {
void solid4bppTile(memory::MemoryBus& bus,uint32_t address,uint8_t index){
 const uint32_t packed=uint32_t(index)*0x11111111u;
 for(unsigned i=0;i<8;++i)REQUIRE(bus.write32(address+i*4u,packed,memory::CpuArm9));
}
void setupTextBg(memory::MemoryBus& bus,uint32_t regBase,uint32_t bgBase,
 unsigned bg,unsigned charBase,unsigned mapBase,unsigned priority){
 REQUIRE(bus.write16(regBase+8u+bg*2u,uint16_t((charBase<<2)|(mapBase<<8)|priority),memory::CpuArm9));
 REQUIRE(bus.write16(bgBase+mapBase*0x800u,0,memory::CpuArm9));
 solid4bppTile(bus,bgBase+charBase*0x4000u,1);
}
}

TEST_CASE("P9 WIN0 masks BG layers independently from the outside region","[p9][2d][window]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,0,1,0,1);
 setupTextBg(bus,0x04000000,0x06000000,1,2,1,0);
 solid4bppTile(bus,0x06008000,2);
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<9)|(1u<<13),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000040,0x0080,memory::CpuArm9)); // x=[0,128)
 REQUIRE(bus.write16(0x04000044,0x00C0,memory::CpuArm9)); // y=[0,192)
 REQUIRE(bus.write16(0x04000048,1u<<1,memory::CpuArm9)); // WIN0: BG1 only
 REQUIRE(bus.write16(0x0400004A,1u<<0,memory::CpuArm9)); // outside: BG0 only
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF00FF00u);
 REQUIRE(frame.pixels[127]==0xFF00FF00u);
 REQUIRE(frame.pixels[128]==0xFFFF0000u);
 REQUIRE(hashFramebuffer(frame.pixels)==0x7feeef8720240383ull);
}

TEST_CASE("P9 BLDCNT alpha mode blends the selected top BG with the next BG","[p9][2d][blend]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,0,1,0,0);
 setupTextBg(bus,0x04000000,0x06000000,1,2,1,1);
 solid4bppTile(bus,0x06008000,2);
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9)); // red
 REQUIRE(bus.write16(0x05000004,0x7C00,memory::CpuArm9)); // blue
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<9),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000050,(1u<<0)|(1u<<6)|(1u<<9),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000052,8u|(8u<<8),memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF7B007Bu);
 REQUIRE(hashFramebuffer(frame.pixels)==0xc677a3fb67d6c383ull);
}

TEST_CASE("P9 Engine B Mode 0 composes BG0 and BG1 with independent VRAM and palette","[p9][2d][engine-b]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000248,0x81,memory::CpuArm9)); // H -> Engine B BG
 setupTextBg(bus,0x04001000,0x06200000,0,1,0,0);
 setupTextBg(bus,0x04001000,0x06200000,1,1,1,1);
 REQUIRE(bus.write16(0x05000402,0x001F,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000404,0x03E0,memory::CpuArm9));
 REQUIRE(bus.write32(0x04001000,(1u<<16)|(1u<<8)|(1u<<9),memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.bottomPixels[0]==0xFFFF0000u);
}

TEST_CASE("P9 BG mosaic replicates the upper-left pixel of each mosaic cell","[p9][2d][mosaic]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000008,(1u<<7)|(1u<<6)|(1u<<2),memory::CpuArm9)); // BG0 8bpp, mosaic, charbase 1
 REQUIRE(bus.write16(0x0400004C,2u,memory::CpuArm9)); // BG H-size = 3 pixels
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000006,0x7C00,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000008,0x7FFF,memory::CpuArm9));
 REQUIRE(bus.write32(0x06004000,0x04030201u,memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.pixels[1]==0xFFFF0000u);
 REQUIRE(frame.pixels[2]==0xFFFF0000u);
 REQUIRE(frame.pixels[3]==0xFFFFFFFFu);
}

TEST_CASE("P9 affine OBJ applies the OAM 8.8 matrix to the sprite bounding box","[p9][2d][obj][affine]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9)); // A -> BG
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9)); // B -> OBJ
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<12)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x05000000,0x7C00,memory::CpuArm9)); // blue backdrop
 REQUIRE(bus.write16(0x05000202,0x001F,memory::CpuArm9)); // red OBJ palette[1]
 solid4bppTile(bus,0x06400000,1);
 REQUIRE(bus.write16(0x07000000,1u<<8,memory::CpuArm9)); // affine OBJ
 REQUIRE(bus.write16(0x07000002,0,memory::CpuArm9)); // matrix 0, x=0
 REQUIRE(bus.write16(0x07000004,0,memory::CpuArm9)); // tile 0, priority 0
 REQUIRE(bus.write16(0x07000006,0x0200,memory::CpuArm9)); // PA=2.0
 REQUIRE(bus.write16(0x07000008,1u<<9,memory::CpuArm9)); // disable OAM entry 1; attr3 stores PB
 REQUIRE(bus.write16(0x0700000E,0,memory::CpuArm9)); // PB=0
 REQUIRE(bus.write16(0x07000010,1u<<9,memory::CpuArm9)); // disable OAM entry 2; attr3 stores PC
 REQUIRE(bus.write16(0x07000016,0,memory::CpuArm9)); // PC=0
 REQUIRE(bus.write16(0x07000018,1u<<9,memory::CpuArm9)); // disable OAM entry 3; attr3 stores PD
 REQUIRE(bus.write16(0x0700001E,0x0200,memory::CpuArm9)); // PD=2.0
 for(unsigned i=4;i<128;++i)REQUIRE(bus.write16(0x07000000u+i*8u,1u<<9,memory::CpuArm9)); // disable unused OAM entries
 uint16_t pa=0,pb=1,pc=1,pd=0;
 REQUIRE(bus.read16(0x07000006,pa,memory::CpuArm9));REQUIRE(pa==0x0200);
 REQUIRE(bus.read16(0x0700000E,pb,memory::CpuArm9));REQUIRE(pb==0);
 REQUIRE(bus.read16(0x07000016,pc,memory::CpuArm9));REQUIRE(pc==0);
 REQUIRE(bus.read16(0x0700001E,pd,memory::CpuArm9));REQUIRE(pd==0x0200);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[4u*256u]==0xFF0000FFu); // scaled sprite is centered in its bounds
 REQUIRE(frame.pixels[4u*256u+4u]==0xFFFF0000u);
 REQUIRE(frame.pixels[4u*256u+6u]==0xFF0000FFu); // inverse scale maps outside source sprite
}

TEST_CASE("P9 3D geometry FIFO parses commands and rasterizes a depth-tested triangle","[p9][3d][fifo][raster]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9)); // BG A VRAM for 2D backdrop path
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9)); // BG0 selects 3D
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9)); // opaque blue clear plane
 REQUIRE(bus.write16(0x04000354,0x7FFFu,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x00000015u); // MTX_IDENTITY
 fifo(0x00000010u);fifo(1u); // MTX_MODE=position
 fifo(0x00000015u); // identity position matrix
 fifo(0x00000020u);fifo(0x001Fu); // red vertex color
 fifo(0x00000029u);fifo((1u<<6)|(1u<<7)|(31u<<16)); // front/back, opaque
 fifo(0x00000040u);fifo(0u); // BEGIN_VTXS triangles
 fifo(0x00000023u);fifo(0xFFF8FFF8u);fifo(0u); // (-0.5,-0.5,0)
 fifo(0x00000023u);fifo(0xFFF80008u);fifo(0u); // (+0.5,-0.5,0)
 fifo(0x00000023u);fifo(0x00080000u);fifo(0u); // (0,+0.5,0)
 fifo(0x00000041u); // END_VTXS
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
 REQUIRE(frame.pixels[0]==0xFF0000FFu);
}

TEST_CASE("P9 geometry position stack push/pop restores matrix and z-buffer rejects farther fragments","[p9][3d][matrix][depth]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000354,0x7FFFu,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u); // position identity
 fifo(0x11u); // push
 fifo(0x1Cu);fifo(0x1000u);fifo(0u);fifo(0u); // translate +1 X
 fifo(0x12u);fifo(1u); // pop restores identity
 fifo(0x20u);fifo(0x001Fu); // red
 fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 fifo(0x40u);fifo(0u);
 auto vertex=[&](uint32_t xy,int16_t z){fifo(0x23u);fifo(xy);fifo(uint16_t(z));};
 vertex(0xFFF8FFF8u,-8);vertex(0xFFF80008u,-8);vertex(0x00080000u,-8);
 fifo(0x20u);fifo(0x03E0u); // green, farther triangle
 vertex(0xFFF8FFF8u,8);vertex(0xFFF80008u,8);vertex(0x00080000u,8);
 fifo(0x41u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
}

TEST_CASE("P9 A3I5 texture samples the mapped texture and palette slots","[p9][3d][texture][a3i5]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x80,memory::CpuArm9)); // VRAM A in LCDC mode for initialization
 REQUIRE(bus.write8(0x04000244,0x80,memory::CpuArm9)); // VRAM E in LCDC mode
 for(unsigned row=0;row<8;++row)REQUIRE(bus.write32(0x06800000u+row*8u,0xE1E1E1E1u,memory::CpuArm9));
 REQUIRE(bus.write32(0x06800004u,0xE1E1E1E1u,memory::CpuArm9));
 REQUIRE(bus.write16(0x06880002u,0x001F,memory::CpuArm9)); // palette slot 0, index 1 = red
 REQUIRE(bus.write8(0x04000240,0x83,memory::CpuArm9)); // VRAM A -> texture slot 0
 REQUIRE(bus.write8(0x04000244,0x83,memory::CpuArm9)); // VRAM E -> texture palette slot 0
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x2Au);fifo(1u<<26); // 8x8 A3I5 texture, slot offset 0
 fifo(0x2Bu);fifo(0u); // palette slot 0
 fifo(0x20u);fifo(0x7FFFu); // white vertex color
 fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 fifo(0x40u);fifo(0u);
 auto vertex=[&](uint32_t xy,uint32_t uv){fifo(0x22u);fifo(uv);fifo(0x23u);fifo(xy);fifo(0u);};
 vertex(0xFFF8FFF8u,0u);
 vertex(0xFFF80008u,128u);
 vertex(0x00080000u,128u<<16);
 fifo(0x41u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
 REQUIRE_FALSE(map.geometryEngine().unsupportedTextureSeen());
}

namespace {
void disableAllOam(memory::MemoryBus& bus){
 for(unsigned i=0;i<128;++i)REQUIRE(bus.write16(0x07000000u+i*8u,1u<<9,memory::CpuArm9));
}
}

TEST_CASE("P9 A5I3 texture uses the low three palette bits and five-bit alpha","[p9][3d][texture][a5i3]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x80,memory::CpuArm9)); // VRAM A LCDC for initialization
 REQUIRE(bus.write8(0x04000244,0x80,memory::CpuArm9)); // VRAM E LCDC for palette initialization
 for(unsigned row=0;row<8;++row)REQUIRE(bus.write32(0x06800000u+row*8u,0xF8F8F8F8u,memory::CpuArm9)); // alpha=31, index=0
 REQUIRE(bus.write16(0x06880000u,0x001F,memory::CpuArm9)); // texture palette slot 0, index 0 = red
 REQUIRE(bus.write8(0x04000240,0x83,memory::CpuArm9)); // A -> texture slot 0
 REQUIRE(bus.write8(0x04000244,0x83,memory::CpuArm9)); // E -> texture palette slot 0
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 submitTexturedTriangle(bus,6u<<26);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
 REQUIRE_FALSE(map.geometryEngine().unsupportedTextureSeen());
}

TEST_CASE("P9 direct-color texture honors the texel alpha flag","[p9][3d][texture][direct-color]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x80,memory::CpuArm9)); // VRAM A LCDC for initialization
 for(unsigned i=0;i<16;++i)REQUIRE(bus.write32(0x06800000u+i*4u,0x001F001Fu,memory::CpuArm9)); // red, alpha clear
 REQUIRE(bus.write8(0x04000240,0x83,memory::CpuArm9)); // A -> texture slot 0
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9)); // blue clear plane
 submitTexturedTriangle(bus,7u<<26);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFF0000FFu); // alpha bit clear is transparent
 REQUIRE(bus.write8(0x04000240,0x80,memory::CpuArm9)); // remap to LCDC to set alpha
 for(unsigned i=0;i<16;++i)REQUIRE(bus.write32(0x06800000u+i*4u,0x801F801Fu,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000240,0x83,memory::CpuArm9));
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
 REQUIRE_FALSE(map.geometryEngine().unsupportedTextureSeen());
}

TEST_CASE("P9 A5I3 reports an unallocated texture palette slot without drawing garbage","[p9][3d][texture][palette][unsupported]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x80,memory::CpuArm9));
 for(unsigned row=0;row<8;++row)REQUIRE(bus.write32(0x06800000u+row*8u,0xF9F9F9F9u,memory::CpuArm9)); // alpha=31, index=1
 REQUIRE(bus.write8(0x04000240,0x83,memory::CpuArm9)); // A -> texture slot 0; no E-G texture palette mapping
 REQUIRE(bus.write8(0x04000244,0x80,memory::CpuArm9)); // E remains LCDC, not texture palette
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 submitTexturedTriangle(bus,6u<<26);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFF0000FFu);
 REQUIRE(map.geometryEngine().unsupportedTextureSeen());
}

TEST_CASE("P9 OBJ window selects WINOUT upper mask while outside uses lower mask","[p9][2d][window][obj-window]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,0,1,0,0);
 setupTextBg(bus,0x04000000,0x06000000,1,2,1,1);
 solid4bppTile(bus,0x06008000,2);
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9));
 solid4bppTile(bus,0x06400000,1);
 disableAllOam(bus);
 REQUIRE(bus.write16(0x07000000,2u<<10,memory::CpuArm9)); // OBJ-window sprite
 REQUIRE(bus.write16(0x07000002,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000004,0,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<9)|(1u<<12)|(1u<<15)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x0400004A,1u|(1u<<9),memory::CpuArm9)); // outside BG0, OBJ window BG1
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF00FF00u);
 REQUIRE(frame.pixels[8]==0xFFFF0000u);
}

TEST_CASE("P9 semi-transparent OBJ blends only when BLDCNT selects its second BG target","[p9][2d][blend][obj]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,0,1,0,1);
 REQUIRE(bus.write16(0x05000002,0x7C00,memory::CpuArm9)); // BG0 blue
 REQUIRE(bus.write16(0x05000202,0x001F,memory::CpuArm9)); // OBJ red
 solid4bppTile(bus,0x06400000,1);
 disableAllOam(bus);
 REQUIRE(bus.write16(0x07000000,1u<<10,memory::CpuArm9)); // semi-transparent OBJ
 REQUIRE(bus.write16(0x07000002,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000004,0,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<12)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000050,(1u<<8),memory::CpuArm9)); // semi-transparent OBJ is forced first target
 REQUIRE(bus.write16(0x04000052,8u|(8u<<8),memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF7B007Bu);
 REQUIRE(bus.write16(0x04000050,0,memory::CpuArm9)); // no selected second target
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u); // forced first target, but no alpha partner
}

TEST_CASE("P9 normal OBJ participates as BLDCNT first target for alpha and brightness","[p9][2d][blend][obj]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,0,1,0,1);
 REQUIRE(bus.write16(0x05000002,0x7C00,memory::CpuArm9)); // BG0 blue
 REQUIRE(bus.write16(0x05000202,0x001F,memory::CpuArm9)); // OBJ red
 solid4bppTile(bus,0x06400000,1);
 disableAllOam(bus);
 REQUIRE(bus.write16(0x07000000,0,memory::CpuArm9)); // normal OBJ
 REQUIRE(bus.write16(0x07000002,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000004,0,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<12)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000050,(1u<<4)|(1u<<6)|(1u<<8),memory::CpuArm9)); // OBJ first, BG0 second
 REQUIRE(bus.write16(0x04000052,8u|(8u<<8),memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF7B007Bu);
 REQUIRE(bus.write16(0x04000050,(1u<<4)|(2u<<6),memory::CpuArm9)); // OBJ first, brightness increase
 REQUIRE(bus.write16(0x04000054,16u,memory::CpuArm9));
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFFFFFFu);
}

TEST_CASE("P9 WIN0 takes priority over overlapping normal OBJ window","[p9][2d][window][obj-window]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,0,1,0,0);
 setupTextBg(bus,0x04000000,0x06000000,1,2,1,1);
 solid4bppTile(bus,0x06008000,2);
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9));
 solid4bppTile(bus,0x06400000,1);
 disableAllOam(bus);
 REQUIRE(bus.write16(0x07000000,2u<<10,memory::CpuArm9)); // OBJ-window sprite at x=0
 REQUIRE(bus.write16(0x07000002,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000004,0,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<9)|(1u<<12)|(1u<<13)|(1u<<15)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000040,0x0008,memory::CpuArm9)); // WIN0 x=[0,8)
 REQUIRE(bus.write16(0x04000044,0x0008,memory::CpuArm9)); // WIN0 y=[0,8)
 REQUIRE(bus.write16(0x04000048,1u<<0,memory::CpuArm9)); // WIN0 BG0 only
 REQUIRE(bus.write16(0x0400004A,(1u<<1)|((1u<<1)<<8),memory::CpuArm9)); // outside and OBJ window BG1
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u); // WIN0 wins over OBJ window
 REQUIRE(frame.pixels[8]==0xFF00FF00u); // outside region
}

TEST_CASE("P9 Engine A extended indexed bitmap applies the affine transform","[p9][2d][affine][bitmap]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,3u|(1u<<16)|(1u<<11),memory::CpuArm9)); // Mode 3, BG3 extended
 REQUIRE(bus.write16(0x0400000E,(1u<<7)|(2u<<8),memory::CpuArm9)); // indexed extended bitmap, screen base 2
 REQUIRE(bus.write16(0x04000030,0x0100,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000032,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000034,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000036,0x0100,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000038,0,memory::CpuArm9));
 REQUIRE(bus.write32(0x0400003C,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9));
 REQUIRE(bus.write16(0x06008000,0x0201,memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.pixels[1]==0xFF00FF00u);
}

TEST_CASE("P9 BLDY brightness increase clips each channel at five-bit white","[p9][2d][blend][brightness]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,0,1,0,0);
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9)); // red
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000050,(2u<<6)|(1u<<0),memory::CpuArm9)); // brightness increase, BG0 first target
 REQUIRE(bus.write16(0x04000054,16u,memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFFFFFFu);
}

TEST_CASE("P9 extended affine BG uses 16-bit map palette selectors and Engine A palette slots","[p9][2d][affine][extended-palette]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9)); // BG VRAM A
 REQUIRE(bus.write8(0x04000244,0x80,memory::CpuArm9)); // palette VRAM E in LCDC mode
 REQUIRE(bus.write16(0x06886602u,0x001F,memory::CpuArm9)); // slot 3, palette 3, index 1 = red
 REQUIRE(bus.write8(0x04000244,0x84,memory::CpuArm9)); // E -> Engine A BG extended palettes
 REQUIRE(bus.write32(0x04000000,3u|(1u<<16)|(1u<<11)|(1u<<30),memory::CpuArm9));
 REQUIRE(bus.write16(0x0400000E,(1u<<2)|(2u<<8),memory::CpuArm9)); // 16-bit affine map, char base 1, screen base 2
 REQUIRE(bus.write16(0x04000030,0x0100,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000032,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000034,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000036,0x0100,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000038,0,memory::CpuArm9));
 REQUIRE(bus.write32(0x0400003C,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x06001000,0x3000,memory::CpuArm9)); // tile 0, extended palette 3
 solid8bppTile(bus,0x06004000,1);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
}

TEST_CASE("P9 FIFO invalid command IDs are NOP while known unsupported commands are explicit","[p9][3d][fifo][unsupported]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000400,0x000000FEu,memory::CpuArm9)); // invalid command index is NOP padding
 REQUIRE_FALSE(map.geometryEngine().unsupportedCommandSeen());
 REQUIRE(bus.write32(0x04000400,0x00000024u,memory::CpuArm9)); // VTX_10 has one parameter but is not implemented
 REQUIRE(bus.write32(0x04000400,0u,memory::CpuArm9));
 REQUIRE(map.geometryEngine().unsupportedCommandSeen());
}

TEST_CASE("P9 FIFO retains an incomplete command across packed invalid padding","[p9][3d][fifo][malformed]"){
 gpu::GeometryEngine geometry;
 REQUIRE(geometry.writeFifo(0x0000FE20u)); // COLOR command, followed by invalid NOP padding
 REQUIRE((geometry.readStatus()&(1u<<27))!=0u); // one parameter remains pending
 REQUIRE(geometry.writeFifo(0x0000001Fu)); // complete COLOR parameter, then drain padding
 REQUIRE((geometry.readStatus()&(1u<<27))==0u);
 REQUIRE_FALSE(geometry.unsupportedCommandSeen());
}

TEST_CASE("P9 geometry matrix stack underflow is exposed through GXSTAT","[p9][3d][matrix][stack]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000400,0x00000012u,memory::CpuArm9)); // MTX_POP
 REQUIRE(bus.write32(0x04000400,1u,memory::CpuArm9));
 uint32_t status=0;
 REQUIRE(bus.read32(0x04000600,status,memory::CpuArm9));
 REQUIRE((status&(1u<<15))!=0);
}

TEST_CASE("P9 affine OBJ double-size expands bounds around the original sprite center","[p9][2d][obj][affine]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<12)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x05000000,0x7C00,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000202,0x001F,memory::CpuArm9));
 solid4bppTile(bus,0x06400000,1);
 disableAllOam(bus);
 REQUIRE(bus.write16(0x07000000,(1u<<8)|(1u<<9),memory::CpuArm9)); // affine + double size
 REQUIRE(bus.write16(0x07000002,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000004,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000006,0x0100,memory::CpuArm9));
 REQUIRE(bus.write16(0x0700000E,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000016,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x0700001E,0x0100,memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF0000FFu);
 REQUIRE(frame.pixels[4u*256u+4u]==0xFFFF0000u);
 REQUIRE(frame.pixels[11u*256u+11u]==0xFFFF0000u);
 REQUIRE(frame.pixels[12u*256u+4u]==0xFF0000FFu);
}

TEST_CASE("P9 3D translucent polygons blend against an opaque clear plane when DISP3DCNT enables blending","[p9][3d][alpha]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000060,1u<<3,memory::CpuArm9)); // 3D alpha blending enabled
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x20u);fifo(0x001Fu);
 fifo(0x29u);fifo((1u<<6)|(1u<<7)|(15u<<16)); // 15/31 polygon alpha
 fifo(0x40u);fifo(0u);
 fifo(0x23u);fifo(0xFFF8FFF8u);fifo(0u);
 fifo(0x23u);fifo(0xFFF80008u);fifo(0u);
 fifo(0x23u);fifo(0x00080000u);fifo(0u);
 fifo(0x41u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFF7B007Bu);
}

TEST_CASE("P9 translucent 3D BG0 pixels alpha-compose over the next 2D BG","[p9][3d][composite]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 setupTextBg(bus,0x04000000,0x06000000,1,1,0,1);
 REQUIRE(bus.write16(0x05000002,0x7C00,memory::CpuArm9)); // BG1 blue
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<9)|(1u<<3),memory::CpuArm9)); // BG0 3D, BG1 2D
 REQUIRE(bus.write32(0x04000350,0x7C00u,memory::CpuArm9)); // transparent blue rear plane
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x20u);fifo(0x001Fu);
 fifo(0x29u);fifo((1u<<6)|(1u<<7)|(15u<<16));
 fifo(0x40u);fifo(0u);
 fifo(0x23u);fifo(0xFFF8FFF8u);fifo(0u);
 fifo(0x23u);fifo(0xFFF80008u);fifo(0u);
 fifo(0x23u);fifo(0x00080000u);fifo(0u);
 fifo(0x41u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFF7B007Bu);
 REQUIRE(frame.pixels[0]==0xFF0000FFu);
}

TEST_CASE("P9 matrix commands pre-multiply the current matrix in documented order","[p9][3d][matrix][multiply]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x1Bu);fifo(0x800u);fifo(0x1000u);fifo(0x1000u); // scale X by 0.5
 fifo(0x1Cu);fifo(0x800u);fifo(0u);fifo(0u); // then translate X by 0.5: C=T*S
 fifo(0x20u);fifo(0x001Fu);fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 fifo(0x40u);fifo(0u);
 fifo(0x23u);fifo(0xFFF8FFF8u);fifo(0u);
 fifo(0x23u);fifo(0xFFF80008u);fifo(0u);
 fifo(0x23u);fifo(0x00080000u);fifo(0u);
 fifo(0x41u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+192u]==0xFFFF0000u);
 REQUIRE(frame.pixels[96u*256u+160u]==0xFF0000FFu);
}

TEST_CASE("P9 primitive assembly triangulates a four-vertex quad","[p9][3d][primitive][quad]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x20u);fifo(0x001Fu);fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 fifo(0x40u);fifo(1u); // quads
 auto vertex=[&](uint32_t xy){fifo(0x23u);fifo(xy);fifo(0u);};
 vertex(0xFFF8FFF8u);vertex(0xFFF80008u);vertex(0x00080008u);vertex(0x0008FFF8u);
 fifo(0x41u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
}

TEST_CASE("P9 packed FIFO command words interleave parameter streams in byte order","[p9][3d][fifo][packing]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000400,0x00152010u,memory::CpuArm9)); // MTX_MODE, COLOR, IDENTITY
 REQUIRE(bus.write32(0x04000400,1u,memory::CpuArm9)); // MTX_MODE parameter
 uint32_t status=0;
 REQUIRE(bus.read32(0x04000600,status,memory::CpuArm9));
 REQUIRE((status&(1u<<27))!=0); // COLOR parameter still pending
 REQUIRE(bus.write32(0x04000400,0x001Fu,memory::CpuArm9)); // COLOR parameter
 REQUIRE(bus.read32(0x04000600,status,memory::CpuArm9));
 REQUIRE((status&(1u<<27))==0);
 REQUIRE_FALSE(map.geometryEngine().unsupportedCommandSeen());
}

TEST_CASE("P9 SWAP_BUFFERS latches geometry and isolates successive display lists","[p9][3d][fifo][swap]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 auto triangle=[&](uint16_t color){
  fifo(0x20u);fifo(color);fifo(0x40u);fifo(0u);
  fifo(0x23u);fifo(0xFFF8FFF8u);fifo(0u);
  fifo(0x23u);fifo(0xFFF80008u);fifo(0u);
  fifo(0x23u);fifo(0x00080000u);fifo(0u);
  fifo(0x41u);
 };
 triangle(0x001Fu);fifo(0x50u);fifo(0u); // latch red frame
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
 triangle(0x03E0u); // next display list is not visible until the next swap
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFFFF0000u);
 fifo(0x50u);fifo(0u);
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[96u*256u+128u]==0xFF00FF00u);
}

TEST_CASE("P9 Engine B affine BG2/BG3 compose independently from Engine A","[p9][2d][engine-b][affine]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9)); // Engine A BG VRAM
 REQUIRE(bus.write8(0x04000248,0x81,memory::CpuArm9)); // Engine B BG VRAM
 // Engine A top: BG0 text, red.
 REQUIRE(bus.write16(0x04000008,1u<<2,memory::CpuArm9));
 REQUIRE(bus.write16(0x06000000,0,memory::CpuArm9));
 solid8bppTile(bus,0x06004000,1);
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8),memory::CpuArm9));
 // Engine B bottom: affine BG2 red and BG3 green; BG3 has higher priority.
 REQUIRE(bus.write16(0x0400100C,1u|(1u<<8),memory::CpuArm9));
 REQUIRE(bus.write16(0x0400100E,(1u<<2)|(2u<<8),memory::CpuArm9));
 REQUIRE(bus.write16(0x06200800,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x06201000,0,memory::CpuArm9));
 solid8bppTile(bus,0x06200000,1);
 solid8bppTile(bus,0x06204000,2);
 REQUIRE(bus.write16(0x05000402,0x001F,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000404,0x03E0,memory::CpuArm9));
 for(const uint32_t base:{0x04001020u,0x04001030u}){
  REQUIRE(bus.write16(base,0x0100,memory::CpuArm9));
  REQUIRE(bus.write16(base+2u,0,memory::CpuArm9));
  REQUIRE(bus.write16(base+4u,0,memory::CpuArm9));
  REQUIRE(bus.write16(base+6u,0x0100,memory::CpuArm9));
  REQUIRE(bus.write32(base+8u,0,memory::CpuArm9));
  REQUIRE(bus.write32(base+12u,0,memory::CpuArm9));
 }
 REQUIRE(bus.write32(0x04001000,2u|(1u<<16)|(1u<<10)|(1u<<11),memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.bottomPixels[0]==0xFF00FF00u);
}

TEST_CASE("P9 A3I5 textured quad rasterizes deterministically","[p9][3d][texture][quad][hash]"){
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x80,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000244,0x80,memory::CpuArm9));
 for(unsigned i=0;i<16;++i)REQUIRE(bus.write32(0x06800000u+i*4u,0xE1E1E1E1u,memory::CpuArm9));
 REQUIRE(bus.write16(0x06880002u,0x001F,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000240,0x83,memory::CpuArm9));
 REQUIRE(bus.write8(0x04000244,0x83,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<3),memory::CpuArm9));
 REQUIRE(bus.write32(0x04000350,(31u<<16)|0x7C00u,memory::CpuArm9));
 auto fifo=[&](uint32_t word){REQUIRE(bus.write32(0x04000400,word,memory::CpuArm9));};
 fifo(0x15u);fifo(0x10u);fifo(1u);fifo(0x15u);
 fifo(0x2Au);fifo(1u<<26);fifo(0x2Bu);fifo(0u);
 fifo(0x20u);fifo(0x7FFFu);fifo(0x29u);fifo((1u<<6)|(1u<<7)|(31u<<16));
 fifo(0x40u);fifo(1u);
 auto vertex=[&](uint32_t xy,uint32_t uv){fifo(0x22u);fifo(uv);fifo(0x23u);fifo(xy);fifo(0u);};
 vertex(0xFFF8FFF8u,0u);vertex(0xFFF80008u,128u);
 vertex(0x00080008u,(128u<<16)|128u);vertex(0x0008FFF8u,128u<<16);
 fifo(0x41u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer first,second;
 REQUIRE(renderer.render(map,first)==gpu::RenderStatus::Rendered);
 REQUIRE(renderer.render(map,second)==gpu::RenderStatus::Rendered);
 REQUIRE(first.pixels[96u*256u+128u]==0xFFFF0000u);
 uint64_t hashA=1469598103934665603ull,hashB=1469598103934665603ull;
 for(uint32_t pixel:first.pixels){hashA^=pixel;hashA*=1099511628211ull;}
 for(uint32_t pixel:second.pixels){hashB^=pixel;hashB*=1099511628211ull;}
 REQUIRE(hashA==0x3453941dfc50a3caull);REQUIRE(hashA==hashB);
}


TEST_CASE("P9 coordinate matrix stack accepts 31 entries and flags the next push","[p9][3d][matrix][stack]"){
 gpu::GeometryEngine geometry;
 REQUIRE(geometry.writePort(0x10u,1u)); // Position matrix mode
 for(unsigned i=0;i<31;++i)REQUIRE(geometry.writePort(0x11u,0u));
 REQUIRE((geometry.readStatus()&(1u<<15))==0u);
 REQUIRE(geometry.writePort(0x11u,0u));
 REQUIRE((geometry.readStatus()&(1u<<15))!=0u);
}

TEST_CASE("P9 geometry FIFO distinguishes invalid padding from known unsupported commands","[p9][3d][fifo][unsupported]"){
 gpu::GeometryEngine geometry;
 REQUIRE(geometry.writeFifo(0x000000FEu)); // Invalid packed command IDs are NOP padding.
 REQUIRE_FALSE(geometry.unsupportedCommandSeen());
 REQUIRE(geometry.writeFifo(0x00000021u)); // NORMAL is recognized but not implemented.
 REQUIRE(geometry.writeFifo(0u));
 REQUIRE(geometry.unsupportedCommandSeen());
}

TEST_CASE("P9 synthetic 2D/3D integration smoke runs in the host suite","[p9][integration]"){
 uint64_t topHash=0,bottomHash=0;
 REQUIRE(runP9IntegrationSmoke(&topHash,&bottomHash));
 REQUIRE(topHash==0x21b3461340d95458ull);
 REQUIRE(bottomHash==0xab2bfd62024d8383ull);
}
