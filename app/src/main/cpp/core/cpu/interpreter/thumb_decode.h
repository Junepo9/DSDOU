#pragma once
#include <cstdint>
namespace dsdou::cpu::interp {
struct ThumbDecoded{uint16_t raw;bool implemented=false;};
ThumbDecoded decodeThumb(uint16_t instruction);
}
