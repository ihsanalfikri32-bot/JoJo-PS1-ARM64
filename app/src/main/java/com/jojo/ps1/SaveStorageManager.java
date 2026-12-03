package com.jojo.ps1;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;

public class SaveStorageManager {
    public static final int REQ_STORAGE_PERMISSION = 1001;
    private static final String ROOT_FOLDER = "JoJoPS1";

    public static boolean hasStoragePermission(Activity activity) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        } else {
            int w = ContextCompat.checkSelfPermission(activity, Manifest.permission.WRITE_EXTERNAL_STORAGE);
            int r = ContextCompat.checkSelfPermission(activity, Manifest.permission.READ_EXTERNAL_STORAGE);
            return w == PackageManager.PERMISSION_GRANTED && r == PackageManager.PERMISSION_GRANTED;
        }
    }

    public static void requestStoragePermission(Activity activity) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
                intent.setData(Uri.parse("package:" + activity.getPackageName()));
                activity.startActivityForResult(intent, REQ_STORAGE_PERMISSION);
            } catch (Exception e) {
                Intent intent = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
                activity.startActivityForResult(intent, REQ_STORAGE_PERMISSION);
            }
        } else {
            ActivityCompat.requestPermissions(
                activity,
                new String[]{
                    Manifest.permission.READ_EXTERNAL_STORAGE,
                    Manifest.permission.WRITE_EXTERNAL_STORAGE
                },
                REQ_STORAGE_PERMISSION
            );
        }
    }

    public static File initSaveDirectories() throws IOException {
        File baseDir = new File(Environment.getExternalStorageDirectory(), ROOT_FOLDER);
        File saveDir = new File(baseDir, "saves");
        File stateDir = new File(baseDir, "states");
        File biosDir = new File(baseDir, "bios");

        if (!saveDir.exists() && !saveDir.mkdirs()) {
            throw new IOException("Gagal membuat folder save otomatis di perangkat.");
        }
        if (!stateDir.exists()) stateDir.mkdirs();
        if (!biosDir.exists()) biosDir.mkdirs();

        createFormattedMemoryCard(new File(saveDir, "memcard1.mcr"));
        createFormattedMemoryCard(new File(saveDir, "memcard2.mcr"));
        return baseDir;
    }

    public static String getDetectedBiosName(File baseDir) {
        if (baseDir == null) return null;
        File biosDir = new File(baseDir, "bios");
        File[] files = biosDir.listFiles();
        if (files == null) return null;
        for (File f : files) {
            if (f.isFile() && f.length() == 524288) {
                return f.getName();
            }
        }
        return null;
    }

    private static void createFormattedMemoryCard(File mcrFile) throws IOException {
        if (mcrFile.exists() && mcrFile.length() == 131072) return;
        byte[] data = new byte[131072];
        data[0] = 'M';
        data[1] = 'C';
        data[127] = 0x0E;
        for (int i = 1; i <= 15; i++) {
            int offset = i * 128;
            data[offset] = (byte) 0xA0;
            data[offset + 8] = (byte) 0xFF;
            data[offset + 9] = (byte) 0xFF;
            data[offset + 127] = (byte) 0xA0;
        }
        try (FileOutputStream fos = new FileOutputStream(mcrFile)) {
            fos.write(data);
        }
    }
            }
