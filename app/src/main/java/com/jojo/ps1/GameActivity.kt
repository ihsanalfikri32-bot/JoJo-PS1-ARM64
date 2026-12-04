package com.jojo.psx

import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.opengl.GLSurfaceView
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
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class GameActivity : AppCompatActivity() {

    companion object {
        const val EXTRA_EDIT_HUD_LAYOUT = "extra_edit_hud_layout"
    }

    private lateinit var glView: GLSurfaceView
    private lateinit var overlayView: PsxOverlayView
    private lateinit var fpsText: TextView

    @Volatile
    private var isRunning = false
    private var isLayoutPreviewOnly = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        hideSystemBars()

        isLayoutPreviewOnly = intent.getBooleanExtra(EXTRA_EDIT_HUD_LAYOUT, false)

        val root = FrameLayout(this).apply {
            setBackgroundColor(Color.parseColor("#080B12"))
        }

        glView = GLSurfaceView(this).apply {
            setEGLContextClientVersion(2)
            preserveEGLContextOnPause = true
            setRenderer(object : GLSurfaceView.Renderer {
                private var lastFpsTime = SystemClock.elapsedRealtime()
                private var frameCount = 0

                override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {}

                override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {}

                override fun onDrawFrame(gl: GL10?) {
                    if (isRunning && !isLayoutPreviewOnly) {
                        NativeCore.nativeRunFrame()
                        NativeCore.nativeRenderGl(glView.width, glView.height)

                        frameCount++
                        val now = SystemClock.elapsedRealtime()
                        if (now - lastFpsTime >= 1000L) {
                            val fps = frameCount
                            frameCount = 0
                            lastFpsTime = now
                            runOnUiThread {
                                fpsText.text = "$fps FPS"
                            }
                        }
                    }
                }
            })
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        }
        root.addView(
            glView,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )

        overlayView = PsxOverlayView(this).apply {
            isEditMode = isLayoutPreviewOnly
            onOpenSettings = {
                runCatching { NativeCore.nativeFlushMemoryCard() }
                startActivity(Intent(this@GameActivity, SettingsActivity::class.java))
            }
            onExitGame = {
                runCatching { NativeCore.nativeFlushMemoryCard() }
                finish()
            }
            onSaveLayoutDone = {
                Toast.makeText(this@GameActivity, "Posisi tombol disimpan", Toast.LENGTH_SHORT).show()
                if (isLayoutPreviewOnly) {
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
            text = if (isLayoutPreviewOnly) "PREVIEW HUD" else "60 FPS"
            setTextColor(Color.parseColor("#A7F3D0"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
            typeface = Typeface.MONOSPACE
            setPadding(16, 8, 16, 8)
            layoutParams = FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP or Gravity.START
            )
        }
        root.addView(fpsText)

        setContentView(root)
    }

    override fun onResume() {
        super.onResume()
        hideSystemBars()
        val cfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(cfg)
        overlayView.setHudOpacity(cfg.hudOpacity)
        overlayView.reloadSavedLayout()
        isRunning = true
        glView.onResume()
    }

    override fun onPause() {
        isRunning = false
        glView.onPause()
        runCatching { NativeCore.nativeFlushMemoryCard() }
        super.onPause()
    }

    override fun onDestroy() {
        runCatching { NativeCore.nativeFlushMemoryCard() }
        super.onDestroy()
    }

    @Suppress("DEPRECATION")
    private fun hideSystemBars() {
        window.decorView.systemUiVisibility = (
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                or View.SYSTEM_UI_FLAG_FULLSCREEN
                or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
        )
    }
}
