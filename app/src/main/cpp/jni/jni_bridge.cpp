#include <jni.h>
#include <memory>
#include <mutex>
#include <string>
#include "emulator.h"
#include "smoke_test.h"
namespace {
std::mutex g_emulatorMutex;std::unique_ptr<dsdou::Emulator> g_emulator;
jboolean nativeInit(JNIEnv*,jobject){std::lock_guard<std::mutex>l(g_emulatorMutex);if(!g_emulator)g_emulator=std::make_unique<dsdou::Emulator>();return g_emulator->init()?JNI_TRUE:JNI_FALSE;}
void nativeShutdown(JNIEnv*,jobject){std::lock_guard<std::mutex>l(g_emulatorMutex);if(g_emulator){g_emulator->shutdown();g_emulator.reset();}}
jboolean nativeStart(JNIEnv*e,jobject,jstring p){if(!p)return JNI_FALSE;const char*c=e->GetStringUTFChars(p,nullptr);if(!c)return JNI_FALSE;std::string path(c);e->ReleaseStringUTFChars(p,c);std::lock_guard<std::mutex>l(g_emulatorMutex);return g_emulator&&g_emulator->start(path)?JNI_TRUE:JNI_FALSE;}
void nativeStop(JNIEnv*,jobject){std::lock_guard<std::mutex>l(g_emulatorMutex);if(g_emulator)g_emulator->stop();}
jint nativeRunFrame(JNIEnv*,jobject){std::lock_guard<std::mutex>l(g_emulatorMutex);return g_emulator?static_cast<jint>(g_emulator->runFrame()):0;}
jboolean nativeSmokeTest(JNIEnv*,jobject){return dsdou::nativeSmokeTestCore()?JNI_TRUE:JNI_FALSE;}
JNINativeMethod kMethods[]={
 {const_cast<char*>("nativeInit"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeInit)},
 {const_cast<char*>("nativeShutdown"),const_cast<char*>("()V"),reinterpret_cast<void*>(nativeShutdown)},
 {const_cast<char*>("nativeStart"),const_cast<char*>("(Ljava/lang/String;)Z"),reinterpret_cast<void*>(nativeStart)},
 {const_cast<char*>("nativeStop"),const_cast<char*>("()V"),reinterpret_cast<void*>(nativeStop)},
 {const_cast<char*>("nativeRunFrame"),const_cast<char*>("()I"),reinterpret_cast<void*>(nativeRunFrame)},
 {const_cast<char*>("nativeSmokeTest"),const_cast<char*>("()Z"),reinterpret_cast<void*>(nativeSmokeTest)}};
}
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*vm,void*){JNIEnv*env=nullptr;if(vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK)return JNI_ERR;jclass c=env->FindClass("com/dsdou/EmulatorController");if(!c)return JNI_ERR;auto n=static_cast<jint>(sizeof(kMethods)/sizeof(kMethods[0]));if(env->RegisterNatives(c,kMethods,n)!=JNI_OK){env->DeleteLocalRef(c);return JNI_ERR;}env->DeleteLocalRef(c);return JNI_VERSION_1_6;}
