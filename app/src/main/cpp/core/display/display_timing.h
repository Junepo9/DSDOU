#pragma once
#include <cstdint>
#include <functional>
namespace dsdou::display {
class DisplayTiming {
public:
 static constexpr uint32_t kDotsPerScanline=355;
 static constexpr uint32_t kVisibleDots=256;
 static constexpr uint32_t kScanlinesPerFrame=263;
 static constexpr uint32_t kVisibleScanlines=192;
 static constexpr uint32_t kVBlankFirstScanline=192;
 static constexpr uint32_t kVBlankLastScanline=261;
 static constexpr uint32_t kSchedulerTicksPerDot=12;
 static constexpr uint64_t kSchedulerTicksPerScanline=uint64_t(kDotsPerScanline)*kSchedulerTicksPerDot;
 static constexpr uint64_t kSchedulerTicksPerFrame=kSchedulerTicksPerScanline*kScanlinesPerFrame;
 using VBlankCallback=std::function<void()>;
 using HBlankCallback=std::function<void()>;
 using ScanlineCallback=std::function<void(uint32_t)>;
 void setVBlankCallback(VBlankCallback cb){onVBlank_=std::move(cb);}
 void setHBlankCallback(HBlankCallback cb){onHBlank_=std::move(cb);}
 void setScanlineCallback(ScanlineCallback cb){onScanline_=std::move(cb);}
 void advanceSchedulerTicks(uint64_t ticks);
 uint64_t completedFrames()const{return completedFrames_;}
 uint32_t scanline()const{return uint32_t(ticksIntoFrame_/kSchedulerTicksPerScanline);}
 uint32_t dot()const{return uint32_t((ticksIntoFrame_%kSchedulerTicksPerScanline)/kSchedulerTicksPerDot);}
 uint64_t schedulerTicksIntoFrame()const{return ticksIntoFrame_;}
 bool inVBlank()const{return scanline()>=kVBlankFirstScanline&&scanline()<=kVBlankLastScanline;}
private:
 uint64_t ticksIntoFrame_=0,completedFrames_=0;
 VBlankCallback onVBlank_;HBlankCallback onHBlank_;ScanlineCallback onScanline_;
};
}
