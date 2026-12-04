package com.jojo.psx

import android.app.AlertDialog
import android.graphics.Color
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.os.SystemClock
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class GameActivity : AppCompatActivity(), PsxOverlayView.OverlayActionListener {

    private lateinit var glView: GLSurfaceView
    private lateinit var overlayView: PsxOverlayView

    @Volatile
    private var isPaused: Boolean = false

    @Volatile
    private var touchMask: Int = 0

    @Volatile
    private var hardwareMask: Int = 0

    @Volatile
    private var touchLx: Int = 0

    @Volatile
    private var touchLy: Int = 0

    @Volatile
    private var hwLx: Int = 0

    @Volatile
    private var hwLy: Int = 0

    @Volatile
    private var hwRx: Int = 0

    @Volatile
    private var hwRy: Int = 0

    private var frameCounter = 0
    private var lastFpsTimestamp = 0L

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        hideSystemBars()

        // Pastikan Port 1 aktif sebagai Controller Digital PS1 (optimal untuk JoJo PS1)
        val cfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(cfg)
        NativeCore.nativeSetControllerMode(
            if (cfg.analogMode) NativeCore.DEVICE_DUALSHOCK_ANALOG else NativeCore.DEVICE_JOYPAD_DIGITAL
        )

        val root = FrameLayout(this).apply {
            setBackgroundColor(Color.BLACK)
        }

        glView = GLSurfaceView(this).apply {
            setEGLContextClientVersion(2)
            preserveEGLContextOnPause = true
            setRenderer(object : GLSurfaceView.Renderer {
                private var surfaceW = 1
                private var surfaceH = 1

                override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                    lastFpsTimestamp = SystemClock.elapsedRealtime()
                }

                override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                    surfaceW = width.coerceAtLeast(1)
                    surfaceH = height.coerceAtLeast(1)
                }

                override fun onDrawFrame(gl: GL10?) {
                    if (!isPaused) {
                        pushCombinedInputToNative()
                        NativeCore.nativeRunFrame()
                    }
                    NativeCore.nativeRenderGl(surfaceW, surfaceH)

                    frameCounter++
                    val now = SystemClock.elapsedRealtime()
                    val elapsed = now - lastFpsTimestamp
                    if (elapsed >= 1000L) {
                        val fps = ((frameCounter * 1000L) / elapsed).toInt()
                        frameCounter = 0
                        lastFpsTimestamp = now
                        overlayView.currentFps = fps
                    }
                }
            })
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        }

        overlayView = PsxOverlayView(this).apply {
            actionListener = this@GameActivity
            elevation = 24f
        }

        root.addView(
            glView,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        root.addView(
            overlayView,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT
            )
        )
        overlayView.bringToFront()
        setContentView(root)
    }

    override fun onResume() {
        super.onResume()
        hideSystemBars()
        glView.onResume()
    }

    override fun onPause() {
        super.onPause()
        glView.onPause()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) {
            hideSystemBars()
        }
    }

    private fun hideSystemBars() {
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

    override fun onToggleHud(visible: Boolean) {
        Toast.makeText(
            this,
            if (visible) "HUD Kontrol Ditampilkan" else "HUD Kontrol Disembunyikan",
            Toast.LENGTH_SHORT
        ).show()
    }

    override fun onOpenQuickMenu() {
        isPaused = true
        val options = arrayOf(
            "Lanjutkan Game",
            "Mode Controller: Digital PS1 (Direkomendasikan)",
            "Mode Controller: DualShock Analog",
            "Simpan State (Slot 1)",
            "Muat State (Slot 1)",
            "Reset Konsol PS1",
            "Keluar ke Launcher"
        )

        AlertDialog.Builder(this)
            .setTitle("Menu Cepat PS1")
            .setItems(options) { _, which ->
                when (which) {
                    0 -> Unit
                    1 -> {
                        NativeCore.nativeSetControllerMode(NativeCore.DEVICE_JOYPAD_DIGITAL)
                        Toast.makeText(this, "Controller: Digital PS1", Toast.LENGTH_SHORT).show()
                    }
                    2 -> {
                        NativeCore.nativeSetControllerMode(NativeCore.DEVICE_DUALSHOCK_ANALOG)
                        Toast.makeText(this, "Controller: DualShock Analog", Toast.LENGTH_SHORT).show()
                    }
                    3 -> {
                        val ok = NativeCore.nativeSaveState(1)
                        Toast.makeText(this, if (ok) "State Slot 1 tersimpan" else "Gagal menyimpan state", Toast.LENGTH_SHORT).show()
                    }
                    4 -> {
                        val ok = NativeCore.nativeLoadState(1)
                        Toast.makeText(this, if (ok) "State Slot 1 dimuat" else "State Slot 1 kosong", Toast.LENGTH_SHORT).show()
                    }
                    5 -> {
                        NativeCore.nativeResetGame()
                        Toast.makeText(this, "PS1 di-reset", Toast.LENGTH_SHORT).show()
                    }
                    6 -> {
                        finish()
                        return@setItems
                    }
                }
                isPaused = false
                hideSystemBars()
            }
            .setOnCancelListener {
                isPaused = false
                hideSystemBars()
            }
            .show()
    }

    override fun onExitGame() {
        finish()
    }

    override fun onTouchInputChanged(mask: Int, lx: Int, ly: Int) {
        touchMask = mask
        touchLx = lx
        touchLy = ly
        pushCombinedInputToNative()
    }

    private fun pushCombinedInputToNative() {
        val combinedMask = touchMask or hardwareMask
        val lx = if (touchLx != 0) touchLx else hwLx
        val ly = if (touchLy != 0) touchLy else hwLy
        NativeCore.nativeSetInputState(combinedMask, lx, ly, hwRx, hwRy)
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        val bit = mapKeyCodeToBit(keyCode)
        if (bit != 0) {
            hardwareMask = hardwareMask or bit
            pushCombinedInputToNative()
            return true
        }
        return super.onKeyDown(keyCode, event)
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        val bit = mapKeyCodeToBit(keyCode)
        if (bit != 0) {
            hardwareMask = hardwareMask and bit.inv()
            pushCombinedInputToNative()
            return true
        }
        return super.onKeyUp(keyCode, event)
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if ((event.source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK &&
            event.action == MotionEvent.ACTION_MOVE
        ) {
            val hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X)
            val hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y)
            val stickX = event.getAxisValue(MotionEvent.AXIS_X)
            val stickY = event.getAxisValue(MotionEvent.AXIS_Y)
            val rx = event.getAxisValue(MotionEvent.AXIS_Z)
            val ry = event.getAxisValue(MotionEvent.AXIS_RZ)

            hwLx = (stickX * 32767f).toInt().coerceIn(-32767, 32767)
            hwLy = (stickY * 32767f).toInt().coerceIn(-32767, 32767)
            hwRx = (rx * 32767f).toInt().coerceIn(-32767, 32767)
            hwRy = (ry * 32767f).toInt().coerceIn(-32767, 32767)

            val dirBits = NativeCore.BTN_UP or NativeCore.BTN_DOWN or NativeCore.BTN_LEFT or NativeCore.BTN_RIGHT
            var nextHw = hardwareMask and dirBits.inv()
            if (hatY < -0.5f || stickY < -0.5f) nextHw = nextHw or NativeCore.BTN_UP
            if (hatY > 0.5f || stickY > 0.5f) nextHw = nextHw or NativeCore.BTN_DOWN
            if (hatX < -0.5f || stickX < -0.5f) nextHw = nextHw or NativeCore.BTN_LEFT
            if (hatX > 0.5f || stickX > 0.5f) nextHw = nextHw or NativeCore.BTN_RIGHT

            if (event.getAxisValue(MotionEvent.AXIS_LTRIGGER) > 0.5f || event.getAxisValue(MotionEvent.AXIS_BRAKE) > 0.5f) {
                nextHw = nextHw or NativeCore.BTN_L2
            } else {
                nextHw = nextHw and NativeCore.BTN_L2.inv()
            }

            if (event.getAxisValue(MotionEvent.AXIS_RTRIGGER) > 0.5f || event.getAxisValue(MotionEvent.AXIS_GAS) > 0.5f) {
                nextHw = nextHw or NativeCore.BTN_R2
            } else {
                nextHw = nextHw and NativeCore.BTN_R2.inv()
            }

            hardwareMask = nextHw
            pushCombinedInputToNative()
            return true
        }
        return super.onGenericMotionEvent(event)
    }

    private fun mapKeyCodeToBit(keyCode: Int): Int {
        return when (keyCode) {
            KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_W -> NativeCore.BTN_UP
            KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_S -> NativeCore.BTN_DOWN
            KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_A -> NativeCore.BTN_LEFT
            KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_D -> NativeCore.BTN_RIGHT
            KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_Z, KeyEvent.KEYCODE_K -> NativeCore.BTN_CROSS
            KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_X, KeyEvent.KEYCODE_L -> NativeCore.BTN_CIRCLE
            KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_C, KeyEvent.KEYCODE_J -> NativeCore.BTN_SQUARE
            KeyEvent.KEYCODE_BUTTON_Y, KeyEvent.KEYCODE_V, KeyEvent.KEYCODE_I -> NativeCore.BTN_TRIANGLE
            KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_Q -> NativeCore.BTN_L1
            KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_E -> NativeCore.BTN_R1
            KeyEvent.KEYCODE_BUTTON_L2, KeyEvent.KEYCODE_1 -> NativeCore.BTN_L2
            KeyEvent.KEYCODE_BUTTON_R2, KeyEvent.KEYCODE_3 -> NativeCore.BTN_R2
            KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_ENTER -> NativeCore.BTN_START
            KeyEvent.KEYCODE_BUTTON_SELECT, KeyEvent.KEYCODE_SPACE -> NativeCore.BTN_SELECT
            else -> 0
        }
    }
}
