#pragma once
#include <cstdint>
namespace dsdou::cpu::interp {
enum class ArmKind{DataProcessing,SingleTransfer,Branch,Bx,Nop,Unimplemented};
struct ArmDecoded{ArmKind kind=ArmKind::Unimplemented;uint32_t raw=0;};
ArmDecoded decodeArm(uint32_t instruction);
}
