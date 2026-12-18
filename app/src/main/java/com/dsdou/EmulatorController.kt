package com.dsdou
import android.view.Surface
/** Thin Kotlin/JNI boundary. Emulation state and execution belong in the native core. */
class EmulatorController {
 companion object { init { System.loadLibrary("dsdou") } }
 external fun nativeInit(): Boolean
 external fun nativeShutdown()
 external fun nativeStart(romPath: String): Boolean
 external fun nativeStop()
 /** Advances exactly one deterministic emulated frame and presents its framebuffer if a Surface is attached. */
 external fun nativeRunFrame(): Int
 external fun nativeSetSurface(surface: Surface?)
 external fun nativeSmokeTest(): Boolean
}
