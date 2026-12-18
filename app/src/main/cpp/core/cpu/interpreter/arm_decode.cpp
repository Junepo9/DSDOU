#include "arm_decode.h"
namespace dsdou::cpu::interp {
ArmDecoded decodeArm(uint32_t x) {
    if ((x & 0x0F000000u) == 0x0F000000u) return {ArmKind::SoftwareInterrupt, x};
    if (x == 0xE1A00000u) return {ArmKind::Nop, x};
    // BX register (ARMv4T).
    if ((x & 0x0FFFFFF0u) == 0x012FFF10u) return {ArmKind::Bx, x};
    // Branch / branch-with-link.
    if (((x >> 25) & 7u) == 5u) return {ArmKind::Branch, x};
    // Single data transfer, immediate offset only in this milestone.
    if (((x >> 26) & 3u) == 1u && (x & (1u << 25)) == 0) return {ArmKind::SingleTransfer, x};
    // Data-processing class. Exclude multiply encodings; unsupported operations
    // inside this class are rejected by the executor with the raw opcode intact.
    if ((x & 0x0C000000u) == 0 && (x & 0x0FC000F0u) != 0x00000090u)
        return {ArmKind::DataProcessing, x};
    return {ArmKind::Unimplemented, x};
}
}
