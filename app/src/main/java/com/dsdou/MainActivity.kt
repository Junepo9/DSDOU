package com.dsdou

import android.os.Bundle
import android.widget.TextView
import androidx.activity.ComponentActivity

class MainActivity : ComponentActivity() {
    private lateinit var emulator: EmulatorController

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        emulator = EmulatorController()
        val initialized = emulator.nativeInit()

        val status = if (initialized) {
            "DSDOU P0 skeleton running"
        } else {
            "DSDOU native initialization failed"
        }

        setContentView(TextView(this).apply {
            text = status
            textSize = 18f
            setPadding(32, 32, 32, 32)
        })
    }

    override fun onDestroy() {
        if (::emulator.isInitialized) {
            emulator.nativeShutdown()
        }
        super.onDestroy()
    }
}
