package com.jojo.ps1;

import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ActivityInfo;
import android.graphics.Color;
import android.net.Uri;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;
import androidx.activity.OnBackPressedCallback;
import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatActivity;
import java.io.File;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public class MainActivity extends AppCompatActivity {
    static {
        System.loadLibrary("jojo_ps1");
    }

    private static final int REQ_IMPORT_ROM = 2001;
    private SharedPreferences prefs;
    private TextView tvStatus;
    private Button btnPlay;
    private File saveBaseDir;
    private GLSurfaceView glView;
    private boolean inGameScreen = false;

    public native String nativeLoadAndStart(String romPath, String saveDir);
    public native void nativeUpdatePad(int mask);
    public native void nativeOnSurfaceCreated();
    public native void nativeOnSurfaceChanged(int width, int height);
    public native void nativeOnDrawFrame();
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

        getOnBackPressedDispatcher().addCallback(this, new OnBackPressedCallback(true) {
            @Override
            public void handleOnBackPressed() {
                if (inGameScreen) {
                    if (glView != null) {
                        glView.onPause();
                        glView = null;
                    }
                    nativeStop();
                    inGameScreen = false;
                    buildLauncherUI();
                    updateLauncherStatus();
                } else {
                    finish();
                }
            }
        });

        buildLauncherUI();
        checkAndInitStorage();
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
        root.setPadding(48, 32, 48, 32);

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
        tvStatus.setPadding(0, 16, 0, 28);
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
                : "BIOS: HLE Bawaan (Taruh scph1001.bin di /JoJoPS1/bios/ untuk efek VS penuh)";

        if (romExists) {
            tvStatus.setText("Folder Save: " + savePathText + "\n" + biosStatus + "\nROM Terpasang: " + new File(savedRom).getName());
            btnPlay.setEnabled(true);
        } else {
            tvStatus.setText("Folder Save: " + savePathText + "\n" + biosStatus + "\nBelum ada ROM di-import.");
            btnPlay.setEnabled(false);
        }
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

        String result = nativeLoadAndStart(romPath, saveBaseDir.getAbsolutePath());
        if (!"OK".equals(result)) {
            Toast.makeText(this, result, Toast.LENGTH_LONG).show();
            return;
        }

        inGameScreen = true;
        FrameLayout gameContainer = new FrameLayout(this);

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
        gameContainer.addView(glView);

        TouchOverlayView hudView = new TouchOverlayView(this);
        hudView.setOnPadChangedListener(this::nativeUpdatePad);
        gameContainer.addView(hudView);

        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.END);
        topBar.setAlpha(0.65f);

        Button btnSave = new Button(this);
        btnSave.setText("SAVE");
        btnSave.setOnClickListener(v -> Toast.makeText(this,
                nativeSaveState() ? "State tersimpan!" : "Gagal save", Toast.LENGTH_SHORT).show());

        Button btnLoad = new Button(this);
        btnLoad.setText("LOAD");
        btnLoad.setOnClickListener(v -> Toast.makeText(this,
                nativeLoadState() ? "State dimuat!" : "Belum ada state", Toast.LENGTH_SHORT).show());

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
        topBar.addView(btnMinus);
        topBar.addView(btnPlus);
        topBar.addView(btnHud);

        gameContainer.addView(topBar);
        setContentView(gameContainer);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (!inGameScreen && saveBaseDir == null && SaveStorageManager.hasStoragePermission(this)) {
            checkAndInitStorage();
        }
        if (glView != null) glView.onResume();
    }

    @Override
    protected void onPause() {
        if (inGameScreen) {
            nativeFlushSaves();
        }
        if (glView != null) glView.onPause();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        nativeStop();
        super.onDestroy();
    }
}
