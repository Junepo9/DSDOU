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
 const bool irq=kind==ExceptionKind::Irq, swi=kind==ExceptionKind::SoftwareInterrupt;
 if(!irq&&!swi)return ExceptionEntryStatus::NotImplemented;
 const uint32_t oldCpsr=cpsr.value,oldPc=r[15];const bool thumb=(oldCpsr&(1u<<5))!=0;
 const ProcessorMode target=irq?ProcessorMode::Irq:ProcessorMode::Supervisor;setMode(target);
 if(irq){banked.spsr_irq=oldCpsr;r[14]=oldPc+4u;}else{banked.spsr_svc=oldCpsr;r[14]=oldPc+(thumb?2u:4u);}
 cpsr.value=(oldCpsr&~0x3Fu)|static_cast<uint32_t>(target)|(1u<<7);r[15]=irq?0x18u:0x08u;
 return ExceptionEntryStatus::Entered;
}
ExceptionReturnStatus Arm7State::returnFromSwi(){
 if(cpsr.mode()!=ProcessorMode::Supervisor)return ExceptionReturnStatus::InvalidMode;
 const uint32_t target=r[14],saved=banked.spsr_svc;setCpsr(saved);writePc(target);
 return ExceptionReturnStatus::Returned;
}
ExceptionReturnStatus Arm7State::returnFromIrq(){
 if(cpsr.mode()!=ProcessorMode::Irq)return ExceptionReturnStatus::InvalidMode;
 const uint32_t target=r[14]-4u,saved=banked.spsr_irq;setCpsr(saved);writePc(target);
 return ExceptionReturnStatus::Returned;
}
}
