package com.jojo.psx

import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.os.Bundle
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

class SettingsActivity : AppCompatActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val current = EmulatorPrefs.load(this)

        val scroll = ScrollView(this).apply {
            setBackgroundColor(Color.parseColor("#090D16"))
        }

        val container = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(18), dp(22), dp(18), dp(28))
        }

        val header = TextView(this).apply {
            text = "PENGATURAN"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 22f)
            typeface = Typeface.MONOSPACE
            paint.isFakeBoldText = true
            setPadding(0, 0, 0, dp(4))
        }
        container.addView(header)

        val subHeader = TextView(this).apply {
            text = "Atur tombol, cheat game, dan kualitas gambar"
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
            }
            row.addView(sw)
            parent.addView(row)
            return sw
        }

        val hudCard = makeGlassCard("KONTROL & TOMBOL LAYAR")

        val opacityLabel = TextView(this).apply {
            text = "Transparansi Tombol: ${current.hudOpacity}%"
            setTextColor(Color.WHITE)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
            typeface = Typeface.DEFAULT_BOLD
            setPadding(0, dp(2), 0, dp(6))
        }
        hudCard.addView(opacityLabel)

        var selectedOpacity = current.hudOpacity
        val opacitySeek = SeekBar(this).apply {
            max = 80
            progress = (current.hudOpacity - 20).coerceIn(0, 80)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                    selectedOpacity = progress + 20
                    opacityLabel.text = "Transparansi Tombol: $selectedOpacity%"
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

        val cheatCard = makeGlassCard("MENU CHEAT")
        val swInfHp = makeSwitchRow(
            cheatCard,
            "Darah Penuh (Infinite HP)",
            "Darah Player 1 tidak pernah berkurang",
            current.cheatInfHp
        )
        val swInfStand = makeSwitchRow(
            cheatCard,
            "Stand Gauge Penuh",
            "Energi Stand selalu penuh saat bertarung",
            current.cheatInfStand
        )
        val swMaxSuper = makeSwitchRow(
            cheatCard,
            "Super Combo Penuh",
            "Bisa mengeluarkan jurus Super kapan saja",
            current.cheatMaxSuper
        )
        val swInfTime = makeSwitchRow(
            cheatCard,
            "Waktu Tak Terbatas",
            "Waktu ronde selalu di angka 99",
            current.cheatInfTime
        )
        val swUnlockAll = makeSwitchRow(
            cheatCard,
            "Buka Semua Karakter & Mode",
            "Membuka karakter rahasia dan galeri",
            current.cheatUnlockAll
        )

        val gfxCard = makeGlassCard("GRAFIS & SUARA")
        val swBilinear = makeSwitchRow(
            gfxCard,
            "Haluskan Gambar",
            "Membuat tampilan piksel lebih halus di layar penuh",
            current.bilinearFiltering
        )
        val swFrameskip = makeSwitchRow(
            gfxCard,
            "Auto Frameskip",
            "Menjaga kecepatan game tetap stabil 60 FPS",
            current.frameskip > 0
        )
        val swSound = makeSwitchRow(
            gfxCard,
            "Suara & Musik",
            "Efek suara pertarungan dan musik latar",
            current.soundEnabled
        )
        val swDithering = makeSwitchRow(
            gfxCard,
            "Warna Klasik PS1",
            "Efek gradasi warna asli konsol PS1",
            current.dithering
        )
        val swEnhanced = makeSwitchRow(
            gfxCard,
            "Resolusi Tajam (2x)",
            "Meningkatkan ketajaman grafis 3D",
            current.enhancedResolution
        )
        val swAnalog = makeSwitchRow(
            gfxCard,
            "Mode Stik Analog",
            "Biarkan mati agar tombol JoJo merespons normal",
            current.analogMode
        )

        val saveCard = makeGlassCard("PENYIMPANAN STORY")
        val saveInfo = TextView(this).apply {
            text = "Memory Card Otomatis Aktif.\nSemua progres Story Mode yang kamu save di dalam game otomatis tersimpan permanen di memori aplikasi."
            setTextColor(Color.parseColor("#CBD5E1"))
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f)
        }
        saveCard.addView(saveInfo)

        val saveBtn = Button(this).apply {
            text = "SIMPAN PENGATURAN"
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
                val updated = EmulatorConfig(
                    bilinearFiltering = swBilinear.isChecked,
                    frameskip = if (swFrameskip.isChecked) 1 else 0,
                    soundEnabled = swSound.isChecked,
                    dithering = swDithering.isChecked,
                    enhancedResolution = swEnhanced.isChecked,
                    analogMode = swAnalog.isChecked,
                    hudOpacity = selectedOpacity,
                    cheatInfHp = swInfHp.isChecked,
                    cheatInfStand = swInfStand.isChecked,
                    cheatMaxSuper = swMaxSuper.isChecked,
                    cheatInfTime = swInfTime.isChecked,
                    cheatUnlockAll = swUnlockAll.isChecked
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

    private fun createGlass3dCardDrawable(): LayerDrawable {
        val shadow = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(10f).toFloat()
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
            cornerRadius = dp(10f).toFloat()
            setStroke(dp(1), Color.parseColor("#475569"))
        }
        return LayerDrawable(arrayOf(shadow, glassBody)).apply {
            setLayerInset(1, 0, 0, 0, dp(4))
        }
    }

    private fun create3dPixelButtonDrawable(faceColor: Int, lipColor: Int): LayerDrawable {
        val lip = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(8f).toFloat()
            setColor(lipColor)
        }
        val face = GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = dp(8f).toFloat()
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
