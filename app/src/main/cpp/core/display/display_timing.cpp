#include "display_timing.h"
#include <algorithm>
namespace dsdou::display {
void DisplayTiming::advanceSchedulerTicks(uint64_t ticks){
 constexpr uint64_t hblankOffset=uint64_t(kVisibleDots)*kSchedulerTicksPerDot;
 while(ticks){
  const uint64_t line=ticksIntoFrame_/kSchedulerTicksPerScanline;
  const uint64_t lineStart=line*kSchedulerTicksPerScanline;
  const uint64_t hblankAt=lineStart+hblankOffset;
  const uint64_t lineEnd=lineStart+kSchedulerTicksPerScanline;
  uint64_t nextEvent=lineEnd;
  if(ticksIntoFrame_<hblankAt)nextEvent=std::min(nextEvent,hblankAt);
  const uint64_t step=std::min(ticks,nextEvent-ticksIntoFrame_);
  if(step==0)break;
  ticksIntoFrame_+=step;ticks-=step;
  if(ticksIntoFrame_==hblankAt&&onHBlank_)onHBlank_();
  if(ticksIntoFrame_==lineEnd){
   if(lineEnd==kSchedulerTicksPerFrame){
    ticksIntoFrame_=0;++completedFrames_;
    if(onScanline_)onScanline_(0);
   }else{
    const uint32_t nextLine=uint32_t(line+1u);
    if(onScanline_)onScanline_(nextLine);
    if(nextLine==kVBlankFirstScanline&&onVBlank_)onVBlank_();
   }
  }
 }
}
}
