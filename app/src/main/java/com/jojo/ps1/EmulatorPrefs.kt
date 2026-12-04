package com.jojo.psx

import android.content.Context

data class EmulatorConfig(
    val bilinearFiltering: Boolean = true,
    val frameskip: Int = 0,
    val soundEnabled: Boolean = true,
    val dithering: Boolean = true,
    val enhancedResolution: Boolean = false,
    val analogMode: Boolean = false,
    val vsCpuBot: Boolean = true,
    val botDifficulty: Int = 2,
    val hudOpacity: Int = 78
)

object EmulatorPrefs {
    private const val PREF_NAME = "psx_emulator_settings"
    private const val LAYOUT_PREF_NAME = "psx_hud_layout_v2"

    fun load(context: Context): EmulatorConfig {
        val p = context.getSharedPreferences(PREF_NAME, Context.MODE_PRIVATE)
        return EmulatorConfig(
            bilinearFiltering = p.getBoolean("bilinear", true),
            frameskip = p.getInt("frameskip", 0),
            soundEnabled = p.getBoolean("sound", true),
            dithering = p.getBoolean("dithering", true),
            enhancedResolution = p.getBoolean("enhanced_res", false),
            analogMode = p.getBoolean("analog_mode", false),
            vsCpuBot = p.getBoolean("vs_cpu_bot", true),
            botDifficulty = p.getInt("bot_difficulty", 2).coerceIn(0, 3),
            hudOpacity = p.getInt("hud_opacity", 78).coerceIn(20, 100)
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
            .putBoolean("vs_cpu_bot", cfg.vsCpuBot)
            .putInt("bot_difficulty", cfg.botDifficulty.coerceIn(0, 3))
            .putInt("hud_opacity", cfg.hudOpacity.coerceIn(20, 100))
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
                analogMode = if (cfg.analogMode) 1 else 0,
                vsCpuBot = if (cfg.vsCpuBot) 1 else 0,
                botDifficulty = cfg.botDifficulty.coerceIn(0, 3)
            )
        }
    }

    fun saveButtonPosition(context: Context, id: String, xRatio: Float, yRatio: Float) {
        context.getSharedPreferences(LAYOUT_PREF_NAME, Context.MODE_PRIVATE)
            .edit()
            .putFloat("${id}_x", xRatio.coerceIn(0.04f, 0.96f))
            .putFloat("${id}_y", yRatio.coerceIn(0.05f, 0.95f))
            .apply()
    }

    fun loadButtonPosition(context: Context, id: String): Pair<Float, Float>? {
        val p = context.getSharedPreferences(LAYOUT_PREF_NAME, Context.MODE_PRIVATE)
        if (!p.contains("${id}_x") || !p.contains("${id}_y")) return null
        return Pair(p.getFloat("${id}_x", 0.5f), p.getFloat("${id}_y", 0.5f))
    }

    fun resetButtonLayout(context: Context) {
        context.getSharedPreferences(LAYOUT_PREF_NAME, Context.MODE_PRIVATE)
            .edit()
            .clear()
            .apply()
    }
}
