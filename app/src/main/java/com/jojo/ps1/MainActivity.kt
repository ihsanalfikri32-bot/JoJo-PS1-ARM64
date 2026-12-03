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
import android.widget.ProgressBar
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import java.io.File
import java.io.FileOutputStream
import java.util.Locale
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.zip.ZipInputStream

class MainActivity : AppCompatActivity() {

    private lateinit var statusText: TextView
    private lateinit var playButton: Button
    private lateinit var importButton: Button
    private lateinit var settingsButton: Button
    private lateinit var loadingBar: ProgressBar
    private val ioExecutor: ExecutorService = Executors.newSingleThreadExecutor()

    private var readyGameFile: File? = null
    private val supportedExtensions = setOf("chd", "bin", "iso", "img", "pbp", "zip")

    private val pickRomLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            handleSelectedRomUri(uri)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setupLauncherUi()

        val systemDir = File(filesDir, "system").apply { mkdirs() }
        val saveDir = File(filesDir, "saves").apply { mkdirs() }

        try {
            val coreReady = NativeCore.nativeInitCore(systemDir.absolutePath, saveDir.absolutePath)
            val cfg = EmulatorPrefs.load(this)
            EmulatorPrefs.syncToNative(cfg)

            if (coreReady) {
                importButton.isEnabled = true
                settingsButton.isEnabled = true
                restorePreviouslyImportedGame()
            } else {
                statusText.text = "Gagal menginisialisasi Core PS1 atau BIOS tertanam."
                importButton.isEnabled = false
                playButton.visibility = View.GONE
            }
        } catch (t: Throwable) {
            statusText.text = "Gagal memuat library native ARM64:\n${t.message}"
            importButton.isEnabled = false
            playButton.visibility = View.GONE
        }
    }

    private fun restorePreviouslyImportedGame() {
        val prefs = getSharedPreferences("psx_launcher_prefs", MODE_PRIVATE)
        val savedPath = prefs.getString("last_rom_path", null)
        if (!savedPath.isNullOrEmpty()) {
            val file = File(savedPath)
            if (file.exists() && file.length() > 0L) {
                readyGameFile = file
                playButton.visibility = View.VISIBLE
                playButton.isEnabled = true
                statusText.text = "BIOS PS1 & Core ARM64 siap.\nGame tersimpan: ${file.name}"
                return
            }
        }
        playButton.visibility = View.GONE
        statusText.text = "BIOS PS1 sudah tertanam otomatis.\nImpor file game (.bin, .chd, .iso, .zip) untuk langsung bermain."
    }

    private fun setupLauncherUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundColor(Color.parseColor("#0F1117"))
            setPadding(dp(24), dp(24), dp(24), dp(24))
        }

        val titleText = TextView(this).apply {
            text = "PS1 ARM64 Launcher"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 25f)
            typeface = Typeface.DEFAULT_BOLD
            gravity = Gravity.CENTER
        }

        statusText = TextView(this).apply {
            text = "Menyiapkan sistem..."
            setTextColor(Color.parseColor("#B0B7C3"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            gravity = Gravity.CENTER
            setPadding(0, dp(16), 0, dp(24))
        }

        playButton = Button(this).apply {
            text = "▶  PLAY GAME"
            isAllCaps = true
            typeface = Typeface.DEFAULT_BOLD
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#16A34A"))
            setPadding(dp(34), dp(18), dp(34), dp(18))
            visibility = View.GONE
            setOnClickListener {
                launchGameScreen()
            }
        }

        importButton = Button(this).apply {
            text = "IMPORT GAME (.BIN / .CHD / .ZIP)"
            isAllCaps = true
            typeface = Typeface.DEFAULT_BOLD
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 16f)
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#2563EB"))
            setPadding(dp(28), dp(16), dp(28), dp(16))
            isEnabled = false
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                topMargin = dp(14)
            }
            setOnClickListener {
                pickRomLauncher.launch(arrayOf("*/*"))
            }
        }

        settingsButton = Button(this).apply {
            text = "⚙  SETTINGS"
            isAllCaps = true
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#334155"))
            setPadding(dp(28), dp(14), dp(28), dp(14))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                topMargin = dp(14)
            }
            setOnClickListener {
                startActivity(Intent(this@MainActivity, SettingsActivity::class.java))
            }
        }

        loadingBar = ProgressBar(this).apply {
            visibility = View.GONE
            setPadding(0, dp(20), 0, 0)
        }

        root.addView(titleText)
        root.addView(statusText)
        root.addView(playButton)
        root.addView(importButton)
        root.addView(settingsButton)
        root.addView(loadingBar)
        setContentView(root)
    }

    private fun launchGameScreen() {
        val game = readyGameFile
        if (game == null || !game.exists()) {
            Toast.makeText(this, "Silakan impor file game terlebih dahulu.", Toast.LENGTH_SHORT).show()
            return
        }
        setLoadingState(true, "Memuat ROM ke Core PS1...")
        ioExecutor.execute {
            val loaded = NativeCore.nativeLoadGame(game.absolutePath)
            updateUiSafe(
                loading = false,
                message = if (loaded) {
                    "Game siap dimainkan: ${game.name}"
                } else {
                    "Core gagal memuat ROM: ${game.name}"
                },
                openGameScreen = loaded
            )
        }
    }

    private fun handleSelectedRomUri(uri: Uri) {
        setLoadingState(true, "Menyiapkan file game...")

        ioExecutor.execute {
            try {
                val displayName = queryDisplayName(uri) ?: "game.bin"
                val ext = displayName.substringAfterLast('.', "").lowercase(Locale.ROOT)

                if (ext !in supportedExtensions) {
                    updateUiSafe(false, "Format tidak didukung: .$ext\nGunakan .chd, .bin, .iso, .pbp, atau .zip")
                    return@execute
                }

                val romCacheDir = File(cacheDir, "imported_roms").apply {
                    if (exists()) deleteRecursively()
                    mkdirs()
                }

                val importedFile: File? = if (ext == "zip") {
                    extractZipRom(uri, romCacheDir)
                } else {
                    copyUriToFile(uri, File(romCacheDir, sanitizeFileName(displayName)))
                }

                if (importedFile == null || !importedFile.exists() || importedFile.length() == 0L) {
                    updateUiSafe(false, "Gagal membaca file ROM atau tidak ada file game valid di dalam arsip.")
                    return@execute
                }

                val launched = NativeCore.nativeLoadGame(importedFile.absolutePath)
                if (launched) {
                    readyGameFile = importedFile
                    getSharedPreferences("psx_launcher_prefs", MODE_PRIVATE)
                        .edit()
                        .putString("last_rom_path", importedFile.absolutePath)
                        .apply()
                }

                updateUiSafe(
                    loading = false,
                    message = if (launched) {
                        "Game dimuat: ${importedFile.name}"
                    } else {
                        "Core gagal menjalankan ROM: ${importedFile.name}"
                    },
                    openGameScreen = launched
                )
            } catch (e: Exception) {
                updateUiSafe(false, "Terjadi kesalahan saat impor game: ${e.message}")
            }
        }
    }

    private fun updateUiSafe(
        loading: Boolean,
        message: String,
        openGameScreen: Boolean = false
    ) {
        if (isFinishing || isDestroyed) return
        runOnUiThread {
            if (isFinishing || isDestroyed) return@runOnUiThread
            setLoadingState(loading, message)
            if (readyGameFile != null && readyGameFile!!.exists()) {
                playButton.visibility = View.VISIBLE
                playButton.isEnabled = true
            }
            if (openGameScreen) {
                startActivity(Intent(this, GameActivity::class.java))
            }
        }
    }

    private fun copyUriToFile(uri: Uri, destFile: File): File? {
        contentResolver.openInputStream(uri)?.use { input ->
            FileOutputStream(destFile).use { output ->
                val buffer = ByteArray(64 * 1024)
                while (true) {
                    val read = input.read(buffer)
                    if (read <= 0) break
                    output.write(buffer, 0, read)
                }
                output.flush()
            }
        } ?: return null
        return destFile
    }

    private fun extractZipRom(zipUri: Uri, destDir: File): File? {
        val canonicalDestDir = destDir.canonicalPath + File.separator
        val gameExts = setOf("chd", "bin", "iso", "img", "pbp")
        var primaryRom: File? = null

        contentResolver.openInputStream(zipUri)?.use { rawIn ->
            ZipInputStream(rawIn).use { zis ->
                val buffer = ByteArray(64 * 1024)
                while (true) {
                    val entry = zis.nextEntry ?: break
                    if (entry.isDirectory) {
                        zis.closeEntry()
                        continue
                    }

                    val outFile = File(destDir, entry.name)
                    if (!outFile.canonicalPath.startsWith(canonicalDestDir)) {
                        zis.closeEntry()
                        continue
                    }

                    outFile.parentFile?.mkdirs()
                    FileOutputStream(outFile).use { fos ->
                        while (true) {
                            val count = zis.read(buffer)
                            if (count <= 0) break
                            fos.write(buffer, 0, count)
                        }
                        fos.flush()
                    }
                    zis.closeEntry()

                    val entryExt = outFile.extension.lowercase(Locale.ROOT)
                    if (entryExt in gameExts) {
                        if (primaryRom == null || outFile.length() > primaryRom!!.length()) {
                            primaryRom = outFile
                        }
                    }
                }
            }
        }
        return primaryRom
    }

    private fun queryDisplayName(uri: Uri): String? {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
            if (cursor.moveToFirst()) {
                val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (idx >= 0) return cursor.getString(idx)
            }
        }
        return uri.lastPathSegment?.substringAfterLast('/')
    }

    private fun sanitizeFileName(name: String): String {
        return name.replace(Regex("[^a-zA-Z0-9._-]"), "_")
    }

    private fun setLoadingState(loading: Boolean, message: String) {
        importButton.isEnabled = !loading
        playButton.isEnabled = !loading
        settingsButton.isEnabled = !loading
        loadingBar.visibility = if (loading) View.VISIBLE else View.GONE
        statusText.text = message
    }

    private fun dp(value: Int): Int {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
    }

    override fun onDestroy() {
        super.onDestroy()
        ioExecutor.shutdownNow()
    }
}
