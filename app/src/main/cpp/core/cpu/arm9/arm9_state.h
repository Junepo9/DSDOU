#pragma once
#include <array>
#include <cstdint>
namespace dsdou::cpu {
enum class ProcessorMode : uint8_t { User=0x10, Fiq=0x11, Irq=0x12, Supervisor=0x13, Abort=0x17, Undefined=0x1b, System=0x1f };
enum class InstructionSet : uint8_t { Arm, Thumb };
struct Arm9Features { static constexpr bool has_blx=true, has_clz=true, has_qadd=true, has_thumb2=false; };
struct Cpsr {
 uint32_t value=0xD3;
 bool n()const{return value>>31;} bool z()const{return (value>>30)&1;} bool c()const{return (value>>29)&1;} bool v()const{return (value>>28)&1;}
 bool i()const{return (value>>7)&1;} bool f()const{return (value>>6)&1;} bool t()const{return (value>>5)&1;}
 ProcessorMode mode()const{return static_cast<ProcessorMode>(value&0x1f);}
 void setFlag(uint32_t mask,bool on){value=on?(value|mask):(value&~mask);}
};
struct Arm9Banked {
 std::array<uint32_t,2> user_sp_lr{}; // User/System share bank (ARM ARM, programmer's model)
 std::array<uint32_t,2> fiq_sp_lr{}; std::array<uint32_t,5> fiq_r8_r12{};
 std::array<uint32_t,2> irq_sp_lr{}, svc_sp_lr{}, abort_sp_lr{}, und_sp_lr{};
 uint32_t spsr_fiq=0,spsr_irq=0,spsr_svc=0,spsr_abt=0,spsr_und=0;
};
class Arm9State {
public:
 std::array<uint32_t,16> r{}; Cpsr cpsr{}; Arm9Banked banked{};
 // ARM946E-S is ARMv5TE; ARMv5TE adds DSP/media-style signed multiply/accumulate operations, not Thumb-2.
 static constexpr bool has_blx=Arm9Features::has_blx, has_clz=Arm9Features::has_clz, has_qadd=Arm9Features::has_qadd, has_thumb2=false;
 uint32_t currentPc()const{return r[15];}
 uint32_t readPc()const{return r[15]+(cpsr.t()?4u:8u);} // ARM ARM: PC operand pipeline bias.
 void writePc(uint32_t address){r[15]=address& (cpsr.t()?~1u:~3u);}
 void setCpsr(uint32_t value); uint32_t getCpsr()const{return cpsr.value;}
 void setMode(ProcessorMode mode); void setThumbMode(bool thumb){cpsr.setFlag(1u<<5,thumb);}
private:
 void saveBank(ProcessorMode); void loadBank(ProcessorMode);
};
}
