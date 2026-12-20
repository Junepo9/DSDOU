#include <catch2/catch_test_macros.hpp>
#include "display/display_timing.h"
#include "gpu/software_renderer.h"
#include "emulator.h"
#include "bios/bios_hle.h"
#include "cpu/arm9/arm9_state.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include "memory/ds_memory_map.h"
#include <array>
#include <cstdint>

using namespace dsdou;

TEST_CASE("P5 DS display timing reaches VBlank at scanline 192") {
    display::DisplayTiming timing;
    unsigned vblankEvents = 0;
    timing.setVBlankCallback([&] { ++vblankEvents; });
    timing.advanceSchedulerTicks(192ull * 355ull * 12ull - 1);
    REQUIRE(timing.scanline() == 191);
    REQUIRE_FALSE(timing.inVBlank());
    REQUIRE(vblankEvents == 0);
    timing.advanceSchedulerTicks(1);
    REQUIRE(timing.scanline() == 192);
    REQUIRE(timing.inVBlank());
    REQUIRE(vblankEvents == 1);
}

TEST_CASE("P5 display timing completes deterministic 263-line frames") {
    display::DisplayTiming timing;
    constexpr uint64_t frameTicks = 263ull * 355ull * 12ull;
    timing.advanceSchedulerTicks(frameTicks * 3);
    REQUIRE(timing.completedFrames() == 3);
    REQUIRE(timing.scanline() == 0);
    REQUIRE(timing.dot() == 0);
    REQUIRE(timing.schedulerTicksIntoFrame() == 0);
}

TEST_CASE("P5 Mode 0 text BG renders a synthetic 4bpp tile and palette") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    REQUIRE(bus.write8(0x04000240, 0x81, memory::CpuArm9));
    REQUIRE(bus.write32(0x04000000, (1u << 16) | (1u << 8), memory::CpuArm9));
    REQUIRE(bus.write16(0x04000008, 1u << 2, memory::CpuArm9));
    REQUIRE(bus.write16(0x05000002, 0x001F, memory::CpuArm9));
    REQUIRE(bus.write16(0x06000000, 0, memory::CpuArm9));
    for (unsigned i = 0; i < 32; i += 4)
        REQUIRE(bus.write32(0x06004000 + i, 0x11111111u, memory::CpuArm9));
    uint32_t dc=0,tile=0;uint16_t cnt=0,pal=0;uint8_t pixel=0;
    REQUIRE(bus.read32(0x04000000,dc,memory::CpuArm9)); REQUIRE(dc==((1u<<16)|(1u<<8)));
    REQUIRE(bus.read16(0x04000008,cnt,memory::CpuArm9)); REQUIRE(cnt==(1u<<2));
    REQUIRE(bus.read16(0x05000002,pal,memory::CpuArm9)); REQUIRE(pal==0x001F);
    REQUIRE(bus.read32(0x06004000,tile,memory::CpuArm9)); REQUIRE(tile==0x11111111u);
    REQUIRE(bus.read8(0x06004000,pixel,memory::CpuArm9)); REQUIRE(pixel==0x11);
    gpu::SoftwareRenderer renderer;
    gpu::Framebuffer frame;
    REQUIRE(renderer.render(map, frame) == gpu::RenderStatus::Rendered);
    REQUIRE(frame.width == 256);
    REQUIRE(frame.height == 192);
    REQUIRE(frame.pixels.size() == 256u * 192u);
    REQUIRE(frame.pixels[0] == 0xFFFF0000u);
    REQUIRE(frame.pixels[255] == 0xFFFF0000u);
    uint64_t hash=1469598103934665603ull;
    for(uint32_t pixelValue:frame.pixels){hash^=pixelValue;hash*=1099511628211ull;}
    REQUIRE(hash==8416123421067445123ull);
    REQUIRE(frame.pixels[256u * 191u + 255] == 0xFFFF0000u);
}

TEST_CASE("P5 force blank produces white output regardless of BG memory") {
    memory::DsMemoryMap map;
    REQUIRE(map.arm9Bus().write32(0x04000000, 1u << 7, memory::CpuArm9));
    gpu::SoftwareRenderer renderer;
    gpu::Framebuffer frame;
    REQUIRE(renderer.render(map, frame) == gpu::RenderStatus::Rendered);
    REQUIRE(frame.pixels.size() == 256u * 192u);
    REQUIRE(frame.pixels.front() == 0xFFFFFFFFu);
    REQUIRE(frame.pixels.back() == 0xFFFFFFFFu);
}

TEST_CASE("P5 renderer scroll registers change the tile sample deterministically") {
    memory::DsMemoryMap map;
    auto& bus = map.arm9Bus();
    REQUIRE(bus.write8(0x04000240, 0x81, memory::CpuArm9));
    REQUIRE(bus.write32(0x04000000, (1u << 16) | (1u << 8), memory::CpuArm9));
    REQUIRE(bus.write16(0x04000008, 1u << 2, memory::CpuArm9));
    REQUIRE(bus.write16(0x04000010, 1, memory::CpuArm9));
    REQUIRE(bus.write16(0x05000002, 0x001F, memory::CpuArm9));
    REQUIRE(bus.write16(0x05000004, 0x03E0, memory::CpuArm9));
    REQUIRE(bus.write16(0x06000000, 0, memory::CpuArm9));
    for (unsigned y = 0; y < 8; ++y)
        REQUIRE(bus.write32(0x06004000 + y * 4, 0x11111121u, memory::CpuArm9));
    gpu::SoftwareRenderer renderer;
    gpu::Framebuffer frame;
    REQUIRE(renderer.render(map, frame) == gpu::RenderStatus::Rendered);
    REQUIRE(frame.pixels[0] == 0xFF00FF00u);
    REQUIRE(frame.pixels[1] == 0xFFFF0000u);
}

TEST_CASE("P5 display VBlank event raises IRQ and enters the ARM9 IRQ vector") {
    memory::DsMemoryMap map;
    auto& bus=map.arm9Bus();
    REQUIRE(bus.write16(0x04000004,1u<<3,memory::CpuArm9)); // DISPSTAT VBlank IRQ enable
    REQUIRE(bus.write32(0x04000208,1,memory::CpuArm9));
    REQUIRE(bus.write32(0x04000210,1,memory::CpuArm9));
    map.displayTiming().advanceSchedulerTicks(192ull*display::DisplayTiming::kSchedulerTicksPerScanline);
    REQUIRE(map.displayTiming().scanline()==192);
    REQUIRE(map.irqController().readIf(interrupts::CpuId::Arm9)==1);
    cpu::Arm9State state;
    state.resetForHomebrew(0x02000000);
    state.cpsr.setFlag(1u<<7,false);
    REQUIRE(map.irqController().dispatchIfUnmasked(interrupts::CpuId::Arm9,state.cpsr.i(),
        [&]{state.enterException(cpu::ExceptionKind::Irq);}));
    REQUIRE(state.currentPc()==0x18);
    REQUIRE(state.cpsr.mode()==cpu::ProcessorMode::Irq);
}

TEST_CASE("P5 VBlankIntrWait remains waiting until the display timing event") {
    memory::DsMemoryMap map;
    auto& bus=map.arm9Bus();
    REQUIRE(bus.write16(0x04000004,1u<<3,memory::CpuArm9));
    std::array<uint32_t,16> regs{};
    REQUIRE(bios::BiosHle::execute(0x05,regs,bus,memory::CpuArm9,map.irqController()).status==bios::HleStatus::Waiting);
    REQUIRE(bios::BiosHle::pollInterruptWait(1,map.irqController(),interrupts::CpuId::Arm9).status==bios::HleStatus::Waiting);
    map.displayTiming().advanceSchedulerTicks(192ull*display::DisplayTiming::kSchedulerTicksPerScanline);
    REQUIRE(bios::BiosHle::pollInterruptWait(1,map.irqController(),interrupts::CpuId::Arm9).status==bios::HleStatus::Handled);
}

TEST_CASE("P5 Emulator starts a validated image and advances both CPUs by one frame") {
    Emulator emulator;
    REQUIRE(emulator.init());
    const auto image=testdata::makeSyntheticHomebrewImage();
    REQUIRE(emulator.startImage(image.data(),image.size()));
    REQUIRE(emulator.isRunning());
    REQUIRE(emulator.runFrame()==1);
    REQUIRE(emulator.debugCompletedFrames()==1);
    REQUIRE(emulator.debugArm9Instructions()>0);
    REQUIRE(emulator.debugArm7Instructions()>0);
    REQUIRE(emulator.debugArm9Pc()!=0);
    REQUIRE(emulator.debugArm7Pc()!=0);
    emulator.stop();
    REQUIRE_FALSE(emulator.isRunning());
    REQUIRE(emulator.runFrame()==0);
}

TEST_CASE("P5 failed image start is transactional for an already running machine") {
    Emulator emulator;
    REQUIRE(emulator.init());
    const auto image=testdata::makeSyntheticHomebrewImage();
    REQUIRE(emulator.startImage(image.data(),image.size()));
    REQUIRE(emulator.runFrame()==1);
    const auto arm9Pc=emulator.debugArm9Pc();
    const uint8_t invalid[]={0,1,2,3};
    REQUIRE_FALSE(emulator.startImage(invalid,sizeof(invalid)));
    REQUIRE(emulator.isRunning());
    REQUIRE(emulator.debugArm9Pc()==arm9Pc);
    REQUIRE(emulator.runFrame()==2);
}

TEST_CASE("P5 repeated emulator instances produce deterministic frame and CPU state") {
    const auto image=testdata::makeSyntheticHomebrewImage();
    Emulator a,b;
    REQUIRE(a.init());REQUIRE(b.init());
    REQUIRE(a.startImage(image.data(),image.size()));
    REQUIRE(b.startImage(image.data(),image.size()));
    for(uint32_t frame=1;frame<=3;++frame){
        REQUIRE(a.runFrame()==frame);
        REQUIRE(b.runFrame()==frame);
    }
    REQUIRE(a.debugArm9Pc()==b.debugArm9Pc());
    REQUIRE(a.debugArm7Pc()==b.debugArm7Pc());
    REQUIRE(a.debugArm9Instructions()==b.debugArm9Instructions());
    REQUIRE(a.debugArm7Instructions()==b.debugArm7Instructions());
    REQUIRE(a.framebuffer().pixels==b.framebuffer().pixels);
}

TEST_CASE("P5 Engine B control registers are mapped separately from Engine A") {
    memory::DsMemoryMap map;
    auto& bus=map.arm9Bus();
    REQUIRE(bus.write32(0x04001000,(1u<<16)|(1u<<8),memory::CpuArm9));
    REQUIRE(bus.write16(0x04001008,1u<<2,memory::CpuArm9));
    uint32_t dispcnt=0;uint16_t bgcnt=0;
    REQUIRE(bus.read32(0x04001000,dispcnt,memory::CpuArm9));
    REQUIRE(bus.read16(0x04001008,bgcnt,memory::CpuArm9));
    REQUIRE(dispcnt==((1u<<16)|(1u<<8)));
    REQUIRE(bgcnt==(1u<<2));
    REQUIRE(bus.write32(0x04000000,0,memory::CpuArm9));
    REQUIRE(bus.read32(0x04000000,dispcnt,memory::CpuArm9));
    REQUIRE(dispcnt==0);
}

TEST_CASE("P5 palette and VRAM ignore byte writes but accept halfword and word writes") {
    memory::DsMemoryMap map;
    auto& bus=map.arm9Bus();
    REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
    REQUIRE_FALSE(bus.write8(0x05000002,0x1F,memory::CpuArm9));
    REQUIRE_FALSE(bus.write8(0x06000000,0x11,memory::CpuArm9));
    REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
    REQUIRE(bus.write32(0x06000000,0x11111111,memory::CpuArm9));
    uint16_t palette=0;uint32_t tile=0;
    REQUIRE(bus.read16(0x05000002,palette,memory::CpuArm9));
    REQUIRE(bus.read32(0x06000000,tile,memory::CpuArm9));
    REQUIRE(palette==0x001F);
    REQUIRE(tile==0x11111111);
}

TEST_CASE("P5 ARM7 DISPSTAT/VCOUNT mirror display timing and route VBlank IRQ") {
    memory::DsMemoryMap map;
    auto& bus=map.arm7Bus();
    REQUIRE(bus.write16(0x04000004,1u<<3,memory::CpuArm7));
    REQUIRE(bus.write32(0x04000208,1,memory::CpuArm7));
    REQUIRE(bus.write32(0x04000210,1,memory::CpuArm7));
    map.displayTiming().advanceSchedulerTicks(192ull*display::DisplayTiming::kSchedulerTicksPerScanline);
    uint16_t vcount=0,dispstat=0;
    REQUIRE(bus.read16(0x04000006,vcount,memory::CpuArm7));
    REQUIRE(bus.read16(0x04000004,dispstat,memory::CpuArm7));
    REQUIRE(vcount==192);
    REQUIRE((dispstat&1u)!=0);
    REQUIRE(map.irqController().readIf(interrupts::CpuId::Arm7)==1);
    cpu::Arm7State state;state.resetForHomebrew(0x03800000);state.cpsr.setFlag(1u<<7,false);
    REQUIRE(map.irqController().dispatchIfUnmasked(interrupts::CpuId::Arm7,state.cpsr.i(),
        [&]{state.enterException(cpu::ExceptionKind::Irq);}));
    REQUIRE(state.currentPc()==0x18);
}

TEST_CASE("P5 synthetic ARM homebrew configures BG0, waits for VBlank, and renders red") {
    Emulator emulator;
    REQUIRE(emulator.init());
    const auto image=testdata::makeSyntheticP5HomebrewImage();
    REQUIRE(emulator.startImage(image.data(),image.size()));
    REQUIRE(emulator.runFrame()==1);
    REQUIRE(emulator.debugCompletedFrames()==1);
    REQUIRE(emulator.debugArm9Mode()==cpu::ProcessorMode::Supervisor);
    REQUIRE((emulator.debugArm9If()&1u)==0);
    REQUIRE(emulator.debugArm9Pc()!=0x18u);
    REQUIRE(emulator.debugArm9Instructions()>0);
    REQUIRE(emulator.debugArm7Instructions()>0);
    REQUIRE(emulator.framebuffer().pixels.size()==256u*192u);
    REQUIRE(emulator.framebuffer().pixels.front()==0xFFFF0000u);
    REQUIRE(emulator.framebuffer().pixels.back()==0xFFFF0000u);
    uint64_t hash=1469598103934665603ull;
    for(uint32_t pixel:emulator.framebuffer().pixels){hash^=pixel;hash*=1099511628211ull;}
    REQUIRE(hash==8416123421067445123ull);
}

TEST_CASE("P5 Mode 0 renderer fetches 8bpp tiles and direct palette indices") {
    memory::DsMemoryMap map;
    auto& bus=map.arm9Bus();
    REQUIRE(bus.write8(0x04000240,0x81,memory::CpuArm9));
    REQUIRE(bus.write32(0x04000000,(1u<<16)|(1u<<8),memory::CpuArm9));
    REQUIRE(bus.write16(0x04000008,(1u<<7)|(1u<<2),memory::CpuArm9));
    REQUIRE(bus.write16(0x05000002,0x001F,memory::CpuArm9));
    REQUIRE(bus.write16(0x05000004,0x03E0,memory::CpuArm9));
    REQUIRE(bus.write16(0x06000000,0,memory::CpuArm9));
    REQUIRE(bus.write32(0x06004000,0x01010102u,memory::CpuArm9));
    for(unsigned i=4;i<64;i+=4)REQUIRE(bus.write32(0x06004000+i,0x01010101u,memory::CpuArm9));
    gpu::SoftwareRenderer renderer;gpu::Framebuffer frame;
    REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
    REQUIRE(frame.pixels[0]==0xFF00FF00u);
    REQUIRE(frame.pixels[1]==0xFFFF0000u);
}

TEST_CASE("P5 DISPSTAT exposes HBlank and the ninth VCOUNT compare bit") {
    memory::DsMemoryMap map;
    auto& bus=map.arm9Bus();
    REQUIRE(bus.write16(0x04000004,0x0080,memory::CpuArm9)); // VCOUNT compare = 256
    map.displayTiming().advanceSchedulerTicks(256ull*display::DisplayTiming::kSchedulerTicksPerScanline);
    uint16_t status=0,count=0;
    REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
    REQUIRE(bus.read16(0x04000006,count,memory::CpuArm9));
    REQUIRE(count==256);
    REQUIRE((status&(1u<<2))!=0);
    map.displayTiming().advanceSchedulerTicks(256ull*display::DisplayTiming::kSchedulerTicksPerDot);
    REQUIRE(bus.read16(0x04000004,status,memory::CpuArm9));
    REQUIRE((status&(1u<<1))!=0);
}
