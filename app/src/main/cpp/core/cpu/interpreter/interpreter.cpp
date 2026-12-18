#include "interpreter.h"
#include "arm_decode.h"
namespace dsdou::cpu::interp {
namespace {
bool condition(uint32_t c,const Cpsr&s){
 const bool n=s.n(),z=s.z(),v=s.v(),carry=s.c();
 switch(c){case 0:return z;case 1:return !z;case 2:return carry;case 3:return !carry;case 4:return n;case 5:return !n;case 6:return v;case 7:return !v;case 8:return carry&&!z;case 9:return !carry||z;case 10:return n==v;case 11:return n!=v;case 12:return !z&&(n==v);case 13:return z||(n!=v);case 14:return true;default:return false;}
}
uint32_t ror(uint32_t x,unsigned n){n&=31;return n?(x>>n)|(x<<(32-n)):x;}
uint32_t operand2(uint32_t x,const std::array<uint32_t,16>&r){
 if(x&(1u<<25))return ror(x&255u,((x>>8)&15)*2);
 unsigned rm=x&15;uint32_t v=rm==15?r[15]+8:r[rm];unsigned type=(x>>5)&3,amount=(x>>7)&31;
 if(x&(1u<<4))amount=r[(x>>8)&15]&255;
 switch(type){case 0:return amount>=32?0:v<<amount;case 1:return amount>=32?0:v>>amount;case 2:return amount>=32?((v&0x80000000)?0xffffffff:0):uint32_t(int32_t(v)>>amount);default:return ror(v,amount?amount:1);}
}
void setNz(Cpsr&s,uint32_t v){s.setFlag(1u<<31,(v>>31)!=0);s.setFlag(1u<<30,v==0);}
template<class S> StepResult result(S&c,StepStatus s,uint32_t cycles,uint32_t raw){return {s,cycles,c.currentPc(),raw};}
template<class S> StepResult executeDataProcessing(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t at,uint32_t raw){
 const unsigned op=(raw>>21)&15,rn=(raw>>16)&15,rd=(raw>>12)&15;
 const uint32_t a=rn==15?at+8:c.r[rn],b=operand2(raw,c.r);uint32_t v=0;bool writes=true,logical=false,carry=c.cpsr.c(),overflow=c.cpsr.v();
 switch(op){
 case 0:v=a&b;logical=true;break;case 1:v=a^b;logical=true;break;
 case 2:v=a-b;carry=a>=b;overflow=((a^b)&(a^v))>>31;break;
 case 3:v=b-a;carry=b>=a;overflow=((b^a)&(b^v))>>31;break;
 case 4:{uint64_t wide=uint64_t(a)+b;v=uint32_t(wide);carry=(wide>>32)!=0;overflow=(~(a^b)&(a^v))>>31;break;}
 case 8:v=a&b;writes=false;logical=true;break;
 case 10:v=a-b;writes=false;carry=a>=b;overflow=((a^b)&(a^v))>>31;break;
 case 12:v=a|b;logical=true;break;case 13:v=b;logical=true;break;case 14:v=a&~b;logical=true;break;case 15:v=~b;logical=true;break;
 default:return result(c,StepStatus::Unimplemented,0,raw);
 }
 const bool setFlags=(raw&(1u<<20))!=0;
 if(writes&&rd==15&&setFlags)return result(c,StepStatus::Unimplemented,0,raw); // SPSR exception-return semantics are not in P1.
 if(writes){if(rd==15){c.writePc(v);return result(c,StepStatus::Branch,3,raw);}c.r[rd]=v;}
 if(setFlags){setNz(c.cpsr,v);if(!logical){c.cpsr.setFlag(1u<<29,carry);c.cpsr.setFlag(1u<<28,overflow);}}
 c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
}
template<class S> StepResult executeTransfer(S&c,memory::MemoryBus&bus,memory::AccessKind kind,uint32_t at,uint32_t raw){
 const bool load=raw&(1u<<20),byte=raw&(1u<<22),up=raw&(1u<<23),pre=raw&(1u<<24);
 const unsigned rn=(raw>>16)&15,rd=(raw>>12)&15;const uint32_t base=rn==15?at+8:c.r[rn],off=raw&0xfff;
 const uint32_t address=pre?(up?base+off:base-off):base;uint32_t value=0;bool ok=false;
 if(load){if(byte){uint8_t v=0;ok=bus.read8(address,v,kind);value=v;}else ok=bus.read32(address,value,kind);
  if(!ok)return result(c,StepStatus::InvalidAccess,0,raw);
  if(rd==15)c.writePc(value);else c.r[rd]=value;
 }else{value=rd==15?at+12:c.r[rd];ok=byte?bus.write8(address,uint8_t(value),kind):bus.write32(address,value,kind);if(!ok)return result(c,StepStatus::InvalidAccess,0,raw);}
 if((!pre||(raw&(1u<<21)))&&rn!=15)c.r[rn]=up?base+off:base-off;
 if(load&&rd==15)return result(c,StepStatus::Branch,3,raw);
 c.r[15]=at+4;return result(c,StepStatus::Ok,2,raw);
}
template<class S> StepResult executeBranch(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t at,uint32_t raw){
 const int32_t displacement=int32_t(raw<<8)>>6;const uint32_t target=at+8+uint32_t(displacement);
 if(raw&(1u<<24))c.r[14]=at+4;c.writePc(target);return result(c,StepStatus::Branch,3,raw);
}
template<class S> StepResult executeBx(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t,uint32_t raw){
 const uint32_t target=c.r[raw&15];c.setThumbMode((target&1u)!=0);c.writePc(target);return result(c,StepStatus::Branch,3,raw);
}
template<class S> StepResult executeOne(S&c,memory::MemoryBus&bus,memory::AccessKind kind){
 const uint32_t at=c.currentPc();uint32_t raw=0;
 if(c.cpsr.t())return result(c,StepStatus::Unimplemented,0,raw);
 if(!bus.fetch32(at,raw,kind))return result(c,StepStatus::InvalidAccess,0,raw);
 const ArmDecoded decoded=decodeArm(raw);
 if(!condition(raw>>28,c.cpsr)){c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);}
 switch(decoded.kind){
 case ArmKind::Nop:c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
 case ArmKind::Bx:return executeBx(c,bus,kind,at,raw);
 case ArmKind::Branch:return executeBranch(c,bus,kind,at,raw);
 case ArmKind::SingleTransfer:return executeTransfer(c,bus,kind,at,raw);
 case ArmKind::DataProcessing:return executeDataProcessing(c,bus,kind,at,raw);
 default:return result(c,StepStatus::Unimplemented,0,raw);
 }
}
}
StepResult stepArm(Arm9State&c,memory::MemoryBus&b,memory::AccessKind k){return executeOne(c,b,k);}
StepResult stepArm(Arm7State&c,memory::MemoryBus&b,memory::AccessKind k){return executeOne(c,b,k);}
}
