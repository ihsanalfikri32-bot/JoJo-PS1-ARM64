package com.jojo.psx

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.View
import kotlin.math.atan2
import kotlin.math.hypot
import kotlin.math.min

class PsxOverlayView(
    context: Context,
    private val onSettingsClicked: () -> Unit,
    private val onExitClicked: () -> Unit
) : View(context) {

    private data class PadControl(
        val label: String,
        val mask: Int,
        val bounds: RectF = RectF(),
        val isRound: Boolean = true,
        val accentColor: Int = Color.WHITE
    )

    private var config: EmulatorConfig = EmulatorPrefs.load(context)
    private var hudAlphaFactor: Float = config.hudOpacityPercent / 100f

    private var currentButtonMask = 0
    private var currentDirMask = 0
    private var analogAxisX = 0
    private var analogAxisY = 0

    private var analogBaseX = 0f
    private var analogBaseY = 0f
    private var analogBaseRadius = 0f
    private var analogKnobRadius = 0f
    private var analogKnobX = 0f
    private var analogKnobY = 0f
    private var activeAnalogPointerId = -1

    private val hudToggleBounds = RectF()
    private val settingsBounds = RectF()
    private val exitBounds = RectF()

    private val actionButtons = listOf(
        PadControl("△", NativeCore.PAD_TRIANGLE, isRound = true, accentColor = Color.parseColor("#34D399")),
        PadControl("○", NativeCore.PAD_CIRCLE,   isRound = true, accentColor = Color.parseColor("#F87171")),
        PadControl("×", NativeCore.PAD_CROSS,    isRound = true, accentColor = Color.parseColor("#60A5FA")),
        PadControl("□", NativeCore.PAD_SQUARE,   isRound = true, accentColor = Color.parseColor("#F472B6")),
        PadControl("L2", NativeCore.PAD_L2, isRound = false),
        PadControl("L1", NativeCore.PAD_L1, isRound = false),
        PadControl("R1", NativeCore.PAD_R1, isRound = false),
        PadControl("R2", NativeCore.PAD_R2, isRound = false),
        PadControl("SELECT", NativeCore.PAD_SELECT, isRound = false),
        PadControl("START",  NativeCore.PAD_START,  isRound = false)
    )

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 3f
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        isFakeBoldText = true
    }

    fun reloadConfig(newConfig: EmulatorConfig) {
        config = newConfig
        hudAlphaFactor = newConfig.hudOpacityPercent / 100f
        if (width > 0 && height > 0) {
            recomputeLayout(width, height)
        }
        invalidate()
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        if (w > 0 && h > 0) {
            recomputeLayout(w, h)
        }
    }

    private fun recomputeLayout(w: Int, h: Int) {
        val scale = config.hudScalePercent / 100f
        val unit = min(w, h).toFloat()
        val margin = unit * 0.05f

        analogBaseRadius = unit * 0.20f * scale
        analogKnobRadius = analogBaseRadius * 0.44f
        analogBaseX = margin + analogBaseRadius * 1.15f
        analogBaseY = h - margin - analogBaseRadius * 1.15f
        analogKnobX = analogBaseX
        analogKnobY = analogBaseY

        val faceCenterX = w - margin - analogBaseRadius * 1.15f
        val faceCenterY = analogBaseY
        val faceSpread = analogBaseRadius * 0.72f
        val faceBtnR = unit * 0.074f * scale

        fun setCircle(ctrl: PadControl, cx: Float, cy: Float, r: Float) {
            ctrl.bounds.set(cx - r, cy - r, cx + r, cy + r)
        }

        setCircle(actionButtons[0], faceCenterX, faceCenterY - faceSpread, faceBtnR)
        setCircle(actionButtons[1], faceCenterX + faceSpread, faceCenterY, faceBtnR)
        setCircle(actionButtons[2], faceCenterX, faceCenterY + faceSpread, faceBtnR)
        setCircle(actionButtons[3], faceCenterX - faceSpread, faceCenterY, faceBtnR)

        val shoulderW = unit * 0.155f * scale
        val shoulderH = unit * 0.082f * scale
        val topY = margin * 0.7f

        actionButtons[4].bounds.set(margin, topY, margin + shoulderW, topY + shoulderH)
        actionButtons[5].bounds.set(margin + shoulderW + 12f, topY, margin + shoulderW * 2 + 12f, topY + shoulderH)

        actionButtons[6].bounds.set(w - margin - shoulderW * 2 - 12f, topY, w - margin - shoulderW - 12f, topY + shoulderH)
        actionButtons[7].bounds.set(w - margin - shoulderW, topY, w - margin, topY + shoulderH)

        val sysW = unit * 0.115f
        val sysH = unit * 0.068f
        val centerX = w * 0.5f
        val gap = 10f
        settingsBounds.set(centerX - sysW * 0.5f, topY, centerX + sysW * 0.5f, topY + sysH)
        hudToggleBounds.set(settingsBounds.left - gap - sysW, topY, settingsBounds.left - gap, topY + sysH)
        exitBounds.set(settingsBounds.right + gap, topY, settingsBounds.right + gap + sysW, topY + sysH)

        val menuW = unit * 0.145f
        val menuH = unit * 0.068f
        val menuY = h - margin - menuH
        actionButtons[8].bounds.set(centerX - menuW - 12f, menuY, centerX - 12f, menuY + menuH)
        actionButtons[9].bounds.set(centerX + 12f, menuY, centerX + menuW + 12f, menuY + menuH)
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)

        val baseAlpha = (85 * hudAlphaFactor).toInt().coerceIn(15, 175)
        val activeAlpha = (190 * hudAlphaFactor).toInt().coerceIn(45, 240)
        val strokeAlpha = (150 * hudAlphaFactor).toInt().coerceIn(25, 225)
        val analogActive = activeAnalogPointerId != -1

        fillPaint.color = Color.argb(baseAlpha, 15, 23, 42)
        strokePaint.color = if (analogActive) {
            Color.argb(strokeAlpha, 59, 130, 246)
        } else {
            Color.argb(strokeAlpha, 148, 163, 184)
        }
        canvas.drawCircle(analogBaseX, analogBaseY, analogBaseRadius, fillPaint)
        canvas.drawCircle(analogBaseX, analogBaseY, analogBaseRadius, strokePaint)

        val deadzoneR = analogBaseRadius * (config.analogDeadzonePercent / 100f)
        strokePaint.color = Color.argb((strokeAlpha * 0.45f).toInt(), 148, 163, 184)
        canvas.drawCircle(analogBaseX, analogBaseY, deadzoneR, strokePaint)

        fillPaint.color = if (analogActive) {
            Color.argb(activeAlpha, 37, 99, 235)
        } else {
            Color.argb((baseAlpha * 1.35f).toInt().coerceIn(30, 210), 71, 85, 105)
        }
        strokePaint.color = Color.argb(strokeAlpha, 226, 232, 240)
        canvas.drawCircle(analogKnobX, analogKnobY, analogKnobRadius, fillPaint)
        canvas.drawCircle(analogKnobX, analogKnobY, analogKnobRadius, strokePaint)

        for (btn in actionButtons) {
            val pressed = (currentButtonMask and btn.mask) != 0
            fillPaint.color = if (pressed) {
                Color.argb(activeAlpha, Color.red(btn.accentColor), Color.green(btn.accentColor), Color.blue(btn.accentColor))
            } else {
                Color.argb(baseAlpha, 15, 23, 42)
            }
            strokePaint.color = Color.argb(strokeAlpha, Color.red(btn.accentColor), Color.green(btn.accentColor), Color.blue(btn.accentColor))

            if (btn.isRound) {
                val r = btn.bounds.width() * 0.5f
                canvas.drawCircle(btn.bounds.centerX(), btn.bounds.centerY(), r, fillPaint)
                canvas.drawCircle(btn.bounds.centerX(), btn.bounds.centerY(), r, strokePaint)
            } else {
                canvas.drawRoundRect(btn.bounds, 16f, 16f, fillPaint)
                canvas.drawRoundRect(btn.bounds, 16f, 16f, strokePaint)
            }

            textPaint.color = Color.argb((235 * hudAlphaFactor).toInt().coerceIn(60, 255), 255, 255, 255)
            textPaint.textSize = btn.bounds.height() * (if (btn.isRound) 0.48f else 0.42f)
            val textY = btn.bounds.centerY() - (textPaint.descent() + textPaint.ascent()) * 0.5f
            canvas.drawText(btn.label, btn.bounds.centerX(), textY, textPaint)
        }

        drawSystemPill(canvas, hudToggleBounds, "HUD", Color.rgb(51, 65, 85))
        drawSystemPill(canvas, settingsBounds, "SET", Color.rgb(37, 99, 235))
        drawSystemPill(canvas, exitBounds, "EXIT", Color.rgb(185, 28, 28))
    }

    private fun drawSystemPill(canvas: Canvas, rect: RectF, label: String, rgb: Int) {
        fillPaint.color = Color.argb(155, Color.red(rgb), Color.green(rgb), Color.blue(rgb))
        strokePaint.color = Color.argb(190, 203, 213, 225)
        canvas.drawRoundRect(rect, 14f, 14f, fillPaint)
        canvas.drawRoundRect(rect, 14f, 14f, strokePaint)

        textPaint.color = Color.WHITE
        textPaint.textSize = rect.height() * 0.42f
        val textY = rect.centerY() - (textPaint.descent() + textPaint.ascent()) * 0.5f
        canvas.drawText(label, rect.centerX(), textY, textPaint)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val action = event.actionMasked
        val actionIndex = event.actionIndex
        val pointerId = event.getPointerId(actionIndex)

        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            val ux = event.getX(actionIndex)
            val uy = event.getY(actionIndex)
            if (hudToggleBounds.contains(ux, uy)) {
                hudAlphaFactor = when {
                    hudAlphaFactor > 0.7f -> 0.40f
                    hudAlphaFactor > 0.25f -> 0.15f
                    else -> 1.0f
                }
                invalidate()
                return true
            }
            if (settingsBounds.contains(ux, uy)) {
                resetAllInputs()
                onSettingsClicked()
                return true
            }
            if (exitBounds.contains(ux, uy)) {
                resetAllInputs()
                onExitClicked()
                return true
            }
        }

        if (action == MotionEvent.ACTION_CANCEL) {
            resetAllInputs()
            invalidate()
            return true
        }

        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            val dx = event.getX(actionIndex) - analogBaseX
            val dy = event.getY(actionIndex) - analogBaseY
            if (activeAnalogPointerId == -1 && hypot(dx, dy) <= analogBaseRadius * 1.65f) {
                activeAnalogPointerId = pointerId
                triggerHaptic()
            }
        }

        if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) &&
            pointerId == activeAnalogPointerId) {
            activeAnalogPointerId = -1
            analogKnobX = analogBaseX
            analogKnobY = analogBaseY
            analogAxisX = 0
            analogAxisY = 0
            currentDirMask = 0
        }

        if (activeAnalogPointerId != -1) {
            val idx = event.findPointerIndex(activeAnalogPointerId)
            if (idx >= 0) {
                updateAnalogFromTouch(event.getX(idx), event.getY(idx))
            } else {
                activeAnalogPointerId = -1
                analogKnobX = analogBaseX
                analogKnobY = analogBaseY
                analogAxisX = 0
                analogAxisY = 0
                currentDirMask = 0
            }
        }

        var nextBtnMask = 0
        for (i in 0 until event.pointerCount) {
            if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) && i == actionIndex) {
                continue
            }
            if (event.getPointerId(i) == activeAnalogPointerId) {
                continue
            }
            val px = event.getX(i)
            val py = event.getY(i)
            for (btn in actionButtons) {
                val pad = if (btn.isRound) 14f else 8f
                if (px >= btn.bounds.left - pad && px <= btn.bounds.right + pad &&
                    py >= btn.bounds.top - pad && py <= btn.bounds.bottom + pad) {
                    nextBtnMask = nextBtnMask or btn.mask
                }
            }
        }

        if ((nextBtnMask and currentButtonMask.inv()) != 0) {
            triggerHaptic()
        }
        currentButtonMask = nextBtnMask

        pushInputToNative()
        invalidate()
        return true
    }

    private fun updateAnalogFromTouch(touchX: Float, touchY: Float) {
        val rawDx = touchX - analogBaseX
        val rawDy = touchY - analogBaseY
        val dist = hypot(rawDx, rawDy)

        val clampedDist = dist.coerceAtMost(analogBaseRadius)
        val angle = atan2(rawDy.toDouble(), rawDx.toDouble())

        if (dist > 0.001f) {
            analogKnobX = analogBaseX + (clampedDist * kotlin.math.cos(angle)).toFloat()
            analogKnobY = analogBaseY + (clampedDist * kotlin.math.sin(angle)).toFloat()
        } else {
            analogKnobX = analogBaseX
            analogKnobY = analogBaseY
        }

        val normMag = (clampedDist / analogBaseRadius).coerceIn(0f, 1f)
        val deadzone = config.analogDeadzonePercent / 100f

        if (normMag < deadzone) {
            analogAxisX = 0
            analogAxisY = 0
            currentDirMask = 0
            return
        }

        val scaledMag = ((normMag - deadzone) / (1f - deadzone)).coerceIn(0f, 1f)
        val nx = (scaledMag * kotlin.math.cos(angle)).toFloat()
        val ny = (scaledMag * kotlin.math.sin(angle)).toFloat()

        analogAxisX = (nx * 32767f).toInt().coerceIn(-32767, 32767)
        analogAxisY = (ny * 32767f).toInt().coerceIn(-32767, 32767)

        var dir = 0
        if (config.analogMode != 1) {
            val deg = Math.toDegrees(angle)
            if (deg > -157.5 && deg < -22.5) dir = dir or NativeCore.PAD_UP
            if (deg > 22.5 && deg < 157.5)   dir = dir or NativeCore.PAD_DOWN
            if (deg > 112.5 || deg < -112.5) dir = dir or NativeCore.PAD_LEFT
            if (deg > -67.5 && deg < 67.5)   dir = dir or NativeCore.PAD_RIGHT
        }
        currentDirMask = dir
    }

    private fun pushInputToNative() {
        val combinedMask = currentButtonMask or currentDirMask
        NativeCore.nativeSetInputState(combinedMask, analogAxisX, analogAxisY)
    }

    private fun resetAllInputs() {
        activeAnalogPointerId = -1
        analogKnobX = analogBaseX
        analogKnobY = analogBaseY
        analogAxisX = 0
        analogAxisY = 0
        currentDirMask = 0
        currentButtonMask = 0
        NativeCore.nativeSetInputState(0, 0, 0)
    }

    private fun triggerHaptic() {
        if (config.hapticEnabled) {
            performHapticFeedback(
                HapticFeedbackConstants.VIRTUAL_KEY,
                HapticFeedbackConstants.FLAG_IGNORE_GLOBAL_SETTING
            )
        }
    }
}
