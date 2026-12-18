#include "thumb_decode.h"
namespace dsdou::cpu::interp {
// Thumb decoding is intentionally deferred; all Thumb instructions report unimplemented in P1.
ThumbDecoded decodeThumb(uint16_t x){return {x,false};}
}
