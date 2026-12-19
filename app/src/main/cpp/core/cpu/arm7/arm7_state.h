#pragma once
#include "../arm9/arm9_state.h"
namespace dsdou::cpu{
// ARM7TDMI ARMv4T feature profile: no BLX, CLZ, DSP saturating arithmetic, or Thumb-2.
struct Arm7Features{static constexpr bool has_blx=false,has_clz=false,has_qadd=false,has_thumb2=false;};
struct Arm7Banked{std::array<uint32_t,2> user_sp_lr{},fiq_sp_lr{},irq_sp_lr{},svc_sp_lr{},abort_sp_lr{},und_sp_lr{};std::array<uint32_t,5> user_r8_r12{},fiq_r8_r12{};uint32_t spsr_fiq=0,spsr_irq=0,spsr_svc=0,spsr_abt=0,spsr_und=0;};
class Arm7State{
public:std::array<uint32_t,16> r{};Cpsr cpsr{};Arm7Banked banked{};
 static constexpr bool has_blx=false,has_clz=false,has_qadd=false,has_thumb2=false;
 static constexpr bool hardwareHasCp15=false,cp15Implemented=false,exceptionEntryImplemented=true;
 void resetForHomebrew(uint32_t entryAddress,uint32_t supervisorSp=0,uint32_t supervisorLr=0);
 CpuControlStatus readCp15(uint32_t selector,uint32_t& value)const;
 CpuControlStatus writeCp15(uint32_t selector,uint32_t value);
 ExceptionEntryStatus enterException(ExceptionKind kind);
 ExceptionReturnStatus returnFromIrq();
 ExceptionReturnStatus returnFromSwi();ExceptionReturnStatus returnFromException(ExceptionKind kind);
 uint32_t currentPc()const{return r[15];}uint32_t readPc()const{return r[15]+(cpsr.t()?4u:8u);}void writePc(uint32_t a){r[15]=a&(cpsr.t()?~1u:~3u);}
 void setCpsr(uint32_t);uint32_t getCpsr()const{return cpsr.value;}void setMode(ProcessorMode);void setThumbMode(bool t){cpsr.setFlag(1u<<5,t);}
private:void saveBank(ProcessorMode);void loadBank(ProcessorMode);
};}
