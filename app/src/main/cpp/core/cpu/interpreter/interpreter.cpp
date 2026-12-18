#include "interpreter.h"
#include "arm_decode.h"
namespace dsdou::cpu::interp {
namespace {
bool condition(uint32_t c,const Cpsr&s){bool n=s.n(),z=s.z(),v=s.v(),carry=s.c();switch(c){case 0:return z;case 1:return !z;case 2:return carry;case 3:return !carry;case 4:return n;case 5:return !n;case 6:return v;case 7:return !v;case 8:return carry&&!z;case 9:return !carry||z;case 10:return n==v;case 11:return n!=v;case 12:return !z&&(n==v);case 13:return z||(n!=v);case 14:return true;default:return false;}}
uint32_t ror(uint32_t x,unsigned n){n&=31;return n?(x>>n)|(x<<(32-n)):x;}
uint32_t operand2(uint32_t x,const std::array<uint32_t,16>&r){if(x&(1u<<25))return ror(x&255u,((x>>8)&15)*2);unsigned rm=x&15;uint32_t v=rm==15? r[15]+8:r[rm];unsigned type=(x>>5)&3,amount=(x>>7)&31;if(x&(1u<<4))amount=r[(x>>8)&15]&255;switch(type){case 0:return amount>=32?0:v<<amount;case 1:return amount>=32?0:v>>amount;case 2:return amount>=32?((v&0x80000000)?0xffffffff:0):uint32_t(int32_t(v)>>amount);default:return ror(v,amount?amount:1);}}
void flags(Cpsr&s,uint32_t v,bool carry=false,bool overflow=false){s.setFlag(1u<<31,v>>31);s.setFlag(1u<<30,v==0);s.setFlag(1u<<29,carry);s.setFlag(1u<<28,overflow);}
template<class S> StepResult execute(S&c,memory::MemoryBus&bus,memory::AccessKind kind){
 uint32_t at=c.currentPc(),raw=0;auto fail=[&](StepStatus st){return StepResult{st,0,c.currentPc(),raw};};
 if(c.cpsr.t())return fail(StepStatus::Unimplemented);
 if(!bus.fetch32(at,raw,kind))return fail(StepStatus::InvalidAccess);
 auto d=decodeArm(raw);uint32_t next=at+4;
 if(!condition(raw>>28,c.cpsr)){c.r[15]=next;return {StepStatus::Ok,1,next,raw};}
 if(d.kind==ArmKind::Nop){c.r[15]=next;return {StepStatus::Ok,1,next,raw};}
 if(d.kind==ArmKind::Bx){uint32_t target=c.r[raw&15];c.setThumbMode(target&1);c.writePc(target);return {StepStatus::Branch,3,c.currentPc(),raw};}
 if(d.kind==ArmKind::Branch){int32_t off=int32_t(raw<<8)>>6;uint32_t target=at+8+uint32_t(off);if(raw&(1u<<24))c.r[14]=at+4;c.writePc(target);return {StepStatus::Branch,3,c.currentPc(),raw};}
 if(d.kind==ArmKind::SingleTransfer){
  bool load=raw&(1u<<20),byte=raw&(1u<<22),up=raw&(1u<<23),pre=raw&(1u<<24);unsigned rn=(raw>>16)&15,rd=(raw>>12)&15;uint32_t base=rn==15?at+8:c.r[rn],off=raw&0xfff,addr=pre?(up?base+off:base-off):base;uint32_t val=0;bool ok;
  if(load){if(byte){uint8_t b;ok=bus.read8(addr,b,kind);val=b;}else ok=bus.read32(addr,val,kind);if(!ok)return fail(StepStatus::InvalidAccess);if(rd==15)c.writePc(val);else c.r[rd]=val;}
  else {val=rd==15?at+12:c.r[rd];ok=byte?bus.write8(addr,uint8_t(val),kind):bus.write32(addr,val,kind);if(!ok)return fail(StepStatus::InvalidAccess);}
  if(!pre|| (raw&(1u<<21)))c.r[rn]=up?base+off:base-off;
  if(load&&rd==15)return {StepStatus::Branch,3,c.currentPc(),raw};
  c.r[15]=next;return {StepStatus::Ok,2,next,raw};
 }
 if(d.kind==ArmKind::DataProcessing){
  unsigned opcode=(raw>>21)&15,rn=(raw>>16)&15,rd=(raw>>12)&15;uint32_t a=rn==15?at+8:c.r[rn],b=operand2(raw,c.r),v=0;bool write=true,logical=false;
  switch(opcode){case 0:v=a&b;logical=true;break;case 1:v=a^b;logical=true;break;case 2:v=a-b;break;case 3:v=b-a;break;case 4:v=a+b;break;case 8:v=a&b;write=false;logical=true;break;case 10:v=a-b;write=false;break;case 12:v=a|b;logical=true;break;case 14:v=a&~b;logical=true;break;case 13:v=~b;logical=true;break;default:return fail(StepStatus::Unimplemented);}
  if(write){if(rd==15){c.writePc(v);return {StepStatus::Branch,3,c.currentPc(),raw};}c.r[rd]=v;}
  if(raw&(1u<<20)){bool carry=logical?c.cpsr.c():(opcode==4?a>v:opcode==2?a>=b:opcode==3?b>=a:c.cpsr.c());bool ov=logical?c.cpsr.v():(opcode==4?((~(a^b)&(a^v))>>31):opcode==2?(((a^b)&(a^v))>>31):false);flags(c.cpsr,v,carry,ov);}
  c.r[15]=next;return {StepStatus::Ok,1,next,raw};
 }
 return fail(StepStatus::Unimplemented);
}
}
StepResult stepArm(Arm9State&c,memory::MemoryBus&b,memory::AccessKind k){return execute(c,b,k);}
StepResult stepArm(Arm7State&c,memory::MemoryBus&b,memory::AccessKind k){return execute(c,b,k);}
}
