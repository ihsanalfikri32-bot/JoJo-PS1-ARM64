#include <jni.h>
#include <android/log.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
#include "psx_bios_loader.h"

#define LOG_TAG "PSX_NATIVE_BRIDGE"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

std::mutex g_coreMutex;
bool g_biosReady = false;
std::string g_loadedRomPath;

// Buffer RAM BIOS 512 KB (terpetakan ke wilayah fisik 0x1FC00000 / KSEG1 0xBFC00000 di core PS1)
alignas(16) uint8_t g_psxBiosRam[psx::bios::kBiosSize] = {0};

bool EnsureBiosInitializedLocked() noexcept {
    if (g_biosReady) {
        return true;
    }
    if (!psx::bios::LoadEmbeddedBiosToBuffer(g_psxBiosRam, sizeof(g_psxBiosRam))) {
        LOGE("Inisialisasi BIOS tertanam gagal.");
        return false;
    }

    // =========================================================================
    // [INTEGRASI CORE PS1 KAMU]
    // Teruskan pointer `g_psxBiosRam` (524288 bytes) ke fungsi init CPU/MMU core
    // PS1 milikmu di sini. Contoh:
    //   psx_core_set_bios_memory(g_psxBiosRam, psx::bios::kBiosSize);
    //   psx_core_reset();
    // =========================================================================

    g_biosReady = true;
    LOGI("Core PS1 siap dengan BIOS tertanam (tanpa file BIOS eksternal).");
    return true;
}

bool ValidateRomFile(const std::string& path, std::uintmax_t& outSize) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        LOGE("Gagal membuka file ROM di path: %s", path.c_str());
        return false;
    }
    const std::streampos endPos = file.tellg();
    if (endPos <= 0) {
        LOGE("File ROM kosong atau tidak valid: %s", path.c_str());
        return false;
    }
    outSize = static_cast<std::uintmax_t>(endPos);
    return true;
}

} // namespace

// Akses helper C jika file C/C++ lain di core kamu butuh pointer BIOS secara langsung
extern "C" const uint8_t* psx_get_embedded_bios_ptr(void) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    if (!EnsureBiosInitializedLocked()) {
        return nullptr;
    }
    return g_psxBiosRam;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeInitCore(
        JNIEnv* /* env */,
        jobject /* thiz */) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    return EnsureBiosInitializedLocked() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeIsBiosReady(
        JNIEnv* /* env */,
        jobject /* thiz */) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    return EnsureBiosInitializedLocked() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeLoadGame(
        JNIEnv* env,
        jobject /* thiz */,
        jstring jRomPath) {
    if (jRomPath == nullptr) {
        LOGE("nativeLoadGame gagal: jRomPath null.");
        return JNI_FALSE;
    }

    const char* rawPath = env->GetStringUTFChars(jRomPath, nullptr);
    if (rawPath == nullptr) {
        LOGE("nativeLoadGame gagal: GetStringUTFChars mengembalikan nullptr.");
        return JNI_FALSE;
    }
    std::string romPath(rawPath);
    env->ReleaseStringUTFChars(jRomPath, rawPath);

    std::lock_guard<std::mutex> lock(g_coreMutex);

    // Pastikan BIOS tertanam sudah terpasang otomatis sebelum ROM dimuat
    if (!EnsureBiosInitializedLocked()) {
        return JNI_FALSE;
    }

    std::uintmax_t romSize = 0;
    if (!ValidateRomFile(romPath, romSize)) {
        return JNI_FALSE;
    }

    g_loadedRomPath = romPath;
    LOGI("Memuat ROM game: %s (%llu bytes)",
         g_loadedRomPath.c_str(),
         static_cast<unsigned long long>(romSize));

    // =========================================================================
    // [INTEGRASI CORE PS1 KAMU]
    // Panggil fungsi pemuat ROM & mulai loop emulasi di core PS1 kamu di sini.
    // Contoh:
    //   if (!psx_core_load_cdrom(g_loadedRomPath.c_str())) {
    //       return JNI_FALSE;
    //   }
    //   psx_core_start();
    // =========================================================================

    return JNI_TRUE;
}
