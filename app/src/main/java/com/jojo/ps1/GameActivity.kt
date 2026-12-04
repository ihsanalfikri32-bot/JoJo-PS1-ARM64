package com.jojo.psx

import android.content.Context
import android.content.Intent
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
import android.view.View
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity

class GameActivity : AppCompatActivity() {

    companion object {
        const val EXTRA_EDIT_HUD_LAYOUT = "extra_edit_hud_layout"
    }

    private lateinit var gameSurfaceView: GameSurfaceView
    private lateinit var overlayView: PsxOverlayView
    private lateinit var fpsText: TextView

    private var isEditLayoutMode = false
    private var config = EmulatorConfig()

    @Volatile
    private var emuRunning = false
    private var emuThread: Thread? = null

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

        overlayView = PsxOverlayView(this).apply {
            isEditMode = isEditLayoutMode
            setHudOpacity(config.hudOpacity)
            onOpenSettings = {
                startActivity(Intent(this@GameActivity, SettingsActivity::class.java))
            }
            onExitGame = {
                runCatching { NativeCore.nativeSaveMemoryCard() }
                finish()
            }
            onSaveLayoutDone = {
                Toast.makeText(this@GameActivity, "Posisi tombol disimpan", Toast.LENGTH_SHORT).show()
                if (isEditLayoutMode) {
                    finish()
                }
            }
        }
        root.addView(
            overlayView,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )

        fpsText = TextView(this).apply {
            text = if (isEditLayoutMode) "ATUR TOMBOL" else "60 FPS"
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
    }

    override fun onResume() {
        super.onResume()
        hideSystemBars()
        config = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(config)
        gameSurfaceView.setFilterBitmap(config.bilinearFiltering)
        overlayView.setHudOpacity(config.hudOpacity)
        overlayView.reloadSavedLayout()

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

    private fun dp(value: Int): Int {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
    }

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
}
