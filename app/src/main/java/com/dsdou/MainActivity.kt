package com.dsdou

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.util.Log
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
import java.io.IOException
import java.security.MessageDigest
import java.util.Locale
import java.util.concurrent.Executors

class MainActivity : ComponentActivity(), SurfaceHolder.Callback {
    companion object {
        private const val TAG = "DSDOU"
        private const val PICK_ROM_REQUEST = 41
        private const val MAX_ROM_BYTES = 512L * 1024L * 1024L
    }

    private lateinit var emulator: EmulatorController
    private lateinit var status: TextView
    private lateinit var screen: SurfaceView
    private lateinit var pauseResumeButton: Button
    private val worker = Executors.newSingleThreadExecutor()

    private var selectedRom: File? = null
    private var selectedRomName = ""
    private var starting = false
    private var running = false
    private var paused = false
    private var frameInFlight = false
    private var stateVersion = 0
    private var resumeAfterLifecyclePause = false

    private var pressedKeys = 0
    private var pressedExtKeys = 0
    private var touchDown = false
    private var touchX = 0x800
    private var touchY = 0x800

    private fun pushInput() {
        emulator.nativeSetInput(pressedKeys, pressedExtKeys, touchDown, touchX, touchY)
    }

    private fun releaseInput() {
        pressedKeys = 0
        pressedExtKeys = 0
        touchDown = false
        pushInput()
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    private val frameCallback = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (!running || frameInFlight) return
            frameInFlight = true
            val version = stateVersion
            worker.execute {
                val frame: Int
                val error: String
                try {
                    frame = emulator.nativeRunFrame()
                    error = if (frame == 0) emulator.nativeLastError() else ""
                } catch (failure: Throwable) {
                    Log.e(TAG, "Native frame call failed", failure)
                    runOnUiThread {
                        frameInFlight = false
                        if (version == stateVersion) {
                            running = false
                            status.text = "Runtime error: ${failure.message ?: "native frame failed"}"
                        }
                    }
                    return@execute
                }
                runOnUiThread {
                    frameInFlight = false
                    if (version != stateVersion || !running) return@runOnUiThread
                    if (frame == 0) {
                        running = false
                        paused = false
                        pauseResumeButton.text = "Pause"
                        Choreographer.getInstance().removeFrameCallback(this)
                        status.text = if (error.isBlank()) "Execution stopped." else "Error: $error"
                        Log.e(TAG, "Emulation stopped: $error")
                        return@runOnUiThread
                    }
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

        status = TextView(this).apply {
            text = if (initialized) {
                "DSDOU ready. Select a legal homebrew .nds image."
            } else {
                "Native initialization failed."
            }
            textSize = 14f
            setPadding(dp(12), dp(8), dp(12), dp(8))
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

        val openButton = Button(this).apply {
            text = "Pick ROM"
            setOnClickListener { launchRomPicker() }
        }
        val startButton = Button(this).apply {
            text = "Start"
            setOnClickListener { startEmulation() }
        }
        pauseResumeButton = Button(this).apply {
            text = "Pause"
            setOnClickListener {
                when {
                    running -> pauseEmulation()
                    paused -> resumeEmulation()
                }
            }
        }
        val stopButton = Button(this).apply {
            text = "Stop"
            setOnClickListener { stopEmulation() }
        }

        fun actionRow(vararg buttons: Button): LinearLayout =
            LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                buttons.forEach { addView(it, LinearLayout.LayoutParams(0, dp(44), 1f)) }
            }

        val dpadRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            addView(keyButton("←", keyBit = 5), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("↑", keyBit = 6), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("↓", keyBit = 7), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("→", keyBit = 4), LinearLayout.LayoutParams(0, dp(42), 1f))
        }
        val faceRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            addView(keyButton("A", keyBit = 0), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("B", keyBit = 1), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("X", extBit = 0), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("Y", extBit = 1), LinearLayout.LayoutParams(0, dp(42), 1f))
        }
        val systemRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            addView(keyButton("L", keyBit = 9), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("R", keyBit = 8), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("Select", keyBit = 2), LinearLayout.LayoutParams(0, dp(42), 1f))
            addView(keyButton("Start", keyBit = 3), LinearLayout.LayoutParams(0, dp(42), 1f))
        }

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(status, LinearLayout.LayoutParams(-1, -2))
            addView(screen, LinearLayout.LayoutParams(-1, 0, 1f))
            addView(actionRow(openButton, startButton, pauseResumeButton, stopButton))
            addView(dpadRow)
            addView(faceRow)
            addView(systemRow)
        }
        setContentView(root)
        if (!initialized) Log.e(TAG, "Native initialization failed")
    }

    private fun keyButton(label: String, keyBit: Int? = null, extBit: Int? = null): Button {
        return Button(this).apply {
            text = label
            setPadding(dp(2), 0, dp(2), 0)
            setOnTouchListener { _, event ->
                val down = event.actionMasked == MotionEvent.ACTION_DOWN ||
                    event.actionMasked == MotionEvent.ACTION_MOVE ||
                    event.actionMasked == MotionEvent.ACTION_POINTER_DOWN
                if (keyBit != null) {
                    val mask = 1 shl keyBit
                    pressedKeys = if (down) pressedKeys or mask else pressedKeys and mask.inv()
                }
                if (extBit != null) {
                    val mask = 1 shl extBit
                    pressedExtKeys = if (down) pressedExtKeys or mask else pressedExtKeys and mask.inv()
                }
                pushInput()
                true
            }
        }
    }

    private fun launchRomPicker() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        startActivityForResult(intent, PICK_ROM_REQUEST)
    }

    @Deprecated("Uses ACTION_OPEN_DOCUMENT result for Android 10 compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != PICK_ROM_REQUEST || resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        // A successful selection means the previous ROM should stay paused until
        // the user explicitly starts the newly imported image.
        resumeAfterLifecyclePause = false
        status.text = "Importing selected ROM into app storage…"
        worker.execute {
            try {
                val imported = copyRomToPrivateStorage(uri)
                runOnUiThread {
                    selectedRom = imported.first
                    selectedRomName = imported.second
                    status.text = "Selected: $selectedRomName"
                    Log.i(TAG, "Imported ROM to app-private storage: ${imported.first.name}")
                }
            } catch (failure: Exception) {
                Log.e(TAG, "ROM import failed", failure)
                runOnUiThread { status.text = "Import error: ${failure.message ?: "could not read file"}" }
            }
        }
    }

    private fun copyRomToPrivateStorage(uri: Uri): Pair<File, String> {
        val displayName = contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { cursor ->
                if (cursor.moveToFirst()) cursor.getString(0) else null
            } ?: "selected.nds"
        if (!displayName.endsWith(".nds", ignoreCase = true)) {
            throw IOException("Choose a .nds homebrew image.")
        }

        val directory = File(filesDir, "dsdou/roms")
        if (!directory.exists() && !directory.mkdirs()) {
            throw IOException("Could not create the private ROM directory.")
        }
        val temporary = File(directory, "import-${System.nanoTime()}.nds.tmp")
        val digest = MessageDigest.getInstance("SHA-256")
        var totalBytes = 0L
        try {
            val input = contentResolver.openInputStream(uri)
                ?: throw IOException("The selected document could not be opened.")
            input.use { source ->
                temporary.outputStream().buffered().use { destination ->
                    val buffer = ByteArray(64 * 1024)
                    while (true) {
                        val count = source.read(buffer)
                        if (count < 0) break
                        totalBytes += count
                        if (totalBytes > MAX_ROM_BYTES) {
                            throw IOException("ROM image exceeds the 512 MiB import limit.")
                        }
                        digest.update(buffer, 0, count)
                        destination.write(buffer, 0, count)
                    }
                }
            }
            if (totalBytes < 0x200L) throw IOException("The selected file is shorter than an NDS header.")
            val hash = digest.digest().joinToString("") { String.format(Locale.US, "%02x", it.toInt() and 0xff) }
            val target = File(directory, "$hash.nds")
            if (target.exists()) {
                temporary.delete()
            } else if (!temporary.renameTo(target)) {
                throw IOException("Could not finalize the imported ROM file.")
            }
            return Pair(target, displayName)
        } catch (failure: Exception) {
            temporary.delete()
            throw failure
        }
    }

    private fun startEmulation() {
        if (starting || running) return
        val file = selectedRom
        if (file == null || !file.isFile) {
            status.text = "Pick a user-supplied .nds homebrew image first."
            return
        }
        val version = ++stateVersion
        starting = true
        status.text = "Starting $selectedRomName…"
        worker.execute {
            val started = emulator.nativeStart(file.absolutePath)
            val error = if (started) "" else emulator.nativeLastError()
            val audioAvailable = started && emulator.nativeAudioAvailable()
            runOnUiThread {
                if (version != stateVersion) return@runOnUiThread
                starting = false
                if (!started) {
                    running = false
                    paused = false
                    status.text = "ROM error: ${error.ifBlank { "image could not be loaded" }}"
                    Log.e(TAG, "ROM start failed: $error")
                } else {
                    running = true
                    paused = false
                    pauseResumeButton.text = "Pause"
                    status.text = if (audioAvailable) "Running: $selectedRomName" else {
                        "Running silently: AAudio is unavailable."
                    }
                    if (!audioAvailable) Log.w(TAG, "AAudio unavailable; emulation continues silently")
                    Choreographer.getInstance().postFrameCallback(frameCallback)
                }
            }
        }
    }

    private fun pauseEmulation() {
        if (!running) return
        val version = ++stateVersion
        running = false
        paused = true
        Choreographer.getInstance().removeFrameCallback(frameCallback)
        releaseInput()
        status.text = "Pausing…"
        worker.execute {
            val ok = emulator.nativePause()
            val error = emulator.nativeLastError()
            runOnUiThread {
                if (version != stateVersion) return@runOnUiThread
                if (ok) {
                    pauseResumeButton.text = "Resume"
                    status.text = if (error.isBlank()) "Paused." else "Paused (save warning): $error"
                } else {
                    paused = false
                    status.text = "Pause failed: ${error.ifBlank { "core is not running" }}"
                }
            }
        }
    }

    private fun resumeEmulation() {
        if (!paused) return
        val version = ++stateVersion
        status.text = "Resuming…"
        worker.execute {
            val ok = emulator.nativeResume()
            val error = emulator.nativeLastError()
            val audioAvailable = ok && emulator.nativeAudioAvailable()
            runOnUiThread {
                if (version != stateVersion) return@runOnUiThread
                if (ok) {
                    paused = false
                    running = true
                    pauseResumeButton.text = "Pause"
                    status.text = when {
                        !error.isBlank() -> "Running (save warning): $error"
                        audioAvailable -> "Running: $selectedRomName"
                        else -> "Running silently: AAudio is unavailable."
                    }
                    Choreographer.getInstance().postFrameCallback(frameCallback)
                } else {
                    paused = false
                    status.text = "Resume failed: ${error.ifBlank { "no paused ROM is loaded" }}"
                }
            }
        }
    }

    private fun stopEmulation() {
        val version = ++stateVersion
        starting = false
        running = false
        paused = false
        Choreographer.getInstance().removeFrameCallback(frameCallback)
        releaseInput()
        status.text = "Stopping…"
        worker.execute {
            emulator.nativeStop()
            val error = emulator.nativeLastError()
            runOnUiThread {
                if (version != stateVersion) return@runOnUiThread
                pauseResumeButton.text = "Pause"
                status.text = if (error.isBlank()) "Stopped." else "Stopped (save warning): $error"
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
        // JNI takes the same presentation lock as nativeRunFrame, so this waits
        // for any in-flight frame before releasing the ANativeWindow reference.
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
            val mask = 1 shl keyBit
            pressedKeys = if (pressed) pressedKeys or mask else pressedKeys and mask.inv()
            pushInput()
            return true
        }
        val extBit = when (event.keyCode) {
            KeyEvent.KEYCODE_C, KeyEvent.KEYCODE_BUTTON_X -> 0
            KeyEvent.KEYCODE_V, KeyEvent.KEYCODE_BUTTON_Y -> 1
            else -> null
        }
        if (extBit != null) {
            val mask = 1 shl extBit
            pressedExtKeys = if (pressed) pressedExtKeys or mask else pressedExtKeys and mask.inv()
            pushInput()
            return true
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onPause() {
        resumeAfterLifecyclePause = running || starting
        if (resumeAfterLifecyclePause) {
            val version = ++stateVersion
            running = false
            paused = true
            Choreographer.getInstance().removeFrameCallback(frameCallback)
            releaseInput()
            worker.execute {
                val ok = emulator.nativePause()
                val error = emulator.nativeLastError()
                Log.i(TAG, if (ok) "Paused for activity background" else "Core was not running during activity pause")
                if (error.isNotBlank()) Log.w(TAG, "Save/lifecycle warning: $error")
                runOnUiThread {
                    if (version == stateVersion && ok) {
                        pauseResumeButton.text = "Resume"
                        if (error.isNotBlank()) status.text = "Paused (save warning): $error"
                    }
                }
            }
        } else {
            releaseInput()
        }
        super.onPause()
    }

    override fun onResume() {
        super.onResume()
        if (resumeAfterLifecyclePause) {
            resumeAfterLifecyclePause = false
            val version = ++stateVersion
            worker.execute {
                val ok = emulator.nativeResume()
                val error = emulator.nativeLastError()
                val audioAvailable = ok && emulator.nativeAudioAvailable()
                runOnUiThread {
                    if (version != stateVersion) return@runOnUiThread
                    if (ok) {
                        running = true
                        paused = false
                        pauseResumeButton.text = "Pause"
                        status.text = when {
                            !error.isBlank() -> "Running (save warning): $error"
                            audioAvailable -> "Running: $selectedRomName"
                            else -> "Running silently: AAudio is unavailable."
                        }
                        Choreographer.getInstance().postFrameCallback(frameCallback)
                    } else {
                        running = false
                        paused = false
                        status.text = if (error.isBlank()) "Stopped." else "Runtime error: $error"
                    }
                }
            }
        }
    }

    override fun onDestroy() {
        ++stateVersion
        running = false
        starting = false
        paused = false
        Choreographer.getInstance().removeFrameCallback(frameCallback)
        releaseInput()
        worker.execute {
            emulator.nativeStop()
            emulator.nativeShutdown()
        }
        worker.shutdown()
        super.onDestroy()
    }
}
