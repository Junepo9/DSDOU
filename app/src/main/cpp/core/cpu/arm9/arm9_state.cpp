#include "arm9_state.h"
namespace dsdou::cpu {
void Arm9State::saveBank(ProcessorMode m){
 auto save=[&](auto& b){b[0]=r[13];b[1]=r[14];};
 switch(m){
 case ProcessorMode::User: case ProcessorMode::System: save(banked.user_sp_lr); break;
 case ProcessorMode::Fiq: save(banked.fiq_sp_lr); for(int i=0;i<5;++i)banked.fiq_r8_r12[i]=r[8+i]; banked.spsr_fiq=cpsr.value; break;
 case ProcessorMode::Irq: save(banked.irq_sp_lr); banked.spsr_irq=cpsr.value; break;
 case ProcessorMode::Supervisor: save(banked.svc_sp_lr); banked.spsr_svc=cpsr.value; break;
 case ProcessorMode::Abort: save(banked.abort_sp_lr); banked.spsr_abt=cpsr.value; break;
 case ProcessorMode::Undefined: save(banked.und_sp_lr); banked.spsr_und=cpsr.value; break;
 }
}
void Arm9State::loadBank(ProcessorMode m){
 auto load=[&](const auto& b){r[13]=b[0];r[14]=b[1];};
 switch(m){
 case ProcessorMode::User: case ProcessorMode::System: load(banked.user_sp_lr); for(int i=0;i<5;++i)r[8+i]=banked.fiq_r8_r12[i]; break;
 case ProcessorMode::Fiq: load(banked.fiq_sp_lr); for(int i=0;i<5;++i)r[8+i]=banked.fiq_r8_r12[i]; break;
 case ProcessorMode::Irq: load(banked.irq_sp_lr); break;
 case ProcessorMode::Supervisor: load(banked.svc_sp_lr); break;
 case ProcessorMode::Abort: load(banked.abort_sp_lr); break;
 case ProcessorMode::Undefined: load(banked.und_sp_lr); break;
 }
}
void Arm9State::setMode(ProcessorMode mode){auto old=cpsr.mode(); if(old==mode)return; saveBank(old); cpsr.value=(cpsr.value&~0x1fu)|static_cast<uint32_t>(mode); loadBank(mode);}
void Arm9State::setCpsr(uint32_t value){auto mode=static_cast<ProcessorMode>(value&0x1f); if(mode!=cpsr.mode())setMode(mode); cpsr.value=(value&~0x1fu)|static_cast<uint32_t>(mode);}
}
