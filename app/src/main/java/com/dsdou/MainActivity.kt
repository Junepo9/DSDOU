package com.dsdou

import android.content.Intent
import android.content.ClipData
import android.content.ClipboardManager
import android.app.AlertDialog
import android.widget.ScrollView
import android.widget.FrameLayout
import android.view.Gravity
import android.widget.Toast
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.util.Log
import android.graphics.PixelFormat
import android.graphics.Color
import android.graphics.drawable.ColorDrawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.content.res.ColorStateList
import android.view.Choreographer
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import androidx.activity.ComponentActivity
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.io.BufferedInputStream
import java.io.ByteArrayOutputStream
import java.io.RandomAccessFile
import java.util.zip.GZIPInputStream
import java.util.zip.ZipInputStream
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
    @Volatile private var latestDiagnostics = ""
    private lateinit var diagnosticsButton: Button
    private lateinit var romNameLabel: TextView
    private lateinit var frameHud: TextView
    private var lastFpsSampleNanos = 0L
    private var lastFpsSampleFrame = 0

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

    private fun glassButton(button: Button, accent: Boolean = false, animateTouch: Boolean = true) {
        val fill = if (accent) Color.rgb(69, 111, 220) else Color.rgb(30, 39, 57)
        val surface = GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, intArrayOf(if (accent) Color.rgb(93, 139, 250) else Color.rgb(48, 61, 84), fill)).apply {
            cornerRadius = dp(18).toFloat()
            setStroke(dp(1), Color.argb(105, 190, 211, 255))
        }
        button.background = RippleDrawable(ColorStateList.valueOf(Color.argb(75, 210, 226, 255)), surface, null)
        button.setTextColor(Color.rgb(239, 244, 255)); button.textSize = 12f; button.isAllCaps = false
        button.elevation = dp(3).toFloat(); button.setPadding(dp(8), 0, dp(8), 0)
        if (animateTouch) button.setOnTouchListener { view, event ->
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> view.animate().scaleX(0.96f).scaleY(0.96f).alpha(0.88f).setDuration(90).start()
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> view.animate().scaleX(1f).scaleY(1f).alpha(1f)
                    .setInterpolator(android.view.animation.OvershootInterpolator(1.4f)).setDuration(230).start()
            }; false
        }
    }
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
                    if (frame > 0 && frame % 30 == 0) {
                        val now = System.nanoTime()
                        val fps = if (lastFpsSampleNanos == 0L) 0 else
                            ((frame - lastFpsSampleFrame) * 1_000_000_000.0 / (now - lastFpsSampleNanos)).toInt()
                        lastFpsSampleNanos = now
                        lastFpsSampleFrame = frame
                        runOnUiThread { frameHud.text = "FRAME $frame · FPS ${if (fps == 0) "—" else fps}" }
                    }
                    if (frame > 0 && frame % 60 == 0) {
                        val snapshot = emulator.nativeDiagnostics()
                        latestDiagnostics = snapshot
                        val file = File(filesDir, "dsdou/diag.txt")
                        file.parentFile?.mkdirs()
                        file.writeText(snapshot)
                    }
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
            // Keep the Surface behind the Activity window so Android can punch
            // the normal transparent region while controls remain above it.
            setZOrderOnTop(false)
            setZOrderMediaOverlay(false)
            holder.setFormat(PixelFormat.RGBA_8888)
            holder.addCallback(this@MainActivity)
            setBackgroundColor(Color.TRANSPARENT)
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
        val testPatternButton = Button(this).apply {
            text = "Test Pattern"
            setOnClickListener { showTestPattern() }
        }
        diagnosticsButton = Button(this).apply {
            text = "Diag"
            setOnClickListener { showDiagnostics() }
        }
        fun actionRow(vararg buttons: Button): LinearLayout =
            LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                buttons.forEach { button ->
                    val params = LinearLayout.LayoutParams(0, dp(40), 1f)
                    params.setMargins(dp(3), dp(3), dp(3), dp(3))
                    addView(button, params)
                }
            }

        fun glassPanel(radius: Int = 22): GradientDrawable =
            GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
                intArrayOf(Color.argb(220, 39, 52, 76), Color.argb(190, 17, 26, 43))).apply {
                cornerRadius = dp(radius).toFloat()
                setStroke(dp(1), Color.argb(105, 190, 211, 255))
            }

        fun hudText(value: String, size: Float, bold: Boolean = false) =
            TextView(this).apply {
                text = value
                textSize = size
                setTextColor(Color.rgb(226, 235, 252))
                if (bold) setTypeface(typeface, android.graphics.Typeface.BOLD)
                setPadding(dp(10), dp(6), dp(10), dp(6))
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

        listOf(openButton, startButton, pauseResumeButton, stopButton, testPatternButton, diagnosticsButton).forEach {
            glassButton(it, it === startButton || it === openButton, animateTouch = it !== diagnosticsButton)
        }
        // Styling does not replace the existing keyButton touch handlers.
        listOf(dpadRow, faceRow, systemRow).forEach { row ->
            for (index in 0 until row.childCount) (row.getChildAt(index) as? Button)?.let { glassButton(it, animateTouch = false) }
        }

        romNameLabel = hudText("NO ROM SELECTED", 10f).apply { maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
        frameHud = hudText("FRAME — · FPS —", 10f, true)
        val brand = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(hudText("DSDOU", 19f, true))
            addView(romNameLabel)
        }
        val topBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            background = glassPanel(20)
            addView(brand, LinearLayout.LayoutParams(0, -2, 1f))
            addView(diagnosticsButton, LinearLayout.LayoutParams(dp(68), dp(40)))
        }
        status.setTextColor(Color.rgb(230, 238, 255))
        status.textSize = 11f
        status.maxLines = 2
        status.background = glassPanel(18)
        val statusLine = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            addView(status, LinearLayout.LayoutParams(0, -2, 1f))
            addView(frameHud)
        }

        var fittedWidth = 1
        var fittedHeight = 1
        val viewport = object : FrameLayout(this) {
            override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
                val width = MeasureSpec.getSize(widthMeasureSpec)
                val height = MeasureSpec.getSize(heightMeasureSpec)
                val scale = minOf(width / 256f, height / 384f).coerceAtLeast(0.01f)
                fittedWidth = (256f * scale).toInt().coerceAtLeast(1)
                fittedHeight = (384f * scale).toInt().coerceAtLeast(1)
                screen.measure(MeasureSpec.makeMeasureSpec(fittedWidth, MeasureSpec.EXACTLY),
                    MeasureSpec.makeMeasureSpec(fittedHeight, MeasureSpec.EXACTLY))
                setMeasuredDimension(width, height)
            }
            override fun onLayout(changed: Boolean, left: Int, top: Int, right: Int, bottom: Int) {
                val x = (right - left - fittedWidth) / 2
                val y = (bottom - top - fittedHeight) / 2
                screen.layout(x, y, x + fittedWidth, y + fittedHeight)
            }
        }.apply {
            background = glassPanel(24)
            clipToPadding = false
            addView(screen)
            elevation = dp(7).toFloat()
            setPadding(dp(5), dp(5), dp(5), dp(5))
        }
        screen.setBackgroundColor(Color.TRANSPARENT)
        screen.elevation = dp(3).toFloat()

        val leftColumn = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(topBar, LinearLayout.LayoutParams(-1, -2))
            addView(statusLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(7); bottomMargin = dp(7) })
            addView(viewport, LinearLayout.LayoutParams(-1, 0, 1f))
        }
        val rightColumn = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = glassPanel(24)
            setPadding(dp(6), dp(6), dp(6), dp(6))
            addView(actionRow(openButton, startButton, pauseResumeButton, stopButton))
            addView(actionRow(testPatternButton))
            addView(dpadRow)
            addView(faceRow)
            addView(systemRow)
        }
        val landscape = resources.displayMetrics.widthPixels > resources.displayMetrics.heightPixels
        val root = LinearLayout(this).apply {
            orientation = if (landscape) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
            background = GradientDrawable(GradientDrawable.Orientation.TL_BR,
                intArrayOf(Color.rgb(5, 9, 19), Color.rgb(14, 23, 40), Color.rgb(7, 13, 26)))
            setPadding(dp(10), dp(8), dp(10), dp(8))
            if (landscape) {
                addView(leftColumn, LinearLayout.LayoutParams(0, -1, 1f))
                addView(rightColumn, LinearLayout.LayoutParams(dp(202), -1).apply { leftMargin = dp(8) })
            } else {
                addView(leftColumn, LinearLayout.LayoutParams(-1, 0, 1f))
                addView(rightColumn, LinearLayout.LayoutParams(-1, -2).apply { topMargin = dp(8) })
            }
        }
        setContentView(root)
        window.statusBarColor = Color.TRANSPARENT
        window.navigationBarColor = Color.rgb(5, 9, 19)
        window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_LAYOUT_STABLE or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
        root.setOnApplyWindowInsetsListener { view, insets ->
            view.setPadding(dp(10), insets.systemWindowInsetTop + dp(8), dp(10), dp(8))
            insets
        }
        root.requestApplyInsets()
        if (!initialized) Log.e(TAG, "Native initialization failed")
    }

    private fun saveDiagnostics(snapshot: String) {
        latestDiagnostics = snapshot
        val file = File(filesDir, "dsdou/diag.txt")
        file.parentFile?.mkdirs()
        file.writeText(snapshot)
    }

    private fun surfaceViewDiagnostics(): String {
        fun background(view: View?): String = when (val drawable = view?.background) {
            is ColorDrawable -> String.format(Locale.US, "ColorDrawable(0x%08X)", drawable.color)
            null -> "none"
            else -> drawable.javaClass.simpleName
        }
        val parent = screen.parent as? View
        val decor = window.decorView
        return "ANDROID_SURFACE_VIEW visible=${screen.visibility == View.VISIBLE} attached=${screen.isAttachedToWindow} " +
            "alpha=${screen.alpha} opaque=${screen.isOpaque} z=${screen.z} size=${screen.width}x${screen.height} " +
            "surfaceValid=${screen.holder.surface.isValid} zOrderOnTop=false mediaOverlay=false " +
            "parent=${parent?.javaClass?.simpleName ?: "none"} parentBackground=${background(parent)} " +
            "decorBackground=${background(decor)} composition=behind-window-hole-punch"
    }

    private fun showDiagnostics() {
        worker.execute {
            val snapshot = runCatching { emulator.nativeDiagnostics() }.getOrElse { "Diagnostics unavailable: ${it.message}" }
            runOnUiThread {
                val detailed = snapshot + "\n" + surfaceViewDiagnostics()
                saveDiagnostics(detailed)
                val body = TextView(this).apply {
                    text = detailed
                    textSize = 11f
                    typeface = android.graphics.Typeface.MONOSPACE
                    setTextColor(Color.rgb(220, 231, 250))
                    setPadding(dp(14), dp(12), dp(14), dp(12))
                }
                val scroll = ScrollView(this).apply {
                    addView(body)
                    background = GradientDrawable().apply {
                        setColor(Color.rgb(12, 19, 33)); cornerRadius = dp(18).toFloat()
                        setStroke(dp(1), Color.argb(90, 180, 205, 245))
                    }
                }
                val dialog = AlertDialog.Builder(this).setTitle("LIVE DIAGNOSTICS")
                    .setView(scroll).setNegativeButton("Close", null)
                    .setNeutralButton("Copy", null).setPositiveButton("Share", null).create()
                dialog.setOnShowListener {
                    dialog.window?.setBackgroundDrawable(ColorDrawable(Color.rgb(9, 15, 27)))
                    dialog.window?.setLayout(-1, (resources.displayMetrics.heightPixels * 0.78f).toInt())
                    dialog.window?.setGravity(Gravity.BOTTOM)
                    dialog.getButton(AlertDialog.BUTTON_NEUTRAL)?.setOnClickListener {
                        val clipboard = getSystemService(CLIPBOARD_SERVICE) as ClipboardManager
                        clipboard.setPrimaryClip(ClipData.newPlainText("DSDOU diagnostics", detailed))
                        Toast.makeText(this, "Diagnostics copied", Toast.LENGTH_SHORT).show()
                    }
                    dialog.getButton(AlertDialog.BUTTON_POSITIVE)?.setOnClickListener {
                        val intent = Intent(Intent.ACTION_SEND).apply {
                            type = "text/plain"; putExtra(Intent.EXTRA_SUBJECT, "DSDOU diagnostics")
                            putExtra(Intent.EXTRA_TEXT, detailed)
                        }
                        startActivity(Intent.createChooser(intent, "Share DSDOU diagnostics"))
                    }
                }
                dialog.show()
            }
        }
    }

    private fun showTestPattern() {
        if (starting) {
            status.text = "Wait for ROM startup to finish before posting the test pattern."
            return
        }
        // Stop frame presentation first; otherwise the next emulated frame can
        // overwrite the diagnostic pattern before the user can inspect it.
        if (running) pauseEmulation()
        worker.execute {
            val ok = emulator.nativeTestPattern()
            runOnUiThread {
                Toast.makeText(this, if (ok) "Test pattern posted; emulation paused" else "Surface unavailable; check diagnostics", Toast.LENGTH_LONG).show()
                showDiagnostics()
            }
        }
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
                    romNameLabel.text = selectedRomName.uppercase(Locale.getDefault())
                    status.text = "READY · Selected: $selectedRomName"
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
            ?.use { cursor -> if (cursor.moveToFirst()) cursor.getString(0) else null } ?: "selected.nds"
        val directory = File(filesDir, "dsdou/roms")
        if (!directory.exists() && !directory.mkdirs()) throw IOException("Could not create the private ROM directory.")

        val normalized = File(directory, "import-${System.nanoTime()}.nds.tmp")
        val source = contentResolver.openInputStream(uri)
            ?: throw IOException("The selected document could not be opened.")
        try {
            BufferedInputStream(source).use { input ->
                input.mark(16)
                val magic = ByteArray(8)
                val count = input.read(magic)
                input.reset()
                fun starts(vararg bytes: Int): Boolean =
                    count >= bytes.size && bytes.indices.all { (magic[it].toInt() and 0xff) == bytes[it] }

                when {
                    starts(0x50, 0x4b, 0x03, 0x04) || starts(0x50, 0x4b, 0x05, 0x06) -> {
                        extractLargestZipNds(input, directory, normalized)
                    }
                    starts(0x1f, 0x8b) -> GZIPInputStream(input).use { gzip ->
                        normalized.outputStream().buffered().use { out -> copyBounded(gzip, out) }
                    }
                    starts(0xfd, 0x37, 0x7a, 0x58, 0x5a, 0x00) ->
                        throw IOException("XZ-compressed ROM detected. XZ decoding is not bundled yet; import a decrypted/uncompressed .nds or request the XZ decoder extension.")
                    starts(0x42, 0x5a, 0x68) ->
                        throw IOException("BZIP2-compressed ROM detected. BZIP2 decoding is not bundled yet.")
                    starts(0x37, 0x7a, 0xbc, 0xaf, 0x27, 0x1c) ->
                        throw IOException("7z archive detected. 7z extraction is not bundled yet.")
                    starts(0x52, 0x61, 0x72, 0x21, 0x1a, 0x07) ->
                        throw IOException("RAR archive detected. RAR extraction is not bundled yet.")
                    else -> normalized.outputStream().buffered().use { out -> copyBounded(input, out) }
                }
            }
            if (!looksLikeNds(normalized)) throw IOException("No usable NDS image was found. ZIP archives must contain at least one .nds entry.")
            val digest = MessageDigest.getInstance("SHA-256")
            normalized.inputStream().buffered().use { input ->
                val buffer = ByteArray(64 * 1024)
                while (true) {
                    val n = input.read(buffer)
                    if (n < 0) break
                    digest.update(buffer, 0, n)
                }
            }
            val hash = digest.digest().joinToString("") { String.format(Locale.US, "%02x", it.toInt() and 0xff) }
            val target = File(directory, "$hash.nds")
            if (target.exists()) normalized.delete()
            else if (!normalized.renameTo(target)) throw IOException("Could not atomically finalize the imported ROM image.")
            return Pair(target, displayName)
        } catch (failure: Exception) {
            normalized.delete()
            throw failure
        }
    }

    private fun copyBounded(input: InputStream, output: OutputStream) {
        var total = 0L
        val buffer = ByteArray(64 * 1024)
        while (true) {
            val n = input.read(buffer)
            if (n < 0) break
            total += n
            if (total > MAX_ROM_BYTES) throw IOException("Extracted ROM exceeds the 512 MiB safety limit.")
            output.write(buffer, 0, n)
        }
    }

    private fun extractLargestZipNds(input: InputStream, directory: File, destination: File) {
        var best: File? = null
        var bestSize = -1L
        var index = 0
        ZipInputStream(input).use { zip ->
            while (true) {
                val entry = zip.nextEntry ?: break
                if (!entry.isDirectory && entry.name.substringAfterLast('/').endsWith(".nds", ignoreCase = true)) {
                    val candidate = File(directory, "candidate-${System.nanoTime()}-${index++}.tmp")
                    try {
                        candidate.outputStream().buffered().use { out -> copyBounded(zip, out) }
                        if (looksLikeNds(candidate) && candidate.length() > bestSize) {
                            best?.delete()
                            best = candidate
                            bestSize = candidate.length()
                        } else candidate.delete()
                    } catch (failure: Exception) {
                        candidate.delete()
                        if (failure is IOException) throw failure
                        throw IOException("Could not extract an NDS archive entry.", failure)
                    }
                }
                zip.closeEntry()
            }
        }
        val selected = best ?: throw IOException("ZIP archive contains no valid .nds candidate.")
        if (destination.exists()) destination.delete()
        if (!selected.renameTo(destination)) {
            selected.delete()
            throw IOException("Could not finalize the extracted NDS archive entry.")
        }
    }

    private fun looksLikeNds(file: File): Boolean {
        if (!file.isFile || file.length() < 0x200L || file.length() > MAX_ROM_BYTES) return false
        return try {
            RandomAccessFile(file, "r").use { raf ->
                val h = ByteArray(0x200)
                raf.readFully(h)
                fun u32(o: Int): Long =
                    (h[o].toLong() and 0xff) or ((h[o + 1].toLong() and 0xff) shl 8) or
                    ((h[o + 2].toLong() and 0xff) shl 16) or ((h[o + 3].toLong() and 0xff) shl 24)
                val arm9Offset = u32(0x20)
                val arm9Size = u32(0x2c)
                val arm7Offset = u32(0x30)
                val arm7Size = u32(0x3c)
                arm9Offset >= 0x200 && arm7Offset >= 0x200 &&
                    arm9Size > 0 && arm7Size > 0 &&
                    arm9Offset + arm9Size <= MAX_ROM_BYTES &&
                    arm7Offset + arm7Size <= MAX_ROM_BYTES
            }
        } catch (_: Exception) { false }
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
