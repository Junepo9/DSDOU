#include "arm9_state.h"
namespace dsdou::cpu{
void Arm9State::saveBank(ProcessorMode m){auto s=[&](auto&b){b[0]=r[13];b[1]=r[14];};switch(m){
case ProcessorMode::User:case ProcessorMode::System:s(banked.user_sp_lr);for(int i=0;i<5;++i)banked.user_r8_r12[i]=r[8+i];break;
case ProcessorMode::Fiq:s(banked.fiq_sp_lr);for(int i=0;i<5;++i)banked.fiq_r8_r12[i]=r[8+i];break;
case ProcessorMode::Irq:s(banked.irq_sp_lr);break;case ProcessorMode::Supervisor:s(banked.svc_sp_lr);break;case ProcessorMode::Abort:s(banked.abort_sp_lr);break;case ProcessorMode::Undefined:s(banked.und_sp_lr);break;}}
void Arm9State::loadBank(ProcessorMode m){auto l=[&](const auto&b){r[13]=b[0];r[14]=b[1];};const auto& common=banked.user_r8_r12;
switch(m){case ProcessorMode::User:case ProcessorMode::System:l(banked.user_sp_lr);for(int i=0;i<5;++i)r[8+i]=common[i];break;
case ProcessorMode::Fiq:l(banked.fiq_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.fiq_r8_r12[i];break;
case ProcessorMode::Irq:l(banked.irq_sp_lr);for(int i=0;i<5;++i)r[8+i]=common[i];break;case ProcessorMode::Supervisor:l(banked.svc_sp_lr);for(int i=0;i<5;++i)r[8+i]=common[i];break;case ProcessorMode::Abort:l(banked.abort_sp_lr);for(int i=0;i<5;++i)r[8+i]=common[i];break;case ProcessorMode::Undefined:l(banked.und_sp_lr);for(int i=0;i<5;++i)r[8+i]=common[i];break;}}
void Arm9State::setMode(ProcessorMode m){auto old=cpsr.mode();if(old==m)return;saveBank(old);cpsr.value=(cpsr.value&~31u)|static_cast<uint32_t>(m);loadBank(m);}
void Arm9State::setCpsr(uint32_t v){auto m=static_cast<ProcessorMode>(v&31u);if(m!=cpsr.mode())setMode(m);cpsr.value=(v&~31u)|static_cast<uint32_t>(m);}

void Arm9State::resetForHomebrew(uint32_t entry,uint32_t sp,uint32_t lr){
 r.fill(0);banked=Arm9Banked{};cpsr.value=0xD3;cp15Control_=0x78;dtcmRegion_=0x027C001A;itcmRegion_=0x00000020;cacheableRegions_.fill(0);writeBufferControl_=0;accessPermissions_.fill(0);cacheLockdown_.fill(0);protectionRegions_.fill(0);
 r[13]=sp;r[14]=lr;writePc(entry);
}
namespace {
constexpr uint32_t cp15Key(unsigned opc1,unsigned crn,unsigned crm,unsigned opc2){
 return (opc1<<16)|(crn<<12)|(crm<<4)|opc2;
}
constexpr uint32_t kCp15ControlWritable=0x000FF087u;
}
CpuControlStatus Arm9State::readCp15(uint32_t key,uint32_t& value)const{
 switch(key){
 case cp15Key(0,0,0,0):value=0x41059461u;return CpuControlStatus::Ok;
 case cp15Key(0,0,0,1):value=0x0F0D2112u;return CpuControlStatus::Ok;
 case cp15Key(0,0,0,2):value=0x00140180u;return CpuControlStatus::Ok;
 case cp15Key(0,1,0,0):value=(cp15Control_&kCp15ControlWritable)|0x78u;return CpuControlStatus::Ok;
 case cp15Key(0,2,0,0):value=cacheableRegions_[0];return CpuControlStatus::Ok;
 case cp15Key(0,2,0,1):value=cacheableRegions_[1];return CpuControlStatus::Ok;
 case cp15Key(0,3,0,0):value=writeBufferControl_;return CpuControlStatus::Ok;
 case cp15Key(0,5,0,0):value=accessPermissions_[0];return CpuControlStatus::Ok;
 case cp15Key(0,5,0,1):value=accessPermissions_[1];return CpuControlStatus::Ok;
 case cp15Key(0,5,0,2):value=accessPermissions_[2];return CpuControlStatus::Ok;
 case cp15Key(0,5,0,3):value=accessPermissions_[3];return CpuControlStatus::Ok;
 case cp15Key(0,9,0,0):value=cacheLockdown_[0];return CpuControlStatus::Ok;
 case cp15Key(0,9,0,1):value=cacheLockdown_[1];return CpuControlStatus::Ok;
 default:break;
 }
 if((key&0xFFFF7F8Fu)==cp15Key(0,6,0,0) && ((key>>4)&15u)<8u){value=protectionRegions_[(key>>4)&7u];return CpuControlStatus::Ok;}
 switch(key){
 case cp15Key(0,9,1,0):value=dtcmRegion_;return CpuControlStatus::Ok;
 case cp15Key(0,9,1,1):value=itcmRegion_;return CpuControlStatus::Ok;
 default:return CpuControlStatus::NotImplemented;
 }
}
CpuControlStatus Arm9State::writeCp15(uint32_t key,uint32_t value){
 switch(key){
 case cp15Key(0,1,0,0):
  cp15Control_=(value&kCp15ControlWritable);return CpuControlStatus::Ok;
 case cp15Key(0,2,0,0):cacheableRegions_[0]=value&0xFFu;return CpuControlStatus::Ok;
 case cp15Key(0,2,0,1):cacheableRegions_[1]=value&0xFFu;return CpuControlStatus::Ok;
 case cp15Key(0,3,0,0):writeBufferControl_=value&0xFFu;return CpuControlStatus::Ok;
 case cp15Key(0,5,0,0):accessPermissions_[0]=value&0xFFFFu;return CpuControlStatus::Ok;
 case cp15Key(0,5,0,1):accessPermissions_[1]=value&0xFFFFu;return CpuControlStatus::Ok;
 case cp15Key(0,5,0,2):accessPermissions_[2]=value;return CpuControlStatus::Ok;
 case cp15Key(0,5,0,3):accessPermissions_[3]=value;return CpuControlStatus::Ok;
 case cp15Key(0,9,0,0):cacheLockdown_[0]=value&0x80000003u;return CpuControlStatus::Ok;
 case cp15Key(0,9,0,1):cacheLockdown_[1]=value&0x80000003u;return CpuControlStatus::Ok;
 case cp15Key(0,9,1,0):
  dtcmRegion_=value&0xFFFFF03Fu;return CpuControlStatus::Ok;
 case cp15Key(0,9,1,1):
  itcmRegion_=value&0xFFFFF03Eu;return CpuControlStatus::Ok;
 default:
  if((key&0xFFFF7F8Fu)==cp15Key(0,6,0,0) && ((key>>4)&15u)<8u){protectionRegions_[(key>>4)&7u]=value&0xFFFFF03Fu;return CpuControlStatus::Ok;}
  // ARM946 cache-maintenance subset. Cache contents are not modeled, so
  // these documented operations are deterministic no-op hooks. WFI and
  // all other c7 selectors remain explicitly unsupported.
  switch(key){
  case cp15Key(0,7,5,0):  // Invalidate entire instruction cache
  case cp15Key(0,7,5,1):  // Invalidate instruction cache line by VA
  case cp15Key(0,7,5,2):  // Invalidate instruction cache line by set/index
  case cp15Key(0,7,5,4):  // Flush prefetch buffer
  case cp15Key(0,7,5,6):  // Flush branch target cache
  case cp15Key(0,7,6,0):  // Invalidate entire data cache
  case cp15Key(0,7,6,1):  // Invalidate data cache line by VA
  case cp15Key(0,7,6,2):  // Invalidate data cache line by set/index
  case cp15Key(0,7,7,0):  // Invalidate unified cache
  case cp15Key(0,7,7,1):  // Invalidate unified cache line by VA
  case cp15Key(0,7,7,2):  // Invalidate unified cache line by set/index
  case cp15Key(0,7,8,2):  // ARM946E-S alternate WFI selector
  case cp15Key(0,7,10,1): // Clean data cache line by VA
  case cp15Key(0,7,10,2): // Clean data cache line by set/index
  case cp15Key(0,7,10,4): // Drain write buffer (bus writes are synchronous)
  case cp15Key(0,7,11,1): // Clean unified cache line by VA
  case cp15Key(0,7,11,2): // Clean unified cache line by set/index
  case cp15Key(0,7,13,1): // Prefetch instruction cache line
  case cp15Key(0,7,14,1): // Clean and invalidate data cache line by VA
  case cp15Key(0,7,14,2): // Clean and invalidate data cache line by set/index
  case cp15Key(0,7,15,1): // Clean and invalidate unified cache line by VA
  case cp15Key(0,7,15,2): // Clean and invalidate unified cache line by set/index
   return CpuControlStatus::Ok;
  default:return CpuControlStatus::NotImplemented;
  }
 }
}
ExceptionEntryStatus Arm9State::enterException(ExceptionKind kind){
 ProcessorMode target;uint32_t vector,lrOffset;bool setFiqMask=false;
 switch(kind){
 case ExceptionKind::UndefinedInstruction:target=ProcessorMode::Undefined;vector=0x04;lrOffset=cpsr.t()?2u:4u;break;
 case ExceptionKind::SoftwareInterrupt:target=ProcessorMode::Supervisor;vector=0x08;lrOffset=cpsr.t()?2u:4u;break;
 case ExceptionKind::PrefetchAbort:target=ProcessorMode::Abort;vector=0x0C;lrOffset=4u;break;
 case ExceptionKind::DataAbort:target=ProcessorMode::Abort;vector=0x10;lrOffset=8u;break;
 case ExceptionKind::Irq:target=ProcessorMode::Irq;vector=0x18;lrOffset=4u;break;
 case ExceptionKind::Fiq:target=ProcessorMode::Fiq;vector=0x1C;lrOffset=4u;setFiqMask=true;break;
 default:return ExceptionEntryStatus::NotImplemented;
 }
 const uint32_t oldCpsr=cpsr.value,oldPc=r[15];
 setMode(target);
 switch(target){
 case ProcessorMode::Undefined:banked.spsr_und=oldCpsr;break;
 case ProcessorMode::Supervisor:banked.spsr_svc=oldCpsr;break;
 case ProcessorMode::Abort:banked.spsr_abt=oldCpsr;break;
 case ProcessorMode::Irq:banked.spsr_irq=oldCpsr;break;
 case ProcessorMode::Fiq:banked.spsr_fiq=oldCpsr;break;
 default:break;
 }
 r[14]=oldPc+lrOffset;
 cpsr.value=(oldCpsr&~0x3Fu)|static_cast<uint32_t>(target)|(1u<<7)|(setFiqMask?(1u<<6):0u);
 const uint32_t base=(cp15Control_&(1u<<13))?0xFFFF0000u:0u;
 r[15]=base+vector;
 return ExceptionEntryStatus::Entered;
}
ExceptionReturnStatus Arm9State::returnFromSwi(){
 return returnFromException(ExceptionKind::SoftwareInterrupt);
}
ExceptionReturnStatus Arm9State::returnFromIrq(){
 return returnFromException(ExceptionKind::Irq);
}
ExceptionReturnStatus Arm9State::returnFromException(ExceptionKind kind){
 ProcessorMode expected;uint32_t saved=0,adjust=0;
 switch(kind){
 case ExceptionKind::UndefinedInstruction:expected=ProcessorMode::Undefined;saved=banked.spsr_und;break;
 case ExceptionKind::SoftwareInterrupt:expected=ProcessorMode::Supervisor;saved=banked.spsr_svc;break;
 case ExceptionKind::PrefetchAbort:expected=ProcessorMode::Abort;saved=banked.spsr_abt;adjust=4;break;
 case ExceptionKind::DataAbort:expected=ProcessorMode::Abort;saved=banked.spsr_abt;adjust=8;break;
 case ExceptionKind::Irq:expected=ProcessorMode::Irq;saved=banked.spsr_irq;adjust=4;break;
 case ExceptionKind::Fiq:expected=ProcessorMode::Fiq;saved=banked.spsr_fiq;adjust=4;break;
 default:return ExceptionReturnStatus::NotImplemented;
 }
 if(cpsr.mode()!=expected)return ExceptionReturnStatus::InvalidMode;
 const uint32_t target=r[14]-adjust;setCpsr(saved);writePc(target);
 return ExceptionReturnStatus::Returned;
}
}
