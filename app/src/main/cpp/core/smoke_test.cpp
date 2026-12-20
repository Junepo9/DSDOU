#include "smoke_test.h"
#include "cpu/interpreter/interpreter.h"
#include <algorithm>
#include "loader/homebrew_loader.h"
#include "tests/fixtures/synthetic_homebrew.h"
#include "memory/region.h"
#include "memory/memory_bus.h"
#include "memory/ds_memory_map.h"
#include "scheduler/deterministic_scheduler.h"
#include "bios/bios_hle.h"
#include "gpu/software_renderer.h"
#include "display/display_timing.h"
#include "emulator.h"
#include "cpu/interpreter/interpreter.h"

namespace dsdou {
namespace {
bool runSyntheticThumbSmoke(HomebrewSmokeResult& result){
 auto ram=std::make_shared<memory::RamRegion>(256);
 memory::MemoryBus bus(memory::AlignmentPolicy::Allow);
 if(!bus.map(0x1000,ram))return false;
 const uint16_t program[]={0x2007,0x2105,0x1842,0x3A02,0x2542,0x2A0A,0x601A,0x681C,0xE7FE};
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
 result.thumbSmokePassed=runSyntheticThumbSmoke(result);
 result.success=result.thumbSmokePassed&&result.instructionsExecuted==10&&loopReached&&
  result.arm9Registers[0]==7&&result.arm9Registers[1]==5&&
  result.arm9Registers[2]==12&&result.arm9Registers[3]==0x02000100u&&
  result.arm9Registers[4]==12&&result.arm9Registers[5]==0x42&&
  stored==12&&result.finalPc==loopAddress&&result.arm7Entry==0x03800000u&&
  arm7First==0xE3A00003u;
 return result;
}

bool runP4HardwareSmoke(){
 memory::DsMemoryMap map;if(!map.ready())return false;
 auto& bus=map.arm9Bus();
 if(!bus.write32(0x02000000,0x11223344,memory::CpuArm9)||
    !bus.write32(0x02000004,0x55667788,memory::CpuArm9)||
    !bus.write32(0x02000008,0xA1B2C3D4,memory::CpuArm9))return false;
 // Channel 0 immediate copy, channel 1 waits for the injected VBlank placeholder.
 if(!bus.write32(0x040000B0,0x02000000,memory::CpuArm9)||
    !bus.write32(0x040000B4,0x02000010,memory::CpuArm9)||
    !bus.write32(0x040000B8,(1u<<31)|(1u<<30)|(1u<<26)|2u,memory::CpuArm9))return false;
 if(!bus.write32(0x040000BC,0x02000008,memory::CpuArm9)||
    !bus.write32(0x040000C0,0x02000018,memory::CpuArm9)||
    !bus.write32(0x040000C4,(1u<<31)|(1u<<30)|(1u<<26)|(1u<<27)|1u,memory::CpuArm9))return false;
 if(!bus.write16(0x04000100,0xFFFE,memory::CpuArm9)||
    !bus.write16(0x04000102,0x00C0,memory::CpuArm9))return false;
 constexpr uint32_t irqMask=1u|(1u<<3)|(1u<<8)|(1u<<9);
 if(!bus.write32(0x04000210,irqMask,memory::CpuArm9)||
    !bus.write32(0x04000208,1,memory::CpuArm9))return false;
 scheduler::DeterministicScheduler clock;
 clock.addTickListener([&](uint64_t ticks){map.arm9Timers().advanceMasterTicks(ticks);});
 clock.scheduleAt(4,[&]{map.irqController().raise(interrupts::CpuId::Arm9,1u);map.arm9Dma().trigger(peripherals::DmaStartEvent::VBlank);});
 clock.stepInstructionPair([]{return 4u;},[]{return 0u;});
 const uint32_t expectedFlags=irqMask;
 if(clock.now()!=4||clock.dispatchedEvents()!=1||
    map.irqController().readIf(interrupts::CpuId::Arm9)!=expectedFlags||
    !map.irqController().irqAsserted(interrupts::CpuId::Arm9))return false;
 uint32_t copied0=0,copied1=0,eventCopy=0;
 if(!bus.read32(0x02000010,copied0,memory::CpuArm9)||
    !bus.read32(0x02000014,copied1,memory::CpuArm9)||
    !bus.read32(0x02000018,eventCopy,memory::CpuArm9))return false;
 if(copied0!=0x11223344||copied1!=0x55667788||eventCopy!=0xA1B2C3D4)return false;
 std::array<uint32_t,16> regs{};
 regs[0]=0;regs[1]=1;
 if(!bus.write32(bios::BiosHle::irqCheckAddress(interrupts::CpuId::Arm9),1u,memory::CpuArm9)||
    bios::BiosHle::execute(0x04,regs,bus,memory::CpuArm9,map.irqController()).status!=bios::HleStatus::Handled)return false;
 regs[0]=100;regs[1]=7;
 if(bios::BiosHle::execute(0x09,regs,bus,memory::CpuArm9,map.irqController()).status!=bios::HleStatus::Handled||regs[0]!=14||regs[1]!=2)return false;
 // Synthetic ARM SWI CpuSet enters SVC and is handled by the separate HLE dispatcher.
 if(!bus.write32(0x02001000,0xEF0B0000,memory::CpuArm9)||
    !bus.write16(0x02001004,0xDF0D,memory::CpuArm9))return false;
 cpu::Arm9State cpu;cpu.resetForHomebrew(0x02001000);
 cpu.r[0]=0x02000000;cpu.r[1]=0x02000020;cpu.r[2]=(1u<<26)|2u;
 auto armTrap=cpu::interp::stepArm(cpu,bus,memory::CpuArm9);
 if(armTrap.status!=cpu::interp::StepStatus::Exception||
    cpu.enterException(cpu::ExceptionKind::SoftwareInterrupt)!=cpu::ExceptionEntryStatus::Entered)return false;
 if(bios::BiosHle::execute(uint8_t((armTrap.raw>>16)&0xFF),cpu.r,bus,memory::CpuArm9,map.irqController()).status!=bios::HleStatus::Handled||cpu.returnFromSwi()!=cpu::ExceptionReturnStatus::Returned)return false;
 uint32_t swiCopy=0;if(!bus.read32(0x02000020,swiCopy,memory::CpuArm9)||swiCopy!=0x11223344)return false;
 // Thumb SWI Sqrt uses the same exception/HLE boundary and preserves Thumb return address.
 cpu.setThumbMode(true);cpu.r[15]=0x02001004;cpu.r[0]=81;
 auto thumbTrap=cpu::interp::stepArm(cpu,bus,memory::CpuArm9);
 if(thumbTrap.status!=cpu::interp::StepStatus::Exception||
    cpu.enterException(cpu::ExceptionKind::SoftwareInterrupt)!=cpu::ExceptionEntryStatus::Entered)return false;
 if(bios::BiosHle::execute(uint8_t(thumbTrap.raw&0xFF),cpu.r,bus,memory::CpuArm9,map.irqController()).status!=bios::HleStatus::Handled||cpu.r[0]!=9||cpu.returnFromSwi()!=cpu::ExceptionReturnStatus::Returned)return false;
 cpu.cpsr.setFlag(1u<<7,false);
 if(!map.irqController().dispatchIfUnmasked(interrupts::CpuId::Arm9,cpu.cpsr.i(),[&]{cpu.enterException(cpu::ExceptionKind::Irq);})||
    cpu.cpsr.mode()!=cpu::ProcessorMode::Irq||cpu.returnFromIrq()!=cpu::ExceptionReturnStatus::Returned)return false;
 return true;
}


bool runP5DisplaySmoke(){
 Emulator emulator;if(!emulator.init())return false;
 const auto image=testdata::makeSyntheticP5HomebrewImage();
 if(!emulator.startImage(image.data(),image.size())||emulator.runFrame()!=1)return false;
 if(emulator.debugArm9Instructions()==0||emulator.debugArm7Instructions()==0||
    emulator.debugArm9Mode()!=cpu::ProcessorMode::Supervisor||(emulator.debugArm9If()&1u)!=0||emulator.debugArm9Pc()==0x18u)return false;
 for(uint32_t pixel:emulator.framebuffer().pixels)if(pixel!=0xFFFF0000u)return false;
 return true;
}

namespace {
uint64_t hashPixels(const std::vector<uint32_t>& pixels){
 uint64_t hash=1469598103934665603ull;
 for(uint32_t pixel:pixels){hash^=pixel;hash*=1099511628211ull;}
 return hash;
}
bool runP6DisplayInputSmoke(){
 Emulator emulator;if(!emulator.init())return false;
 emulator.setInput(0x11u,0,false,0x800,0x800);
 const auto image=testdata::makeSyntheticP6HomebrewImage();
 if(!emulator.startImage(image.data(),image.size())||emulator.runFrame()!=1)return false;
 uint32_t keyReadback=0;
 if(!emulator.debugReadArm9Memory32(0x02000100u,keyReadback)||keyReadback!=0xEEu)return false;
 if(emulator.debugArm9Mode()!=cpu::ProcessorMode::Supervisor||(emulator.debugArm9If()&1u)!=0||emulator.debugArm9Pc()==0x18u)return false;
 const auto&frame=emulator.framebuffer();
 if(frame.width!=256||frame.height!=192||frame.pixels.size()!=256u*192u||frame.bottomPixels.size()!=256u*192u)return false;
 for(uint32_t pixel:frame.pixels)if(pixel!=0xFF00FF00u)return false;
 for(uint32_t pixel:frame.bottomPixels)if(pixel!=0xFF0000FFu)return false;
 return hashPixels(frame.pixels)==15735726055021216643ull&&
        hashPixels(frame.bottomPixels)==12123984889228346243ull;
}
}
bool runP7IntegrationSmoke(){
 try{
  const auto image=testdata::makeSyntheticP7HomebrewImage();
  loader::HomebrewMachine machine;
  if(!loader::loadHomebrewImage(image.data(),image.size(),machine)||!machine.ready())return false;
  const auto file=machine.nitroRom.readFile("/test.bin");
  if(!file||file->size()!=4||(*file)[0]!=0x11||(*file)[3]!=0x44)return false;
  if(!machine.loadOverlay(7))return false;
  uint32_t overlay=0,bss=1;
  if(!machine.arm9Bus().read32(0x02001000u,overlay,memory::CpuArm9)||overlay!=0x44332211u)return false;
  if(!machine.arm9Bus().read32(0x02001004u,bss,memory::CpuArm9)||bss!=0)return false;

  auto& arm9=machine.arm9Bus();
  auto& arm7=machine.arm7Bus();
  if(!arm9.write32(0x040001A4,0x81000000u,memory::CpuArm9)||
     !arm9.write32(0x040001A8,0x880000B7u,memory::CpuArm9)||
     !arm9.write32(0x040001AC,0,memory::CpuArm9))return false;
  uint32_t cardWord=0;
  if(!arm9.read32(0x04100010,cardWord,memory::CpuArm9)||cardWord!=0x44332211u)return false;

  if(!arm7.write16(0x040001A0,0xA040u,memory::CpuArm7)||
     !arm7.write8(0x040001A2,0x06,memory::CpuArm7)||
     !arm7.write16(0x040001A0,0xA000u,memory::CpuArm7)||
     !arm7.write16(0x040001A0,0xA040u,memory::CpuArm7)||
     !arm7.write8(0x040001A2,0x02,memory::CpuArm7)||
     !arm7.write8(0x040001A2,0,memory::CpuArm7)||
     !arm7.write8(0x040001A2,0x20,memory::CpuArm7)||
     !arm7.write8(0x040001A2,0xA5,memory::CpuArm7)||
     !arm7.write16(0x040001A0,0xA000u,memory::CpuArm7))return false;
  if(machine.memoryMap->backup().read(0x20)!=0xA5)return false;

  for(unsigned i=0;i<32;++i)if(!arm7.write8(0x02000200u+i,uint8_t(i*9u),memory::CpuArm7))return false;
  if(!arm7.write16(0x04000500,0x807Fu,memory::CpuArm7)||
     !arm7.write32(0x04000404,0x02000200u,memory::CpuArm7)||
     !arm7.write16(0x04000408,0xFF00u,memory::CpuArm7)||
     !arm7.write16(0x0400040A,0,memory::CpuArm7)||
     !arm7.write32(0x0400040C,4,memory::CpuArm7)||
     !arm7.write32(0x04000400,0x8800007Fu,memory::CpuArm7))return false;
  scheduler::DeterministicScheduler clock;
  clock.addTickListener([&](uint64_t ticks){machine.memoryMap->spu().advanceSchedulerTicks(ticks);});
  clock.stepInstructionPair([]{return 4096u;},[]{return 0u;});
  const auto pcm=machine.memoryMap->spu().takeStereoSamples();
  if(clock.now()!=4096||pcm.size()<2||!machine.memoryMap->spu().channelActive(0))return false;
  uint64_t hash=1469598103934665603ull;bool audible=false;
  for(int16_t sample:pcm){hash^=uint16_t(sample)&0xFFu;hash*=1099511628211ull;hash^=uint16_t(sample)>>8;hash*=1099511628211ull;audible=audible||sample!=0;}
  if(!audible||hash==0)return false;
  return true;
 }catch(...){return false;}
}
bool runP8IntegrationSmoke(){
 try{
  const auto image=testdata::makeSyntheticP7HomebrewImage();
  loader::HomebrewMachine machine;
  if(!loader::loadHomebrewImage(image.data(),image.size(),machine)||!machine.ready())return false;
  if(!machine.loadArm7Overlay(8))return false;
  uint32_t arm7Code=0,arm7Bss=1;
  if(!machine.arm7Bus().read32(0x03800020,arm7Code,memory::CpuArm7)||
     !machine.arm7Bus().read32(0x03800024,arm7Bss,memory::CpuArm7)||
     arm7Code!=0x44332211u||arm7Bss!=0)return false;

  auto& bus=machine.arm9Bus();constexpr uint32_t pc=0x02002000u;
  const uint32_t program[]={0xE8A00006u,0xE8B30030u,0xE0060291u,0xE10F7000u,0xEE108F10u,0xE1DA90B2u};
  for(unsigned i=0;i<6;++i)if(!bus.write32(pc+i*4u,program[i],memory::CpuArm9))return false;
  if(!bus.write16(0x02002122u,0xA55Au,memory::CpuArm9))return false;
  auto& cpu=machine.arm9;cpu.resetForHomebrew(pc);
  cpu.r[0]=0x02002100u;cpu.r[1]=7;cpu.r[2]=9;cpu.r[3]=0x02002100u;cpu.r[10]=0x02002120u;
  for(unsigned i=0;i<6;++i)if(cpu::interp::stepArm(cpu,bus,memory::CpuArm9).status!=cpu::interp::StepStatus::Ok)return false;
  if(cpu.r[0]!=0x02002108u||cpu.r[4]!=7||cpu.r[5]!=9||cpu.r[6]!=63||
     cpu.r[7]!=0xD3u||cpu.r[8]!=0x41059461u||cpu.r[9]!=0xA55Au)return false;
  uint32_t cp15Value=0;
  if(cpu.writeCp15((1u<<12),0x00053078u)!=cpu::CpuControlStatus::Ok||
     cpu.readCp15((1u<<12),cp15Value)!=cpu::CpuControlStatus::Ok||cp15Value!=0x00053078u||
     cpu.writeCp15((9u<<12)|(1u<<4),0x027C001Bu)!=cpu::CpuControlStatus::Ok||
     cpu.readCp15((9u<<12)|(1u<<4),cp15Value)!=cpu::CpuControlStatus::Ok||cp15Value!=0x027C001Bu)return false;
  const uint32_t savedCpsr=cpu.getCpsr();cpu.r[15]=pc+24;
  if(cpu.enterException(cpu::ExceptionKind::DataAbort)!=cpu::ExceptionEntryStatus::Entered||
     cpu.currentPc()!=0xFFFF0010u||
     cpu.returnFromException(cpu::ExceptionKind::DataAbort)!=cpu::ExceptionReturnStatus::Returned||
     cpu.currentPc()!=pc+24||cpu.getCpsr()!=savedCpsr)return false;

  if(!bus.write32(0x02002200u,0x00000610u,memory::CpuArm9)||
     !bus.write8(0x02002204u,0x20,memory::CpuArm9)||
     !bus.write8(0x02002205u,'A',memory::CpuArm9)||
     !bus.write8(0x02002206u,'B',memory::CpuArm9)||
     !bus.write8(0x02002207u,0x10,memory::CpuArm9)||
     !bus.write8(0x02002208u,0x01,memory::CpuArm9))return false;
  std::array<uint32_t,16> regs{};regs[0]=0x02002200u;regs[1]=0x02002240u;
  if(bios::BiosHle::execute(0x11,regs,bus,memory::CpuArm9,machine.memoryMap->irqController()).status!=bios::HleStatus::Handled)return false;
  const char expected[]="ABABAB";
  for(unsigned i=0;i<6;++i){uint8_t v=0;if(!bus.read8(0x02002240u+i,v,memory::CpuArm9)||v!=uint8_t(expected[i]))return false;}

  machine.memoryMap->arm9Dma().writeSource(3,0x04100010u);
  machine.memoryMap->arm9Dma().writeDestination(3,0x02002300u);
  machine.memoryMap->arm9Dma().writeControl(3,0x80000000u|(5u<<27)|(1u<<26)|(2u<<23)|2u);
  if(!bus.write32(0x040001A4u,0x81000000u,memory::CpuArm9)||
     !bus.write32(0x040001A8u,0x880000B7u,memory::CpuArm9)||
     !bus.write32(0x040001ACu,0,memory::CpuArm9))return false;
  uint32_t dma0=0,dma1=0;
  if(!bus.read32(0x02002300u,dma0,memory::CpuArm9)||
     !bus.read32(0x02002304u,dma1,memory::CpuArm9)||
     dma0!=0x44332211u||dma1!=0u)return false;

  auto saveImage=image;std::copy_n("FLASH1M_V",9,saveImage.begin()+0x100);
  memory::DsMemoryMap saveMap;saveMap.setSaveDirectory("files/dsdou/p8-integration-saves");
  if(!saveMap.loadCartridgeImage(saveImage.data(),saveImage.size())||
     saveMap.backup().type()!=p7::BackupType::Flash||saveMap.backup().size()!=131072)return false;
  memory::DsMemoryMap eepromMap;eepromMap.setSaveDirectory("files/dsdou/p8-integration-eeprom");
  if(!eepromMap.loadCartridgeImage(image.data(),image.size())||
     eepromMap.backup().type()!=p7::BackupType::Eeprom||eepromMap.backup().size()!=8192)return false;
  auto& a7=eepromMap.arm7Bus();
  if(!a7.write16(0x040001A0u,0xA040u,memory::CpuArm7)||
     !a7.write8(0x040001A2u,0x06,memory::CpuArm7)||
     !a7.write16(0x040001A0u,0xA000u,memory::CpuArm7)||
     !a7.write16(0x040001A0u,0xA040u,memory::CpuArm7)||
     !a7.write8(0x040001A2u,0x02,memory::CpuArm7)||
     !a7.write8(0x040001A2u,0,memory::CpuArm7)||
     !a7.write8(0x040001A2u,0x20,memory::CpuArm7)||
     !a7.write8(0x040001A2u,0xA5,memory::CpuArm7)||
     !a7.write16(0x040001A0u,0xA000u,memory::CpuArm7)||
     eepromMap.backup().read(0x20)!=0xA5u)return false;
  return true;
 }catch(...){return false;}
}
bool runP9IntegrationSmoke(uint64_t* topHashOut,uint64_t* bottomHashOut){
 try{
  const auto image=testdata::makeSyntheticP9HomebrewImage();
  loader::HomebrewMachine machine;
  if(!loader::loadHomebrewImage(image.data(),image.size(),machine)||!machine.ready())return false;
  auto& bus=machine.arm9Bus();
  // Engine A: affine BG2/BG3, BG2 mosaic, WIN0 selection and a transparent 3D clear plane.
  if(!bus.write8(0x04000240u,0x81u,memory::CpuArm9)||
     !bus.write8(0x04000248u,0x81u,memory::CpuArm9))return false; // A -> Engine A BG, H -> Engine B BG
  if(!bus.write16(0x0400000Cu,1u|(1u<<2)|(1u<<6)|(1u<<8)|(1u<<13),memory::CpuArm9)||
     !bus.write16(0x0400000Eu,2u|(2u<<2)|(2u<<8),memory::CpuArm9))return false;
  for(const uint32_t base:{0x04000020u,0x04000030u}){
   if(!bus.write16(base,0x0100u,memory::CpuArm9)||
      !bus.write16(base+2u,0,memory::CpuArm9)||
      !bus.write16(base+4u,0,memory::CpuArm9)||
      !bus.write16(base+6u,0x0100u,memory::CpuArm9)||
      !bus.write32(base+8u,0,memory::CpuArm9)||
      !bus.write32(base+12u,0,memory::CpuArm9))return false;
  }
  if(!bus.write16(0x06000800u,0,memory::CpuArm9)||
     !bus.write16(0x06001000u,0,memory::CpuArm9)||
     !bus.write16(0x05000002u,0x001Fu,memory::CpuArm9)||
     !bus.write16(0x05000004u,0x03E0u,memory::CpuArm9))return false;
  for(unsigned i=0;i<16;++i){
   if(!bus.write32(0x06004000u+i*4u,0x01010101u,memory::CpuArm9)||
      !bus.write32(0x06008000u+i*4u,0x02020202u,memory::CpuArm9))return false;
  }
  if(!bus.write16(0x04000040u,0x0080u,memory::CpuArm9)||
     !bus.write16(0x04000044u,0x00C0u,memory::CpuArm9)||
     !bus.write16(0x04000048u,(1u<<0)|(1u<<3)|(1u<<5),memory::CpuArm9)||
     !bus.write16(0x0400004Au,(1u<<0)|(1u<<2)|(1u<<5),memory::CpuArm9)||
     !bus.write16(0x0400004Cu,1u,memory::CpuArm9)||
     !bus.write32(0x04000000u,2u|(1u<<16)|(1u<<8)|(1u<<10)|(1u<<11)|(1u<<13)|(1u<<3),memory::CpuArm9))return false;
  // Engine B bottom screen: independent BG VRAM, palette and BG0 tile.
  if(!bus.write16(0x04001008u,1u<<2,memory::CpuArm9)||
     !bus.write16(0x06200000u,0,memory::CpuArm9)||
     !bus.write16(0x05000402u,0x7C00u,memory::CpuArm9))return false;
  for(unsigned i=0;i<16;++i)if(!bus.write32(0x06204000u+i*4u,0x01010101u,memory::CpuArm9))return false;
  if(!bus.write32(0x04001000u,(1u<<16)|(1u<<8),memory::CpuArm9))return false;
  // 3D FIFO: blue triangle over transparent rear plane, composited with affine 2D BGs.
  if(!bus.write16(0x04000060u,0,memory::CpuArm9)||
     !bus.write32(0x04000350u,0x7C00u,memory::CpuArm9)||
     !bus.write16(0x04000354u,0x7FFFu,memory::CpuArm9))return false;
  auto fifo=[&](uint32_t word){return bus.write32(0x04000400u,word,memory::CpuArm9);};
  if(!fifo(0x15u)||!fifo(0x10u)||!fifo(1u)||!fifo(0x15u)||
     !fifo(0x20u)||!fifo(0x7C00u)||
     !fifo(0x29u)||!fifo((1u<<6)|(1u<<7)|(31u<<16))||
     !fifo(0x40u)||!fifo(0u)||
     !fifo(0x23u)||!fifo(0xFFF8FFF8u)||!fifo(0u)||
     !fifo(0x23u)||!fifo(0xFFF80008u)||!fifo(0u)||
     !fifo(0x23u)||!fifo(0x00080000u)||!fifo(0u)||
     !fifo(0x41u))return false;
  gpu::SoftwareRenderer renderer;gpu::Framebuffer frame,repeat;
  if(renderer.render(*machine.memoryMap,frame)!=gpu::RenderStatus::Rendered||
     renderer.render(*machine.memoryMap,repeat)!=gpu::RenderStatus::Rendered)return false;
  if(frame.width!=256||frame.height!=192||frame.bottomPixels.size()!=256u*192u)return false;
  if(frame.pixels[0]!=0xFF00FF00u||frame.pixels[240]!=0xFFFF0000u||
     frame.pixels[96u*256u+128u]!=0xFF0000FFu||frame.bottomPixels[0]!=0xFF0000FFu)return false;
  const uint64_t topHash=hashPixels(frame.pixels),bottomHash=hashPixels(frame.bottomPixels);
  if(topHash!=hashPixels(repeat.pixels)||bottomHash!=hashPixels(repeat.bottomPixels))return false;
  if(topHashOut)*topHashOut=topHash;
  if(bottomHashOut)*bottomHashOut=bottomHash;
  return true;
 }catch(...){return false;}
}

bool runP10LifecycleSmoke(){
 try{
  Emulator emulator;
  if(!emulator.init())return false;
  const auto image=testdata::makeSyntheticP5HomebrewImage();
  if(!emulator.startImage(image.data(),image.size())||emulator.runFrame()!=1u)return false;
  if(!emulator.pause()||emulator.isRunning()||emulator.runFrame()!=0u)return false;
  if(!emulator.resume()||!emulator.isRunning()||emulator.runFrame()!=2u)return false;
  emulator.stop();
  if(emulator.isRunning()||emulator.resume())return false;
  emulator.shutdown();
  return true;
 }catch(...){return false;}
}

bool nativeSmokeTestCore(){try{return runHomebrewBootSmokeTest().success&&runP4HardwareSmoke()&&runP5DisplaySmoke()&&runP6DisplayInputSmoke()&&runP7IntegrationSmoke()&&runP8IntegrationSmoke()&&runP9IntegrationSmoke()&&runP10LifecycleSmoke();}catch(...){return false;}}
}
