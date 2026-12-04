package com.jojo.psx

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RadialGradient
import android.graphics.RectF
import android.graphics.Shader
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

    enum class IconKind {
        PERSON_X,
        PUNCH_LIGHT_SQ,
        PUNCH_MED_TRI,
        PUNCH_HEAVY_CIR,
        SLASH_L1,
        SLASH_L2,
        CROSSED_R1,
        CROSSED_R2,
        GEAR_SET,
        DOOR_EXIT,
        TEXT_SELECT,
        TEXT_START
    }

    private data class HudButton(
        val id: String,
        val badgeText: String,
        val iconKind: IconKind,
        val maskBit: Int,
        val defaultXRatio: Float,
        val defaultYRatio: Float,
        val radiusDp: Float,
        var cx: Float = 0f,
        var cy: Float = 0f,
        var radius: Float = 0f,
        var pressed: Boolean = false
    )

    var onOpenSettings: (() -> Unit)? = null
    var onExitGame: (() -> Unit)? = null
    var onSaveLayoutDone: (() -> Unit)? = null

    var isEditMode: Boolean = false
        set(value) {
            field = value
            invalidate()
        }

    private var hudAlphaFactor: Float = 0.78f

    private var stickDefaultXRatio = 0.14f
    private var stickDefaultYRatio = 0.76f
    private var stickCenterX = 0f
    private var stickCenterY = 0f
    private var stickBaseRadius = 0f
    private var stickKnobRadius = 0f
    private var stickKnobX = 0f
    private var stickKnobY = 0f
    private var stickPointerId = -1
    private var draggingTargetId: String? = null

    private val editSaveRect = RectF()
    private val editResetRect = RectF()

    private val buttons = listOf(
        HudButton("L2", "L2", IconKind.SLASH_L2, NativeCore.BTN_L2, 0.08f, 0.12f, 25f),
        HudButton("L1", "L1", IconKind.SLASH_L1, NativeCore.BTN_L1, 0.18f, 0.12f, 25f),
        HudButton("SELECT", "SELECT", IconKind.TEXT_SELECT, NativeCore.BTN_SELECT, 0.37f, 0.10f, 22f),
        HudButton("SETTING", "", IconKind.GEAR_SET, 0, 0.46f, 0.10f, 23f),
        HudButton("START", "START", IconKind.TEXT_START, NativeCore.BTN_START, 0.55f, 0.10f, 22f),
        HudButton("EXIT", "", IconKind.DOOR_EXIT, 0, 0.64f, 0.10f, 23f),
        HudButton("R1", "R1", IconKind.CROSSED_R1, NativeCore.BTN_R1, 0.82f, 0.12f, 25f),
        HudButton("R2", "R2", IconKind.CROSSED_R2, NativeCore.BTN_R2, 0.92f, 0.12f, 25f),

        HudButton("TRIANGLE", "△", IconKind.PUNCH_MED_TRI, NativeCore.BTN_TRIANGLE, 0.86f, 0.44f, 28f),
        HudButton("SQUARE", "□", IconKind.PUNCH_LIGHT_SQ, NativeCore.BTN_SQUARE, 0.77f, 0.62f, 28f),
        HudButton("CIRCLE", "○", IconKind.PUNCH_HEAVY_CIR, NativeCore.BTN_CIRCLE, 0.93f, 0.62f, 28f),
        HudButton("CROSS", "X", IconKind.PERSON_X, NativeCore.BTN_CROSS, 0.85f, 0.81f, 31f)
    )

    private val glassFillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
    }
    private val outerRimPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = dp(2.0f)
    }
    private val innerRimPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = dp(1.0f)
    }
    private val iconFillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
        color = Color.WHITE
    }
    private val iconStrokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeCap = Paint.Cap.ROUND
        strokeJoin = Paint.Join.ROUND
        color = Color.WHITE
    }
    private val badgeBgPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
    }
    private val badgeBorderPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = dp(1.1f)
    }
    private val badgeTextPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.WHITE
        textAlign = Paint.Align.CENTER
        typeface = Typeface.DEFAULT_BOLD
    }
    private val centerLabelPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.WHITE
        textAlign = Paint.Align.CENTER
        typeface = Typeface.DEFAULT_BOLD
    }
    private val bannerPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
        color = Color.argb(215, 15, 23, 42)
    }
    private val bannerTextPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.WHITE
        textAlign = Paint.Align.CENTER
        textSize = dp(12.5f)
        typeface = Typeface.DEFAULT_BOLD
    }

    init {
        isClickable = true
        isFocusable = true
        setHudOpacity(EmulatorPrefs.load(context).hudOpacity)
    }

    fun setHudOpacity(percent: Int) {
        hudAlphaFactor = (percent.coerceIn(20, 100) / 100f)
        invalidate()
    }

    fun reloadSavedLayout() {
        if (width > 0 && height > 0) {
            applyPositions(width, height)
            invalidate()
        }
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        applyPositions(w, h)
    }

    private fun applyPositions(w: Int, h: Int) {
        val wf = w.toFloat()
        val hf = h.toFloat()

        val savedStick = EmulatorPrefs.loadButtonPosition(context, "ANALOG_STICK")
        val sx = savedStick?.first ?: stickDefaultXRatio
        val sy = savedStick?.second ?: stickDefaultYRatio
        stickBaseRadius = dp(52f)
        stickKnobRadius = dp(21f)
        stickCenterX = sx * wf
        stickCenterY = sy * hf
        stickKnobX = stickCenterX
        stickKnobY = stickCenterY

        for (btn in buttons) {
            val saved = EmulatorPrefs.loadButtonPosition(context, btn.id)
            val rx = saved?.first ?: btn.defaultXRatio
            val ry = saved?.second ?: btn.defaultYRatio
            btn.radius = dp(btn.radiusDp)
            btn.cx = rx * wf
            btn.cy = ry * hf
        }
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val aBase = (hudAlphaFactor * 255f).toInt().coerceIn(45, 255)

        drawGlassCircle(
            canvas = canvas,
            cx = stickCenterX,
            cy = stickCenterY,
            r = stickBaseRadius,
            pressed = stickPointerId != -1,
            alphaScale = aBase,
            accentColor = Color.rgb(148, 197, 255)
        )
        innerRimPaint.color = Color.argb((aBase * 0.45f).toInt(), 255, 255, 255)
        canvas.drawCircle(stickCenterX, stickCenterY, stickBaseRadius * 0.65f, innerRimPaint)

        drawGlassCircle(
            canvas = canvas,
            cx = stickKnobX,
            cy = stickKnobY,
            r = stickKnobRadius,
            pressed = stickPointerId != -1,
            alphaScale = (aBase * 1.15f).toInt().coerceAtMost(255),
            accentColor = Color.rgb(226, 232, 240)
        )

        for (btn in buttons) {
            val accent = when (btn.id) {
                "EXIT" -> Color.rgb(248, 113, 113)
                "SETTING" -> Color.rgb(96, 165, 250)
                "CROSS" -> Color.rgb(125, 211, 252)
                "CIRCLE" -> Color.rgb(251, 146, 60)
                "TRIANGLE" -> Color.rgb(74, 222, 128)
                "SQUARE" -> Color.rgb(244, 114, 182)
                else -> Color.rgb(226, 232, 240)
            }

            drawGlassCircle(
                canvas = canvas,
                cx = btn.cx,
                cy = btn.cy,
                r = btn.radius,
                pressed = btn.pressed || (isEditMode && draggingTargetId == btn.id),
                alphaScale = aBase,
                accentColor = accent
            )

            drawButtonIcon(canvas, btn, aBase)

            if (btn.badgeText.isNotEmpty() &&
                btn.iconKind != IconKind.TEXT_SELECT &&
                btn.iconKind != IconKind.TEXT_START
            ) {
                drawCornerBadge(canvas, btn, aBase)
            }
        }

        if (isEditMode) {
            val bw = dp(290f)
            val bh = dp(76f)
            val left = (width - bw) / 2f
            val top = height - bh - dp(16f)
            val bannerRect = RectF(left, top, left + bw, top + bh)
            canvas.drawRoundRect(bannerRect, dp(16f), dp(16f), bannerPaint)
            outerRimPaint.color = Color.argb(180, 96, 165, 250)
            canvas.drawRoundRect(bannerRect, dp(16f), dp(16f), outerRimPaint)

            canvas.drawText(
                "Geser Tombol untuk Atur Posisi",
                width / 2f,
                top + dp(23f),
                bannerTextPaint
            )

            val btnW = dp(116f)
            val btnH = dp(32f)
            val btnTop = top + dp(34f)
            editResetRect.set(width / 2f - btnW - dp(8f), btnTop, width / 2f - dp(8f), btnTop + btnH)
            editSaveRect.set(width / 2f + dp(8f), btnTop, width / 2f + dp(8f) + btnW, btnTop + btnH)

            val resetPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(51, 65, 85) }
            val savePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(22, 163, 74) }
            canvas.drawRoundRect(editResetRect, dp(10f), dp(10f), resetPaint)
            canvas.drawRoundRect(editSaveRect, dp(10f), dp(10f), savePaint)

            canvas.drawText("RESET", editResetRect.centerX(), editResetRect.centerY() + dp(4.5f), bannerTextPaint)
            canvas.drawText("SIMPAN", editSaveRect.centerX(), editSaveRect.centerY() + dp(4.5f), bannerTextPaint)
        }
    }

    private fun drawGlassCircle(
        canvas: Canvas,
        cx: Float,
        cy: Float,
        r: Float,
        pressed: Boolean,
        alphaScale: Int,
        accentColor: Int
    ) {
        val topAlpha = if (pressed) (alphaScale * 0.62f).toInt().coerceAtMost(230) else (alphaScale * 0.34f).toInt()
        val botAlpha = if (pressed) (alphaScale * 0.42f).toInt().coerceAtMost(210) else (alphaScale * 0.18f).toInt()

        val grad = RadialGradient(
            cx - r * 0.25f,
            cy - r * 0.30f,
            r * 1.25f,
            intArrayOf(
                Color.argb(topAlpha, 255, 255, 255),
                Color.argb(botAlpha, Color.red(accentColor), Color.green(accentColor), Color.blue(accentColor)),
                Color.argb((botAlpha * 1.15f).toInt().coerceAtMost(220), 15, 23, 42)
            ),
            floatArrayOf(0f, 0.65f, 1f),
            Shader.TileMode.CLAMP
        )
        glassFillPaint.shader = grad
        canvas.drawCircle(cx, cy, r, glassFillPaint)
        glassFillPaint.shader = null

        outerRimPaint.color = if (pressed) {
            Color.argb((alphaScale * 0.95f).toInt().coerceAtMost(255), Color.red(accentColor), Color.green(accentColor), Color.blue(accentColor))
        } else {
            Color.argb((alphaScale * 0.68f).toInt(), 255, 255, 255)
        }
        canvas.drawCircle(cx, cy, r - dp(1f), outerRimPaint)

        innerRimPaint.color = Color.argb((alphaScale * 0.30f).toInt(), 255, 255, 255)
        canvas.drawCircle(cx, cy, r - dp(4.2f), innerRimPaint)
    }

    private fun drawCornerBadge(canvas: Canvas, btn: HudButton, alphaScale: Int) {
        val badgeR = dp(9.5f)
        val angleRad = Math.toRadians(38.0)
        val bx = btn.cx + (btn.radius * 0.86f * cos(angleRad)).toFloat()
        val by = btn.cy + (btn.radius * 0.86f * sin(angleRad)).toFloat()

        badgeBgPaint.color = Color.argb((alphaScale * 0.92f).toInt().coerceIn(130, 245), 15, 23, 42)
        badgeBorderPaint.color = Color.argb((alphaScale * 0.85f).toInt().coerceIn(120, 255), 255, 255, 255)
        canvas.drawCircle(bx, by, badgeR, badgeBgPaint)
        canvas.drawCircle(bx, by, badgeR, badgeBorderPaint)

        badgeTextPaint.alpha = (alphaScale * 0.98f).toInt().coerceIn(140, 255)
        badgeTextPaint.textSize = if (btn.badgeText.length >= 2) dp(8.5f) else dp(10.5f)
        val fm = badgeTextPaint.fontMetrics
        val textY = by - (fm.ascent + fm.descent) / 2f
        canvas.drawText(btn.badgeText, bx, textY, badgeTextPaint)
    }

    private fun drawButtonIcon(canvas: Canvas, btn: HudButton, alphaScale: Int) {
        val icAlpha = (alphaScale * 0.95f).toInt().coerceIn(120, 255)
        iconFillPaint.alpha = icAlpha
        iconStrokePaint.alpha = icAlpha
        val cx = btn.cx
        val cy = btn.cy
        val r = btn.radius

        when (btn.iconKind) {
            IconKind.PERSON_X -> {
                val headR = r * 0.17f
                canvas.drawCircle(cx, cy - r * 0.27f, headR, iconFillPaint)

                val body = Path().apply {
                    moveTo(cx - r * 0.28f, cy + r * 0.05f)
                    quadTo(cx - r * 0.24f, cy - r * 0.08f, cx, cy - r * 0.08f)
                    quadTo(cx + r * 0.24f, cy - r * 0.08f, cx + r * 0.28f, cy + r * 0.05f)
                    lineTo(cx + r * 0.16f, cy + r * 0.10f)
                    lineTo(cx + r * 0.13f, cy + r * 0.34f)
                    lineTo(cx + r * 0.02f, cy + r * 0.34f)
                    lineTo(cx, cy + r * 0.16f)
                    lineTo(cx - r * 0.02f, cy + r * 0.34f)
                    lineTo(cx - r * 0.13f, cy + r * 0.34f)
                    lineTo(cx - r * 0.16f, cy + r * 0.10f)
                    close()
                }
                canvas.drawPath(body, iconFillPaint)
            }

            IconKind.PUNCH_LIGHT_SQ -> {
                drawFistSilhouette(canvas, cx, cy, r * 0.85f)
            }

            IconKind.PUNCH_MED_TRI -> {
                drawFistSilhouette(canvas, cx + r * 0.08f, cy, r * 0.88f)
                iconStrokePaint.strokeWidth = dp(2.0f)
                canvas.drawLine(cx - r * 0.42f, cy - r * 0.12f, cx - r * 0.24f, cy - r * 0.12f, iconStrokePaint)
                canvas.drawLine(cx - r * 0.46f, cy + r * 0.06f, cx - r * 0.26f, cy + r * 0.06f, iconStrokePaint)
            }

            IconKind.PUNCH_HEAVY_CIR -> {
                drawFistSilhouette(canvas, cx + r * 0.06f, cy, r * 0.92f)
                iconStrokePaint.strokeWidth = dp(2.2f)
                canvas.drawLine(cx - r * 0.44f, cy - r * 0.24f, cx - r * 0.26f, cy - r * 0.14f, iconStrokePaint)
                canvas.drawLine(cx - r * 0.48f, cy, cx - r * 0.28f, cy, iconStrokePaint)
                canvas.drawLine(cx - r * 0.44f, cy + r * 0.24f, cx - r * 0.26f, cy + r * 0.14f, iconStrokePaint)
            }

            IconKind.SLASH_L1 -> {
                drawSwordSlash(canvas, cx, cy, r, doubleSlash = false)
            }

            IconKind.SLASH_L2 -> {
                drawSwordSlash(canvas, cx, cy, r, doubleSlash = true)
            }

            IconKind.CROSSED_R1 -> {
                drawCrossedSwords(canvas, cx, cy, r, heavy = false)
            }

            IconKind.CROSSED_R2 -> {
                drawCrossedSwords(canvas, cx, cy, r, heavy = true)
            }

            IconKind.GEAR_SET -> {
                val outerR = r * 0.42f
                val innerR = r * 0.28f
                val holeR = r * 0.13f
                val teeth = 8
                val gearPath = Path()
                for (i in 0 until teeth * 2) {
                    val rad = (i * Math.PI / teeth)
                    val curR = if (i % 2 == 0) outerR else innerR
                    val px = cx + (curR * cos(rad)).toFloat()
                    val py = cy + (curR * sin(rad)).toFloat()
                    if (i == 0) gearPath.moveTo(px, py) else gearPath.lineTo(px, py)
                }
                gearPath.close()
                canvas.drawPath(gearPath, iconFillPaint)

                val holePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
                    style = Paint.Style.FILL
                    color = Color.argb(230, 15, 23, 42)
                }
                canvas.drawCircle(cx, cy, holeR, holePaint)
            }

            IconKind.DOOR_EXIT -> {
                iconStrokePaint.strokeWidth = dp(2.2f)
                val doorRect = RectF(cx - r * 0.30f, cy - r * 0.34f, cx + r * 0.10f, cy + r * 0.34f)
                canvas.drawRoundRect(doorRect, dp(2f), dp(2f), iconStrokePaint)

                val ay = cy
                canvas.drawLine(cx - r * 0.04f, ay, cx + r * 0.36f, ay, iconStrokePaint)
                canvas.drawLine(cx + r * 0.22f, ay - r * 0.14f, cx + r * 0.36f, ay, iconStrokePaint)
                canvas.drawLine(cx + r * 0.22f, ay + r * 0.14f, cx + r * 0.36f, ay, iconStrokePaint)
            }

            IconKind.TEXT_SELECT, IconKind.TEXT_START -> {
                centerLabelPaint.alpha = icAlpha
                centerLabelPaint.textSize = dp(9.5f)
                val fm = centerLabelPaint.fontMetrics
                val ty = cy - (fm.ascent + fm.descent) / 2f
                canvas.drawText(btn.badgeText, cx, ty, centerLabelPaint)
            }
        }
    }

    private fun drawFistSilhouette(canvas: Canvas, cx: Float, cy: Float, scaleR: Float) {
        val fistRect = RectF(
            cx - scaleR * 0.24f,
            cy - scaleR * 0.24f,
            cx + scaleR * 0.28f,
            cy + scaleR * 0.16f
        )
        canvas.drawRoundRect(fistRect, dp(5f), dp(5f), iconFillPaint)

        val wristRect = RectF(
            cx - scaleR * 0.16f,
            cy + scaleR * 0.18f,
            cx + scaleR * 0.20f,
            cy + scaleR * 0.34f
        )
        canvas.drawRoundRect(wristRect, dp(3f), dp(3f), iconFillPaint)

        val cutPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = dp(1.5f)
            color = Color.argb(180, 15, 23, 42)
        }
        canvas.drawLine(
            cx - scaleR * 0.22f,
            cy - scaleR * 0.02f,
            cx + scaleR * 0.12f,
            cy - scaleR * 0.02f,
            cutPaint
        )
    }

    private fun drawSwordSlash(canvas: Canvas, cx: Float, cy: Float, r: Float, doubleSlash: Boolean) {
        val slash = Path().apply {
            moveTo(cx - r * 0.34f, cy - r * 0.30f)
            quadTo(cx + r * 0.42f, cy - r * 0.22f, cx + r * 0.28f, cy + r * 0.36f)
            quadTo(cx + r * 0.18f, cy - r * 0.08f, cx - r * 0.34f, cy - r * 0.30f)
            close()
        }
        canvas.drawPath(slash, iconFillPaint)

        if (doubleSlash) {
            val slash2 = Path().apply {
                moveTo(cx - r * 0.42f, cy - r * 0.06f)
                quadTo(cx + r * 0.16f, cy + r * 0.02f, cx + r * 0.04f, cy + r * 0.42f)
                quadTo(cx - r * 0.02f, cy + r * 0.12f, cx - r * 0.42f, cy - r * 0.06f)
                close()
            }
            canvas.drawPath(slash2, iconFillPaint)
        }
    }

    private fun drawCrossedSwords(canvas: Canvas, cx: Float, cy: Float, r: Float, heavy: Boolean) {
        iconStrokePaint.strokeWidth = dp(2.4f)
        val d = r * 0.34f
        canvas.drawLine(cx - d, cy - d, cx + d, cy + d, iconStrokePaint)
        canvas.drawLine(cx + d * 0.30f, cy + d * 0.85f, cx + d * 0.85f, cy + d * 0.30f, iconStrokePaint)

        canvas.drawLine(cx + d, cy - d, cx - d, cy + d, iconStrokePaint)
        canvas.drawLine(cx - d * 0.85f, cy + d * 0.30f, cx - d * 0.30f, cy + d * 0.85f, iconStrokePaint)

        if (heavy) {
            canvas.drawCircle(cx, cy, r * 0.12f, iconFillPaint)
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val action = event.actionMasked
        val actionIndex = event.actionIndex

        if (isEditMode) {
            return handleEditTouch(event)
        }

        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            val pid = event.getPointerId(actionIndex)
            val tx = event.getX(actionIndex)
            val ty = event.getY(actionIndex)

            val hitBtn = findButtonAt(tx, ty)
            if (hitBtn != null) {
                if (hitBtn.id == "SETTING") {
                    onOpenSettings?.invoke()
                    return true
                }
                if (hitBtn.id == "EXIT") {
                    onExitGame?.invoke()
                    return true
                }
            }

            if (stickPointerId == -1 && hypot(tx - stickCenterX, ty - stickCenterY) <= stickBaseRadius * 1.45f) {
                stickPointerId = pid
                updateStickKnob(tx, ty)
            }
        } else if (action == MotionEvent.ACTION_MOVE) {
            if (stickPointerId != -1) {
                val idx = event.findPointerIndex(stickPointerId)
                if (idx >= 0) {
                    updateStickKnob(event.getX(idx), event.getY(idx))
                }
            }
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_CANCEL) {
            val pid = event.getPointerId(actionIndex)
            if (pid == stickPointerId || action == MotionEvent.ACTION_CANCEL) {
                stickPointerId = -1
                stickKnobX = stickCenterX
                stickKnobY = stickCenterY
            }
        }

        val upPointerId = if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) {
            event.getPointerId(actionIndex)
        } else {
            -1
        }

        for (btn in buttons) {
            btn.pressed = false
        }

        var mask = 0
        if (action != MotionEvent.ACTION_CANCEL) {
            for (i in 0 until event.pointerCount) {
                val pid = event.getPointerId(i)
                if (pid == upPointerId || pid == stickPointerId) continue
                val px = event.getX(i)
                val py = event.getY(i)
                for (btn in buttons) {
                    if (btn.maskBit != 0 && hypot(px - btn.cx, py - btn.cy) <= btn.radius * 1.24f) {
                        btn.pressed = true
                        mask = mask or btn.maskBit
                    }
                }
            }
        }

        val dx = stickKnobX - stickCenterX
        val dy = stickKnobY - stickCenterY
        val maxDist = stickBaseRadius.coerceAtLeast(1f)
        val normX = (dx / maxDist).coerceIn(-1f, 1f)
        val normY = (dy / maxDist).coerceIn(-1f, 1f)

        val deadzone = 0.25f
        if (normX < -deadzone) mask = mask or NativeCore.BTN_LEFT
        if (normX > deadzone) mask = mask or NativeCore.BTN_RIGHT
        if (normY < -deadzone) mask = mask or NativeCore.BTN_UP
        if (normY > deadzone) mask = mask or NativeCore.BTN_DOWN

        val lx = (normX * 32767f).toInt().coerceIn(-32767, 32767)
        val ly = (normY * 32767f).toInt().coerceIn(-32767, 32767)

        NativeCore.nativeSetInputState(mask, lx, ly, 0, 0)
        invalidate()
        return true
    }

    private fun handleEditTouch(event: MotionEvent): Boolean {
        val x = event.x
        val y = event.y
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                if (editSaveRect.contains(x, y)) {
                    for (btn in buttons) {
                        EmulatorPrefs.saveButtonPosition(context, btn.id, btn.cx / width.coerceAtLeast(1), btn.cy / height.coerceAtLeast(1))
                    }
                    EmulatorPrefs.saveButtonPosition(context, "ANALOG_STICK", stickCenterX / width.coerceAtLeast(1), stickCenterY / height.coerceAtLeast(1))
                    isEditMode = false
                    onSaveLayoutDone?.invoke()
                    return true
                }
                if (editResetRect.contains(x, y)) {
                    EmulatorPrefs.resetButtonLayout(context)
                    applyPositions(width, height)
                    invalidate()
                    return true
                }
                if (hypot(x - stickCenterX, y - stickCenterY) <= stickBaseRadius * 1.2f) {
                    draggingTargetId = "ANALOG_STICK"
                    invalidate()
                    return true
                }
                val hit = findButtonAt(x, y)
                if (hit != null) {
                    draggingTargetId = hit.id
                    invalidate()
                    return true
                }
            }
            MotionEvent.ACTION_MOVE -> {
                val target = draggingTargetId ?: return true
                if (target == "ANALOG_STICK") {
                    stickCenterX = x.coerceIn(stickBaseRadius, width - stickBaseRadius)
                    stickCenterY = y.coerceIn(stickBaseRadius, height - stickBaseRadius)
                    stickKnobX = stickCenterX
                    stickKnobY = stickCenterY
                } else {
                    val btn = buttons.firstOrNull { it.id == target }
                    if (btn != null) {
                        btn.cx = x.coerceIn(btn.radius, width - btn.radius)
                        btn.cy = y.coerceIn(btn.radius, height - btn.radius)
                    }
                }
                invalidate()
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                draggingTargetId = null
                invalidate()
            }
        }
        return true
    }

    private fun findButtonAt(x: Float, y: Float): HudButton? {
        return buttons.firstOrNull { hypot(x - it.cx, y - it.cy) <= it.radius * 1.24f }
    }

    private fun updateStickKnob(tx: Float, ty: Float) {
        val dx = tx - stickCenterX
        val dy = ty - stickCenterY
        val dist = hypot(dx, dy)
        val maxR = stickBaseRadius * 0.72f
        if (dist <= maxR) {
            stickKnobX = tx
            stickKnobY = ty
        } else {
            val angle = atan2(dy, dx)
            stickKnobX = stickCenterX + cos(angle) * maxR
            stickKnobY = stickCenterY + sin(angle) * maxR
        }
    }

    private fun dp(value: Float): Float {
        return value * resources.displayMetrics.density
    }
}
