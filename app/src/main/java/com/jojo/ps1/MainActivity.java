package com.jojo.ps1;

import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.net.Uri;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import androidx.activity.OnBackPressedCallback;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;
import java.io.File;
import java.util.Locale;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public class MainActivity extends AppCompatActivity {
    static {
        System.loadLibrary("jojo_ps1");
    }

    private static final int REQ_IMPORT_ROM = 2001;
    private static final int DRIVER_VULKAN = 0;
    private static final int DRIVER_GLES3 = 1;

    private SharedPreferences prefs;
    private TextView tvStatus;
    private TextView tvFps;
    private Button btnPlay;
    private File saveBaseDir;

    private FrameLayout gameContainer;
    private GLSurfaceView glView;
    private Thread vkThread;
    private volatile boolean vkLoopRunning = false;
    private boolean inGameScreen = false;
    private int currentSessionDriver = DRIVER_VULKAN;

    private final Handler uiHandler = new Handler(Looper.getMainLooper());
    private final Runnable fpsUpdater = new Runnable() {
        @Override
        public void run() {
            if (inGameScreen && tvFps != null) {
                if (prefs.getBoolean("show_fps", true)) {
                    tvFps.setVisibility(View.VISIBLE);
                    String tag = (currentSessionDriver == DRIVER_VULKAN) ? "VK" : "GLES3";
                    tvFps.setText(String.format(Locale.US, "%s • %.1f FPS", tag, nativeGetFps()));
                } else {
                    tvFps.setVisibility(View.GONE);
                }
                uiHandler.postDelayed(this, 400);
            }
        }
    };

    public native String nativeLoadAndStart(String romPath, String saveDir);
    public native void nativeSetVideoConfig(int filterMode, boolean crtScanline, int aspectMode);
    public native float nativeGetFps();
    public native void nativeUpdatePad(int mask);

    public native void nativeOnSurfaceCreated();
    public native void nativeOnSurfaceChanged(int width, int height);
    public native void nativeOnDrawFrame();

    public native boolean nativeVkOnSurfaceCreated(Surface surface);
    public native void nativeVkOnSurfaceChanged(int width, int height);
    public native void nativeVkRenderFrame();
    public native void nativeVkOnSurfaceDestroyed();

    public native boolean nativeSaveState();
    public native boolean nativeLoadState();
    public native void nativeFlushSaves();
    public native void nativeStop();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        enableFullScreen();
        prefs = getSharedPreferences("jojo_launcher", MODE_PRIVATE);
        applySavedVideoConfig();

        getOnBackPressedDispatcher().addCallback(this, new OnBackPressedCallback(true) {
            @Override
            public void handleOnBackPressed() {
                if (inGameScreen) {
                    exitGameToLauncher();
                } else {
                    finish();
                }
            }
        });

        buildLauncherUI();
        checkAndInitStorage();
    }

    private void applySavedVideoConfig() {
        int filter = prefs.getInt("filter_mode", 0);
        boolean scanline = prefs.getBoolean("crt_scanline", false);
        int aspect = prefs.getInt("aspect_mode", 0);
        nativeSetVideoConfig(filter, scanline, aspect);
    }

    private void exitGameToLauncher() {
        uiHandler.removeCallbacks(fpsUpdater);
        stopVulkanThread();
        if (glView != null) {
            glView.onPause();
            glView = null;
        }
        nativeStop();
        inGameScreen = false;
        tvFps = null;
        gameContainer = null;
        buildLauncherUI();
        updateLauncherStatus();
    }

    @SuppressWarnings("deprecation")
    private void enableFullScreen() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
        );
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) enableFullScreen();
    }

    private void checkAndInitStorage() {
        if (!SaveStorageManager.hasStoragePermission(this)) {
            if (tvStatus != null) {
                tvStatus.setText("Status: Membutuhkan izin akses file perangkat untuk membuat folder save otomatis...");
            }
            SaveStorageManager.requestStoragePermission(this);
        } else {
            try {
                saveBaseDir = SaveStorageManager.initSaveDirectories();
                updateLauncherStatus();
            } catch (Exception e) {
                if (tvStatus != null) {
                    tvStatus.setText("Error folder save: " + e.getMessage());
                }
            }
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, @NonNull String[] permissions, @NonNull int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == SaveStorageManager.REQ_STORAGE_PERMISSION) {
            checkAndInitStorage();
        }
    }

    private void buildLauncherUI() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setGravity(Gravity.CENTER);
        root.setBackgroundColor(Color.parseColor("#0D0F18"));
        root.setPadding(48, 24, 48, 24);

        TextView title = new TextView(this);
        title.setText("JOJO'S BIZARRE ADVENTURE PS1 — ARM64 DYNAREC");
        title.setTextColor(Color.parseColor("#00E5FF"));
        title.setTextSize(20f);
        title.setGravity(Gravity.CENTER);
        root.addView(title);

        tvStatus = new TextView(this);
        tvStatus.setTextColor(Color.LTGRAY);
        tvStatus.setTextSize(13f);
        tvStatus.setGravity(Gravity.CENTER);
        tvStatus.setPadding(0, 12, 0, 20);
        root.addView(tvStatus);

        Button btnImport = new Button(this);
        btnImport.setText("1. IMPORT GAME JOJO PS1 (.CHD / .BIN / .PBP / .ZIP)");
        btnImport.setOnClickListener(v -> openRomPicker());
        root.addView(btnImport);

        btnPlay = new Button(this);
        btnPlay.setText("2. MAINKAN JOJO PS1");
        btnPlay.setEnabled(false);
        btnPlay.setOnClickListener(v -> startGameScreen());
        root.addView(btnPlay);

        Button btnSettings = new Button(this);
        btnSettings.setText("3. PENGATURAN VIDEO & TAMPILAN (VULKAN / GLES3)");
        btnSettings.setOnClickListener(v -> showVideoSettingsDialog(false));
        root.addView(btnSettings);

        setContentView(root);
    }

    private void updateLauncherStatus() {
        if (tvStatus == null || btnPlay == null) return;
        String savedRom = prefs.getString("rom_path", null);
        boolean romExists = savedRom != null && new File(savedRom).exists();
        String savePathText = (saveBaseDir != null) ? saveBaseDir.getAbsolutePath() + "/saves/" : "-";
        String biosName = SaveStorageManager.getDetectedBiosName(saveBaseDir);
        String biosStatus = (biosName != null)
                ? "BIOS Aktif: " + biosName
                : "BIOS: HLE Bawaan (Taruh scph1001.bin di /JoJoPS1/bios/)";

        int drv = prefs.getInt("video_driver", DRIVER_VULKAN);
        String drvName = (drv == DRIVER_VULKAN) ? "Vulkan (Hardware)" : "OpenGL ES 3.0";
        String filterName = (prefs.getInt("filter_mode", 0) == 1) ? "Bilinear" : "Nearest Pixel";
        String aspectName = (prefs.getInt("aspect_mode", 0) == 1) ? "16:9 Full" : "4:3 PS1";
        String crtName = prefs.getBoolean("crt_scanline", false) ? "CRT ON" : "CRT OFF";

        String videoLine = "Video: " + drvName + " | " + filterName + " | " + aspectName + " | " + crtName;

        if (romExists) {
            tvStatus.setText("Folder Save: " + savePathText + "\n" + biosStatus + "\n" + videoLine
                    + "\nROM Terpasang: " + new File(savedRom).getName());
            btnPlay.setEnabled(true);
        } else {
            tvStatus.setText("Folder Save: " + savePathText + "\n" + biosStatus + "\n" + videoLine
                    + "\nBelum ada ROM di-import.");
            btnPlay.setEnabled(false);
        }
    }

    private void showVideoSettingsDialog(boolean inGame) {
        ScrollView scroll = new ScrollView(this);
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(40, 24, 40, 24);

        TextView lblDrv = new TextView(this);
        lblDrv.setText("Driver Grafis (GPU Backend):");
        lblDrv.setTextSize(14f);
        box.addView(lblDrv);

        RadioGroup rgDriver = new RadioGroup(this);
        RadioButton rbVk = new RadioButton(this);
        rbVk.setText("Vulkan 1.0 Hardware (Otomatis fallback ke GLES3 jika tidak didukung)");
        rbVk.setId(View.generateViewId());
        RadioButton rbGl = new RadioButton(this);
        rbGl.setText("OpenGL ES 3.0 (Kompatibilitas Maksimal GPU Mali)");
        rbGl.setId(View.generateViewId());
        rgDriver.addView(rbVk);
        rgDriver.addView(rbGl);
        int savedDrv = prefs.getInt("video_driver", DRIVER_VULKAN);
        rgDriver.check(savedDrv == DRIVER_VULKAN ? rbVk.getId() : rbGl.getId());
        box.addView(rgDriver);

        TextView lblFilter = new TextView(this);
        lblFilter.setText("\nFilter Tekstur Layar:");
        lblFilter.setTextSize(14f);
        box.addView(lblFilter);

        RadioGroup rgFilter = new RadioGroup(this);
        RadioButton rbNear = new RadioButton(this);
        rbNear.setText("Nearest Neighbor (Pixel Tajam Klasik PS1)");
        rbNear.setId(View.generateViewId());
        RadioButton rbLin = new RadioButton(this);
        rbLin.setText("Bilinear Filtering (Halus / Anti-Bergerigi)");
        rbLin.setId(View.generateViewId());
        rgFilter.addView(rbNear);
        rgFilter.addView(rbLin);
        int savedFilter = prefs.getInt("filter_mode", 0);
        rgFilter.check(savedFilter == 1 ? rbLin.getId() : rbNear.getId());
        box.addView(rgFilter);

        TextView lblAspect = new TextView(this);
        lblAspect.setText("\nRasio Aspek Layar:");
        lblAspect.setTextSize(14f);
        box.addView(lblAspect);

        RadioGroup rgAspect = new RadioGroup(this);
        RadioButton rb43 = new RadioButton(this);
        rb43.setText("4:3 Proporsi Asli PS1 (Pillarbox Hitam)");
        rb43.setId(View.generateViewId());
        RadioButton rb169 = new RadioButton(this);
        rb169.setText("16:9 Layar Penuh (Full Widescreen)");
        rb169.setId(View.generateViewId());
        rgAspect.addView(rb43);
        rgAspect.addView(rb169);
        int savedAspect = prefs.getInt("aspect_mode", 0);
        rgAspect.check(savedAspect == 1 ? rb169.getId() : rb43.getId());
        box.addView(rgAspect);

        CheckBox cbCrt = new CheckBox(this);
        cbCrt.setText("Aktifkan Efek CRT Scanline Retro");
        cbCrt.setChecked(prefs.getBoolean("crt_scanline", false));
        box.addView(cbCrt);

        CheckBox cbFps = new CheckBox(this);
        cbFps.setText("Tampilkan Penghitung FPS Real-time");
        cbFps.setChecked(prefs.getBoolean("show_fps", true));
        box.addView(cbFps);

        scroll.addView(box);

        new AlertDialog.Builder(this)
                .setTitle("Pengaturan Video & Tampilan")
                .setView(scroll)
                .setPositiveButton("SIMPAN", (d, w) -> {
                    int newDrv = (rgDriver.getCheckedRadioButtonId() == rbVk.getId()) ? DRIVER_VULKAN : DRIVER_GLES3;
                    int newFilter = (rgFilter.getCheckedRadioButtonId() == rbLin.getId()) ? 1 : 0;
                    int newAspect = (rgAspect.getCheckedRadioButtonId() == rb169.getId()) ? 1 : 0;
                    boolean newCrt = cbCrt.isChecked();
                    boolean newFps = cbFps.isChecked();

                    prefs.edit()
                            .putInt("video_driver", newDrv)
                            .putInt("filter_mode", newFilter)
                            .putInt("aspect_mode", newAspect)
                            .putBoolean("crt_scanline", newCrt)
                            .putBoolean("show_fps", newFps)
                            .apply();

                    applySavedVideoConfig();
                    if (!inGame) {
                        updateLauncherStatus();
                    } else if (newDrv != currentSessionDriver) {
                        Toast.makeText(this, "Driver diubah. Tekan Back lalu Mainkan lagi untuk menerapkan.", Toast.LENGTH_LONG).show();
                    }
                    enableFullScreen();
                })
                .setNegativeButton("BATAL", (d, w) -> enableFullScreen())
                .show();
    }

    private void openRomPicker() {
        if (!SaveStorageManager.hasStoragePermission(this)) {
            SaveStorageManager.requestStoragePermission(this);
            return;
        }
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        startActivityForResult(intent, REQ_IMPORT_ROM);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, @Nullable Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == SaveStorageManager.REQ_STORAGE_PERMISSION) {
            checkAndInitStorage();
        } else if (requestCode == REQ_IMPORT_ROM && resultCode == RESULT_OK && data != null && data.getData() != null) {
            Uri uri = data.getData();
            if (tvStatus != null) {
                tvStatus.setText("Sedang meng-import file game ke penyimpanan aplikasi...");
            }
            new Thread(() -> {
                try {
                    File imported = GameImporter.importRom(this, uri);
                    prefs.edit().putString("rom_path", imported.getAbsolutePath()).apply();
                    runOnUiThread(this::updateLauncherStatus);
                } catch (Exception e) {
                    runOnUiThread(() -> {
                        if (tvStatus != null) {
                            tvStatus.setText("Gagal import: " + e.getMessage());
                        }
                    });
                }
            }).start();
        }
    }

    private void startGameScreen() {
        String romPath = prefs.getString("rom_path", null);
        if (romPath == null || saveBaseDir == null) return;

        applySavedVideoConfig();
        String result = nativeLoadAndStart(romPath, saveBaseDir.getAbsolutePath());
        if (!"OK".equals(result)) {
            Toast.makeText(this, result, Toast.LENGTH_LONG).show();
            return;
        }

        inGameScreen = true;
        currentSessionDriver = prefs.getInt("video_driver", DRIVER_VULKAN);

        gameContainer = new FrameLayout(this);
        gameContainer.setBackgroundColor(Color.BLACK);

        if (currentSessionDriver == DRIVER_VULKAN) {
            mountVulkanSurface();
        } else {
            mountGles3Surface();
        }

        TouchOverlayView hudView = new TouchOverlayView(this);
        hudView.setOnPadChangedListener(this::nativeUpdatePad);
        gameContainer.addView(hudView);

        // Real-time FPS Counter (Top-Left)
        tvFps = new TextView(this);
        tvFps.setTextColor(Color.parseColor("#00E5FF"));
        tvFps.setBackgroundColor(Color.parseColor("#66000000"));
        tvFps.setTextSize(12f);
        tvFps.setPadding(16, 8, 16, 8);
        FrameLayout.LayoutParams fpsLp = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.TOP | Gravity.START
        );
        fpsLp.setMargins(20, 14, 0, 0);
        gameContainer.addView(tvFps, fpsLp);

        // Quick Controls Bar (Top-Right)
        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.END);
        topBar.setAlpha(0.72f);

        Button btnSave = new Button(this);
        btnSave.setText("SAVE");
        btnSave.setOnClickListener(v -> Toast.makeText(this,
                nativeSaveState() ? "State tersimpan!" : "Gagal save", Toast.LENGTH_SHORT).show());

        Button btnLoad = new Button(this);
        btnLoad.setText("LOAD");
        btnLoad.setOnClickListener(v -> Toast.makeText(this,
                nativeLoadState() ? "State dimuat!" : "Belum ada state", Toast.LENGTH_SHORT).show());

        Button btnSet = new Button(this);
        btnSet.setText("SET");
        btnSet.setOnClickListener(v -> showVideoSettingsDialog(true));

        Button btnHud = new Button(this);
        btnHud.setText("HUD");

        Button btnPlus = new Button(this);
        btnPlus.setText("+");
        btnPlus.setVisibility(View.GONE);
        btnPlus.setOnClickListener(v -> hudView.resizeSelected(8f));

        Button btnMinus = new Button(this);
        btnMinus.setText("-");
        btnMinus.setVisibility(View.GONE);
        btnMinus.setOnClickListener(v -> hudView.resizeSelected(-8f));

        btnHud.setOnClickListener(v -> {
            hudView.toggleEditMode();
            int vis = hudView.isEditMode() ? View.VISIBLE : View.GONE;
            btnPlus.setVisibility(vis);
            btnMinus.setVisibility(vis);
            btnHud.setText(hudView.isEditMode() ? "DONE" : "HUD");
        });

        topBar.addView(btnSave);
        topBar.addView(btnLoad);
        topBar.addView(btnSet);
        topBar.addView(btnMinus);
        topBar.addView(btnPlus);
        topBar.addView(btnHud);

        gameContainer.addView(topBar);
        setContentView(gameContainer);
        uiHandler.post(fpsUpdater);
    }

    private void mountVulkanSurface() {
        SurfaceView vkView = new SurfaceView(this);
        vkView.getHolder().addCallback(new SurfaceHolder.Callback() {
            @Override
            public void surfaceCreated(@NonNull SurfaceHolder holder) {
                boolean ok = nativeVkOnSurfaceCreated(holder.getSurface());
                if (!ok) {
                    Toast.makeText(MainActivity.this,
                            "Vulkan tidak didukung GPU ini, beralih otomatis ke OpenGL ES 3.0...",
                            Toast.LENGTH_SHORT).show();
                    currentSessionDriver = DRIVER_GLES3;
                    prefs.edit().putInt("video_driver", DRIVER_GLES3).apply();
                    if (gameContainer != null) {
                        gameContainer.removeView(vkView);
                        mountGles3SurfaceAtBottom();
                    }
                    return;
                }
                startVulkanThread();
            }

            @Override
            public void surfaceChanged(@NonNull SurfaceHolder holder, int format, int width, int height) {
                nativeVkOnSurfaceChanged(width, height);
            }

            @Override
            public void surfaceDestroyed(@NonNull SurfaceHolder holder) {
                stopVulkanThread();
                nativeVkOnSurfaceDestroyed();
            }
        });
        gameContainer.addView(vkView, 0);
    }

    private void mountGles3Surface() {
        glView = new GLSurfaceView(this);
        glView.setEGLContextClientVersion(3);
        glView.setRenderer(new GLSurfaceView.Renderer() {
            @Override
            public void onSurfaceCreated(GL10 gl, EGLConfig config) {
                nativeOnSurfaceCreated();
            }

            @Override
            public void onSurfaceChanged(GL10 gl, int width, int height) {
                nativeOnSurfaceChanged(width, height);
            }

            @Override
            public void onDrawFrame(GL10 gl) {
                nativeOnDrawFrame();
            }
        });
        gameContainer.addView(glView, 0);
    }

    private void mountGles3SurfaceAtBottom() {
        mountGles3Surface();
    }

    private void startVulkanThread() {
        stopVulkanThread();
        vkLoopRunning = true;
        vkThread = new Thread(() -> {
            while (vkLoopRunning && inGameScreen) {
                nativeVkRenderFrame();
            }
        }, "JoJoVulkanRenderThread");
        vkThread.start();
    }

    private void stopVulkanThread() {
        vkLoopRunning = false;
        if (vkThread != null) {
            try {
                vkThread.join(500);
            } catch (InterruptedException ignored) {
            }
            vkThread = null;
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (!inGameScreen && saveBaseDir == null && SaveStorageManager.hasStoragePermission(this)) {
            checkAndInitStorage();
        }
        if (glView != null) glView.onResume();
        if (inGameScreen) uiHandler.post(fpsUpdater);
    }

    @Override
    protected void onPause() {
        uiHandler.removeCallbacks(fpsUpdater);
        if (inGameScreen) {
            nativeFlushSaves();
        }
        if (glView != null) glView.onPause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        uiHandler.removeCallbacks(fpsUpdater);
        stopVulkanThread();
        nativeStop();
        super.onDestroy();
    }
}
