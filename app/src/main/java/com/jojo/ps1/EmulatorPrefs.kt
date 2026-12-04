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
    val hudOpacity: Int = 78,
    val cheatInfHp: Boolean = false,
    val cheatInfStand: Boolean = false,
    val cheatMaxSuper: Boolean = false,
    val cheatInfTime: Boolean = false,
    val cheatUnlockAll: Boolean = false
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
            hudOpacity = p.getInt("hud_opacity", 78).coerceIn(20, 100),
            cheatInfHp = p.getBoolean("cheat_inf_hp", false),
            cheatInfStand = p.getBoolean("cheat_inf_stand", false),
            cheatMaxSuper = p.getBoolean("cheat_max_super", false),
            cheatInfTime = p.getBoolean("cheat_inf_time", false),
            cheatUnlockAll = p.getBoolean("cheat_unlock_all", false)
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
            .putInt("hud_opacity", cfg.hudOpacity.coerceIn(20, 100))
            .putBoolean("cheat_inf_hp", cfg.cheatInfHp)
            .putBoolean("cheat_inf_stand", cfg.cheatInfStand)
            .putBoolean("cheat_max_super", cfg.cheatMaxSuper)
            .putBoolean("cheat_inf_time", cfg.cheatInfTime)
            .putBoolean("cheat_unlock_all", cfg.cheatUnlockAll)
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
                vsCpuBot = if (cfg.vsCpuBot) 1 else 0
            )
            NativeCore.nativeSetCheats(
                infHp = cfg.cheatInfHp,
                infStand = cfg.cheatInfStand,
                maxSuper = cfg.cheatMaxSuper,
                infTime = cfg.cheatInfTime,
                unlockAll = cfg.cheatUnlockAll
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
