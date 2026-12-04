package com.jojo.psx

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.sin

class PsxOverlayView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null
) : View(context, attrs) {

    interface OverlayActionListener {
        fun onToggleHud(visible: Boolean)
        fun onOpenQuickMenu()
        fun onExitGame()
        fun onTouchInputChanged(mask: Int, lx: Int, ly: Int)
    }

    private data class PadButton(
        val label: String,
        val bit: Int,
        val rect: RectF,
        val isRound: Boolean = false,
        val accentColor: Int = Color.TRANSPARENT,
        val actionId: String? = null
    )

    var actionListener: OverlayActionListener? = null
    var currentFps: Int = 60
        set(value) {
            if (field != value) {
                field = value
                postInvalidateOnAnimation()
            }
        }

    var currentMask: Int = 0
        private set
    var analogLx: Int = 0
        private set
    var analogLy: Int = 0
        private set

    private var hudControlsVisible: Boolean = true
    private val buttons = mutableListOf<PadButton>()

    // Geometri virtual stick kiri (otomatis mengirim D-Pad 8 arah + sumbu analog)
    private var stickCenterX = 0f
    private var stickCenterY = 0f
    private var stickOuterRadius = 0f
    private var stickKnobRadius = 0f
    private var stickKnobX = 0f
    private var stickKnobY = 0f
    private var activeStickPointerId = -1

    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 3f
        color = Color.argb(175, 195, 208, 224)
    }

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
        color = Color.argb(55, 30, 41, 59)
    }

    private val pressedFillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
        color = Color.argb(150, 59, 130, 246)
    }

    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.argb(235, 241, 245, 249)
        textAlign = Paint.Align.CENTER
        typeface = Typeface.DEFAULT_BOLD
    }

    private val fpsPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(74, 222, 128)
        textAlign = Paint.Align.LEFT
        typeface = Typeface.MONOSPACE
    }

    init {
        isClickable = true
        isFocusable = true
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        rebuildLayout(w.toFloat(), h.toFloat())
    }

    private fun rebuildLayout(w: Float, h: Float) {
        buttons.clear()
        if (w <= 0f || h <= 0f) return

        val density = resources.displayMetrics.density
        val pad = 14f * density
        val topY = 14f * density
        val shoulderW = 68f * density
        val shoulderH = 38f * density
        val gap = 10f * density

        // Bahu kiri: L2 & L1
        buttons.add(PadButton("L2", NativeCore.BTN_L2, RectF(pad, topY, pad + shoulderW, topY + shoulderH)))
        buttons.add(PadButton("L1", NativeCore.BTN_L1, RectF(pad + shoulderW + gap, topY, pad + shoulderW * 2f + gap, topY + shoulderH)))

        // Bahu kanan: R1 & R2
        val r2Left = w - pad - shoulderW
        val r1Left = r2Left - gap - shoulderW
        buttons.add(PadButton("R1", NativeCore.BTN_R1, RectF(r1Left, topY, r1Left + shoulderW, topY + shoulderH)))
        buttons.add(PadButton("R2", NativeCore.BTN_R2, RectF(r2Left, topY, r2Left + shoulderW, topY + shoulderH)))

        // Tombol sistem tengah atas: HUD, SET, EXIT
        val sysW = 52f * density
        val sysH = 32f * density
        val sysGap = 8f * density
        val totalSysW = sysW * 3f + sysGap * 2f
        val sysStartX = (w - totalSysW) * 0.5f
        buttons.add(PadButton("HUD", 0, RectF(sysStartX, topY, sysStartX + sysW, topY + sysH), actionId = "HUD"))
        buttons.add(
            PadButton(
                "SET", 0,
                RectF(sysStartX + sysW + sysGap, topY, sysStartX + sysW * 2f + sysGap, topY + sysH),
                accentColor = Color.argb(190, 29, 78, 216),
                actionId = "SET"
            )
        )
        buttons.add(
            PadButton(
                "EXIT", 0,
                RectF(sysStartX + (sysW + sysGap) * 2f, topY, sysStartX + totalSysW, topY + sysH),
                accentColor = Color.argb(190, 153, 27, 27),
                actionId = "EXIT"
            )
        )

        // Analog / D-Pad Stick kiri bawah
        stickOuterRadius = 64f * density
        stickKnobRadius = 26f * density
        stickCenterX = pad + stickOuterRadius + 14f * density
        stickCenterY = h - pad - stickOuterRadius - 10f * density
        if (activeStickPointerId == -1) {
            stickKnobX = stickCenterX
            stickKnobY = stickCenterY
        }

        // SELECT & START di tengah bawah
        val metaW = 74f * density
        val metaH = 32f * density
        val metaGap = 14f * density
        val metaY = h - pad - metaH
        val metaStartX = (w - (metaW * 2f + metaGap)) * 0.5f
        buttons.add(PadButton("SELECT", NativeCore.BTN_SELECT, RectF(metaStartX, metaY, metaStartX + metaW, metaY + metaH)))
        buttons.add(PadButton("START", NativeCore.BTN_START, RectF(metaStartX + metaW + metaGap, metaY, metaStartX + metaW * 2f + metaGap, metaY + metaH)))

        // Tombol aksi PS1 (△, □, ○, ×) di kanan bawah
        val btnRadius = 26f * density
        val diamondOffset = 52f * density
        val faceCenterX = w - pad - btnRadius - diamondOffset - 12f * density
        val faceCenterY = h - pad - btnRadius - diamondOffset - 4f * density

        fun roundRect(cx: Float, cy: Float, r: Float): RectF = RectF(cx - r, cy - r, cx + r, cy + r)

        buttons.add(PadButton("△", NativeCore.BTN_TRIANGLE, roundRect(faceCenterX, faceCenterY - diamondOffset, btnRadius), isRound = true))
        buttons.add(PadButton("□", NativeCore.BTN_SQUARE, roundRect(faceCenterX - diamondOffset, faceCenterY, btnRadius), isRound = true))
        buttons.add(PadButton("○", NativeCore.BTN_CIRCLE, roundRect(faceCenterX + diamondOffset, faceCenterY, btnRadius), isRound = true))
        buttons.add(PadButton("×", NativeCore.BTN_CROSS, roundRect(faceCenterX, faceCenterY + diamondOffset, btnRadius), isRound = true))

        textPaint.textSize = 14f * density
        fpsPaint.textSize = 13f * density
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val density = resources.displayMetrics.density

        // FPS counter di pojok kiri atas
        canvas.drawText("$currentFps FPS", 14f * density, 24f * density, fpsPaint)

        // Gambar tombol sistem (HUD, SET, EXIT) selalu terlihat
        for (btn in buttons) {
            if (btn.actionId == null && !hudControlsVisible) continue

            val isPressed = btn.bit != 0 && (currentMask and btn.bit) != 0
            val bg = when {
                isPressed -> pressedFillPaint
                btn.accentColor != Color.TRANSPARENT -> {
                    fillPaint.color = btn.accentColor
                    fillPaint
                }
                else -> {
                    fillPaint.color = Color.argb(55, 30, 41, 59)
                    fillPaint
                }
            }

            if (btn.isRound) {
                val cx = btn.rect.centerX()
                val cy = btn.rect.centerY()
                val r = btn.rect.width() * 0.5f
                canvas.drawCircle(cx, cy, r, bg)
                canvas.drawCircle(cx, cy, r, strokePaint)
            } else {
                val corner = 10f * density
                canvas.drawRoundRect(btn.rect, corner, corner, bg)
                canvas.drawRoundRect(btn.rect, corner, corner, strokePaint)
            }

            val textY = btn.rect.centerY() - (textPaint.descent() + textPaint.ascent()) * 0.5f
            canvas.drawText(btn.label, btn.rect.centerX(), textY, textPaint)
        }

        // Gambar Virtual Stick kiri jika HUD aktif
        if (hudControlsVisible && stickOuterRadius > 0f) {
            fillPaint.color = Color.argb(40, 30, 41, 59)
            canvas.drawCircle(stickCenterX, stickCenterY, stickOuterRadius, fillPaint)
            canvas.drawCircle(stickCenterX, stickCenterY, stickOuterRadius, strokePaint)

            fillPaint.color = if (activeStickPointerId != -1) {
                Color.argb(140, 59, 130, 246)
            } else {
                Color.argb(80, 148, 163, 184)
            }
            canvas.drawCircle(stickKnobX, stickKnobY, stickKnobRadius, fillPaint)
            canvas.drawCircle(stickKnobX, stickKnobY, stickKnobRadius, strokePaint)
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val actionMasked = event.actionMasked
        val actionIndex = event.actionIndex

        // Tangani tombol sistem (HUD, SET, EXIT) saat ACTION_DOWN / ACTION_POINTER_DOWN
        if (actionMasked == MotionEvent.ACTION_DOWN || actionMasked == MotionEvent.ACTION_POINTER_DOWN) {
            val px = event.getX(actionIndex)
            val py = event.getY(actionIndex)
            val pid = event.getPointerId(actionIndex)

            val hitSys = buttons.firstOrNull { it.actionId != null && expandRect(it.rect, 10f).contains(px, py) }
            if (hitSys != null) {
                when (hitSys.actionId) {
                    "HUD" -> {
                        hudControlsVisible = !hudControlsVisible
                        actionListener?.onToggleHud(hudControlsVisible)
                    }
                    "SET" -> actionListener?.onOpenQuickMenu()
                    "EXIT" -> actionListener?.onExitGame()
                }
                invalidate()
                return true
            }

            // Cek apakah sentuhan masuk ke area virtual stick kiri
            if (hudControlsVisible && activeStickPointerId == -1) {
                val dist = hypot(px - stickCenterX, py - stickCenterY)
                if (dist <= stickOuterRadius * 1.45f) {
                    activeStickPointerId = pid
                }
            }
        }

        if (actionMasked == MotionEvent.ACTION_UP ||
            actionMasked == MotionEvent.ACTION_POINTER_UP ||
            actionMasked == MotionEvent.ACTION_CANCEL
        ) {
            val liftedId = event.getPointerId(actionIndex)
            if (liftedId == activeStickPointerId || actionMasked == MotionEvent.ACTION_CANCEL) {
                activeStickPointerId = -1
                stickKnobX = stickCenterX
                stickKnobY = stickCenterY
                analogLx = 0
                analogLy = 0
            }
        }

        // Hitung ulang seluruh tombol & stick dari semua jari yang sedang menyentuh layar
        recomputeAllPointers(event)
        invalidate()
        return true
    }

    private fun recomputeAllPointers(event: MotionEvent) {
        val actionMasked = event.actionMasked
        val liftedIndex = if (
            actionMasked == MotionEvent.ACTION_UP ||
            actionMasked == MotionEvent.ACTION_POINTER_UP
        ) {
            event.actionIndex
        } else {
            -1
        }

        var nextMask = 0
        var stickFound = false

        if (hudControlsVisible && actionMasked != MotionEvent.ACTION_CANCEL) {
            for (i in 0 until event.pointerCount) {
                if (i == liftedIndex) continue
                val pid = event.getPointerId(i)
                val px = event.getX(i)
                val py = event.getY(i)

                if (pid == activeStickPointerId) {
                    stickFound = true
                    updateStickFromTouch(px, py)
                    nextMask = nextMask or synthesizeDpadMask(analogLx, analogLy)
                    continue
                }

                // Toleransi hitbox ekstra 12px agar tombol mudah ditekan saat kombo cepat
                for (btn in buttons) {
                    if (btn.bit == 0) continue
                    if (isPointInsideButton(btn, px, py, 12f)) {
                        nextMask = nextMask or btn.bit
                    }
                }
            }
        }

        if (!stickFound) {
            activeStickPointerId = -1
            stickKnobX = stickCenterX
            stickKnobY = stickCenterY
            analogLx = 0
            analogLy = 0
        }

        if (nextMask != currentMask || stickFound) {
            currentMask = nextMask
            actionListener?.onTouchInputChanged(currentMask, analogLx, analogLy)
        }
    }

    private fun updateStickFromTouch(px: Float, py: Float) {
        val dx = px - stickCenterX
        val dy = py - stickCenterY
        val dist = hypot(dx, dy)
        val maxR = stickOuterRadius

        if (dist <= maxR) {
            stickKnobX = px
            stickKnobY = py
        } else {
            val angle = atan2(dy, dx)
            stickKnobX = stickCenterX + cos(angle) * maxR
            stickKnobY = stickCenterY + sin(angle) * maxR
        }

        val normX = ((stickKnobX - stickCenterX) / maxR).coerceIn(-1f, 1f)
        val normY = ((stickKnobY - stickCenterY) / maxR).coerceIn(-1f, 1f)
        analogLx = (normX * 32767f).toInt().coerceIn(-32767, 32767)
        analogLy = (normY * 32767f).toInt().coerceIn(-32767, 32767)
    }

    // Mengubah gerakan stick kiri menjadi D-Pad 8 arah (wajib untuk JoJo's Bizarre Adventure PS1)
    private fun synthesizeDpadMask(lx: Int, ly: Int): Int {
        val deadzone = 7200 // ~22% radius
        var dpad = 0
        if (ly < -deadzone) dpad = dpad or NativeCore.BTN_UP
        if (ly > deadzone) dpad = dpad or NativeCore.BTN_DOWN
        if (lx < -deadzone) dpad = dpad or NativeCore.BTN_LEFT
        if (lx > deadzone) dpad = dpad or NativeCore.BTN_RIGHT
        return dpad
    }

    private fun isPointInsideButton(btn: PadButton, px: Float, py: Float, extraPadding: Float): Boolean {
        return if (btn.isRound) {
            val r = btn.rect.width() * 0.5f + extraPadding
            hypot(px - btn.rect.centerX(), py - btn.rect.centerY()) <= r
        } else {
            expandRect(btn.rect, extraPadding).contains(px, py)
        }
    }

    private fun expandRect(r: RectF, pad: Float): RectF {
        return RectF(r.left - pad, r.top - pad, r.right + pad, r.bottom + pad)
    }
}
