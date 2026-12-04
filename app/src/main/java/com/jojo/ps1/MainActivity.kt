package com.jojo.psx

import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.net.Uri
import android.os.Bundle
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
import java.io.File
import java.io.FileOutputStream

class MainActivity : AppCompatActivity() {

    private lateinit var statusText: TextView
    private lateinit var playButton: Button
    private var importedRomFile: File? = null
    private var coreReady: Boolean = false
    private var initErrorDetail: String = ""

    private val pickRomLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            importRomFromUri(uri)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val scroll = ScrollView(this).apply {
            setBackgroundColor(Color.parseColor("#0B0E14"))
            isFillViewport = true
        }

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(24), dp(32), dp(24), dp(32))
        }

        val title = TextView(this).apply {
            text = "PS1 ARM64 Launcher"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 26f)
            typeface = Typeface.DEFAULT_BOLD
            gravity = Gravity.CENTER
        }
        root.addView(title)

        statusText = TextView(this).apply {
            text = "Menyiapkan core PS1 ARM64..."
            setTextColor(Color.parseColor("#CBD5E1"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            gravity = Gravity.CENTER
            setPadding(dp(8), dp(16), dp(8), dp(24))
        }
        root.addView(statusText)

        playButton = Button(this).apply {
            text = "▶  PLAY GAME"
            isAllCaps = true
            typeface = Typeface.DEFAULT_BOLD
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#16A34A"))
            setPadding(dp(24), dp(16), dp(24), dp(16))
            visibility = View.GONE
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(14)
            }
            setOnClickListener {
                launchCurrentRom()
            }
        }
        root.addView(playButton)

        val importButton = Button(this).apply {
            text = "IMPORT GAME (.CHD / .BIN / .ZIP)"
            isAllCaps = true
            typeface = Typeface.DEFAULT_BOLD
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#1D4ED8"))
            setPadding(dp(24), dp(16), dp(24), dp(16))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(14)
            }
            setOnClickListener {
                pickRomLauncher.launch(arrayOf("*/*"))
            }
        }
        root.addView(importButton)

        val settingsButton = Button(this).apply {
            text = "⚙  SETTINGS"
            isAllCaps = true
            typeface = Typeface.DEFAULT_BOLD
            setTextColor(Color.parseColor("#E2E8F0"))
            setBackgroundColor(Color.parseColor("#1E293B"))
            setPadding(dp(24), dp(14), dp(24), dp(14))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
            setOnClickListener {
                startActivity(Intent(this@MainActivity, SettingsActivity::class.java))
            }
        }
        root.addView(settingsButton)

        scroll.addView(root)
        setContentView(scroll)

        initializeCoreAndRestoreRom()
    }

    override fun onResume() {
        super.onResume()
        val cfg = EmulatorPrefs.load(this)
        EmulatorPrefs.syncToNative(cfg)
        restorePreviouslyImportedRom()
        updateLauncherUi()
    }

    private fun initializeCoreAndRestoreRom() {
        val sysDir = File(filesDir, "system").apply { mkdirs() }
        val saveDir = File(filesDir, "saves").apply { mkdirs() }

        initErrorDetail = ""
        coreReady = try {
            val ok = NativeCore.nativeInitCore(sysDir.absolutePath, saveDir.absolutePath)
            if (!ok) {
                initErrorDetail = NativeCore.nativeGetLastError()
            }
            ok
        } catch (t: Throwable) {
            initErrorDetail = "${t.javaClass.simpleName}: ${t.message ?: "JNI gagal dimuat"}"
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
        val rom = importedRomFile
        if (rom != null && rom.exists()) {
            playButton.visibility = View.VISIBLE
            statusText.text = if (coreReady) {
                "ROM Siap Dimainkan:\n${rom.name}\nBIOS: SCPH1001 (Embedded)"
            } else {
                val err = initErrorDetail.ifBlank { "Core belum aktif" }
                "ROM Terpasang: ${rom.name}\nPeringatan Core: $err"
            }
        } else {
            playButton.visibility = View.GONE
            statusText.text = if (coreReady) {
                "Core PS1 ARM64 Siap.\nTekan IMPORT GAME untuk memilih ROM."
            } else {
                val err = initErrorDetail.ifBlank { "Core belum aktif" }
                "Peringatan Core: $err\nTekan IMPORT GAME untuk memilih ROM."
            }
        }
    }

    private fun importRomFromUri(uri: Uri) {
        statusText.text = "Menyalin ROM ke penyimpanan internal..."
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
            Toast.makeText(this, "Gagal menyalin file ROM", Toast.LENGTH_LONG).show()
            updateLauncherUi()
            return
        }

        importedRomFile = targetFile
        getSharedPreferences("psx_launcher_prefs", MODE_PRIVATE)
            .edit()
            .putString("last_rom_path", targetFile.absolutePath)
            .apply()

        Toast.makeText(this, "ROM berhasil diimpor: $safeName", Toast.LENGTH_SHORT).show()
        updateLauncherUi()
    }

    private fun launchCurrentRom() {
        val rom = importedRomFile
        if (rom == null || !rom.exists()) {
            Toast.makeText(this, "Pilih ROM terlebih dahulu", Toast.LENGTH_SHORT).show()
            return
        }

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
            loadError = "${t.javaClass.simpleName}: ${t.message ?: "JNI error"}"
            false
        }

        if (!loaded) {
            val detail = loadError.ifBlank { initErrorDetail }.ifBlank { "Gagal inisialisasi JNI" }
            statusText.text = "Gagal memuat ROM:\n${rom.name}\n$detail"
            return
        }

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

    private fun dp(value: Int): Int {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
    }
}
