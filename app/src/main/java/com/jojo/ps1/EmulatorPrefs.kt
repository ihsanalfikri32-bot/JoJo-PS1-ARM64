package com.jojo.psx

import android.content.Context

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
