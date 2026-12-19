package com.dsdou

import android.content.Intent
import android.os.Bundle
import android.view.Choreographer
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import androidx.activity.ComponentActivity
import java.io.File
import java.util.concurrent.Executors

class MainActivity : ComponentActivity(), SurfaceHolder.Callback {
    private lateinit var emulator: EmulatorController
    private lateinit var status: TextView
    private lateinit var screen: SurfaceView
    private var selectedRom: File? = null
    private var running = false
    private var pressedKeys = 0
    private var pressedExtKeys = 0
    private var touchDown = false
    private var touchX = 0x800
    private var touchY = 0x800

    private fun pushInput() {
        emulator.nativeSetInput(pressedKeys, pressedExtKeys, touchDown, touchX, touchY)
    }
    private val worker = Executors.newSingleThreadExecutor()

    private val frameCallback = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (!running) return
            worker.execute {
                val frame = emulator.nativeRunFrame()
                runOnUiThread {
                    if (!running) return@runOnUiThread
                    if (frame == 0) {
                        running = false
                        status.text = "Execution stopped (frame error or stopped core)."
                        return@runOnUiThread
                    }
                    status.text = "DSDOU — frame $frame"
                    Choreographer.getInstance().postFrameCallback(this)
                }
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        emulator = EmulatorController()
        val initialized = emulator.nativeInit()
        emulator.nativeSetSaveDirectory(File(filesDir, "dsdou/saves").absolutePath)
        pushInput()
        status = TextView(this).apply {
            text = if (initialized) "DSDOU ready. Select a homebrew image you are authorized to use."
                   else "Native initialization failed."
            textSize = 14f
            setPadding(16, 12, 16, 12)
        }
        screen = SurfaceView(this).apply {
            holder.addCallback(this@MainActivity)
            setBackgroundColor(android.graphics.Color.BLACK)
            setOnTouchListener { _, event ->
                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE -> {
                        val viewWidth = width.coerceAtLeast(1).toFloat()
                        val viewHeight = height.coerceAtLeast(1).toFloat()
                        val px = (event.x / viewWidth * 256f).toInt().coerceIn(0, 255)
                        val py = (event.y / viewHeight * 384f).toInt()
                        if (py in 192..383) {
                            touchDown = true
                            val bottomY = (py - 192).coerceIn(0, 191)
                            // Approximate the 12-bit ADC range; firmware calibration is not emulated.
                            touchX = 0x100 + px * (0xED0 - 0x100) / 255
                            touchY = 0x0B0 + bottomY * (0xF20 - 0x0B0) / 191
                        } else {
                            touchDown = false
                        }
                    }
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> touchDown = false
                    else -> return@setOnTouchListener false
                }
                pushInput()
                true
            }
        }
        val open = Button(this).apply {
            text = "Open homebrew image"
            setOnClickListener {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "application/octet-stream"
                }
                startActivityForResult(intent, 41)
            }
        }
        val start = Button(this).apply {
            text = "Start"
            setOnClickListener {
                if (running) return@setOnClickListener
                val file = selectedRom
                if (file == null) {
                    status.text = "Choose a user-supplied homebrew image first."
                    return@setOnClickListener
                }
                if (emulator.nativeStart(file.absolutePath)) {
                    running = true
                    status.text = "Running."
                    Choreographer.getInstance().postFrameCallback(frameCallback)
                } else {
                    status.text = "Image rejected: header or load validation failed."
                }
            }
        }
        val stop = Button(this).apply {
            text = "Stop"
            setOnClickListener {
                running = false
                Choreographer.getInstance().removeFrameCallback(frameCallback)
                emulator.nativeStop()
                status.text = "Stopped."
            }
        }
        val controls = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            addView(open, LinearLayout.LayoutParams(0, 48, 1f))
            addView(start, LinearLayout.LayoutParams(0, 48, 1f))
            addView(stop, LinearLayout.LayoutParams(0, 48, 1f))
        }
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(status, LinearLayout.LayoutParams(-1, -2))
            addView(screen, LinearLayout.LayoutParams(-1, 0, 1f))
            addView(controls)
        }
        setContentView(root)
    }

    @Deprecated("Uses document picker result for Android 10 compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == 41 && resultCode == RESULT_OK) {
            val uri = data?.data ?: return
            try {
                val target = File(cacheDir, "selected-homebrew.nds")
                contentResolver.openInputStream(uri)?.use { input ->
                    target.outputStream().use { output -> input.copyTo(output) }
                }
                selectedRom = target
                status.text = "Selected: ${target.name} (validated at start)."
            } catch (_: Exception) {
                status.text = "Could not read the selected file."
            }
        }
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        emulator.nativeSetSurface(holder.surface)
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        emulator.nativeSetSurface(holder.surface)
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        emulator.nativeSetSurface(null)
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        val pressed = event.action != KeyEvent.ACTION_UP
        val keyBit = when (event.keyCode) {
            KeyEvent.KEYCODE_Z, KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_DPAD_CENTER -> 0
            KeyEvent.KEYCODE_X, KeyEvent.KEYCODE_BUTTON_B -> 1
            KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_BUTTON_SELECT -> 2
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_BUTTON_START -> 3
            KeyEvent.KEYCODE_DPAD_RIGHT -> 4
            KeyEvent.KEYCODE_DPAD_LEFT -> 5
            KeyEvent.KEYCODE_DPAD_UP -> 6
            KeyEvent.KEYCODE_DPAD_DOWN -> 7
            KeyEvent.KEYCODE_W, KeyEvent.KEYCODE_BUTTON_R1 -> 8
            KeyEvent.KEYCODE_Q, KeyEvent.KEYCODE_BUTTON_L1 -> 9
            else -> null
        }
        if (keyBit != null) {
            pressedKeys = if (pressed) pressedKeys or (1 shl keyBit) else pressedKeys and (1 shl keyBit).inv()
            pushInput()
            return true
        }
        val extBit = when (event.keyCode) {
            KeyEvent.KEYCODE_C, KeyEvent.KEYCODE_BUTTON_X -> 0
            KeyEvent.KEYCODE_V, KeyEvent.KEYCODE_BUTTON_Y -> 1
            else -> null
        }
        if (extBit != null) {
            pressedExtKeys = if (pressed) pressedExtKeys or (1 shl extBit) else pressedExtKeys and (1 shl extBit).inv()
            pushInput()
            return true
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onPause() {
        pressedKeys = 0
        pressedExtKeys = 0
        touchDown = false
        pushInput()
        running = false
        Choreographer.getInstance().removeFrameCallback(frameCallback)
        super.onPause()
    }

    override fun onDestroy() {
        pressedKeys = 0
        pressedExtKeys = 0
        touchDown = false
        pushInput()
        running = false
        Choreographer.getInstance().removeFrameCallback(frameCallback)
        worker.shutdown()
        emulator.nativeStop()
        emulator.nativeShutdown()
        super.onDestroy()
    }
}
