#include <jni.h>

#include <memory>
#include <mutex>
#include <string>

#include "emulator.h"

namespace {

std::mutex g_emulatorMutex;
std::unique_ptr<dsdou::Emulator> g_emulator;

jboolean nativeInit(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lock(g_emulatorMutex);
    if (!g_emulator) {
        g_emulator = std::make_unique<dsdou::Emulator>();
    }
    return g_emulator->init() ? JNI_TRUE : JNI_FALSE;
}

void nativeShutdown(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lock(g_emulatorMutex);
    if (g_emulator) {
        g_emulator->shutdown();
        g_emulator.reset();
    }
}

jboolean nativeStart(JNIEnv* env, jobject, jstring romPath) {
    if (romPath == nullptr) {
        return JNI_FALSE;
    }

    const char* chars = env->GetStringUTFChars(romPath, nullptr);
    if (chars == nullptr) {
        return JNI_FALSE;
    }

    const std::string path(chars);
    env->ReleaseStringUTFChars(romPath, chars);

    std::lock_guard<std::mutex> lock(g_emulatorMutex);
    if (!g_emulator) {
        return JNI_FALSE;
    }
    return g_emulator->start(path) ? JNI_TRUE : JNI_FALSE;
}

void nativeStop(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lock(g_emulatorMutex);
    if (g_emulator) {
        g_emulator->stop();
    }
}

jint nativeRunFrame(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lock(g_emulatorMutex);
    if (!g_emulator) {
        return 0;
    }
    return static_cast<jint>(g_emulator->runFrame());
}

JNINativeMethod kMethods[] = {
    {const_cast<char*>("nativeInit"), const_cast<char*>("()Z"),
     reinterpret_cast<void*>(nativeInit)},
    {const_cast<char*>("nativeShutdown"), const_cast<char*>("()V"),
     reinterpret_cast<void*>(nativeShutdown)},
    {const_cast<char*>("nativeStart"), const_cast<char*>("(Ljava/lang/String;)Z"),
     reinterpret_cast<void*>(nativeStart)},
    {const_cast<char*>("nativeStop"), const_cast<char*>("()V"),
     reinterpret_cast<void*>(nativeStop)},
    {const_cast<char*>("nativeRunFrame"), const_cast<char*>("()I"),
     reinterpret_cast<void*>(nativeRunFrame)},
};

} // namespace

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        return JNI_ERR;
    }

    jclass controllerClass = env->FindClass("com/dsdou/EmulatorController");
    if (controllerClass == nullptr) {
        return JNI_ERR;
    }

    const jint methodCount = static_cast<jint>(sizeof(kMethods) / sizeof(kMethods[0]));
    if (env->RegisterNatives(controllerClass, kMethods, methodCount) != JNI_OK) {
        env->DeleteLocalRef(controllerClass);
        return JNI_ERR;
    }

    env->DeleteLocalRef(controllerClass);
    return JNI_VERSION_1_6;
}
