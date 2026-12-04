package com.jojo.psx

import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.os.Bundle
import android.util.TypedValue
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity

data class EmulatorConfig(
    val bilinearFiltering: Boolean = true,
    val frameskip: Int = 0,
    val soundEnabled: Boolean = true,
    val dithering: Boolean = true,
    val enhancedResolution: Boolean = false,
    val analogMode: Boolean = false
)

object EmulatorPrefs {
    private const val PREF_NAME = "psx_emulator_settings"

    fun load(context: Context): EmulatorConfig {
        val p = context.getSharedPreferences(PREF_NAME, Context.MODE_PRIVATE)
        return EmulatorConfig(
            bilinearFiltering = p.getBoolean("bilinear", true),
            frameskip = p.getInt("frameskip", 0),
            soundEnabled = p.getBoolean("sound", true),
            dithering = p.getBoolean("dithering", true),
            enhancedResolution = p.getBoolean("enhanced_res", false),
            analogMode = p.getBoolean("analog_mode", false)
        )
    }

    fun save(context: Context, cfg: EmulatorConfig) {
        context.getSharedPreferences(PREF_NAME, Context.MODE_PRIVATE)
            .edit()
            .putBoolean("bilinear", cfg.bilinearFiltering)
            .putInt("frameskip", cfg.frameskip)
            .putBoolean("sound", cfg.soundEnabled)
            .putBoolean("dithering", cfg.dithering)
            .putBoolean("enhanced_res", cfg.enhancedResolution)
            .putBoolean("analog_mode", cfg.analogMode)
            .apply()
    }

    fun syncToNative(cfg: EmulatorConfig) {
        runCatching {
            NativeCore.nativeApplyConfig(
                bilinear = if (cfg.bilinearFiltering) 1 else 0,
                frameskip = cfg.frameskip,
                soundEnabled = if (cfg.soundEnabled) 1 else 0,
                dithering = if (cfg.dithering) 1 else 0,
                enhancedRes = if (cfg.enhancedResolution) 1 else 0,
                analogMode = if (cfg.analogMode) 1 else 0
            )
        }
    }
}

class SettingsActivity : AppCompatActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val current = EmulatorPrefs.load(this)

        val scroll = ScrollView(this).apply {
            setBackgroundColor(Color.parseColor("#0F1117"))
        }

        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(24), dp(20), dp(24))
        }

        val header = TextView(this).apply {
            text = "Pengaturan PS1 ARM64"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 22f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, 0, 0, dp(16))
        }
        container.addView(header)

        fun makeSwitch(title: String, desc: String, checked: Boolean): Switch {
            val label = TextView(this).apply {
                text = "$title\n$desc"
                setTextColor(Color.parseColor("#CBD5E1"))
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
                setPadding(0, dp(10), 0, dp(4))
            }
            container.addView(label)
            return Switch(this).apply {
                isChecked = checked
                setTextColor(Color.WHITE)
                text = if (checked) "Aktif" else "Nonaktif"
                setOnCheckedChangeListener { _, isChecked ->
                    text = if (isChecked) "Aktif" else "Nonaktif"
                }
                container.addView(this)
            }
        }

        val swBilinear = makeSwitch(
            "Filter Tekstur Bilinear",
            "Menghaluskan piksel PS1 pada layar penuh",
            current.bilinearFiltering
        )
        val swFrameskip = makeSwitch(
            "Auto Frameskip",
            "Lewati frame otomatis jika FPS turun di bawah 60",
            current.frameskip > 0
        )
        val swSound = makeSwitch(
            "Audio OpenSL ES",
            "Suara efek & musik latar PS1",
            current.soundEnabled
        )
        val swDithering = makeSwitch(
            "PS1 Color Dithering",
            "Gradasi warna asli perangkat keras PlayStation 1",
            current.dithering
        )
        val swEnhanced = makeSwitch(
            "Enhanced Resolution (2x)",
            "Resolusi internal lebih tajam (matikan jika FPS turun)",
            current.enhancedResolution
        )
        val swAnalog = makeSwitch(
            "Mode DualShock Analog",
            "Matikan untuk JoJo's Bizarre Adventure (wajib Digital PS1)",
            current.analogMode
        )

        val saveBtn = Button(this).apply {
            text = "SIMPAN & SELESAI"
            isAllCaps = true
            typeface = Typeface.DEFAULT_BOLD
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#16A34A"))
            setPadding(dp(24), dp(16), dp(24), dp(16))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                topMargin = dp(24)
            }
            setOnClickListener {
                val updated = EmulatorConfig(
                    bilinearFiltering = swBilinear.isChecked,
                    frameskip = if (swFrameskip.isChecked) 1 else 0,
                    soundEnabled = swSound.isChecked,
                    dithering = swDithering.isChecked,
                    enhancedResolution = swEnhanced.isChecked,
                    analogMode = swAnalog.isChecked
                )
                EmulatorPrefs.save(this@SettingsActivity, updated)
                EmulatorPrefs.syncToNative(updated)
                Toast.makeText(this@SettingsActivity, "Pengaturan disimpan", Toast.LENGTH_SHORT).show()
                finish()
            }
        }
        container.addView(saveBtn)

        scroll.addView(container)
        setContentView(scroll)
    }

    private fun dp(value: Int): Int {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
    }
}
