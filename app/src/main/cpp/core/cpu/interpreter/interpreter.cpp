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
uint32_t operand2(uint32_t x,const std::array<uint32_t,16>&r,bool&carry,bool carryIn){
 if(x&(1u<<25)){
  const unsigned rotate=((x>>8)&15u)*2u;const uint32_t value=ror(x&255u,rotate);
  carry=rotate?((value>>31)!=0):carryIn;return value;
 }
 const bool byRegister=(x&(1u<<4))!=0;
 const unsigned rm=x&15u,type=(x>>5)&3u;
 uint32_t value=rm==15?r[15]+(byRegister?12u:8u):r[rm];
 unsigned amount=byRegister?(r[(x>>8)&15u]&255u):((x>>7)&31u);
 if(byRegister&&(x&(1u<<7)))return value;
 if(!byRegister&&(type==1||type==2)&&amount==0)amount=32;
 if(!byRegister&&type==3&&amount==0){carry=(value&1u)!=0;return (uint32_t(carryIn)<<31)|(value>>1);}
 if(amount==0)return value;
 switch(type){
 case 0:
  if(amount<32){carry=((value>>(32-amount))&1u)!=0;return value<<amount;}
  if(amount==32){carry=(value&1u)!=0;return 0;}
  carry=false;return 0;
 case 1:
  if(amount<32){carry=((value>>(amount-1))&1u)!=0;return value>>amount;}
  if(amount==32){carry=(value>>31)!=0;return 0;}
  carry=false;return 0;
 case 2:
  if(amount<32){carry=((value>>(amount-1))&1u)!=0;return uint32_t(int32_t(value)>>amount);}
  carry=(value>>31)!=0;return carry?0xFFFFFFFFu:0u;
 default:
  amount&=31u;
  if(amount==0){carry=(value>>31)!=0;return value;}
  value=ror(value,amount);carry=(value>>31)!=0;return value;
 }
}
void setNz(Cpsr&s,uint32_t v){s.setFlag(1u<<31,(v>>31)!=0);s.setFlag(1u<<30,v==0);}
void setAddFlags(Cpsr&s,uint32_t a,uint32_t b,uint32_t v){setNz(s,v);uint64_t wide=uint64_t(a)+b;s.setFlag(1u<<29,(wide>>32)!=0);s.setFlag(1u<<28,((~(a^b)&(a^v))>>31)!=0);}
void setSubFlags(Cpsr&s,uint32_t a,uint32_t b,uint32_t v){setNz(s,v);s.setFlag(1u<<29,a>=b);s.setFlag(1u<<28,(((a^b)&(a^v))>>31)!=0);}
template<class S> StepResult result(S&c,StepStatus s,uint32_t cycles,uint32_t raw){return {s,cycles,c.currentPc(),raw};}
template<class S> StepResult takeAbort(S&c,memory::MemoryBus&bus,ExceptionKind kind,uint32_t raw){
 const uint32_t originPc=c.currentPc();const uint32_t originCpsr=c.getCpsr();const uint32_t originSp=c.r[13];const auto fault=bus.lastFault();
 c.enterException(kind);
 StepResult step{StepStatus::Abort,3,c.currentPc(),raw};
 step.abortOriginPc=originPc;step.originCpsr=originCpsr;step.originSp=originSp;step.faultAddress=fault.address;step.accessType=fault.type;step.busError=fault.error;step.hasBusFault=fault.valid;step.faultWidth=fault.width;
 return step;
}
template<class S> StepResult stepThumb(S&c,memory::MemoryBus&bus,memory::AccessKind kind){
 const uint32_t at=c.currentPc();uint16_t op=0;
 if(!bus.fetch16(at,op,kind))return takeAbort(c,bus,ExceptionKind::PrefetchAbort,0);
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
   case 5:{const uint32_t ci=c.cpsr.c()?1u:0u;const uint64_t wide=uint64_t(a)+b+ci;v=uint32_t(wide);const int64_t signedWide=int64_t(int32_t(a))+int64_t(int32_t(b))+ci;c.r[rd]=v;setNz(c.cpsr,v);c.cpsr.setFlag(1u<<29,(wide>>32)!=0);c.cpsr.setFlag(1u<<28,signedWide>INT32_MAX||signedWide<INT32_MIN);break;}
   case 6:{const uint32_t borrow=c.cpsr.c()?0u:1u;const uint64_t sub=uint64_t(b)+borrow;v=a-uint32_t(sub);const int64_t signedWide=int64_t(int32_t(a))-int64_t(int32_t(b))-borrow;c.r[rd]=v;setNz(c.cpsr,v);c.cpsr.setFlag(1u<<29,uint64_t(a)>=sub);c.cpsr.setFlag(1u<<28,signedWide>INT32_MAX||signedWide<INT32_MIN);break;}
   case 7:{const unsigned n=b&255u;if(n==0){v=a;}else{const unsigned amount=n&31u;v=amount?ror(a,amount):a;c.cpsr.setFlag(1u<<29,(v>>31)!=0);}c.r[rd]=v;setNz(c.cpsr,v);break;}
   case 8:v=a&b;setNz(c.cpsr,v);break;
   case 9:v=0u-b;c.r[rd]=v;setSubFlags(c.cpsr,0u,b,v);break;
   case 10:v=a-b;setSubFlags(c.cpsr,a,b,v);break;
   case 11:v=a+b;setAddFlags(c.cpsr,a,b,v);break;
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
  if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,op);
  if(code>=3)c.r[rd]=v;return advance();
 }
 // Immediate word/byte transfers.
 if((op&0xE000)==0x6000){
  const bool byte=(op&0x1000)!=0,load=(op&0x0800)!=0;const uint32_t imm=(op>>6)&31;
  const unsigned rn=(op>>3)&7,rd=op&7;const uint32_t a=c.r[rn]+(byte?imm:imm*4);uint32_t v=0;bool ok;
  if(load){if(byte){uint8_t x=0;ok=bus.read8(a,x,kind);v=x;}else ok=bus.read32(a,v,kind);}
  else ok=byte?bus.write8(a,uint8_t(c.r[rd]),kind):bus.write32(a,c.r[rd],kind);
  if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,op);if(load)c.r[rd]=v;return advance();
 }
 // Halfword transfers.
 if((op&0xF000)==0x8000){
  const bool load=(op&0x0800)!=0;const uint32_t a=c.r[(op>>3)&7]+(((op>>6)&31)*2);const unsigned rd=op&7;uint16_t v=0;
  const bool ok=load?bus.read16(a,v,kind):bus.write16(a,uint16_t(c.r[rd]),kind);
  if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,op);if(load)c.r[rd]=v;return advance();
 }
 // SP-relative transfers and PC-relative LDR.
 if((op&0xF000)==0x9000){
  const bool load=(op&0x0800)!=0;const unsigned rd=(op>>8)&7;const uint32_t a=c.r[13]+((op&255)*4);uint32_t v=0;
  const bool ok=load?bus.read32(a,v,kind):bus.write32(a,c.r[rd],kind);
  if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,op);if(load)c.r[rd]=v;return advance();
 }
 if((op&0xF800)==0x4800){
  const unsigned rd=(op>>8)&7;const uint32_t a=((at+4)&~3u)+((op&255)*4);uint32_t v=0;
  if(!bus.read32(a,v,kind))return takeAbort(c,bus,ExceptionKind::DataAbort,op);c.r[rd]=v;return advance();
 }
 // ADD/SUB SP, #imm7*4.
 if((op&0xFF80)==0xB000||(op&0xFF80)==0xB080){
  const uint32_t amount=(op&0x7Fu)*4u;
  c.r[13]=(op&0x0080u)?c.r[13]-amount:c.r[13]+amount;
  return advance();
 }
 // PUSH/POP register list, including LR/PC extension bit.
 if((op&0xF600)==0xB400){
  const bool pop=(op&0x0800u)!=0,extra=(op&0x0100u)!=0;
  const uint32_t list=(op&0xFFu)|(extra?(1u<<(pop?15:14)):0u);
  unsigned count=0;for(uint32_t x=list;x;x&=x-1)++count;
  if(!pop){
   uint32_t address=c.r[13]-count*4u;
   for(unsigned reg=0;reg<16;++reg)if(list&(1u<<reg)){
    const uint32_t value=reg==15?at+4u:c.r[reg];
    if(!bus.write32(address,value,kind))return takeAbort(c,bus,ExceptionKind::DataAbort,op);
    address+=4;
   }
   c.r[13]-=count*4u;return advance();
  }
  uint32_t address=c.r[13],pc=0;bool loadedPc=false;
  for(unsigned reg=0;reg<16;++reg)if(list&(1u<<reg)){
   uint32_t value=0;if(!bus.read32(address,value,kind))return takeAbort(c,bus,ExceptionKind::DataAbort,op);
   if(reg==15){pc=value;loadedPc=true;}else c.r[reg]=value;address+=4;
  }
  c.r[13]=address;
  if(loadedPc){if constexpr(std::is_same_v<S,Arm9State>)c.setThumbMode((pc&1u)!=0);c.writePc(pc);return result(c,StepStatus::Branch,3,op);}
  return advance();
 }
 // ADD Rd,PC/SP,#imm8*4.
 if((op&0xF000)==0xA000){
  const unsigned rd=(op>>8)&7;const uint32_t base=(op&0x0800u)?c.r[13]:((at+4u)&~3u);
  c.r[rd]=base+((op&0xFFu)*4u);return advance();
 }
 // STMIA/LDMIA Rb!,{Rlist}.
 if((op&0xF000)==0xC000){
  const bool load=(op&0x0800u)!=0;const unsigned rb=(op>>8)&7;const uint32_t list=op&0xFFu;
  if(!list)return result(c,StepStatus::Unimplemented,0,op);
  uint32_t address=c.r[rb];unsigned count=0;for(uint32_t x=list;x;x&=x-1)++count;
  for(unsigned reg=0;reg<8;++reg)if(list&(1u<<reg)){
   if(load){uint32_t value=0;if(!bus.read32(address,value,kind))return takeAbort(c,bus,ExceptionKind::DataAbort,op);c.r[reg]=value;}
   else if(!bus.write32(address,c.r[reg],kind))return takeAbort(c,bus,ExceptionKind::DataAbort,op);
   address+=4;
  }
  if(!load||!(list&(1u<<rb)))c.r[rb]=address;
  return advance();
 }
 // BL/BLX long-branch prefix and suffix.
 if((op&0xF800)==0xF000){
  const int32_t high=int32_t((uint32_t(op&0x07FFu))<<21)>>9;
  c.r[14]=at+4u+uint32_t(high);return advance();
 }
 if((op&0xF800)==0xF800||(op&0xF800)==0xE800){
  const bool blx=(op&0xF800)==0xE800;
  if(blx){
   if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,op);
   const uint32_t target=(c.r[14]+((op&0x07FFu)<<1))&~3u;
   c.r[14]=(at+2u)|1u;c.setThumbMode(false);c.writePc(target);
  }else{
   const uint32_t target=c.r[14]+((op&0x07FFu)<<1);
   c.r[14]=(at+2u)|1u;c.setThumbMode(true);c.writePc(target);
  }
  return result(c,StepStatus::Branch,3,op);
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
template<class S> uint32_t readSpsr(const S&,bool&);
template<class S> StepResult executeDataProcessing(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t at,uint32_t raw){
 const unsigned op=(raw>>21)&15,rn=(raw>>16)&15,rd=(raw>>12)&15;
 if(!(raw&(1u<<25))&&(raw&(1u<<4))&&((raw&(1u<<7))||((raw>>8)&15u)==15u))return result(c,StepStatus::Unimplemented,0,raw);
 const uint32_t a=rn==15?at+8:c.r[rn];bool shifterCarry=c.cpsr.c();
 const uint32_t b=operand2(raw,c.r,shifterCarry,c.cpsr.c());const bool carryIn=c.cpsr.c();
 uint32_t v=0;bool writes=true,logical=false,carry=carryIn,overflow=c.cpsr.v();
 switch(op){
 case 0:v=a&b;logical=true;break;
 case 1:v=a^b;logical=true;break;
 case 2:v=a-b;carry=a>=b;overflow=((a^b)&(a^v))>>31;break;
 case 3:v=b-a;carry=b>=a;overflow=((b^a)&(b^v))>>31;break;
 case 4:{const uint64_t wide=uint64_t(a)+b;v=uint32_t(wide);carry=(wide>>32)!=0;overflow=((~(a^b)&(a^v))>>31)!=0;break;}
 case 5:{const uint64_t wide=uint64_t(a)+b+(carryIn?1u:0u);v=uint32_t(wide);carry=(wide>>32)!=0;const int64_t signedWide=int64_t(int32_t(a))+int64_t(int32_t(b))+(carryIn?1:0);overflow=signedWide>INT32_MAX||signedWide<INT32_MIN;break;}
 case 6:{const uint64_t sub=uint64_t(b)+(carryIn?0u:1u);v=a-uint32_t(sub);carry=uint64_t(a)>=sub;const int64_t signedWide=int64_t(int32_t(a))-int64_t(int32_t(b))-(carryIn?0:1);overflow=signedWide>INT32_MAX||signedWide<INT32_MIN;break;}
 case 7:{const uint64_t sub=uint64_t(a)+(carryIn?0u:1u);v=b-uint32_t(sub);carry=uint64_t(b)>=sub;const int64_t signedWide=int64_t(int32_t(b))-int64_t(int32_t(a))-(carryIn?0:1);overflow=signedWide>INT32_MAX||signedWide<INT32_MIN;break;}
 case 8:v=a&b;writes=false;logical=true;break;
 case 9:v=a^b;writes=false;logical=true;break;
 case 10:v=a-b;writes=false;carry=a>=b;overflow=((a^b)&(a^v))>>31;break;
 case 11:{const uint64_t wide=uint64_t(a)+b;v=uint32_t(wide);writes=false;carry=(wide>>32)!=0;overflow=((~(a^b)&(a^v))>>31)!=0;break;}
 case 12:v=a|b;logical=true;break;
 case 13:v=b;logical=true;break;
 case 14:v=a&~b;logical=true;break;
 case 15:v=~b;logical=true;break;
 default:return result(c,StepStatus::Unimplemented,0,raw);
 }
 const bool setFlags=(raw&(1u<<20))!=0;
 if(writes&&rd==15&&setFlags){
  bool valid=false;const uint32_t saved=readSpsr(c,valid);
  if(!valid)return result(c,StepStatus::Unimplemented,0,raw);
  c.setCpsr(saved);c.writePc(v);return result(c,StepStatus::Branch,3,raw);
 }
 if(writes){if(rd==15){c.writePc(v);return result(c,StepStatus::Branch,3,raw);}c.r[rd]=v;}
 if(setFlags){setNz(c.cpsr,v);if(logical)c.cpsr.setFlag(1u<<29,shifterCarry);else{c.cpsr.setFlag(1u<<29,carry);c.cpsr.setFlag(1u<<28,overflow);}}
 c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
}
template<class S> StepResult executeTransfer(S&c,memory::MemoryBus&bus,memory::AccessKind kind,uint32_t at,uint32_t raw){
 const bool load=raw&(1u<<20),byte=raw&(1u<<22),up=raw&(1u<<23),pre=raw&(1u<<24),regOffset=raw&(1u<<25),writeback=raw&(1u<<21);
 const unsigned rn=(raw>>16)&15,rd=(raw>>12)&15;
 if(regOffset&&(raw&(1u<<4)))return result(c,StepStatus::Unimplemented,0,raw);
 if(!pre&&writeback)return result(c,StepStatus::Unimplemented,0,raw);
 const uint32_t base=rn==15?at+8:c.r[rn];uint32_t off=raw&0xFFFu;
 if(regOffset){
  const unsigned rm=raw&15u,type=(raw>>5)&3u;const uint32_t value=rm==15?at+8:c.r[rm];unsigned amount=(raw>>7)&31u;
  if(amount==0&&type==1)amount=32;
  else if(amount==0&&type==2)amount=32;
  else if(amount==0&&type==3){off=(c.cpsr.c()?0x80000000u:0u)|(value>>1);goto offset_ready;}
  switch(type){
   case 0:off=amount==0?value:amount<32?value<<amount:amount==32?0u:0u;break;
   case 1:off=amount<32?value>>amount:0u;break;
   case 2:off=amount<32?uint32_t(int32_t(value)>>amount):((value&0x80000000u)?0xFFFFFFFFu:0u);break;
   default:off=ror(value,amount);break;
  }
 }
offset_ready:
 const uint32_t address=pre?(up?base+off:base-off):base;uint32_t value=0;bool ok=false;
 if(load){
  if(byte){uint8_t v=0;ok=bus.read8(address,v,kind);value=v;}else ok=bus.read32(address,value,kind);
  if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
  if(rd==15){if constexpr(std::is_same_v<S,Arm9State>)c.setThumbMode((value&1u)!=0);c.writePc(value);return result(c,StepStatus::Branch,3,raw);}c.r[rd]=value;
 }else{
  value=rd==15?at+12:c.r[rd];ok=byte?bus.write8(address,uint8_t(value),kind):bus.write32(address,value,kind);
  if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
 }
 if((!pre||writeback)&&rn!=15)c.r[rn]=up?base+off:base-off;
 c.r[15]=at+4;return result(c,StepStatus::Ok,2,raw);
}
template<class S> StepResult executeBranch(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t at,uint32_t raw){
 if((raw>>28)==15u){
  if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,raw);
  const int32_t displacement=int32_t(raw<<8)>>6;
  const uint32_t target=at+8u+uint32_t(displacement)+(((raw>>24)&1u)<<1);
  c.r[14]=at+4u;c.setThumbMode(true);c.writePc(target);
  return result(c,StepStatus::Branch,3,raw);
 }
 const int32_t d=int32_t(raw<<8)>>6;const uint32_t target=at+8+uint32_t(d);
 if(raw&(1u<<24))c.r[14]=at+4;c.writePc(target);return result(c,StepStatus::Branch,3,raw);
}
template<class S> StepResult executeBx(S&c,memory::MemoryBus&,memory::AccessKind,uint32_t,uint32_t raw){const uint32_t t=c.r[raw&15];c.setThumbMode((t&1)!=0);c.writePc(t);return result(c,StepStatus::Branch,3,raw);}
template<class S> uint32_t readSpsr(const S&c,bool&valid){
 switch(c.cpsr.mode()){
 case ProcessorMode::Fiq:valid=true;return c.banked.spsr_fiq;
 case ProcessorMode::Irq:valid=true;return c.banked.spsr_irq;
 case ProcessorMode::Supervisor:valid=true;return c.banked.spsr_svc;
 case ProcessorMode::Abort:valid=true;return c.banked.spsr_abt;
 case ProcessorMode::Undefined:valid=true;return c.banked.spsr_und;
 default:valid=false;return 0;
 }}
template<class S> void writeSpsr(S&c,uint32_t v,uint32_t mask){
 switch(c.cpsr.mode()){
 case ProcessorMode::Fiq:c.banked.spsr_fiq=(c.banked.spsr_fiq&~mask)|(v&mask);break;
 case ProcessorMode::Irq:c.banked.spsr_irq=(c.banked.spsr_irq&~mask)|(v&mask);break;
 case ProcessorMode::Supervisor:c.banked.spsr_svc=(c.banked.spsr_svc&~mask)|(v&mask);break;
 case ProcessorMode::Abort:c.banked.spsr_abt=(c.banked.spsr_abt&~mask)|(v&mask);break;
 case ProcessorMode::Undefined:c.banked.spsr_und=(c.banked.spsr_und&~mask)|(v&mask);break;
 default:break;
 }}
template<class S> StepResult executeMultiply(S&c,uint32_t at,uint32_t raw){
 if((raw&0x0F900090u)==0x01000080u){
  if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,raw);
  const unsigned opcode=(raw>>21)&15u,rd=(raw>>16)&15u,rn=(raw>>12)&15u,rs=(raw>>8)&15u,rm=raw&15u;
  const bool x=(raw&(1u<<5))!=0,y=(raw&(1u<<6))!=0;
  const int32_t halfRm=int16_t(uint16_t(c.r[rm]>>(x?16:0)));
  const int32_t halfRs=int16_t(uint16_t(c.r[rs]>>(y?16:0)));
  if(opcode==8u){
   if(rd==15||rn==15||rs==15||rm==15)return result(c,StepStatus::Unimplemented,0,raw);
   const int64_t sum=int64_t(halfRm)*halfRs+int32_t(c.r[rn]);
   if(sum>INT32_MAX||sum<INT32_MIN)c.cpsr.setFlag(1u<<27,true);
   c.r[rd]=uint32_t(sum);
  }else if(opcode==9u){
   if(rd==15||rs==15||rm==15)return result(c,StepStatus::Unimplemented,0,raw);
   const int64_t product=int64_t(int32_t(c.r[rm]))*halfRs;
   const int64_t scaled=product>=0?product/65536:-((-product+65535)/65536);
   if(!x){
    if(rn==15)return result(c,StepStatus::Unimplemented,0,raw);
    const int64_t sum=scaled+int32_t(c.r[rn]);
    if(sum>INT32_MAX||sum<INT32_MIN)c.cpsr.setFlag(1u<<27,true);
    c.r[rd]=uint32_t(sum);
   }else{
    if(rn!=0)return result(c,StepStatus::Unimplemented,0,raw);
    c.r[rd]=uint32_t(scaled);
   }
  }else if(opcode==10u){
   if(rd==15||rn==15||rs==15||rm==15||rd==rn)return result(c,StepStatus::Unimplemented,0,raw);
   const int64_t product=int64_t(halfRm)*halfRs;
   const uint64_t accumulator=(uint64_t(c.r[rd])<<32)|c.r[rn];
   const uint64_t value=accumulator+uint64_t(product);
   c.r[rn]=uint32_t(value);c.r[rd]=uint32_t(value>>32);
  }else if(opcode==11u){
   if(rd==15||rs==15||rm==15||rn!=0)return result(c,StepStatus::Unimplemented,0,raw);
   c.r[rd]=uint32_t(int64_t(halfRm)*halfRs);
  }else return result(c,StepStatus::Unimplemented,0,raw);
  c.r[15]=at+4;return result(c,StepStatus::Ok,2,raw);
 }
 if((raw&0x0F8000F0u)==0x00800090u){
  const bool signedMul=(raw&(1u<<22))!=0,accumulate=(raw&(1u<<21))!=0,set=(raw&(1u<<20))!=0;
  const unsigned hi=(raw>>16)&15,lo=(raw>>12)&15,rs=(raw>>8)&15,rm=raw&15;
  if(hi==15||lo==15||hi==lo||rs==15||rm==15)return result(c,StepStatus::Unimplemented,0,raw);
  uint64_t value=signedMul?uint64_t(int64_t(int32_t(c.r[rm]))*int64_t(int32_t(c.r[rs]))):uint64_t(c.r[rm])*c.r[rs];
  if(accumulate)value+=uint64_t(c.r[hi])<<32|c.r[lo];
  c.r[lo]=uint32_t(value);c.r[hi]=uint32_t(value>>32);
  if(set){setNz(c.cpsr,uint32_t(value>>32));c.cpsr.setFlag(1u<<30,value==0);}
  c.r[15]=at+4;return result(c,StepStatus::Ok,3,raw);
 }
 const bool accumulate=(raw&(1u<<21))!=0,set=(raw&(1u<<20))!=0;
 const unsigned rd=(raw>>16)&15,rn=(raw>>12)&15,rs=(raw>>8)&15,rm=raw&15;
 if(rd==15||rs==15||rm==15||(accumulate&&rn==15))return result(c,StepStatus::Unimplemented,0,raw);
 const uint32_t value=c.r[rm]*c.r[rs]+(accumulate?c.r[rn]:0u);
 c.r[rd]=value;if(set)setNz(c.cpsr,value);c.r[15]=at+4;
 return result(c,StepStatus::Ok,2,raw);
}
template<class S> uint32_t readUserRegister(const S&c,unsigned reg,uint32_t at){
 if(reg<8)return c.r[reg];
 if(reg<13){
  if(c.cpsr.mode()==ProcessorMode::Fiq)return c.banked.user_r8_r12[reg-8];
  return c.r[reg];
 }
 if(reg<15){
  if(c.cpsr.mode()==ProcessorMode::User||c.cpsr.mode()==ProcessorMode::System)return c.r[reg];
  return c.banked.user_sp_lr[reg-13];
 }
 return at+12u;
}
template<class S> void writeUserRegister(S&c,unsigned reg,uint32_t value){
 if(reg<8)c.r[reg]=value;
 else if(reg<13){
  if(c.cpsr.mode()==ProcessorMode::Fiq)c.banked.user_r8_r12[reg-8]=value;
  else c.r[reg]=value;
 }else if(reg<15){
  if(c.cpsr.mode()==ProcessorMode::User||c.cpsr.mode()==ProcessorMode::System)c.r[reg]=value;
  else c.banked.user_sp_lr[reg-13]=value;
 }
}
template<class S> StepResult executeMultiple(S&c,memory::MemoryBus&bus,memory::AccessKind kind,uint32_t at,uint32_t raw){
 const bool pre=raw&(1u<<24),up=raw&(1u<<23),user=raw&(1u<<22),writeback=raw&(1u<<21),load=raw&(1u<<20);
 const unsigned rn=(raw>>16)&15;const uint32_t list=raw&0xFFFFu;
 const bool pcInList=(list&(1u<<15))!=0;
 const bool exceptionReturn=user&&load&&pcInList;
 if(rn==15||list==0||(writeback&&(list&(1u<<rn))))return result(c,StepStatus::Unimplemented,0,raw);
 uint32_t savedCpsr=0;
 if(exceptionReturn){bool valid=false;savedCpsr=readSpsr(c,valid);if(!valid)return result(c,StepStatus::Unimplemented,0,raw);}
 unsigned count=0;for(uint32_t x=list;x;x&=x-1)++count;
 const uint32_t base=c.r[rn],bytes=count*4u;
 uint32_t address=up?(pre?base+4u:base):(pre?base-bytes:base-bytes+4u);
 bool loadedPc=false;uint32_t pcValue=0;
 for(unsigned reg=0;reg<16;++reg)if(list&(1u<<reg)){
  if(load){
   uint32_t v=0;if(!bus.read32(address,v,kind))return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
   if(reg==15){pcValue=v;loadedPc=true;}
   else if(user&&!exceptionReturn)writeUserRegister(c,reg,v);
   else c.r[reg]=v;
  }else{
   const uint32_t v=reg==15?at+12u:(user?readUserRegister(c,reg,at):c.r[reg]);
   if(!bus.write32(address,v,kind))return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
  }
  address+=4;
 }
 if(writeback)c.r[rn]=up?base+bytes:base-bytes;
 if(exceptionReturn){c.setCpsr(savedCpsr);c.writePc(pcValue);return result(c,StepStatus::Branch,3,raw);}
 if(loadedPc){
  if constexpr(std::is_same_v<S,Arm9State>)c.setThumbMode((pcValue&1u)!=0);
  c.writePc(pcValue);return result(c,StepStatus::Branch,3,raw);
 }
 c.r[15]=at+4;return result(c,StepStatus::Ok,count+1,raw);
}
template<class S> StepResult executeHalfword(S&c,memory::MemoryBus&bus,memory::AccessKind kind,uint32_t at,uint32_t raw){
 const bool pre=raw&(1u<<24),up=raw&(1u<<23),immediate=raw&(1u<<22),writeback=raw&(1u<<21),load=raw&(1u<<20);
 const unsigned rn=(raw>>16)&15,rd=(raw>>12)&15,op=(raw>>5)&3;
 if(rn==15||rd==15||op==0)return result(c,StepStatus::Unimplemented,0,raw);
 if(!load&&(op==2||op==3)){
  if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,raw);
  const unsigned rm=raw&15u;
  const uint32_t offset=immediate?(((raw>>4)&0xF0u)|(raw&15u)):c.r[rm];
  const uint32_t base=c.r[rn],address=pre?(up?base+offset:base-offset):base;
  if((rd&1u)||rd>12u||(address&7u)||rn==rd||rn==rd+1u||(!immediate&&(rm==rd||rm==rd+1u)))
   return result(c,StepStatus::Unimplemented,0,raw);
  bool ok;
  if(op==2){uint32_t lo=0,hi=0;ok=bus.read32(address,lo,kind)&&bus.read32(address+4,hi,kind);if(ok){c.r[rd]=lo;c.r[rd+1]=hi;}}
  else{ok=bus.write32(address,c.r[rd],kind)&&bus.write32(address+4,c.r[rd+1],kind);}
  if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
  if(!pre||writeback)c.r[rn]=up?base+offset:base-offset;
  c.r[15]=at+4;return result(c,StepStatus::Ok,3,raw);
 }
 const uint32_t offset=immediate?(((raw>>4)&0xF0u)|(raw&15u)):c.r[raw&15u];
 const uint32_t base=c.r[rn],address=pre?(up?base+offset:base-offset):base;
 uint32_t value=0;bool ok=false;
 if(load){
  if(op==1){uint16_t v=0;ok=bus.read16(address,v,kind);value=v;}
  else if(op==2){int8_t v=0;ok=bus.readS8(address,v,kind);value=uint32_t(int32_t(v));}
  else{int16_t v=0;ok=bus.readS16(address,v,kind);value=uint32_t(int32_t(v));}
  if(ok)c.r[rd]=value;
 }else if(op==1)ok=bus.write16(address,uint16_t(c.r[rd]),kind);
 if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
 if(!pre||writeback)c.r[rn]=up?base+offset:base-offset;
 c.r[15]=at+4;return result(c,StepStatus::Ok,2,raw);
}
template<class S> StepResult executeArm9Special(S&c,uint32_t at,uint32_t raw){
 if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,raw);
 if((raw&0x0FFF0FF0u)==0x016F0F10u){
  const unsigned rd=(raw>>12)&15,rm=raw&15;
  if(rd==15||rm==15)return result(c,StepStatus::Unimplemented,0,raw);
  uint32_t value=c.r[rm],count=0;
  if(value==0)count=32;else{while((value&0x80000000u)==0){++count;value<<=1;}}
  c.r[rd]=count;c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
 }
 const unsigned operation=(raw>>21)&3u,rn=(raw>>16)&15u,rd=(raw>>12)&15u,rm=raw&15u;
 if(rn==15||rd==15||rm==15)return result(c,StepStatus::Unimplemented,0,raw);
 auto sat=[](int64_t v,bool&overflow)->int32_t{
  if(v>INT32_MAX){overflow=true;return INT32_MAX;}
  if(v<INT32_MIN){overflow=true;return INT32_MIN;}
  return int32_t(v);
 };
 bool overflow=false;int64_t rhs=int32_t(c.r[rn]);
 if(operation>=2)rhs=sat(rhs*2,overflow);
 const int64_t lhs=int32_t(c.r[rm]);
 const int64_t combined=(operation&1u)?lhs-rhs:lhs+rhs;
 const int32_t value=sat(combined,overflow);
 if(overflow)c.cpsr.setFlag(1u<<27,true);
 c.r[rd]=uint32_t(value);c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
}
template<class S> StepResult executeSwap(S&c,memory::MemoryBus&bus,memory::AccessKind kind,uint32_t at,uint32_t raw){
 const bool byte=raw&(1u<<22);const unsigned rn=(raw>>16)&15,rd=(raw>>12)&15,rm=raw&15;
 if(rn==15||rd==15||rm==15)return result(c,StepStatus::Unimplemented,0,raw);
 uint32_t old=0;bool ok=false;
 if(byte){uint8_t v=0;ok=bus.read8(c.r[rn],v,kind);old=v;}
 else ok=bus.read32(c.r[rn],old,kind);
 if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
 ok=byte?bus.write8(c.r[rn],uint8_t(c.r[rm]),kind):bus.write32(c.r[rn],c.r[rm],kind);
 if(!ok)return takeAbort(c,bus,ExceptionKind::DataAbort,raw);
 c.r[rd]=old;c.r[15]=at+4;return result(c,StepStatus::Ok,4,raw);
}
template<class S> StepResult executePsr(S&c,uint32_t at,uint32_t raw){
 const bool mrs=(raw&0x0FBF0FFFu)==0x010F0000u;
 if(mrs){
  const unsigned rd=(raw>>12)&15;if(rd==15)return result(c,StepStatus::Unimplemented,0,raw);
  bool valid=false;const uint32_t saved=readSpsr(c,valid);
  c.r[rd]=(raw&(1u<<22))?(valid?saved:0):c.cpsr.value;
  c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
 }
 const bool saved=(raw&(1u<<22))!=0,immediate=(raw&(1u<<25))!=0;
 const uint32_t fields=(raw>>16)&15u;
 uint32_t operand=immediate?ror(raw&255u,((raw>>8)&15u)*2u):c.r[raw&15u];
 uint32_t mask=0;if(fields&1)mask|=0x000000FFu;if(fields&2)mask|=0x0000FF00u;
 if(fields&4)mask|=0x00FF0000u;if(fields&8)mask|=0xFF000000u;
 if(saved){bool valid=false;(void)readSpsr(c,valid);if(!valid)return result(c,StepStatus::Unimplemented,0,raw);writeSpsr(c,operand,mask);}
 else{
  if(c.cpsr.mode()==ProcessorMode::User)mask&=0xF0000000u;
  c.setCpsr((c.cpsr.value&~mask)|(operand&mask));
 }
 c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);
}
template<class S> StepResult executeCoprocessor(S&c,uint32_t at,uint32_t raw){
 if(((raw>>8)&15u)!=15u)return result(c,StepStatus::Unimplemented,0,raw);
 if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,raw);
 const unsigned opc1=(raw>>21)&7,crn=(raw>>16)&15,rd=(raw>>12)&15,crm=raw&15,opc2=(raw>>5)&7;
 const uint32_t key=(opc1<<16)|(crn<<12)|(crm<<4)|opc2;
 if(raw&(1u<<20)){
  uint32_t value=0;if(c.readCp15(key,value)!=CpuControlStatus::Ok)return result(c,StepStatus::Unimplemented,3,raw);
  if(rd==15){c.cpsr.setFlag(1u<<31,(value>>31)!=0);c.cpsr.setFlag(1u<<30,(value>>30)&1);c.cpsr.setFlag(1u<<29,(value>>29)&1);c.cpsr.setFlag(1u<<28,(value>>28)&1);}
  else c.r[rd]=value;
 }else{
  if(rd==15||c.writeCp15(key,c.r[rd])!=CpuControlStatus::Ok)return result(c,StepStatus::Unimplemented,3,raw);
 }
 c.r[15]=at+4;return result(c,StepStatus::Ok,2,raw);
}
template<class S> StepResult executeOne(S&c,memory::MemoryBus&bus,memory::AccessKind kind){
 const uint32_t at=c.currentPc();if(c.cpsr.t())return stepThumb(c,bus,kind);uint32_t raw=0;
 if(!bus.fetch32(at,raw,kind))return takeAbort(c,bus,ExceptionKind::PrefetchAbort,raw);const auto d=decodeArm(raw);
 if((raw>>28)!=15u&&!condition(raw>>28,c.cpsr)){c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);}if((raw>>28)==15u&&d.kind!=ArmKind::Branch)return result(c,StepStatus::Unimplemented,0,raw);
 switch(d.kind){case ArmKind::SoftwareInterrupt:return result(c,StepStatus::Exception,3,raw);case ArmKind::Nop:c.r[15]=at+4;return result(c,StepStatus::Ok,1,raw);case ArmKind::Bx:return executeBx(c,bus,kind,at,raw);case ArmKind::Branch:return executeBranch(c,bus,kind,at,raw);case ArmKind::SingleTransfer:return executeTransfer(c,bus,kind,at,raw);case ArmKind::MultipleTransfer:return executeMultiple(c,bus,kind,at,raw);case ArmKind::HalfwordTransfer:return executeHalfword(c,bus,kind,at,raw);case ArmKind::Multiply:return executeMultiply(c,at,raw);case ArmKind::Arm9Special:return executeArm9Special(c,at,raw);case ArmKind::PsrTransfer:return executePsr(c,at,raw);case ArmKind::Swap:return executeSwap(c,bus,kind,at,raw);case ArmKind::Coprocessor:return executeCoprocessor(c,at,raw);case ArmKind::BlxRegister:if constexpr(std::is_same_v<S,Arm7State>)return result(c,StepStatus::Unimplemented,0,raw);else{const uint32_t target=c.r[raw&15];c.r[14]=at+4;c.setThumbMode((target&1u)!=0);c.writePc(target);return result(c,StepStatus::Branch,3,raw);}case ArmKind::DataProcessing:return executeDataProcessing(c,bus,kind,at,raw);default:return result(c,StepStatus::Unimplemented,0,raw);}
}
}
StepResult stepArm(Arm9State&c,memory::MemoryBus&b,memory::AccessKind k){return executeOne(c,b,k);}
StepResult stepArm(Arm7State&c,memory::MemoryBus&b,memory::AccessKind k){return executeOne(c,b,k);}
}
