#include <jni.h>
#include <android/log.h>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
#include "psx_bios_loader.h"
#include "psx_renderer.h"

#define LOG_TAG "PSX_NATIVE_BRIDGE"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

std::mutex g_coreMutex;
bool g_biosReady = false;
std::string g_loadedRomPath;
std::string g_loadedRomTitle;
std::string g_loadedDiscSerial;
uint64_t g_loadedRomBytes = 0;
std::atomic<uint16_t> g_padStateMask{0};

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
    // [INTEGRASI CORE PS1 KAMU - TAHAP 1: MOUNT BIOS]
    // Teruskan pointer `g_psxBiosRam` (524288 bytes) ke CPU/MMU core PS1 kamu:
    //   psx_core_set_bios_memory(g_psxBiosRam, psx::bios::kBiosSize);
    //   psx_core_reset();
    // =========================================================================

    g_biosReady = true;
    LOGI("Core PS1 siap dengan BIOS tertanam (tanpa file BIOS eksternal).");
    return true;
}

std::string ExtractFileNameOnly(const std::string& path) {
    const size_t pos = path.find_last_of("/\\");
    return (pos == std::string::npos) ? path : path.substr(pos + 1);
}

// Mendeteksi Serial Game PS1 (contoh: SLUS-01060 / SLPS-02236) dari header CD-ROM BIN/ISO
std::string ProbePsxDiscSerial(std::ifstream& file, uint64_t fileSize) {
    const size_t scanBytes = static_cast<size_t>(std::min<uint64_t>(fileSize, 512 * 1024));
    if (scanBytes < 64) return "";

    std::vector<char> buf(scanBytes);
    file.seekg(0, std::ios::beg);
    if (!file.read(buf.data(), static_cast<std::streamsize>(scanBytes))) {
        return "";
    }

    const char* prefixes[] = {"SLUS_", "SLPS_", "SLPM_", "SCUS_", "SCES_", "SLES_", "SCPS_"};
    for (size_t i = 0; i + 11 < scanBytes; ++i) {
        for (const char* pfx : prefixes) {
            if (std::memcmp(&buf[i], pfx, 5) == 0 &&
                std::isdigit(static_cast<unsigned char>(buf[i + 5])) &&
                std::isdigit(static_cast<unsigned char>(buf[i + 6])) &&
                std::isdigit(static_cast<unsigned char>(buf[i + 7])) &&
                buf[i + 8] == '.' &&
                std::isdigit(static_cast<unsigned char>(buf[i + 9])) &&
                std::isdigit(static_cast<unsigned char>(buf[i + 10]))) {
                std::string id;
                id.append(pfx, 4);
                id.push_back('-');
                id.append(&buf[i + 5], 3);
                id.append(&buf[i + 9], 2);
                return id;
            }
        }
    }
    return "";
}

bool ValidateAndInspectRom(const std::string& path, uint64_t& outSize, std::string& outSerial) {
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
    outSize = static_cast<uint64_t>(endPos);
    outSerial = ProbePsxDiscSerial(file, outSize);
    return true;
}

} // namespace

extern "C" const uint8_t* psx_get_embedded_bios_ptr(void) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    if (!EnsureBiosInitializedLocked()) {
        return nullptr;
    }
    return g_psxBiosRam;
}

extern "C" uint16_t psx_get_pad_mask(void) {
    return g_padStateMask.load(std::memory_order_relaxed);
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

    if (!EnsureBiosInitializedLocked()) {
        return JNI_FALSE;
    }

    uint64_t romSize = 0;
    std::string discSerial;
    if (!ValidateAndInspectRom(romPath, romSize, discSerial)) {
        return JNI_FALSE;
    }

    g_loadedRomPath = romPath;
    g_loadedRomTitle = ExtractFileNameOnly(romPath);
    g_loadedDiscSerial = discSerial;
    g_loadedRomBytes = romSize;

    LOGI("Memuat ROM game: %s | Serial: %s (%llu bytes)",
         g_loadedRomTitle.c_str(),
         g_loadedDiscSerial.empty() ? "UNKNOWN" : g_loadedDiscSerial.c_str(),
         static_cast<unsigned long long>(romSize));

    // =========================================================================
    // [INTEGRASI CORE PS1 KAMU - TAHAP 2: LOAD DISC / CD-ROM]
    // Panggil fungsi pemuat ROM core PS1 kamu menggunakan `g_loadedRomPath.c_str()`
    // =========================================================================

    return JNI_TRUE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_jojo_psx_NativeCore_nativeGetLoadedGameTitle(
        JNIEnv* env,
        jobject /* thiz */) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    return env->NewStringUTF(g_loadedRomTitle.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeSetPadState(
        JNIEnv* /* env */,
        jobject /* thiz */,
        jint padMask) {
    g_padStateMask.store(static_cast<uint16_t>(padMask & 0xFFFF), std::memory_order_relaxed);
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeOnSurfaceCreated(
        JNIEnv* /* env */,
        jobject /* thiz */) {
    psx::render::OnSurfaceCreated();
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeOnSurfaceChanged(
        JNIEnv* /* env */,
        jobject /* thiz */,
        jint width,
        jint height) {
    psx::render::OnSurfaceChanged(static_cast<int>(width), static_cast<int>(height));
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeOnDrawFrame(
        JNIEnv* /* env */,
        jobject /* thiz */) {
    std::string titleCopy;
    std::string serialCopy;
    uint64_t bytesCopy = 0;
    bool biosOk = false;

    {
        std::lock_guard<std::mutex> lock(g_coreMutex);
        biosOk = g_biosReady;
        titleCopy = g_loadedRomTitle;
        serialCopy = g_loadedDiscSerial;
        bytesCopy = g_loadedRomBytes;
    }

    const uint16_t padMask = g_padStateMask.load(std::memory_order_relaxed);
    psx::render::RenderFrame(g_psxBiosRam, biosOk, titleCopy, serialCopy, bytesCopy, padMask);
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeStopGame(
        JNIEnv* /* env */,
        jobject /* thiz */) {
    g_padStateMask.store(0, std::memory_order_relaxed);
    LOGI("Sesi layar permainan dihentikan.");
}
