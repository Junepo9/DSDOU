#include <catch2/catch_test_macros.hpp>
#include "memory/ds_memory_map.h"
#include "gpu/software_renderer.h"
#include "emulator.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include <cstdint>

using namespace dsdou;

TEST_CASE("P6 VRAM bank A moves between Engine A BG and LCDC address windows") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t value = 0;

    // A bank is not visible to the BG engine while disabled.
    REQUIRE_FALSE(bus.read16(0x06000000, value, memory::CpuArm9));

    REQUIRE(bus.write8(0x04000240, 0x81, memory::CpuArm9)); // A: enabled, MST=1, BG-A, OFS=0
    REQUIRE(bus.write16(0x06000000, 0x1357, memory::CpuArm9));
    REQUIRE(bus.read16(0x06000000, value, memory::CpuArm9));
    REQUIRE(value == 0x1357);

    // Remapping the same physical bank to LCDC removes it from BG space.
    REQUIRE(bus.write8(0x04000240, 0x80, memory::CpuArm9)); // A: enabled, MST=0, LCDC
    REQUIRE_FALSE(bus.read16(0x06000000, value, memory::CpuArm9));
    REQUIRE(bus.read16(0x06800000, value, memory::CpuArm9));
    REQUIRE(value == 0x1357);
}

TEST_CASE("P6 VRAM banks A and B occupy distinct Engine A BG offsets") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t a = 0, b = 0;

    REQUIRE(bus.write8(0x04000240, 0x81, memory::CpuArm9)); // A -> BG offset 0
    REQUIRE(bus.write8(0x04000241, 0x89, memory::CpuArm9)); // B -> BG offset 1
    REQUIRE(bus.write16(0x06000000, 0xAAAA, memory::CpuArm9));
    REQUIRE(bus.write16(0x06020000, 0xBBBB, memory::CpuArm9));
    REQUIRE(bus.read16(0x06000000, a, memory::CpuArm9));
    REQUIRE(bus.read16(0x06020000, b, memory::CpuArm9));
    REQUIRE(a == 0xAAAA);
    REQUIRE(b == 0xBBBB);
}

TEST_CASE("P6 Engine B BG and OBJ windows require their documented physical banks") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t value = 0;

    REQUIRE_FALSE(bus.read16(0x06200000, value, memory::CpuArm9));
    REQUIRE_FALSE(bus.read16(0x06600000, value, memory::CpuArm9));

    REQUIRE(bus.write8(0x04000242, 0x84, memory::CpuArm9)); // C: enabled, MST=4, Engine B BG
    REQUIRE(bus.write8(0x04000243, 0x84, memory::CpuArm9)); // D: enabled, MST=4, Engine B OBJ
    REQUIRE(bus.write16(0x06200000, 0x2468, memory::CpuArm9));
    REQUIRE(bus.write16(0x06600000, 0x369C, memory::CpuArm9));
    REQUIRE(bus.read16(0x06200000, value, memory::CpuArm9));
    REQUIRE(value == 0x2468);
    REQUIRE(bus.read16(0x06600000, value, memory::CpuArm9));
    REQUIRE(value == 0x369C);
}

TEST_CASE("P6 invalid VRAM bank offset is rejected without creating an alias") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    uint16_t value = 0;

    REQUIRE_FALSE(bus.write8(0x04000240, 0x92, memory::CpuArm9)); // A: OBJ OFS=2 is unsupported
    REQUIRE_FALSE(bus.read16(0x06000000, value, memory::CpuArm9));
    REQUIRE_FALSE(bus.read16(0x06800000, value, memory::CpuArm9));
}

TEST_CASE("P6 Engine B display control remains isolated from Engine A") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    constexpr uint32_t engineA = (1u << 16) | (1u << 8);
    constexpr uint32_t engineB = (1u << 16) | (1u << 9);
    uint32_t a = 0, b = 0;

    REQUIRE(bus.write32(0x04000000, engineA, memory::CpuArm9));
    REQUIRE(bus.write32(0x04001000, engineB, memory::CpuArm9));
    REQUIRE(bus.read32(0x04000000, a, memory::CpuArm9));
    REQUIRE(bus.read32(0x04001000, b, memory::CpuArm9));
    REQUIRE(a == engineA);
    REQUIRE(b == engineB);
}

namespace {
void writeSolid4bppTile(memory::MemoryBus& bus,uint32_t address,uint8_t index){
 const uint32_t packed=uint32_t(index)*0x11111111u;
 for(unsigned i=0;i<8;++i)REQUIRE(bus.write32(address+i*4,packed,memory::CpuArm9));
}
}

TEST_CASE("P6 Engine A composes Mode 0 BG layers by priority and BG0 tie-break") {
 memory::DsMemoryMap map;
 auto& bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9)); // A -> Engine A BG
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<9),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000008,(1u<<2)|(1u<<0),memory::CpuArm9)); // BG0 priority 1, charbase 1
 REQUIRE(bus.write16(0x0400000A,(2u<<2)|(1u<<8),memory::CpuArm9)); // BG1 priority 0, charbase 2, map 1
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9)); // red
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9)); // green
 REQUIRE(bus.write16(0x06000000,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x06000800,0,memory::CpuArm9));
 writeSolid4bppTile(bus,0x06004000,1);
 writeSolid4bppTile(bus,0x06008000,2);
 uint32_t dc=0,tile=0;uint16_t bg1=0,pal=0;
 REQUIRE(bus.read32(0x04000000,dc,memory::CpuArm9));
 REQUIRE(dc==((1u<<16)|(1u<<8)|(1u<<9)));
 REQUIRE(bus.read16(0x0400000A,bg1,memory::CpuArm9));
 REQUIRE(bg1==((2u<<2)|(1u<<8)));
 REQUIRE(bus.read16(0x05000004,pal,memory::CpuArm9));
 REQUIRE(pal==0x03E0);
 REQUIRE(bus.read32(0x06008000,tile,memory::CpuArm9));
 REQUIRE(tile==0x22222222u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels.front()==0xFF00FF00u); // BG1 priority 0 wins
 REQUIRE(bus.write16(0x06000802,1,memory::CpuArm9)); // BG1 second map entry selects tile 1
 writeSolid4bppTile(bus,0x06008020,3);
 REQUIRE(bus.write16(0x05000006,0x7C00,memory::CpuArm9)); // blue
 REQUIRE(bus.write16(0x04000014,8,memory::CpuArm9)); // BG1 horizontal scroll by one tile
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels.front()==0xFF0000FFu);
 REQUIRE(bus.write16(0x04000014,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x04000008,(1u<<2),memory::CpuArm9)); // BG0 now ties at priority 0
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels.front()==0xFFFF0000u); // BG0 wins equal-priority tie
}

TEST_CASE("P6 Engine A Mode 3 BG3 direct-color bitmap honors alpha transparency") {
 memory::DsMemoryMap map;
 auto& bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,3u|(1u<<16)|(1u<<11),memory::CpuArm9)); // Mode 3, graphics, BG3
 REQUIRE(bus.write16(0x0400000E,(1u<<7)|(1u<<2)|(1u<<8),memory::CpuArm9)); // BG3 direct-color, screen base 1
 REQUIRE(bus.write16(0x05000000,0x03E0,memory::CpuArm9)); // green backdrop
 REQUIRE(bus.write16(0x06004000,0x801F,memory::CpuArm9)); // opaque red
 REQUIRE(bus.write16(0x06004002,0x001F,memory::CpuArm9)); // alpha clear -> transparent
 uint32_t dc=0;uint16_t bg3=0,bitmap0=0;
 REQUIRE(bus.read32(0x04000000,dc,memory::CpuArm9));
 REQUIRE(dc==(3u|(1u<<16)|(1u<<11)));
 REQUIRE(bus.read16(0x0400000E,bg3,memory::CpuArm9));
 REQUIRE(bg3==((1u<<7)|(1u<<2)|(1u<<8)));
 REQUIRE(bus.read16(0x06004000,bitmap0,memory::CpuArm9));
 REQUIRE(bitmap0==0x801F);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.pixels[1]==0xFF00FF00u);
}

TEST_CASE("P6 extended bitmap BG supports indexed 256-color pixels and transparent zero") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9)); // A -> Engine A BG
 REQUIRE(bus.write32(0x04000000,4u|(1u<<16)|(1u<<11),memory::CpuArm9)); // Mode 4, BG3
 REQUIRE(bus.write16(0x0400000E,(1u<<7)|(1u<<8),memory::CpuArm9)); // indexed bitmap, screen base 1
 REQUIRE(bus.write16(0x05000000,0x03E0,memory::CpuArm9)); // green backdrop
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9)); // palette[1] red
 REQUIRE(bus.write16(0x06004000,1,memory::CpuArm9)); // first bitmap pixel -> palette[1], second -> transparent
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.pixels[1]==0xFF00FF00u);
}

TEST_CASE("P6 Engine A Mode 0 BG2 renders 8bpp tile pixels") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<10),memory::CpuArm9)); // Mode 0, BG2
 REQUIRE(bus.write16(0x0400000C,(1u<<7)|(1u<<2),memory::CpuArm9)); // 8bpp, char base 1
 REQUIRE(bus.write16(0x05000006,0x001F,memory::CpuArm9)); // palette[3] red
 for(unsigned i=0;i<16;++i)REQUIRE(bus.write32(0x06004000+i*4,0x03030303u,memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
}

TEST_CASE("P6 Engine A Mode 5 BG2 renders direct-color bitmap pixels") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,5u|(1u<<16)|(1u<<10),memory::CpuArm9)); // Mode 5, BG2
 REQUIRE(bus.write16(0x0400000C,(1u<<7)|(1u<<2),memory::CpuArm9)); // direct-color bitmap, size 128x128
 REQUIRE(bus.write16(0x06000000,0x801F,memory::CpuArm9)); // opaque red
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.pixels[128]==0xFF000000u); // outside bitmap uses the default black backdrop
}

TEST_CASE("P6 Engine B renders BG0 into the independent bottom-screen framebuffer") {
 memory::DsMemoryMap map;
 auto& bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000242,0x84,memory::CpuArm9)); // C -> Engine B BG
 REQUIRE(bus.write32(0x04001000,(1u<<16)|(1u<<8),memory::CpuArm9));
 REQUIRE(bus.write16(0x04001008,1u<<2,memory::CpuArm9)); // BG0 charbase 1
 REQUIRE(bus.write16(0x05000402,0x03E0,memory::CpuArm9)); // Engine B palette[1] green
 REQUIRE(bus.write16(0x06200000,0,memory::CpuArm9));
 writeSolid4bppTile(bus,0x06204000,1);
 uint32_t dc=0,tile=0;uint16_t bg0=0,pal=0;
 REQUIRE(bus.read32(0x04001000,dc,memory::CpuArm9));
 REQUIRE(dc==((1u<<16)|(1u<<8)));
 REQUIRE(bus.read16(0x04001008,bg0,memory::CpuArm9));
 REQUIRE(bg0==(1u<<2));
 REQUIRE(bus.read16(0x05000402,pal,memory::CpuArm9));
 REQUIRE(pal==0x03E0);
 REQUIRE(bus.read32(0x06204000,tile,memory::CpuArm9));
 REQUIRE(tile==0x11111111u);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.width==256);
 REQUIRE(frame.height==192);
 REQUIRE(frame.pixels.size()==256u*192u);
 REQUIRE(frame.bottomPixels.size()==256u*192u);
 REQUIRE(frame.bottomPixels.front()==0xFF00FF00u);
 REQUIRE(bus.write32(0x04001000,(1u<<16)|(1u<<8)|(1u<<7),memory::CpuArm9));
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.bottomPixels.front()==0xFFFFFFFFu);
}

TEST_CASE("P6 HBlank status and IRQ begin at dot 256 on each scanline") {
 memory::DsMemoryMap map;
 auto& bus=map.arm9Bus();
 REQUIRE(bus.write16(0x04000004,1u<<4,memory::CpuArm9));
 map.displayTiming().advanceSchedulerTicks(255u*display::DisplayTiming::kSchedulerTicksPerDot);
 uint16_t status=0;uint32_t flags=0;
 REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
 REQUIRE((status&(1u<<1))==0);
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<1))==0);
 map.displayTiming().advanceSchedulerTicks(display::DisplayTiming::kSchedulerTicksPerDot);
 REQUIRE(map.displayTiming().dot()==256);
 REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
 REQUIRE((status&(1u<<1))!=0);
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<1))!=0);
 map.displayTiming().advanceSchedulerTicks(99u*display::DisplayTiming::kSchedulerTicksPerDot);
 REQUIRE(map.displayTiming().scanline()==1);
 REQUIRE(map.displayTiming().dot()==0);
 REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
 REQUIRE((status&(1u<<1))==0);
}

TEST_CASE("P6 VCOUNT match raises IRQ at the configured scanline") {
 memory::DsMemoryMap map;
 auto& bus=map.arm9Bus();
 constexpr uint32_t target=42;
 REQUIRE(bus.write16(0x04000004,uint16_t((target<<8)|(1u<<5)),memory::CpuArm9));
 map.displayTiming().advanceSchedulerTicks(uint64_t(target)*display::DisplayTiming::kSchedulerTicksPerScanline);
 uint16_t status=0;uint32_t flags=0;
 REQUIRE(map.displayTiming().scanline()==target);
 REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
 REQUIRE((status&(1u<<2))!=0);
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<2))!=0);
 map.displayTiming().advanceSchedulerTicks(display::DisplayTiming::kSchedulerTicksPerScanline);
 REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
 REQUIRE((status&(1u<<2))==0);
}

TEST_CASE("P6 VBlank HBlank and VCOUNT IRQs coexist deterministically") {
 memory::DsMemoryMap map;
 auto& bus=map.arm9Bus();
 constexpr uint32_t line=192;
 const uint16_t control=uint16_t((1u<<3)|(1u<<4)|(1u<<5)|(line<<8));
 REQUIRE(bus.write16(0x04000004,control,memory::CpuArm9));
 map.displayTiming().advanceSchedulerTicks(uint64_t(line)*display::DisplayTiming::kSchedulerTicksPerScanline+
  256u*display::DisplayTiming::kSchedulerTicksPerDot);
 uint16_t status=0;uint32_t flags=0;
 REQUIRE(map.displayTiming().scanline()==line);
 REQUIRE(map.displayTiming().dot()==256);
 REQUIRE(map.displayTiming().inVBlank());
 REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
 REQUIRE((status&7u)==7u);
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&7u)==7u);
}

TEST_CASE("P6 KEYINPUT is active-low and EXTKEYIN exposes X and pen state") {
 memory::DsMemoryMap map;
 map.setInput((1u<<0)|(1u<<9),1u,true,0x345,0xABC);
 uint16_t arm9Keys=0,arm7Keys=0,ext=0;
 REQUIRE(map.arm9Bus().read16(0x04000130,arm9Keys,memory::CpuArm9));
 REQUIRE(map.arm7Bus().read16(0x04000130,arm7Keys,memory::CpuArm7));
 REQUIRE(arm9Keys==0xFDFE);
 REQUIRE(arm7Keys==0xFDFE);
 REQUIRE(map.arm7Bus().read16(0x04000136,ext,memory::CpuArm7));
 REQUIRE(ext==0xFF7E);
 map.setInput(0,0,false,0,0);
 REQUIRE(map.arm7Bus().read16(0x04000136,ext,memory::CpuArm7));
 REQUIRE(ext==0xFFFF);
}

TEST_CASE("P6 KEYCNT supports per-CPU AND and OR keypad IRQ conditions") {
 memory::DsMemoryMap map;
 auto& a9=map.arm9Bus();
 uint32_t flags=0;
 map.setInput(0,0,false,0,0);
 REQUIRE(a9.write16(0x04000132,0xC003,memory::CpuArm9)); // IRQ enable, AND, A+B
 map.setInput(1u,0,false,0,0);
 REQUIRE(a9.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<12))==0);
 map.setInput(3u,0,false,0,0);
 REQUIRE(a9.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<12))!=0);
 uint32_t arm7Flags=0;
 REQUIRE(map.arm7Bus().read32(0x04000214,arm7Flags,memory::CpuArm7));
 REQUIRE((arm7Flags&(1u<<12))==0);
 REQUIRE(a9.write32(0x04000214,1u<<12,memory::CpuArm9)); // acknowledge
 REQUIRE(a9.write16(0x04000132,0x8003,memory::CpuArm9)); // IRQ enable, OR, A+B
 map.setInput(2u,0,false,0,0);
 REQUIRE(a9.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<12))!=0);
}

TEST_CASE("P6 touchscreen X and Y are returned through the ARM7 SPI TSC protocol") {
 memory::DsMemoryMap map;
 auto& bus=map.arm7Bus();
 map.setInput(0,0,true,0x345,0xABC);
 REQUIRE(bus.write16(0x040001C0,uint16_t((2u<<8)|(1u<<11)|(1u<<15)),memory::CpuArm7));
 uint8_t data=0;
 REQUIRE(bus.write8(0x040001C2,0xD0,memory::CpuArm7)); // channel 5: X
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7)); REQUIRE(data==0);
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7)); const uint8_t xHigh=data;
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7));
 REQUIRE(((uint16_t(xHigh)<<5)|(data>>3))==0x345);
 REQUIRE(bus.write8(0x040001C2,0x90,memory::CpuArm7)); // channel 1: Y
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7)); const uint8_t yHigh=data;
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7));
 REQUIRE(((uint16_t(yHigh)<<5)|(data>>3))==0xABC);
 uint16_t ext=0;
 REQUIRE(bus.read16(0x04000136,ext,memory::CpuArm7));
 REQUIRE((ext&(1u<<7))==0);
}

namespace {
void setupObjBackground(memory::MemoryBus& bus){
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9)); // A -> Engine A BG
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9)); // B -> Engine A OBJ
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8)|(1u<<12)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000008,1u<<2,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000002,0x03E0,memory::CpuArm9)); // BG green
 REQUIRE(bus.write16(0x05000202,0x001F,memory::CpuArm9)); // OBJ red
 REQUIRE(bus.write16(0x06000000,0,memory::CpuArm9));
 writeSolid4bppTile(bus,0x06004000,1);
}
void setObj(memory::MemoryBus& bus,uint16_t a0,uint16_t a1,uint16_t a2){
 REQUIRE(bus.write16(0x07000000,a0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000002,a1,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000004,a2,memory::CpuArm9));
}
}

TEST_CASE("P6 normal 4bpp OBJ composites above equal-priority BG and can be disabled") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();setupObjBackground(bus);
 writeSolid4bppTile(bus,0x06400020,1);
 setObj(bus,0,0,1); // 8x8, tile 1, priority 0
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u); // OBJ wins priority tie
 REQUIRE(frame.pixels[8]==0xFF00FF00u); // BG remains visible outside OBJ
 setObj(bus,0,0,(1u<<10)|1u); // OBJ priority 1 loses to BG priority 0
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF00FF00u);
 setObj(bus,1u<<9,0,1); // non-affine OBJ disable
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF00FF00u);
}

TEST_CASE("P6 normal OBJ supports H/V flips and 8bpp palette indices") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();setupObjBackground(bus);
 REQUIRE(bus.write32(0x06400020,0x00000001,memory::CpuArm9)); // only source pixel (0,0) is color 1
 setObj(bus,0,(1u<<12)|(1u<<13),1); // horizontal + vertical flip
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[7u*256u+7]==0xFFFF0000u);
 REQUIRE(frame.pixels[0]==0xFF00FF00u);
 REQUIRE(bus.write16(0x05000222,0x03E0,memory::CpuArm9)); // OBJ palette bank 1, color 1
 setObj(bus,0,0,0x1001); // 4bpp OBJ palette bank 1
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF00FF00u);
 // 8bpp tile 2 is 64-byte aligned; palette index 3 is shared by the OBJ.
 REQUIRE(bus.write16(0x05000206,0x7C00,memory::CpuArm9));
 for(unsigned i=0;i<16;++i)REQUIRE(bus.write32(0x06400040+i*4,0x03030303u,memory::CpuArm9));
 setObj(bus,1u<<13,0,2);
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF0000FFu);
}

TEST_CASE("P6 BG mosaic repeats source pixels and 4bpp bank color zero stays transparent") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8),memory::CpuArm9));
 REQUIRE(bus.write16(0x04000008,(1u<<6)|(1u<<2),memory::CpuArm9)); // mosaic, charbase 1
 REQUIRE(bus.write16(0x0400004C,1,memory::CpuArm9)); // 2-pixel horizontal mosaic
 REQUIRE(bus.write16(0x05000000,0x7C00,memory::CpuArm9)); // blue backdrop
 REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9)); // red
 REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9)); // green
 REQUIRE(bus.write16(0x05000020,0x001F,memory::CpuArm9)); // palette bank 1, index 1
 REQUIRE(bus.write16(0x06000000,0x1000,memory::CpuArm9)); // palette bank 1, tile 0
 REQUIRE(bus.write32(0x06004000,0,memory::CpuArm9)); // color index zero is transparent even in palette bank 1
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFF0000FFu); // banked color index zero remains transparent
 REQUIRE(bus.write16(0x06000000,0,memory::CpuArm9));
 REQUIRE(bus.write32(0x06004000,0x00000021,memory::CpuArm9)); // pixel 0=1, pixel 1=2
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels[0]==0xFFFF0000u);
 REQUIRE(frame.pixels[1]==0xFFFF0000u); // mosaic repeats pixel 0
}

TEST_CASE("P6 Engine B OBJ uses its own OAM VRAM and OBJ palette windows") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000243,0x84,memory::CpuArm9)); // D -> Engine B OBJ
 REQUIRE(bus.write32(0x04001000,(1u<<16)|(1u<<12)|(1u<<4),memory::CpuArm9));
 REQUIRE(bus.write16(0x05000602,0x03FF,memory::CpuArm9)); // Engine B OBJ palette[1]
 writeSolid4bppTile(bus,0x06600020,1);
 REQUIRE(bus.write16(0x07000400,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000402,0,memory::CpuArm9));
 REQUIRE(bus.write16(0x07000404,1,memory::CpuArm9));
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.bottomPixels[0]==0xFFFFFF00u);
 REQUIRE(frame.pixels[0]==0xFFFFFFFFu);
}

TEST_CASE("P6 VCOUNT IRQ uses the ninth scanline bit and routes ARM7 HBlank independently") {
 memory::DsMemoryMap map;
 auto& a9=map.arm9Bus();
 REQUIRE(a9.write16(0x04000004,uint16_t((1u<<7)|(1u<<5)),memory::CpuArm9)); // compare line 256
 map.displayTiming().advanceSchedulerTicks(256ull*display::DisplayTiming::kSchedulerTicksPerScanline);
 uint32_t flags=0;
 REQUIRE(map.displayTiming().scanline()==256);
 REQUIRE(a9.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<2))!=0);

 memory::DsMemoryMap arm7Map;auto& a7=arm7Map.arm7Bus();
 REQUIRE(a7.write16(0x04000004,uint16_t((1u<<4)|(1u<<5)|(1u<<8)),memory::CpuArm7)); // line 1
 arm7Map.displayTiming().advanceSchedulerTicks(display::DisplayTiming::kSchedulerTicksPerScanline+
  256u*display::DisplayTiming::kSchedulerTicksPerDot);
 REQUIRE(a7.read32(0x04000214,flags,memory::CpuArm7));
 REQUIRE((flags&(1u<<1))!=0);
 REQUIRE((flags&(1u<<2))!=0);
}

TEST_CASE("P6 synthetic ARM homebrew configures both engines, waits for VBlank, and reads KEYINPUT") {
 Emulator emulator;
 REQUIRE(emulator.init());
 emulator.setInput(0x11u,0,false,0x800,0x800);
 const auto image=testdata::makeSyntheticP6HomebrewImage();
 REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.runFrame()==1);
 REQUIRE(emulator.debugCompletedFrames()==1);
 REQUIRE(emulator.debugArm9Mode()==cpu::ProcessorMode::Supervisor);
 REQUIRE((emulator.debugArm9If()&1u)==0);
 REQUIRE(emulator.debugArm9Pc()!=0x18u);
 uint32_t keyReadback=0;
 REQUIRE(emulator.debugReadArm9Memory32(0x02000100u,keyReadback));
 REQUIRE(keyReadback==0xEEu);
 const auto&frame=emulator.framebuffer();
 REQUIRE(frame.pixels.size()==256u*192u);
 REQUIRE(frame.bottomPixels.size()==256u*192u);
 REQUIRE(frame.pixels.front()==0xFF00FF00u);
 REQUIRE(frame.bottomPixels.front()==0xFF0000FFu);
 uint64_t topHash=1469598103934665603ull,bottomHash=1469598103934665603ull;
 for(uint32_t pixel:frame.pixels){topHash^=pixel;topHash*=1099511628211ull;}
 for(uint32_t pixel:frame.bottomPixels){bottomHash^=pixel;bottomHash*=1099511628211ull;}
 REQUIRE(topHash==15735726055021216643ull);
 REQUIRE(bottomHash==12123984889228346243ull);
}

TEST_CASE("P6 touch-only updates do not retrigger a held keypad IRQ") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write16(0x04000132,0x8001,memory::CpuArm9)); // IRQ on A
 map.setInput(1u,0,false,0,0);
 uint32_t flags=0;
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<12))!=0);
 REQUIRE(bus.write32(0x04000214,1u<<12,memory::CpuArm9));
 map.setInput(1u,1u,true,0x345,0xABC); // same key state, only touch/X changed
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<12))==0);
 map.setInput(0,1u,true,0x346,0xABD);
 map.setInput(1u,1u,true,0x346,0xABD);
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm9));
 REQUIRE((flags&(1u<<12))!=0);
}

TEST_CASE("P6 VRAM banks E through I route to Engine A and Engine B windows") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000244,0x81,memory::CpuArm9)); // E -> Engine A BG, offset 0
 REQUIRE(bus.write8(0x04000245,0x91,memory::CpuArm9)); // F -> Engine A BG, offset 0x10000
 REQUIRE(bus.write8(0x04000246,0x99,memory::CpuArm9)); // G -> Engine A BG, offset 0x14000
 REQUIRE(bus.write16(0x06000000,0x1111,memory::CpuArm9));
 REQUIRE(bus.write16(0x06010000,0x2222,memory::CpuArm9));
 REQUIRE(bus.write16(0x06014000,0x3333,memory::CpuArm9));
 uint16_t value=0;
 REQUIRE(bus.read16(0x06000000,value,memory::CpuArm9));REQUIRE(value==0x1111);
 REQUIRE(bus.read16(0x06010000,value,memory::CpuArm9));REQUIRE(value==0x2222);
 REQUIRE(bus.read16(0x06014000,value,memory::CpuArm9));REQUIRE(value==0x3333);
 REQUIRE(bus.write8(0x04000244,0x82,memory::CpuArm9)); // E -> Engine A OBJ
 REQUIRE(bus.write8(0x04000245,0x92,memory::CpuArm9)); // F -> Engine A OBJ offset 0x10000
 REQUIRE(bus.write8(0x04000246,0x9A,memory::CpuArm9)); // G -> Engine A OBJ offset 0x14000
 REQUIRE(bus.write16(0x06400000,0xE001,memory::CpuArm9));
 REQUIRE(bus.write16(0x06410000,0xF002,memory::CpuArm9));
 REQUIRE(bus.write16(0x06414000,0x7003,memory::CpuArm9));
 REQUIRE(bus.read16(0x06400000,value,memory::CpuArm9));REQUIRE(value==0xE001);
 REQUIRE(bus.read16(0x06410000,value,memory::CpuArm9));REQUIRE(value==0xF002);
 REQUIRE(bus.read16(0x06414000,value,memory::CpuArm9));REQUIRE(value==0x7003);
 REQUIRE(bus.write8(0x04000248,0x81,memory::CpuArm9)); // H -> Engine B BG offset 0
 REQUIRE(bus.write8(0x04000249,0x81,memory::CpuArm9)); // I -> Engine B BG offset 0x8000
 REQUIRE(bus.write16(0x06200000,0x4444,memory::CpuArm9));
 REQUIRE(bus.write16(0x06208000,0x5555,memory::CpuArm9));
 REQUIRE(bus.read16(0x06200000,value,memory::CpuArm9));REQUIRE(value==0x4444);
 REQUIRE(bus.read16(0x06208000,value,memory::CpuArm9));REQUIRE(value==0x5555);
 REQUIRE(bus.write8(0x04000249,0x82,memory::CpuArm9)); // I -> Engine B OBJ
 REQUIRE(bus.write16(0x06600000,0x6666,memory::CpuArm9));
 REQUIRE(bus.read16(0x06600000,value,memory::CpuArm9));REQUIRE(value==0x6666);
}

TEST_CASE("P6 VRAM banks C and D can be routed into the ARM7 VRAM window") {
 memory::DsMemoryMap map;auto&arm9=map.arm9Bus();auto&arm7=map.arm7Bus();
 REQUIRE(arm9.write8(0x04000242,0x82,memory::CpuArm9)); // C -> ARM7 VRAM offset 0
 REQUIRE(arm9.write8(0x04000243,0x8A,memory::CpuArm9)); // D -> ARM7 VRAM offset 0x20000
 REQUIRE(arm7.write16(0x06000000,0xCAFE,memory::CpuArm7));
 REQUIRE(arm7.write16(0x06020000,0xD00D,memory::CpuArm7));
 uint16_t value=0;
 REQUIRE(arm7.read16(0x06000000,value,memory::CpuArm7));REQUIRE(value==0xCAFE);
 REQUIRE(arm7.read16(0x06020000,value,memory::CpuArm7));REQUIRE(value==0xD00D);
}

TEST_CASE("P9 affine BG and affine OBJ are supported while 2D OBJ mapping remains explicit") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
 REQUIRE(bus.write32(0x04000000,1u|(1u<<16)|(1u<<11),memory::CpuArm9)); // Mode 1 BG3 affine
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<12),memory::CpuArm9)); // OBJ enabled, 2D mapping
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::UnsupportedMode);
 REQUIRE(bus.write8(0x04000241,0x82,memory::CpuArm9)); // B -> Engine A OBJ
 REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<12)|(1u<<4),memory::CpuArm9)); // 1D mapping
 REQUIRE(bus.write16(0x07000000,1u<<8,memory::CpuArm9)); // affine OBJ
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
}

TEST_CASE("P6/P9 VRAMCNT accepts implemented texture mapping and rejects unsupported routes") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000240,0x83,memory::CpuArm9)); // A MST3 texture slot 0
 REQUIRE(bus.write8(0x04000248,0x82,memory::CpuArm9)); // H MST2 Engine B BG extended palette
 REQUIRE_FALSE(bus.write8(0x04000249,0x83,memory::CpuArm9)); // I MST3 unsupported
 uint8_t value=0xFF;
 REQUIRE(bus.read8(0x04000240,value,memory::CpuArm9));REQUIRE(value==0x83);
 REQUIRE(bus.read8(0x04000248,value,memory::CpuArm9));REQUIRE(value==0x82);
 REQUIRE(bus.read8(0x04000249,value,memory::CpuArm9));REQUIRE(value==0);
 REQUIRE(bus.write8(0x04000240,0x03,memory::CpuArm9)); // disabled bank may retain an unselected MST value
}

TEST_CASE("P6 touchscreen SPI IRQ and released-pen ADC values are deterministic") {
 memory::DsMemoryMap map;auto&bus=map.arm7Bus();
 map.setInput(0,0,false,0x345,0xABC);
 REQUIRE(bus.write16(0x040001C0,uint16_t((2u<<8)|(1u<<11)|(1u<<14)|(1u<<15)),memory::CpuArm7));
 REQUIRE(bus.write8(0x040001C2,0xD0,memory::CpuArm7)); // X channel
 uint32_t flags=0;
 REQUIRE(bus.read32(0x04000214,flags,memory::CpuArm7));
 REQUIRE((flags&(1u<<23))!=0);
 uint8_t data=0;
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7));REQUIRE(data==0);
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7));REQUIRE(data==0);
 REQUIRE(bus.write8(0x040001C2,0x90,memory::CpuArm7)); // released Y channel
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7));REQUIRE(data==0x7F);
 REQUIRE(bus.write8(0x040001C2,0,memory::CpuArm7));
 REQUIRE(bus.read8(0x040001C2,data,memory::CpuArm7));REQUIRE(data==0xF8);
 uint16_t ext=0;
 REQUIRE(bus.read16(0x04000136,ext,memory::CpuArm7));
 REQUIRE((ext&(1u<<7))!=0); // pen released
}

TEST_CASE("P6 Engine B BG0 renders independently and honors force blank") {
 memory::DsMemoryMap map;auto&bus=map.arm9Bus();
 REQUIRE(bus.write8(0x04000242,0x84,memory::CpuArm9)); // C -> Engine B BG
 REQUIRE(bus.write32(0x04001000,(1u<<16)|(1u<<8),memory::CpuArm9));
 REQUIRE(bus.write16(0x04001008,1u<<2,memory::CpuArm9));
 REQUIRE(bus.write16(0x05000402,0x7C00,memory::CpuArm9));
 REQUIRE(bus.write16(0x06200000,0,memory::CpuArm9));
 writeSolid4bppTile(bus,0x06204000,1);
 gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.bottomPixels[0]==0xFF0000FFu);
 REQUIRE(frame.pixels[0]==0xFFFFFFFFu); // Engine A remains display-off
 REQUIRE(bus.write32(0x04001000,(1u<<16)|(1u<<8)|(1u<<7),memory::CpuArm9));
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.bottomPixels[0]==0xFFFFFFFFu); // Engine B force blank
}
