package com.jojo.ps1;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import java.io.*;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

public class GameImporter {
    public static File importRom(Context context, Uri uri) throws IOException {
        File gameDir = new File(context.getFilesDir(), "jojo_rom");
        if (gameDir.exists()) {
            File[] oldFiles = gameDir.listFiles();
            if (oldFiles != null) {
                for (File f : oldFiles) f.delete();
            }
        } else {
            gameDir.mkdirs();
        }

        String fileName = getFileName(context, uri).toLowerCase();
        InputStream in = context.getContentResolver().openInputStream(uri);
        if (in == null) throw new IOException("Gagal membaca file game.");

        if (fileName.endsWith(".zip")) {
            File targetRom = null;
            try (ZipInputStream zis = new ZipInputStream(new BufferedInputStream(in))) {
                ZipEntry entry;
                byte[] buffer = new byte[8192];
                while ((entry = zis.getNextEntry()) != null) {
                    if (entry.isDirectory()) continue;
                    String entryName = new File(entry.getName()).getName();
                    File outFile = new File(gameDir, entryName);
                    try (FileOutputStream fos = new FileOutputStream(outFile)) {
                        int len;
                        while ((len = zis.read(buffer)) > 0) fos.write(buffer, 0, len);
                    }
                    String lower = entryName.toLowerCase();
                    if (lower.endsWith(".cue") || lower.endsWith(".chd") || lower.endsWith(".pbp")) {
                        targetRom = outFile;
                    } else if (targetRom == null && lower.endsWith(".bin")) {
                        targetRom = outFile;
                    }
                }
            }
            if (targetRom == null) throw new IOException("ROM PS1 tidak ditemukan di dalam ZIP.");
            return targetRom;
        }

        File outFile = new File(gameDir, fileName);
        try (OutputStream out = new FileOutputStream(outFile)) {
            byte[] buffer = new byte[8192];
            int len;
            while ((len = in.read(buffer)) > 0) out.write(buffer, 0, len);
        } finally {
            in.close();
        }
        return outFile;
    }

    private static String getFileName(Context context, Uri uri) {
        try (Cursor cursor = context.getContentResolver().query(uri, null, null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                int idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) return cursor.getString(idx);
            }
        }
        return "jojo_ps1.chd";
    }
}
