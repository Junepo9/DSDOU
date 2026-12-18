#include "smoke_test.h"
#include "cpu/interpreter/interpreter.h"
#include "loader/homebrew_loader.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include "memory/region.h"
#include "memory/memory_bus.h"

namespace dsdou {
namespace {
bool runSyntheticThumbSmoke(HomebrewSmokeResult& result){
 auto ram=std::make_shared<memory::RamRegion>(256);
 memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
 if(!bus.map(0x1000,ram))return false;
 const uint16_t program[]={0x2007,0x2105,0x1842,0x3A02,0x2A0A,0x601A,0x681C,0x2542,0xE7FE};
 for(unsigned i=0;i<sizeof(program)/sizeof(program[0]);++i)
  if(!bus.write16(0x1000+i*2,program[i],memory::CpuArm9))return false;
 cpu::Arm9State cpu;cpu.setThumbMode(true);cpu.r[15]=0x1000;cpu.r[3]=0x1080;
 bool loop=false;
 for(unsigned i=0;i<9;++i){
  const auto step=cpu::interp::stepArm(cpu,bus,memory::CpuArm9);
  ++result.thumbInstructionsExecuted;
  if(i==8){loop=step.status==cpu::interp::StepStatus::Branch&&cpu.currentPc()==0x1010;}
  else if(step.status!=cpu::interp::StepStatus::Ok)return false;
 }
 uint32_t stored=0;if(!bus.read32(0x1080,stored,memory::CpuArm9))return false;
 result.thumbFinalPc=cpu.currentPc();result.thumbStoredValue=stored;
 return loop&&cpu.r[0]==7&&cpu.r[1]==5&&cpu.r[2]==10&&cpu.r[4]==10&&cpu.r[5]==0x42&&cpu.cpsr.z()&&stored==10;
}
}
HomebrewSmokeResult runHomebrewBootSmokeTest(){
 HomebrewSmokeResult result{};
 const auto image=testdata::makeSyntheticHomebrewImage();
 loader::HomebrewMachine machine;
 const auto loaded=loader::loadHomebrewImage(image.data(),image.size(),machine);
 if(!loaded||!machine.ready())return result;
 if(machine.arm9.getCpsr()!=0xD3||machine.arm7.getCpsr()!=0xD3)return result;
 if(machine.arm9.r[13]!=0x02400000u||machine.arm7.r[13]!=0x03810000u)return result;

 const uint32_t loopAddress=machine.header.arm9.entryAddress+9u*4u;
 bool loopReached=false;
 for(uint32_t count=0;count<16;++count){
  const auto step=cpu::interp::stepArm(machine.arm9,machine.arm9Bus(),memory::CpuArm9);
  ++result.instructionsExecuted;
  if(step.status==cpu::interp::StepStatus::Branch&&step.pc==loopAddress&&machine.arm9.currentPc()==loopAddress){
   loopReached=true;break;
  }
  if(step.status!=cpu::interp::StepStatus::Ok)return result;
 }
 if(!loopReached)return result;

 uint32_t stored=0,arm7First=0;
 if(!machine.arm9Bus().read32(0x02000100u,stored,memory::CpuArm9))return result;
 if(!machine.arm7Bus().read32(machine.header.arm7.entryAddress,arm7First,memory::CpuArm7))return result;
 result.arm9Registers={machine.arm9.r[0],machine.arm9.r[1],machine.arm9.r[2],machine.arm9.r[3],machine.arm9.r[4],machine.arm9.r[5]};
 result.finalPc=machine.arm9.currentPc();
 result.arm7Entry=machine.arm7.currentPc();
 result.storedValue=stored;
 result.thumbSmokePassed=runSyntheticThumbSmoke(result);\n result.success=result.thumbSmokePassed&&result.instructionsExecuted==10&&loopReached&&
  result.arm9Registers[0]==7&&result.arm9Registers[1]==5&&
  result.arm9Registers[2]==12&&result.arm9Registers[3]==0x02000100u&&
  result.arm9Registers[4]==12&&result.arm9Registers[5]==0x42&&
  stored==12&&result.finalPc==loopAddress&&result.arm7Entry==0x03800000u&&
  arm7First==0xE3A00003u;
 return result;
}
bool nativeSmokeTestCore(){try{return runHomebrewBootSmokeTest().success;}catch(...){return false;}}
}
