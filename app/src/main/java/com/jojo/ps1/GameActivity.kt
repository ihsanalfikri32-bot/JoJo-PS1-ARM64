package com.jojo.psx

import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.opengl.GLSurfaceView
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class GameActivity : AppCompatActivity() {

    private lateinit var glSurfaceView: GLSurfaceView
    private lateinit var hudOverlay: PsxOverlayView
    private lateinit var fpsText: TextView

    @Volatile
    private var isPausedForSettings = false

    private var frameCount = 0
    private var lastFpsTimestamp = 0L

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        val initialCfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(initialCfg)

        val container = FrameLayout(this)

        glSurfaceView = GLSurfaceView(this).apply {
            setEGLContextClientVersion(2)
            preserveEGLContextOnPause = true
            setRenderer(object : GLSurfaceView.Renderer {
                override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                    NativeCore.nativeOnSurfaceCreated()
                    lastFpsTimestamp = SystemClock.elapsedRealtime()
                    frameCount = 0
                }

                override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                    NativeCore.nativeOnSurfaceChanged(width, height)
                }

                override fun onDrawFrame(gl: GL10?) {
                    NativeCore.nativeOnDrawFrame(isPausedForSettings)
                    updateFpsCounter()
                }
            })
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        }

        hudOverlay = PsxOverlayView(
            context = this,
            onSettingsClicked = {
                isPausedForSettings = true
                startActivity(Intent(this, SettingsActivity::class.java))
            },
            onExitClicked = {
                finish()
            }
        )

        fpsText = TextView(this).apply {
            text = "60 FPS"
            setTextColor(Color.parseColor("#4ADE80"))
            setBackgroundColor(Color.argb(110, 15, 23, 42))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            typeface = Typeface.MONOSPACE
            setPadding(12, 4, 12, 4)
            visibility = if (initialCfg.showFps) View.VISIBLE else View.GONE
        }

        container.addView(
            glSurfaceView,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        container.addView(
            hudOverlay,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        container.addView(
            fpsText,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                gravity = Gravity.TOP or Gravity.START
                topMargin = 16
                leftMargin = 16
            }
        )

        setContentView(container)
        enableImmersiveFullscreen()
    }

    private fun updateFpsCounter() {
        frameCount++
        val now = SystemClock.elapsedRealtime()
        val elapsed = now - lastFpsTimestamp
        if (elapsed >= 500L) {
            val fps = ((frameCount * 1000.0) / elapsed).toInt()
            frameCount = 0
            lastFpsTimestamp = now
            if (fpsText.visibility == View.VISIBLE && !isFinishing && !isDestroyed) {
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) {
                        fpsText.text = "$fps FPS"
                    }
                }
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) {
            enableImmersiveFullscreen()
        }
    }

    private fun enableImmersiveFullscreen() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.insetsController?.let { controller ->
                controller.hide(WindowInsets.Type.statusBars() or WindowInsets.Type.navigationBars())
                controller.systemBarsBehavior =
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            @Suppress("DEPRECATION")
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

    override fun onResume() {
        super.onResume()
        val updatedCfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(updatedCfg)
        hudOverlay.reloadConfig(updatedCfg)
        fpsText.visibility = if (updatedCfg.showFps) View.VISIBLE else View.GONE
        isPausedForSettings = false
        glSurfaceView.onResume()
    }

    override fun onPause() {
        glSurfaceView.onPause()
        NativeCore.nativeSetInputState(0, 0, 0)
        super.onPause()
    }

    override fun onDestroy() {
        NativeCore.nativeStopGame()
        super.onDestroy()
    }
}
