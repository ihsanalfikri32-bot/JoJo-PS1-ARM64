package com.jojo.psx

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
    private lateinit var importButton: Button
    private lateinit var loadingBar: ProgressBar
    private val ioExecutor: ExecutorService = Executors.newSingleThreadExecutor()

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
        setupSimpleUi()

        try {
            val biosOk = NativeCore.nativeInitCore()
            if (biosOk) {
                statusText.text = "BIOS PS1 sudah tertanam otomatis.\nTekan tombol di bawah untuk langsung memilih & mainkan game."
                importButton.isEnabled = true
            } else {
                statusText.text = "Gagal menginisialisasi BIOS tertanam di native core."
                importButton.isEnabled = false
            }
        } catch (t: Throwable) {
            statusText.text = "Gagal memuat library native ARM64:\n${t.message}"
            importButton.isEnabled = false
        }
    }

    private fun setupSimpleUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundColor(Color.parseColor("#0F1117"))
            setPadding(dp(24), dp(24), dp(24), dp(24))
        }

        val titleText = TextView(this).apply {
            text = "PS1 ARM64 Launcher"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 24f)
            typeface = Typeface.DEFAULT_BOLD
            gravity = Gravity.CENTER
        }

        statusText = TextView(this).apply {
            text = "Menyiapkan sistem..."
            setTextColor(Color.parseColor("#B0B7C3"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            gravity = Gravity.CENTER
            setPadding(0, dp(16), 0, dp(28))
        }

        importButton = Button(this).apply {
            text = "IMPORT GAME & MAIN"
            isAllCaps = true
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#2563EB"))
            setPadding(dp(28), dp(16), dp(28), dp(16))
            isEnabled = false
            setOnClickListener {
                pickRomLauncher.launch(arrayOf("*/*"))
            }
        }

        loadingBar = ProgressBar(this).apply {
            visibility = View.GONE
            setPadding(0, dp(20), 0, 0)
        }

        root.addView(titleText)
        root.addView(statusText)
        root.addView(importButton)
        root.addView(loadingBar)
        setContentView(root)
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

                val readyRomFile: File? = if (ext == "zip") {
                    extractZipRom(uri, romCacheDir)
                } else {
                    copyUriToFile(uri, File(romCacheDir, sanitizeFileName(displayName)))
                }

                if (readyRomFile == null || !readyRomFile.exists() || readyRomFile.length() == 0L) {
                    updateUiSafe(false, "Gagal membaca file ROM atau tidak ada file game valid di dalam arsip.")
                    return@execute
                }

                val launched = NativeCore.nativeLoadGame(readyRomFile.absolutePath)
                updateUiSafe(
                    false,
                    if (launched) {
                        "Game dimuat: ${readyRomFile.name}\nMemulai permainan..."
                    } else {
                        "Core gagal menjalankan ROM: ${readyRomFile.name}"
                    },
                    showToast = launched,
                    toastMsg = "Memulai ${readyRomFile.name}"
                )
            } catch (e: Exception) {
                updateUiSafe(false, "Terjadi kesalahan saat impor game: ${e.message}")
            }
        }
    }

    private fun updateUiSafe(
        loading: Boolean,
        message: String,
        showToast: Boolean = false,
        toastMsg: String = ""
    ) {
        if (isFinishing || isDestroyed) return
        runOnUiThread {
            if (isFinishing || isDestroyed) return@runOnUiThread
            setLoadingState(loading, message)
            if (showToast) {
                Toast.makeText(this, toastMsg, Toast.LENGTH_SHORT).show()
                // TODO: Pindah ke Activity/SurfaceView OpenGL ES layar permainan kamu di sini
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
