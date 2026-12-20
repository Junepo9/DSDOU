#include <catch2/catch_test_macros.hpp>
#include "memory/region.h"
#include "memory/memory_bus.h"
#include "memory/ds_memory_map.h"
#include "cpu/arm9/arm9_state.h"
#include "cpu/arm7/arm7_state.h"
#include "cpu/interpreter/interpreter.h"
#include "cpu/interpreter/arm_decode.h"
#include "cpu/interpreter/thumb_decode.h"
#include "gpu/software_renderer.h"
#include "app/src/main/cpp/core/emulator.h"
#include "tests/fixtures/synthetic_homebrew.h"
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

TEST_CASE("P11 master brightness registers read back and transform each engine output","[p11][gpu][master-bright]"){
 memory::DsMemoryMap map;REQUIRE(map.ready());
 REQUIRE(map.arm9Bus().write32(0x04000000u,1u<<16,memory::CpuArm9));
 REQUIRE(map.arm9Bus().write32(0x04001000u,1u<<16,memory::CpuArm9));
 REQUIRE(map.arm9Bus().write16(0x0400006Cu,0x4010u,memory::CpuArm9));
 REQUIRE(map.arm9Bus().write16(0x0400106Cu,0x8010u,memory::CpuArm9));
 uint16_t a=0,b=0;REQUIRE(map.arm9Bus().read16(0x0400006Cu,a,memory::CpuArm9));REQUIRE(map.arm9Bus().read16(0x0400106Cu,b,memory::CpuArm9));
 REQUIRE(a==0x4010u);REQUIRE(b==0x8010u);
 gpu::Framebuffer frame;gpu::SoftwareRenderer renderer;
 REQUIRE(renderer.render(map,frame)==gpu::RenderStatus::Rendered);
 REQUIRE(frame.pixels.front()==0xFFFFFFFFu);
 REQUIRE(frame.bottomPixels.front()==0xFF000000u);
}
TEST_CASE("P11 synthetic ARM7 Thumb NEG plus IPCSYNC handshake permits display register initialization","[p11][integration][homebrew]"){
 memory::DsMemoryMap map;REQUIRE(map.ready());
 REQUIRE(map.arm7Bus().write16(0x03800000u,0x425Bu,memory::CpuArm7));
 cpu::Arm7State arm7;arm7.setThumbMode(true);arm7.r[15]=0x03800000u;arm7.r[3]=1u;
 REQUIRE(cpu::interp::stepArm(arm7,map.arm7Bus(),memory::CpuArm7).status==cpu::interp::StepStatus::Ok);
 REQUIRE(arm7.r[3]==0xFFFFFFFFu);
 REQUIRE(map.arm7Bus().write16(0x04000180u,1u<<14,memory::CpuArm7));
 REQUIRE(map.arm9Bus().write16(0x04000180u,(0xAu<<8)|(1u<<13),memory::CpuArm9));
 uint16_t remote=0;REQUIRE(map.arm7Bus().read16(0x04000180u,remote,memory::CpuArm7));REQUIRE((remote&15u)==0xAu);
 REQUIRE((map.irqController().readIf(interrupts::CpuId::Arm7)&(1u<<16))!=0);
 REQUIRE(map.arm9Bus().write32(0x04000000u,1u<<16,memory::CpuArm9));
 REQUIRE(map.arm9Bus().write32(0x04001000u,1u<<16,memory::CpuArm9));
 REQUIRE(map.arm9Bus().write16(0x0400006Cu,0x4010u,memory::CpuArm9));
 uint32_t dispcntA=0,dispcntB=0;uint16_t master=0;
 REQUIRE(map.arm9Bus().read32(0x04000000u,dispcntA,memory::CpuArm9));
 REQUIRE(map.arm9Bus().read32(0x04001000u,dispcntB,memory::CpuArm9));
 REQUIRE(map.arm9Bus().read16(0x0400006Cu,master,memory::CpuArm9));
 REQUIRE(dispcntA==(1u<<16));REQUIRE(dispcntB==(1u<<16));REQUIRE(master==0x4010u);
}
TEST_CASE("P11 unimplemented ARM instruction fail-stops one CPU and records its exception vector","[p11][cpu][exceptions]"){
 auto image=testdata::makeSyntheticHomebrewImage();
 image[0x4000]=0xF0;image[0x4001]=0x00;image[0x4002]=0xF0;image[0x4003]=0xE7; // ARM UDF #0
 Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(image.data(),image.size()));
 REQUIRE(emulator.runFrame()>0);
 const std::string diag=emulator.debugDiagnostics();
 REQUIRE(diag.find("ARM9_LAST_FAULT=Unimplemented instruction")!=std::string::npos);
 REQUIRE(diag.find("ARM9_EXCEPTION_VECTOR=0x00000004")!=std::string::npos);
 REQUIRE(diag.find("ARM7_LAST_FAULT=none")!=std::string::npos);
 REQUIRE(diag.find("ARM9 pc=0x00000004")!=std::string::npos);
 emulator.stop();emulator.shutdown();
}

TEST_CASE("P11 ARM7 decodes conditional MOV with immediate ASR instead of signed multiply","[p11][cpu][arm][decode]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x2000,ram));
 constexpr uint32_t op=0x11A031C3u;
 REQUIRE(cpu::interp::decodeArm(op).kind==cpu::interp::ArmKind::DataProcessing);
 cpu::Arm7State c;c.r[15]=0x2000;c.r[3]=0x80000000u;c.cpsr.value=0x4000009Bu;
 REQUIRE(bus.write32(0x2000,op,memory::CpuArm7));
 auto skipped=cpu::interp::stepArm(c,bus,memory::CpuArm7);
 REQUIRE(skipped.status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[3]==0x80000000u);REQUIRE(c.currentPc()==0x2004);
 c.r[15]=0x2000;c.cpsr.value=0x2000009Bu;
 auto executed=cpu::interp::stepArm(c,bus,memory::CpuArm7);
 REQUIRE(executed.status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[3]==0xF0000000u);REQUIRE(c.currentPc()==0x2004);
}
TEST_CASE("P11 ARM9 CP15 drain write buffer MCR c7 c10 4 is a deterministic synchronization hook","[p11][cpu][cp15]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x2000000,ram));
 constexpr uint32_t op=0xEE070F9Au;
 REQUIRE(cpu::interp::decodeArm(op).kind==cpu::interp::ArmKind::Coprocessor);
 REQUIRE(bus.write32(0x2000000,op,memory::CpuArm9));
 cpu::Arm9State c;c.r[15]=0x2000000;c.r[0]=0;
 const auto step=cpu::interp::stepArm(c,bus,memory::CpuArm9);
 REQUIRE(step.status==cpu::interp::StepStatus::Ok);REQUIRE(c.currentPc()==0x2000004);
}
TEST_CASE("P11 ARM9 CP15 common cache startup maintenance selectors are accepted","[p11][cpu][cp15]"){
 cpu::Arm9State c;
 const uint32_t selectors[]={ (7u<<12)|(5u<<4), (7u<<12)|(5u<<4)|1u,
  (7u<<12)|(6u<<4), (7u<<12)|(6u<<4)|1u, (7u<<12)|(10u<<4)|1u,
  (7u<<12)|(10u<<4)|2u, (7u<<12)|(10u<<4)|4u,
  (7u<<12)|(13u<<4)|1u, (7u<<12)|(14u<<4)|1u, (7u<<12)|(14u<<4)|2u };
 for(uint32_t key:selectors) REQUIRE(c.writeCp15(key,0x02000000u)==cpu::CpuControlStatus::Ok);
}

TEST_CASE("P11 ARM7 conditional MOV and MVN cover immediate LSL LSR ASR and ROR shifts","[p11][cpu][arm][shifts]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x2000,ram));
 struct ShiftCase{unsigned type,amount;uint32_t input,expected;};
 const ShiftCase cases[]={{0,1,0x80000001u,0x00000002u},{1,1,0x80000001u,0x40000000u},{2,3,0x80000001u,0xF0000000u},{3,1,0x80000001u,0xC0000000u}};
 for(const auto&tc:cases){
  const uint32_t op=0x11A00000u|(3u<<12)|(tc.amount<<7)|(tc.type<<5)|3u;
  REQUIRE(bus.write32(0x2000,op,memory::CpuArm7));
  cpu::Arm7State c;c.r[15]=0x2000;c.r[3]=tc.input;c.cpsr.value=0x2000009Bu;
  const auto step=cpu::interp::stepArm(c,bus,memory::CpuArm7);
  REQUIRE(step.status==cpu::interp::StepStatus::Ok);REQUIRE(c.r[3]==tc.expected);
  REQUIRE(c.currentPc()==0x2004);REQUIRE(c.cpsr.value==0x2000009Bu);
 }
 const uint32_t mvn=0x11E00000u|(3u<<12)|(1u<<7)|(3u<<5)|3u;
 REQUIRE(bus.write32(0x2000,mvn,memory::CpuArm7));
 cpu::Arm7State c;c.r[15]=0x2000;c.r[3]=0x80000001u;c.cpsr.value=0x2000009Bu;
 REQUIRE(cpu::interp::stepArm(c,bus,memory::CpuArm7).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[3]==0x3FFFFFFFu);
}

TEST_CASE("P11 ARM9 CP15 c6 protection region registers support MCR/MRC readback and reset","[p11][cpu][cp15][regions]"){
 cpu::Arm9State c;
 for(unsigned i=0;i<8;++i){
  const uint32_t key=(6u<<12)|(i<<4);
  const uint32_t value=(0x02000000u+i*0x1000u)|0x3Fu;
  REQUIRE(c.writeCp15(key,value)==cpu::CpuControlStatus::Ok);
  uint32_t readback=0;REQUIRE(c.readCp15(key,readback)==cpu::CpuControlStatus::Ok);
  REQUIRE(readback==(value&0xFFFFF03Fu));
 }
 c.resetForHomebrew(0x02000000u);
 for(unsigned i=0;i<8;++i){uint32_t value=1;REQUIRE(c.readCp15((6u<<12)|(i<<4),value)==cpu::CpuControlStatus::Ok);REQUIRE(value==0);}
}
TEST_CASE("P11 ARM9 executes exact MCR p15 c6 region-zero opcode without Undefined fault","[p11][cpu][cp15][regions]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x02000000u,ram));
 constexpr uint32_t op=0xEE060F10u;REQUIRE(cpu::interp::decodeArm(op).kind==cpu::interp::ArmKind::Coprocessor);
 REQUIRE(bus.write32(0x02000000u,op,memory::CpuArm9));
 cpu::Arm9State c;c.r[15]=0x02000000u;c.r[0]=0x02012341u;
 const auto step=cpu::interp::stepArm(c,bus,memory::CpuArm9);REQUIRE(step.status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.currentPc()==0x02000004u);uint32_t value=0;
 REQUIRE(c.readCp15(6u<<12,value)==cpu::CpuControlStatus::Ok);REQUIRE(value==0x02012001u);
}


TEST_CASE("P11 bus abort preserves faulting PC opcode access and address across exception entry","[p11][cpu][abort-origin]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x2000,ram));
 constexpr uint32_t ldr=0xE5901000u,str=0xE5801000u;
 REQUIRE(bus.write32(0x2000,ldr,memory::CpuArm7));REQUIRE(bus.write32(0x2004,str,memory::CpuArm7));
 cpu::Arm7State readCpu;readCpu.r[15]=0x2000;readCpu.r[0]=0x08000000u;
 auto readAbort=cpu::interp::stepArm(readCpu,bus,memory::CpuArm7);
 REQUIRE(readAbort.status==cpu::interp::StepStatus::Abort);REQUIRE(readAbort.abortOriginPc==0x2000u);
 REQUIRE(readAbort.raw==ldr);REQUIRE(readAbort.accessType==memory::BusAccessType::Read);REQUIRE(readAbort.faultAddress==0x08000000u);
 REQUIRE(readAbort.hasBusFault);REQUIRE(readAbort.pc==0x10u);REQUIRE(readCpu.currentPc()==0x10u);
 cpu::Arm7State writeCpu;writeCpu.r[15]=0x2004;writeCpu.r[0]=0x08000004u;
 auto writeAbort=cpu::interp::stepArm(writeCpu,bus,memory::CpuArm7);
 REQUIRE(writeAbort.status==cpu::interp::StepStatus::Abort);REQUIRE(writeAbort.abortOriginPc==0x2004u);
 REQUIRE(writeAbort.raw==str);REQUIRE(writeAbort.accessType==memory::BusAccessType::Write);REQUIRE(writeAbort.faultAddress==0x08000004u);
 REQUIRE(writeAbort.hasBusFault);REQUIRE(writeAbort.pc==0x10u);REQUIRE(writeCpu.currentPc()==0x10u);
 cpu::Arm7State fetchCpu;fetchCpu.r[15]=0x08000000u;
 auto fetchAbort=cpu::interp::stepArm(fetchCpu,bus,memory::CpuArm7);
 REQUIRE(fetchAbort.status==cpu::interp::StepStatus::Abort);REQUIRE(fetchAbort.abortOriginPc==0x08000000u);
 REQUIRE(fetchAbort.accessType==memory::BusAccessType::Fetch);REQUIRE(fetchAbort.faultAddress==0x08000000u);
 REQUIRE(fetchAbort.hasBusFault);REQUIRE(fetchAbort.pc==0x0Cu);REQUIRE(fetchCpu.currentPc()==0x0Cu);
}

TEST_CASE("P11 starting a new ROM clears prior abort origin and CPU fault diagnostics","[p11][diagnostics][lifecycle]"){
 auto faultImage=testdata::makeSyntheticHomebrewImage();
 faultImage[0x4000]=0xF0;faultImage[0x4001]=0x00;faultImage[0x4002]=0xF0;faultImage[0x4003]=0xE7; // ARM UDF #0
 Emulator emulator;REQUIRE(emulator.init());REQUIRE(emulator.startImage(faultImage.data(),faultImage.size()));
 REQUIRE(emulator.runFrame()>0);
 const std::string failed=emulator.debugDiagnostics();
 REQUIRE(failed.find("ARM9_LAST_FAULT=Unimplemented instruction")!=std::string::npos);
 auto cleanImage=testdata::makeSyntheticHomebrewImage();
 REQUIRE(emulator.startImage(cleanImage.data(),cleanImage.size()));
 const std::string restarted=emulator.debugDiagnostics();
 REQUIRE(restarted.find("ARM9_ABORT_ACCESS_TYPE=none")!=std::string::npos);
 REQUIRE(restarted.find("ARM7_ABORT_ACCESS_TYPE=none")!=std::string::npos);
 REQUIRE(restarted.find("ARM9_LAST_FAULT=none")!=std::string::npos);
 REQUIRE(restarted.find("ARM7_LAST_FAULT=none")!=std::string::npos);
 emulator.stop();emulator.shutdown();
}


TEST_CASE("P12 ARM9 executes exact MCR and MRC p15 c3 write-buffer control with reset readback","[p12][cpu][cp15]"){
 auto ram=std::make_shared<memory::RamRegion>(64);memory::MemoryBus bus(memory::AlignmentPolicy::Allow);REQUIRE(bus.map(0x02000000u,ram));
 constexpr uint32_t mcr=0xEE030F10u,mrc=0xEE131F10u;
 REQUIRE(bus.write32(0x02000000u,mcr,memory::CpuArm9));REQUIRE(bus.write32(0x02000004u,mrc,memory::CpuArm9));
 cpu::Arm9State c;c.r[15]=0x02000000u;c.r[0]=0xFFFFFFA5u;
 REQUIRE(cpu::interp::stepArm(c,bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 c.r[1]=0;REQUIRE(cpu::interp::stepArm(c,bus,memory::CpuArm9).status==cpu::interp::StepStatus::Ok);
 REQUIRE(c.r[1]==0xA5u);
 c.resetForHomebrew(0x02000000u);uint32_t value=1;
 REQUIRE(c.readCp15(3u<<12,value)==cpu::CpuControlStatus::Ok);REQUIRE(value==0);
}
TEST_CASE("P12 ARM946E-S common startup CP15 selectors are accepted and retained","[p12][cpu][cp15]"){
 cpu::Arm9State c;uint32_t value=0;
 REQUIRE(c.writeCp15(1u<<12,0x0000D085u)==cpu::CpuControlStatus::Ok);
 REQUIRE(c.readCp15(1u<<12,value)==cpu::CpuControlStatus::Ok);
 REQUIRE(value==((0x0000D085u&0x000FF087u)|0x78u));
 struct RegisterCase{uint32_t selector,value,mask;};
 const RegisterCase retained[]={
  {(2u<<12),0xA50000FFu,0xFFu},{(2u<<12)|1u,0xA500005Au,0xFFu},
  {(3u<<12),0xA50000A5u,0xFFu},
  {(5u<<12),0x12345678u,0xFFFFu},{(5u<<12)|1u,0x87654321u,0xFFFFu},
  {(5u<<12)|2u,0x12345678u,0xFFFFFFFFu},{(5u<<12)|3u,0x87654321u,0xFFFFFFFFu},
  {(9u<<12),0xFFFFFFFFu,0x80000003u},{(9u<<12)|1u,0xFFFFFFFFu,0x80000003u}
 };
 for(const auto&reg:retained){
  REQUIRE(c.writeCp15(reg.selector,reg.value)==cpu::CpuControlStatus::Ok);
  REQUIRE(c.readCp15(reg.selector,value)==cpu::CpuControlStatus::Ok);
  REQUIRE(value==(reg.value&reg.mask));
 }
 const uint32_t cacheOps[]={
  (7u<<12)|(5u<<4),(7u<<12)|(5u<<4)|1u,(7u<<12)|(5u<<4)|2u,
  (7u<<12)|(5u<<4)|4u,(7u<<12)|(5u<<4)|6u,
  (7u<<12)|(6u<<4),(7u<<12)|(6u<<4)|1u,(7u<<12)|(6u<<4)|2u,
  (7u<<12)|(7u<<4),(7u<<12)|(7u<<4)|1u,(7u<<12)|(7u<<4)|2u,
  (7u<<12)|(10u<<4)|1u,(7u<<12)|(10u<<4)|2u,
  (7u<<12)|(10u<<4)|4u,(7u<<12)|(11u<<4)|1u,(7u<<12)|(11u<<4)|2u,
  (7u<<12)|(13u<<4)|1u,(7u<<12)|(14u<<4)|1u,(7u<<12)|(14u<<4)|2u,
  (7u<<12)|(15u<<4)|1u,(7u<<12)|(15u<<4)|2u
 };
 for(uint32_t selector:cacheOps) REQUIRE(c.writeCp15(selector,0x02000000u)==cpu::CpuControlStatus::Ok);
 c.resetForHomebrew(0x02000000u);
 for(const auto&reg:retained){value=1;REQUIRE(c.readCp15(reg.selector,value)==cpu::CpuControlStatus::Ok);REQUIRE(value==0);}
}
TEST_CASE("P12 ARM7 IRQ registers accept halfword accesses and remain CPU-local","[p12][irq][arm7]"){
 memory::DsMemoryMap map;REQUIRE(map.ready());
 auto& bus7=map.arm7Bus();auto& bus9=map.arm9Bus();uint32_t value=0;uint16_t half=0;
 REQUIRE(bus7.write16(0x04000208u,1u,memory::CpuArm7));
 REQUIRE(bus7.read16(0x04000208u,half,memory::CpuArm7));REQUIRE(half==1u);
 REQUIRE(bus7.write32(0x04000210u,0xABCD0000u,memory::CpuArm7));
 REQUIRE(bus7.write16(0x04000210u,1u<<3,memory::CpuArm7));
 REQUIRE(bus7.read32(0x04000210u,value,memory::CpuArm7));REQUIRE(value==0xABCD0008u);
 map.irqController().raise(interrupts::CpuId::Arm7,(1u<<3)|(1u<<20));
 REQUIRE(bus7.read16(0x04000214u,half,memory::CpuArm7));REQUIRE(half==(1u<<3));
 REQUIRE(bus7.write16(0x04000214u,1u<<3,memory::CpuArm7));
 REQUIRE(bus7.read32(0x04000214u,value,memory::CpuArm7));REQUIRE(value==(1u<<20));
 REQUIRE(bus9.read32(0x04000208u,value,memory::CpuArm9));REQUIRE(value==0);
 REQUIRE(bus9.read32(0x04000210u,value,memory::CpuArm9));REQUIRE(value==0);
}
TEST_CASE("P12 ARM7 Thumb STRH irqInit write to IME completes without Data Abort","[p12][irq][arm7][thumb]"){
 memory::DsMemoryMap map;REQUIRE(map.ready());
 constexpr uint32_t pc=0x03800000u;
 REQUIRE(map.arm7Bus().write16(pc,0x801Au,memory::CpuArm7));
 cpu::Arm7State arm7;arm7.setThumbMode(true);arm7.r[15]=pc;arm7.r[2]=1u;arm7.r[3]=0x04000208u;
 const auto step=cpu::interp::stepArm(arm7,map.arm7Bus(),memory::CpuArm7);
 REQUIRE(step.status==cpu::interp::StepStatus::Ok);REQUIRE(step.raw==0x801Au);
 uint32_t ime=0;REQUIRE(map.arm7Bus().read32(0x04000208u,ime,memory::CpuArm7));REQUIRE(ime==1u);
}
