package com.jojo.psx

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.util.TypedValue
import android.view.MotionEvent
import android.view.View
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin

class PsxOverlayView(context: Context) : View(context) {

    private enum class BtnAction {
        SELECT, START, SETTINGS, EXIT, PORT_SWITCH,
        L2, L1, R1, R2,
        TRIANGLE, CIRCLE, CROSS, SQUARE
    }

    private data class HudButton(
        val id: String,
        val label: String,
        val action: BtnAction,
        val maskBit: Int,
        val defaultXRatio: Float,
        val defaultYRatio: Float,
        val radiusDp: Float,
        var cx: Float = 0f,
        var cy: Float = 0f,
        var radiusPx: Float = 0f,
        var isPressed: Boolean = false
    )

    var isEditMode: Boolean = false
        set(value) {
            field = value
            invalidate()
        }

    var onOpenSettings: (() -> Unit)? = null
    var onExitGame: (() -> Unit)? = null
    var onSaveLayoutDone: (() -> Unit)? = null

    private var hudAlpha: Int = 200
    private var controlPort2Manual: Boolean = false

    // Virtual D-Pad / Analog Stick state
    private var stickDefaultXRatio = 0.16f
    private var stickDefaultYRatio = 0.75f
    private var stickBaseX = 0f
    private var stickBaseY = 0f
    private var stickOuterRadius = 0f
    private var stickKnobX = 0f
    private var stickKnobY = 0f
    private var stickPointerId = -1
    private var draggingStickInEdit = false

    // Layout edit mode drag state
    private var draggingButton: HudButton? = null
    private val saveBarRect = RectF()

    private val pointerToButton = mutableMapOf<Int, HudButton>()

    private val buttons = listOf(
        HudButton("l2", "L2", BtnAction.L2, NativeCore.BTN_L2, 0.08f, 0.14f, 25f),
        HudButton("l1", "L1", BtnAction.L1, NativeCore.BTN_L1, 0.19f, 0.14f, 25f),
        HudButton("select", "SELECT", BtnAction.SELECT, NativeCore.BTN_SELECT, 0.33f, 0.11f, 22f),
        HudButton("settings", "⚙", BtnAction.SETTINGS, 0, 0.43f, 0.11f, 22f),
        HudButton("port_sw", "1P", BtnAction.PORT_SWITCH, 0, 0.52f, 0.11f, 22f),
        HudButton("start", "START", BtnAction.START, NativeCore.BTN_START, 0.61f, 0.11f, 22f),
        HudButton("exit", "EXIT", BtnAction.EXIT, 0, 0.70f, 0.11f, 22f),
        HudButton("r1", "R1", BtnAction.R1, NativeCore.BTN_R1, 0.81f, 0.14f, 25f),
        HudButton("r2", "R2", BtnAction.R2, NativeCore.BTN_R2, 0.92f, 0.14f, 25f),

        HudButton("triangle", "△", BtnAction.TRIANGLE, NativeCore.BTN_TRIANGLE, 0.85f, 0.46f, 27f),
        HudButton("circle", "○", BtnAction.CIRCLE, NativeCore.BTN_CIRCLE, 0.93f, 0.63f, 27f),
        HudButton("cross", "×", BtnAction.CROSS, NativeCore.BTN_CROSS, 0.85f, 0.80f, 27f),
        HudButton("square", "□", BtnAction.SQUARE, NativeCore.BTN_SQUARE, 0.77f, 0.63f, 27f)
    )

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = dp(1.5f)
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        typeface = Typeface.MONOSPACE
        isFakeBoldText = true
    }

    fun setHudOpacity(percent: Int) {
        hudAlpha = ((percent.coerceIn(20, 100) / 100f) * 255f).toInt()
        invalidate()
    }

    fun syncPortStateFromNative(isP2Active: Boolean) {
        if (controlPort2Manual != isP2Active) {
            controlPort2Manual = isP2Active
            postInvalidate()
        }
    }

    fun reloadSavedLayout() {
        if (width > 0 && height > 0) {
            applyLayoutCoordinates(width, height)
            invalidate()
        }
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        applyLayoutCoordinates(w, h)
    }

    private fun applyLayoutCoordinates(w: Int, h: Int) {
        val savedStick = EmulatorPrefs.loadButtonPosition(context, "stick")
        val sx = savedStick?.first ?: stickDefaultXRatio
        val sy = savedStick?.second ?: stickDefaultYRatio
        stickBaseX = w * sx
        stickBaseY = h * sy
        stickOuterRadius = dp(56f)
        if (stickPointerId == -1) {
            stickKnobX = stickBaseX
            stickKnobY = stickBaseY
        }

        for (btn in buttons) {
            val saved = EmulatorPrefs.loadButtonPosition(context, btn.id)
            val rx = saved?.first ?: btn.defaultXRatio
            val ry = saved?.second ?: btn.defaultYRatio
            btn.cx = w * rx
            btn.cy = h * ry
            btn.radiusPx = dp(btn.radiusDp)
        }

        val barW = dp(210f)
        val barH = dp(42f)
        saveBarRect.set(
            (w - barW) / 2f,
            h - barH - dp(14f),
            (w + barW) / 2f,
            h - dp(14f)
        )
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)

        // Draw Virtual D-Pad / Stick
        fillPaint.color = Color.argb((hudAlpha * 0.45f).toInt(), 15, 23, 42)
        canvas.drawCircle(stickBaseX, stickBaseY, stickOuterRadius, fillPaint)

        strokePaint.color = if (isEditMode) {
            Color.argb(230, 56, 189, 248)
        } else {
            Color.argb(hudAlpha, 148, 163, 184)
        }
        canvas.drawCircle(stickBaseX, stickBaseY, stickOuterRadius, strokePaint)
        canvas.drawCircle(stickBaseX, stickBaseY, stickOuterRadius * 0.58f, strokePaint)

        fillPaint.color = Color.argb(hudAlpha, 51, 65, 85)
        canvas.drawCircle(stickKnobX, stickKnobY, stickOuterRadius * 0.36f, fillPaint)
        strokePaint.color = Color.argb(hudAlpha, 226, 232, 240)
        canvas.drawCircle(stickKnobX, stickKnobY, stickOuterRadius * 0.36f, strokePaint)

        // Draw Buttons
        for (btn in buttons) {
            val isPortBtn = btn.action == BtnAction.PORT_SWITCH
            val displayLabel = if (isPortBtn) {
                if (controlPort2Manual) "2P" else "1P"
            } else {
                btn.label
            }

            fillPaint.color = when {
                isPortBtn && controlPort2Manual -> Color.argb(235, 217, 119, 6)
                isPortBtn -> Color.argb((hudAlpha * 0.85f).toInt(), 14, 116, 144)
                btn.isPressed -> Color.argb(235, 37, 99, 235)
                else -> Color.argb((hudAlpha * 0.52f).toInt(), 15, 23, 42)
            }
            canvas.drawCircle(btn.cx, btn.cy, btn.radiusPx, fillPaint)

            strokePaint.color = when {
                isEditMode -> Color.argb(230, 56, 189, 248)
                isPortBtn && controlPort2Manual -> Color.argb(255, 253, 224, 71)
                btn.isPressed -> Color.argb(255, 147, 197, 253)
                else -> Color.argb(hudAlpha, 148, 163, 184)
            }
            canvas.drawCircle(btn.cx, btn.cy, btn.radiusPx, strokePaint)

            textPaint.color = Color.argb(hudAlpha.coerceAtLeast(180), 255, 255, 255)
            textPaint.textSize = if (displayLabel.length > 2) dp(10f) else dp(14f)
            val textY = btn.cy - (textPaint.descent() + textPaint.ascent()) / 2f
            canvas.drawText(displayLabel, btn.cx, textY, textPaint)
        }

        if (isEditMode) {
            fillPaint.color = Color.argb(235, 22, 163, 74)
            canvas.drawRoundRect(saveBarRect, dp(10f), dp(10f), fillPaint)
            strokePaint.color = Color.WHITE
            canvas.drawRoundRect(saveBarRect, dp(10f), dp(10f), strokePaint)

            textPaint.color = Color.WHITE
            textPaint.textSize = dp(13f)
            val ty = saveBarRect.centerY() - (textPaint.descent() + textPaint.ascent()) / 2f
            canvas.drawText("SIMPAN POSISI", saveBarRect.centerX(), ty, textPaint)
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val actionMasked = event.actionMasked
        val actionIndex = event.actionIndex

        if (isEditMode) {
            return handleEditTouch(event)
        }

        when (actionMasked) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val pid = event.getPointerId(actionIndex)
                val x = event.getX(actionIndex)
                val y = event.getY(actionIndex)

                val hitBtn = findButtonAt(x, y)
                if (hitBtn != null) {
                    pointerToButton[pid] = hitBtn
                    hitBtn.isPressed = true
                    handleInstantAction(hitBtn)
                } else if (stickPointerId == -1 && hypot(x - stickBaseX, y - stickBaseY) <= stickOuterRadius * 1.45f) {
                    stickPointerId = pid
                    updateStickPosition(x, y)
                }
                pushInputToNative()
                invalidate()
            }

            MotionEvent.ACTION_MOVE -> {
                for (i in 0 until event.pointerCount) {
                    val pid = event.getPointerId(i)
                    val x = event.getX(i)
                    val y = event.getY(i)

                    if (pid == stickPointerId) {
                        updateStickPosition(x, y)
                    } else {
                        val prevBtn = pointerToButton[pid]
                        val nowBtn = findButtonAt(x, y)
                        if (prevBtn != nowBtn) {
                            if (prevBtn != null) {
                                prevBtn.isPressed = false
                                pointerToButton.remove(pid)
                            }
                            if (nowBtn != null && nowBtn.maskBit != 0) {
                                pointerToButton[pid] = nowBtn
                                nowBtn.isPressed = true
                            }
                        }
                    }
                }
                pushInputToNative()
                invalidate()
            }

            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                val pid = event.getPointerId(actionIndex)
                if (pid == stickPointerId) {
                    stickPointerId = -1
                    stickKnobX = stickBaseX
                    stickKnobY = stickBaseY
                }
                val btn = pointerToButton.remove(pid)
                if (btn != null) {
                    btn.isPressed = false
                }
                if (actionMasked == MotionEvent.ACTION_UP || actionMasked == MotionEvent.ACTION_CANCEL) {
                    stickPointerId = -1
                    stickKnobX = stickBaseX
                    stickKnobY = stickBaseY
                    pointerToButton.clear()
                    for (b in buttons) b.isPressed = false
                }
                pushInputToNative()
                invalidate()
            }
        }
        return true
    }

    private fun handleEditTouch(event: MotionEvent): Boolean {
        val x = event.x
        val y = event.y
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                if (saveBarRect.contains(x, y)) {
                    persistLayoutAndFinishEdit()
                    return true
                }
                val hit = findButtonAt(x, y)
                if (hit != null) {
                    draggingButton = hit
                } else if (hypot(x - stickBaseX, y - stickBaseY) <= stickOuterRadius * 1.25f) {
                    draggingStickInEdit = true
                }
            }
            MotionEvent.ACTION_MOVE -> {
                val b = draggingButton
                if (b != null) {
                    b.cx = x.coerceIn(b.radiusPx, width - b.radiusPx)
                    b.cy = y.coerceIn(b.radiusPx, height - b.radiusPx)
                    invalidate()
                } else if (draggingStickInEdit) {
                    stickBaseX = x.coerceIn(stickOuterRadius, width - stickOuterRadius)
                    stickBaseY = y.coerceIn(stickOuterRadius, height - stickOuterRadius)
                    stickKnobX = stickBaseX
                    stickKnobY = stickBaseY
                    invalidate()
                }
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                draggingButton = null
                draggingStickInEdit = false
            }
        }
        return true
    }

    private fun persistLayoutAndFinishEdit() {
        if (width > 0 && height > 0) {
            EmulatorPrefs.saveButtonPosition(context, "stick", stickBaseX / width, stickBaseY / height)
            for (b in buttons) {
                EmulatorPrefs.saveButtonPosition(context, b.id, b.cx / width, b.cy / height)
            }
        }
        isEditMode = false
        onSaveLayoutDone?.invoke()
    }

    private fun handleInstantAction(btn: HudButton) {
        when (btn.action) {
            BtnAction.SETTINGS -> onOpenSettings?.invoke()
            BtnAction.EXIT -> onExitGame?.invoke()
            BtnAction.PORT_SWITCH -> {
                controlPort2Manual = !controlPort2Manual
                pushInputToNative()
            }
            else -> {}
        }
    }

    private fun findButtonAt(x: Float, y: Float): HudButton? {
        for (btn in buttons) {
            if (hypot(x - btn.cx, y - btn.cy) <= btn.radiusPx * 1.18f) {
                return btn
            }
        }
        return null
    }

    private fun updateStickPosition(touchX: Float, touchY: Float) {
        val dx = touchX - stickBaseX
        val dy = touchY - stickBaseY
        val dist = hypot(dx, dy)
        val maxDist = stickOuterRadius * 0.72f
        if (dist <= maxDist) {
            stickKnobX = touchX
            stickKnobY = touchY
        } else {
            val angle = atan2(dy, dx)
            stickKnobX = stickBaseX + cos(angle) * maxDist
            stickKnobY = stickBaseY + sin(angle) * maxDist
        }
    }

    private fun pushInputToNative() {
        var mask = 0
        for (btn in buttons) {
            if (btn.isPressed && btn.maskBit != 0) {
                mask = mask or btn.maskBit
            }
        }

        val dx = stickKnobX - stickBaseX
        val dy = stickKnobY - stickBaseY
        val deadzone = stickOuterRadius * 0.22f
        val dist = hypot(dx, dy)

        var lx = 0
        var ly = 0
        if (dist > deadzone) {
            val norm = (dist / (stickOuterRadius * 0.72f)).coerceIn(0f, 1f)
            val angle = atan2(dy, dx)
            lx = (cos(angle) * norm * 32767f).toInt().coerceIn(-32767, 32767)
            ly = (sin(angle) * norm * 32767f).toInt().coerceIn(-32767, 32767)

            val deg = Math.toDegrees(angle.toDouble())
            if (deg in -67.5..67.5) mask = mask or NativeCore.BTN_RIGHT
            if (deg >= 112.5 || deg <= -112.5) mask = mask or NativeCore.BTN_LEFT
            if (deg in 22.5..157.5) mask = mask or NativeCore.BTN_DOWN
            if (deg in -157.5..-22.5) mask = mask or NativeCore.BTN_UP
        }

        runCatching {
            if (controlPort2Manual) {
                NativeCore.nativeSetInputState(0, 0, 0, 0, 0)
                NativeCore.nativeSetP2ManualInput(true, mask)
            } else {
                NativeCore.nativeSetP2ManualInput(false, 0)
                NativeCore.nativeSetInputState(mask, lx, ly, 0, 0)
            }
        }
    }

    private fun dp(value: Float): Float {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value,
            resources.displayMetrics
        )
    }
}
