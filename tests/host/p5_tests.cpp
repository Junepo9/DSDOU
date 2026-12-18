#include <catch2/catch_test_macros.hpp>
#include "display/display_timing.h"
#include "gpu/software_renderer.h"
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
    REQUIRE(bus.write32(0x04000000, (1u << 16) | (1u << 8), memory::CpuArm9));
    REQUIRE(bus.write16(0x04000008, 1u << 2, memory::CpuArm9)); // BG0 charbase=1, screenbase=0
    REQUIRE(bus.write16(0x05000002, 0x001F, memory::CpuArm9)); // palette entry 1 = red
    REQUIRE(bus.write16(0x06000000, 0, memory::CpuArm9)); // map entry: tile 0, palette 0
    for (unsigned i = 0; i < 32; ++i)
        if ((i & 3u) == 0) REQUIRE(bus.write32(0x06004000 + i, 0x11111111u, memory::CpuArm9)); // 4bpp pixels all index 1

    gpu::SoftwareRenderer renderer;
    gpu::Framebuffer frame;
    REQUIRE(renderer.render(map, frame) == gpu::RenderStatus::Rendered);
    REQUIRE(frame.width == 256);
    REQUIRE(frame.height == 192);
    REQUIRE(frame.pixels.size() == 256u * 192u);
    REQUIRE(frame.pixels[0] == 0xFFFF0000u);
    REQUIRE(frame.pixels[255] == 0xFFFF0000u);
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
    REQUIRE(bus.write32(0x04000000, (1u << 16) | (1u << 8), memory::CpuArm9));
    REQUIRE(bus.write16(0x04000008, 1u << 2, memory::CpuArm9));
    REQUIRE(bus.write16(0x04000010, 1, memory::CpuArm9)); // BG0HOFS = 1
    REQUIRE(bus.write16(0x05000002, 0x001F, memory::CpuArm9));
    REQUIRE(bus.write16(0x05000004, 0x03E0, memory::CpuArm9));
    REQUIRE(bus.write16(0x06000000, 0, memory::CpuArm9));
    for (unsigned y = 0; y < 8; ++y) {
        REQUIRE(bus.write32(0x06004000 + y * 32, 0x11111121u, memory::CpuArm9));
        REQUIRE(bus.write8(0x06004001 + y * 4, 0x11, memory::CpuArm9));
        REQUIRE(bus.write8(0x06004002 + y * 4, 0x11, memory::CpuArm9));
        REQUIRE(bus.write8(0x06004003 + y * 4, 0x11, memory::CpuArm9));
    }
    gpu::SoftwareRenderer renderer;
    gpu::Framebuffer frame;
    REQUIRE(renderer.render(map, frame) == gpu::RenderStatus::Rendered);
    REQUIRE(frame.pixels[0] == 0xFF00FF00u);
    REQUIRE(frame.pixels[1] == 0xFFFF0000u);
}
