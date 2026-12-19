#include <jni.h>
#include <android/log.h>
#include <atomic>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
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
void presentFrame(){
 if(!g_window||!g_emulator)return;
 const auto&frame=g_emulator->framebuffer();
 ANativeWindow_Buffer buffer{};
 if(ANativeWindow_lock(g_window,&buffer,nullptr)!=0){
  __android_log_print(ANDROID_LOG_WARN,kLogTag,"ANativeWindow_lock failed");
  return;
 }
 const uint32_t width=std::min<uint32_t>(frame.width,uint32_t(buffer.width));
 const uint32_t height=std::min<uint32_t>(frame.height*2u,uint32_t(buffer.height));
 auto*base=static_cast<uint8_t*>(buffer.bits);
 for(uint32_t y=0;y<height;++y){
  auto*row=base+y*buffer.stride*4;
  const uint32_t sourceY=y%frame.height;
  const auto&source=(y<frame.height)?frame.pixels:frame.bottomPixels;
  for(uint32_t x=0;x<width;++x){
   const uint32_t p=source[sourceY*frame.width+x];
   row[x*4+0]=uint8_t(p>>16);row[x*4+1]=uint8_t(p>>8);
   row[x*4+2]=uint8_t(p);row[x*4+3]=uint8_t(p>>24);
  }
 }
 ANativeWindow_unlockAndPost(g_window);
}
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
  g_window=ANativeWindow_fromSurface(e,static_cast<jobject>(surface));
  if(g_window&&ANativeWindow_setBuffersGeometry(g_window,256,384,WINDOW_FORMAT_RGBA_8888)!=0)
   __android_log_print(ANDROID_LOG_ERROR,kLogTag,"Could not configure 256x384 RGBA surface");
 }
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
 {const_cast<char*>("nativeSmokeTest"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeSmokeTest)}};
}
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*vm,void*){
 JNIEnv*env=nullptr;if(vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK)return JNI_ERR;
 jclass c=env->FindClass("com/dsdou/EmulatorController");if(!c)return JNI_ERR;
 const auto n=static_cast<jint>(sizeof(kMethods)/sizeof(kMethods[0]));
 if(env->RegisterNatives(c,kMethods,n)!=JNI_OK){env->DeleteLocalRef(c);return JNI_ERR;}
 env->DeleteLocalRef(c);return JNI_VERSION_1_6;
}
