#pragma once
#include "../arm9/arm9_state.h"
#include "../arm7/arm7_state.h"
#include "../../memory/memory_bus.h"
namespace dsdou::cpu::interp{
enum class StepStatus{Ok,Branch,Unimplemented,Exception,Abort,InvalidAccess};
struct StepResult{StepStatus status;uint32_t cycles;uint32_t pc;uint32_t raw;uint32_t abortOriginPc=0;uint32_t faultAddress=0;memory::BusAccessType accessType=memory::BusAccessType::None;memory::BusError busError=memory::BusError::None;bool hasBusFault=false;uint32_t originCpsr=0,originSp=0,faultWidth=0;};
StepResult stepArm(Arm9State&,memory::MemoryBus&,memory::AccessKind=memory::CpuArm9);
StepResult stepArm(Arm7State&,memory::MemoryBus&,memory::AccessKind=memory::CpuArm7);
}
