#include <jni.h>
#include <android/log.h>
#include <dlfcn.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include "libretro_minimal.h"
#include "psx_audio.h"
#include "psx_bios_loader.h"
#include "psx_renderer.h"

#define LOG_TAG "PSX_LIBRETRO_HOST"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

struct LibretroCoreApi {
    void* handle = nullptr;
    unsigned (*retro_api_version)(void) = nullptr;
    void (*retro_init)(void) = nullptr;
    void (*retro_deinit)(void) = nullptr;
    void (*retro_set_environment)(retro_environment_t) = nullptr;
    void (*retro_set_video_refresh)(retro_video_refresh_t) = nullptr;
    void (*retro_set_audio_sample)(retro_audio_sample_t) = nullptr;
    void (*retro_set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
    void (*retro_set_input_poll)(retro_input_poll_t) = nullptr;
    void (*retro_set_input_state)(retro_input_state_t) = nullptr;
    void (*retro_set_controller_port_device)(unsigned, unsigned) = nullptr;
    void (*retro_reset)(void) = nullptr;
    void (*retro_run)(void) = nullptr;
    bool (*retro_load_game)(const struct retro_game_info*) = nullptr;
    void (*retro_unload_game)(void) = nullptr;
    void (*retro_get_system_av_info)(struct retro_system_av_info*) = nullptr;
};

std::mutex g_coreMutex;
LibretroCoreApi g_core;
bool g_coreInitialized = false;
bool g_gameRunning = false;

std::string g_systemDir;
std::string g_saveDir;
std::string g_loadedRomPath;
std::string g_loadedRomTitle;
std::string g_lastError;

std::atomic<uint16_t> g_padMask{0};
std::atomic<int16_t> g_analogX{0};
std::atomic<int16_t> g_analogY{0};
std::atomic<int> g_analogMode{2};
std::atomic<int> g_frameSkip{0};

void CoreLogCallback(enum retro_log_level level, const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (level == RETRO_LOG_ERROR) {
        LOGE("[CORE] %s", buf);
    } else if (level == RETRO_LOG_WARN) {
        LOGW("[CORE] %s", buf);
    } else {
        LOGI("[CORE] %s", buf);
    }
}

bool CoreEnvironmentCallback(unsigned cmd, void* data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: {
            if (data != nullptr) {
                *static_cast<const char**>(data) = g_systemDir.c_str();
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY: {
            if (data != nullptr) {
                *static_cast<const char**>(data) = g_saveDir.c_str();
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            if (data != nullptr) {
                const auto fmt = *static_cast<const enum retro_pixel_format*>(data);
                psx::render::SetPixelFormat(fmt);
                LOGI("Core memilih pixel format: %d", static_cast<int>(fmt));
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
            if (data != nullptr) {
                static_cast<struct retro_log_callback*>(data)->log = CoreLogCallback;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_CAN_DUPE: {
            if (data != nullptr) {
                *static_cast<bool*>(data) = true;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_OVERSCAN: {
            if (data != nullptr) {
                *static_cast<bool*>(data) = false;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            if (data == nullptr) return false;
            auto* var = static_cast<struct retro_variable*>(data);
            if (var->key == nullptr) return false;

            const std::string key(var->key);
            if (key == "pcsx_rearmed_bios") {
                var->value = "auto";
                return true;
            }
            if (key == "pcsx_rearmed_pad1type") {
                const int mode = g_analogMode.load(std::memory_order_relaxed);
                var->value = (mode == 0) ? "default" : "analog";
                return true;
            }
            if (key == "pcsx_rearmed_frameskip") {
                static char skipStr[8];
                std::snprintf(skipStr, sizeof(skipStr), "%d", g_frameSkip.load(std::memory_order_relaxed));
                var->value = skipStr;
                return true;
            }
            if (key == "pcsx_rearmed_drc") {
                var->value = "enabled";
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: {
            if (data != nullptr) {
                *static_cast<bool*>(data) = false;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
            if (data != nullptr) {
                const auto* info = static_cast<const struct retro_system_av_info*>(data);
                const int sr = static_cast<int>(info->timing.sample_rate);
                if (sr > 0) {
                    psx::audio::InitAudio(sr);
                }
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_VARIABLES:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
        case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
        case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
        case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
        case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
        case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
        case RETRO_ENVIRONMENT_SET_GEOMETRY:
            return true;
        default:
            return false;
    }
}

void CoreVideoRefreshCallback(const void* data, unsigned width, unsigned height, size_t pitch) {
    if (data != nullptr) {
        psx::render::SubmitCoreFrame(data, width, height, pitch);
    }
}

void CoreAudioSampleCallback(int16_t left, int16_t right) {
    const int16_t pair[2] = {left, right};
    psx::audio::PushStereoFrames(pair, 1);
}

size_t CoreAudioSampleBatchCallback(const int16_t* data, size_t frames) {
    psx::audio::PushStereoFrames(data, frames);
    return frames;
}

void CoreInputPollCallback(void) {}

int16_t CoreInputStateCallback(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port != 0) return 0;

    const uint16_t mask = g_padMask.load(std::memory_order_relaxed);
    const int mode = g_analogMode.load(std::memory_order_relaxed);

    if (device == RETRO_DEVICE_ANALOG) {
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT && mode != 0) {
            if (id == RETRO_DEVICE_ID_ANALOG_X) return g_analogX.load(std::memory_order_relaxed);
            if (id == RETRO_DEVICE_ID_ANALOG_Y) return g_analogY.load(std::memory_order_relaxed);
        }
        return 0;
    }

    if (device == RETRO_DEVICE_JOYPAD) {
        switch (id) {
            case RETRO_DEVICE_ID_JOYPAD_B:      return (mask & psx::render::PAD_CROSS) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_A:      return (mask & psx::render::PAD_CIRCLE) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_Y:      return (mask & psx::render::PAD_SQUARE) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_X:      return (mask & psx::render::PAD_TRIANGLE) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_L:      return (mask & psx::render::PAD_L1) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_R:      return (mask & psx::render::PAD_R1) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_L2:     return (mask & psx::render::PAD_L2) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_R2:     return (mask & psx::render::PAD_R2) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_SELECT: return (mask & psx::render::PAD_SELECT) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_START:  return (mask & psx::render::PAD_START) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_L3:     return (mask & psx::render::PAD_L3) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_R3:     return (mask & psx::render::PAD_R3) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_UP:     return (mask & psx::render::PAD_UP) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_DOWN:   return (mask & psx::render::PAD_DOWN) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_LEFT:   return (mask & psx::render::PAD_LEFT) ? 1 : 0;
            case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return (mask & psx::render::PAD_RIGHT) ? 1 : 0;
            default: return 0;
        }
    }

    return 0;
}

template <typename T>
bool LoadSymbol(void* handle, const char* name, T& outFn) {
    outFn = reinterpret_cast<T>(dlsym(handle, name));
    if (outFn == nullptr) {
        g_lastError = std::string("Simbol Libretro tidak ditemukan: ") + name;
        LOGE("%s", g_lastError.c_str());
        return false;
    }
    return true;
}

bool LoadLibretroCoreLocked() {
    if (g_core.handle != nullptr) {
        return true;
    }

    void* handle = dlopen("libpcsx_rearmed.so", RTLD_LAZY | RTLD_LOCAL);
    if (handle == nullptr) {
        const char* err = dlerror();
        g_lastError = std::string("dlopen libpcsx_rearmed.so gagal: ") + (err ? err : "unknown");
        LOGE("%s", g_lastError.c_str());
        return false;
    }

    LibretroCoreApi api;
    api.handle = handle;
    const bool ok =
        LoadSymbol(handle, "retro_api_version", api.retro_api_version) &&
        LoadSymbol(handle, "retro_init", api.retro_init) &&
        LoadSymbol(handle, "retro_deinit", api.retro_deinit) &&
        LoadSymbol(handle, "retro_set_environment", api.retro_set_environment) &&
        LoadSymbol(handle, "retro_set_video_refresh", api.retro_set_video_refresh) &&
        LoadSymbol(handle, "retro_set_audio_sample", api.retro_set_audio_sample) &&
        LoadSymbol(handle, "retro_set_audio_sample_batch", api.retro_set_audio_sample_batch) &&
        LoadSymbol(handle, "retro_set_input_poll", api.retro_set_input_poll) &&
        LoadSymbol(handle, "retro_set_input_state", api.retro_set_input_state) &&
        LoadSymbol(handle, "retro_set_controller_port_device", api.retro_set_controller_port_device) &&
        LoadSymbol(handle, "retro_reset", api.retro_reset) &&
        LoadSymbol(handle, "retro_run", api.retro_run) &&
        LoadSymbol(handle, "retro_load_game", api.retro_load_game) &&
        LoadSymbol(handle, "retro_unload_game", api.retro_unload_game) &&
        LoadSymbol(handle, "retro_get_system_av_info", api.retro_get_system_av_info);

    if (!ok) {
        dlclose(handle);
        return false;
    }

    g_core = api;
    g_core.retro_set_environment(CoreEnvironmentCallback);
    g_core.retro_set_video_refresh(CoreVideoRefreshCallback);
    g_core.retro_set_audio_sample(CoreAudioSampleCallback);
    g_core.retro_set_audio_sample_batch(CoreAudioSampleBatchCallback);
    g_core.retro_set_input_poll(CoreInputPollCallback);
    g_core.retro_set_input_state(CoreInputStateCallback);
    g_core.retro_init();

    g_lastError.clear();
    LOGI("Core PS1 libpcsx_rearmed.so berhasil dimuat (API v%u).", g_core.retro_api_version());
    return true;
}

std::string ExtractFileNameOnly(const std::string& path) {
    const size_t pos = path.find_last_of("/\\");
    return (pos == std::string::npos) ? path : path.substr(pos + 1);
}

} // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_jojo_psx_NativeCore_nativeGetLastError(
        JNIEnv* env,
        jobject /* thiz */) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    return env->NewStringUTF(g_lastError.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeInitCore(
        JNIEnv* env,
        jobject /* thiz */,
        jstring jSystemDir,
        jstring jSaveDir) {
    if (jSystemDir == nullptr || jSaveDir == nullptr) {
        return JNI_FALSE;
    }

    const char* rawSys = env->GetStringUTFChars(jSystemDir, nullptr);
    const char* rawSave = env->GetStringUTFChars(jSaveDir, nullptr);
    if (rawSys == nullptr || rawSave == nullptr) {
        if (rawSys) env->ReleaseStringUTFChars(jSystemDir, rawSys);
        if (rawSave) env->ReleaseStringUTFChars(jSaveDir, rawSave);
        return JNI_FALSE;
    }

    std::string sysPath(rawSys);
    std::string savePath(rawSave);
    env->ReleaseStringUTFChars(jSystemDir, rawSys);
    env->ReleaseStringUTFChars(jSaveDir, rawSave);

    std::lock_guard<std::mutex> lock(g_coreMutex);
    g_systemDir = sysPath;
    g_saveDir = savePath;
    mkdir(g_saveDir.c_str(), 0755);

    if (!psx::bios::EnsureEmbeddedBiosInstalledToDir(g_systemDir)) {
        g_lastError = "Gagal menulis BIOS tertanam SCPH1001.BIN ke storage internal.";
        LOGE("%s", g_lastError.c_str());
        return JNI_FALSE;
    }

    if (!LoadLibretroCoreLocked()) {
        return JNI_FALSE;
    }

    g_coreInitialized = true;
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeLoadGame(
        JNIEnv* env,
        jobject /* thiz */,
        jstring jRomPath) {
    if (jRomPath == nullptr) return JNI_FALSE;

    const char* rawPath = env->GetStringUTFChars(jRomPath, nullptr);
    if (rawPath == nullptr) return JNI_FALSE;
    std::string romPath(rawPath);
    env->ReleaseStringUTFChars(jRomPath, rawPath);

    std::lock_guard<std::mutex> lock(g_coreMutex);
    if (!g_coreInitialized && !LoadLibretroCoreLocked()) {
        return JNI_FALSE;
    }

    if (g_gameRunning && g_loadedRomPath == romPath) {
        return JNI_TRUE;
    }

    if (g_gameRunning && g_core.retro_unload_game != nullptr) {
        g_core.retro_unload_game();
        g_gameRunning = false;
        g_loadedRomPath.clear();
        psx::render::ClearFrameBuffer();
        psx::audio::ClearAudioBuffer();
    }

    struct retro_game_info info{};
    info.path = romPath.c_str();
    info.data = nullptr;
    info.size = 0;
    info.meta = nullptr;

    if (!g_core.retro_load_game(&info)) {
        g_lastError = "Core PCSX-ReARMed gagal memuat file ROM (pastikan format .chd, .cue/.bin, atau .pbp valid).";
        LOGE("retro_load_game gagal untuk ROM: %s", romPath.c_str());
        return JNI_FALSE;
    }

    const int mode = g_analogMode.load(std::memory_order_relaxed);
    g_core.retro_set_controller_port_device(
        0, (mode == 0) ? RETRO_DEVICE_JOYPAD : RETRO_DEVICE_ANALOG);

    struct retro_system_av_info avInfo{};
    g_core.retro_get_system_av_info(&avInfo);
    const int sampleRate = static_cast<int>(avInfo.timing.sample_rate);
    psx::audio::InitAudio(sampleRate > 0 ? sampleRate : 44100);

    g_loadedRomPath = romPath;
    g_loadedRomTitle = ExtractFileNameOnly(romPath);
    g_gameRunning = true;
    g_lastError.clear();

    LOGI("Game PS1 berhasil dijalankan: %s (FPS=%.2f, Audio=%d Hz)",
         g_loadedRomTitle.c_str(),
         avInfo.timing.fps,
         sampleRate);
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeResetGame(
        JNIEnv* /* env */,
        jobject /* thiz */) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    if (g_gameRunning && g_core.retro_reset != nullptr) {
        psx::audio::ClearAudioBuffer();
        g_core.retro_reset();
        LOGI("Core PS1 di-reset.");
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeApplySettings(
        JNIEnv* /* env */,
        jobject /* thiz */,
        jboolean widescreenStretch,
        jboolean bilinearFilter,
        jboolean audioEnabled,
        jfloat audioVolume,
        jint analogMode,
        jint frameSkip) {
    psx::render::SetVideoOptions(widescreenStretch == JNI_TRUE, bilinearFilter == JNI_TRUE);
    psx::audio::SetAudioOptions(audioEnabled == JNI_TRUE, static_cast<float>(audioVolume));
    g_analogMode.store(static_cast<int>(analogMode), std::memory_order_relaxed);
    g_frameSkip.store(std::clamp(static_cast<int>(frameSkip), 0, 4), std::memory_order_relaxed);

    std::lock_guard<std::mutex> lock(g_coreMutex);
    if (g_gameRunning && g_core.retro_set_controller_port_device != nullptr) {
        g_core.retro_set_controller_port_device(
            0, (analogMode == 0) ? RETRO_DEVICE_JOYPAD : RETRO_DEVICE_ANALOG);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeSetInputState(
        JNIEnv* /* env */,
        jobject /* thiz */,
        jint padMask,
        jint analogX,
        jint analogY) {
    g_padMask.store(static_cast<uint16_t>(padMask & 0xFFFF), std::memory_order_relaxed);
    g_analogX.store(static_cast<int16_t>(std::clamp(static_cast<int>(analogX), -32767, 32767)),
                    std::memory_order_relaxed);
    g_analogY.store(static_cast<int16_t>(std::clamp(static_cast<int>(analogY), -32767, 32767)),
                    std::memory_order_relaxed);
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
        jobject /* thiz */,
        jboolean isPaused) {
    if (isPaused != JNI_TRUE) {
        std::lock_guard<std::mutex> lock(g_coreMutex);
        if (g_gameRunning && g_core.retro_run != nullptr) {
            g_core.retro_run();
        }
    }
    psx::render::DrawCurrentTexture();
}

extern "C" JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeStopGame(
        JNIEnv* /* env */,
        jobject /* thiz */) {
    g_padMask.store(0, std::memory_order_relaxed);
    g_analogX.store(0, std::memory_order_relaxed);
    g_analogY.store(0, std::memory_order_relaxed);
}
