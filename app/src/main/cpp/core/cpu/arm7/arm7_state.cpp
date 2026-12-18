#include "arm7_state.h"
namespace dsdou::cpu {
void Arm7State::saveBank(ProcessorMode m){auto s=[&](auto&b){b[0]=r[13];b[1]=r[14];};switch(m){
case ProcessorMode::User:case ProcessorMode::System:s(banked.user_sp_lr);break;
case ProcessorMode::Fiq:s(banked.fiq_sp_lr);for(int i=0;i<5;++i)banked.fiq_r8_r12[i]=r[8+i];banked.spsr_fiq=cpsr.value;break;
case ProcessorMode::Irq:s(banked.irq_sp_lr);banked.spsr_irq=cpsr.value;break;
case ProcessorMode::Supervisor:s(banked.svc_sp_lr);banked.spsr_svc=cpsr.value;break;
case ProcessorMode::Abort:s(banked.abort_sp_lr);banked.spsr_abt=cpsr.value;break;
case ProcessorMode::Undefined:s(banked.und_sp_lr);banked.spsr_und=cpsr.value;break;}}
void Arm7State::loadBank(ProcessorMode m){auto l=[&](const auto&b){r[13]=b[0];r[14]=b[1];};switch(m){
case ProcessorMode::User:case ProcessorMode::System:l(banked.user_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.fiq_r8_r12[i];break;
case ProcessorMode::Fiq:l(banked.fiq_sp_lr);for(int i=0;i<5;++i)r[8+i]=banked.fiq_r8_r12[i];break;
case ProcessorMode::Irq:l(banked.irq_sp_lr);break;case ProcessorMode::Supervisor:l(banked.svc_sp_lr);break;
case ProcessorMode::Abort:l(banked.abort_sp_lr);break;case ProcessorMode::Undefined:l(banked.und_sp_lr);break;}}
void Arm7State::setMode(ProcessorMode m){auto old=cpsr.mode();if(old==m)return;saveBank(old);cpsr.value=(cpsr.value&~31u)|static_cast<uint32_t>(m);loadBank(m);}
void Arm7State::setCpsr(uint32_t v){auto m=static_cast<ProcessorMode>(v&31u);if(m!=cpsr.mode())setMode(m);cpsr.value=(v&~31u)|static_cast<uint32_t>(m);}
}
