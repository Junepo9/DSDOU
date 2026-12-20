#include <catch2/catch_test_macros.hpp>
#include "memory/region.h"
#include "memory/memory_bus.h"
#include "memory/ds_memory_map.h"
#include "cpu/arm9/arm9_state.h"
#include "cpu/arm7/arm7_state.h"
#include "cpu/interpreter/interpreter.h"
#include "cpu/interpreter/thumb_decode.h"
#include "gpu/software_renderer.h"
using namespace dsdou;
namespace {
uint16_t alu(unsigned opcode,unsigned rd=3,unsigned rs=4){return uint16_t(0x4000u|(opcode<<6)|(rs<<3)|rd);}
cpu::interp::StepResult runThumb(cpu::Arm9State& cpu,memory::MemoryBus& bus,uint16_t op,uint32_t pc=0x1000){
 REQUIRE(bus.write16(pc,op,memory::CpuArm9));cpu.setThumbMode(true);cpu.r[15]=pc;
 return cpu::interp::stepArm(cpu,bus,memory::CpuArm9);
}}
TEST_CASE("P11 Thumb ALU decodes and executes all sixteen Format 4 operations","[p11][cpu][thumb]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x1000,ram));cpu::Arm9State c;
 struct Case{unsigned opcode;uint32_t lhs,rhs,expected;bool writes;};
 const Case cases[]={
 {0,0xF0F0u,0x0FF0u,0x00F0u,true},{1,0xAAAAu,0x0F0Fu,0xA5A5u,true},
 {2,1u,4u,16u,true},{3,0x80000000u,4u,0x08000000u,true},{4,0x80000000u,4u,0xF8000000u,true},
 {5,0x7FFFFFFFu,0u,0x80000000u,true},{6,0u,0u,0xFFFFFFFFu,true},{7,0x80000001u,1u,0xC0000000u,true},
 {8,0xF0F0u,0x0FF0u,0x00F0u,false},{9,0u,1u,0xFFFFFFFFu,true},{10,7u,7u,0u,false},
 {11,0x7FFFFFFFu,1u,0x80000000u,false},{12,0xF000u,0x0F0Fu,0xFF0Fu,true},{13,7u,9u,63u,true},
 {14,0xFFFFu,0x0FF0u,0xF00Fu,true},{15,0u,0x0FF0u,0xFFFFF00Fu,true}};
 for(const auto& tc:cases){c=cpu::Arm9State{};c.r[3]=tc.lhs;c.r[4]=tc.rhs;c.cpsr.setFlag(1u<<29,tc.opcode==5);
  REQUIRE(cpu::interp::decodeThumb(alu(tc.opcode)).implemented);
  const auto step=runThumb(c,bus,alu(tc.opcode));INFO("Thumb ALU opcode "<<tc.opcode);
  REQUIRE(step.status==cpu::interp::StepStatus::Ok);if(tc.writes)REQUIRE(c.r[3]==tc.expected);else REQUIRE(c.r[3]==tc.lhs);
  REQUIRE(c.currentPc()==0x1002);REQUIRE(c.readPc()==0x1006);REQUIRE(c.cpsr.t());
 }}
TEST_CASE("P11 Thumb ADC SBC NEG and CMN update arithmetic flags at carry and overflow edges","[p11][cpu][thumb][flags]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x1000,ram));cpu::Arm9State c;
 c.r[3]=0x7FFFFFFFu;c.r[4]=0;c.cpsr.setFlag(1u<<29,true);REQUIRE(runThumb(c,bus,alu(5)).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0x80000000u);REQUIRE(c.cpsr.n());REQUIRE(c.cpsr.v());REQUIRE_FALSE(c.cpsr.c());
 c=cpu::Arm9State{};c.r[3]=0;c.r[4]=0;c.cpsr.setFlag(1u<<29,false);REQUIRE(runThumb(c,bus,alu(6)).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0xFFFFFFFFu);REQUIRE(c.cpsr.n());REQUIRE_FALSE(c.cpsr.c());
 c=cpu::Arm9State{};c.r[3]=0;c.r[4]=0;REQUIRE(runThumb(c,bus,alu(9)).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0);REQUIRE(c.cpsr.z());REQUIRE(c.cpsr.c());
 c=cpu::Arm9State{};c.r[3]=0x7FFFFFFFu;c.r[4]=1;REQUIRE(runThumb(c,bus,alu(11)).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0x7FFFFFFFu);REQUIRE(c.cpsr.n());REQUIRE(c.cpsr.v());
}
TEST_CASE("P11 Anguna fault opcode 0x425B executes as Thumb NEG r3,r3","[p11][cpu][thumb][regression]"){
 auto ram=std::make_shared<memory::RamRegion>(32);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x037FA500u,ram));
 constexpr uint32_t pc=0x037FA50Eu;REQUIRE(bus.write16(pc,0x425Bu,memory::CpuArm9));cpu::Arm9State c;c.setThumbMode(true);c.r[15]=pc;c.r[3]=1;
 const auto step=cpu::interp::stepArm(c,bus,memory::CpuArm9);REQUIRE(step.status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0xFFFFFFFFu);REQUIRE(c.currentPc()==pc+2);REQUIRE(c.readPc()==pc+6);REQUIRE(c.cpsr.n());REQUIRE_FALSE(c.cpsr.c());
}
TEST_CASE("P11 Thumb NEG executes on ARM7 and preserves Thumb state","[p11][cpu][thumb][arm7]"){
 auto ram=std::make_shared<memory::RamRegion>(32);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x2000,ram));REQUIRE(bus.write16(0x2000,alu(9),memory::CpuArm7));
 cpu::Arm7State c;c.setThumbMode(true);c.r[15]=0x2000;c.r[3]=2;c.r[4]=2;REQUIRE(cpu::interp::stepArm(c,bus,memory::CpuArm7).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0xFFFFFFFEu);REQUIRE(c.cpsr.t());REQUIRE(c.currentPc()==0x2002);
}

TEST_CASE("P11 IPCSYNC exchanges flags and raises the remote synchronization IRQ","[p11][ipc][sync]"){
 memory::DsMemoryMap map;REQUIRE(map.ready());
 REQUIRE(map.arm7Bus().write16(0x04000180u,1u<<14,memory::CpuArm7));
 REQUIRE(map.arm9Bus().write16(0x04000180u,(0xAu<<8)|(1u<<13),memory::CpuArm9));
 uint16_t sync7=0,sync9=0;
 REQUIRE(map.arm7Bus().read16(0x04000180u,sync7,memory::CpuArm7));
 REQUIRE((sync7&15u)==0xAu);REQUIRE((sync7&(1u<<14))!=0);
 REQUIRE((map.irqController().readIf(interrupts::CpuId::Arm7)&(1u<<16))!=0);
 REQUIRE(map.arm7Bus().write16(0x04000180u,0x500u,memory::CpuArm7));
 REQUIRE(map.arm9Bus().read16(0x04000180u,sync9,memory::CpuArm9));
 REQUIRE((sync9&15u)==5u);
}
TEST_CASE("P11 IPC FIFO transfers words between CPUs and reports status and edge IRQs","[p11][ipc][fifo]"){
 memory::DsMemoryMap map;REQUIRE(map.ready());
 REQUIRE(map.arm9Bus().write16(0x04000184u,0x8004u,memory::CpuArm9));
 REQUIRE(map.arm7Bus().write16(0x04000184u,0x8400u,memory::CpuArm7));
 uint16_t a9=0,a7=0;
 REQUIRE(map.arm9Bus().read16(0x04000184u,a9,memory::CpuArm9));
 REQUIRE((a9&1u)!=0);REQUIRE((a9&(1u<<15))!=0);
 REQUIRE(map.arm9Bus().write32(0x04000188u,0x12345678u,memory::CpuArm9));
 REQUIRE(map.arm7Bus().read16(0x04000184u,a7,memory::CpuArm7));
 REQUIRE((a7&(1u<<8))==0);REQUIRE((map.irqController().readIf(interrupts::CpuId::Arm7)&(1u<<18))!=0);
 uint32_t received=0;REQUIRE(map.arm7Bus().read32(0x04100000u,received,memory::CpuArm7));
 REQUIRE(received==0x12345678u);
 REQUIRE(map.arm7Bus().read16(0x04000184u,a7,memory::CpuArm7));
 REQUIRE((a7&(1u<<8))!=0);
 REQUIRE((map.irqController().readIf(interrupts::CpuId::Arm9)&(1u<<17))!=0);
}
TEST_CASE("P11 IPC FIFO full and empty accesses set an acknowledgeable error flag","[p11][ipc][errors]"){
 memory::DsMemoryMap map;REQUIRE(map.ready());
 REQUIRE(map.arm9Bus().write16(0x04000184u,0x8000u,memory::CpuArm9));
 for(uint32_t i=0;i<16;++i)REQUIRE(map.arm9Bus().write32(0x04000188u,i+1u,memory::CpuArm9));
 REQUIRE(map.arm9Bus().write32(0x04000188u,0xFFFFFFFFu,memory::CpuArm9));
 uint16_t control=0;REQUIRE(map.arm9Bus().read16(0x04000184u,control,memory::CpuArm9));
 REQUIRE((control&(1u<<1))!=0);REQUIRE((control&(1u<<14))!=0);
 REQUIRE(map.arm9Bus().write16(0x04000184u,0xC000u,memory::CpuArm9));
 REQUIRE(map.arm9Bus().read16(0x04000184u,control,memory::CpuArm9));
 REQUIRE((control&(1u<<14))==0);
}
