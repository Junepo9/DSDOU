#include "arm7_state.h"
namespace dsdou::cpu{
void Arm7State::saveBank(ProcessorMode m){auto s=[&](auto&b){b[0]=r[13];b[1]=r[14];};switch(m){case ProcessorMode::User:case ProcessorMode::System:s(banked.user_sp_lr);for(int i=0;i<5;++i)banked.user_r8_r12[i]=r[8+i];break;case ProcessorMode::Fiq:s(banked.fiq_sp_lr);for(int i=0;i<5;++i)banked.fiq_r8_r12[i]=r[8+i];break;case ProcessorMode::Irq:s(banked.irq_sp_lr);break;case ProcessorMode::Supervisor:s(banked.svc_sp_lr);break;case ProcessorMode::Abort:s(banked.abort_sp_lr);break;case ProcessorMode::Undefined:s(banked.und_sp_lr);break;}}
void Arm7State::loadBank(ProcessorMode m){auto l=[&](const auto&b){r[13]=b[0];r[14]=b[1];};switch(m){case ProcessorMode::User:case ProcessorMode::System:l(banked.user_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.user_r8_r12[i];break;case ProcessorMode::Fiq:l(banked.fiq_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.fiq_r8_r12[i];break;case ProcessorMode::Irq:l(banked.irq_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.user_r8_r12[i];break;case ProcessorMode::Supervisor:l(banked.svc_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.user_r8_r12[i];break;case ProcessorMode::Abort:l(banked.abort_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.user_r8_r12[i];break;case ProcessorMode::Undefined:l(banked.und_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.user_r8_r12[i];break;}}
void Arm7State::setMode(ProcessorMode m){auto old=cpsr.mode();if(old==m)return;saveBank(old);cpsr.value=(cpsr.value&~31u)|static_cast<uint32_t>(m);loadBank(m);}
void Arm7State::setCpsr(uint32_t v){auto m=static_cast<ProcessorMode>(v&31u);if(m!=cpsr.mode())setMode(m);cpsr.value=(v&~31u)|static_cast<uint32_t>(m);}

void Arm7State::resetForHomebrew(uint32_t entry,uint32_t sp,uint32_t lr){
 r.fill(0);banked=Arm7Banked{};cpsr.value=0xD3;
 r[13]=sp;r[14]=lr;writePc(entry);
}
CpuControlStatus Arm7State::readCp15(uint32_t,uint32_t&)const{return CpuControlStatus::NotPresent;}
CpuControlStatus Arm7State::writeCp15(uint32_t,uint32_t){return CpuControlStatus::NotPresent;}
ExceptionEntryStatus Arm7State::enterException(ExceptionKind kind){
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
 r[15]=vector;
 return ExceptionEntryStatus::Entered;
}
ExceptionReturnStatus Arm7State::returnFromSwi(){return returnFromException(ExceptionKind::SoftwareInterrupt);}
ExceptionReturnStatus Arm7State::returnFromIrq(){return returnFromException(ExceptionKind::Irq);}
ExceptionReturnStatus Arm7State::returnFromException(ExceptionKind kind){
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
ExceptionReturnStatus Arm7State::returnFromIrq(){
 if(cpsr.mode()!=ProcessorMode::Irq)return ExceptionReturnStatus::InvalidMode;
 const uint32_t target=r[14]-4u,saved=banked.spsr_irq;setCpsr(saved);writePc(target);
 return ExceptionReturnStatus::Returned;
}
}
