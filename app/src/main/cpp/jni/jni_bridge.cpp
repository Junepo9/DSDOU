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
 const uint32_t bpp=rgb565?2u:4u;
 if(!buffer.bits||buffer.width<=0||buffer.height<=0||buffer.stride<buffer.width||(!rgba&&!rgbx&&!rgb565)){
  __android_log_print(ANDROID_LOG_ERROR,kLogTag,"Unsupported ANativeWindow buffer bits=%p size=%dx%d stride=%d format=%d",buffer.bits,buffer.width,buffer.height,buffer.stride,buffer.format);
  (void)ANativeWindow_unlockAndPost(g_window);++g_postFail;return false;
 }
 auto*base=static_cast<uint8_t*>(buffer.bits);
 uint64_t hash=1469598103934665603ull,first=0;bool firstSet=false;
 for(uint32_t y=0;y<uint32_t(buffer.height);++y){
  auto*row=base+size_t(y)*size_t(buffer.stride)*bpp;
  const uint32_t sourceY=uint32_t((uint64_t(y)*sourceHeight*2u)/uint32_t(buffer.height));
  const bool lower=sourceY>=sourceHeight;
  const uint32_t sy=sourceY%sourceHeight;
  const uint32_t*src=lower?bottom:top;
  for(uint32_t x=0;x<uint32_t(buffer.width);++x){
   const uint32_t sx=uint32_t((uint64_t(x)*sourceWidth)/uint32_t(buffer.width));
   const uint32_t pixel=src[sy*sourceWidth+sx];
   const uint8_t r=uint8_t(pixel>>16),g=uint8_t(pixel>>8),b=uint8_t(pixel),alpha=uint8_t(pixel>>24);
   uint8_t*dst=row+size_t(x)*bpp;
   if(rgb565){const uint16_t packed=uint16_t((uint16_t(r>>3)<<11)|(uint16_t(g>>2)<<5)|uint16_t(b>>3));std::memcpy(dst,&packed,sizeof(packed));}
   else{dst[0]=r;dst[1]=g;dst[2]=b;dst[3]=rgbx?0xFF:alpha;}
   for(uint32_t k=0;k<bpp;++k){hash^=dst[k];hash*=1099511628211ull;}
   if(!firstSet){first=uint64_t(dst[0])|(uint64_t(dst[1])<<8)|(uint64_t(dst[2])<<16)|(uint64_t(bpp==4?dst[3]:0)<<24);firstSet=true;}
  }
 }
 g_presentedBufferHash.store(hash);g_presentedFirstPixel.store(first);
 if(ANativeWindow_unlockAndPost(g_window)==0){++g_postOk;return true;}
 ++g_postFail;__android_log_print(ANDROID_LOG_ERROR,kLogTag,"ANativeWindow_unlockAndPost failed");return false;
}
const char* windowFormatName(int format){
 switch(format){case WINDOW_FORMAT_RGBA_8888:return "RGBA_8888";case WINDOW_FORMAT_RGBX_8888:return "RGBX_8888";case WINDOW_FORMAT_RGB_565:return "RGB_565";default:return "UNKNOWN";}
}
void presentFrame(){if(!g_window||!g_emulator)return;const auto&f=g_emulator->framebuffer();presentPixels(f.pixels.data(),f.bottomPixels.data(),f.width,f.height);}
jboolean nativeInit(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(!g_emulator)g_emulator=std::make_unique<dsdou::Emulator>();
 if(!g_emulator->init())return JNI_FALSE;
 __android_log_print(ANDROID_LOG_INFO,kLogTag,"Native core initialized");
 return JNI_TRUE;
}
void nativeShutdown(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 g_audio.stop();
 if(g_window){ANativeWindow_release(g_window);g_window=nullptr;}
 if(g_emulator){g_emulator->shutdown();g_emulator.reset();}
 __android_log_print(ANDROID_LOG_INFO,kLogTag,"Native core shutdown");
}
void nativeSetSaveDirectory(JNIEnv*e,jobject,jstring p){
 if(!p)return;const char*c=e->GetStringUTFChars(p,nullptr);if(!c)return;
 {std::lock_guard<std::mutex>l(g_emulatorMutex);if(g_emulator)g_emulator->setSaveDirectory(c);}
 e->ReleaseStringUTFChars(p,c);
}
jboolean nativeStart(JNIEnv*e,jobject,jstring p){
 if(!p)return JNI_FALSE;const char*c=e->GetStringUTFChars(p,nullptr);if(!c)return JNI_FALSE;
 std::string path(c);e->ReleaseStringUTFChars(p,c);
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(!g_emulator)return JNI_FALSE;
 if(!g_emulator->start(path)){
  __android_log_print(ANDROID_LOG_ERROR,kLogTag,"ROM start rejected: %s",g_emulator->lastError().c_str());
  return JNI_FALSE;
 }
 if(!g_audio.start())__android_log_print(ANDROID_LOG_WARN,kLogTag,"AAudio unavailable; running silently");
 __android_log_print(ANDROID_LOG_INFO,kLogTag,"ROM started");
 return JNI_TRUE;
}
jboolean nativePause(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(!g_emulator||!g_emulator->pause())return JNI_FALSE;
 g_audio.stop();
 __android_log_print(ANDROID_LOG_INFO,kLogTag,"Emulation paused");
 return JNI_TRUE;
}
jboolean nativeResume(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(!g_emulator||!g_emulator->resume())return JNI_FALSE;
 if(!g_audio.start())__android_log_print(ANDROID_LOG_WARN,kLogTag,"AAudio unavailable after resume; running silently");
 __android_log_print(ANDROID_LOG_INFO,kLogTag,"Emulation resumed");
 return JNI_TRUE;
}
jstring nativeLastError(JNIEnv*e,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 const std::string error=g_emulator?g_emulator->lastError():"Native emulator is not initialized.";
 return e->NewStringUTF(error.c_str());
}
jboolean nativeAudioAvailable(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 return g_audio.running()?JNI_TRUE:JNI_FALSE;
}
void nativeStop(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 g_audio.stop();if(g_emulator)g_emulator->stop();
 __android_log_print(ANDROID_LOG_INFO,kLogTag,"Emulation stopped");
}
void nativeSetInput(JNIEnv*,jobject,jint keys,jint extKeys,jboolean down,jint x,jint y){
 g_inputKeys.store(uint16_t(keys),std::memory_order_release);
 g_inputExtKeys.store(uint16_t(extKeys),std::memory_order_release);
 g_inputTouchDown.store(down==JNI_TRUE,std::memory_order_release);
 g_inputTouchX.store(uint16_t(x),std::memory_order_release);
 g_inputTouchY.store(uint16_t(y),std::memory_order_release);
}
jint nativeRunFrame(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(!g_emulator)return 0;
 g_emulator->setInput(g_inputKeys.load(std::memory_order_acquire),
  g_inputExtKeys.load(std::memory_order_acquire),g_inputTouchDown.load(std::memory_order_acquire),
  g_inputTouchX.load(std::memory_order_acquire),g_inputTouchY.load(std::memory_order_acquire));
 g_audio.service();
 const jint frame=static_cast<jint>(g_emulator->runFrame());
 if(frame>0){const auto pcm=g_emulator->takeAudioSamples();g_audio.pushSamples(pcm.data(),pcm.size());presentFrame();}
 else if(!g_emulator->lastError().empty())__android_log_print(ANDROID_LOG_ERROR,kLogTag,"Frame stopped: %s",g_emulator->lastError().c_str());
 return frame;
}
void nativeSetSurface(JNIEnv*e,jobject,jobject surface){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(g_window){ANativeWindow_release(g_window);g_window=nullptr;}
 if(surface){
  g_lockOk=0;g_lockFail=0;g_postOk=0;g_postFail=0;g_testPatternPosted=false;g_testPatternHash=0;g_geometryResult=-999;g_bufferFormat=-1;g_bufferStride=0;g_bufferWidth=0;g_bufferHeight=0;g_presentedBufferHash=0;g_presentedFirstPixel=0;
  g_window=ANativeWindow_fromSurface(e,static_cast<jobject>(surface));
  if(g_window){g_geometryResult=ANativeWindow_setBuffersGeometry(g_window,256,384,WINDOW_FORMAT_RGBA_8888);if(g_geometryResult.load()!=0)
   __android_log_print(ANDROID_LOG_ERROR,kLogTag,"Could not configure 256x384 RGBA surface: %d",g_geometryResult.load());}
 }
}
jstring nativeDiagnostics(JNIEnv*e,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(g_emulator)g_emulator->setDiagnosticsEnabled(true);
 std::string d=g_emulator?g_emulator->debugDiagnostics():"DSDOU diagnostics\nCPU=not-initialized\n";
 const bool attached=g_window!=nullptr;
 d+="SURFACE_ATTACHED="+std::string(attached?"true":"false");
 if(attached)d+=" WIDTH="+std::to_string(ANativeWindow_getWidth(g_window))+" HEIGHT="+std::to_string(ANativeWindow_getHeight(g_window));
 char hashText[17],pixelText[9];snprintf(hashText,sizeof(hashText),"%016llX",static_cast<unsigned long long>(g_presentedBufferHash.load()));snprintf(pixelText,sizeof(pixelText),"%08llX",static_cast<unsigned long long>(g_presentedFirstPixel.load()));
 d+="\nSURFACE_GEOMETRY_RESULT="+std::to_string(g_geometryResult.load())+" BUFFER_FORMAT="+windowFormatName(g_bufferFormat.load())+"("+std::to_string(g_bufferFormat.load())+") BUFFER_SIZE="+std::to_string(g_bufferWidth.load())+"x"+std::to_string(g_bufferHeight.load())+" STRIDE="+std::to_string(g_bufferStride.load())+"\n";
 d+="ANATIVEWINDOW_LOCK_OK="+std::to_string(g_lockOk.load())+" LOCK_FAIL="+std::to_string(g_lockFail.load())+" POST_OK="+std::to_string(g_postOk.load())+" POST_FAIL="+std::to_string(g_postFail.load())+"\n";
 d+="PRESENTED_BUFFER_HASH=0x"+std::string(hashText)+" PRESENTED_FIRST_PIXEL=0x"+std::string(pixelText)+"\n";
 d+="TEST_PATTERN_POSTED="+std::string(g_testPatternPosted.load()?"true":"false")+" TEST_PATTERN_HASH="+std::to_string(g_testPatternHash.load())+"\n";
 if(!attached)d+="PRESENTATION_SUMMARY=Surface not attached\n";
 else if(g_lockOk.load()==0)d+="PRESENTATION_SUMMARY=Surface never locked\n";
 else if(g_postOk.load()==0)d+="PRESENTATION_SUMMARY=Surface locked but never posted\n";
 else d+="PRESENTATION_SUMMARY=Surface lock and post succeeded\n";
 __android_log_print(ANDROID_LOG_INFO,kLogTag,"%s",d.c_str());
 __android_log_print(ANDROID_LOG_INFO,"DSDOU/ROM","%s",d.c_str());
 return e->NewStringUTF(d.c_str());
}
jboolean nativeTestPattern(JNIEnv*,jobject){
 std::lock_guard<std::mutex>l(g_emulatorMutex);
 if(!g_window)return JNI_FALSE;
 std::vector<uint32_t>top(256u*192u),bottom(256u*192u);
 const uint32_t colors[8]={0xFFFF0000u,0xFFFF8000u,0xFFFFFF00u,0xFF00FF00u,0xFF00FFFFu,0xFF0000FFu,0xFFFF00FFu,0xFFFFFFFFu};
 for(uint32_t y=0;y<192;++y)for(uint32_t x=0;x<256;++x){top[y*256u+x]=colors[x/32u];bottom[y*256u+x]=(((x/16u)^(y/16u))&1u)?0xFF202020u:0xFFFFFFFFu;}
 uint64_t hash=1469598103934665603ull;uint64_t topNonBlack=0,bottomNonBlack=0;
 auto mix=[&](const std::vector<uint32_t>&pixels,uint64_t&count){for(uint32_t pixel:pixels){if((pixel&0x00FFFFFFu)!=0)++count;for(unsigned b=0;b<4;++b){hash^=uint8_t(pixel>>(b*8));hash*=1099511628211ull;}}};
 mix(top,topNonBlack);mix(bottom,bottomNonBlack);
 const bool ok=presentPixels(top.data(),bottom.data(),256,192);g_testPatternHash=hash;g_testPatternPosted=ok;
 __android_log_print(ok?ANDROID_LOG_INFO:ANDROID_LOG_ERROR,kLogTag,"Test pattern stats top_nonblack=%llu bottom_nonblack=%llu framebuffer_hash=0x%016llX posted=%s",static_cast<unsigned long long>(topNonBlack),static_cast<unsigned long long>(bottomNonBlack),static_cast<unsigned long long>(hash),ok?"true":"false");
 return ok?JNI_TRUE:JNI_FALSE;
}
jboolean nativeSmokeTest(JNIEnv*,jobject){return dsdou::nativeSmokeTestCore()?JNI_TRUE:JNI_FALSE;}
JNINativeMethod kMethods[]={
 {const_cast<char*>("nativeInit"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeInit)},
 {const_cast<char*>("nativeShutdown"),const_cast<char*>("()V"),reinterpret_cast<void*>(nativeShutdown)},
 {const_cast<char*>("nativeSetSaveDirectory"),const_cast<char*>("(Ljava/lang/String;)V"),reinterpret_cast<void*>(nativeSetSaveDirectory)},
 {const_cast<char*>("nativeStart"),const_cast<char*>("(Ljava/lang/String;)Z"),reinterpret_cast<void*>(nativeStart)},
 {const_cast<char*>("nativeStop"),const_cast<char*>("()V"),reinterpret_cast<void*>(nativeStop)},
 {const_cast<char*>("nativePause"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativePause)},
 {const_cast<char*>("nativeResume"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeResume)},
 {const_cast<char*>("nativeLastError"),const_cast<char*>("()Ljava/lang/String;"),reinterpret_cast<void*>(nativeLastError)},
 {const_cast<char*>("nativeAudioAvailable"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeAudioAvailable)},
 {const_cast<char*>("nativeSetInput"),const_cast<char*>("(IIZII)V"),reinterpret_cast<void*>(nativeSetInput)},
 {const_cast<char*>("nativeRunFrame"),const_cast<char*>("()I"),reinterpret_cast<void*>(nativeRunFrame)},
 {const_cast<char*>("nativeSetSurface"),const_cast<char*>("(Landroid/view/Surface;)V"),reinterpret_cast<void*>(nativeSetSurface)},
 {const_cast<char*>("nativeSmokeTest"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeSmokeTest)},
 {const_cast<char*>("nativeDiagnostics"),const_cast<char*>("()Ljava/lang/String;"),reinterpret_cast<void*>(nativeDiagnostics)},
 {const_cast<char*>("nativeTestPattern"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeTestPattern)}};
}
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*vm,void*){
 JNIEnv*env=nullptr;if(vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK)return JNI_ERR;
 jclass c=env->FindClass("com/dsdou/EmulatorController");if(!c)return JNI_ERR;
 const auto n=static_cast<jint>(sizeof(kMethods)/sizeof(kMethods[0]));
 if(env->RegisterNatives(c,kMethods,n)!=JNI_OK){env->DeleteLocalRef(c);return JNI_ERR;}
 env->DeleteLocalRef(c);return JNI_VERSION_1_6;
}
