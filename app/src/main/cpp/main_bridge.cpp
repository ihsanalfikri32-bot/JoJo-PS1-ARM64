#include <jni.h>
#include <string>
#include <atomic>
#include "ps1_engine.h"

static std::atomic<bool> g_running(false);
static std::string g_saveBaseDir;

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
    g_running = true;
    return env->NewStringUTF("OK");
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeUpdatePad(JNIEnv*, jobject, jint mask) {
    ps1_set_pad_mask(static_cast<uint16_t>(mask));
}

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
    ps1_shutdown();
}

}
