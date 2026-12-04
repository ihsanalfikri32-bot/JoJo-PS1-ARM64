package com.jojo.psx

import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.os.Bundle
import android.os.Environment
import android.util.TypedValue
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import java.io.File

class SettingsActivity : AppCompatActivity() {

    private lateinit var swVsCpuBot: Switch
    private lateinit var swBilinear: Switch
    private lateinit var swFrameskip: Switch
    private lateinit var swSound: Switch
    private lateinit var swDithering: Switch
    private lateinit var swEnhanced: Switch
    private lateinit var swAnalog: Switch
    private lateinit var diffDescText: TextView

    private val diffButtons = mutableListOf<Button>()
    private var selectedDifficulty: Int = 2
    private var selectedOpacity: Int = 78

    private val difficultyNames = listOf("MUDAH", "NORMAL", "SULIT", "NIGHTMARE")
    private val difficultyDescriptions = listOf(
        "MUDAH: AI santai, jarang bertahan, cocok untuk latihan kombo.",
        "NORMAL: AI seimbang, memanggil Stand dan menyerang bertahap.",
        "SULIT: AI agresif, dash cepat, kombo 3-hit, dan memakai Super Combo.",
        "NIGHTMARE: Refleks sangat cepat, membaca serangan Anda, bertahan rapat, dan sering mengeluarkan Super / Tandem."
    )

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val current = EmulatorPrefs.load(this)
        selectedOpacity = current.hudOpacity
        selectedDifficulty = current.botDifficulty.coerceIn(0, 3)

        val scroll = ScrollView(this).apply {
            setBackgroundColor(Color.parseColor("#090D16"))
        }

        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(18), dp(22), dp(18), dp(28))
        }

        val header = TextView(this).apply {
            text = "PENGATURAN & BOT AI"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 22f)
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            setPadding(0, 0, 0, dp(4))
        }
        container.addView(header)

        val subHeader = TextView(this).apply {
            text = "Semua perubahan otomatis langsung aktif saat kembali ke game"
            setTextColor(Color.parseColor("#94A3B8"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
            setPadding(0, 0, 0, dp(16))
        }
        container.addView(subHeader)

        fun makeGlassCard(title: String): LinearLayout {
            val card = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                background = createGlass3dCardDrawable()
                setPadding(dp(16), dp(14), dp(16), dp(16))
                layoutParams = LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                ).apply {
                    bottomMargin = dp(14)
                }
            }
            val cardTitle = TextView(this).apply {
                text = title
                setTextColor(Color.parseColor("#7DD3FC"))
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)
                typeface = Typeface.MONOSPACE
                paint.isFakeBoldText = true
                setPadding(0, 0, 0, dp(10))
            }
            card.addView(cardTitle)
            container.addView(card)
            return card
        }

        fun makeSwitchRow(parent: LinearLayout, title: String, desc: String, checked: Boolean): Switch {
            val row = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(0, dp(8), 0, dp(8))
            }
            val textCol = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                    rightMargin = dp(10)
                }
            }
            val tView = TextView(this).apply {
                text = title
                setTextColor(Color.WHITE)
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 14.5f)
                typeface = Typeface.DEFAULT_BOLD
            }
            val dView = TextView(this).apply {
                text = desc
                setTextColor(Color.parseColor("#94A3B8"))
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            }
            textCol.addView(tView)
            textCol.addView(dView)
            row.addView(textCol)

            val sw = Switch(this).apply {
                isChecked = checked
                setOnCheckedChangeListener { _, _ ->
                    persistCurrentUiState()
                }
            }
            row.addView(sw)
            parent.addView(row)
            return sw
        }

        // 1. Bot AI Versus Mode
        val botCard = makeGlassCard("BOT AI VERSUS MODE")

        swVsCpuBot = makeSwitchRow(
            botCard,
            "Aktifkan Bot AI di Versus Mode",
            "Bot hanya aktif saat ronde pertarungan dimulai dan tidak mengganggu menu pemilihan mode",
            current.vsCpuBot
        )

        val diffTitle = TextView(this).apply {
            text = "Tingkat Kesulitan Bot:"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, dp(10), 0, dp(8))
        }
        botCard.addView(diffTitle)

        val diffRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
        }

        diffButtons.clear()
        for (i in difficultyNames.indices) {
            val btn = Button(this).apply {
                text = difficultyNames[i]
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 11f)
                typeface = Typeface.MONOSPACE
                paint.isFakeBoldText = true
                setPadding(dp(4), dp(11), dp(4), dp(11))
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply {
                    if (i < difficultyNames.lastIndex) rightMargin = dp(6)
                }
                setOnClickListener {
                    selectedDifficulty = i
                    refreshDifficultyButtonsUi()
                    persistCurrentUiState()
                }
            }
            diffButtons.add(btn)
            diffRow.addView(btn)
        }
        botCard.addView(diffRow)

        diffDescText = TextView(this).apply {
            text = difficultyDescriptions[selectedDifficulty]
            setTextColor(Color.parseColor("#CBD5E1"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12f)
            setPadding(0, dp(10), 0, dp(4))
        }
        botCard.addView(diffDescText)

        val vsGuideText = TextView(this).apply {
            text = "Cara Pilih Lawan di VS Mode: Setelah memilih karakter 1P, ketuk tombol \"1P\" di bagian atas layar hingga berubah menjadi \"2P\" untuk memilih karakter lawan. Saat ronde mulai, kontrol otomatis kembali ke 1P."
            setTextColor(Color.parseColor("#93C5FD"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f)
            setPadding(0, dp(8), 0, 0)
        }
        botCard.addView(vsGuideText)

        refreshDifficultyButtonsUi()

        // 2. Kontrol Layar
        val hudCard = makeGlassCard("KONTROL LAYAR")

        val opacityLabel = TextView(this).apply {
            text = "Transparansi Tombol: ${current.hudOpacity}%"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, dp(4), 0, dp(6))
        }
        hudCard.addView(opacityLabel)

        val opacitySeek = SeekBar(this).apply {
            max = 80
            progress = (current.hudOpacity - 20).coerceIn(0, 80)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                    selectedOpacity = progress + 20
                    opacityLabel.text = "Transparansi Tombol: $selectedOpacity%"
                    if (fromUser) {
                        persistCurrentUiState()
                    }
                }
                override fun onStartTrackingTouch(seekBar: SeekBar?) {}
                override fun onStopTrackingTouch(seekBar: SeekBar?) {}
            })
        }
        hudCard.addView(opacitySeek)

        val layoutBtnRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(14), 0, 0)
        }
        val editHudBtn = Button(this).apply {
            text = "ATUR POSISI TOMBOL"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            background = create3dPixelButtonDrawable(Color.parseColor("#2563EB"), Color.parseColor("#1E3A8A"))
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1.3f).apply {
                rightMargin = dp(8)
            }
            setOnClickListener {
                persistCurrentUiState()
                val intent = Intent(this@SettingsActivity, GameActivity::class.java).apply {
                    putExtra(GameActivity.EXTRA_EDIT_HUD_LAYOUT, true)
                }
                startActivity(intent)
            }
        }
        val resetHudBtn = Button(this).apply {
            text = "RESET"
            setTextColor(Color.parseColor("#E2E8F0"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            background = create3dPixelButtonDrawable(Color.parseColor("#334155"), Color.parseColor("#0F172A"))
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.7f)
            setOnClickListener {
                EmulatorPrefs.resetButtonLayout(this@SettingsActivity)
                Toast.makeText(this@SettingsActivity, "Posisi tombol dikembalikan ke awal", Toast.LENGTH_SHORT).show()
            }
        }
        layoutBtnRow.addView(editHudBtn)
        layoutBtnRow.addView(resetHudBtn)
        hudCard.addView(layoutBtnRow)

        // 3. Grafis & Suara
        val gfxCard = makeGlassCard("GRAFIS & SUARA")
        swBilinear = makeSwitchRow(
            gfxCard,
            "Haluskan Gambar",
            "Membuat tampilan piksel lebih halus di layar penuh",
            current.bilinearFiltering
        )
        swFrameskip = makeSwitchRow(
            gfxCard,
            "Auto Frameskip",
            "Menjaga kecepatan game tetap stabil 60 FPS",
            current.frameskip > 0
        )
        swSound = makeSwitchRow(
            gfxCard,
            "Suara & Musik",
            "Efek suara pertarungan dan musik latar",
            current.soundEnabled
        )
        swDithering = makeSwitchRow(
            gfxCard,
            "Warna Klasik PS1",
            "Efek gradasi warna asli konsol PS1",
            current.dithering
        )
        swEnhanced = makeSwitchRow(
            gfxCard,
            "Resolusi Tajam (2x)",
            "Meningkatkan ketajaman grafis",
            current.enhancedResolution
        )
        swAnalog = makeSwitchRow(
            gfxCard,
            "Mode Stik Analog",
            "Biarkan mati agar tombol JoJo merespons normal",
            current.analogMode
        )

        // 4. Folder Penyimpanan Story Mode
        val saveCard = makeGlassCard("FOLDER SAVE DATA (GAME JOJO)")
        @Suppress("DEPRECATION")
        val jojoPath = File(Environment.getExternalStorageDirectory(), "Game JoJo").absolutePath
        val saveInfo = TextView(this).apply {
            text = "Lokasi Save Permanen:\n$jojoPath\n\nSemua progres Story Mode yang Anda simpan di dalam game otomatis ditulis ke card1.mcd dan .srm di folder tersebut."
            setTextColor(Color.parseColor("#CBD5E1"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
        }
        saveCard.addView(saveInfo)

        val saveBtn = Button(this).apply {
            text = "SIMPAN & KEMBALI"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 15f)
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            background = create3dPixelButtonDrawable(Color.parseColor("#16A34A"), Color.parseColor("#14532D"))
            setPadding(dp(20), dp(15), dp(20), dp(15))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply {
                topMargin = dp(6)
            }
            setOnClickListener {
                persistCurrentUiState()
                Toast.makeText(this@SettingsActivity, "Pengaturan disimpan", Toast.LENGTH_SHORT).show()
                finish()
            }
        }
        container.addView(saveBtn)

        scroll.addView(container)
        setContentView(scroll)
    }

    private fun refreshDifficultyButtonsUi() {
        for (i in diffButtons.indices) {
            val active = (i == selectedDifficulty)
            val face = when {
                !active -> Color.parseColor("#1E293B")
                i == 0 -> Color.parseColor("#16A34A")
                i == 1 -> Color.parseColor("#2563EB")
                i == 2 -> Color.parseColor("#D97706")
                else -> Color.parseColor("#DC2626")
            }
            val lip = when {
                !active -> Color.parseColor("#0F172A")
                i == 0 -> Color.parseColor("#14532D")
                i == 1 -> Color.parseColor("#1E3A8A")
                i == 2 -> Color.parseColor("#78350F")
                else -> Color.parseColor("#7F1D1D")
            }
            diffButtons[i].background = create3dPixelButtonDrawable(face, lip)
            diffButtons[i].setTextColor(if (active) Color.WHITE else Color.parseColor("#94A3B8"))
        }
        diffDescText.text = difficultyDescriptions[selectedDifficulty]
    }

    private fun persistCurrentUiState() {
        val updated = EmulatorConfig(
            bilinearFiltering = swBilinear.isChecked,
            frameskip = if (swFrameskip.isChecked) 1 else 0,
            soundEnabled = swSound.isChecked,
            dithering = swDithering.isChecked,
            enhancedResolution = swEnhanced.isChecked,
            analogMode = swAnalog.isChecked,
            vsCpuBot = swVsCpuBot.isChecked,
            botDifficulty = selectedDifficulty,
            hudOpacity = selectedOpacity
        )
        EmulatorPrefs.save(this, updated)
        EmulatorPrefs.syncToNative(updated)
    }

    private fun createGlass3dCardDrawable(): LayerDrawable {
        val shadow = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(10).toFloat()
            setColor(Color.parseColor("#04070D"))
        }
        val glassBody = GradientDrawable(
            GradientDrawable.Orientation.TOP_BOTTOM,
            intArrayOf(
                Color.parseColor("#24314A"),
                Color.parseColor("#141C2E")
            )
        ).apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(10).toFloat()
            setStroke(dp(1), Color.parseColor("#475569"))
        }
        return LayerDrawable(arrayOf(shadow, glassBody)).apply {
            setLayerInset(1, 0, 0, 0, dp(4))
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
            setStroke(dp(1), Color.argb(120, 255, 255, 255))
        }
        return LayerDrawable(arrayOf(lip, face)).apply {
            setLayerInset(1, 0, 0, 0, dp(4))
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
