package com.dsdou
import android.view.Surface
/** Thin Kotlin/JNI boundary. Emulation state and execution belong in the native core. */
class EmulatorController {
 companion object { init { System.loadLibrary("dsdou") } }
 external fun nativeInit(): Boolean
 external fun nativeSetSaveDirectory(path: String)
 external fun nativeShutdown()
 external fun nativeStart(romPath: String): Boolean
 external fun nativeStop()
 external fun nativePause(): Boolean
 external fun nativeResume(): Boolean
 external fun nativeLastError(): String
 external fun nativeAudioAvailable(): Boolean
 /** Input changes are sent on key/touch events, not once per frame. */
 external fun nativeSetInput(keys: Int, extKeys: Int, touchDown: Boolean, touchX: Int, touchY: Int)
 /** Advances exactly one deterministic emulated frame and presents its framebuffer if a Surface is attached. */
 external fun nativeRunFrame(): Int
 external fun nativeSetSurface(surface: Surface?)
 external fun nativeSmokeTest(): Boolean
 external fun nativeDiagnostics(): String
 external fun nativeTestPattern(): Boolean
}
