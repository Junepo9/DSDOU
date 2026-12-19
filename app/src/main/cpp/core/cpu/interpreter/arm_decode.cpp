#include "arm_decode.h"
namespace dsdou::cpu::interp {
ArmDecoded decodeArm(uint32_t x) {
    if ((x & 0x0F000000u) == 0x0F000000u) return {ArmKind::SoftwareInterrupt, x};
    if (x == 0xE1A00000u) return {ArmKind::Nop, x};
    if ((x & 0x0FFFFFF0u) == 0x012FFF30u) return {ArmKind::BlxRegister,x};
    if ((x & 0x0FFFFFF0u) == 0x012FFF10u) return {ArmKind::Bx, x};
    if ((x & 0x0FB00FF0u) == 0x01000090u) return {ArmKind::Swap,x};
    if ((x & 0x0FC000F0u) == 0x00000090u ||
        (x & 0x0F8000F0u) == 0x00800090u) return {ArmKind::Multiply,x};
    if ((x & 0x0E000090u) == 0x00000090u && ((x>>5)&3u)!=0)
        return {ArmKind::HalfwordTransfer,x};
    if ((x & 0x0FFF0FF0u) == 0x016F0F10u ||
        (x & 0x0F9000F0u) == 0x01000050u) return {ArmKind::Arm9Special,x};
    if ((x & 0x0F100090u) == 0x01000080u) return {ArmKind::Multiply,x};
    if ((x & 0x0FBF0FFFu) == 0x010F0000u ||
        (x & 0x0DB0FFF0u) == 0x0120F000u ||
        (x & 0x0DB0F000u) == 0x0320F000u) return {ArmKind::PsrTransfer,x};
    if ((x & 0x0F000010u) == 0x0E000010u && ((x>>8)&15u)==15u)
        return {ArmKind::Coprocessor,x};
    if (((x >> 25) & 7u) == 5u) return {ArmKind::Branch, x};
    if ((x & 0x0E000000u) == 0x08000000u) return {ArmKind::MultipleTransfer,x};
    if (((x >> 26) & 3u) == 1u)
        return {ArmKind::SingleTransfer, x};
    if ((x & 0x0C000000u) == 0 && (x & 0x0FC000F0u) != 0x00000090u)
        return {ArmKind::DataProcessing, x};
    return {ArmKind::Unimplemented, x};
}
}
