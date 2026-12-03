#include <jni.h>
#include <string>
#include <atomic>
#include <chrono>
#include <android/native_window_jni.h>
#include "ps1_engine.h"

static std::atomic<bool> g_running(false);
static std::atomic<float> g_currentFps(60.0f);
static std::string g_saveBaseDir;

static int g_fpsFrameCount = 0;
static std::chrono::steady_clock::time_point g_fpsLastTime;

static void updateFpsCounter() {
    auto now = std::chrono::steady_clock::now();
    if (g_fpsFrameCount == 0) {
        g_fpsLastTime = now;
    }
    if (++g_fpsFrameCount >= 15) {
        double elapsedSec = std::chrono::duration<double>(now - g_fpsLastTime).count();
        if (elapsedSec > 0.001) {
            float instantFps = static_cast<float>(g_fpsFrameCount / elapsedSec);
            if (instantFps > 120.0f) instantFps = 120.0f;
            float prev = g_currentFps.load();
            g_currentFps.store(prev * 0.4f + instantFps * 0.6f);
        }
        g_fpsFrameCount = 0;
        g_fpsLastTime = now;
    }
}

extern "C" {

JNIEXPORT jstring JNICALL
Java_com_jojo_ps1_MainActivity_nativeLoadAndStart(
        JNIEnv* env, jobject, jstring romPath, jstring saveDir) {
    const char* cRom = env->GetStringUTFChars(romPath, nullptr);
    const char* cSave = env->GetStringUTFChars(saveDir, nullptr);

    std::string rom(cRom);
    g_saveBaseDir = std::string(cSave);

    env->ReleaseStringUTFChars(romPath, cRom);
    env->ReleaseStringUTFChars(saveDir, cSave);

    std::string err = ps1_init(rom, g_saveBaseDir);
    if (!err.empty()) {
        return env->NewStringUTF(err.c_str());
    }
    g_fpsFrameCount = 0;
    g_currentFps.store(60.0f);
    g_running = true;
    return env->NewStringUTF("OK");
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetVideoConfig(
        JNIEnv*, jobject, jint filterMode, jboolean crtScanline, jint aspectMode) {
    video_set_config(filterMode, crtScanline == JNI_TRUE, aspectMode);
}

JNIEXPORT jfloat JNICALL
Java_com_jojo_ps1_MainActivity_nativeGetFps(JNIEnv*, jobject) {
    return g_currentFps.load();
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeUpdatePad(JNIEnv*, jobject, jint mask) {
    ps1_set_pad_mask(static_cast<uint16_t>(mask));
}

// OpenGL ES 3.0 Lifecycle
JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeOnSurfaceCreated(JNIEnv*, jobject) {
    gles3_init();
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeOnSurfaceChanged(JNIEnv*, jobject, jint w, jint h) {
    gles3_resize(w, h);
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeOnDrawFrame(JNIEnv*, jobject) {
    if (!g_running) return;
    ps1_step_frame();
    int fbW = 320, fbH = 240;
    const uint32_t* fb = ps1_get_framebuffer(fbW, fbH);
    gles3_render_frame(fb, fbW, fbH);
    updateFpsCounter();
}

// Vulkan Lifecycle
JNIEXPORT jboolean JNICALL
Java_com_jojo_ps1_MainActivity_nativeVkOnSurfaceCreated(JNIEnv* env, jobject, jobject surface) {
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win) return JNI_FALSE;
    bool ok = vk_init(win);
    ANativeWindow_release(win);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeVkOnSurfaceChanged(JNIEnv*, jobject, jint w, jint h) {
    vk_resize(w, h);
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeVkRenderFrame(JNIEnv*, jobject) {
    if (!g_running) return;
    ps1_step_frame();
    int fbW = 320, fbH = 240;
    const uint32_t* fb = ps1_get_framebuffer(fbW, fbH);
    vk_render_frame(fb, fbW, fbH);
    updateFpsCounter();
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeVkOnSurfaceDestroyed(JNIEnv*, jobject) {
    vk_shutdown();
}

JNIEXPORT jboolean JNICALL
Java_com_jojo_ps1_MainActivity_nativeSaveState(JNIEnv*, jobject) {
    if (g_saveBaseDir.empty()) return JNI_FALSE;
    return ps1_save_state(g_saveBaseDir + "/states/quicksave.state") ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_jojo_ps1_MainActivity_nativeLoadState(JNIEnv*, jobject) {
    if (g_saveBaseDir.empty()) return JNI_FALSE;
    return ps1_load_state(g_saveBaseDir + "/states/quicksave.state") ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeFlushSaves(JNIEnv*, jobject) {
    ps1_flush_saves();
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeStop(JNIEnv*, jobject) {
    g_running = false;
    vk_shutdown();
    gles3_shutdown();
    ps1_shutdown();
}

}
