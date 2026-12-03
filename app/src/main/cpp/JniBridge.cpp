#include <jni.h>
#include <string>
#include "VideoDriver.h"
#include "GraphicsSettings.h"
#include "EngineState.h"
#include "CheatManager.h"

// Instance global engine yang dapat diakses oleh main loop & JNI UI Android
VideoDriver g_videoDriver;
GraphicsSettings g_graphicsSettings;
EngineState g_engineState;
CheatManager g_cheatManager;

extern "C" {

// --- 1. Video Driver (OpenGL ES 3.0 / Vulkan dengan Auto-Fallback) ---
JNIEXPORT jboolean JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeSwitchVideoDriver(JNIEnv* env, jobject thiz, jint driverIndex) {
    VideoBackend requested = (driverIndex == 1) ? VideoBackend::VULKAN : VideoBackend::OPENGL_ES3;
    bool ok = g_videoDriver.switchDriver(requested, nullptr);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeGetDriverError(JNIEnv* env, jobject thiz) {
    std::string err = g_videoDriver.getLastErrorMessage();
    return env->NewStringUTF(err.c_str());
}

// --- 2. Aspect Ratio & Texture Filter ---
JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeSetAspectRatio(JNIEnv* env, jobject thiz, jint ratioIndex) {
    if (ratioIndex >= 0 && ratioIndex <= 9) {
        g_graphicsSettings.setAspectRatio(static_cast<AspectRatioMode>(ratioIndex));
    }
}

JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeSetTextureFilter(JNIEnv* env, jobject thiz, jint filterIndex) {
    if (filterIndex >= 0 && filterIndex <= 7) {
        g_graphicsSettings.setTextureFilter(static_cast<TextureFilterMode>(filterIndex));
    }
}

// --- 3. Auto-Pause Settings & Dialog Konfirmasi Keluar ---
JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeOpenSettings(JNIEnv* env, jobject thiz) {
    g_engineState.openSettings();
}

JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeCloseSettings(JNIEnv* env, jobject thiz) {
    g_engineState.closeSettings();
}

JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeRequestExitGame(JNIEnv* env, jobject thiz) {
    g_engineState.requestExitGame();
}

JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeCancelExit(JNIEnv* env, jobject thiz) {
    g_engineState.cancelExit();
}

JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeConfirmExit(JNIEnv* env, jobject thiz) {
    g_engineState.confirmExit();
}

JNIEXPORT jboolean JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeIsPaused(JNIEnv* env, jobject thiz) {
    return g_engineState.isPaused() ? JNI_TRUE : JNI_FALSE;
}

// --- 4. Menu Cheats JoJo's Bizarre Adventure PS1 ---
JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeSetCheatRegion(JNIEnv* env, jobject thiz, jint regionIndex) {
    GameRegion reg = (regionIndex == 1) ? GameRegion::JPN_SLPS_02236 : GameRegion::USA_SLUS_01060;
    g_cheatManager.loadRegionCheats(reg);
    g_cheatManager.syncToCore();
}

JNIEXPORT jstring JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeGetCheatsJson(JNIEnv* env, jobject thiz) {
    std::string json = g_cheatManager.exportCheatsAsJson();
    return env->NewStringUTF(json.c_str());
}

JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeToggleCheat(JNIEnv* env, jobject thiz, jint cheatId, jboolean enabled) {
    g_cheatManager.toggleCheat(static_cast<int>(cheatId), enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeSetAllCheats(JNIEnv* env, jobject thiz, jboolean enabled) {
    g_cheatManager.setAllCheats(enabled == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_jojoport_ps1_NativeEngine_nativeImportChtFile(JNIEnv* env, jobject thiz, jstring path) {
    if (path == nullptr) return JNI_FALSE;
    const char* rawPath = env->GetStringUTFChars(path, nullptr);
    bool ok = g_cheatManager.importExternalCHT(rawPath);
    env->ReleaseStringUTFChars(path, rawPath);
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
