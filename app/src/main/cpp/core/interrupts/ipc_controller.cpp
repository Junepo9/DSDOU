#include "ipc_controller.h"
#include <utility>
namespace dsdou::interrupts {
unsigned IpcController::index(CpuId cpu){return cpu==CpuId::Arm7?1u:0u;}
CpuId IpcController::other(CpuId cpu){return cpu==CpuId::Arm7?CpuId::Arm9:CpuId::Arm7;}
uint16_t IpcController::readSync(CpuId cpu)const{
 const auto&local=state_[index(cpu)];const auto&remote=state_[index(other(cpu))];
 return uint16_t(local.syncIrqEnabled?1u<<14:0u)|(uint16_t(local.syncOut)<<8)|remote.syncOut;
}
void IpcController::writeSync(CpuId cpu,uint16_t value){
 auto&local=state_[index(cpu)];local.syncOut=uint8_t((value>>8)&15u);local.syncIrqEnabled=(value&(1u<<14))!=0;
 if((value&(1u<<13))&&state_[index(other(cpu))].syncIrqEnabled&&raiseIrq_)raiseIrq_(other(cpu),1u<<16);
}
uint16_t IpcController::readFifoControl(CpuId cpu)const{
 const unsigned i=index(cpu),remote=index(other(cpu));const auto&s=state_[i];
 uint16_t value=0;
 if(fifo_[i].empty())value|=1u<<0;
 if(fifo_[i].size()>=16u)value|=1u<<1;
 if(s.sendEmptyIrqEnabled)value|=1u<<2;
 if(fifo_[remote].empty())value|=1u<<8;
 if(fifo_[remote].size()>=16u)value|=1u<<9;
 if(s.receiveNotEmptyIrqEnabled)value|=1u<<10;
 if(s.error)value|=1u<<14;
 if(s.fifoEnabled)value|=1u<<15;
 return value;
}
void IpcController::writeFifoControl(CpuId cpu,uint16_t value){
 const unsigned i=index(cpu),remote=index(other(cpu));auto&s=state_[i];
 s.sendEmptyIrqEnabled=(value&(1u<<2))!=0;
 s.receiveNotEmptyIrqEnabled=(value&(1u<<10))!=0;
 s.fifoEnabled=(value&(1u<<15))!=0;
 if(value&(1u<<3)){fifo_[i].clear();state_[remote].lastReceived=0;state_[remote].hasLastReceived=false;}
 if(value&(1u<<14))s.error=false;
 updateInterrupts(cpu);updateInterrupts(other(cpu));
}
void IpcController::writeFifoSend(CpuId cpu,uint32_t value){
 const unsigned i=index(cpu);auto&s=state_[i];
 if(!s.fifoEnabled)return;
 if(fifo_[i].size()>=16u){s.error=true;updateInterrupts(cpu);return;}
 fifo_[i].push_back(value);updateInterrupts(cpu);updateInterrupts(other(cpu));
}
uint32_t IpcController::readFifoReceive(CpuId cpu){
 const unsigned i=index(cpu),remote=index(other(cpu));auto&s=state_[i];auto&incoming=fifo_[remote];
 if(incoming.empty()){s.error=true;updateInterrupts(cpu);return s.hasLastReceived?s.lastReceived:0u;}
 const uint32_t value=incoming.front();
 if(s.fifoEnabled){incoming.pop_front();s.lastReceived=value;s.hasLastReceived=true;updateInterrupts(cpu);updateInterrupts(other(cpu));}
 return value;
}
unsigned IpcController::sendDepth(CpuId cpu)const{return unsigned(fifo_[index(cpu)].size());}
unsigned IpcController::receiveDepth(CpuId cpu)const{return unsigned(fifo_[index(other(cpu))].size());}
void IpcController::updateInterrupts(CpuId cpu){
 auto&s=state_[index(cpu)];
 const bool sendCondition=s.sendEmptyIrqEnabled&&fifo_[index(cpu)].empty();
 const bool receiveCondition=s.receiveNotEmptyIrqEnabled&&!fifo_[index(other(cpu))].empty();
 if(sendCondition&&!s.sendEmptyIrqCondition&&raiseIrq_)raiseIrq_(cpu,1u<<17);
 if(receiveCondition&&!s.receiveNotEmptyIrqCondition&&raiseIrq_)raiseIrq_(cpu,1u<<18);
 s.sendEmptyIrqCondition=sendCondition;s.receiveNotEmptyIrqCondition=receiveCondition;
}
}
