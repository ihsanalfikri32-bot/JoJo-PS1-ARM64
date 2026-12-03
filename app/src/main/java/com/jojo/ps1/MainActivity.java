package com.jojo.ps1;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

public class MainActivity extends Activity implements SurfaceHolder.Callback {

    private static boolean nativeLoaded = false;
    private static String nativeLoadError = "";

    static {
        try {
            System.loadLibrary("native-lib");
            nativeLoaded = true;
        } catch (Throwable t) {
            nativeLoaded = false;
            nativeLoadError = (t.getMessage() != null) ? t.getMessage() : "Gagal memuat native-lib.so";
        }
    }

    private static final int REQ_IMPORT_ROM  = 1001;
    private static final int REQ_IMPORT_BIOS = 1002;
    private static final int REQ_IMPORT_CORE = 1003;
    private static final int REQ_IMPORT_CHT  = 1004;

    // Bitmask standar Libretro Joypad
    private static final int BTN_B      = 1 << 0;  // Cross (LK)
    private static final int BTN_Y      = 1 << 1;  // Square (LP)
    private static final int BTN_SELECT = 1 << 2;
    private static final int BTN_START  = 1 << 3;
    private static final int BTN_UP     = 1 << 4;
    private static final int BTN_DOWN   = 1 << 5;
    private static final int BTN_LEFT   = 1 << 6;
    private static final int BTN_RIGHT  = 1 << 7;
    private static final int BTN_A      = 1 << 8;  // Circle (STAND)
    private static final int BTN_X      = 1 << 9;  // Triangle (MP)
    private static final int BTN_L      = 1 << 10; // L1 (DASH)
    private static final int BTN_R      = 1 << 11; // R1 (HP)
    private static final int BTN_L2     = 1 << 12; // L2
    private static final int BTN_R2     = 1 << 13; // R2 (SUPER)

    // Native JNI Methods
    private native void nativeOnSurfaceCreated(Surface surface);
    private native void nativeOnSurfaceChanged(int width, int height);
    private native void nativeOnSurfaceDestroyed();
    private native String nativeStartCoreAndRom(String corePath, String romPath, String systemDir, String saveDir);
    private native void nativeSetJoypadMask(int mask);
    private native String nativeSwitchVideoDriver(int driverIndex);
    private native void nativeSetAspectRatio(int ratioIndex);
    private native void nativeSetTextureFilter(int filterIndex);
    private native void nativeOpenSettings();
    private native void nativeCloseSettings();
    private native void nativeRequestExitGame();
    private native void nativeCancelExit();
    private native void nativeConfirmExit();
    private native void nativeSaveMemoryCard();
    private native void nativeSetCheatRegion(int regionIndex);
    private native String nativeGetCheatsJson();
    private native void nativeToggleCheat(int cheatId, boolean enabled);
    private native void nativeSetAllCheats(boolean enabled);
    private native boolean nativeImportChtFile(String chtPath);

    private SurfaceView surfaceView;
    private TextView statusLabel;
    private FrameLayout settingsOverlay;
    private LinearLayout cheatListContainer;

    private int dpadMask = 0;
    private int actionMask = 0;
    private boolean isSettingsOpen = false;
    private boolean isExitDialogOpen = false;

    private File romDir;
    private File systemDir;
    private File saveDir;
    private File coreDir;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        romDir = new File(getFilesDir(), "roms");
        if (!romDir.exists()) romDir.mkdirs();

        systemDir = new File(getFilesDir(), "system");
        if (!systemDir.exists()) systemDir.mkdirs();

        saveDir = new File(getFilesDir(), "saves");
        if (!saveDir.exists()) saveDir.mkdirs();

        coreDir = new File(getFilesDir(), "cores");
        if (!coreDir.exists()) coreDir.mkdirs();

        buildUserInterface();
        enableImmersiveFullscreen();

        if (!nativeLoaded) {
            new AlertDialog.Builder(this)
                .setTitle("Error Engine Native")
                .setMessage("Library C++ gagal dimuat: " + nativeLoadError)
                .setPositiveButton("Tutup", (dialog, which) -> finish())
                .show();
            return;
        }

        autoBootIfReady();
    }

    @Override
    protected void onResume() {
        super.onResume();
        enableImmersiveFullscreen();
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (nativeLoaded) {
            nativeSaveMemoryCard();
        }
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        if (isSettingsOpen) {
            closeSettingsOverlay();
        } else {
            showExitConfirmationDialog();
        }
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK && event.getAction() == KeyEvent.ACTION_UP) {
            if (isSettingsOpen) {
                closeSettingsOverlay();
            } else {
                showExitConfirmationDialog();
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    // ========================================================================
    // SURFACE LIFECYCLE
    // ========================================================================
    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (nativeLoaded) {
            nativeOnSurfaceCreated(holder.getSurface());
        }
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (nativeLoaded) {
            nativeOnSurfaceChanged(width, height);
        }
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (nativeLoaded) {
            nativeOnSurfaceDestroyed();
        }
    }

    // ========================================================================
    // UI HUD TRANSPARAN + SETTINGS + CHEAT MENU
    // ========================================================================
    private void buildUserInterface() {
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);

        surfaceView = new SurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        root.addView(surfaceView, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT
        ));

        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(dp(12), dp(8), dp(12), dp(8));

        statusLabel = new TextView(this);
        statusLabel.setText("JoJo PS1 ARM64 • Buka Settings untuk Impor ROM");
        statusLabel.setTextColor(Color.parseColor("#E5E7EB"));
        statusLabel.setTextSize(12f);
        statusLabel.setTypeface(Typeface.DEFAULT_BOLD);
        statusLabel.setPadding(dp(12), dp(6), dp(12), dp(6));
        statusLabel.setBackground(pillDrawable("#66111827", "#44FFFFFF", 14));
        topBar.addView(statusLabel, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        Button btnSettings = new Button(this);
        btnSettings.setText("⚙ SETTINGS");
        btnSettings.setTextColor(Color.WHITE);
        btnSettings.setTextSize(12f);
        btnSettings.setAllCaps(false);
        btnSettings.setBackground(pillDrawable("#991E293B", "#77FACC15", 14));
        btnSettings.setPadding(dp(14), dp(4), dp(14), dp(4));
        btnSettings.setOnClickListener(v -> openSettingsOverlay());
        LinearLayout.LayoutParams lpSet = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(38));
        lpSet.leftMargin = dp(8);
        topBar.addView(btnSettings, lpSet);

        Button btnExit = new Button(this);
        btnExit.setText("✕ KELUAR");
        btnExit.setTextColor(Color.WHITE);
        btnExit.setTextSize(12f);
        btnExit.setAllCaps(false);
        btnExit.setBackground(pillDrawable("#997F1D1D", "#88F87171", 14));
        btnExit.setPadding(dp(14), dp(4), dp(14), dp(4));
        btnExit.setOnClickListener(v -> showExitConfirmationDialog());
        LinearLayout.LayoutParams lpExit = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, dp(38));
        lpExit.leftMargin = dp(8);
        topBar.addView(btnExit, lpExit);

        root.addView(topBar, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.WRAP_CONTENT,
            Gravity.TOP
        ));

        FrameLayout hudLayer = new FrameLayout(this);
        setupTouchControls(hudLayer);
        root.addView(hudLayer, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT
        ));

        settingsOverlay = buildSettingsOverlay();
        settingsOverlay.setVisibility(View.GONE);
        root.addView(settingsOverlay, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT
        ));

        setContentView(root);
    }

    private void setupTouchControls(FrameLayout parent) {
        final int dpadSize = dp(156);
        View dpadPad = new View(this) {
            @Override
            public boolean onTouchEvent(MotionEvent event) {
                switch (event.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN:
                    case MotionEvent.ACTION_MOVE: {
                        float cx = getWidth() / 2f;
                        float cy = getHeight() / 2f;
                        float dx = event.getX() - cx;
                        float dy = event.getY() - cy;
                        float deadzone = getWidth() * 0.14f;
                        int mask = 0;
                        if (dx < -deadzone) mask |= BTN_LEFT;
                        if (dx > deadzone)  mask |= BTN_RIGHT;
                        if (dy < -deadzone) mask |= BTN_UP;
                        if (dy > deadzone)  mask |= BTN_DOWN;
                        dpadMask = mask;
                        syncJoypad();
                        break;
                    }
                    case MotionEvent.ACTION_UP:
                    case MotionEvent.ACTION_CANCEL: {
                        dpadMask = 0;
                        syncJoypad();
                        break;
                    }
                }
                return true;
            }
        };
        dpadPad.setBackground(pillDrawable("#330F172A", "#55FFFFFF", 78));

        FrameLayout dpadContainer = new FrameLayout(this);
        dpadContainer.addView(dpadPad, new FrameLayout.LayoutParams(dpadSize, dpadSize));

        TextView dpadCross = new TextView(this);
        dpadCross.setText("▲\n◀   ●   ▶\n▼");
        dpadCross.setGravity(Gravity.CENTER);
        dpadCross.setTextColor(Color.parseColor("#88FFFFFF"));
        dpadCross.setTextSize(18f);
        dpadCross.setClickable(false);
        dpadContainer.addView(dpadCross, new FrameLayout.LayoutParams(dpadSize, dpadSize));

        FrameLayout.LayoutParams lpDpad = new FrameLayout.LayoutParams(dpadSize, dpadSize, Gravity.BOTTOM | Gravity.START);
        lpDpad.leftMargin = dp(22);
        lpDpad.bottomMargin = dp(22);
        parent.addView(dpadContainer, lpDpad);

        // Tombol START & SELECT di tengah bawah
        LinearLayout centerRow = new LinearLayout(this);
        centerRow.setOrientation(LinearLayout.HORIZONTAL);
        centerRow.setGravity(Gravity.CENTER);
        centerRow.addView(createActionPill("SELECT", BTN_SELECT, dp(72), dp(32), "#441E293B"));

        LinearLayout.LayoutParams lpStart = new LinearLayout.LayoutParams(dp(72), dp(32));
        lpStart.leftMargin = dp(12);
        centerRow.addView(createActionPill("START", BTN_START, dp(72), dp(32), "#441E293B"), lpStart);

        FrameLayout.LayoutParams lpCenter = new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.WRAP_CONTENT,
            FrameLayout.LayoutParams.WRAP_CONTENT,
            Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL
        );
        lpCenter.bottomMargin = dp(14);
        parent.addView(centerRow, lpCenter);

        // Cluster Tombol Fighting JoJo PS1 (LP, MP, HP, STAND, LK, DASH, SUPER)
        FrameLayout btnCluster = new FrameLayout(this);
        int bSize = dp(54);
        int gap = dp(62);

        addClusterButton(btnCluster, "LP", BTN_Y, bSize, 0, 0, "#553B82F6");
        addClusterButton(btnCluster, "MP", BTN_X, bSize, gap, 0, "#5510B981");
        addClusterButton(btnCluster, "HP", BTN_R, bSize, gap * 2, 0, "#55EF4444");

        addClusterButton(btnCluster, "LK", BTN_B, bSize, 0, gap, "#556366F1");
        addClusterButton(btnCluster, "STAND", BTN_A, bSize, gap, gap, "#66F59E0B");
        addClusterButton(btnCluster, "DASH", BTN_L, bSize, gap * 2, gap, "#558B5CF6");

        TextView btnSuper = createActionPill("SUPER", BTN_R2, dp(76), dp(34), "#66DC2626");
        FrameLayout.LayoutParams lpSuper = new FrameLayout.LayoutParams(dp(76), dp(34));
        lpSuper.leftMargin = gap + dp(18);
        lpSuper.topMargin = 0;
        btnCluster.addView(btnSuper, lpSuper);

        for (int i = 0; i < btnCluster.getChildCount() - 1; i++) {
            View child = btnCluster.getChildAt(i);
            FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) child.getLayoutParams();
            lp.topMargin += dp(40);
            child.setLayoutParams(lp);
        }

        FrameLayout.LayoutParams lpCluster = new FrameLayout.LayoutParams(gap * 3, gap * 2 + dp(40), Gravity.BOTTOM | Gravity.END);
        lpCluster.rightMargin = dp(18);
        lpCluster.bottomMargin = dp(16);
        parent.addView(btnCluster, lpCluster);
    }

    private void addClusterButton(FrameLayout container, String label, int bit, int size, int x, int y, String colorHex) {
        TextView btn = createActionPill(label, bit, size, size, colorHex);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(size, size);
        lp.leftMargin = x;
        lp.topMargin = y;
        container.addView(btn, lp);
    }

    private TextView createActionPill(String label, final int bit, int w, int h, String colorHex) {
        TextView tv = new TextView(this);
        tv.setText(label);
        tv.setGravity(Gravity.CENTER);
        tv.setTextColor(Color.WHITE);
        tv.setTextSize(label.length() > 4 ? 10f : 12f);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setBackground(pillDrawable(colorHex, "#66FFFFFF", h / 2));
        tv.setOnTouchListener((v, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                case MotionEvent.ACTION_POINTER_DOWN:
                    actionMask |= bit;
                    v.setAlpha(0.6f);
                    syncJoypad();
                    break;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_POINTER_UP:
                case MotionEvent.ACTION_CANCEL:
                    actionMask &= ~bit;
                    v.setAlpha(1.0f);
                    syncJoypad();
                    break;
            }
            return true;
        });
        return tv;
    }

    private void syncJoypad() {
        if (nativeLoaded) {
            nativeSetJoypadMask(dpadMask | actionMask);
        }
    }

    // ========================================================================
    // OVERLAY SETTINGS (AUTO-PAUSE SAAT DIBUKA)
    // ========================================================================
    private FrameLayout buildSettingsOverlay() {
        FrameLayout backdrop = new FrameLayout(this);
        backdrop.setBackgroundColor(Color.parseColor("#CC090D16"));
        backdrop.setClickable(true);

        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(pillDrawable("#F2111827", "#66FACC15", 18));
        card.setPadding(dp(18), dp(14), dp(18), dp(14));

        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);

        TextView title = new TextView(this);
        title.setText("⚙ PENGATURAN GAME (GAME DI-PAUSE)");
        title.setTextColor(Color.parseColor("#FACC15"));
        title.setTextSize(15f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        header.addView(title, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        Button btnResume = new Button(this);
        btnResume.setText("▶ LANJUTKAN MAIN");
        btnResume.setTextColor(Color.BLACK);
        btnResume.setTextSize(12f);
        btnResume.setTypeface(Typeface.DEFAULT_BOLD);
        btnResume.setAllCaps(false);
        btnResume.setBackground(pillDrawable("#FACC15", "#FEF08A", 12));
        btnResume.setPadding(dp(14), dp(4), dp(14), dp(4));
        btnResume.setOnClickListener(v -> closeSettingsOverlay());
        header.addView(btnResume);
        card.addView(header);

        ScrollView scroll = new ScrollView(this);
        LinearLayout content = new LinearLayout(this);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(0, dp(10), 0, dp(10));

        // --- Bagian 1: File ROM, BIOS & Core ---
        content.addView(sectionHeader("1. FILE GAME & CORE PS1 ARM64"));
        LinearLayout fileRow = new LinearLayout(this);
        fileRow.setOrientation(LinearLayout.HORIZONTAL);

        fileRow.addView(makeMenuButton("📂 Impor ROM (.chd/.cue/.zip)", () -> openFilePicker(REQ_IMPORT_ROM)),
            new LinearLayout.LayoutParams(0, dp(42), 1f));

        LinearLayout.LayoutParams lpBios = new LinearLayout.LayoutParams(0, dp(42), 1f);
        lpBios.leftMargin = dp(8);
        fileRow.addView(makeMenuButton("💾 Impor BIOS (Opsional)", () -> openFilePicker(REQ_IMPORT_BIOS)), lpBios);

        LinearLayout.LayoutParams lpCore = new LinearLayout.LayoutParams(0, dp(42), 1f);
        lpCore.leftMargin = dp(8);
        fileRow.addView(makeMenuButton("🧩 Impor Core (.so)", () -> openFilePicker(REQ_IMPORT_CORE)), lpCore);
        content.addView(fileRow);

        // --- Bagian 2: Driver Video, Aspect Ratio & Texture Filter ---
        content.addView(sectionHeader("2. GRAFIS, DRIVER & ASPECT RATIO"));

        content.addView(fieldLabel("Driver Video:"));
        Spinner driverSpinner = makeStyledSpinner(Arrays.asList(
            "OpenGL ES 3.0 (Rekomendasi Stabil Mali-G52)",
            "Vulkan 1.1 (Auto-Fallback Aman)"
        ));
        driverSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            boolean first = true;
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                if (first) { first = false; return; }
                if (nativeLoaded) {
                    String msg = nativeSwitchVideoDriver(pos);
                    Toast.makeText(MainActivity.this, msg, Toast.LENGTH_SHORT).show();
                }
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        content.addView(driverSpinner);

        content.addView(fieldLabel("Variasi Aspect Ratio (Perubahan Langsung Terlihat):"));
        Spinner ratioSpinner = makeStyledSpinner(Arrays.asList(
            "4:3 (Original PS1)",
            "16:9 (Widescreen)",
            "16:10",
            "18:9 (2:1)",
            "19.5:9",
            "20:9 (Full Screen Redmi 14C)",
            "21:9 (Ultrawide)",
            "1:1 (Square Arcade)",
            "Pixel Perfect (Integer Scale)",
            "Stretch to Fit (Penuh Tanpa Border)"
        ));
        ratioSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                if (nativeLoaded) nativeSetAspectRatio(pos);
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        content.addView(ratioSpinner);

        content.addView(fieldLabel("Variasi Tekstur & Filter Shader:"));
        Spinner textureSpinner = makeStyledSpinner(Arrays.asList(
            "Nearest (Sharp Pixel Original)",
            "Bilinear (Smooth)",
            "Sharp Bilinear (Anti-Shimmer)",
            "xBRZ 2x (HD Sprite Smoothing)",
            "xBRZ 4x (Ultra HD Sprite)",
            "CRT Scanlines (Arcade 90-an)",
            "LCD Grid (Handheld)",
            "Enhanced 3D 2x + Speed Hack"
        ));
        textureSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                if (nativeLoaded) nativeSetTextureFilter(pos);
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        content.addView(textureSpinner);

        // --- Bagian 3: Cheat Lengkap JoJo's Bizarre Adventure PS1 ---
        content.addView(sectionHeader("3. CHEATS JOJO'S BIZARRE ADVENTURE PS1"));

        LinearLayout cheatActionRow = new LinearLayout(this);
        cheatActionRow.setOrientation(LinearLayout.HORIZONTAL);
        cheatActionRow.setGravity(Gravity.CENTER_VERTICAL);

        Spinner regionSpinner = makeStyledSpinner(Arrays.asList(
            "Region: USA (SLUS-01060)",
            "Region: JPN (SLPS-02236)",
            "Region: PAL (SLES-02631)"
        ));
        regionSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            boolean first = true;
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                if (first) { first = false; return; }
                if (nativeLoaded) {
                    nativeSetCheatRegion(pos);
                    refreshCheatListUI();
                }
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        cheatActionRow.addView(regionSpinner, new LinearLayout.LayoutParams(0, dp(42), 1.3f));

        LinearLayout.LayoutParams lpAllOn = new LinearLayout.LayoutParams(0, dp(40), 0.9f);
        lpAllOn.leftMargin = dp(6);
        cheatActionRow.addView(makeMenuButton("Aktifkan Semua", () -> {
            if (nativeLoaded) {
                nativeSetAllCheats(true);
                refreshCheatListUI();
            }
        }), lpAllOn);

        LinearLayout.LayoutParams lpAllOff = new LinearLayout.LayoutParams(0, dp(40), 0.9f);
        lpAllOff.leftMargin = dp(6);
        cheatActionRow.addView(makeMenuButton("Matikan Semua", () -> {
            if (nativeLoaded) {
                nativeSetAllCheats(false);
                refreshCheatListUI();
            }
        }), lpAllOff);

        LinearLayout.LayoutParams lpCht = new LinearLayout.LayoutParams(0, dp(40), 0.8f);
        lpCht.leftMargin = dp(6);
        cheatActionRow.addView(makeMenuButton("+ .CHT", () -> openFilePicker(REQ_IMPORT_CHT)), lpCht);

        content.addView(cheatActionRow);

        cheatListContainer = new LinearLayout(this);
        cheatListContainer.setOrientation(LinearLayout.VERTICAL);
        cheatListContainer.setPadding(0, dp(8), 0, dp(8));
        content.addView(cheatListContainer);

        scroll.addView(content);
        card.addView(scroll, new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            0,
            1f
        ));

        FrameLayout.LayoutParams lpCard = new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT
        );
        lpCard.setMargins(dp(24), dp(14), dp(24), dp(14));
        backdrop.addView(card, lpCard);
        return backdrop;
    }

    private void openSettingsOverlay() {
        isSettingsOpen = true;
        if (nativeLoaded) {
            nativeOpenSettings();
            refreshCheatListUI();
        }
        settingsOverlay.setVisibility(View.VISIBLE);
    }

    private void closeSettingsOverlay() {
        isSettingsOpen = false;
        settingsOverlay.setVisibility(View.GONE);
        if (nativeLoaded) {
            nativeCloseSettings();
        }
        enableImmersiveFullscreen();
    }

    private void showExitConfirmationDialog() {
        if (isExitDialogOpen) return;
        isExitDialogOpen = true;
        if (nativeLoaded) {
            nativeRequestExitGame();
        }

        new AlertDialog.Builder(this)
            .setTitle("Konfirmasi Keluar")
            .setMessage("Apakah Anda yakin ingin keluar?")
            .setCancelable(false)
            .setPositiveButton("Ya, Keluar", (dialog, which) -> {
                isExitDialogOpen = false;
                if (nativeLoaded) {
                    nativeConfirmExit();
                }
                finish();
            })
            .setNegativeButton("Batal", (dialog, which) -> {
                isExitDialogOpen = false;
                dialog.dismiss();
                if (nativeLoaded && !isSettingsOpen) {
                    nativeCancelExit();
                }
                enableImmersiveFullscreen();
            })
            .show();
    }

    private void refreshCheatListUI() {
        cheatListContainer.removeAllViews();
        if (!nativeLoaded) return;

        try {
            JSONArray jsonArr = new JSONArray(nativeGetCheatsJson());
            for (int i = 0; i < jsonArr.length(); i++) {
                JSONObject obj = jsonArr.getJSONObject(i);
                final int id = obj.getInt("id");
                String name = obj.getString("name");
                String cat = obj.getString("category");
                String code = obj.getString("code");
                boolean enabled = obj.getBoolean("enabled");

                LinearLayout row = new LinearLayout(this);
                row.setOrientation(LinearLayout.HORIZONTAL);
                row.setGravity(Gravity.CENTER_VERTICAL);
                row.setBackground(pillDrawable("#881F2937", "#33FFFFFF", 10));
                row.setPadding(dp(12), dp(8), dp(12), dp(8));

                LinearLayout.LayoutParams lpRow = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                );
                lpRow.bottomMargin = dp(6);

                LinearLayout infoCol = new LinearLayout(this);
                infoCol.setOrientation(LinearLayout.VERTICAL);

                TextView tvName = new TextView(this);
                tvName.setText("[" + cat + "] " + name);
                tvName.setTextColor(Color.WHITE);
                tvName.setTextSize(13f);
                tvName.setTypeface(Typeface.DEFAULT_BOLD);

                TextView tvCode = new TextView(this);
                tvCode.setText("Kode: " + code);
                tvCode.setTextColor(Color.parseColor("#9CA3AF"));
                tvCode.setTextSize(11f);

                infoCol.addView(tvName);
                infoCol.addView(tvCode);
                row.addView(infoCol, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

                Switch sw = new Switch(this);
                sw.setChecked(enabled);
                sw.setOnCheckedChangeListener((CompoundButton buttonView, boolean isChecked) ->
                    nativeToggleCheat(id, isChecked)
                );
                row.addView(sw);
                cheatListContainer.addView(row, lpRow);
            }
        } catch (Exception e) {
            TextView errTv = new TextView(this);
            errTv.setText("Gagal memuat daftar cheat: " + e.getMessage());
            errTv.setTextColor(Color.RED);
            cheatListContainer.addView(errTv);
        }
    }

    // ========================================================================
    // IMPOR ROM (.CHD/.CUE/.BIN/.PBP/.ZIP), BIOS, CORE & .CHT
    // ========================================================================
    @SuppressWarnings("deprecation")
    private void openFilePicker(int reqCode) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, reqCode);
    }

    @Override
    @SuppressWarnings("deprecation")
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        String fileName = queryFileName(uri);

        switch (requestCode) {
            case REQ_IMPORT_ROM: {
                File importedRom = importRomFile(uri, fileName);
                if (importedRom != null) {
                    getSharedPreferences("jojops1_prefs", MODE_PRIVATE)
                        .edit().putString("last_rom", importedRom.getAbsolutePath()).apply();
                    bootRom(importedRom);
                } else {
                    Toast.makeText(this, "Gagal mengimpor file ROM.", Toast.LENGTH_LONG).show();
                }
                break;
            }
            case REQ_IMPORT_BIOS: {
                File dest = new File(systemDir, fileName);
                if (copyUriToFile(uri, dest)) {
                    Toast.makeText(this, "BIOS tersimpan: " + dest.getName(), Toast.LENGTH_SHORT).show();
                }
                break;
            }
            case REQ_IMPORT_CORE: {
                File dest = new File(coreDir, fileName);
                if (copyUriToFile(uri, dest)) {
                    getSharedPreferences("jojops1_prefs", MODE_PRIVATE)
                        .edit().putString("custom_core", dest.getAbsolutePath()).apply();
                    Toast.makeText(this, "Core PS1 tersimpan: " + dest.getName(), Toast.LENGTH_SHORT).show();
                    autoBootIfReady();
                }
                break;
            }
            case REQ_IMPORT_CHT: {
                File dest = new File(saveDir, fileName);
                if (copyUriToFile(uri, dest) && nativeLoaded) {
                    if (nativeImportChtFile(dest.getAbsolutePath())) {
                        refreshCheatListUI();
                        Toast.makeText(this, "Cheat .CHT berhasil ditambahkan!", Toast.LENGTH_SHORT).show();
                    }
                }
                break;
            }
        }
    }

    private void autoBootIfReady() {
        SharedPreferences prefs = getSharedPreferences("jojops1_prefs", MODE_PRIVATE);
        String lastRomPath = prefs.getString("last_rom", null);
        if (lastRomPath != null && !lastRomPath.isEmpty() && new File(lastRomPath).exists()) {
            bootRom(new File(lastRomPath));
        }
    }

    private String findAvailableCorePath() {
        SharedPreferences prefs = getSharedPreferences("jojops1_prefs", MODE_PRIVATE);
        String customCore = prefs.getString("custom_core", null);
        if (customCore != null && !customCore.isEmpty() && new File(customCore).exists()) {
            return customCore;
        }

        List<String> candidates = Arrays.asList(
            "libpcsx_rearmed_libretro_android.so",
            "libswanstation_libretro_android.so",
            "libmednafen_psx_libretro_android.so"
        );
        File nativeDir = new File(getApplicationInfo().nativeLibraryDir);
        for (String name : candidates) {
            File bundled = new File(nativeDir, name);
            if (bundled.exists()) return bundled.getAbsolutePath();
            File local = new File(coreDir, name);
            if (local.exists()) return local.getAbsolutePath();
        }
        return "";
    }

    private void bootRom(File romFile) {
        if (!nativeLoaded) return;
        String corePath = findAvailableCorePath();
        if (corePath.isEmpty()) {
            statusLabel.setText("ROM siap (" + romFile.getName() + ") • Impor Core .so di Settings");
            Toast.makeText(this, "Silakan impor file core PS1 ARM64 (.so) di Settings.", Toast.LENGTH_LONG).show();
            return;
        }

        String res = nativeStartCoreAndRom(
            corePath,
            romFile.getAbsolutePath(),
            systemDir.getAbsolutePath(),
            saveDir.getAbsolutePath()
        );
        if ("OK".equals(res)) {
            statusLabel.setText("JoJo PS1 • " + romFile.getName());
            if (isSettingsOpen) closeSettingsOverlay();
        } else {
            statusLabel.setText(res);
            Toast.makeText(this, res, Toast.LENGTH_LONG).show();
        }
    }

    private File importRomFile(Uri uri, String fileName) {
        if (fileName.toLowerCase(Locale.ROOT).endsWith(".zip")) {
            File mainGameFile = null;
            try (InputStream input = getContentResolver().openInputStream(uri);
                 ZipInputStream zis = new ZipInputStream(input)) {
                ZipEntry entry;
                byte[] buffer = new byte[8192];
                while ((entry = zis.getNextEntry()) != null) {
                    if (!entry.isDirectory()) {
                        String outName = new File(entry.getName()).getName();
                        File outFile = new File(romDir, outName);
                        try (FileOutputStream fos = new FileOutputStream(outFile)) {
                            int len;
                            while ((len = zis.read(buffer)) > 0) {
                                fos.write(buffer, 0, len);
                            }
                        }
                        String low = outName.toLowerCase(Locale.ROOT);
                        if (low.endsWith(".cue") || low.endsWith(".chd") || low.endsWith(".pbp") ||
                            (mainGameFile == null && (low.endsWith(".bin") || low.endsWith(".iso")))) {
                            mainGameFile = outFile;
                        }
                    }
                    zis.closeEntry();
                }
            } catch (Exception e) {
                return null;
            }
            return mainGameFile;
        } else {
            File dest = new File(romDir, fileName);
            return copyUriToFile(uri, dest) ? dest : null;
        }
    }

    private boolean copyUriToFile(Uri uri, File dest) {
        try (InputStream input = getContentResolver().openInputStream(uri);
             OutputStream output = new FileOutputStream(dest)) {
            if (input == null) return false;
            byte[] buf = new byte[8192];
            int len;
            while ((len = input.read(buf)) > 0) {
                output.write(buf, 0, len);
            }
            return dest.exists() && dest.length() > 0;
        } catch (Exception e) {
            return false;
        }
    }

    private String queryFileName(Uri uri) {
        try (Cursor cursor = getContentResolver().query(uri, null, null, null, null)) {
            if (cursor != null) {
                int idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0 && cursor.moveToFirst()) {
                    return cursor.getString(idx);
                }
            }
        } catch (Exception ignored) {}
        return "game_" + System.currentTimeMillis() + ".bin";
    }

    // ========================================================================
    // HELPER UI & FULLSCREEN
    // ========================================================================
    private TextView sectionHeader(String text) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(Color.parseColor("#38BDF8"));
        tv.setTextSize(13f);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setPadding(0, dp(12), 0, dp(6));
        return tv;
    }

    private TextView fieldLabel(String text) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(Color.parseColor("#D1D5DB"));
        tv.setTextSize(12f);
        tv.setPadding(0, dp(6), 0, dp(4));
        return tv;
    }

    private Button makeMenuButton(String label, Runnable onClick) {
        Button btn = new Button(this);
        btn.setText(label);
        btn.setTextColor(Color.WHITE);
        btn.setTextSize(11f);
        btn.setAllCaps(false);
        btn.setBackground(pillDrawable("#1E293B", "#5538BDF8", 10));
        btn.setOnClickListener(v -> onClick.run());
        return btn;
    }

    private Spinner makeStyledSpinner(List<String> items) {
        Spinner spinner = new Spinner(this);
        spinner.setBackground(pillDrawable("#1E293B", "#55FFFFFF", 10));
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(
            this,
            android.R.layout.simple_spinner_item,
            items
        ) {
            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                TextView v = (TextView) super.getView(position, convertView, parent);
                v.setTextColor(Color.WHITE);
                v.setTextSize(12f);
                v.setPadding(dp(12), dp(8), dp(12), dp(8));
                return v;
            }

            @Override
            public View getDropDownView(int position, View convertView, ViewGroup parent) {
                TextView v = (TextView) super.getDropDownView(position, convertView, parent);
                v.setTextColor(Color.WHITE);
                v.setBackgroundColor(Color.parseColor("#111827"));
                v.setTextSize(13f);
                v.setPadding(dp(14), dp(12), dp(14), dp(12));
                return v;
            }
        };
        spinner.setAdapter(adapter);
        return spinner;
    }

    private GradientDrawable pillDrawable(String fillHex, String strokeHex, int radiusDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setShape(GradientDrawable.RECTANGLE);
        gd.setCornerRadius(dp(radiusDp));
        gd.setColor(Color.parseColor(fillHex));
        gd.setStroke(dp(1), Color.parseColor(strokeHex));
        return gd;
    }

    private int dp(int value) {
        return (int) (value * getResources().getDisplayMetrics().density);
    }

    @SuppressWarnings("deprecation")
    private void enableImmersiveFullscreen() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                controller.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_FULLSCREEN
            );
        }
    }
}
