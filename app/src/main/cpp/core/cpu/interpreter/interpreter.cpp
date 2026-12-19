#include "interpreter.h"
#include "arm_decode.h"
#include "thumb_decode.h"
#include <type_traits>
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
void setAddFlags(Cpsr&s,uint32_t a,uint32_t b,uint32_t v){setNz(s,v);uint64_t wide=uint64_t(a)+b;s.setFlag(1u<<29,(wide>>32)!=0);s.setFlag(1u<<28,((~(a^b)&(a^v))>>31)!=0);}
void setSubFlags(Cpsr&s,uint32_t a,uint32_t b,uint32_t v){setNz(s,v);s.setFlag(1u<<29,a>=b);s.setFlag(1u<<28,(((a^b)&(a^v))>>31)!=0);}
template<class S> StepResult result(S&c,StepStatus s,uint32_t cycles,uint32_t raw){return {s,cycles,c.currentPc(),raw};}
template<class S> StepResult stepThumb(S&c,memory::MemoryBus&bus,memory::AccessKind kind){
 const uint32_t at=c.currentPc();uint16_t op=0;
 if(!bus.fetch16(at,op,kind))return result(c,StepStatus::InvalidAccess,0,0);
 if((op&0xFF00u)==0xDF00u)return result(c,StepStatus::Exception,3,op);
 const auto decoded=decodeThumb(op);if(!decoded.implemented)return result(c,StepStatus::Unimplemented,0,op);
 auto reg=[&](unsigned n)->uint32_t{return n==15?at+4:c.r[n];};
 auto advance=[&](){c.r[15]=at+2;return result(c,StepStatus::Ok,1,op);};
 auto branch=[&](uint32_t target){c.writePc(target);return result(c,StepStatus::Branch,3,op);};
 // Move/compare/add/subtract immediate (001 op Rd,#imm8).
 if((op&0xE000)==0x2000){
  const unsigned code=(op>>11)&3,rd=(op>>8)&7;const uint32_t imm=op&255,a=c.r[rd];uint32_t v=0;
  if(code==0){v=imm;c.r[rd]=v;setNz(c.cpsr,v);}
  else if(code==1){v=a-imm;setSubFlags(c.cpsr,a,imm,v);}
  else if(code==2){v=a+imm;c.r[rd]=v;setAddFlags(c.cpsr,a,imm,v);}
  else{v=a-imm;c.r[rd]=v;setSubFlags(c.cpsr,a,imm,v);}
  return advance();
 }
 // Add/subtract register or 3-bit immediate.
 if((op&0xF800)==0x1800){
  const bool immediate=(op&0x0400)!=0,sub=(op&0x0200)!=0;
  const unsigned rhs=(op>>6)&7,rs=(op>>3)&7,rd=op&7;
  const uint32_t a=c.r[rs],b=immediate?rhs:c.r[rhs],v=sub?a-b:a+b;
  c.r[rd]=v;if(sub)setSubFlags(c.cpsr,a,b,v);else setAddFlags(c.cpsr,a,b,v);return advance();
 }
 // Immediate shifts.
 if((op&0xE000)==0x0000){
  const unsigned kindShift=(op>>11)&3,amount=(op>>6)&31,rs=(op>>3)&7,rd=op&7;
  if(kindShift==3)return result(c,StepStatus::Unimplemented,0,op);
  const uint32_t v=c.r[rs];uint32_t out=v;bool carry=c.cpsr.c();
  if(kindShift==0){if(amount){carry=((v>>(32-amount))&1)!=0;out=v<<amount;}}
  else if(kindShift==1){const unsigned n=amount?amount:32;carry=((v>>(n-1))&1)!=0;out=n==32?0:v>>n;}
  else{const unsigned n=amount?amount:32;carry=((v>>(n-1))&1)!=0;out=n==32?((v&0x80000000)?0xffffffff:0):uint32_t(int32_t(v)>>n);}
  c.r[rd]=out;setNz(c.cpsr,out);c.cpsr.setFlag(1u<<29,carry);return advance();
 }
 // Register ALU subset.
 if((op&0xFC00)==0x4000){
  const unsigned code=(op>>6)&15,rs=(op>>3)&7,rd=op&7;const uint32_t a=c.r[rd],b=c.r[rs];uint32_t v=0;
  switch(code){
   case 0:v=a&b;c.r[rd]=v;setNz(c.cpsr,v);break;
   case 1:v=a^b;c.r[rd]=v;setNz(c.cpsr,v);break;
   case 2:{const unsigned n=b&255;bool carry=c.cpsr.c();if(n&&n<32){carry=((a>>(32-n))&1)!=0;v=a<<n;}else if(n==32){carry=(a&1)!=0;v=0;}else if(n>32){carry=false;v=0;}else v=a;c.r[rd]=v;setNz(c.cpsr,v);c.cpsr.setFlag(1u<<29,carry);break;}
   case 3:{const unsigned n=b&255;bool carry=c.cpsr.c();if(n&&n<32){carry=((a>>(n-1))&1)!=0;v=a>>n;}else if(n==32){carry=(a>>31)!=0;v=0;}else if(n>32){carry=false;v=0;}else v=a;c.r[rd]=v;setNz(c.cpsr,v);c.cpsr.setFlag(1u<<29,carry);break;}
   case 4:{const unsigned n=b&255;bool carry=c.cpsr.c();if(n&&n<32){carry=((a>>(n-1))&1)!=0;v=uint32_t(int32_t(a)>>n);}else if(n>=32){carry=(a>>31)!=0;v=(a&0x80000000)?0xffffffff:0;}else v=a;c.r[rd]=v;setNz(c.cpsr,v);c.cpsr.setFlag(1u<<29,carry);break;}
   case 8:v=a&b;setNz(c.cpsr,v);break;
   case 10:v=a-b;setSubFlags(c.cpsr,a,b,v);break;
   case 12:v=a|b;c.r[rd]=v;setNz(c.cpsr,v);break;
   case 13:v=a*b;c.r[rd]=v;setNz(c.cpsr,v);break;
   case 14:v=a&~b;c.r[rd]=v;setNz(c.cpsr,v);break;
   case 15:v=~b;c.r[rd]=v;setNz(c.cpsr,v);break;
   default:return result(c,StepStatus::Unimplemented,0,op);
  }
  return advance();
 }
 // High-register operations and BX/BLX register.
 if((op&0xFC00)==0x4400){
  const unsigned code=(op>>8)&3,rd=(op&7)|((op>>4)&8),rs=((op>>3)&15);
  const uint32_t a=reg(rd),b=reg(rs);
  if(code==3){
   const bool link=(op&0x0080)!=0;
   if(link){
    if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,op);
    c.r[14]=(at+3u);
   }
   c.setThumbMode((b&1u)!=0);c.writePc(b);return result(c,StepStatus::Branch,3,op);
  }
  if(code==0){const uint32_t v=a+b;if(rd==15)return branch(v);c.r[rd]=v;}
  else if(code==1){const uint32_t v=a-b;setSubFlags(c.cpsr,a,b,v);}
  else if(code==2){if(rd==15)return branch(b);c.r[rd]=b;}
  return advance();
 }
 // Register-offset memory transfers.
 if((op&0xF000)==0x5000){
  const unsigned code=(op>>9)&7,rm=(op>>6)&7,rn=(op>>3)&7,rd=op&7;const uint32_t a=c.r[rn]+c.r[rm];uint32_t v=0;bool ok=false;
  switch(code){
   case 0:ok=bus.write32(a,c.r[rd],kind);break;
   case 1:ok=bus.write16(a,uint16_t(c.r[rd]),kind);break;
   case 2:ok=bus.write8(a,uint8_t(c.r[rd]),kind);break;
   case 3:{int8_t x=0;ok=bus.readS8(a,x,kind);v=uint32_t(int32_t(x));break;}
   case 4:ok=bus.read32(a,v,kind);break;
   case 5:{uint16_t x=0;ok=bus.read16(a,x,kind);v=x;break;}
   case 6:{uint8_t x=0;ok=bus.read8(a,x,kind);v=x;break;}
   case 7:{int16_t x=0;ok=bus.readS16(a,x,kind);v=uint32_t(int32_t(x));break;}
  }
  if(!ok)return result(c,StepStatus::InvalidAccess,0,op);
  if(code>=3)c.r[rd]=v;return advance();
 }
 // Immediate word/byte transfers.
 if((op&0xE000)==0x6000){
  const bool byte=(op&0x1000)!=0,load=(op&0x0800)!=0;const uint32_t imm=(op>>6)&31;
  const unsigned rn=(op>>3)&7,rd=op&7;const uint32_t a=c.r[rn]+(byte?imm:imm*4);uint32_t v=0;bool ok;
  if(load){if(byte){uint8_t x=0;ok=bus.read8(a,x,kind);v=x;}else ok=bus.read32(a,v,kind);}
  else ok=byte?bus.write8(a,uint8_t(c.r[rd]),kind):bus.write32(a,c.r[rd],kind);
  if(!ok)return result(c,StepStatus::InvalidAccess,0,op);if(load)c.r[rd]=v;return advance();
 }
 // Halfword transfers.
 if((op&0xF000)==0x8000){
  const bool load=(op&0x0800)!=0;const uint32_t a=c.r[(op>>3)&7]+(((op>>6)&31)*2);const unsigned rd=op&7;uint16_t v=0;
  const bool ok=load?bus.read16(a,v,kind):bus.write16(a,uint16_t(c.r[rd]),kind);
  if(!ok)return result(c,StepStatus::InvalidAccess,0,op);if(load)c.r[rd]=v;return advance();
 }
 // SP-relative transfers and PC-relative LDR.
 if((op&0xF000)==0x9000){
  const bool load=(op&0x0800)!=0;const unsigned rd=(op>>8)&7;const uint32_t a=c.r[13]+((op&255)*4);uint32_t v=0;
  const bool ok=load?bus.read32(a,v,kind):bus.write32(a,c.r[rd],kind);
  if(!ok)return result(c,StepStatus::InvalidAccess,0,op);if(load)c.r[rd]=v;return advance();
 }
 if((op&0xF800)==0x4800){
  const unsigned rd=(op>>8)&7;const uint32_t a=((at+4)&~3u)+((op&255)*4);uint32_t v=0;
  if(!bus.read32(a,v,kind))return result(c,StepStatus::InvalidAccess,0,op);c.r[rd]=v;return advance();
 }
 // Conditional branch.
 if((op&0xF000)==0xD000){
  const unsigned cond=(op>>8)&15;const int32_t disp=int32_t(int8_t(op&255))*2;
  if(condition(cond,c.cpsr))return branch(at+4+uint32_t(disp));return advance();
 }
 if((op&0xF800)==0xE000){
  int32_t imm=op&0x7ff;if(imm&0x400)imm-=0x800;const int32_t disp=imm*2;return branch(at+4+uint32_t(disp));
 }
 return result(c,StepStatus::Unimplemented,0,op);
}
template<class S> StepResult executeDataProcessing(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t at,uint32_t raw){
 const unsigned op=(raw>>21)&15,rn=(raw>>16)&15,rd=(raw>>12)&15;const uint32_t a=rn==15?at+8:c.r[rn],b=operand2(raw,c.r);uint32_t v=0;bool writes=true,logical=false,carry=c.cpsr.c(),overflow=c.cpsr.v();
 switch(op){case 0:v=a&b;logical=true;break;case 1:v=a^b;logical=true;break;case 2:v=a-b;carry=a>=b;overflow=((a^b)&(a^v))>>31;break;case 3:v=b-a;carry=b>=a;overflow=((b^a)&(b^v))>>31;break;case 4:{uint64_t wide=uint64_t(a)+b;v=uint32_t(wide);carry=(wide>>32)!=0;overflow=(~(a^b)&(a^v))>>31;break;}case 8:v=a&b;writes=false;logical=true;break;case 10:v=a-b;writes=false;carry=a>=b;overflow=((a^b)&(a^v))>>31;break;case 12:v=a|b;logical=true;break;case 13:v=b;logical=true;break;case 14:v=a&~b;logical=true;break;case 15:v=~b;logical=true;break;default:return result(c,StepStatus::Unimplemented,0,raw);}
 const bool setFlags=(raw&(1u<<20))!=0;if(writes&&rd==15&&setFlags)return result(c,StepStatus::Unimplemented,0,raw);
 if(writes){if(rd==15){c.writePc(v);return result(c,StepStatus::Branch,3,raw);}c.r[rd]=v;}
 if(setFlags){setNz(c.cpsr,v);if(!logical){c.cpsr.setFlag(1u<<29,carry);c.cpsr.setFlag(1u<<28,overflow);}}
 c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
}
template<class S> StepResult executeTransfer(S&c,memory::MemoryBus&bus,memory::AccessKind kind,uint32_t at,uint32_t raw){
 const bool load=raw&(1u<<20),byte=raw&(1u<<22),up=raw&(1u<<23),pre=raw&(1u<<24);const unsigned rn=(raw>>16)&15,rd=(raw>>12)&15;
 const uint32_t base=rn==15?at+8:c.r[rn],off=raw&0xfff,address=pre?(up?base+off:base-off):base;uint32_t value=0;bool ok=false;
 if(load){if(byte){uint8_t v=0;ok=bus.read8(address,v,kind);value=v;}else ok=bus.read32(address,value,kind);if(!ok)return result(c,StepStatus::InvalidAccess,0,raw);if(rd==15)c.writePc(value);else c.r[rd]=value;}
 else{value=rd==15?at+12:c.r[rd];ok=byte?bus.write8(address,uint8_t(value),kind):bus.write32(address,value,kind);if(!ok)return result(c,StepStatus::InvalidAccess,0,raw);}
 if((!pre||(raw&(1u<<21)))&&rn!=15)c.r[rn]=up?base+off:base-off;
 if(load&&rd==15)return result(c,StepStatus::Branch,3,raw);c.r[15]=at+4;return result(c,StepStatus::Ok,2,raw);
}
template<class S> StepResult executeBranch(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t at,uint32_t raw){const int32_t d=int32_t(raw<<8)>>6;const uint32_t target=at+8+uint32_t(d);if(raw&(1u<<24))c.r[14]=at+4;c.writePc(target);return result(c,StepStatus::Branch,3,raw);}
template<class S> StepResult executeBx(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t,uint32_t raw){const uint32_t t=c.r[raw&15];c.setThumbMode((t&1)!=0);c.writePc(t);return result(c,StepStatus::Branch,3,raw);}
template<class S> StepResult executeOne(S&c,memory::MemoryBus&bus,memory::AccessKind kind){
 const uint32_t at=c.currentPc();if(c.cpsr.t())return stepThumb(c,bus,kind);uint32_t raw=0;
 if(!bus.fetch32(at,raw,kind))return result(c,StepStatus::InvalidAccess,0,raw);const auto d=decodeArm(raw);
 if(!condition(raw>>28,c.cpsr)){c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);}
 switch(d.kind){case ArmKind::SoftwareInterrupt:return result(c,StepStatus::Exception,3,raw);case ArmKind::Nop:c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);case ArmKind::Bx:return executeBx(c,bus,kind,at,raw);case ArmKind::Branch:return executeBranch(c,bus,kind,at,raw);case ArmKind::SingleTransfer:return executeTransfer(c,bus,kind,at,raw);case ArmKind::DataProcessing:return executeDataProcessing(c,bus,kind,at,raw);default:return result(c,StepStatus::Unimplemented,0,raw);}
}
}
StepResult stepArm(Arm9State&c,memory::MemoryBus&b,memory::AccessKind k){return executeOne(c,b,k);}
StepResult stepArm(Arm7State&c,memory::MemoryBus&b,memory::AccessKind k){return executeOne(c,b,k);}
}
