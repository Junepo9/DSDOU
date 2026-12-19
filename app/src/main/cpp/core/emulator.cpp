#include "emulator.h"
#include "bios/bios_hle.h"
#include "cpu/interpreter/interpreter.h"
#include <algorithm>
#include <fstream>
#include <iterator>
namespace dsdou {
namespace {
template<class CpuState>
uint32_t executeCpu(CpuState&state,memory::MemoryBus&bus,memory::AccessKind access,
 interrupts::CpuId id,memory::DsMemoryMap&map,bool&waiting,uint32_t&waitMask,bool&halted,uint64_t&instructions){
 auto&irq=map.irqController();
 if(halted)return 1;
 if(waiting){
  const bool ready=waitMask?(irq.readIf(id)&waitMask)!=0:irq.pendingEnabled(id)!=0;
  if(!ready)return 1;
  waiting=false;waitMask=0;
  if(state.returnFromSwi()!=cpu::ExceptionReturnStatus::Returned){halted=true;return 1;}
 }
 if(irq.dispatchIfUnmasked(id,state.cpsr.i(),[&]{state.enterException(cpu::ExceptionKind::Irq);}))return 3;
 ++instructions;
 const auto step=cpu::interp::stepArm(state,bus,access);
 if(step.status==cpu::interp::StepStatus::Abort)return std::max(1u,step.cycles);
 if(step.status==cpu::interp::StepStatus::Exception){
  const uint8_t swi=state.cpsr.t()?uint8_t(step.raw&0xFFu):uint8_t((step.raw>>16)&0xFFu);
  if(state.enterException(cpu::ExceptionKind::SoftwareInterrupt)!=cpu::ExceptionEntryStatus::Entered){halted=true;return 1;}
  const auto hle=bios::BiosHle::execute(swi,state.r,bus,access,irq);
  if(hle.status==bios::HleStatus::Waiting){
   waiting=true;waitMask=swi==0x04?state.r[1]:swi==0x05?1u:0u;
   state.banked.spsr_svc&=~(1u<<7);
   return std::max(1u,step.cycles);
  }
  if(hle.status==bios::HleStatus::Handled||hle.status==bios::HleStatus::DivideByZero){
   if(state.returnFromSwi()!=cpu::ExceptionReturnStatus::Returned)halted=true;
   return uint32_t(std::max<uint64_t>(std::max(1u,step.cycles),hle.guestCycles));
  }
  return 3; // SWI exception entry already occurred before HLE dispatch.
 }
 if(step.status==cpu::interp::StepStatus::Unimplemented){if(state.enterException(cpu::ExceptionKind::UndefinedInstruction)==cpu::ExceptionEntryStatus::Entered)return 3;halted=true;return 1;}
 if(step.status==cpu::interp::StepStatus::InvalidAccess){halted=true;return 1;}
 return std::max(1u,step.cycles);
}
}
Emulator::~Emulator(){shutdown();}
bool Emulator::init(){std::lock_guard<std::mutex>lock(mutex_);initialized_=true;lastError_.clear();return true;}
bool Emulator::failStartLocked(std::string message){
 running_=false;paused_=false;
 if(machine_&&machine_->memoryMap&&!machine_->memoryMap->flushBackup()&&message.empty())
  message="Could not flush the previous cartridge save.";
 lastError_=std::move(message);
 return false;
}
void Emulator::shutdown(){
 std::lock_guard<std::mutex>lock(mutex_);
 running_=false;paused_=false;
 if(machine_&&machine_->memoryMap&&!machine_->memoryMap->flushBackup())
  lastError_="Could not flush cartridge save during shutdown.";
 scheduler_.reset();machine_.reset();frameCount_=0;lastBackupFlushFrame_=0;
 waitArm9_=waitArm7_=haltArm9_=haltArm7_=false;waitMaskArm9_=waitMaskArm7_=0;
 arm9Instructions_=arm7Instructions_=0;framebuffer_=gpu::Framebuffer{};initialized_=false;
}
bool Emulator::start(const std::string&path){
 if(path.empty()){std::lock_guard<std::mutex>lock(mutex_);return failStartLocked("ROM path is empty.");}
 std::ifstream input(path,std::ios::binary|std::ios::ate);
 if(!input){std::lock_guard<std::mutex>lock(mutex_);return failStartLocked("Could not open ROM image: "+path);}
 const auto end=input.tellg();
 if(end<=0){std::lock_guard<std::mutex>lock(mutex_);return failStartLocked("ROM image is empty or unreadable.");}
 if(uint64_t(end)>512ull*1024ull*1024ull){std::lock_guard<std::mutex>lock(mutex_);return failStartLocked("ROM image exceeds the 512 MiB import limit.");}
 std::vector<uint8_t>bytes(static_cast<std::size_t>(end));input.seekg(0);
 if(!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))){
  std::lock_guard<std::mutex>lock(mutex_);return failStartLocked("Could not read the complete ROM image.");
 }
 if(!startImage(bytes.data(),bytes.size())){
  std::lock_guard<std::mutex>lock(mutex_);
  const std::string message=lastError_.empty()?"NDS header or required sections are invalid.":lastError_;
  return failStartLocked(message);
 }
 return true;
}
bool Emulator::startImage(const uint8_t*image,std::size_t size){
 std::lock_guard<std::mutex>lock(mutex_);
 if(!initialized_){lastError_="Emulator is not initialized.";return false;}
 if(!image||size==0){lastError_="ROM image is empty.";return false;}
 auto candidate=std::make_unique<loader::HomebrewMachine>();
 const auto loaded=loader::loadHomebrewImage(image,size,*candidate,saveDirectory_);
 if(!loaded){lastError_=loaded.message.empty()?"NDS header or required sections are invalid.":loaded.message;return false;}
 if(!candidate->ready()){lastError_="DS memory map initialization failed.";return false;}
 auto candidateScheduler=std::make_unique<scheduler::DeterministicScheduler>();
 auto*machine=candidate.get();
 candidateScheduler->addTickListener([machine](uint64_t ticks){
  machine->memoryMap->arm9Timers().advanceMasterTicks(ticks);
  machine->memoryMap->arm7Timers().advanceMasterTicks(ticks);
  machine->memoryMap->displayTiming().advanceSchedulerTicks(ticks);
  machine->memoryMap->spu().advanceSchedulerTicks(ticks);
 });
 if(machine_&&machine_->memoryMap&&!machine_->memoryMap->flushBackup()){
  lastError_="Could not flush the previous cartridge save before replacing it.";return false;
 }
 machine_=std::move(candidate);scheduler_=std::move(candidateScheduler);
 machine_->memoryMap->setInput(inputKeys_,inputExtKeys_,inputTouchDown_,inputTouchX_,inputTouchY_);
 framebuffer_=gpu::Framebuffer{};frameCount_=0;lastBackupFlushFrame_=0;
 waitArm9_=waitArm7_=haltArm9_=haltArm7_=false;waitMaskArm9_=waitMaskArm7_=0;
 arm9Instructions_=arm7Instructions_=0;running_=true;paused_=false;lastError_.clear();
 return true;
}
void Emulator::stop(){
 std::lock_guard<std::mutex>lock(mutex_);running_=false;paused_=false;
 if(machine_&&machine_->memoryMap&&!machine_->memoryMap->flushBackup())
  lastError_="Could not flush cartridge save during stop.";
}
bool Emulator::pause(){
 std::lock_guard<std::mutex>lock(mutex_);
 if(!initialized_||!running_||!machine_)return false;
 running_=false;paused_=true;
 if(machine_->memoryMap&&!machine_->memoryMap->flushBackup())
  lastError_="Paused, but the cartridge save could not be flushed.";
 return true;
}
bool Emulator::resume(){
 std::lock_guard<std::mutex>lock(mutex_);
 if(!initialized_||!machine_||!paused_)return false;
 paused_=false;running_=true;return true;
}
std::string Emulator::lastError()const{
 std::lock_guard<std::mutex>lock(mutex_);return lastError_;
}
void Emulator::setInput(uint16_t keys,uint16_t extKeys,bool touchDown,uint16_t touchX,uint16_t touchY){
 std::lock_guard<std::mutex>lock(mutex_);
 inputKeys_=uint16_t(keys&0x03FFu);inputExtKeys_=uint16_t(extKeys&3u);
 inputTouchDown_=touchDown;inputTouchX_=uint16_t(touchX&0x0FFFu);inputTouchY_=uint16_t(touchY&0x0FFFu);
 if(machine_&&machine_->memoryMap)machine_->memoryMap->setInput(inputKeys_,inputExtKeys_,inputTouchDown_,inputTouchX_,inputTouchY_);
}
std::uint32_t Emulator::runFrame(){
 std::lock_guard<std::mutex>lock(mutex_);
 if(!initialized_||!running_||!machine_||!scheduler_)return 0;
 auto&map=*machine_->memoryMap;
 const uint64_t target=map.displayTiming().completedFrames()+1;
 constexpr uint64_t kMaxPairsPerFrame=1000000;
 uint64_t pairs=0;
 while(map.displayTiming().completedFrames()<target&&pairs++<kMaxPairsPerFrame){
  scheduler_->stepInstructionPair(
   [&]{return executeCpu(machine_->arm9,map.arm9Bus(),memory::CpuArm9,interrupts::CpuId::Arm9,map,waitArm9_,waitMaskArm9_,haltArm9_,arm9Instructions_);},
   [&]{return executeCpu(machine_->arm7,map.arm7Bus(),memory::CpuArm7,interrupts::CpuId::Arm7,map,waitArm7_,waitMaskArm7_,haltArm7_,arm7Instructions_);}
  );
 }
 if(map.displayTiming().completedFrames()<target){
  running_=false;paused_=false;lastError_="Frame execution exceeded its instruction-pair safety limit.";return 0;
 }
 frameCount_=uint32_t(map.displayTiming().completedFrames());
 if(!map.cartridge().error().empty()){
  running_=false;paused_=false;lastError_="Cartridge access failed: "+map.cartridge().error();return 0;
 }
 const auto rendered=renderer_.render(map,framebuffer_);
 if(rendered==gpu::RenderStatus::InvalidMemory){
  running_=false;paused_=false;lastError_="Framebuffer rendering failed due to invalid guest memory.";return 0;
 }
 if(frameCount_-lastBackupFlushFrame_>=300u){
  if(!map.flushBackup())lastError_="Periodic cartridge save flush failed.";
  else lastBackupFlushFrame_=frameCount_;
 }
 return frameCount_;
}
bool Emulator::isRunning()const{std::lock_guard<std::mutex>lock(mutex_);return running_;}
void Emulator::setSaveDirectory(const std::string& path){std::lock_guard<std::mutex>lock(mutex_);if(!path.empty())saveDirectory_=path;}
std::vector<int16_t> Emulator::takeAudioSamples(){std::lock_guard<std::mutex>lock(mutex_);return machine_&&machine_->memoryMap?machine_->memoryMap->spu().takeStereoSamples():std::vector<int16_t>{};}
uint32_t Emulator::debugArm9Pc()const{std::lock_guard<std::mutex>lock(mutex_);return machine_?machine_->arm9.currentPc():0;}
uint32_t Emulator::debugArm7Pc()const{std::lock_guard<std::mutex>lock(mutex_);return machine_?machine_->arm7.currentPc():0;}
uint64_t Emulator::debugArm9Instructions()const{std::lock_guard<std::mutex>lock(mutex_);return arm9Instructions_;}
uint64_t Emulator::debugArm7Instructions()const{std::lock_guard<std::mutex>lock(mutex_);return arm7Instructions_;}
cpu::ProcessorMode Emulator::debugArm9Mode()const{std::lock_guard<std::mutex>lock(mutex_);return machine_?machine_->arm9.cpsr.mode():cpu::ProcessorMode::System;}
uint32_t Emulator::debugArm9If()const{std::lock_guard<std::mutex>lock(mutex_);return machine_?machine_->memoryMap->irqController().readIf(interrupts::CpuId::Arm9):0;}
uint64_t Emulator::debugCompletedFrames()const{std::lock_guard<std::mutex>lock(mutex_);return machine_?machine_->memoryMap->displayTiming().completedFrames():0;}
bool Emulator::debugReadArm9Memory32(uint32_t address,uint32_t&value)const{
 std::lock_guard<std::mutex>lock(mutex_);
 return machine_&&machine_->memoryMap&&machine_->memoryMap->arm9Bus().read32(address,value,memory::CpuArm9);
}

}
