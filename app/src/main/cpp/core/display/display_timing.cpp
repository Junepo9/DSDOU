#include "display_timing.h"
#include <algorithm>
#include <limits>
namespace dsdou::display {
void DisplayTiming::advanceSchedulerTicks(uint64_t ticks){
 while(ticks){
  const uint64_t remaining=kSchedulerTicksPerFrame-ticksIntoFrame_;
  const uint64_t step=std::min(ticks,remaining);
  const uint64_t old=ticksIntoFrame_;
  ticksIntoFrame_+=step;ticks-=step;
  if(ticksIntoFrame_==kSchedulerTicksPerFrame){ticksIntoFrame_=0;++completedFrames_;}
  const uint32_t oldLine=uint32_t(old/kSchedulerTicksPerScanline);
  const uint32_t newLine=uint32_t(ticksIntoFrame_/kSchedulerTicksPerScanline);
  if(newLine==kVBlankFirstScanline && oldLine!=newLine && onVBlank_)onVBlank_();
  if(old==0 && step==0)break;
 }
}
}
