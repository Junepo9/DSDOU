#include "arm_decode.h"
namespace dsdou::cpu::interp {
ArmDecoded decodeArm(uint32_t x){
 if(x==0xE1A00000u)return {ArmKind::Nop,x};
 if((x&0x0ffffff0u)==0x012fff10u)return {ArmKind::Bx,x};
 unsigned op=(x>>25)&7;
 if(op==5)return {ArmKind::Branch,x};
 if(op==2||op==3)return {ArmKind::SingleTransfer,x};
 if(op==0&&(x&0x0fc000f0u)==0x00000000u)return {ArmKind::DataProcessing,x};
 if(op==1)return {ArmKind::DataProcessing,x};
 return {ArmKind::Unimplemented,x};
}
}
