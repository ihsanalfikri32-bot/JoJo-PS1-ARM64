package com.jojo.psx

import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.ActivityInfo
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioManager
import android.media.AudioTrack
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.util.TypedValue
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.FrameLayout
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin

class GameActivity : AppCompatActivity() {

    companion object {
        const val EXTRA_EDIT_HUD_LAYOUT = "extra_edit_hud_layout"

        // Libretro standard joypad bit positions
        private const val BTN_B_CROSS    = 1 shl 0
        private const val BTN_Y_SQUARE   = 1 shl 1
        private const val BTN_SELECT     = 1 shl 2
        private const val BTN_START      = 1 shl 3
        private const val BTN_UP         = 1 shl 4
        private const val BTN_DOWN       = 1 shl 5
        private const val BTN_LEFT       = 1 shl 6
        private const val BTN_RIGHT      = 1 shl 7
        private const val BTN_A_CIRCLE   = 1 shl 8
        private const val BTN_X_TRIANGLE = 1 shl 9
        private const val BTN_L1         = 1 shl 10
        private const val BTN_R1         = 1 shl 11
        private const val BTN_L2         = 1 shl 12
        private const val BTN_R2         = 1 shl 13
    }

    private lateinit var gameSurfaceView: GameSurfaceView
    private lateinit var hudOverlay: FrameLayout
    private lateinit var fpsText: TextView

    private var isEditLayoutMode = false
    private var config = EmulatorConfig()

    @Volatile
    private var emuRunning = false
    private var emuThread: Thread? = null

    @Volatile
    private var buttonMask = 0

    @Volatile
    private var analogX = 0

    @Volatile
    private var analogY = 0

    @Volatile
    private var currentFps = 60

    private var audioTrack: AudioTrack? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        hideSystemBars()

        isEditLayoutMode = intent.getBooleanExtra(EXTRA_EDIT_HUD_LAYOUT, false)
        config = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(config)

        val root = FrameLayout(this).apply {
            setBackgroundColor(Color.BLACK)
        }

        gameSurfaceView = GameSurfaceView(this).apply {
            setFilterBitmap(config.bilinearFiltering)
        }
        root.addView(
            gameSurfaceView,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )

        hudOverlay = FrameLayout(this)
        root.addView(
            hudOverlay,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )

        fpsText = TextView(this).apply {
            text = "60 FPS"
            setTextColor(Color.parseColor("#A7F3D0"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            typeface = Typeface.MONOSPACE
            setPadding(dp(12), dp(8), dp(12), dp(8))
        }
        root.addView(
            fpsText,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP or Gravity.START
            )
        )

        setContentView(root)

        hudOverlay.post {
            buildTouchHud()
        }
    }

    override fun onResume() {
        super.onResume()
        hideSystemBars()
        config = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(config)
        gameSurfaceView.setFilterBitmap(config.bilinearFiltering)

        if (!isEditLayoutMode) {
            initAudioTrack()
            startEmulationLoop()
        }
    }

    override fun onPause() {
        super.onPause()
        stopEmulationLoop()
        releaseAudioTrack()
        runCatching { NativeCore.nativeSaveMemoryCard() }
    }

    override fun onDestroy() {
        stopEmulationLoop()
        releaseAudioTrack()
        runCatching { NativeCore.nativeSaveMemoryCard() }
        super.onDestroy()
    }

    @Suppress("DEPRECATION")
    private fun hideSystemBars() {
        window.decorView.systemUiVisibility = (
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                or View.SYSTEM_UI_FLAG_FULLSCREEN
                or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            )
    }

    private fun initAudioTrack() {
        if (!config.soundEnabled) return
        runCatching {
            val sampleRate = 44100
            val minBuf = AudioTrack.getMinBufferSize(
                sampleRate,
                AudioFormat.CHANNEL_OUT_STEREO,
                AudioFormat.ENCODING_PCM_16BIT
            ).coerceAtLeast(4096)

            audioTrack = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build()
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(sampleRate)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                            .build()
                    )
                    .setBufferSizeInBytes(minBuf * 2)
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build()
            } else {
                @Suppress("DEPRECATION")
                AudioTrack(
                    AudioManager.STREAM_MUSIC,
                    sampleRate,
                    AudioFormat.CHANNEL_OUT_STEREO,
                    AudioFormat.ENCODING_PCM_16BIT,
                    minBuf * 2,
                    AudioTrack.MODE_STREAM
                )
            }
            audioTrack?.play()
        }
    }

    private fun releaseAudioTrack() {
        runCatching {
            audioTrack?.pause()
            audioTrack?.flush()
            audioTrack?.release()
        }
        audioTrack = null
    }

    private fun startEmulationLoop() {
        if (emuRunning) return
        emuRunning = true

        emuThread = Thread({
            var pixelBuf = IntArray(320 * 240)
            val audioBuf = ShortArray(8192)
            var frameCounter = 0
            var fpsTimer = SystemClock.elapsedRealtime()
            val targetFrameMs = 16L

            while (emuRunning) {
                val frameStart = SystemClock.elapsedRealtime()

                NativeCore.nativeSetInputState(buttonMask, analogX, analogY)
                NativeCore.nativeRunFrame()

                val w = NativeCore.nativeGetVideoWidth().coerceIn(64, 2048)
                val h = NativeCore.nativeGetVideoHeight().coerceIn(64, 2048)
                val needed = w * h
                if (pixelBuf.size < needed) {
                    pixelBuf = IntArray(needed)
                }

                val copied = NativeCore.nativeCopyVideoFrame(pixelBuf)
                if (copied >= needed) {
                    // Convert native ABGR pixels to Android Bitmap ARGB_8888
                    for (i in 0 until needed) {
                        val c = pixelBuf[i]
                        pixelBuf[i] = (c and -0x100ff01) or
                            ((c and 0x00FF0000) ushr 16) or
                            ((c and 0x000000FF) shl 16)
                    }
                    gameSurfaceView.submitFrame(pixelBuf, w, h)
                }

                val sampleCount = NativeCore.nativeReadAudioSamples(audioBuf)
                if (sampleCount > 0 && config.soundEnabled) {
                    runCatching {
                        audioTrack?.write(audioBuf, 0, sampleCount)
                    }
                }

                frameCounter++
                val now = SystemClock.elapsedRealtime()
                if (now - fpsTimer >= 1000L) {
                    currentFps = frameCounter
                    frameCounter = 0
                    fpsTimer = now
                    runOnUiThread {
                        fpsText.text = "$currentFps FPS"
                    }
                }

                val elapsed = SystemClock.elapsedRealtime() - frameStart
                if (elapsed < targetFrameMs) {
                    SystemClock.sleep(targetFrameMs - elapsed)
                }
            }
        }, "JoJoPsxEmuThread").apply {
            priority = Thread.MAX_PRIORITY
            start()
        }
    }

    private fun stopEmulationLoop() {
        emuRunning = false
        runCatching {
            emuThread?.join(500L)
        }
        emuThread = null
    }

    private fun buildTouchHud() {
        hudOverlay.removeAllViews()
        val screenW = hudOverlay.width.coerceAtLeast(800)
        val screenH = hudOverlay.height.coerceAtLeast(450)
        val alphaFactor = (config.hudOpacity.coerceIn(20, 100) / 100f)

        val layoutPrefs = getSharedPreferences("jojo_hud_layout", Context.MODE_PRIVATE)

        fun placeControl(key: String, view: View, sizeW: Int, sizeH: Int, defaultX: Float, defaultY: Float) {
            val savedX = layoutPrefs.getFloat("${key}_x", defaultX).coerceIn(0f, (screenW - sizeW).toFloat().coerceAtLeast(0f))
            val savedY = layoutPrefs.getFloat("${key}_y", defaultY).coerceIn(0f, (screenH - sizeH).toFloat().coerceAtLeast(0f))
            view.x = savedX
            view.y = savedY
            view.alpha = if (isEditLayoutMode) 0.92f else alphaFactor
            hudOverlay.addView(view, FrameLayout.LayoutParams(sizeW, sizeH))

            if (isEditLayoutMode) {
                attachDragBehavior(view, key, layoutPrefs)
            }
        }

        // 1. Directional Pad / Virtual Stick (Bottom-Left)
        val dpadSize = dp(156)
        val dpadView = VirtualDpadView(this) { dirMask, ax, ay ->
            val clearDirs = BTN_UP or BTN_DOWN or BTN_LEFT or BTN_RIGHT
            buttonMask = (buttonMask and clearDirs.inv()) or dirMask
            analogX = ax
            analogY = ay
        }
        placeControl("dpad", dpadView, dpadSize, dpadSize, dp(26).toFloat(), (screenH - dpadSize - dp(22)).toFloat())

        // 2. Shoulder Buttons L1 & L2
        val shoulderSize = dp(56)
        placeControl(
            "btn_l2",
            createPadButton("L2", "", 0, BTN_L2),
            shoulderSize,
            shoulderSize,
            dp(26).toFloat(),
            (screenH - dpadSize - dp(92)).toFloat()
        )
        placeControl(
            "btn_l1",
            createPadButton("L1", "", 0, BTN_L1),
            shoulderSize,
            shoulderSize,
            dp(94).toFloat(),
            (screenH - dpadSize - dp(72)).toFloat()
        )

        // 3. Shoulder Buttons R1 & R2
        placeControl(
            "btn_r2",
            createPadButton("R2", "", 0, BTN_R2),
            shoulderSize,
            shoulderSize,
            (screenW - shoulderSize - dp(26)).toFloat(),
            (screenH - dp(248)).toFloat()
        )
        placeControl(
            "btn_r1",
            createPadButton("R1", "", 0, BTN_R1),
            shoulderSize,
            shoulderSize,
            (screenW - shoulderSize - dp(94)).toFloat(),
            (screenH - dp(228)).toFloat()
        )

        // 4. Action Face Buttons (Triangle, Square, Cross, Circle)
        val faceSize = dp(62)
        val rightAnchorX = screenW - faceSize - dp(24)
        val bottomAnchorY = screenH - faceSize - dp(20)

        placeControl(
            "btn_cross",
            createPadButton("×", "S", Color.parseColor("#60A5FA"), BTN_B_CROSS),
            faceSize,
            faceSize,
            (rightAnchorX - dp(66)).toFloat(),
            bottomAnchorY.toFloat()
        )
        placeControl(
            "btn_circle",
            createPadButton("○", "H", Color.parseColor("#F87171"), BTN_A_CIRCLE),
            faceSize,
            faceSize,
            rightAnchorX.toFloat(),
            (bottomAnchorY - dp(54)).toFloat()
        )
        placeControl(
            "btn_square",
            createPadButton("□", "L", Color.parseColor("#F472B6"), BTN_Y_SQUARE),
            faceSize,
            faceSize,
            (rightAnchorX - dp(132)).toFloat(),
            (bottomAnchorY - dp(54)).toFloat()
        )
        placeControl(
            "btn_triangle",
            createPadButton("△", "M", Color.parseColor("#4ADE80"), BTN_X_TRIANGLE),
            faceSize,
            faceSize,
            (rightAnchorX - dp(66)).toFloat(),
            (bottomAnchorY - dp(108)).toFloat()
        )

        // 5. SELECT & START (Top-Center)
        val sysSize = dp(48)
        val centerX = screenW / 2f
        placeControl(
            "btn_select",
            createPadButton("SELECT", "", Color.WHITE, BTN_SELECT, smallText = true),
            sysSize,
            sysSize,
            centerX - sysSize - dp(38),
            dp(10).toFloat()
        )
        placeControl(
            "btn_start",
            createPadButton("START", "", Color.WHITE, BTN_START, smallText = true),
            sysSize,
            sysSize,
            centerX + dp(38),
            dp(10).toFloat()
        )

        // 6. Save & Exit / Done Editing Button (Top-Right)
        if (isEditLayoutMode) {
            val doneBtn = Button(this).apply {
                text = "SELESAI ATUR TOMBOL"
                setTextColor(Color.WHITE)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
                typeface = Typeface.MONOSPACE
                setBackgroundColor(Color.parseColor("#16A34A"))
                setPadding(dp(14), dp(8), dp(14), dp(8))
                setOnClickListener {
                    Toast.makeText(this@GameActivity, "Posisi tombol disimpan", Toast.LENGTH_SHORT).show()
                    finish()
                }
            }
            hudOverlay.addView(
                doneBtn,
                FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    FrameLayout.LayoutParams.WRAP_CONTENT,
                    Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL
                ).apply {
                    bottomMargin = dp(16)
                }
            )
        } else {
            val exitBtn = PadCircleButtonView(this, "EXIT", "", Color.parseColor("#FBBF24"), smallText = true).apply {
                alpha = alphaFactor
                setOnClickListener {
                    NativeCore.nativeSaveMemoryCard()
                    finish()
                }
            }
            hudOverlay.addView(
                exitBtn,
                FrameLayout.LayoutParams(sysSize, sysSize, Gravity.TOP or Gravity.END).apply {
                    topMargin = dp(10)
                    rightMargin = dp(18)
                }
            )
        }
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun createPadButton(
        mainLabel: String,
        subLabel: String,
        accentColor: Int,
        maskBit: Int,
        smallText: Boolean = false
    ): View {
        val btn = PadCircleButtonView(this, mainLabel, subLabel, accentColor, smallText)
        if (!isEditLayoutMode) {
            btn.setOnTouchListener { v, event ->
                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                        buttonMask = buttonMask or maskBit
                        btn.setPressedVisual(true)
                        v.performClick()
                        true
                    }
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                        buttonMask = buttonMask and maskBit.inv()
                        btn.setPressedVisual(false)
                        true
                    }
                    else -> true
                }
            }
        }
        return btn
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun attachDragBehavior(
        target: View,
        key: String,
        prefs: android.content.SharedPreferences
    ) {
        var dX = 0f
        var dY = 0f
        target.setOnTouchListener { v, event ->
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    dX = v.x - event.rawX
                    dY = v.y - event.rawY
                    true
                }
                MotionEvent.ACTION_MOVE -> {
                    val maxX = (hudOverlay.width - v.width).toFloat().coerceAtLeast(0f)
                    val maxY = (hudOverlay.height - v.height).toFloat().coerceAtLeast(0f)
                    val newX = (event.rawX + dX).coerceIn(0f, maxX)
                    val newY = (event.rawY + dY).coerceIn(0f, maxY)
                    v.x = newX
                    v.y = newY
                    true
                }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                    prefs.edit()
                        .putFloat("${key}_x", v.x)
                        .putFloat("${key}_y", v.y)
                        .apply()
                    true
                }
                else -> false
            }
        }
    }

    private fun dp(value: Int): Int {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
    }

    // =========================================================================
    // Custom Views for Game Viewport & Glass Arcade Touch Controls
    // =========================================================================
    private class GameSurfaceView(context: Context) : View(context) {
        private val lock = Any()
        private var frameBitmap: Bitmap? = null
        private val dstRect = RectF()
        private val paint = Paint(Paint.FILTER_BITMAP_FLAG)

        fun setFilterBitmap(enabled: Boolean) {
            paint.isFilterBitmap = enabled
            postInvalidate()
        }

        fun submitFrame(pixels: IntArray, width: Int, height: Int) {
            synchronized(lock) {
                var bmp = frameBitmap
                if (bmp == null || bmp.width != width || bmp.height != height) {
                    bmp?.recycle()
                    bmp = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
                    frameBitmap = bmp
                }
                bmp.setPixels(pixels, 0, width, 0, 0, width, height)
            }
            postInvalidate()
        }

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)
            canvas.drawColor(Color.BLACK)
            synchronized(lock) {
                val bmp = frameBitmap ?: return
                val viewW = width.toFloat()
                val viewH = height.toFloat()
                if (viewW <= 0f || viewH <= 0f) return

                // Maintain classic PS1 4:3 aspect ratio centered on screen
                val targetAspect = 4f / 3f
                var drawW = viewH * targetAspect
                var drawH = viewH
                if (drawW > viewW) {
                    drawW = viewW
                    drawH = viewW / targetAspect
                }
                val left = (viewW - drawW) / 2f
                val top = (viewH - drawH) / 2f
                dstRect.set(left, top, left + drawW, top + drawH)
                canvas.drawBitmap(bmp, null, dstRect, paint)
            }
        }
    }

    private class PadCircleButtonView(
        context: Context,
        private val mainLabel: String,
        private val subLabel: String,
        private val accentColor: Int,
        private val smallText: Boolean = false
    ) : View(context) {

        private var pressed = false

        private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.FILL
            color = Color.argb(125, 15, 23, 42)
        }
        private val ringOuterPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = 3f
            color = Color.argb(180, 226, 232, 240)
        }
        private val ringInnerPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = 2f
            color = Color.argb(95, 148, 163, 184)
        }
        private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.WHITE
            textAlign = Paint.Align.CENTER
            typeface = Typeface.DEFAULT_BOLD
        }
        private val subPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = if (accentColor != 0) accentColor else Color.parseColor("#CBD5E1")
            textAlign = Paint.Align.CENTER
            typeface = Typeface.MONOSPACE
        }

        fun setPressedVisual(isPressed: Boolean) {
            if (pressed != isPressed) {
                pressed = isPressed
                fillPaint.color = if (pressed) {
                    Color.argb(190, 56, 189, 248)
                } else {
                    Color.argb(125, 15, 23, 42)
                }
                invalidate()
            }
        }

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)
            val cx = width / 2f
            val cy = height / 2f
            val r = (minOf(width, height) / 2f) - 4f
            if (r <= 4f) return

            canvas.drawCircle(cx, cy, r, fillPaint)
            canvas.drawCircle(cx, cy, r, ringOuterPaint)
            canvas.drawCircle(cx, cy, r * 0.84f, ringInnerPaint)

            textPaint.textSize = if (smallText) r * 0.42f else r * 0.56f
            if (subLabel.isEmpty()) {
                val yOffset = (textPaint.descent() + textPaint.ascent()) / 2f
                canvas.drawText(mainLabel, cx, cy - yOffset, textPaint)
            } else {
                canvas.drawText(mainLabel, cx, cy - r * 0.05f, textPaint)
                subPaint.textSize = r * 0.34f
                canvas.drawText(subLabel, cx, cy + r * 0.44f, subPaint)
            }
        }
    }

    private class VirtualDpadView(
        context: Context,
        private val onDirectionChanged: (mask: Int, analogX: Int, analogY: Int) -> Unit
    ) : View(context) {

        private var knobX = 0f
        private var knobY = 0f
        private var active = false

        private val basePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.FILL
            color = Color.argb(115, 15, 23, 42)
        }
        private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = 3f
            color = Color.argb(180, 226, 232, 240)
        }
        private val knobPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.FILL
            color = Color.argb(165, 51, 65, 85)
        }

        @SuppressLint("ClickableViewAccessibility")
        override fun onTouchEvent(event: MotionEvent): Boolean {
            val cx = width / 2f
            val cy = height / 2f
            val maxR = (minOf(width, height) / 2f) * 0.68f

            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE -> {
                    active = true
                    var dx = event.x - cx
                    var dy = event.y - cy
                    val dist = hypot(dx, dy)
                    if (dist > maxR && dist > 0f) {
                        dx = dx / dist * maxR
                        dy = dy / dist * maxR
                    }
                    knobX = dx
                    knobY = dy

                    val deadzone = maxR * 0.24f
                    var mask = 0
                    if (dist >= deadzone) {
                        val angle = Math.toDegrees(atan2(dy.toDouble(), dx.toDouble()))
                        if (angle in -67.5..67.5) mask = mask or BTN_RIGHT
                        if (angle >= 112.5 || angle <= -112.5) mask = mask or BTN_LEFT
                        if (angle in 22.5..157.5) mask = mask or BTN_DOWN
                        if (angle in -157.5..-22.5) mask = mask or BTN_UP
                    }

                    val ax = ((dx / maxR) * 32767f).toInt().coerceIn(-32767, 32767)
                    val ay = ((dy / maxR) * 32767f).toInt().coerceIn(-32767, 32767)
                    onDirectionChanged(mask, ax, ay)
                    invalidate()
                    return true
                }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                    active = false
                    knobX = 0f
                    knobY = 0f
                    onDirectionChanged(0, 0, 0)
                    invalidate()
                    return true
                }
            }
            return super.onTouchEvent(event)
        }

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)
            val cx = width / 2f
            val cy = height / 2f
            val r = (minOf(width, height) / 2f) - 4f
            if (r <= 8f) return

            canvas.drawCircle(cx, cy, r, basePaint)
            canvas.drawCircle(cx, cy, r, strokePaint)
            canvas.drawCircle(cx, cy, r * 0.78f, strokePaint)

            val kx = cx + if (active) knobX else 0f
            val ky = cy + if (active) knobY else 0f
            canvas.drawCircle(kx, ky, r * 0.36f, knobPaint)
            canvas.drawCircle(kx, ky, r * 0.36f, strokePaint)
        }
    }
}
