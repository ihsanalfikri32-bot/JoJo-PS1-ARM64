package com.jojo.psx

import android.content.Context

data class EmulatorConfig(
    val widescreenStretch: Boolean = false,
    val bilinearFilter: Boolean = false,
    val showFps: Boolean = true,
    val frameSkip: Int = 0,
    val audioEnabled: Boolean = true,
    val audioVolumePercent: Int = 100,
    val analogMode: Int = 2,
    val analogDeadzonePercent: Int = 20,
    val hudOpacityPercent: Int = 75,
    val hudScalePercent: Int = 100,
    val hapticEnabled: Boolean = true
)

object EmulatorPrefs {
    private const val PREFS_NAME = "psx_emulator_settings"

    fun load(context: Context): EmulatorConfig {
        val p = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
        return EmulatorConfig(
            widescreenStretch = p.getBoolean("widescreen_stretch", false),
            bilinearFilter = p.getBoolean("bilinear_filter", false),
            showFps = p.getBoolean("show_fps", true),
            frameSkip = p.getInt("frame_skip", 0).coerceIn(0, 4),
            audioEnabled = p.getBoolean("audio_enabled", true),
            audioVolumePercent = p.getInt("audio_volume", 100).coerceIn(0, 100),
            analogMode = p.getInt("analog_mode", 2).coerceIn(0, 2),
            analogDeadzonePercent = p.getInt("analog_deadzone", 20).coerceIn(5, 45),
            hudOpacityPercent = p.getInt("hud_opacity", 75).coerceIn(15, 100),
            hudScalePercent = p.getInt("hud_scale", 100).coerceIn(75, 130),
            hapticEnabled = p.getBoolean("haptic_enabled", true)
        )
    }

    fun save(context: Context, cfg: EmulatorConfig) {
        context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).edit()
            .putBoolean("widescreen_stretch", cfg.widescreenStretch)
            .putBoolean("bilinear_filter", cfg.bilinearFilter)
            .putBoolean("show_fps", cfg.showFps)
            .putInt("frame_skip", cfg.frameSkip)
            .putBoolean("audio_enabled", cfg.audioEnabled)
            .putInt("audio_volume", cfg.audioVolumePercent)
            .putInt("analog_mode", cfg.analogMode)
            .putInt("analog_deadzone", cfg.analogDeadzonePercent)
            .putInt("hud_opacity", cfg.hudOpacityPercent)
            .putInt("hud_scale", cfg.hudScalePercent)
            .putBoolean("haptic_enabled", cfg.hapticEnabled)
            .apply()
    }

    fun resetToDefault(context: Context): EmulatorConfig {
        val def = EmulatorConfig()
        save(context, def)
        return def
    }

    fun syncToNative(cfg: EmulatorConfig) {
        NativeCore.nativeApplySettings(
            widescreenStretch = cfg.widescreenStretch,
            bilinearFilter = cfg.bilinearFilter,
            audioEnabled = cfg.audioEnabled,
            audioVolume = cfg.audioVolumePercent / 100f,
            analogMode = cfg.analogMode,
            frameSkip = cfg.frameSkip
        )
    }
}
