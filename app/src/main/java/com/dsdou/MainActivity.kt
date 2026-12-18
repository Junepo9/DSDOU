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

        val smokePassed = initialized && emulator.nativeSmokeTest()
        val status = when {
            !initialized -> "DSDOU native initialization failed"
            smokePassed -> "DSDOU P2 core initialized. Synthetic homebrew smoke passed; not a playable emulator."
            else -> "DSDOU P2 core initialized, but the native homebrew smoke test failed."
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
