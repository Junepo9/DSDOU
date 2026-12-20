#include <jni.h>
#include <android/log.h>
#include <atomic>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "emulator.h"
#include "audio/audio_backend.h"
#include "smoke_test.h"
namespace {
std::mutex g_emulatorMutex;
std::unique_ptr<dsdou::Emulator> g_emulator;
dsdou::audio::AudioBackend g_audio;
ANativeWindow* g_window=nullptr;
std::atomic<uint16_t> g_inputKeys{0},g_inputExtKeys{0},g_inputTouchX{0x800},g_inputTouchY{0x800};
std::atomic<bool> g_inputTouchDown{false};
constexpr const char* kLogTag="DSDOU";
std::atomic<uint64_t> g_lockOk{0},g_lockFail{0},g_postOk{0},g_postFail{0},g_testPatternHash{0};
std::atomic<bool> g_testPatternPosted{false};
std::atomic<int> g_geometryResult{-999},g_bufferFormat{-1},g_bufferStride{0},g_bufferWidth{0},g_bufferHeight{0};
std::atomic<uint64_t> g_presentedBufferHash{0},g_presentedFirstPixel{0};
bool presentPixels(const uint32_t*top,const uint32_t*bottom,uint32_t sourceWidth,uint32_t sourceHeight){
 if(!g_window||!top||!bottom||sourceWidth==0||sourceHeight==0)return false;
 ANativeWindow_Buffer buffer{};
 if(ANativeWindow_lock(g_window,&buffer,nullptr)!=0){++g_lockFail;__android_log_print(ANDROID_LOG_WARN,kLogTag,"ANativeWindow_lock failed");return false;}
 ++g_lockOk;
 g_bufferFormat.store(buffer.format);g_bufferStride.store(buffer.stride);
 g_bufferWidth.store(buffer.width);g_bufferHeight.store(buffer.height);
 const bool rgba=buffer.format==WINDOW_FORMAT_RGBA_8888;
 const bool rgbx=buffer.format==WINDOW_FORMAT_RGBX_8888;
 const bool rgb565=buffer.format==WINDOW_FORMAT_RGB_565;
 const uint32_t bytesPerPixel=rgb565?2u:4u;
 if(!buffer.bits||buffer.width<=0||buffer.height<=0||buffer.stride<buffer.width||(!rgba&&!rgbx&&!rgb565)){
  __android_log_print(ANDROID_LOG_ERROR,kLogTag,"Unsupported ANativeWindow buffer bits=%p size=%dx%d stride=%d format=%d",buffer.bits,buffer.width,buffer.height,buffer.stride,buffer.format);
  (void)ANativeWindow_unlockAndPost(g_window);++g_postFail;return false;
 }
 auto*base=static_cast<uint8_t*>(buffer.bits);
 uint64_t hash=1469598103934665603ull,first=0;bool firstSet=false;
 for(uint32_t y=0;y<uint32_t(buffer.height);++y){
  auto*row=base+size_t(y)*size_t(buffer.stride)*bytesPerPixel;
  const uint32_t sourceY=(uint64_t(y)*sourceHeight*2u)/uint32_t(buffer.height);
  const bool lower=sourceY>=sourceHeight;
  const uint32_t sy=sourceY%sourceHeight;
  const uint32_t*src=lower?bottom:top;
  for(uint32_t x=0;x<uint32_t(buffer.width);++x){
   const uint32_t sx=(uint64_t(x)*sourceWidth)/uint32_t(buffer.width);
   const uint32_t pixel=src[sy*sourceWidth+sx];
   const uint8_t r=uint8_t(pixel>>16),g=uint8_t(pixel>>8),b=uint8_t(pixel),alpha=uint8_t(pixel>>24);
   uint8_t*dst=row+size_t(x)*bytesPerPixel;
   if(rgb565){
    const uint16_t packed=uint16_t((uint16_t(r>>3)<<11)|(uint16_t(g>>2)<<5)|uint16_t(b>>3));
    std::memcpy(dst,&packed,sizeof(packed));
   }else{dst[0]=r;dst[1]=g;dst[2]=b;dst[3]=rgbx?0xFF:alpha;}
   for(uint32_t k=0;k<bytesPerPixel;++k){hash^=dst[k];hash*=1099511628211ull;}
   if(!firstSet){first=uint64_t(dst[0])|(uint64_t(dst[1])<<8)|(uint64_t(dst[2])<<16)|(uint64_t(bytesPerPixel==4?dst[3]:0)<<24);firstSet=true;}
  }
 }
 g_presentedBufferHash.store(hash);g_presentedFirstPixel.store(first);
 if(ANativeWindow_unlockAndPost(g_window)==0){++g_postOk;return true;}
 ++g_postFail;__android_log_print(ANDROID_LOG_ERROR,kLogTag,"ANativeWindow_unlockAndPost failed");return false;
}
const char* windowFormatName(int format){
 switch(format){case WINDOW_FORMAT_RGBA_8888:return "RGBA_8888";case WINDOW_FORMAT_RGBX_8888:return "RGBX_8888";case WINDOW_FORMAT_RGB_565:return "RGB_565";default:return "UNKNOWN";}
}
