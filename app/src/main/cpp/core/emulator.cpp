#include "emulator.h"
#include "bios/bios_hle.h"
#include "cpu/interpreter/interpreter.h"
#include "rom/rom_image.h"
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>
#include <iomanip>
#include <limits>
#include <utility>
#if defined(__ANDROID__)
#include <android/log.h>
#endif
namespace dsdou {
namespace {
template<std::size_t N>
void pushDiagnosticRing(std::array<std::string,N>& entries,std::size_t& next,std::size_t& count,std::string value){
 entries[next]=std::move(value);
 next=(next+1)%N;
 if(count<N)++count;
}
template<class CpuState>
bool enterBiosIrq(CpuState& state, memory::MemoryBus& bus, memory::AccessKind access,
                  interrupts::CpuId id, interrupts::IrqController& irq, CpuDiagnosticHistory& history) {
 const uint32_t fromPc=state.currentPc(),fromCpsr=state.getCpsr();
 uint32_t handler=0;
 const bool hasHandler=bus.read32(bios::BiosHle::irqHandlerAddress(id),handler,access)&&handler!=0;
 if(state.enterException(cpu::ExceptionKind::Irq)!=cpu::ExceptionEntryStatus::Entered)return false;
 if(history.enabled){
  std::ostringstream entry;
  entry<<std::hex<<std::uppercase<<std::setfill('0')
       <<"from_pc=0x"<<fromPc<<" cpsr_before=0x"<<std::setw(8)<<fromCpsr
       <<" lr_irq=0x"<<std::setw(8)<<state.r[14]
       <<" spsr_irq=0x"<<std::setw(8)<<state.banked.spsr_irq;
  history.lastIrqEntry=entry.str();
 }
 if(hasHandler){
  // libnds IntrMain returns with MOV PC,LR to the BIOS IRQ trampoline. The
  // trampoline then performs the actual SPSR->CPSR exception return. Keep the
  // interrupted LR so executeCpu can HLE that final BIOS step at the return
  // address, without treating MOV PC,LR itself as an exception return.
  history.biosIrqReturnPending=true;
  history.biosIrqReturnAddress=state.r[14];
  history.biosIrqReturnPc=state.r[14]-4u;
  history.biosIrqReturnCpsr=state.banked.spsr_irq;
  if(id==interrupts::CpuId::Arm7){state.setThumbMode(false);state.writePc(handler&~3u);}
  else{state.setThumbMode((handler&1u)!=0);state.writePc(handler&~1u);}
  return true;
 }
 const uint32_t pending=irq.pendingEnabled(id);
 irq.writeIf(id,pending);
 uint32_t flags=0;
 const uint32_t checkAddress=bios::BiosHle::irqCheckAddress(id);
 if(bus.read32(checkAddress,flags,access))bus.write32(checkAddress,flags|pending,access);
 return state.returnFromIrq()==cpu::ExceptionReturnStatus::Returned;
}
template<class CpuState>
uint32_t executeCpu(CpuState&state,memory::MemoryBus&bus,memory::AccessKind access,
 interrupts::CpuId id,memory::DsMemoryMap&map,bool&waiting,uint32_t&waitMask,bool&waitForHalt,bool&halted,uint64_t&instructions,std::string&lastFault,std::string&cpuFault,uint32_t&exceptionVector,AbortOriginDiagnostic&abortOrigin,CpuDiagnosticHistory&history){
 auto&irq=map.irqController();
 if(halted)return 1;
 if(history.biosIrqReturnPending){
  if(state.cpsr.mode()==cpu::ProcessorMode::Irq&&state.currentPc()==(history.biosIrqReturnAddress&~3u)){
   // The guest IRQ dispatcher has returned to the BIOS-owned continuation
   // with MOV PC,LR (no S bit). Complete the BIOS trampoline's SUBS PC,LR,#4.
   const uint32_t returnPc=state.currentPc(),returnCpsr=state.getCpsr(),returnLr=state.r[14];
   const uint32_t returnSpsr=state.banked.spsr_irq;
   history.biosIrqReturnPending=false;
   if(state.returnFromIrq()!=cpu::ExceptionReturnStatus::Returned){halted=true;return 1;}
   if(history.enabled){
    std::ostringstream returned;
    returned<<std::hex<<std::uppercase<<std::setfill('0')
     <<"pc_before=0x"<<std::setw(8)<<returnPc<<" cpsr_before=0x"<<std::setw(8)<<returnCpsr
     <<" lr_irq=0x"<<std::setw(8)<<returnLr<<" spsr_irq=0x"<<std::setw(8)<<returnSpsr
     <<" pc_after=0x"<<std::setw(8)<<state.currentPc()<<" cpsr_after=0x"<<std::setw(8)<<state.getCpsr()
     <<" mode_after=0x"<<std::setw(2)<<(state.getCpsr()&0x1Fu)
     <<" thumb_after="<<((state.getCpsr()>>5)&1u);
    history.lastIrqReturn=returned.str();
   }
   return 3;
  }
  // A conforming handler may instead perform its own exception return. Do not
  // clear the pending trampoline while libnds temporarily runs in System mode.
  if(state.getCpsr()==history.biosIrqReturnCpsr&&state.currentPc()==history.biosIrqReturnPc)
   history.biosIrqReturnPending=false;
 }
 if(waiting && !(state.cpsr.mode()==cpu::ProcessorMode::Irq && !waitForHalt)){
  if(waitForHalt){
   if(irq.pendingEnabled(id)==0)return 1;
   // Waiting SWIs restore the caller before sleeping; wake must not return from SVC twice.
   waiting=false;waitForHalt=false;waitMask=0;
  }else{
  uint32_t flags=0;
  const uint32_t checkAddress=bios::BiosHle::irqCheckAddress(id);
  if(!bus.read32(checkAddress,flags,access)){halted=true;return 1;}
  // Dispatch an enabled guest/BIOS handler before considering a direct wake.
  // With IME clear, enabled IF remains a valid fallback wake source.
  if(irq.dispatchIfUnmasked(id,false,[&]{if(!enterBiosIrq(state,bus,access,id,irq,history))halted=true;}))return 3;
  const uint32_t ready=(flags|irq.pendingEnabled(id))&waitMask;
  if(ready){
   if(!bus.write32(checkAddress,flags&~ready,access)){halted=true;return 1;}
   irq.writeIf(id,ready);
   waiting=false;waitMask=0;
   if(state.cpsr.mode()==cpu::ProcessorMode::Supervisor){
    if(state.returnFromSwi()!=cpu::ExceptionReturnStatus::Returned){halted=true;return 1;}
   }else if(state.cpsr.mode()!=cpu::ProcessorMode::System&&state.cpsr.mode()!=cpu::ProcessorMode::User){
    halted=true;return 1;
   }
   // A guest IRQ handler may restore the interrupted execution mode by
   // writing CPSR directly (for example MSR CPSR_fc, r0 -> System). In that
   // case the current PC is already the post-handler continuation; an SVC
   // return would be invalid because the CPU is no longer in Supervisor mode.
  }else{
   if(irq.dispatchIfUnmasked(id,false,[&]{if(!enterBiosIrq(state,bus,access,id,irq,history))halted=true;}))return 3;
   return 1;
  }
  }
 }
 if(halted)return 1;
 if(irq.dispatchIfUnmasked(id,state.cpsr.i(),[&]{if(!enterBiosIrq(state,bus,access,id,irq,history))halted=true;}))return 3;
 if(halted)return 1;
 ++instructions;
 const uint32_t beforePc=state.currentPc(),beforeCpsr=state.getCpsr();
 const bool captureDiagnostics=history.enabled;
 const bool slot2ProbePc=beforePc==0x02010F66u||beforePc==0x0200FC62u;
 // Catch homebrew CRTs that construct a high DSi stack in registers during startup.
 const bool startupStackProbe=id==interrupts::CpuId::Arm9&&beforePc>=0x02000000u&&beforePc<0x02001000u;
 const uint32_t beforeSp=(captureDiagnostics||startupStackProbe)?state.r[13]:0u;
 const uint32_t beforeLr=(captureDiagnostics||(id==interrupts::CpuId::Arm9&&slot2ProbePc))?state.r[14]:0u;
 const uint32_t beforeR0=captureDiagnostics?state.r[0]:0u,beforeR1=captureDiagnostics?state.r[1]:0u;
 const uint32_t beforeR2=captureDiagnostics?state.r[2]:0u,beforeR3=captureDiagnostics?state.r[3]:0u,beforeR12=captureDiagnostics?state.r[12]:0u;
 const auto step=cpu::interp::stepArm(state,bus,access);
 if(startupStackProbe&&state.r[13]!=beforeSp&&state.r[13]>=0x02400000u&&state.r[13]<0x03000000u&&!map.dsiMainRamCompatibility())map.setDsiMainRamCompatibility(true);
 if(id==interrupts::CpuId::Arm9 && (beforeCpsr&(1u<<5))==0u &&
    ((step.raw>>24)&15u)==0xEu && ((step.raw>>20)&1u)==0u &&
    ((step.raw>>8)&15u)==15u && ((step.raw>>16)&15u)==9u && (step.raw&15u)==1u){
  uint32_t dtcmRegion=0,itcmRegion=0;
  if(state.readCp15(0x9010u,dtcmRegion)==cpu::CpuControlStatus::Ok &&
     state.readCp15(0x9011u,itcmRegion)==cpu::CpuControlStatus::Ok)
   map.setArm9TcmRegions(dtcmRegion,itcmRegion);
 }
 if(id==interrupts::CpuId::Arm9&&(beforeCpsr&(1u<<5))!=0u&&slot2ProbePc&&step.raw==0x880Bu&&
    state.r[1]>=0x08000000u&&state.r[1]<0x0A000000u){
  // Candidate is a real Thumb LDRH from the GBA Slot-2 ROM window. Keep the
  // rejection reason and LR bit visible so device traces explain why it did not match.
  auto rejectSlot2=[&](const char*reason,const uint16_t*code=nullptr){
   if(!history.enabled)return;
   std::ostringstream rejected;
   rejected<<std::hex<<std::uppercase<<std::setfill('0')
    <<"reason="<<reason<<" pc=0x"<<std::setw(8)<<beforePc
    <<" opcode=0x"<<std::setw(4)<<step.raw
    <<" next_pc=0x"<<std::setw(8)<<state.currentPc()
    <<" r0=0x"<<std::setw(8)<<state.r[0]<<" r1=0x"<<std::setw(8)<<state.r[1]
    <<" r2=0x"<<std::setw(8)<<state.r[2]<<" r3=0x"<<std::setw(8)<<state.r[3]
    <<" r4=0x"<<std::setw(8)<<state.r[4]<<" lr=0x"<<std::setw(8)<<beforeLr<<" lr_aligned=0x"<<std::setw(8)<<(beforeLr&~1u);
   if(code)for(unsigned i=0;i<6;++i)rejected<<" op"<<i<<"=0x"<<std::setw(4)<<code[i];
   pushDiagnosticRing(history.slot2NoCartRejects,history.slot2NoCartRejectNext,
                      history.slot2NoCartRejectCount,rejected.str());
  };
  if(step.status!=cpu::interp::StepStatus::Ok)rejectSlot2("ldrh_step_status");
  else if(!state.cpsr.t())rejectSlot2("thumb_state_lost");
  else if(state.currentPc()!=beforePc+2u)rejectSlot2("pc_advance");
  else if(state.r[3]!=0xFE08u)rejectSlot2("open_bus_value");
  else{
   const uint32_t loopStart=beforePc-6u;
   uint16_t code[6]{};
   bool readable=true;
   for(unsigned i=0;i<6;++i)readable=readable&&bus.read16(loopStart+i*2u,code[i],access);
   if(!readable)rejectSlot2("loop_unreadable");
   else{
    const bool countDown=code[0]==0x3A01u&&code[1]==0x2A00u;
    const bool countUp=code[0]==0x3201u&&code[1]==0x4282u;
    if(!countDown&&!countUp)rejectSlot2("counter_loop_opcodes",code);
    else if((code[2]&0xFF00u)!=0xD000u)rejectSlot2("exit_branch_opcode",code);
    else if(code[3]!=0x880Bu)rejectSlot2("loop_opcode_ldrh",code);
    else if((code[4]&0xFFC7u)!=0x4203u)rejectSlot2("loop_opcode_tst_r3",code);
    else if(code[5]!=0xD0F9u)rejectSlot2("back_branch_opcode",code);
    else{
     const int32_t exitOffset=int32_t(static_cast<int8_t>(code[2]&0xFFu))*2;
     const int32_t exitTarget=int32_t(loopStart)+8+exitOffset;
     const int32_t backOffset=int32_t(static_cast<int8_t>(code[5]&0xFFu))*2;
     const int32_t backTarget=int32_t(loopStart)+14+backOffset;
     const uint32_t maskRegister=(code[4]>>3)&7u;
     const uint32_t originalCounter=state.r[2];
     if(exitTarget<int32_t(loopStart+12u)||exitTarget>int32_t(loopStart+0x1000u))
      rejectSlot2("exit_branch_not_forward",code);
     else if(backTarget!=int32_t(loopStart))rejectSlot2("back_branch_target",code);
     else if(countDown&&state.r[0]!=1u)rejectSlot2("count_down_r0_mask",code);
     else if(countDown&&originalCounter<=1u)rejectSlot2("count_down_r2_timeout",code);
     else if(countUp&&state.r[0]<=1u)rejectSlot2("count_up_r0_limit",code);
     else if(countUp&&originalCounter>=state.r[0])rejectSlot2("count_up_r2_limit",code);
     else if((state.r[3]&state.r[maskRegister])!=0u)rejectSlot2("mask_not_waiting",code);
     else{
      // Keep the real no-cartridge read. Move only the validated loop counter
      // to its final timeout iteration; this hook runs on every matching LDRH.
      const uint32_t skipped=countDown?originalCounter-1u:state.r[0]-originalCounter-1u;
      state.r[2]=countDown?1u:state.r[0]-1u;
      if(history.enabled){
       std::ostringstream fast;
       fast<<std::hex<<std::uppercase<<std::setfill('0')
           <<"trigger=post_ldrh address=0x"<<std::setw(8)<<state.r[1]
           <<" open_bus=0x"<<std::setw(4)<<state.r[3]
           <<" loop_pc=0x"<<std::setw(8)<<loopStart
           <<" lr=0x"<<std::setw(8)<<beforeLr
           <<" lr_aligned=0x"<<std::setw(8)<<(beforeLr&~1u)
           <<" skipped_iterations="<<std::dec<<skipped
           <<" pattern="<<(countDown?"count_down":"count_up")
           <<" mask_register=r"<<maskRegister
           <<" mask_value=0x"<<std::hex<<std::setw(8)<<state.r[maskRegister];
       pushDiagnosticRing(history.slot2NoCartFastForwards,history.slot2NoCartFastForwardNext,
                          history.slot2NoCartFastForwardCount,fast.str());
      }
     }
    }
   }
  }
 }
 if(history.enabled&&id==interrupts::CpuId::Arm7&&history.soundBiasResumePending&&beforePc==history.soundBiasResumePc){
  std::ostringstream resumed;
  resumed<<std::hex<<std::uppercase<<std::setfill('0')
         <<"pc=0x"<<std::setw(8)<<beforePc<<" opcode=0x"<<std::setw(8)<<step.raw
         <<" next_pc=0x"<<std::setw(8)<<state.currentPc();
  history.lastSoundBiasResume=resumed.str();
  history.soundBiasResumePending=false;
 }
 if(history.enabled&&id==interrupts::CpuId::Arm9&&beforePc>=0x02010F30u&&beforePc<=0x02010F9Cu){
  std::ostringstream poll;poll<<std::hex<<std::uppercase<<std::setfill('0')
   <<"pc=0x"<<std::setw(8)<<beforePc<<" opcode=0x"<<std::setw(8)<<step.raw
   <<" cpsr=0x"<<std::setw(8)<<beforeCpsr<<" r0=0x"<<std::setw(8)<<beforeR0
   <<" r1=0x"<<std::setw(8)<<beforeR1<<" r2=0x"<<std::setw(8)<<beforeR2
   <<" r3=0x"<<std::setw(8)<<beforeR3<<" r12=0x"<<std::setw(8)<<beforeR12
   <<" sp=0x"<<std::setw(8)<<beforeSp<<" lr=0x"<<std::setw(8)<<beforeLr;
  pushDiagnosticRing(history.arm9PollTrace,history.arm9PollNext,history.arm9PollCount,poll.str());
 }
 if(history.enabled&&id==interrupts::CpuId::Arm9){
  if(beforePc==0x02010F60u){
   std::ostringstream poll;poll<<std::hex<<std::uppercase<<std::setfill('0')
    <<"pc=0x"<<beforePc<<" r0=0x"<<std::setw(8)<<beforeR0<<" r1=0x"<<std::setw(8)<<beforeR1
    <<" r2=0x"<<std::setw(8)<<beforeR2<<" r3=0x"<<std::setw(8)<<beforeR3;
   history.arm9WaitLoop=poll.str();
  }
  if(beforePc==0x02010F66u){
   std::ostringstream poll;poll<<std::hex<<std::uppercase<<std::setfill('0')
    <<"pc=0x"<<beforePc<<" address=0x"<<std::setw(8)<<beforeR1
    <<" r0=0x"<<std::setw(8)<<beforeR0<<" r1=0x"<<std::setw(8)<<beforeR1
    <<" r2=0x"<<std::setw(8)<<beforeR2<<" r3_before=0x"<<std::setw(8)<<beforeR3
    <<" value=0x"<<std::setw(4)<<(state.r[3]&0xFFFFu);
   history.arm9WaitRead=poll.str();
  }
 }
 if(history.enabled){
  std::ostringstream trace;
  trace<<"pc=0x"<<std::hex<<std::uppercase<<beforePc<<" opcode=0x"<<step.raw
       <<" mode=0x"<<(beforeCpsr&0x1Fu)<<" sp=0x"<<beforeSp
       <<" thumb="<<((beforeCpsr>>5)&1u)<<" lr_after=0x"<<state.r[14];
  pushDiagnosticRing(history.instructions,history.instructionNext,history.instructionCount,trace.str());
 }
 if(history.enabled&&beforePc>0x1Cu&&state.currentPc()<=0x1Cu){
  std::ostringstream entry;
  entry<<"from_pc=0x"<<std::hex<<std::uppercase<<beforePc<<" opcode=0x"<<step.raw
       <<" mode_before=0x"<<(beforeCpsr&0x1Fu)<<" lr_before=0x"<<beforeLr
       <<" sp_before=0x"<<beforeSp<<" target_pc=0x"<<state.currentPc()
       <<" mode_after=0x"<<(state.getCpsr()&0x1Fu)<<" lr_after=0x"<<state.r[14]
       <<" sp_after=0x"<<state.r[13]<<" spsr_irq=0x"<<state.banked.spsr_irq;
  history.lastVectorEntry=entry.str();
  history.preVectorCount=history.instructionCount;
  const std::size_t first=(history.instructionNext+history.instructions.size()-history.instructionCount)%history.instructions.size();
  for(std::size_t i=0;i<history.preVectorCount;++i)
   history.preVectorInstructions[i]=history.instructions[(first+i)%history.instructions.size()];
 }
 if(history.enabled&&state.r[13]!=beforeSp){
  const uint32_t afterSp=state.r[13];
  const bool exceptionEntry=step.status==cpu::interp::StepStatus::Abort||step.status==cpu::interp::StepStatus::Exception;
  if(!exceptionEntry){
   const bool mapped=(afterSp>=0x02000000u&&afterSp<=0x02400000u)||(afterSp>=0x03000000u&&afterSp<=0x03810000u)||(afterSp>=0x027C0000u&&afterSp<=0x027C4000u)||(map.homebrewStackCompatibilityEnabled()&&afterSp>=0x0B000000u&&afterSp<=0x0B100000u);
   std::ostringstream trace;
   trace<<"pc=0x"<<std::hex<<std::uppercase<<beforePc<<" opcode=0x"<<step.raw
        <<" mode=0x"<<(beforeCpsr&0x1Fu)<<" thumb="<<((beforeCpsr>>5)&1u)
        <<" old_sp=0x"<<beforeSp<<" new_sp=0x"<<afterSp<<" lr_after=0x"<<state.r[14];
   const std::string event=trace.str();
   pushDiagnosticRing(history.spChanges,history.spChangeNext,history.spChangeCount,event);
   if(!mapped&&history.lastBadSpChange.empty())history.lastBadSpChange=event;
  }
 }
 if(step.status==cpu::interp::StepStatus::Unimplemented||step.status==cpu::interp::StepStatus::Abort||step.status==cpu::interp::StepStatus::InvalidAccess){
  const char*kind=step.status==cpu::interp::StepStatus::Unimplemented?"Unimplemented instruction":step.status==cpu::interp::StepStatus::Abort?"Abort":"Invalid memory access";
  std::ostringstream fault;fault<<kind<<" at PC 0x"<<std::hex<<std::uppercase<<step.pc<<" opcode 0x"<<step.raw<<(state.cpsr.t()?" (Thumb)":" (ARM)");lastFault=fault.str();cpuFault=lastFault;
 }
 if(step.status==cpu::interp::StepStatus::Abort){
  exceptionVector=state.currentPc();abortOrigin.valid=step.hasBusFault;abortOrigin.pc=step.abortOriginPc;abortOrigin.opcode=step.raw;abortOrigin.address=step.faultAddress;abortOrigin.exceptionVector=exceptionVector;abortOrigin.cpsr=step.originCpsr;abortOrigin.sp=step.originSp;abortOrigin.r0=state.r[0];abortOrigin.width=step.faultWidth;
  switch(step.accessType){case memory::BusAccessType::Fetch:abortOrigin.accessType="fetch";break;case memory::BusAccessType::Read:abortOrigin.accessType="read";break;case memory::BusAccessType::Write:abortOrigin.accessType="write";break;default:abortOrigin.accessType="unknown";break;}
  halted=true;return std::max(1u,step.cycles);
 }
 if(step.status==cpu::interp::StepStatus::Exception){
  const uint32_t originCpsr=state.getCpsr();
  const uint8_t swi=(originCpsr&(1u<<5))?uint8_t(step.raw&0xFFu):uint8_t((step.raw>>16)&0xFFu);
  if(state.enterException(cpu::ExceptionKind::SoftwareInterrupt)!=cpu::ExceptionEntryStatus::Entered){halted=true;return 1;}
  uint16_t soundBiasBefore=0;
  const uint32_t soundBiasEnable=state.r[0],soundBiasDelay=state.r[1];
  if(history.enabled&&id==interrupts::CpuId::Arm7&&swi==0x08)bus.read16(0x04000504u,soundBiasBefore,access);
  const auto hle=bios::BiosHle::execute(swi,state.r,bus,access,irq);
  if(hle.status==bios::HleStatus::Waiting){
   // BIOS wait/Halt SWIs are HLE operations, not a guest SVC handler. Restore
   // the caller now so a pending IRQ is entered from the original CPU mode.
   state.banked.spsr_svc&=~(1u<<7);
   if(state.returnFromSwi()!=cpu::ExceptionReturnStatus::Returned){halted=true;return 1;}
   waiting=true;waitForHalt=swi==0x06||(swi==0x1F&&(state.r[2]&0xC0u)==0x80u);waitMask=swi==0x04?state.r[1]:swi==0x05?1u:0u;
   exceptionVector=0;
   return std::max(1u,step.cycles);
  }
  if(hle.status==bios::HleStatus::Handled||hle.status==bios::HleStatus::DivideByZero){
   waitForHalt=false;
   const bool returned=state.returnFromSwi()==cpu::ExceptionReturnStatus::Returned;
   if(!returned)halted=true;
   if(returned&&history.enabled&&id==interrupts::CpuId::Arm7&&swi==0x08){
    uint16_t soundBiasAfter=0;bus.read16(0x04000504u,soundBiasAfter,access);
    std::ostringstream bias;
    bias<<std::hex<<std::uppercase<<std::setfill('0')
        <<"pc=0x"<<std::setw(8)<<step.pc<<" resume_pc=0x"<<std::setw(8)<<state.currentPc()
        <<" r0=0x"<<std::setw(8)<<soundBiasEnable<<" r1=0x"<<std::setw(8)<<soundBiasDelay
        <<" bias_before=0x"<<std::setw(4)<<soundBiasBefore<<" bias_after=0x"<<std::setw(4)<<soundBiasAfter
        <<" guest_cycles="<<std::dec<<hle.guestCycles;
    history.lastSoundBias=bias.str();
    history.soundBiasResumePc=state.currentPc();
    history.soundBiasResumePending=true;
   }
   exceptionVector=0;
   return uint32_t(std::max<uint64_t>(std::max(1u,step.cycles),hle.guestCycles));
  }
  std::ostringstream fault;fault<<"SWI/Exception at PC 0x"<<std::hex<<std::uppercase<<step.pc<<" opcode 0x"<<step.raw<<((originCpsr&(1u<<5))?" (Thumb)":" (ARM)");lastFault=fault.str();cpuFault=lastFault;
  exceptionVector=state.currentPc();halted=true;return 3; // Unsupported SWI fails closed at its vector.
 }
 if(step.status==cpu::interp::StepStatus::Unimplemented){if(state.enterException(cpu::ExceptionKind::UndefinedInstruction)==cpu::ExceptionEntryStatus::Entered){exceptionVector=state.currentPc();halted=true;return 3;}halted=true;return 1;}
 if(step.status==cpu::interp::StepStatus::InvalidAccess){exceptionVector=state.currentPc();halted=true;return 1;}
 return std::max(1u,step.cycles);
}
}
Emulator::~Emulator(){shutdown();}
bool Emulator::init(){std::lock_guard<std::mutex>lock(mutex_);initialized_=true;lastError_.clear();return true;}
void Emulator::setDiagnosticsEnabled(bool enabled){std::lock_guard<std::mutex>lock(mutex_);diagnosticsEnabled_=enabled;arm9History_.enabled=enabled;arm7History_.enabled=enabled;}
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
 waitArm9_=waitArm7_=waitForHaltArm9_=waitForHaltArm7_=haltArm9_=haltArm7_=false;waitMaskArm9_=waitMaskArm7_=0;
 arm9Instructions_=arm7Instructions_=0;arm9History_={};arm7History_={};arm9History_.enabled=diagnosticsEnabled_;arm7History_.enabled=diagnosticsEnabled_;framebuffer_=gpu::Framebuffer{};initialized_=false;
}
bool Emulator::start(const std::string&path){
 if(path.empty()){std::lock_guard<std::mutex>lock(mutex_);return failStartLocked("ROM path is empty.");}
 std::filesystem::path saveDirectory;
 {
  std::lock_guard<std::mutex>lock(mutex_);
  if(!initialized_)return failStartLocked("Emulator is not initialized.");
  saveDirectory=saveDirectory_;
 }
 rom::RomImage imported;std::string error;
 const auto romDirectory=saveDirectory.parent_path()/"roms";
 if(!rom::loadRomFile(path,romDirectory,imported,error)){
  std::lock_guard<std::mutex>lock(mutex_);return failStartLocked(error.empty()?"Could not normalize the selected ROM file.":error);
 }
 if(!startImage(imported.bytes.data(),imported.bytes.size())){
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
 romSha256_=rom::sha256Hex(image,size);lastFault_.clear();lastFaultArm9_.clear();lastFaultArm7_.clear();exceptionVectorArm9_=exceptionVectorArm7_=0;abortArm9_={};abortArm7_={};
 arm9History_={};arm7History_={};arm9History_.enabled=diagnosticsEnabled_;arm7History_.enabled=diagnosticsEnabled_;arm9History_.resetSp=machine_->arm9.r[13];arm7History_.resetSp=machine_->arm7.r[13];
 machine_->memoryMap->setInput(inputKeys_,inputExtKeys_,inputTouchDown_,inputTouchX_,inputTouchY_);
 framebuffer_=gpu::Framebuffer{};frameCount_=0;lastBackupFlushFrame_=0;
 waitArm9_=waitArm7_=waitForHaltArm9_=waitForHaltArm7_=haltArm9_=haltArm7_=false;waitMaskArm9_=waitMaskArm7_=0;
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
   [&]{return executeCpu(machine_->arm9,map.arm9Bus(),memory::CpuArm9,interrupts::CpuId::Arm9,map,waitArm9_,waitMaskArm9_,waitForHaltArm9_,haltArm9_,arm9Instructions_,lastFault_,lastFaultArm9_,exceptionVectorArm9_,abortArm9_,arm9History_);},
   [&]{return executeCpu(machine_->arm7,map.arm7Bus(),memory::CpuArm7,interrupts::CpuId::Arm7,map,waitArm7_,waitMaskArm7_,waitForHaltArm7_,haltArm7_,arm7Instructions_,lastFault_,lastFaultArm7_,exceptionVectorArm7_,abortArm7_,arm7History_);}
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

std::string Emulator::debugDiagnostics()const{
 std::lock_guard<std::mutex>lock(mutex_);
 std::ostringstream out;out<<std::hex<<std::uppercase<<std::setfill('0');
 out<<"DSDOU diagnostics\n";
 out<<"DIAGNOSTICS_ENABLED="<<(diagnosticsEnabled_?"true":"false")<<"\n";
 out<<"running="<<(running_?"true":"false")<<" paused="<<(paused_?"true":"false")<<" frame="<<frameCount_<<" scheduler_ticks="<<(scheduler_?scheduler_->now():0)<<"\n";
 auto stats=[&](const std::vector<uint32_t>&v){uint64_t n=0,h=1469598103934665603ull;for(uint32_t p:v){if((p&0x00FFFFFFu)!=0)++n;for(unsigned b=0;b<4;++b){h^=uint8_t(p>>(b*8));h*=1099511628211ull;}}return std::pair<uint64_t,uint64_t>{n,h};};
 const auto top=stats(framebuffer_.pixels),bottom=stats(framebuffer_.bottomPixels);
 out<<"top_nonblack="<<std::dec<<top.first<<" bottom_nonblack="<<bottom.first<<std::hex<<" top_left=0x"<<std::setw(8)<<(framebuffer_.pixels.empty()?0u:framebuffer_.pixels.front())<<" bottom_left=0x"<<std::setw(8)<<(framebuffer_.bottomPixels.empty()?0u:framebuffer_.bottomPixels.front())<<" framebuffer_hash=0x"<<std::setw(16)<<(top.second^(bottom.second+0x9E3779B97F4A7C15ull))<<"\n";
 if(machine_&&machine_->memoryMap){
  auto&m=*machine_->memoryMap;const auto&h=machine_->header;
  out<<"ROM_UNIT_CODE="<<std::dec<<unsigned(h.unitCode)<<" MAIN_RAM_MODE="<<(m.dsiMainRamCompatibility()?"DSI_16_MIB":"DS_4_MIB_MIRROR")<<"\n"<<std::hex;
  uint32_t dtcmCp15=0,itcmCp15=0;machine_->arm9.readCp15(0x9010u,dtcmCp15);machine_->arm9.readCp15(0x9011u,itcmCp15);
  out<<"ARM9_CP15_DTCM_REGION=0x"<<std::setw(8)<<dtcmCp15<<" ARM9_CP15_ITCM_REGION=0x"<<std::setw(8)<<itcmCp15<<"\n";
  out<<"ARM9 pc=0x"<<std::setw(8)<<machine_->arm9.currentPc()<<" cpsr=0x"<<std::setw(8)<<machine_->arm9.getCpsr()<<" mode=0x"<<std::setw(2)<<unsigned(machine_->arm9.cpsr.mode())<<" thumb="<<machine_->arm9.cpsr.t()<<" instructions="<<std::dec<<arm9Instructions_<<" halted="<<haltArm9_<<" waiting="<<waitArm9_<<" wait_for_halt="<<waitForHaltArm9_<<" wait_mask=0x"<<std::hex<<std::setw(8)<<waitMaskArm9_<<"\n";
  out<<"ARM7 pc=0x"<<std::setw(8)<<machine_->arm7.currentPc()<<" cpsr=0x"<<std::setw(8)<<machine_->arm7.getCpsr()
     <<" mode=0x"<<std::setw(2)<<unsigned(machine_->arm7.cpsr.mode())<<" thumb="<<machine_->arm7.cpsr.t()
     <<" instructions="<<std::dec<<arm7Instructions_<<" halted="<<haltArm7_<<" waiting="<<waitArm7_
     <<" wait_for_halt="<<waitForHaltArm7_<<" wait_mask=0x"<<std::hex<<std::setw(8)<<waitMaskArm7_<<"\n";
  out<<"ARM9_LAST_BAD_SP_CHANGE="<<(arm9History_.lastBadSpChange.empty()?"none":arm9History_.lastBadSpChange)<<"\n";
  out<<"ARM7_LAST_BAD_SP_CHANGE="<<(arm7History_.lastBadSpChange.empty()?"none":arm7History_.lastBadSpChange)<<"\n";
  auto emitHistory=[&](const char*name,const CpuDiagnosticHistory&history){
   out<<name<<"_RESET_SP=0x"<<std::setw(8)<<history.resetSp<<"\n";
   out<<name<<"_SP_CHANGE_RING count="<<std::dec<<history.spChangeCount<<"\n"<<std::hex;
   for(std::size_t i=0;i<history.spChangeCount;++i){
    const std::size_t index=(history.spChangeNext+history.spChanges.size()-history.spChangeCount+i)%history.spChanges.size();
    out<<name<<"_SP_CHANGE["<<std::dec<<i<<"]="<<history.spChanges[index]<<"\n"<<std::hex;
   }
   out<<name<<"_INSTRUCTION_TRACE count="<<std::dec<<history.instructionCount<<"\n"<<std::hex;
   for(std::size_t i=0;i<history.instructionCount;++i){
    const std::size_t index=(history.instructionNext+history.instructions.size()-history.instructionCount+i)%history.instructions.size();
    out<<name<<"_TRACE["<<std::dec<<i<<"]="<<history.instructions[index]<<"\n"<<std::hex;
   }
   out<<name<<"_LAST_IRQ_ENTRY="<<(history.lastIrqEntry.empty()?"none":history.lastIrqEntry)<<"\n";
   out<<name<<"_LAST_IRQ_RETURN="<<(history.lastIrqReturn.empty()?"none":history.lastIrqReturn)<<"\n";
   if(!history.lastSoundBias.empty())out<<name<<"_SOUND_BIAS="<<history.lastSoundBias<<"\n";
   if(!history.lastSoundBiasResume.empty())out<<name<<"_SOUND_BIAS_RESUME="<<history.lastSoundBiasResume<<"\n";
   if(!history.lastVectorEntry.empty()){
    out<<name<<"_LAST_VECTOR_ENTRY="<<history.lastVectorEntry<<"\n";
    out<<name<<"_PRE_VECTOR_TRACE count="<<std::dec<<history.preVectorCount<<"\n"<<std::hex;
    for(std::size_t i=0;i<history.preVectorCount;++i)
     out<<name<<"_PRE_VECTOR_TRACE["<<std::dec<<i<<"]="<<history.preVectorInstructions[i]<<"\n"<<std::hex;
   }
  };
  emitHistory("ARM9",arm9History_);emitHistory("ARM7",arm7History_);
  out<<"ARM9_SLOT2_NO_CART_FAST_FORWARD count="<<std::dec<<arm9History_.slot2NoCartFastForwardCount<<"\n"<<std::hex;
  for(std::size_t i=0;i<arm9History_.slot2NoCartFastForwardCount;++i){
   const std::size_t index=(arm9History_.slot2NoCartFastForwardNext+arm9History_.slot2NoCartFastForwards.size()-arm9History_.slot2NoCartFastForwardCount+i)%arm9History_.slot2NoCartFastForwards.size();
   out<<"ARM9_SLOT2_NO_CART_FAST_FORWARD["<<std::dec<<i<<"]="<<arm9History_.slot2NoCartFastForwards[index]<<"\n"<<std::hex;
  }
  out<<"ARM9_SLOT2_NO_CART_REJECT count="<<std::dec<<arm9History_.slot2NoCartRejectCount<<"\n"<<std::hex;
  for(std::size_t i=0;i<arm9History_.slot2NoCartRejectCount;++i){
   const std::size_t index=(arm9History_.slot2NoCartRejectNext+arm9History_.slot2NoCartRejects.size()-arm9History_.slot2NoCartRejectCount+i)%arm9History_.slot2NoCartRejects.size();
   out<<"ARM9_SLOT2_NO_CART_REJECT["<<std::dec<<i<<"]="<<arm9History_.slot2NoCartRejects[index]<<"\n"<<std::hex;
  }
  out<<"ARM9_WAIT_LOOP_REGS="<<(arm9History_.arm9WaitLoop.empty()?"none":arm9History_.arm9WaitLoop)<<"\n";
  out<<"ARM9_WAIT_LOOP_READ="<<(arm9History_.arm9WaitRead.empty()?"none":arm9History_.arm9WaitRead)<<"\n";
  out<<"ARM9_POLL_TRACE count="<<std::dec<<arm9History_.arm9PollCount<<"\n"<<std::hex;
  for(std::size_t i=0;i<arm9History_.arm9PollCount;++i){
   const std::size_t index=(arm9History_.arm9PollNext+arm9History_.arm9PollTrace.size()-arm9History_.arm9PollCount+i)%arm9History_.arm9PollTrace.size();
   out<<"ARM9_POLL_TRACE["<<std::dec<<i<<"]="<<arm9History_.arm9PollTrace[index]<<"\n"<<std::hex;
  }
  uint16_t exmemCnt=0;m.arm9Bus().read16(0x04000204u,exmemCnt,memory::CpuArm9);
  out<<"EXMEMCNT=0x"<<std::setw(4)<<exmemCnt<<"\n";
  uint32_t da=0,db=0;uint16_t ma=0,mb=0;
  m.arm9Bus().read32(0x04000000u,da,memory::CpuArm9);m.arm9Bus().read32(0x04001000u,db,memory::CpuArm9);
  m.arm9Bus().read16(0x0400006Cu,ma,memory::CpuArm9);m.arm9Bus().read16(0x0400106Cu,mb,memory::CpuArm9);
  uint16_t soundBias=0;
  m.arm7Bus().read16(0x04000504u,soundBias,memory::CpuArm7);
  out<<"SOUNDBIAS=0x"<<std::setw(4)<<soundBias<<" ARM9_HOMEBREW_STACK_COMPAT="<<(m.homebrewStackCompatibilityEnabled()?"enabled":"disabled")<<"\n";
  out<<"CARD_ROMCTRL=0x"<<std::setw(8)<<m.romCtrlStaging()<<" CARD_CMD_BYTES=";
  for(uint8_t byte:m.cardCommand())out<<std::setw(2)<<unsigned(byte);
  out<<" CARD_CMD_MASK=0x"<<std::setw(2)<<unsigned(m.cardCommandWrittenMask())
     <<" CARD_CMD_DISPATCHED="<<m.cardCommandDispatched()<<" CARD_ROMCTRL_START_PENDING="<<m.romCtrlStartPending()
     <<" CARD_CMD_ERROR="<<(m.lastCardCommandError().empty()?"none":m.lastCardCommandError())
     <<" CARD_DATA_ERROR="<<(m.cartridge().error().empty()?"none":m.cartridge().error())<<"\n";
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO,"DSDOU","SOUNDBIAS=0x%04X ARM9_HOMEBREW_STACK_COMPAT=%s",unsigned(soundBias),m.homebrewStackCompatibilityEnabled()?"enabled":"disabled");
#endif
  out<<"DISPCNT_A=0x"<<std::setw(8)<<da<<" DISPCNT_B=0x"<<std::setw(8)<<db<<" FORCE_BLANK_A="<<((da>>7)&1u)<<" FORCE_BLANK_B="<<((db>>7)&1u)<<" MASTER_BRIGHT_A=0x"<<std::setw(8)<<ma<<" MASTER_BRIGHT_B=0x"<<std::setw(8)<<mb<<"\n";
  uint16_t bgA[4]{},bgB[4]{};
  for(unsigned i=0;i<4;++i){m.arm9Bus().read16(0x04000008u+i*2u,bgA[i],memory::CpuArm9);m.arm9Bus().read16(0x04001008u+i*2u,bgB[i],memory::CpuArm9);}
  out<<"BG0CNT_A=0x"<<std::setw(4)<<bgA[0]<<" BG1CNT_A=0x"<<std::setw(4)<<bgA[1]<<" BG2CNT_A=0x"<<std::setw(4)<<bgA[2]<<" BG3CNT_A=0x"<<std::setw(4)<<bgA[3]
     <<" BG0CNT_B=0x"<<std::setw(4)<<bgB[0]<<" BG1CNT_B=0x"<<std::setw(4)<<bgB[1]<<" BG2CNT_B=0x"<<std::setw(4)<<bgB[2]<<" BG3CNT_B=0x"<<std::setw(4)<<bgB[3]<<"\n";
  uint8_t vramCnt[9]{};
  for(unsigned i=0;i<9;++i){
   const uint32_t address=0x04000240u+i+(i>=7u?1u:0u);
   m.arm9Bus().read8(address,vramCnt[i],memory::CpuArm9);
  }
  out<<"VRAMCNT_A=0x"<<std::setw(2)<<unsigned(vramCnt[0])<<" VRAMCNT_B=0x"<<std::setw(2)<<unsigned(vramCnt[1])
     <<" VRAMCNT_C=0x"<<std::setw(2)<<unsigned(vramCnt[2])<<" VRAMCNT_D=0x"<<std::setw(2)<<unsigned(vramCnt[3])
     <<" VRAMCNT_E=0x"<<std::setw(2)<<unsigned(vramCnt[4])<<" VRAMCNT_F=0x"<<std::setw(2)<<unsigned(vramCnt[5])
     <<" VRAMCNT_G=0x"<<std::setw(2)<<unsigned(vramCnt[6])<<" VRAMCNT_H=0x"<<std::setw(2)<<unsigned(vramCnt[7])
     <<" VRAMCNT_I=0x"<<std::setw(2)<<unsigned(vramCnt[8])<<"\n";
  auto&irq=m.irqController();
  for(auto id:{interrupts::CpuId::Arm9,interrupts::CpuId::Arm7}){const char*name=id==interrupts::CpuId::Arm9?"ARM9":"ARM7";out<<name<<"_IRQ IE=0x"<<std::setw(8)<<irq.readIe(id)<<" IME=0x"<<std::setw(8)<<irq.readIme(id)<<" IF=0x"<<std::setw(8)<<irq.readIf(id)<<" pending=0x"<<std::setw(8)<<irq.pendingEnabled(id)<<"\n";}
  out<<"IPC_ARM9_SYNC=0x"<<std::setw(4)<<m.ipc().readSync(interrupts::CpuId::Arm9)<<" IPC_ARM9_FIFO_CONTROL=0x"<<std::setw(4)<<m.ipc().readFifoControl(interrupts::CpuId::Arm9)<<" IPC_ARM9_SEND_DEPTH="<<std::dec<<m.ipc().sendDepth(interrupts::CpuId::Arm9)<<" RECV_DEPTH="<<m.ipc().receiveDepth(interrupts::CpuId::Arm9)<<std::hex<<"\n";
  out<<"IPC_ARM7_SYNC=0x"<<std::setw(4)<<m.ipc().readSync(interrupts::CpuId::Arm7)<<" IPC_ARM7_FIFO_CONTROL=0x"<<std::setw(4)<<m.ipc().readFifoControl(interrupts::CpuId::Arm7)<<" IPC_ARM7_SEND_DEPTH="<<std::dec<<m.ipc().sendDepth(interrupts::CpuId::Arm7)<<" RECV_DEPTH="<<m.ipc().receiveDepth(interrupts::CpuId::Arm7)<<std::hex<<"\n";
  out<<"ARM9_LAST_FAULT="<<(lastFaultArm9_.empty()?"none":lastFaultArm9_)<<" ARM9_EXCEPTION_VECTOR=0x"<<std::setw(8)<<exceptionVectorArm9_<<"\n";
  out<<"ARM7_LAST_FAULT="<<(lastFaultArm7_.empty()?"none":lastFaultArm7_)<<" ARM7_EXCEPTION_VECTOR=0x"<<std::setw(8)<<exceptionVectorArm7_<<"\n";
  auto abortFields=[&](const char*name,const AbortOriginDiagnostic&origin){
   out<<name<<"_ABORT_ORIGIN_PC=0x"<<std::setw(8)<<origin.pc
      <<" "<<name<<"_ABORT_ORIGIN_OPCODE=0x"<<std::setw(8)<<origin.opcode
      <<" "<<name<<"_ABORT_ORIGIN_CPSR=0x"<<std::setw(8)<<origin.cpsr
      <<" "<<name<<"_ABORT_ORIGIN_MODE=0x"<<std::setw(2)<<(origin.cpsr&0x1Fu)
      <<" "<<name<<"_ABORT_ORIGIN_THUMB="<<((origin.cpsr>>5)&1u)
      <<" "<<name<<"_ABORT_ORIGIN_SP=0x"<<std::setw(8)<<origin.sp
      <<" "<<name<<"_ABORT_ORIGIN_R0=0x"<<std::setw(8)<<origin.r0
      <<" "<<name<<"_ABORT_ORIGIN_WIDTH="<<std::dec<<origin.width<<std::hex
      <<" "<<name<<"_ABORT_ACCESS_TYPE="<<(origin.valid?origin.accessType:"none")
      <<" "<<name<<"_ABORT_ORIGIN_ADDRESS=0x"<<std::setw(8)<<origin.address
      <<" "<<name<<"_ABORT_ADDRESS=0x"<<std::setw(8)<<origin.address
      <<" "<<name<<"_ABORT_EXCEPTION_VECTOR=0x"<<std::setw(8)<<origin.exceptionVector
      <<std::endl;};
  abortFields("ARM9",abortArm9_);abortFields("ARM7",abortArm7_);
  out<<"ARM9_ENTRY=0x"<<std::setw(8)<<h.arm9.entryAddress<<" ARM9_LOAD=0x"<<std::setw(8)<<h.arm9.loadAddress<<" ARM9_ROM_OFFSET=0x"<<std::setw(8)<<h.arm9.romOffset<<" ARM7_ENTRY=0x"<<std::setw(8)<<h.arm7.entryAddress<<" ARM7_LOAD=0x"<<std::setw(8)<<h.arm7.loadAddress<<" ARM7_ROM_OFFSET=0x"<<std::setw(8)<<h.arm7.romOffset<<"\n";
  const uint32_t stackLiteralAddresses[3]={0x02000274u,0x02000278u,0x0200027Cu};
  for(unsigned i=0;i<3;++i){
   const uint32_t address=stackLiteralAddresses[i];
   uint32_t ramValue=0,romValue=0;
   const uint64_t sectionEnd=uint64_t(h.arm9.loadAddress)+h.arm9.size;
   const bool inSection=address>=h.arm9.loadAddress&&uint64_t(address)+4u<=sectionEnd;
   const uint64_t fileOffset=inSection?uint64_t(h.arm9.romOffset)+(address-h.arm9.loadAddress):UINT64_MAX;
   const bool ramOk=inSection&&m.arm9Bus().read32(address,ramValue,memory::CpuArm9);
   const bool romOk=inSection&&fileOffset<=std::numeric_limits<std::size_t>::max()&&m.cartridge().peekRom32(static_cast<std::size_t>(fileOffset),romValue);
   out<<"ARM9_STACK_LITERAL["<<std::dec<<i<<"] address=0x"<<std::hex<<std::setw(8)<<address;
   if(inSection)out<<" file_offset=0x"<<std::setw(8)<<fileOffset;
   if(romOk)out<<" ROM=0x"<<std::setw(8)<<romValue;else out<<" ROM=unreadable";
   if(ramOk)out<<" RAM=0x"<<std::setw(8)<<ramValue;else out<<" RAM=unreadable";
   out<<" MATCH="<<(romOk&&ramOk&&romValue==ramValue?1:0)<<"\n";
  }
  if(frameCount_>=120&&top.first==0&&bottom.first==0){
   if(da&(1u<<7))out<<"STALL_SUMMARY=Force Blank still set in DISPCNT_A\n";
   else if(db&(1u<<7))out<<"STALL_SUMMARY=Force Blank still set in DISPCNT_B\n";
   else if(haltArm9_)out<<"STALL_SUMMARY=ARM9 halted\n";
   else if(haltArm7_)out<<"STALL_SUMMARY=ARM7 halted\n";
   else if(waitArm9_)out<<"STALL_SUMMARY=ARM9 waiting for IRQ mask 0x"<<std::setw(8)<<waitMaskArm9_<<"\n";
   else if(waitArm7_)out<<"STALL_SUMMARY=ARM7 waiting for IRQ mask 0x"<<std::setw(8)<<waitMaskArm7_<<"\n";
   else if(!lastFault_.empty())out<<"STALL_SUMMARY=Last fault: "<<lastFault_<<"\n";
   else out<<"STALL_SUMMARY=120+ frames completed but both framebuffer planes are black\n";
  }else if(frameCount_>=120)out<<"STALL_SUMMARY=framebuffer contains visible pixels\n";
 }else out<<"CPU=not-loaded\n";
 out<<"ROM_SHA256="<<(romSha256_.empty()?"unavailable":romSha256_)<<"\n";
 out<<"LAST_FAULT="<<(lastFault_.empty()?"none":lastFault_)<<"\n";
 return out.str();
}

}
