package com.jojo.ps1;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

public class GameImporter {

    public static File importRom(Context context, Uri uri) throws IOException {
        File romDir = new File(context.getFilesDir(), "roms");
        if (!romDir.exists() && !romDir.mkdirs()) {
            throw new IOException("Gagal membuat direktori internal ROM.");
        }

        String fileName = queryFileName(context, uri);
        if (fileName == null || fileName.trim().isEmpty()) {
            fileName = "jojo_ps1_game.bin";
        }
        fileName = fileName.replaceAll("[^a-zA-Z0-9._-]", "_");
        String lower = fileName.toLowerCase(Locale.ROOT);

        // Bersihkan file lama di folder roms agar penyimpanan tidak penuh
        File[] oldFiles = romDir.listFiles();
        if (oldFiles != null) {
            for (File f : oldFiles) {
                if (f.isFile()) {
                    //noinspection ResultOfMethodCallIgnored
                    f.delete();
                }
            }
        }

        if (lower.endsWith(".zip")) {
            return extractZipRom(context, uri, romDir);
        }

        File destFile = new File(romDir, fileName);
        try (InputStream in = context.getContentResolver().openInputStream(uri);
             FileOutputStream out = new FileOutputStream(destFile)) {
            if (in == null) {
                throw new IOException("Tidak dapat membaca file ROM yang dipilih.");
            }
            byte[] buf = new byte[65536];
            int len;
            while ((len = in.read(buf)) > 0) {
                out.write(buf, 0, len);
            }
        }
        return destFile;
    }

    private static File extractZipRom(Context context, Uri uri, File romDir) throws IOException {
        File cueTarget = null;
        File chdOrPbpTarget = null;
        File binOrIsoTarget = null;

        try (InputStream rawIn = context.getContentResolver().openInputStream(uri);
             ZipInputStream zis = new ZipInputStream(rawIn)) {
            if (rawIn == null) {
                throw new IOException("Tidak dapat membuka arsip ZIP.");
            }
            byte[] buf = new byte[65536];
            ZipEntry entry;
            while ((entry = zis.getNextEntry()) != null) {
                if (entry.isDirectory()) continue;
                String baseName = new File(entry.getName()).getName();
                if (baseName.isEmpty()) continue;

                File outFile = new File(romDir, baseName);
                try (FileOutputStream fos = new FileOutputStream(outFile)) {
                    int len;
                    while ((len = zis.read(buf)) > 0) {
                        fos.write(buf, 0, len);
                    }
                }
                zis.closeEntry();

                String ext = baseName.toLowerCase(Locale.ROOT);
                if (ext.endsWith(".cue")) {
                    cueTarget = outFile;
                } else if (ext.endsWith(".chd") || ext.endsWith(".pbp")) {
                    chdOrPbpTarget = outFile;
                } else if (ext.endsWith(".bin") || ext.endsWith(".iso") || ext.endsWith(".img")) {
                    if (binOrIsoTarget == null || outFile.length() > binOrIsoTarget.length()) {
                        binOrIsoTarget = outFile;
                    }
                }
            }
        }

        if (cueTarget != null) {
            repairCueTargetIfNeeded(cueTarget, binOrIsoTarget);
            return cueTarget;
        }
        if (chdOrPbpTarget != null) return chdOrPbpTarget;
        if (binOrIsoTarget != null) return binOrIsoTarget;
        throw new IOException("File ZIP tidak berisi ROM PS1 (.chd / .cue / .bin / .pbp / .iso).");
    }

    private static void repairCueTargetIfNeeded(File cueFile, File fallbackBin) {
        if (cueFile == null || fallbackBin == null || !cueFile.exists() || !fallbackBin.exists()) return;
        try {
            byte[] raw = new byte[(int) Math.min(cueFile.length(), 65536)];
            try (java.io.FileInputStream fis = new java.io.FileInputStream(cueFile)) {
                int read = fis.read(raw);
                if (read <= 0) return;
                String content = new String(raw, 0, read, java.nio.charset.StandardCharsets.UTF_8);
                java.util.regex.Matcher m = java.util.regex.Pattern.compile("FILE\s+\"([^\"]+)\"", java.util.regex.Pattern.CASE_INSENSITIVE).matcher(content);
                if (m.find()) {
                    String refName = new File(m.group(1)).getName();
                    File refFile = new File(cueFile.getParentFile(), refName);
                    if (!refFile.exists()) {
                        String fixed = content.replace(m.group(1), fallbackBin.getName());
                        try (FileOutputStream fos = new FileOutputStream(cueFile)) {
                            fos.write(fixed.getBytes(java.nio.charset.StandardCharsets.UTF_8));
                        }
                    }
                }
            }
        } catch (Exception ignored) {
        }
    }

    private static String queryFileName(Context context, Uri uri) {
        if ("content".equals(uri.getScheme())) {
            try (Cursor cursor = context.getContentResolver().query(uri, null, null, null, null)) {
                if (cursor != null && cursor.moveToFirst()) {
                    int idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                    if (idx >= 0) {
                        return cursor.getString(idx);
                    }
                }
            }
        }
        String path = uri.getPath();
        if (path != null) {
            int cut = path.lastIndexOf('/');
            if (cut != -1) return path.substring(cut + 1);
        }
        return null;
    }
}
