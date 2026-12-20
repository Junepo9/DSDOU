#pragma once
#include <array>
#include <cstdint>
#include "../cpu_boot_status.h"
namespace dsdou::cpu {
enum class ProcessorMode:uint8_t{User=0x10,Fiq=0x11,Irq=0x12,Supervisor=0x13,Abort=0x17,Undefined=0x1b,System=0x1f};
enum class InstructionSet:uint8_t{Arm,Thumb};
// ARM946E-S implements ARMv5TE; Thumb-2 is not part of ARMv5TE.
struct Arm9Features{static constexpr bool has_blx=true,has_clz=true,has_qadd=true,has_thumb2=false;};
struct Cpsr{
 uint32_t value=0xD3;
 // CPSR[31:28]: N,Z,C,V condition flags (ARM ARM, Program Status Registers).
 bool n()const{return value>>31;}bool z()const{return(value>>30)&1;}bool c()const{return(value>>29)&1;}bool v()const{return(value>>28)&1;}
 // CPSR[7:6]: IRQ/FIQ masks; CPSR[5]: T state; CPSR[4:0]: processor mode.
 bool i()const{return(value>>7)&1;}bool f()const{return(value>>6)&1;}bool t()const{return(value>>5)&1;}
 ProcessorMode mode()const{return static_cast<ProcessorMode>(value&31);}
 void setFlag(uint32_t mask,bool on){value=on?value|mask:value&~mask;}
};
struct Arm9Banked{
 std::array<uint32_t,2> user_sp_lr{};std::array<uint32_t,5> user_r8_r12{};
 std::array<uint32_t,2> fiq_sp_lr{};std::array<uint32_t,5> fiq_r8_r12{};
 std::array<uint32_t,2> irq_sp_lr{},svc_sp_lr{},abort_sp_lr{},und_sp_lr{};
 uint32_t spsr_fiq=0,spsr_irq=0,spsr_svc=0,spsr_abt=0,spsr_und=0;
};
class Arm9State{
public:
 std::array<uint32_t,16> r{};Cpsr cpsr{};Arm9Banked banked{};
 static constexpr bool has_blx=true,has_clz=true,has_qadd=true,has_thumb2=false;
 static constexpr bool hardwareHasCp15=true,cp15Implemented=true,exceptionEntryImplemented=true;
 void resetForHomebrew(uint32_t entryAddress,uint32_t supervisorSp=0,uint32_t supervisorLr=0);
 CpuControlStatus readCp15(uint32_t selector,uint32_t& value)const;
 CpuControlStatus writeCp15(uint32_t selector,uint32_t value);
 ExceptionEntryStatus enterException(ExceptionKind kind);
 ExceptionReturnStatus returnFromIrq();
 ExceptionReturnStatus returnFromSwi();
 ExceptionReturnStatus returnFromException(ExceptionKind kind);
 uint32_t currentPc()const{return r[15];}uint32_t readPc()const{return r[15]+(cpsr.t()?4u:8u);}
 void writePc(uint32_t a){r[15]=a&(cpsr.t()?~1u:~3u);}
 void setCpsr(uint32_t);uint32_t getCpsr()const{return cpsr.value;}void setMode(ProcessorMode);void setThumbMode(bool t){cpsr.setFlag(1u<<5,t);}
private:void saveBank(ProcessorMode);void loadBank(ProcessorMode);
 uint32_t cp15Control_=0x78,dtcmRegion_=0x027C001A,itcmRegion_=0x00000020;
 std::array<uint32_t,2> cacheableRegions_{};
 uint32_t writeBufferControl_=0;
 std::array<uint32_t,4> accessPermissions_{};
 std::array<uint32_t,2> cacheLockdown_{};
 std::array<uint32_t,8> protectionRegions_{};
};
}
