package com.jojo.ps1;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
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
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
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
            nativeLoadError = (t.getMessage() != null) ? t.getMessage() : "Gagal memuat engine native";
        }
    }

    private static final int REQ_IMPORT_ROM  = 1001;
    private static final int REQ_EXPORT_SAVE = 1002;
    private static final int REQ_IMPORT_SAVE = 1003;
    private static final int REQ_IMPORT_CHT  = 1004;

    private static final int[] FPS_VALUES = {30, 45, 60, 90, 120, 0};

    private static final int BTN_B      = 1 << 0;  // LK
    private static final int BTN_Y      = 1 << 1;  // LP
    private static final int BTN_SELECT = 1 << 2;
    private static final int BTN_START  = 1 << 3;
    private static final int BTN_UP     = 1 << 4;
    private static final int BTN_DOWN   = 1 << 5;
    private static final int BTN_LEFT   = 1 << 6;
    private static final int BTN_RIGHT  = 1 << 7;
    private static final int BTN_A      = 1 << 8;  // STAND
    private static final int BTN_X      = 1 << 9;  // MP
    private static final int BTN_L      = 1 << 10; // DASH
    private static final int BTN_R      = 1 << 11; // HP
    private static final int BTN_R2     = 1 << 13; // SUPER

    private native void nativeOnSurfaceCreated(Surface surface);
    private native void nativeOnSurfaceChanged(int width, int height);
    private native void nativeOnSurfaceDestroyed();
    private native String nativePrepareGameRom(String romPath, String saveDir);
    private native void nativeStartGameplay();
    private native void nativeStopGameplayToMenu();
    private native void nativeSetJoypadMask(int mask);
    private native String nativeConfigureDriver(int driverMode);
    private native String nativeGetDriverSummary();
    private native void nativeSetAspectRatio(int ratioIndex);
    private native void nativeSetTextureFilter(int filterIndex);
    private native void nativeSetFpsCap(int fpsCap);
    private native int nativeGetCurrentFps();
    private native void nativeSetPaused(boolean paused);
    private native void nativeConfirmExit();
    private native void nativeSaveGameState();
    private native void nativeSetCheatRegion(int regionIndex);
    private native String nativeGetCheatsJson();
    private native void nativeToggleCheat(int cheatId, boolean enabled);
    private native void nativeSetAllCheats(boolean enabled);
    private native boolean nativeImportChtFile(String chtPath);

    private SurfaceView surfaceView;
    private FrameLayout homeMenuView;
    private FrameLayout gameplayHudView;
    private FrameLayout settingsOverlay;

    private TextView homeSubtitle;
    private TextView homeGameInfo;
    private TextView saveStorageInfo;
    private TextView hudGameTitle;
    private Button btnImportRom;
    private LinearLayout cheatListContainer;

    private int dpadMask = 0;
    private int actionMask = 0;

    private boolean isInGame = false;
    private boolean isSettingsOpen = false;
    private boolean isExitDialogOpen = false;
    private boolean isBusyImporting = false;

    private File romDir;
    private File saveDir;
    private File activeRomFile;
    private File pendingExportSaveFile;

    private final ExecutorService ioExecutor = Executors.newSingleThreadExecutor();
    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private final Runnable fpsTicker = new Runnable() {
        @Override
        public void run() {
            if (nativeLoaded && isInGame && !isSettingsOpen && activeRomFile != null) {
                int fps = nativeGetCurrentFps();
                if (fps > 0) {
                    hudGameTitle.setText(activeRomFile.getName() + "  •  " + fps + " FPS");
                }
            }
            uiHandler.postDelayed(this, 600);
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        // Dukungan notch / punch-hole kamera untuk Android 9 (API 28) ke atas
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }

        romDir = new File(getFilesDir(), "roms");
        if (!romDir.exists()) romDir.mkdirs();

        saveDir = new File(getFilesDir(), "saves");
        if (!saveDir.exists()) saveDir.mkdirs();

        buildUI();
        enableImmersiveFullscreen();

        if (!nativeLoaded) {
            new AlertDialog.Builder(this)
                .setTitle("Error")
                .setMessage(nativeLoadError)
                .setPositiveButton("Tutup", (d, w) -> finish())
                .show();
            return;
        }

        restoreSavedPreferences();
        loadLastRomIntoMemory();
        refreshStorageInfo();
        showHomeMenu();
        uiHandler.postDelayed(fpsTicker, 600);
    }

    @Override
    protected void onResume() {
        super.onResume();
        enableImmersiveFullscreen();
        if (nativeLoaded && isInGame && !isSettingsOpen && !isExitDialogOpen) {
            nativeSetPaused(false);
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (nativeLoaded) {
            nativeSetPaused(true);
            nativeSaveGameState();
        }
        dpadMask = 0;
        actionMask = 0;
        syncJoypad();
    }

    @Override
    protected void onDestroy() {
        uiHandler.removeCallbacks(fpsTicker);
        ioExecutor.shutdownNow();
        super.onDestroy();
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() {
        handleBackAction();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK && event.getAction() == KeyEvent.ACTION_UP) {
            handleBackAction();
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    private void handleBackAction() {
        if (isSettingsOpen) {
            closeSettings();
        } else if (isInGame) {
            returnToHomeMenu();
        } else {
            showExitDialog();
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (nativeLoaded) {
            nativeOnSurfaceCreated(holder.getSurface());
            uiHandler.postDelayed(this::updateDriverSubtitle, 250);
        }
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (nativeLoaded) nativeOnSurfaceChanged(width, height);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (nativeLoaded) nativeOnSurfaceDestroyed();
    }

    private void buildUI() {
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.parseColor("#090C12"));

        surfaceView = new SurfaceView(this);
        surfaceView.getHolder().addCallback(this);
        root.addView(surfaceView, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT
        ));

        gameplayHudView = buildGameplayHud();
        gameplayHudView.setVisibility(View.GONE);
        root.addView(gameplayHudView, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT,
            FrameLayout.LayoutParams.MATCH_PARENT
        ));

        homeMenuView = buildHomeMenu();
        root.addView(homeMenuView, new FrameLayout.LayoutParams(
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

    // ========================================================================
    // LAYAR MENU UTAMA (RESPONSIF UNTUK SEMUA UKURAN LAYAR & ORIENTASI)
    // ========================================================================
    private FrameLayout buildHomeMenu() {
        FrameLayout container = new FrameLayout(this);
        container.setBackgroundColor(Color.parseColor("#0B0F17"));

        ScrollView scrollWrapper = new ScrollView(this);
        scrollWrapper.setFillViewport(true);

        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setGravity(Gravity.CENTER_VERTICAL);
        panel.setPadding(dp(24), dp(18), dp(24), dp(18));

        LinearLayout topRow = new LinearLayout(this);
        topRow.setOrientation(LinearLayout.HORIZONTAL);
        topRow.setGravity(Gravity.CENTER_VERTICAL);

        TextView brandTitle = new TextView(this);
        brandTitle.setText("JoJo PS1");
        brandTitle.setTextColor(Color.WHITE);
        brandTitle.setTextSize(22f);
        brandTitle.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        topRow.addView(brandTitle, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        Button btnHomeSettings = createMinimalButton("Setting", "#161E2E", "#2D3A52", Color.WHITE);
        btnHomeSettings.setOnClickListener(v -> openSettings());
        topRow.addView(btnHomeSettings, new LinearLayout.LayoutParams(dp(96), dp(38)));

        panel.addView(topRow);

        homeSubtitle = new TextView(this);
        homeSubtitle.setText("Pilih game dan atur penyimpanan sebelum bermain");
        homeSubtitle.setTextColor(Color.parseColor("#8B95A5"));
        homeSubtitle.setTextSize(12f);
        LinearLayout.LayoutParams lpSub = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
        );
        lpSub.topMargin = dp(2);
        lpSub.bottomMargin = dp(16);
        panel.addView(homeSubtitle, lpSub);

        boolean isLandscape = getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE;
        LinearLayout mainGrid = new LinearLayout(this);
        mainGrid.setOrientation(isLandscape ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        mainGrid.setBaselineAligned(false);

        // Kartu 1: Menu (Impor Game & Penyimpanan Save)
        LinearLayout menuCard = createCard("#121826", "#222E44");
        menuCard.setPadding(dp(18), dp(16), dp(18), dp(16));

        TextView menuCardTitle = new TextView(this);
        menuCardTitle.setText("Menu");
        menuCardTitle.setTextColor(Color.WHITE);
        menuCardTitle.setTextSize(15f);
        menuCardTitle.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        menuCard.addView(menuCardTitle);

        TextView menuCardDesc = new TextView(this);
        menuCardDesc.setText("Impor file game dan kelola save");
        menuCardDesc.setTextColor(Color.parseColor("#8B95A5"));
        menuCardDesc.setTextSize(12f);
        LinearLayout.LayoutParams lpMDesc = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
        );
        lpMDesc.topMargin = dp(2);
        lpMDesc.bottomMargin = dp(12);
        menuCard.addView(menuCardDesc, lpMDesc);

        btnImportRom = createMinimalButton("Impor Game", "#1A2438", "#32466B", Color.WHITE);
        btnImportRom.setOnClickListener(v -> {
            if (!isBusyImporting) openFilePicker(REQ_IMPORT_ROM);
        });
        menuCard.addView(btnImportRom, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(42)));

        saveStorageInfo = new TextView(this);
        saveStorageInfo.setText("Save: 0 file");
        saveStorageInfo.setTextColor(Color.parseColor("#9BA6B8"));
        saveStorageInfo.setTextSize(12f);
        LinearLayout.LayoutParams lpSaveInfo = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
        );
        lpSaveInfo.topMargin = dp(12);
        lpSaveInfo.bottomMargin = dp(8);
        menuCard.addView(saveStorageInfo, lpSaveInfo);

        LinearLayout saveActions = new LinearLayout(this);
        saveActions.setOrientation(LinearLayout.HORIZONTAL);

        Button btnSaveMgr = createMinimalButton("Atur Save", "#182133", "#2A3954", Color.WHITE);
        btnSaveMgr.setOnClickListener(v -> showSaveManagerDialog());
        saveActions.addView(btnSaveMgr, new LinearLayout.LayoutParams(0, dp(38), 1f));

        Button btnClearSave = createMinimalButton("Hapus Save", "#1B1620", "#3A2935", Color.parseColor("#FCA5A5"));
        btnClearSave.setOnClickListener(v -> confirmClearSaves());
        LinearLayout.LayoutParams lpClr = new LinearLayout.LayoutParams(0, dp(38), 1f);
        lpClr.leftMargin = dp(8);
        saveActions.addView(btnClearSave, lpClr);

        menuCard.addView(saveActions);

        LinearLayout.LayoutParams lpLeft = isLandscape
            ? new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            : new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        if (isLandscape) lpLeft.rightMargin = dp(10);
        else lpLeft.bottomMargin = dp(12);
        mainGrid.addView(menuCard, lpLeft);

        // Kartu 2: Play Game
        LinearLayout playCard = createCard("#121826", "#222E44");
        playCard.setPadding(dp(18), dp(16), dp(18), dp(16));

        TextView playCardTitle = new TextView(this);
        playCardTitle.setText("Play Game");
        playCardTitle.setTextColor(Color.WHITE);
        playCardTitle.setTextSize(15f);
        playCardTitle.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        playCard.addView(playCardTitle);

        homeGameInfo = new TextView(this);
        homeGameInfo.setText("Belum ada game diimpor");
        homeGameInfo.setTextColor(Color.parseColor("#9BA6B8"));
        homeGameInfo.setTextSize(12f);
        homeGameInfo.setMaxLines(2);
        LinearLayout.LayoutParams lpGInfo = new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        );
        lpGInfo.topMargin = dp(6);
        lpGInfo.bottomMargin = dp(20);
        playCard.addView(homeGameInfo, lpGInfo);

        Button btnPlayGame = createMinimalButton("Play Game", "#2563EB", "#3B82F6", Color.WHITE);
        btnPlayGame.setOnClickListener(v -> startGameFromMenu());
        playCard.addView(btnPlayGame, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(48)));

        LinearLayout.LayoutParams lpRight = isLandscape
            ? new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            : new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        if (isLandscape) lpRight.leftMargin = dp(10);
        mainGrid.addView(playCard, lpRight);

        panel.addView(mainGrid, new LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ));

        scrollWrapper.addView(panel);
        container.addView(scrollWrapper, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT
        ));
        return container;
    }

    // ========================================================================
    // HUD SAAT GAME BERJALAN (MEMILIKI TOMBOL SETTING & MENU)
    // ========================================================================
    private FrameLayout buildGameplayHud() {
        FrameLayout hud = new FrameLayout(this);

        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(dp(14), dp(8), dp(14), dp(8));

        hudGameTitle = new TextView(this);
        hudGameTitle.setText("JoJo PS1");
        hudGameTitle.setTextColor(Color.parseColor("#E2E8F0"));
        hudGameTitle.setTextSize(12f);
        hudGameTitle.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        hudGameTitle.setBackground(pill("#800F172A", "#33FFFFFF", 10));
        hudGameTitle.setPadding(dp(12), dp(6), dp(12), dp(6));
        topBar.addView(hudGameTitle, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        Button btnInGameSettings = createMinimalButton("Setting", "#801E293B", "#44FFFFFF", Color.WHITE);
        btnInGameSettings.setOnClickListener(v -> openSettings());
        LinearLayout.LayoutParams lpSet = new LinearLayout.LayoutParams(dp(84), dp(36));
        lpSet.leftMargin = dp(8);
        topBar.addView(btnInGameSettings, lpSet);

        Button btnBackMenu = createMinimalButton("Menu", "#801E293B", "#44FFFFFF", Color.WHITE);
        btnBackMenu.setOnClickListener(v -> returnToHomeMenu());
        LinearLayout.LayoutParams lpMenu = new LinearLayout.LayoutParams(dp(74), dp(36));
        lpMenu.leftMargin = dp(8);
        topBar.addView(btnBackMenu, lpMenu);

        hud.addView(topBar, new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP
        ));

        final int dpadSize = dp(152);
        View dpadPad = new View(this) {
            @Override
            public boolean onTouchEvent(MotionEvent event) {
                switch (event.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN:
                    case MotionEvent.ACTION_MOVE: {
                        float dx = event.getX() - getWidth() / 2f;
                        float dy = event.getY() - getHeight() / 2f;
                        float dz = getWidth() * 0.14f;
                        int m = 0;
                        if (dx < -dz) m |= BTN_LEFT;
                        if (dx > dz)  m |= BTN_RIGHT;
                        if (dy < -dz) m |= BTN_UP;
                        if (dy > dz)  m |= BTN_DOWN;
                        dpadMask = m;
                        syncJoypad();
                        break;
                    }
                    case MotionEvent.ACTION_UP:
                    case MotionEvent.ACTION_CANCEL:
                        dpadMask = 0;
                        syncJoypad();
                        break;
                }
                return true;
            }
        };
        dpadPad.setBackground(pill("#330F172A", "#44FFFFFF", 76));

        FrameLayout dpadBox = new FrameLayout(this);
        dpadBox.addView(dpadPad, new FrameLayout.LayoutParams(dpadSize, dpadSize));

        TextView dpadGlyph = new TextView(this);
        dpadGlyph.setText("▲\n◀  ●  ▶\n▼");
        dpadGlyph.setGravity(Gravity.CENTER);
        dpadGlyph.setTextColor(Color.parseColor("#77FFFFFF"));
        dpadGlyph.setTextSize(17f);
        dpadGlyph.setClickable(false);
        dpadBox.addView(dpadGlyph, new FrameLayout.LayoutParams(dpadSize, dpadSize));

        FrameLayout.LayoutParams lpDpad = new FrameLayout.LayoutParams(dpadSize, dpadSize, Gravity.BOTTOM | Gravity.START);
        lpDpad.leftMargin = dp(20);
        lpDpad.bottomMargin = dp(18);
        hud.addView(dpadBox, lpDpad);

        LinearLayout centerRow = new LinearLayout(this);
        centerRow.setOrientation(LinearLayout.HORIZONTAL);
        centerRow.addView(createPadButton("SELECT", BTN_SELECT, dp(70), dp(30), "#441E293B"));
        LinearLayout.LayoutParams lpSt = new LinearLayout.LayoutParams(dp(70), dp(30));
        lpSt.leftMargin = dp(10);
        centerRow.addView(createPadButton("START", BTN_START, dp(70), dp(30), "#441E293B"), lpSt);
        FrameLayout.LayoutParams lpCenter = new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL
        );
        lpCenter.bottomMargin = dp(14);
        hud.addView(centerRow, lpCenter);

        FrameLayout cluster = new FrameLayout(this);
        int bSize = dp(52);
        int gap = dp(60);

        addClusterBtn(cluster, "LP", BTN_Y, bSize, 0, dp(38), "#4D3B82F6");
        addClusterBtn(cluster, "MP", BTN_X, bSize, gap, dp(38), "#4D10B981");
        addClusterBtn(cluster, "HP", BTN_R, bSize, gap * 2, dp(38), "#4DEF4444");

        addClusterBtn(cluster, "LK", BTN_B, bSize, 0, dp(38) + gap, "#4D6366F1");
        addClusterBtn(cluster, "STAND", BTN_A, bSize, gap, dp(38) + gap, "#5CF59E0B");
        addClusterBtn(cluster, "DASH", BTN_L, bSize, gap * 2, dp(38) + gap, "#4D8B5CF6");

        TextView superBtn = createPadButton("SUPER", BTN_R2, dp(74), dp(32), "#5CDC2626");
        FrameLayout.LayoutParams lpSup = new FrameLayout.LayoutParams(dp(74), dp(32));
        lpSup.leftMargin = gap + dp(16);
        lpSup.topMargin = 0;
        cluster.addView(superBtn, lpSup);

        FrameLayout.LayoutParams lpCluster = new FrameLayout.LayoutParams(
            gap * 3, gap * 2 + dp(38), Gravity.BOTTOM | Gravity.END
        );
        lpCluster.rightMargin = dp(16);
        lpCluster.bottomMargin = dp(14);
        hud.addView(cluster, lpCluster);

        return hud;
    }

    private void addClusterBtn(FrameLayout c, String text, int bit, int size, int x, int y, String bgHex) {
        TextView btn = createPadButton(text, bit, size, size, bgHex);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(size, size);
        lp.leftMargin = x;
        lp.topMargin = y;
        c.addView(btn, lp);
    }

    private TextView createPadButton(String text, final int bit, int w, int h, String bgHex) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setGravity(Gravity.CENTER);
        tv.setTextColor(Color.WHITE);
        tv.setTextSize(text.length() > 4 ? 10f : 12f);
        tv.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        tv.setBackground(pill(bgHex, "#55FFFFFF", h / 2));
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
        if (nativeLoaded) nativeSetJoypadMask(dpadMask | actionMask);
    }

    // ========================================================================
    // MENU SETTING (VULKAN 1.0 - TERBARU, OPENGL ES TERBARU, FPS 30 - UNLIMITED)
    // ========================================================================
    private FrameLayout buildSettingsOverlay() {
        FrameLayout backdrop = new FrameLayout(this);
        backdrop.setBackgroundColor(Color.parseColor("#C8070A10"));
        backdrop.setClickable(true);

        LinearLayout sheet = createCard("#121826", "#27354F");
        sheet.setPadding(dp(20), dp(14), dp(20), dp(14));

        LinearLayout top = new LinearLayout(this);
        top.setOrientation(LinearLayout.HORIZONTAL);
        top.setGravity(Gravity.CENTER_VERTICAL);

        TextView heading = new TextView(this);
        heading.setText("Setting");
        heading.setTextColor(Color.WHITE);
        heading.setTextSize(17f);
        heading.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        top.addView(heading, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

        Button btnClose = createMinimalButton("Tutup", "#2563EB", "#3B82F6", Color.WHITE);
        btnClose.setOnClickListener(v -> closeSettings());
        top.addView(btnClose, new LinearLayout.LayoutParams(dp(86), dp(36)));
        sheet.addView(top);

        ScrollView scroll = new ScrollView(this);
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding(0, dp(8), 0, dp(8));

        // 1. FPS (30 FPS - Unlimited)
        body.addView(label("FPS"));
        Spinner fpsSpinner = makeSpinner(Arrays.asList(
            "30 FPS",
            "45 FPS",
            "60 FPS",
            "90 FPS",
            "120 FPS",
            "Unlimited"
        ));
        fpsSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                int cap = FPS_VALUES[pos];
                savePrefInt("fps_pos", pos);
                if (nativeLoaded) nativeSetFpsCap(cap);
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        body.addView(fpsSpinner);

        // 2. Driver (Auto, OpenGL ES Terbaru, Vulkan 1.0 - Terbaru)
        body.addView(label("Driver"));
        Spinner driverSpinner = makeSpinner(Arrays.asList(
            "Auto",
            "OpenGL ES",
            "Vulkan (1.0 - Terbaru)"
        ));
        driverSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            boolean initialized = false;
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                savePrefInt("driver_pos", pos);
                if (nativeLoaded) {
                    String msg = nativeConfigureDriver(pos);
                    updateDriverSubtitle();
                    if (initialized) {
                        Toast.makeText(MainActivity.this, msg, Toast.LENGTH_SHORT).show();
                    }
                }
                initialized = true;
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        body.addView(driverSpinner);

        // 3. Aspect Ratio
        body.addView(label("Aspect Ratio"));
        Spinner ratioSpinner = makeSpinner(Arrays.asList(
            "4:3",
            "16:9",
            "16:10",
            "18:9",
            "19.5:9",
            "20:9",
            "21:9",
            "1:1",
            "Pixel Perfect",
            "Penuh"
        ));
        ratioSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                savePrefInt("ratio_pos", pos);
                if (nativeLoaded) nativeSetAspectRatio(pos);
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        body.addView(ratioSpinner);

        // 4. Tekstur
        body.addView(label("Tekstur"));
        Spinner filterSpinner = makeSpinner(Arrays.asList(
            "Nearest",
            "Bilinear",
            "Sharp Bilinear",
            "xBRZ 2x",
            "xBRZ 4x",
            "CRT",
            "LCD",
            "3D 2x"
        ));
        filterSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                savePrefInt("filter_pos", pos);
                if (nativeLoaded) nativeSetTextureFilter(pos);
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        body.addView(filterSpinner);

        // 5. Cheat
        body.addView(label("Cheat"));
        LinearLayout cheatBar = new LinearLayout(this);
        cheatBar.setOrientation(LinearLayout.HORIZONTAL);
        cheatBar.setGravity(Gravity.CENTER_VERTICAL);

        Spinner regionSpinner = makeSpinner(Arrays.asList("USA", "JPN", "PAL"));
        regionSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            boolean first = true;
            @Override
            public void onItemSelected(AdapterView<?> p, View v, int pos, long id) {
                if (first) { first = false; return; }
                if (nativeLoaded) {
                    nativeSetCheatRegion(pos);
                    refreshCheatList();
                }
            }
            @Override
            public void onNothingSelected(AdapterView<?> p) {}
        });
        cheatBar.addView(regionSpinner, new LinearLayout.LayoutParams(0, dp(40), 0.9f));

        Button btnAllOn = createMinimalButton("Aktifkan", "#182236", "#2E4063", Color.WHITE);
        btnAllOn.setOnClickListener(v -> {
            if (nativeLoaded) { nativeSetAllCheats(true); refreshCheatList(); }
        });
        LinearLayout.LayoutParams lpOn = new LinearLayout.LayoutParams(0, dp(38), 1f);
        lpOn.leftMargin = dp(6);
        cheatBar.addView(btnAllOn, lpOn);

        Button btnAllOff = createMinimalButton("Matikan", "#182236", "#2E4063", Color.WHITE);
        btnAllOff.setOnClickListener(v -> {
            if (nativeLoaded) { nativeSetAllCheats(false); refreshCheatList(); }
        });
        LinearLayout.LayoutParams lpOff = new LinearLayout.LayoutParams(0, dp(38), 1f);
        lpOff.leftMargin = dp(6);
        cheatBar.addView(btnAllOff, lpOff);

        Button btnAddCht = createMinimalButton(".CHT", "#182236", "#2E4063", Color.WHITE);
        btnAddCht.setOnClickListener(v -> openFilePicker(REQ_IMPORT_CHT));
        LinearLayout.LayoutParams lpCht = new LinearLayout.LayoutParams(0, dp(38), 0.7f);
        lpCht.leftMargin = dp(6);
        cheatBar.addView(btnAddCht, lpCht);

        body.addView(cheatBar);

        cheatListContainer = new LinearLayout(this);
        cheatListContainer.setOrientation(LinearLayout.VERTICAL);
        cheatListContainer.setPadding(0, dp(8), 0, dp(4));
        body.addView(cheatListContainer);

        scroll.addView(body);
        sheet.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));

        FrameLayout.LayoutParams lpSheet = new FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT
        );
        lpSheet.setMargins(dp(20), dp(14), dp(20), dp(14));
        backdrop.addView(sheet, lpSheet);

        SharedPreferences prefs = getSharedPreferences("jojo_prefs", MODE_PRIVATE);
        fpsSpinner.setSelection(prefs.getInt("fps_pos", 2));
        driverSpinner.setSelection(prefs.getInt("driver_pos", 0));
        ratioSpinner.setSelection(prefs.getInt("ratio_pos", 0));
        filterSpinner.setSelection(prefs.getInt("filter_pos", 0));

        return backdrop;
    }

    // ========================================================================
    // ALUR MENU, PLAY GAME, SAVE MANAGER & SETTING
    // ========================================================================
    private void showHomeMenu() {
        isInGame = false;
        isSettingsOpen = false;
        settingsOverlay.setVisibility(View.GONE);
        gameplayHudView.setVisibility(View.GONE);
        homeMenuView.setVisibility(View.VISIBLE);
        if (nativeLoaded) nativeStopGameplayToMenu();
        updateGameLabels();
        refreshStorageInfo();
        updateDriverSubtitle();
    }

    private void updateDriverSubtitle() {
        if (!nativeLoaded || homeSubtitle == null) return;
        String drv = nativeGetDriverSummary();
        if (drv != null && !drv.isEmpty()) {
            homeSubtitle.setText("Driver: " + drv);
        }
    }

    private void startGameFromMenu() {
        if (isBusyImporting) {
            Toast.makeText(this, "Tunggu proses impor selesai", Toast.LENGTH_SHORT).show();
            return;
        }
        if (activeRomFile == null || !activeRomFile.exists()) {
            Toast.makeText(this, "Impor game terlebih dahulu di Menu", Toast.LENGTH_SHORT).show();
            return;
        }
        isInGame = true;
        isSettingsOpen = false;
        settingsOverlay.setVisibility(View.GONE);
        homeMenuView.setVisibility(View.GONE);
        gameplayHudView.setVisibility(View.VISIBLE);
        updateGameLabels();
        if (nativeLoaded) nativeStartGameplay();
        enableImmersiveFullscreen();
    }

    private void returnToHomeMenu() {
        dpadMask = 0;
        actionMask = 0;
        syncJoypad();
        showHomeMenu();
    }

    private void openSettings() {
        isSettingsOpen = true;
        if (nativeLoaded) {
            nativeSetPaused(true);
            refreshCheatList();
        }
        settingsOverlay.setVisibility(View.VISIBLE);
    }

    private void closeSettings() {
        isSettingsOpen = false;
        settingsOverlay.setVisibility(View.GONE);
        if (nativeLoaded && isInGame && !isExitDialogOpen) {
            nativeSetPaused(false);
        }
        enableImmersiveFullscreen();
    }

    private void showExitDialog() {
        if (isExitDialogOpen) return;
        isExitDialogOpen = true;
        if (nativeLoaded) nativeSetPaused(true);

        new AlertDialog.Builder(this)
            .setTitle("Keluar")
            .setMessage("Keluar dari aplikasi?")
            .setCancelable(false)
            .setPositiveButton("Keluar", (d, w) -> {
                isExitDialogOpen = false;
                if (nativeLoaded) nativeConfirmExit();
                finish();
            })
            .setNegativeButton("Batal", (d, w) -> {
                isExitDialogOpen = false;
                d.dismiss();
                if (nativeLoaded && isInGame && !isSettingsOpen) nativeSetPaused(false);
                enableImmersiveFullscreen();
            })
            .show();
    }

    private void restoreSavedPreferences() {
        if (!nativeLoaded) return;
        SharedPreferences prefs = getSharedPreferences("jojo_prefs", MODE_PRIVATE);
        int fpsPos = prefs.getInt("fps_pos", 2);
        int driverPos = prefs.getInt("driver_pos", 0);
        int ratioPos = prefs.getInt("ratio_pos", 0);
        int filterPos = prefs.getInt("filter_pos", 0);

        nativeSetFpsCap(FPS_VALUES[Math.max(0, Math.min(fpsPos, FPS_VALUES.length - 1))]);
        nativeConfigureDriver(driverPos);
        nativeSetAspectRatio(ratioPos);
        nativeSetTextureFilter(filterPos);
    }

    private void savePrefInt(String key, int val) {
        getSharedPreferences("jojo_prefs", MODE_PRIVATE).edit().putInt(key, val).apply();
    }

    private void loadLastRomIntoMemory() {
        String lastPath = getSharedPreferences("jojo_prefs", MODE_PRIVATE).getString("last_rom", null);
        if (lastPath != null && !lastPath.isEmpty()) {
            File f = new File(lastPath);
            if (f.exists() && f.length() > 0) {
                prepareRomFile(f, false);
            }
        }
        updateGameLabels();
    }

    private void prepareRomFile(File romFile, boolean showToast) {
        if (!nativeLoaded) return;
        String res = nativePrepareGameRom(romFile.getAbsolutePath(), saveDir.getAbsolutePath());
        if ("OK".equals(res)) {
            activeRomFile = romFile;
            getSharedPreferences("jojo_prefs", MODE_PRIVATE)
                .edit().putString("last_rom", romFile.getAbsolutePath()).apply();
            if (showToast) {
                Toast.makeText(this, "Game siap: " + romFile.getName(), Toast.LENGTH_SHORT).show();
            }
        } else if (showToast) {
            Toast.makeText(this, res, Toast.LENGTH_SHORT).show();
        }
        updateGameLabels();
    }

    private void updateGameLabels() {
        if (activeRomFile != null && activeRomFile.exists()) {
            homeGameInfo.setText(activeRomFile.getName());
            hudGameTitle.setText(activeRomFile.getName());
        } else {
            homeGameInfo.setText("Belum ada game diimpor");
            hudGameTitle.setText("JoJo PS1");
        }
    }

    private void refreshStorageInfo() {
        File[] files = saveDir.listFiles();
        int count = 0;
        long totalBytes = 0;
        if (files != null) {
            for (File f : files) {
                if (f.isFile()) {
                    count++;
                    totalBytes += f.length();
                }
            }
        }
        float kb = totalBytes / 1024f;
        saveStorageInfo.setText(String.format(Locale.US, "Save: %d file (%.1f KB)", count, kb));
    }

    @SuppressWarnings("deprecation")
    private void showSaveManagerDialog() {
        File[] rawFiles = saveDir.listFiles();
        final List<File> saveFiles = new ArrayList<>();
        StringBuilder sb = new StringBuilder();
        if (rawFiles != null) {
            for (File f : rawFiles) {
                if (f.isFile()) {
                    saveFiles.add(f);
                    sb.append("• ").append(f.getName())
                      .append(" (").append(Math.max(1L, f.length() / 1024L)).append(" KB)\n");
                }
            }
        }
        if (saveFiles.isEmpty()) {
            sb.append("Belum ada file save tersimpan.");
        }

        AlertDialog.Builder b = new AlertDialog.Builder(this)
            .setTitle("Penyimpanan Save")
            .setMessage(sb.toString())
            .setNeutralButton("Impor Save", (d, w) -> openFilePicker(REQ_IMPORT_SAVE))
            .setNegativeButton("Tutup", null);

        if (!saveFiles.isEmpty()) {
            b.setPositiveButton("Cadangkan Save", (d, w) -> {
                if (saveFiles.size() == 1) {
                    launchCreateSaveDocument(saveFiles.get(0));
                } else {
                    String[] names = new String[saveFiles.size()];
                    for (int i = 0; i < saveFiles.size(); i++) names[i] = saveFiles.get(i).getName();
                    new AlertDialog.Builder(this)
                        .setTitle("Pilih File Save")
                        .setItems(names, (d2, idx) -> launchCreateSaveDocument(saveFiles.get(idx)))
                        .show();
                }
            });
        }
        b.show();
    }

    @SuppressWarnings("deprecation")
    private void launchCreateSaveDocument(File targetSave) {
        pendingExportSaveFile = targetSave;
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("application/octet-stream");
        intent.putExtra(Intent.EXTRA_TITLE, targetSave.getName());
        startActivityForResult(intent, REQ_EXPORT_SAVE);
    }

    private void confirmClearSaves() {
        new AlertDialog.Builder(this)
            .setTitle("Hapus Save")
            .setMessage("Hapus semua data save tersimpan?")
            .setPositiveButton("Hapus", (d, w) -> {
                File[] files = saveDir.listFiles();
                if (files != null) {
                    for (File f : files) {
                        if (f.isFile()) f.delete();
                    }
                }
                refreshStorageInfo();
                Toast.makeText(this, "Data save dihapus", Toast.LENGTH_SHORT).show();
            })
            .setNegativeButton("Batal", null)
            .show();
    }

    private void refreshCheatList() {
        cheatListContainer.removeAllViews();
        if (!nativeLoaded) return;

        try {
            JSONArray arr = new JSONArray(nativeGetCheatsJson());
            for (int i = 0; i < arr.length(); i++) {
                JSONObject item = arr.getJSONObject(i);
                final int id = item.getInt("id");
                String name = item.getString("name");
                String code = item.getString("code");
                boolean enabled = item.getBoolean("enabled");

                LinearLayout row = new LinearLayout(this);
                row.setOrientation(LinearLayout.HORIZONTAL);
                row.setGravity(Gravity.CENTER_VERTICAL);
                row.setBackground(pill("#182133", "#26344F", 10));
                row.setPadding(dp(12), dp(8), dp(12), dp(8));

                LinearLayout.LayoutParams lpRow = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
                );
                lpRow.bottomMargin = dp(6);

                LinearLayout textCol = new LinearLayout(this);
                textCol.setOrientation(LinearLayout.VERTICAL);

                TextView tvName = new TextView(this);
                tvName.setText(name);
                tvName.setTextColor(Color.WHITE);
                tvName.setTextSize(13f);
                tvName.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));

                TextView tvCode = new TextView(this);
                tvCode.setText(code);
                tvCode.setTextColor(Color.parseColor("#8B95A5"));
                tvCode.setTextSize(11f);

                textCol.addView(tvName);
                textCol.addView(tvCode);
                row.addView(textCol, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f));

                Switch sw = new Switch(this);
                sw.setChecked(enabled);
                sw.setOnCheckedChangeListener((CompoundButton b, boolean checked) ->
                    nativeToggleCheat(id, checked)
                );
                row.addView(sw);
                cheatListContainer.addView(row, lpRow);
            }
        } catch (Exception ignored) {}
    }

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
        final Uri uri = data.getData();
        final String name = queryFileName(uri);

        if (requestCode == REQ_IMPORT_ROM) {
            isBusyImporting = true;
            btnImportRom.setText("Mengimpor...");
            homeGameInfo.setText("Menyalin " + name + "...");
            ioExecutor.execute(() -> {
                final File imported = importRom(uri, name);
                uiHandler.post(() -> {
                    isBusyImporting = false;
                    btnImportRom.setText("Impor Game");
                    if (imported != null) {
                        prepareRomFile(imported, true);
                    } else {
                        updateGameLabels();
                        Toast.makeText(this, "Gagal mengimpor game", Toast.LENGTH_SHORT).show();
                    }
                });
            });
        } else if (requestCode == REQ_IMPORT_SAVE) {
            ioExecutor.execute(() -> {
                File dest = new File(saveDir, name);
                final boolean ok = copyStream(uri, dest);
                uiHandler.post(() -> {
                    if (ok) {
                        refreshStorageInfo();
                        Toast.makeText(this, "Save dipulihkan", Toast.LENGTH_SHORT).show();
                    }
                });
            });
        } else if (requestCode == REQ_EXPORT_SAVE && pendingExportSaveFile != null) {
            final File src = pendingExportSaveFile;
            pendingExportSaveFile = null;
            ioExecutor.execute(() -> {
                final boolean ok = copyFileToUri(src, uri);
                uiHandler.post(() -> {
                    if (ok) Toast.makeText(this, "Save dicadangkan", Toast.LENGTH_SHORT).show();
                });
            });
        } else if (requestCode == REQ_IMPORT_CHT) {
            ioExecutor.execute(() -> {
                File dest = new File(saveDir, name);
                final boolean copied = copyStream(uri, dest);
                uiHandler.post(() -> {
                    if (copied && nativeLoaded && nativeImportChtFile(dest.getAbsolutePath())) {
                        refreshCheatList();
                        Toast.makeText(this, "Cheat ditambahkan", Toast.LENGTH_SHORT).show();
                    }
                });
            });
        }
    }

    private File importRom(Uri uri, String fileName) {
        if (fileName.toLowerCase(Locale.ROOT).endsWith(".zip")) {
            File mainRom = null;
            try (InputStream in = getContentResolver().openInputStream(uri);
                 ZipInputStream zis = new ZipInputStream(in)) {
                ZipEntry entry;
                byte[] buf = new byte[65536];
                while ((entry = zis.getNextEntry()) != null) {
                    if (!entry.isDirectory()) {
                        String entryName = new File(entry.getName()).getName();
                        File out = new File(romDir, entryName);
                        try (FileOutputStream fos = new FileOutputStream(out)) {
                            int n;
                            while ((n = zis.read(buf)) > 0) fos.write(buf, 0, n);
                        }
                        String low = entryName.toLowerCase(Locale.ROOT);
                        if (low.endsWith(".cue") || low.endsWith(".chd") || low.endsWith(".pbp") ||
                            (mainRom == null && (low.endsWith(".bin") || low.endsWith(".iso") || low.endsWith(".img")))) {
                            mainRom = out;
                        }
                    }
                    zis.closeEntry();
                }
            } catch (Exception e) {
                return null;
            }
            return mainRom;
        } else {
            File dest = new File(romDir, fileName);
            return copyStream(uri, dest) ? dest : null;
        }
    }

    private boolean copyStream(Uri uri, File dest) {
        try (InputStream in = getContentResolver().openInputStream(uri);
             OutputStream out = new FileOutputStream(dest)) {
            if (in == null) return false;
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            return dest.exists() && dest.length() > 0;
        } catch (Exception e) {
            return false;
        }
    }

    private boolean copyFileToUri(File src, Uri destUri) {
        try (InputStream in = new FileInputStream(src);
             OutputStream out = getContentResolver().openOutputStream(destUri)) {
            if (out == null) return false;
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    private String queryFileName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, null, null, null, null)) {
            if (c != null) {
                int idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0 && c.moveToFirst()) return c.getString(idx);
            }
        } catch (Exception ignored) {}
        return "game_" + System.currentTimeMillis() + ".bin";
    }

    private LinearLayout createCard(String fillHex, String strokeHex) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(pill(fillHex, strokeHex, 14));
        return card;
    }

    private TextView label(String text) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextColor(Color.parseColor("#9BA6B8"));
        tv.setTextSize(12f);
        tv.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        tv.setPadding(0, dp(10), 0, dp(4));
        return tv;
    }

    private Button createMinimalButton(String text, String fillHex, String strokeHex, int textColor) {
        Button btn = new Button(this);
        btn.setText(text);
        btn.setTextColor(textColor);
        btn.setTextSize(12f);
        btn.setAllCaps(false);
        btn.setTypeface(Typeface.create("sans-serif-medium", Typeface.BOLD));
        btn.setBackground(pill(fillHex, strokeHex, 10));
        btn.setPadding(dp(12), dp(4), dp(12), dp(4));
        return btn;
    }

    private Spinner makeSpinner(List<String> items) {
        Spinner sp = new Spinner(this);
        sp.setBackground(pill("#182133", "#2A3954", 10));
        ArrayAdapter<String> ad = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, items) {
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
                v.setBackgroundColor(Color.parseColor("#121826"));
                v.setTextSize(13f);
                v.setPadding(dp(14), dp(12), dp(14), dp(12));
                return v;
            }
        };
        sp.setAdapter(ad);
        return sp;
    }

    private GradientDrawable pill(String fillHex, String strokeHex, int radiusDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setShape(GradientDrawable.RECTANGLE);
        gd.setCornerRadius(dp(radiusDp));
        gd.setColor(Color.parseColor(fillHex));
        gd.setStroke(dp(1), Color.parseColor(strokeHex));
        return gd;
    }

    private int dp(int v) {
        return (int) (v * getResources().getDisplayMetrics().density);
    }

    @SuppressWarnings("deprecation")
    private void enableImmersiveFullscreen() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController ctrl = getWindow().getInsetsController();
            if (ctrl != null) {
                ctrl.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                ctrl.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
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
