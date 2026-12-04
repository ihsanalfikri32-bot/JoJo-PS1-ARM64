package com.jojo.psx

import android.graphics.Color
import android.graphics.Typeface
import android.os.Bundle
import android.util.TypedValue
import android.view.Gravity
import android.view.View
import android.widget.AdapterView
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.Spinner
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity

class SettingsActivity : AppCompatActivity() {

    private lateinit var cfg: EmulatorConfig

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        cfg = EmulatorPrefs.load(this)
        buildSettingsUi()
    }

    private fun buildSettingsUi() {
        val scroll = ScrollView(this).apply {
            setBackgroundColor(Color.parseColor("#0F1117"))
        }

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(20), dp(20), dp(28))
        }

        val headerRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 0, 0, dp(16))
        }

        val title = TextView(this).apply {
            text = "⚙  Emulator Settings"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 22f)
            typeface = Typeface.DEFAULT_BOLD
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }

        val backBtn = Button(this).apply {
            text = "SELESAI"
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#2563EB"))
            setPadding(dp(18), dp(10), dp(18), dp(10))
            setOnClickListener { finish() }
        }

        headerRow.addView(title)
        headerRow.addView(backBtn)
        root.addView(headerRow)

        root.addView(createSectionHeader("VIDEO & OPENGL ES"))

        root.addView(createSwitchRow(
            title = "Widescreen Stretch (16:9)",
            subtitle = "Regangkan layar penuh (matikan untuk rasio PS1 4:3 asli)",
            initial = cfg.widescreenStretch
        ) { checked ->
            updateConfig(cfg.copy(widescreenStretch = checked))
        })

        root.addView(createSwitchRow(
            title = "Bilinear Texture Filter",
            subtitle = "Haluskan piksel (matikan untuk tampilan tajam retro)",
            initial = cfg.bilinearFilter
        ) { checked ->
            updateConfig(cfg.copy(bilinearFilter = checked))
        })

        root.addView(createSwitchRow(
            title = "Tampilkan FPS Counter",
            subtitle = "Tampilkan kecepatan frame di pojok kiri atas layar game",
            initial = cfg.showFps
        ) { checked ->
            updateConfig(cfg.copy(showFps = checked))
        })

        root.addView(createSpinnerRow(
            title = "Frame Skip",
            subtitle = "Gunakan 0 untuk 60 FPS penuh pada Helio G81 Ultra",
            options = listOf("0 (Full Speed / 60 FPS)", "1 Frame", "2 Frames"),
            selectedIndex = cfg.frameSkip.coerceIn(0, 2)
        ) { idx ->
            updateConfig(cfg.copy(frameSkip = idx))
        })

        root.addView(createSectionHeader("AUDIO (AAUDIO STEREO)"))

        root.addView(createSwitchRow(
            title = "Aktifkan Suara Game",
            subtitle = "Output audio stereo 44.1 kHz real-time",
            initial = cfg.audioEnabled
        ) { checked ->
            updateConfig(cfg.copy(audioEnabled = checked))
        })

        root.addView(createSliderRow(
            title = "Volume Audio",
            minVal = 0,
            maxVal = 100,
            initialVal = cfg.audioVolumePercent,
            unit = "%"
        ) { value ->
            updateConfig(cfg.copy(audioVolumePercent = value))
        })

        root.addView(createSectionHeader("KONTROL ANALOG & HUD"))

        root.addView(createSpinnerRow(
            title = "Mode Analog Stick",
            subtitle = "Hybrid direkomendasikan agar gerak menu & jurus JoJo responsif",
            options = listOf(
                "Digital 8-Arah (Fighting / JoJo)",
                "DualShock Analog Murni (LX/LY)",
                "Hybrid (Analog + 8-Arah)"
            ),
            selectedIndex = cfg.analogMode.coerceIn(0, 2)
        ) { idx ->
            updateConfig(cfg.copy(analogMode = idx))
        })

        root.addView(createSliderRow(
            title = "Analog Deadzone",
            minVal = 5,
            maxVal = 45,
            initialVal = cfg.analogDeadzonePercent,
            unit = "%"
        ) { value ->
            updateConfig(cfg.copy(analogDeadzonePercent = value))
        })

        root.addView(createSliderRow(
            title = "Transparansi Tombol HUD",
            minVal = 15,
            maxVal = 100,
            initialVal = cfg.hudOpacityPercent,
            unit = "%"
        ) { value ->
            updateConfig(cfg.copy(hudOpacityPercent = value))
        })

        root.addView(createSliderRow(
            title = "Ukuran Tombol & Analog",
            minVal = 75,
            maxVal = 130,
            initialVal = cfg.hudScalePercent,
            unit = "%"
        ) { value ->
            updateConfig(cfg.copy(hudScalePercent = value))
        })

        root.addView(createSwitchRow(
            title = "Getar Sentuhan (Haptic)",
            subtitle = "Getaran halus saat menekan tombol & analog",
            initial = cfg.hapticEnabled
        ) { checked ->
            updateConfig(cfg.copy(hapticEnabled = checked))
        })

        root.addView(createSectionHeader("SISTEM & BIOS"))

        val biosCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.parseColor("#181C26"))
            setPadding(dp(16), dp(14), dp(16), dp(14))
        }
        val biosTitle = TextView(this).apply {
            text = "BIOS PS1: SCPH1001.BIN (Tertanam Otomatis)"
            setTextColor(Color.parseColor("#4ADE80"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            typeface = Typeface.DEFAULT_BOLD
        }
        val biosSub = TextView(this).apply {
            text = "Player tidak perlu memasang BIOS manual. Memory Card tersimpan otomatis di penyimpanan internal aplikasi."
            setTextColor(Color.parseColor("#94A3B8"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            setPadding(0, dp(4), 0, 0)
        }
        biosCard.addView(biosTitle)
        biosCard.addView(biosSub)
        root.addView(biosCard)

        val btnRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(16), 0, 0)
        }

        val restartGameBtn = Button(this).apply {
            text = "RESTART GAME"
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#D97706"))
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                marginEnd = dp(8)
            }
            setOnClickListener {
                try {
                    NativeCore.nativeResetGame()
                    Toast.makeText(this@SettingsActivity, "Konsol PS1 di-restart.", Toast.LENGTH_SHORT).show()
                } catch (_: Throwable) {
                    Toast.makeText(this@SettingsActivity, "Belum ada game aktif.", Toast.LENGTH_SHORT).show()
                }
            }
        }

        val resetDefaultBtn = Button(this).apply {
            text = "RESET SETTINGS"
            setTextColor(Color.WHITE)
            setBackgroundColor(Color.parseColor("#475569"))
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                marginStart = dp(8)
            }
            setOnClickListener {
                cfg = EmulatorPrefs.resetToDefault(this@SettingsActivity)
                try {
                    EmulatorPrefs.syncToNative(cfg)
                } catch (_: Throwable) {
                }
                Toast.makeText(this@SettingsActivity, "Pengaturan dikembalikan ke default.", Toast.LENGTH_SHORT).show()
                recreate()
            }
        }

        btnRow.addView(restartGameBtn)
        btnRow.addView(resetDefaultBtn)
        root.addView(btnRow)

        scroll.addView(root)
        setContentView(scroll)
    }

    private fun updateConfig(newCfg: EmulatorConfig) {
        cfg = newCfg
        EmulatorPrefs.save(this, cfg)
        try {
            EmulatorPrefs.syncToNative(cfg)
        } catch (_: Throwable) {
        }
    }

    private fun createSectionHeader(label: String): TextView {
        return TextView(this).apply {
            text = label
            setTextColor(Color.parseColor("#60A5FA"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, dp(18), 0, dp(8))
        }
    }

    private fun createCardContainer(): LinearLayout {
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.parseColor("#181C26"))
            setPadding(dp(16), dp(12), dp(16), dp(12))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                bottomMargin = dp(8)
            }
        }
    }

    private fun createSwitchRow(
        title: String,
        subtitle: String,
        initial: Boolean,
        onChanged: (Boolean) -> Unit
    ): View {
        val card = createCardContainer().apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }

        val textCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                marginEnd = dp(12)
            }
        }

        val tvTitle = TextView(this).apply {
            text = title
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f)
            typeface = Typeface.DEFAULT_BOLD
        }
        val tvSub = TextView(this).apply {
            text = subtitle
            setTextColor(Color.parseColor("#94A3B8"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            setPadding(0, dp(2), 0, 0)
        }
        textCol.addView(tvTitle)
        textCol.addView(tvSub)

        val sw = Switch(this).apply {
            isChecked = initial
            setOnCheckedChangeListener { _, isChecked -> onChanged(isChecked) }
        }

        card.addView(textCol)
        card.addView(sw)
        return card
    }

    private fun createSliderRow(
        title: String,
        minVal: Int,
        maxVal: Int,
        initialVal: Int,
        unit: String,
        onChanged: (Int) -> Unit
    ): View {
        val card = createCardContainer()

        val topRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val tvTitle = TextView(this).apply {
            text = title
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f)
            typeface = Typeface.DEFAULT_BOLD
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        val tvVal = TextView(this).apply {
            text = "$initialVal$unit"
            setTextColor(Color.parseColor("#60A5FA"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            typeface = Typeface.DEFAULT_BOLD
        }
        topRow.addView(tvTitle)
        topRow.addView(tvVal)

        val seek = SeekBar(this).apply {
            max = maxVal - minVal
            progress = (initialVal - minVal).coerceIn(0, maxVal - minVal)
            setPadding(0, dp(8), 0, 0)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(sb: SeekBar?, progress: Int, fromUser: Boolean) {
                    val v = minVal + progress
                    tvVal.text = "$v$unit"
                    if (fromUser) onChanged(v)
                }
                override fun onStartTrackingTouch(sb: SeekBar?) {}
                override fun onStopTrackingTouch(sb: SeekBar?) {}
            })
        }

        card.addView(topRow)
        card.addView(seek)
        return card
    }

    private fun createSpinnerRow(
        title: String,
        subtitle: String,
        options: List<String>,
        selectedIndex: Int,
        onSelected: (Int) -> Unit
    ): View {
        val card = createCardContainer()

        val tvTitle = TextView(this).apply {
            text = title
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f)
            typeface = Typeface.DEFAULT_BOLD
        }
        val tvSub = TextView(this).apply {
            text = subtitle
            setTextColor(Color.parseColor("#94A3B8"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            setPadding(0, dp(2), 0, dp(8))
        }

        val spinner = Spinner(this).apply {
            adapter = ArrayAdapter(
                this@SettingsActivity,
                android.R.layout.simple_spinner_dropdown_item,
                options
            )
            var initialized = false
            setSelection(selectedIndex, false)
            onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
                override fun onItemSelected(parent: AdapterView<*>?, view: View?, pos: Int, id: Long) {
                    if (!initialized) {
                        initialized = true
                        return
                    }
                    onSelected(pos)
                }
                override fun onNothingSelected(parent: AdapterView<*>?) {}
            }
        }

        card.addView(tvTitle)
        card.addView(tvSub)
        card.addView(spinner)
        return card
    }

    private fun dp(value: Int): Int {
        return TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            value.toFloat(),
            resources.displayMetrics
        ).toInt()
    }
}
