package com.dsdou
/** Thin Kotlin/JNI boundary. Emulation state and execution belong in the native core. */
class EmulatorController {
    companion object { init { System.loadLibrary("dsdou") } }
    external fun nativeInit(): Boolean
    external fun nativeShutdown()
    external fun nativeStart(romPath: String): Boolean
    external fun nativeStop()
    external fun nativeRunFrame(): Int
    /** Runs a native core smoke check; this does not boot or execute a DS title. */
    external fun nativeSmokeTest(): Boolean
}
