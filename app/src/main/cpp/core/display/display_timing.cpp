#include "display_timing.h"
#include <algorithm>
namespace dsdou::display {
void DisplayTiming::advanceSchedulerTicks(uint64_t ticks){
 constexpr uint64_t vblankStart=uint64_t(kVBlankFirstScanline)*kSchedulerTicksPerScanline;
 while(ticks){
  if(ticksIntoFrame_<vblankStart){
   const uint64_t step=std::min(ticks,vblankStart-ticksIntoFrame_);
   ticksIntoFrame_+=step;ticks-=step;
   if(ticksIntoFrame_==vblankStart&&onVBlank_)onVBlank_();
  }else{
   const uint64_t step=std::min(ticks,kSchedulerTicksPerFrame-ticksIntoFrame_);
   ticksIntoFrame_+=step;ticks-=step;
   if(ticksIntoFrame_==kSchedulerTicksPerFrame){ticksIntoFrame_=0;++completedFrames_;}
  }
 }
}
}
