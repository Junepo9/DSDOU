#pragma once
#include <cstdint>
#include <vector>
namespace dsdou::memory { class DsMemoryMap; }
namespace dsdou::gpu {
struct Framebuffer {
 static constexpr uint32_t kWidth=256,kHeight=192;
 uint32_t width=kWidth,height=kHeight;
 std::vector<uint32_t> pixels=std::vector<uint32_t>(kWidth*kHeight,0xFF000000u);
 std::vector<uint32_t> bottomPixels=std::vector<uint32_t>(kWidth*kHeight,0xFFFFFFFFu);
};
enum class RenderStatus:uint8_t { Rendered,UnsupportedMode,InvalidMemory };
class SoftwareRenderer {
public:
 RenderStatus render(const memory::DsMemoryMap&,Framebuffer&)const;
};
}
