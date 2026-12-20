#pragma once
#include "irq_controller.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <utility>
namespace dsdou::interrupts {
class IpcController {
public:
 using RaiseIrq=std::function<void(CpuId,uint32_t)>;
 explicit IpcController(RaiseIrq raise):raiseIrq_(std::move(raise)){}
 uint16_t readSync(CpuId)const;
 void writeSync(CpuId,uint16_t);
 uint16_t readFifoControl(CpuId)const;
 void writeFifoControl(CpuId,uint16_t);
 void writeFifoSend(CpuId,uint32_t);
 uint32_t readFifoReceive(CpuId);
 unsigned sendDepth(CpuId)const;
 unsigned receiveDepth(CpuId)const;
private:
 struct CpuState {
  uint8_t syncOut=0;
  bool syncIrqEnabled=false,sendEmptyIrqEnabled=false,receiveNotEmptyIrqEnabled=false,fifoEnabled=false,error=false;
  uint32_t lastReceived=0;
  bool hasLastReceived=false,sendEmptyIrqCondition=false,receiveNotEmptyIrqCondition=false;
 };
 std::array<CpuState,2> state_{};
 std::array<std::deque<uint32_t>,2> fifo_{};
 RaiseIrq raiseIrq_;
 static unsigned index(CpuId);
 static CpuId other(CpuId);
 void updateInterrupts(CpuId);
};
}
