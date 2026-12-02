package com.jojo.ps1;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;
import java.util.ArrayList;
import java.util.List;

public class TouchOverlayView extends View {
    public interface OnPadChangedListener {
        void onPadMaskChanged(int activeLowMask);
    }

    private static class HudButton {
        String id, label;
        int bit;
        float x, y, radius;
        boolean pressed;

        HudButton(String id, String label, int bit, float x, float y, float radius) {
            this.id = id;
            this.label = label;
            this.bit = bit;
            this.x = x;
            this.y = y;
            this.radius = radius;
        }
    }

    private final List<HudButton> buttons = new ArrayList<>();
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final SharedPreferences prefs;
    private OnPadChangedListener listener;

    private boolean editMode = false;
    private HudButton selectedBtn = null;
    private int lastMask = 0xFFFF;

    public TouchOverlayView(Context context) {
        super(context);
        prefs = context.getSharedPreferences("jojo_hud_prefs", Context.MODE_PRIVATE);

        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeWidth(3f);
        fillPaint.setStyle(Paint.Style.FILL);

        textPaint.setColor(Color.WHITE);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setFakeBoldText(true);
    }

    public void setOnPadChangedListener(OnPadChangedListener l) {
        this.listener = l;
    }

    public void toggleEditMode() {
        editMode = !editMode;
        if (!editMode) saveLayout();
        invalidate();
    }

    public boolean isEditMode() {
        return editMode;
    }

    public void resizeSelected(float delta) {
        if (selectedBtn != null) {
            selectedBtn.radius = Math.max(36f, Math.min(140f, selectedBtn.radius + delta));
            saveLayout();
            invalidate();
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        if (buttons.isEmpty() && w > 0 && h > 0) {
            initDefaultButtons(w, h);
            loadLayout();
        }
    }

    private void initDefaultButtons(int w, int h) {
        float dpadX = w * 0.14f;
        float dpadY = h * 0.66f;
        float step = 76f;

        buttons.add(new HudButton("UP", "▲", 4, dpadX, dpadY - step, 52f));
        buttons.add(new HudButton("DOWN", "▼", 6, dpadX, dpadY + step, 52f));
        buttons.add(new HudButton("LEFT", "◀", 7, dpadX - step, dpadY, 52f));
        buttons.add(new HudButton("RIGHT", "▶", 5, dpadX + step, dpadY, 52f));

        float rx = w * 0.84f;
        float ry = h * 0.66f;
        buttons.add(new HudButton("L", "L", 15, rx - 95f, ry, 56f));
        buttons.add(new HudButton("M", "M", 12, rx, ry - 85f, 56f));
        buttons.add(new HudButton("H", "H", 13, rx + 95f, ry, 56f));
        buttons.add(new HudButton("S", "S", 14, rx, ry + 85f, 56f));

        buttons.add(new HudButton("STAND", "STAND", 11, rx + 85f, ry - 165f, 52f));
        buttons.add(new HudButton("SUPER", "SUPER", 10, rx - 85f, ry - 165f, 52f));
        buttons.add(new HudButton("ROLL", "ROLL", 8, rx - 185f, ry + 75f, 48f));

        buttons.add(new HudButton("SELECT", "SEL", 0, w * 0.43f, h * 0.88f, 38f));
        buttons.add(new HudButton("START", "START", 3, w * 0.57f, h * 0.88f, 38f));
    }

    private void saveLayout() {
        SharedPreferences.Editor ed = prefs.edit();
        for (HudButton b : buttons) {
            ed.putFloat(b.id + "_x", b.x);
            ed.putFloat(b.id + "_y", b.y);
            ed.putFloat(b.id + "_r", b.radius);
        }
        ed.apply();
    }

    private void loadLayout() {
        for (HudButton b : buttons) {
            b.x = prefs.getFloat(b.id + "_x", b.x);
            b.y = prefs.getFloat(b.id + "_y", b.y);
            b.radius = prefs.getFloat(b.id + "_r", b.radius);
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        for (HudButton b : buttons) {
            boolean highlight = editMode ? (b == selectedBtn) : b.pressed;
            fillPaint.setColor(highlight ? Color.argb(120, 0, 229, 255) : Color.argb(38, 255, 255, 255));
            strokePaint.setColor(highlight ? Color.argb(230, 0, 229, 255) : Color.argb(115, 255, 255, 255));

            canvas.drawCircle(b.x, b.y, b.radius, fillPaint);
            canvas.drawCircle(b.x, b.y, b.radius, strokePaint);

            textPaint.setTextSize(b.radius * 0.42f);
            textPaint.setAlpha(highlight ? 255 : 175);
            canvas.drawText(b.label, b.x, b.y + (textPaint.getTextSize() * 0.35f), textPaint);
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();

        if (editMode) {
            float tx = event.getX();
            float ty = event.getY();
            if (action == MotionEvent.ACTION_DOWN) {
                selectedBtn = null;
                for (HudButton b : buttons) {
                    if (Math.hypot(tx - b.x, ty - b.y) <= b.radius * 1.2f) {
                        selectedBtn = b;
                        break;
                    }
                }
                invalidate();
            } else if (action == MotionEvent.ACTION_MOVE && selectedBtn != null) {
                selectedBtn.x = tx;
                selectedBtn.y = ty;
                invalidate();
            }
            return true;
        }

        for (HudButton b : buttons) b.pressed = false;

        int pointerCount = event.getPointerCount();
        int upIndex = (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP)
                ? event.getActionIndex() : -1;

        if (action != MotionEvent.ACTION_CANCEL && buttons.size() >= 4) {
            HudButton up = buttons.get(0), down = buttons.get(1), left = buttons.get(2), right = buttons.get(3);
            float dpadCx = (up.x + down.x + left.x + right.x) / 4f;
            float dpadCy = (up.y + down.y + left.y + right.y) / 4f;
            float dpadZone = (float) Math.hypot(right.x - left.x, down.y - up.y) * 0.8f;

            for (int i = 0; i < pointerCount; i++) {
                if (i == upIndex) continue;
                float px = event.getX(i);
                float py = event.getY(i);

                float distDpad = (float) Math.hypot(px - dpadCx, py - dpadCy);
                if (distDpad >= 18f && distDpad <= dpadZone) {
                    double deg = Math.toDegrees(Math.atan2(py - dpadCy, px - dpadCx));
                    if (deg >= -67.5 && deg <= 67.5) right.pressed = true;
                    if (deg >= 22.5 && deg <= 157.5) down.pressed = true;
                    if (deg >= 112.5 || deg <= -112.5) left.pressed = true;
                    if (deg >= -157.5 && deg <= -22.5) up.pressed = true;
                }

                for (int j = 4; j < buttons.size(); j++) {
                    HudButton b = buttons.get(j);
                    if (Math.hypot(px - b.x, py - b.y) <= b.radius * 1.25f) {
                        b.pressed = true;
                    }
                }
            }
        }

        int mask = 0xFFFF;
        for (HudButton b : buttons) {
            if (b.pressed) {
                mask &= ~(1 << b.bit);
            }
        }

        if (mask != lastMask) {
            lastMask = mask;
            if (listener != null) listener.onPadMaskChanged(mask);
        }
        invalidate();
        return true;
    }
}
