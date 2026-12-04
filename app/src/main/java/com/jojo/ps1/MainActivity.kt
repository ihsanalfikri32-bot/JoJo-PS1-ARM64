package com.jojo.psx

import android.Manifest
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.ColorFilter
import android.graphics.Paint
import android.graphics.PixelFormat
import android.graphics.Typeface
import android.graphics.drawable.Drawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.provider.OpenableColumns
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import java.io.File
import java.io.FileOutputStream

class MainActivity : AppCompatActivity() {

    private lateinit var statusText: TextView
    private lateinit var saveFolderInfoText: TextView
    private lateinit var playButton: Button
    private lateinit var grantStorageButton: Button

    private var importedRomFile: File? = null
    private var coreReady: Boolean = false
    private var initErrorDetail: String = ""
    private var promptedStorageOnce = false

    private val pickRomLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            importRomFromUri(uri)
        }
    }

    private val legacyStoragePermLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) {
        val dir = resolveAndCreateJojoSaveFolder()
        runCatching { NativeCore.nativeUpdateSaveDir(dir.absolutePath) }
        updateLauncherUi()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val scroll = ScrollView(this).apply {
            background = createPixelGridBackdrop()
            isFillViewport = true
        }

        val outer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(22), dp(28), dp(22), dp(28))
        }

        val glassCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            background = createGlass3dPanelDrawable()
            setPadding(dp(22), dp(26), dp(22), dp(26))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
        }

        val badge = TextView(this).apply {
            text = "ARCADE EDITION"
            setTextColor(Color.parseColor("#7DD3FC"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            setPadding(dp(12), dp(5), dp(12), dp(5))
            background = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadius = dp(6).toFloat()
                setColor(Color.parseColor("#1E293B"))
                setStroke(dp(1), Color.parseColor("#38BDF8"))
            }
        }
        glassCard.addView(badge)

        val title = TextView(this).apply {
            text = "JOJO PS1"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 30f)
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            gravity = Gravity.CENTER
            setPadding(0, dp(12), 0, dp(4))
        }
        glassCard.addView(title)

        statusText = TextView(this).apply {
            text = "Menyiapkan game..."
            setTextColor(Color.parseColor("#CBD5E1"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f)
            gravity = Gravity.CENTER
            setPadding(dp(12), dp(10), dp(12), dp(10))
            background = GradientDrawable().apply {
                shape = GradientDrawable.RECTANGLE
                cornerRadius = dp(8).toFloat()
                setColor(Color.parseColor("#0F172A"))
                setStroke(dp(1), Color.parseColor("#334155"))
            }
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                topMargin = dp(10)
                bottomMargin = dp(16)
            }
        }
        glassCard.addView(statusText)

        grantStorageButton = Button(this).apply {
            text = "IZINKAN FOLDER SAVE (Game JoJo)"
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
            background = create3dPixelButtonDrawable(Color.parseColor("#D97706"), Color.parseColor("#78350F"))
            setPadding(dp(16), dp(13), dp(16), dp(13))
            visibility = View.GONE
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(12)
            }
            setOnClickListener {
                requestInternalStoragePermission()
            }
        }
        glassCard.addView(grantStorageButton)

        playButton = Button(this).apply {
            text = "▶  MAIN SEKARANG"
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f)
            background = create3dPixelButtonDrawable(Color.parseColor("#16A34A"), Color.parseColor("#14532D"))
            setPadding(dp(20), dp(16), dp(20), dp(16))
            visibility = View.GONE
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(12)
            }
            setOnClickListener {
                launchCurrentRom()
            }
        }
        glassCard.addView(playButton)

        val importButton = Button(this).apply {
            text = "PILIH FILE GAME"
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14.5f)
            background = create3dPixelButtonDrawable(Color.parseColor("#2563EB"), Color.parseColor("#1E3A8A"))
            setPadding(dp(20), dp(15), dp(20), dp(15))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(12)
            }
            setOnClickListener {
                pickRomLauncher.launch(arrayOf("*/*"))
            }
        }
        glassCard.addView(importButton)

        val settingsButton = Button(this).apply {
            text = "⚙  PENGATURAN & BOT AI"
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            setTextColor(Color.parseColor("#F1F5F9"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            background = create3dPixelButtonDrawable(Color.parseColor("#334155"), Color.parseColor("#0F172A"))
            setPadding(dp(20), dp(14), dp(20), dp(14))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
            setOnClickListener {
                startActivity(Intent(this@MainActivity, SettingsActivity::class.java))
            }
        }
        glassCard.addView(settingsButton)

        saveFolderInfoText = TextView(this).apply {
            text = "Folder Save: /storage/emulated/0/Game JoJo"
            setTextColor(Color.parseColor("#94A3B8"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f)
            gravity = Gravity.CENTER
            setPadding(0, dp(16), 0, 0)
        }
        glassCard.addView(saveFolderInfoText)

        outer.addView(glassCard)
        scroll.addView(outer)
        setContentView(scroll)

        initializeCoreAndRestoreRom()
        promptStoragePermissionIfNeeded()
    }

    override fun onResume() {
        super.onResume()
        val saveDir = resolveAndCreateJojoSaveFolder()
        runCatching { NativeCore.nativeUpdateSaveDir(saveDir.absolutePath) }

        val cfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(cfg)
        restorePreviouslyImportedRom()
        updateLauncherUi()
    }

    private fun hasInternalStorageAccess(): Boolean {
        return if (Build.VERSION.SDK_INT >= 30) {
            runCatching {
                val method = Environment::class.java.getMethod("isExternalStorageManager")
                (method.invoke(null) as? Boolean) ?: false
            }.getOrDefault(false)
        } else {
            ContextCompat.checkSelfPermission(
                this,
                Manifest.permission.WRITE_EXTERNAL_STORAGE
            ) == PackageManager.PERMISSION_GRANTED
        }
    }

    private fun promptStoragePermissionIfNeeded() {
        if (hasInternalStorageAccess() || promptedStorageOnce) return
        promptedStorageOnce = true

        AlertDialog.Builder(this)
            .setTitle("Izin Penyimpanan Internal")
            .setMessage(
                "Izinkan akses penyimpanan internal agar aplikasi dapat membuat folder \"Game JoJo\" " +
                    "secara otomatis untuk menyimpan progres Save Data Story Mode Anda secara permanen."
            )
            .setPositiveButton("IZINKAN") { _, _ ->
                requestInternalStoragePermission()
            }
            .setNegativeButton("NANTI", null)
            .show()
    }

    private fun requestInternalStoragePermission() {
        if (Build.VERSION.SDK_INT >= 30) {
            val opened = runCatching {
                val intent = Intent("android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION").apply {
                    data = Uri.parse("package:$packageName")
                }
                startActivity(intent)
                true
            }.getOrDefault(false)

            if (!opened) {
                runCatching {
                    startActivity(Intent("android.settings.MANAGE_ALL_FILES_ACCESS_PERMISSION"))
                }
            }
        } else {
            legacyStoragePermLauncher.launch(
                arrayOf(
                    Manifest.permission.READ_EXTERNAL_STORAGE,
                    Manifest.permission.WRITE_EXTERNAL_STORAGE
                )
            )
        }
    }

    @Suppress("DEPRECATION")
    private fun resolveAndCreateJojoSaveFolder(): File {
        if (hasInternalStorageAccess()) {
            val externalRoot = Environment.getExternalStorageDirectory()
            val jojoFolder = File(externalRoot, "Game JoJo")
            if (jojoFolder.exists() || jojoFolder.mkdirs()) {
                val infoFile = File(jojoFolder, "INFO_SAVE_JOJO.txt")
                if (!infoFile.exists()) {
                    runCatching {
                        infoFile.writeText(
                            "Folder resmi penyimpanan Save Data JoJo's Bizarre Adventure PS1.\n" +
                                "Jangan hapus file card1.mcd dan *.srm agar progres Story Mode tetap tersimpan.\n"
                        )
                    }
                }
                return jojoFolder
            }
        }
        return File(filesDir, "Game JoJo").apply { mkdirs() }
    }

    private fun initializeCoreAndRestoreRom() {
        val sysDir = File(filesDir, "system").apply { mkdirs() }
        val saveDir = resolveAndCreateJojoSaveFolder()

        initErrorDetail = ""
        coreReady = try {
            val ok = NativeCore.nativeInitCore(sysDir.absolutePath, saveDir.absolutePath)
            if (!ok) {
                initErrorDetail = NativeCore.nativeGetLastError()
            }
            ok
        } catch (t: Throwable) {
            initErrorDetail = "${t.javaClass.simpleName}: ${t.message ?: "Gagal memuat"}"
            false
        }

        val cfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(cfg)

        restorePreviouslyImportedRom()
        updateLauncherUi()
    }

    private fun restorePreviouslyImportedRom() {
        val savedPath = getSharedPreferences("psx_launcher_prefs", MODE_PRIVATE)
            .getString("last_rom_path", null)
        if (!savedPath.isNullOrBlank()) {
            val f = File(savedPath)
            if (f.exists() && f.length() > 0L) {
                importedRomFile = f
                return
            }
        }
        val romDir = File(filesDir, "roms")
        val existing = romDir.listFiles()?.firstOrNull { it.isFile && it.length() > 0L }
        if (existing != null) {
            importedRomFile = existing
        }
    }

    private fun updateLauncherUi() {
        val hasStorage = hasInternalStorageAccess()
        grantStorageButton.visibility = if (hasStorage) View.GONE else View.VISIBLE

        val saveFolder = resolveAndCreateJojoSaveFolder()
        saveFolderInfoText.text = if (hasStorage) {
            "Folder Save Aktif:\n${saveFolder.absolutePath}"
        } else {
            "Izin penyimpanan internal belum aktif (ketuk tombol oranye di atas)"
        }

        val rom = importedRomFile
        if (rom != null && rom.exists()) {
            playButton.visibility = View.VISIBLE
            statusText.text = if (coreReady) {
                "Game Siap:\n${rom.name}"
            } else {
                val err = initErrorDetail.ifBlank { "Sistem belum siap" }
                "Game Terpasang: ${rom.name}\n$err"
            }
        } else {
            playButton.visibility = View.GONE
            statusText.text = if (coreReady) {
                "Pilih file game (.chd / .bin / .zip) untuk mulai bermain"
            } else {
                val err = initErrorDetail.ifBlank { "Sistem belum siap" }
                "$err\nPilih file game untuk mulai"
            }
        }
    }

    private fun importRomFromUri(uri: Uri) {
        statusText.text = "Menyalin file game..."
        val rawName = resolveDisplayName(uri) ?: "game_ps1.bin"
        val dotIdx = rawName.lastIndexOf('.')
        val safeName = if (dotIdx > 0) {
            val base = rawName.substring(0, dotIdx).replace(Regex("[^A-Za-z0-9._-]"), "_")
            val ext = rawName.substring(dotIdx)
            "$base$ext"
        } else {
            rawName.replace(Regex("[^A-Za-z0-9._-]"), "_")
        }

        val romDir = File(filesDir, "roms").apply { mkdirs() }
        val targetFile = File(romDir, safeName)

        val copied = runCatching {
            contentResolver.openInputStream(uri)?.use { input ->
                FileOutputStream(targetFile).use { output ->
                    input.copyTo(output, bufferSize = 65536)
                }
            } != null
        }.getOrDefault(false)

        if (!copied || !targetFile.exists() || targetFile.length() == 0L) {
            Toast.makeText(this, "Gagal menyalin file game", Toast.LENGTH_LONG).show()
            updateLauncherUi()
            return
        }

        importedRomFile = targetFile
        getSharedPreferences("psx_launcher_prefs", MODE_PRIVATE)
            .edit()
            .putString("last_rom_path", targetFile.absolutePath)
            .apply()

        Toast.makeText(this, "Game siap dimainkan", Toast.LENGTH_SHORT).show()
        updateLauncherUi()
    }

    private fun launchCurrentRom() {
        val rom = importedRomFile
        if (rom == null || !rom.exists()) {
            Toast.makeText(this, "Pilih file game terlebih dahulu", Toast.LENGTH_SHORT).show()
            return
        }

        val saveFolder = resolveAndCreateJojoSaveFolder()
        runCatching { NativeCore.nativeUpdateSaveDir(saveFolder.absolutePath) }

        if (!coreReady) {
            initializeCoreAndRestoreRom()
        }

        var loadError = ""
        val loaded = try {
            val ok = NativeCore.nativeLoadGame(rom.absolutePath)
            if (!ok) {
                loadError = NativeCore.nativeGetLastError()
            }
            ok
        } catch (t: Throwable) {
            loadError = "${t.javaClass.simpleName}: ${t.message ?: "Gagal membuka game"}"
            false
        }

        if (!loaded) {
            val detail = loadError.ifBlank { initErrorDetail }.ifBlank { "File game tidak didukung" }
            statusText.text = "Gagal membuka game:\n$detail"
            return
        }

        val cfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(cfg)

        startActivity(Intent(this, GameActivity::class.java))
    }

    private fun resolveDisplayName(uri: Uri): String? {
        contentResolver.query(uri, null, null, null, null)?.use { cursor ->
            val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (idx >= 0 && cursor.moveToFirst()) {
                return cursor.getString(idx)
            }
        }
        return uri.lastPathSegment?.substringAfterLast('/')
    }

    private fun createPixelGridBackdrop(): Drawable {
        val step = dp(18)
        return object : Drawable() {
            private val bgPaint = Paint().apply { color = Color.parseColor("#080C15") }
            private val gridPaint = Paint().apply {
                color = Color.argb(26, 125, 211, 252)
                strokeWidth = 1f
            }

            override fun draw(canvas: Canvas) {
                canvas.drawRect(bounds, bgPaint)
                var x = 0
                while (x <= bounds.width()) {
                    canvas.drawLine(x.toFloat(), 0f, x.toFloat(), bounds.height().toFloat(), gridPaint)
                    x += step
                }
                var y = 0
                while (y <= bounds.height()) {
                    canvas.drawLine(0f, y.toFloat(), bounds.width().toFloat(), y.toFloat(), gridPaint)
                    y += step
                }
            }

            override fun setAlpha(alpha: Int) {}
            override fun setColorFilter(colorFilter: ColorFilter?) {}
            @Deprecated("Deprecated in Java")
            override fun getOpacity(): Int = PixelFormat.OPAQUE
        }
    }

    private fun createGlass3dPanelDrawable(): LayerDrawable {
        val shadow = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(12).toFloat()
            setColor(Color.parseColor("#03060C"))
        }
        val glass = GradientDrawable(
            GradientDrawable.Orientation.TOP_BOTTOM,
            intArrayOf(
                Color.parseColor("#E61E293B"),
                Color.parseColor("#E60F172A")
            )
        ).apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(12).toFloat()
            setStroke(dp(1), Color.parseColor("#64748B"))
        }
        return LayerDrawable(arrayOf(shadow, glass)).apply {
            setLayerInset(1, 0, 0, 0, dp(5))
        }
    }

    private fun create3dPixelButtonDrawable(faceColor: Int, lipColor: Int): LayerDrawable {
        val lip = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(8).toFloat()
            setColor(lipColor)
        }
        val face = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(8).toFloat()
            setColor(faceColor)
            setStroke(dp(1), Color.argb(135, 255, 255, 255))
        }
        return LayerDrawable(arrayOf(lip, face)).apply {
            setLayerInset(1, 0, 0, 0, dp(5))
        }
    }

    private fun dp(value: Int): Int {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
    }
}
