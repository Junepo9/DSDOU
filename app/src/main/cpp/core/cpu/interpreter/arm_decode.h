#pragma once
#include <cstdint>
namespace dsdou::cpu::interp {
enum class ArmKind{DataProcessing,SingleTransfer,MultipleTransfer,HalfwordTransfer,Multiply,Arm9Special,Branch,Bx,BlxRegister,PsrTransfer,Swap,Coprocessor,Nop,SoftwareInterrupt,Unimplemented};
struct ArmDecoded{ArmKind kind=ArmKind::Unimplemented;uint32_t raw=0;};
ArmDecoded decodeArm(uint32_t instruction);
}
