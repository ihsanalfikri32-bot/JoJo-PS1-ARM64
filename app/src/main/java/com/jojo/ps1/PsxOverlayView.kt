package com.jojo.psx

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.view.MotionEvent
import android.view.View
import kotlin.math.atan2
import kotlin.math.hypot
import kotlin.math.min

/**
 * Kontrol sentuh transparan PS1 multi-touch di atas layar OpenGL ES.
 * Mendukung diagonal D-Pad halus untuk input jurus fighting game (JoJo's Bizarre Adventure).
 */
class PsxOverlayView(
    context: Context,
    private val onExitClicked: () -> Unit
) : View(context) {

    private data class PadControl(
        val label: String,
        val mask: Int,
        val bounds: RectF = RectF(),
        val isRound: Boolean = true,
        val accentColor: Int = Color.WHITE
    )

    private var currentMask = 0
    private var hudAlphaFactor = 1.0f

    private var dpadCenterX = 0f
    private var dpadCenterY = 0f
    private var dpadRadius = 0f

    private val hudToggleBounds = RectF()
    private val exitBounds = RectF()

    private val actionButtons = listOf(
        // Face buttons kanan
        PadControl("△", NativeCore.PAD_TRIANGLE, isRound = true, accentColor = Color.parseColor("#34D399")),
        PadControl("○", NativeCore.PAD_CIRCLE,   isRound = true, accentColor = Color.parseColor("#F87171")),
        PadControl("×", NativeCore.PAD_CROSS,    isRound = true, accentColor = Color.parseColor("#60A5FA")),
        PadControl("□", NativeCore.PAD_SQUARE,   isRound = true, accentColor = Color.parseColor("#F472B6")),
        // Shoulder buttons atas kiri & kanan
        PadControl("L2", NativeCore.PAD_L2, isRound = false),
        PadControl("L1", NativeCore.PAD_L1, isRound = false),
        PadControl("R1", NativeCore.PAD_R1, isRound = false),
        PadControl("R2", NativeCore.PAD_R2, isRound = false),
        // Menu tengah bawah
        PadControl("SELECT", NativeCore.PAD_SELECT, isRound = false),
        PadControl("START",  NativeCore.PAD_START,  isRound = false)
    )

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
    }
    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 3f
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        isFakeBoldText = true
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        if (w <= 0 || h <= 0) return

        val unit = min(w, h).toFloat()
        val margin = unit * 0.055f

        // D-Pad di kiri bawah
        dpadRadius = unit * 0.21f
        dpadCenterX = margin + dpadRadius * 1.15f
        dpadCenterY = h - margin - dpadRadius * 1.15f

        // Face buttons di kanan bawah (layout diamond PS1)
        val faceCenterX = w - margin - dpadRadius * 1.15f
        val faceCenterY = dpadCenterY
        val faceSpread = dpadRadius * 0.72f
        val faceBtnR = unit * 0.075f

        fun setCircle(ctrl: PadControl, cx: Float, cy: Float, r: Float) {
            ctrl.bounds.set(cx - r, cy - r, cx + r, cy + r)
        }

        setCircle(actionButtons[0], faceCenterX, faceCenterY - faceSpread, faceBtnR) // Triangle
        setCircle(actionButtons[1], faceCenterX + faceSpread, faceCenterY, faceBtnR) // Circle
        setCircle(actionButtons[2], faceCenterX, faceCenterY + faceSpread, faceBtnR) // Cross
        setCircle(actionButtons[3], faceCenterX - faceSpread, faceCenterY, faceBtnR) // Square

        // Tombol bahu L1/L2 & R1/R2 di atas
        val shoulderW = unit * 0.16f
        val shoulderH = unit * 0.085f
        val topY = margin * 0.75f

        actionButtons[4].bounds.set(margin, topY, margin + shoulderW, topY + shoulderH) // L2
        actionButtons[5].bounds.set(margin + shoulderW + 14f, topY, margin + shoulderW * 2 + 14f, topY + shoulderH) // L1

        actionButtons[6].bounds.set(w - margin - shoulderW * 2 - 14f, topY, w - margin - shoulderW - 14f, topY + shoulderH) // R1
        actionButtons[7].bounds.set(w - margin - shoulderW, topY, w - margin, topY + shoulderH) // R2

        // Tombol sistem tengah atas (HUD opacity & EXIT)
        val sysW = unit * 0.13f
        val sysH = unit * 0.072f
        val centerX = w * 0.5f
        hudToggleBounds.set(centerX - sysW - 8f, topY, centerX - 8f, topY + sysH)
        exitBounds.set(centerX + 8f, topY, centerX + sysW + 8f, topY + sysH)

        // Tombol SELECT & START di tengah bawah
        val menuW = unit * 0.15f
        val menuH = unit * 0.07f
        val menuY = h - margin - menuH
        actionButtons[8].bounds.set(centerX - menuW - 12f, menuY, centerX - 12f, menuY + menuH) // SELECT
        actionButtons[9].bounds.set(centerX + 12f, menuY, centerX + menuW + 12f, menuY + menuH) // START
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)

        val baseAlpha = (75 * hudAlphaFactor).toInt().coerceIn(15, 160)
        val activeAlpha = (175 * hudAlphaFactor).toInt().coerceIn(45, 230)
        val strokeAlpha = (140 * hudAlphaFactor).toInt().coerceIn(25, 220)

        // 1. Gambar D-Pad kiri
        fillPaint.color = Color.argb(baseAlpha, 30, 41, 59)
        strokePaint.color = Color.argb(strokeAlpha, 148, 163, 184)
        canvas.drawCircle(dpadCenterX, dpadCenterY, dpadRadius, fillPaint)
        canvas.drawCircle(dpadCenterX, dpadCenterY, dpadRadius, strokePaint)

        val armLen = dpadRadius * 0.58f
        val armThick = dpadRadius * 0.28f
        drawDpadDirection(canvas, dpadCenterX, dpadCenterY - armLen, armThick, (currentMask and NativeCore.PAD_UP) != 0, activeAlpha, baseAlpha)
        drawDpadDirection(canvas, dpadCenterX, dpadCenterY + armLen, armThick, (currentMask and NativeCore.PAD_DOWN) != 0, activeAlpha, baseAlpha)
        drawDpadDirection(canvas, dpadCenterX - armLen, dpadCenterY, armThick, (currentMask and NativeCore.PAD_LEFT) != 0, activeAlpha, baseAlpha)
        drawDpadDirection(canvas, dpadCenterX + armLen, dpadCenterY, armThick, (currentMask and NativeCore.PAD_RIGHT) != 0, activeAlpha, baseAlpha)

        // 2. Gambar tombol Face, Shoulder, Select, Start
        for (btn in actionButtons) {
            val pressed = (currentMask and btn.mask) != 0
            fillPaint.color = if (pressed) {
                Color.argb(activeAlpha, Color.red(btn.accentColor), Color.green(btn.accentColor), Color.blue(btn.accentColor))
            } else {
                Color.argb(baseAlpha, 30, 41, 59)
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

            textPaint.color = Color.argb((230 * hudAlphaFactor).toInt().coerceIn(60, 255), 255, 255, 255)
            textPaint.textSize = btn.bounds.height() * (if (btn.isRound) 0.48f else 0.42f)
            val textY = btn.bounds.centerY() - (textPaint.descent() + textPaint.ascent()) * 0.5f
            canvas.drawText(btn.label, btn.bounds.centerX(), textY, textPaint)
        }

        // 3. Tombol kontrol layar (HUD & EXIT)
        drawSystemPill(canvas, hudToggleBounds, "HUD", Color.rgb(51, 65, 85))
        drawSystemPill(canvas, exitBounds, "EXIT", Color.rgb(185, 28, 28))
    }

    private fun drawDpadDirection(
        canvas: Canvas,
        cx: Float,
        cy: Float,
        radius: Float,
        pressed: Boolean,
        activeAlpha: Int,
        baseAlpha: Int
    ) {
        fillPaint.color = if (pressed) {
            Color.argb(activeAlpha, 59, 130, 246)
        } else {
            Color.argb(baseAlpha, 71, 85, 105)
        }
        canvas.drawCircle(cx, cy, radius, fillPaint)
    }

    private fun drawSystemPill(canvas: Canvas, rect: RectF, label: String, rgb: Int) {
        fillPaint.color = Color.argb(145, Color.red(rgb), Color.green(rgb), Color.blue(rgb))
        strokePaint.color = Color.argb(180, 203, 213, 225)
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

        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            val ux = event.getX(actionIndex)
            val uy = event.getY(actionIndex)
            if (hudToggleBounds.contains(ux, uy)) {
                hudAlphaFactor = when {
                    hudAlphaFactor > 0.8f -> 0.45f
                    hudAlphaFactor > 0.3f -> 0.18f
                    else -> 1.0f
                }
                invalidate()
                return true
            }
            if (exitBounds.contains(ux, uy)) {
                currentMask = 0
                NativeCore.nativeSetPadState(0)
                onExitClicked()
                return true
            }
        }

        var nextMask = 0
        if (action != MotionEvent.ACTION_CANCEL) {
            val pointerCount = event.pointerCount
            for (i in 0 until pointerCount) {
                if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) && i == actionIndex) {
                    continue
                }
                val px = event.getX(i)
                val py = event.getY(i)

                // Evaluasi D-Pad (radius diperluas sedikit agar jempol nyaman bergeser)
                val dx = px - dpadCenterX
                val dy = py - dpadCenterY
                val dist = hypot(dx, dy)
                if (dist <= dpadRadius * 1.45f && dist > dpadRadius * 0.16f) {
                    val deg = Math.toDegrees(atan2(dy.toDouble(), dx.toDouble()))
                    if (deg > -157.5 && deg < -22.5) nextMask = nextMask or NativeCore.PAD_UP
                    if (deg > 22.5 && deg < 157.5) nextMask = nextMask or NativeCore.PAD_DOWN
                    if (deg > 112.5 || deg < -112.5) nextMask = nextMask or NativeCore.PAD_LEFT
                    if (deg > -67.5 && deg < 67.5) nextMask = nextMask or NativeCore.PAD_RIGHT
                }

                // Evaluasi seluruh tombol aksi
                for (btn in actionButtons) {
                    val pad = if (btn.isRound) 14f else 8f
                    if (px >= btn.bounds.left - pad && px <= btn.bounds.right + pad &&
                        py >= btn.bounds.top - pad && py <= btn.bounds.bottom + pad) {
                        nextMask = nextMask or btn.mask
                    }
                }
            }
        }

        if (nextMask != currentMask) {
            currentMask = nextMask
            NativeCore.nativeSetPadState(currentMask)
            invalidate()
        }
        return true
    }
}
