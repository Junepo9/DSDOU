#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "gpu/software_renderer.h"
#include "loader/homebrew_loader.h"
#include "scheduler/deterministic_scheduler.h"
namespace dsdou {
struct AbortOriginDiagnostic{bool valid=false;uint32_t pc=0,opcode=0,address=0,exceptionVector=0,cpsr=0,sp=0,r0=0,width=0;std::string accessType="none";};
struct CpuDiagnosticHistory {
 bool enabled=false;
 std::array<std::string,16> spChanges{};
 std::array<std::string,64> instructions{},preVectorInstructions{},arm9PollTrace{};
 std::size_t spChangeCount=0,spChangeNext=0,instructionCount=0,instructionNext=0,preVectorCount=0;
 std::size_t arm9PollCount=0,arm9PollNext=0;
 std::array<std::string,8> slot2NoCartFastForwards{},slot2NoCartRejects{};
 std::size_t slot2NoCartFastForwardCount=0,slot2NoCartFastForwardNext=0;
 std::size_t slot2NoCartRejectCount=0,slot2NoCartRejectNext=0;
 std::string lastVectorEntry,lastIrqEntry,lastIrqReturn,arm9WaitLoop,arm9WaitRead;
 std::string lastSoundBias,lastSoundBiasResume;
 bool soundBiasResumePending=false;
 uint32_t soundBiasResumePc=0;
 bool biosIrqReturnPending=false;
 uint32_t biosIrqReturnAddress=0,biosIrqReturnPc=0,biosIrqReturnCpsr=0;
 uint32_t resetSp=0;
 std::string lastBadSpChange;
};
class Emulator final {
public:
 Emulator()=default;~Emulator();
 Emulator(const Emulator&)=delete;Emulator&operator=(const Emulator&)=delete;
 bool init();void shutdown();
 bool start(const std::string&romPath);
 bool pause();bool resume();std::string lastError()const;
 bool startImage(const uint8_t*image,std::size_t size);
 void stop();
 void setInput(uint16_t keys,uint16_t extKeys,bool touchDown,uint16_t touchX,uint16_t touchY);
 void setDiagnosticsEnabled(bool enabled);
 std::uint32_t runFrame();
 bool isRunning()const;
 void setSaveDirectory(const std::string& path);
 std::vector<int16_t> takeAudioSamples();
 const gpu::Framebuffer&framebuffer()const{return framebuffer_;}
 uint32_t debugArm9Pc()const;uint32_t debugArm7Pc()const;
 uint64_t debugArm9Instructions()const;uint64_t debugArm7Instructions()const;
 uint64_t debugCompletedFrames()const;
 cpu::ProcessorMode debugArm9Mode()const;
 uint32_t debugArm9If()const;
 bool debugReadArm9Memory32(uint32_t address,uint32_t& value)const;
 std::string debugDiagnostics()const;
private:
 mutable std::mutex mutex_;
 bool initialized_=false,running_=false,paused_=false;
#if defined(DSDOU_ENABLE_DIAGNOSTICS_DEFAULT) && DSDOU_ENABLE_DIAGNOSTICS_DEFAULT
 bool diagnosticsEnabled_=true;
#else
 bool diagnosticsEnabled_=false;
#endif
 std::string lastError_;
 std::string lastFault_,lastFaultArm9_,lastFaultArm7_;
 uint32_t exceptionVectorArm9_=0,exceptionVectorArm7_=0;
 AbortOriginDiagnostic abortArm9_{},abortArm7_{};
  CpuDiagnosticHistory arm9History_{},arm7History_{};
 std::string romSha256_;
 uint64_t lastBackupFlushFrame_=0;
 bool failStartLocked(std::string message);
 std::unique_ptr<loader::HomebrewMachine> machine_;
 std::unique_ptr<scheduler::DeterministicScheduler> scheduler_;
 gpu::SoftwareRenderer renderer_;
 gpu::Framebuffer framebuffer_;
 uint32_t frameCount_=0;
 std::string saveDirectory_="files/dsdou/saves";
 uint16_t inputKeys_=0,inputExtKeys_=0,inputTouchX_=0x800,inputTouchY_=0x800;
 bool inputTouchDown_=false;
 bool waitArm9_=false,waitArm7_=false,waitForHaltArm9_=false,waitForHaltArm7_=false,haltArm9_=false,haltArm7_=false;
 uint32_t waitMaskArm9_=0,waitMaskArm7_=0;
 uint64_t arm9Instructions_=0,arm7Instructions_=0;
};
}
