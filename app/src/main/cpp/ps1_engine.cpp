#include "ps1_engine.h"
#include <dlfcn.h>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <chrono>
#include <thread>
#include <fstream>
#include <vector>
#include <mutex>
#include <sys/stat.h>
#include <dirent.h>
#include <android/log.h>
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "JoJoPS1Core", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "JoJoPS1Core", __VA_ARGS__)

struct retro_game_info {
    const char* path;
    const void* data;
    size_t size;
    const char* meta;
};

struct retro_variable {
    const char* key;
    const char* value;
};

struct retro_system_av_info {
    struct {
        unsigned base_width;
        unsigned base_height;
        unsigned max_width;
        unsigned max_height;
        float aspect_ratio;
    } geometry;
    struct {
        double fps;
        double sample_rate;
    } timing;
};

using retro_environment_t = bool (*)(unsigned cmd, void* data);
using retro_video_refresh_t = void (*)(const void* data, unsigned width, unsigned height, size_t pitch);
using retro_audio_sample_t = void (*)(int16_t left, int16_t right);
using retro_audio_sample_batch_t = size_t (*)(const int16_t* data, size_t frames);
using retro_input_poll_t = void (*)();
using retro_input_state_t = int16_t (*)(unsigned port, unsigned device, unsigned index, unsigned id);

static void* g_coreHandle = nullptr;
static void (*p_retro_init)() = nullptr;
static void (*p_retro_deinit)() = nullptr;
static void (*p_retro_set_environment)(retro_environment_t) = nullptr;
static void (*p_retro_set_video_refresh)(retro_video_refresh_t) = nullptr;
static void (*p_retro_set_audio_sample)(retro_audio_sample_t) = nullptr;
static void (*p_retro_set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
static void (*p_retro_set_input_poll)(retro_input_poll_t) = nullptr;
static void (*p_retro_set_input_state)(retro_input_state_t) = nullptr;
static bool (*p_retro_load_game)(const retro_game_info* game) = nullptr;
static void (*p_retro_unload_game)() = nullptr;
static void (*p_retro_run)() = nullptr;
static void (*p_retro_get_system_av_info)(retro_system_av_info* info) = nullptr;
static size_t (*p_retro_serialize_size)() = nullptr;
static bool (*p_retro_serialize)(void* data, size_t size) = nullptr;
static bool (*p_retro_unserialize)(const void* data, size_t size) = nullptr;
static void* (*p_retro_get_memory_data)(unsigned id) = nullptr;
static size_t (*p_retro_get_memory_size)(unsigned id) = nullptr;

static std::vector<uint32_t> g_frameBuffer(640 * 480, 0xFF000000);
static int g_fbWidth = 320;
static int g_fbHeight = 240;
static std::mutex g_fbMutex;
static std::mutex g_engineMutex;

static uint16_t g_padMask = 0xFFFF;
static std::string g_saveBaseDir;
static std::string g_biosDir;
static std::string g_sysDir;
static std::string g_memcard1Path;
static int g_pixelFormat = 0;
static bool g_coreReady = false;
static int g_autoSaveCounter = 0;

// Audio OpenSL ES dengan Staging Buffer 1024-frame x 8 slot (~185ms cushion)
static SLObjectItf g_slEngineObj = nullptr;
static SLEngineItf g_slEngine = nullptr;
static SLObjectItf g_slOutputMix = nullptr;
static SLObjectItf g_slPlayerObj = nullptr;
static SLPlayItf g_slPlay = nullptr;
static SLAndroidSimpleBufferQueueItf g_slBufQueue = nullptr;
static constexpr int AUDIO_SLOTS = 8;
static constexpr size_t AUDIO_CHUNK_SAMPLES = 2048;
static int16_t g_audioBuf[AUDIO_SLOTS][AUDIO_CHUNK_SAMPLES];
static int g_audioBufIdx = 0;
static int16_t g_audioStage[AUDIO_CHUNK_SAMPLES];
static size_t g_audioStageCount = 0;

static void initAudio(int sampleRate) {
    if (g_slEngineObj) return;
    if (slCreateEngine(&g_slEngineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return;
    (*g_slEngineObj)->Realize(g_slEngineObj, SL_BOOLEAN_FALSE);
    (*g_slEngineObj)->GetInterface(g_slEngineObj, SL_IID_ENGINE, &g_slEngine);
    (*g_slEngine)->CreateOutputMix(g_slEngine, &g_slOutputMix, 0, nullptr, nullptr);
    (*g_slOutputMix)->Realize(g_slOutputMix, SL_BOOLEAN_FALSE);

    SLDataLocator_AndroidSimpleBufferQueue locBufq = {
        SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE,
        static_cast<SLuint32>(AUDIO_SLOTS)
    };
    SLDataFormat_PCM formatPcm = {
        SL_DATAFORMAT_PCM, 2,
        static_cast<SLuint32>(sampleRate * 1000),
        SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
        SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT,
        SL_BYTEORDER_LITTLEENDIAN
    };
    SLDataSource audioSrc = {&locBufq, &formatPcm};
    SLDataLocator_OutputMix locOutmix = {SL_DATALOCATOR_OUTPUTMIX, g_slOutputMix};
    SLDataSink audioSnk = {&locOutmix, nullptr};

    const SLInterfaceID ids[1] = {SL_IID_BUFFERQUEUE};
    const SLboolean req[1] = {SL_BOOLEAN_TRUE};
    if ((*g_slEngine)->CreateAudioPlayer(g_slEngine, &g_slPlayerObj, &audioSrc, &audioSnk, 1, ids, req) != SL_RESULT_SUCCESS) return;
    (*g_slPlayerObj)->Realize(g_slPlayerObj, SL_BOOLEAN_FALSE);
    (*g_slPlayerObj)->GetInterface(g_slPlayerObj, SL_IID_PLAY, &g_slPlay);
    (*g_slPlayerObj)->GetInterface(g_slPlayerObj, SL_IID_BUFFERQUEUE, &g_slBufQueue);
    (*g_slPlay)->SetPlayState(g_slPlay, SL_PLAYSTATE_PLAYING);
}

static void shutdownAudio() {
    if (g_slPlay) {
        (*g_slPlay)->SetPlayState(g_slPlay, SL_PLAYSTATE_STOPPED);
        g_slPlay = nullptr;
    }
    if (g_slBufQueue) {
        (*g_slBufQueue)->Clear(g_slBufQueue);
        g_slBufQueue = nullptr;
    }
    if (g_slPlayerObj) {
        (*g_slPlayerObj)->Destroy(g_slPlayerObj);
        g_slPlayerObj = nullptr;
    }
    if (g_slOutputMix) {
        (*g_slOutputMix)->Destroy(g_slOutputMix);
        g_slOutputMix = nullptr;
    }
    if (g_slEngineObj) {
        (*g_slEngineObj)->Destroy(g_slEngineObj);
        g_slEngineObj = nullptr;
        g_slEngine = nullptr;
    }
    g_audioBufIdx = 0;
    g_audioStageCount = 0;
}

static const char* getCoreOptionValue(const char* key) {
    if (!key) return nullptr;
    if (std::strcmp(key, "pcsx_rearmed_drc") == 0) return "enabled";
    if (std::strcmp(key, "pcsx_rearmed_bios") == 0) return "auto";
    if (std::strcmp(key, "pcsx_rearmed_region") == 0) return "auto";
    if (std::strcmp(key, "pcsx_rearmed_frameskip") == 0) return "0";
    if (std::strcmp(key, "pcsx_rearmed_duping_enable") == 0) return "off";
    if (std::strcmp(key, "pcsx_rearmed_async_cd") == 0) return "async";
    if (std::strcmp(key, "pcsx_rearmed_spu_reverb") == 0) return "enabled";
    if (std::strcmp(key, "pcsx_rearmed_spu_interpolation") == 0) return "simple";
    if (std::strcmp(key, "pcsx_rearmed_gpu_unai_blending") == 0) return "enabled";
    if (std::strcmp(key, "pcsx_rearmed_gpu_unai_lighting") == 0) return "enabled";
    if (std::strcmp(key, "pcsx_rearmed_gpu_unai_fast_lighting") == 0) return "disabled";
    if (std::strcmp(key, "pcsx_rearmed_gpu_unai_ilace_force") == 0) return "disabled";
    if (std::strcmp(key, "pcsx_rearmed_gpu_unai_pixel_skip") == 0) return "disabled";
    if (std::strcmp(key, "pcsx_rearmed_gpu_unai_scale_hires") == 0) return "disabled";
    if (std::strcmp(key, "pcsx_rearmed_nosmccheck") == 0) return "disabled";
    if (std::strcmp(key, "pcsx_rearmed_gteregsunneeded") == 0) return "disabled";
    if (std::strcmp(key, "pcsx_rearmed_nogteflags") == 0) return "disabled";
    return nullptr;
}

static bool cbEnvironment(unsigned cmd, void* data) {
    switch (cmd) {
        case 3:  // RETRO_ENVIRONMENT_GET_CAN_DUPE
            if (data) *static_cast<bool*>(data) = false;
            return true;
        case 8:  // RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL
        case 11: // RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS
        case 16: // RETRO_ENVIRONMENT_SET_VARIABLES
        case 35: // RETRO_ENVIRONMENT_SET_CONTROLLER_INFO
            return true;
        case 10: // RETRO_ENVIRONMENT_SET_PIXEL_FORMAT
            if (data) {
                int fmt = *static_cast<int*>(data);
                if (fmt == 0 || fmt == 1 || fmt == 2) {
                    g_pixelFormat = fmt;
                    return true;
                }
            }
            return false;
        case 9:  // RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY (Lokasi file BIOS PS1)
            if (data) *static_cast<const char**>(data) = g_biosDir.c_str();
            return true;
        case 31: // RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY (Lokasi Memory Card)
            if (data) *static_cast<const char**>(data) = g_sysDir.c_str();
            return true;
        case 15: // RETRO_ENVIRONMENT_GET_VARIABLE
            if (data) {
                auto* var = static_cast<retro_variable*>(data);
                const char* val = getCoreOptionValue(var->key);
                if (val) {
                    var->value = val;
                    return true;
                }
            }
            return false;
        case 17: // RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE
            if (data) *static_cast<bool*>(data) = false;
            return true;
        default:
            return false;
    }
}

static void cbVideoRefresh(const void* data, unsigned width, unsigned height, size_t pitch) {
    if (!data || data == reinterpret_cast<const void*>(-1) || width == 0 || height == 0) return;
    std::lock_guard<std::mutex> lock(g_fbMutex);
    g_fbWidth = static_cast<int>(width);
    g_fbHeight = static_cast<int>(height);
    if (g_frameBuffer.size() < width * height) {
        g_frameBuffer.resize(width * height);
    }

    const uint8_t* src = static_cast<const uint8_t*>(data);
    for (unsigned y = 0; y < height; ++y) {
        if (g_pixelFormat == 1) { // XRGB8888
            const uint32_t* row = reinterpret_cast<const uint32_t*>(src + y * pitch);
            for (unsigned x = 0; x < width; ++x) {
                uint32_t p = row[x];
                uint8_t r = (p >> 16) & 0xFF;
                uint8_t g = (p >> 8) & 0xFF;
                uint8_t b = p & 0xFF;
                g_frameBuffer[y * width + x] = (0xFFu << 24) | (b << 16) | (g << 8) | r;
            }
        } else if (g_pixelFormat == 2) { // RGB565
            const uint16_t* row = reinterpret_cast<const uint16_t*>(src + y * pitch);
            for (unsigned x = 0; x < width; ++x) {
                uint16_t p = row[x];
                uint8_t r = ((p >> 11) & 0x1F) * 255 / 31;
                uint8_t g = ((p >> 5) & 0x3F) * 255 / 63;
                uint8_t b = (p & 0x1F) * 255 / 31;
                g_frameBuffer[y * width + x] = (0xFFu << 24) | (b << 16) | (g << 8) | r;
            }
        } else { // 0RGB1555
            const uint16_t* row = reinterpret_cast<const uint16_t*>(src + y * pitch);
            for (unsigned x = 0; x < width; ++x) {
                uint16_t p = row[x];
                uint8_t r = ((p >> 10) & 0x1F) * 255 / 31;
                uint8_t g = ((p >> 5) & 0x1F) * 255 / 31;
                uint8_t b = (p & 0x1F) * 255 / 31;
                g_frameBuffer[y * width + x] = (0xFFu << 24) | (b << 16) | (g << 8) | r;
            }
        }
    }
}

static void cbAudioSample(int16_t, int16_t) {}

static size_t cbAudioSampleBatch(const int16_t* data, size_t frames) {
    if (!g_slBufQueue || !data || frames == 0) return frames;
    size_t totalSamples = frames * 2;
    size_t offset = 0;
    while (offset < totalSamples) {
        size_t space = AUDIO_CHUNK_SAMPLES - g_audioStageCount;
        size_t toCopy = std::min(space, totalSamples - offset);
        std::memcpy(g_audioStage + g_audioStageCount, data + offset, toCopy * sizeof(int16_t));
        g_audioStageCount += toCopy;
        offset += toCopy;

        if (g_audioStageCount == AUDIO_CHUNK_SAMPLES) {
            SLAndroidSimpleBufferQueueState state{};
            if ((*g_slBufQueue)->GetState(g_slBufQueue, &state) == SL_RESULT_SUCCESS && state.count < AUDIO_SLOTS) {
                std::memcpy(g_audioBuf[g_audioBufIdx], g_audioStage, AUDIO_CHUNK_SAMPLES * sizeof(int16_t));
                (*g_slBufQueue)->Enqueue(g_slBufQueue, g_audioBuf[g_audioBufIdx], AUDIO_CHUNK_SAMPLES * sizeof(int16_t));
                g_audioBufIdx = (g_audioBufIdx + 1) % AUDIO_SLOTS;
            }
            g_audioStageCount = 0;
        }
    }
    return frames;
}

static void cbInputPoll() {}

static int16_t cbInputState(unsigned port, unsigned device, unsigned, unsigned id) {
    if (port != 0 || device != 1) return 0;
    int ps1Bit = -1;
    switch (id) {
        case 0:  ps1Bit = 14; break; // B -> Cross (S)
        case 1:  ps1Bit = 15; break; // Y -> Square (L)
        case 2:  ps1Bit = 0;  break; // SELECT
        case 3:  ps1Bit = 3;  break; // START
        case 4:  ps1Bit = 4;  break; // UP
        case 5:  ps1Bit = 6;  break; // DOWN
        case 6:  ps1Bit = 7;  break; // LEFT
        case 7:  ps1Bit = 5;  break; // RIGHT
        case 8:  ps1Bit = 13; break; // A -> Circle (H)
        case 9:  ps1Bit = 12; break; // X -> Triangle (M)
        case 10: ps1Bit = 10; break; // L1 (SUPER)
        case 11: ps1Bit = 11; break; // R1 (STAND)
        case 12: ps1Bit = 8;  break; // L2 (ROLL)
        case 13: ps1Bit = 9;  break; // R2
    }
    if (ps1Bit < 0) return 0;
    return ((g_padMask & (1u << ps1Bit)) == 0) ? 1 : 0;
}

static void syncMemoryCardFromDisk() {
    if (!p_retro_get_memory_data || !p_retro_get_memory_size) return;
    void* mem = p_retro_get_memory_data(0);
    size_t sz = p_retro_get_memory_size(0);
    if (!mem || sz == 0) return;

    std::ifstream in(g_memcard1Path, std::ios::binary);
    if (in.is_open()) {
        size_t bytesToRead = std::min<size_t>(sz, 131072);
        in.read(static_cast<char*>(mem), bytesToRead);
    }
}

static void flushMemoryCardToDisk() {
    if (!p_retro_get_memory_data || !p_retro_get_memory_size || g_memcard1Path.empty()) return;
    void* mem = p_retro_get_memory_data(0);
    size_t sz = p_retro_get_memory_size(0);
    if (!mem || sz == 0) return;

    std::ofstream out(g_memcard1Path, std::ios::binary);
    if (out.is_open()) {
        size_t bytesToWrite = std::min<size_t>(sz, 131072);
        out.write(static_cast<const char*>(mem), bytesToWrite);
    }
}

static void ps1_shutdown_locked() {
    if (g_coreReady) {
        flushMemoryCardToDisk();
        if (p_retro_unload_game) p_retro_unload_game();
        if (p_retro_deinit) p_retro_deinit();
        g_coreReady = false;
    }
    shutdownAudio();
}

static void ensureDirRecursive(const std::string& path) {
    if (path.empty()) return;
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur += path[i];
        if (path[i] == '/' || i + 1 == path.size()) {
            if (cur.size() > 1) {
                mkdir(cur.c_str(), 0775);
            }
        }
    }
}

static void normalizeBiosFilename(const std::string& biosDir) {
    DIR* dir = opendir(biosDir.c_str());
    if (!dir) return;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        std::string name = ent->d_name;
        if (name == "." || name == "..") continue;
        std::string lower = name;
        for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (lower.rfind("scph", 0) == 0 && lower.size() >= 8 &&
            lower.substr(lower.size() - 4) == ".bin" && name != lower) {
            std::string srcPath = biosDir + "/" + name;
            std::string dstPath = biosDir + "/" + lower;
            std::ifstream check(dstPath, std::ios::binary);
            if (!check.is_open()) {
                std::ifstream in(srcPath, std::ios::binary);
                std::ofstream out(dstPath, std::ios::binary);
                if (in.is_open() && out.is_open()) {
                    out << in.rdbuf();
                }
            }
        }
    }
    closedir(dir);
}

std::string ps1_init(const std::string& romPath, const std::string& saveBaseDir) {
    std::lock_guard<std::mutex> lock(g_engineMutex);
    if (g_coreReady) ps1_shutdown_locked();

    g_saveBaseDir = saveBaseDir;
    g_biosDir = saveBaseDir + "/bios";
    g_sysDir = saveBaseDir + "/saves";
    ensureDirRecursive(g_biosDir);
    ensureDirRecursive(g_sysDir);
    ensureDirRecursive(saveBaseDir + "/states");
    normalizeBiosFilename(g_biosDir);
    g_memcard1Path = g_sysDir + "/memcard1.mcr";
    g_pixelFormat = 0;
    g_audioStageCount = 0;
    g_autoSaveCounter = 0;

    if (!g_coreHandle) {
        g_coreHandle = dlopen("libpcsx_core.so", RTLD_LAZY);
        if (!g_coreHandle) {
            const char* err = dlerror();
            return std::string("Error dlopen: ") + (err ? err : "unknown");
        }
        p_retro_init = reinterpret_cast<void (*)()>(dlsym(g_coreHandle, "retro_init"));
        p_retro_deinit = reinterpret_cast<void (*)()>(dlsym(g_coreHandle, "retro_deinit"));
        p_retro_set_environment = reinterpret_cast<void (*)(retro_environment_t)>(dlsym(g_coreHandle, "retro_set_environment"));
        p_retro_set_video_refresh = reinterpret_cast<void (*)(retro_video_refresh_t)>(dlsym(g_coreHandle, "retro_set_video_refresh"));
        p_retro_set_audio_sample = reinterpret_cast<void (*)(retro_audio_sample_t)>(dlsym(g_coreHandle, "retro_set_audio_sample"));
        p_retro_set_audio_sample_batch = reinterpret_cast<void (*)(retro_audio_sample_batch_t)>(dlsym(g_coreHandle, "retro_set_audio_sample_batch"));
        p_retro_set_input_poll = reinterpret_cast<void (*)(retro_input_poll_t)>(dlsym(g_coreHandle, "retro_set_input_poll"));
        p_retro_set_input_state = reinterpret_cast<void (*)(retro_input_state_t)>(dlsym(g_coreHandle, "retro_set_input_state"));
        p_retro_load_game = reinterpret_cast<bool (*)(const retro_game_info*)>(dlsym(g_coreHandle, "retro_load_game"));
        p_retro_unload_game = reinterpret_cast<void (*)()>(dlsym(g_coreHandle, "retro_unload_game"));
        p_retro_run = reinterpret_cast<void (*)()>(dlsym(g_coreHandle, "retro_run"));
        p_retro_get_system_av_info = reinterpret_cast<void (*)(retro_system_av_info*)>(dlsym(g_coreHandle, "retro_get_system_av_info"));
        p_retro_serialize_size = reinterpret_cast<size_t (*)()>(dlsym(g_coreHandle, "retro_serialize_size"));
        p_retro_serialize = reinterpret_cast<bool (*)(void*, size_t)>(dlsym(g_coreHandle, "retro_serialize"));
        p_retro_unserialize = reinterpret_cast<bool (*)(const void*, size_t)>(dlsym(g_coreHandle, "retro_unserialize"));
        p_retro_get_memory_data = reinterpret_cast<void* (*)(unsigned)>(dlsym(g_coreHandle, "retro_get_memory_data"));
        p_retro_get_memory_size = reinterpret_cast<size_t (*)(unsigned)>(dlsym(g_coreHandle, "retro_get_memory_size"));
    }

    if (!p_retro_init || !p_retro_load_game || !p_retro_run) {
        return "Error: Simbol core PS1 tidak lengkap.";
    }

    p_retro_set_environment(cbEnvironment);
    p_retro_set_video_refresh(cbVideoRefresh);
    p_retro_set_audio_sample(cbAudioSample);
    p_retro_set_audio_sample_batch(cbAudioSampleBatch);
    p_retro_set_input_poll(cbInputPoll);
    p_retro_set_input_state(cbInputState);
    p_retro_init();

    // Otomatis buat file .cue jika ROM berupa .bin tunggal
    std::string effectivePath = romPath;
    if (effectivePath.size() >= 4) {
        std::string ext = effectivePath.substr(effectivePath.size() - 4);
        for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext == ".bin") {
            size_t slash = effectivePath.find_last_of("/\\");
            std::string dir = (slash != std::string::npos) ? effectivePath.substr(0, slash + 1) : "";
            std::string fileOnly = (slash != std::string::npos) ? effectivePath.substr(slash + 1) : effectivePath;
            std::string cuePath = dir + "auto_disc.cue";
            std::ofstream cueOut(cuePath, std::ios::binary);
            if (cueOut.is_open()) {
                cueOut << "FILE \"" << fileOnly << "\" BINARY\r\n";
                cueOut << "  TRACK 01 MODE2/2352\r\n";
                cueOut << "    INDEX 01 00:00:00\r\n";
                cueOut.close();
                effectivePath = cuePath;
            }
        }
    }

    retro_game_info game{};
    game.path = effectivePath.c_str();
    if (!p_retro_load_game(&game)) {
        if (p_retro_deinit) p_retro_deinit();
        return "Error: Core gagal membuka file ROM (" + effectivePath + ")";
    }

    retro_system_av_info av{};
    if (p_retro_get_system_av_info) p_retro_get_system_av_info(&av);
    int sampleRate = (av.timing.sample_rate > 8000) ? static_cast<int>(av.timing.sample_rate) : 44100;
    initAudio(sampleRate);

    syncMemoryCardFromDisk();
    g_coreReady = true;
    return "";
}

void ps1_set_pad_mask(uint16_t mask) {
    g_padMask = mask;
}

void ps1_step_frame() {
    std::lock_guard<std::mutex> lock(g_engineMutex);
    if (!g_coreReady || !p_retro_run) return;

    // Audio-Driven Sync: jaga antrean suara tetap ideal (~115ms) tanpa bentrok dengan VSync layar
    if (g_slBufQueue) {
        for (int wait = 0; wait < 8; ++wait) {
            SLAndroidSimpleBufferQueueState state{};
            if ((*g_slBufQueue)->GetState(g_slBufQueue, &state) != SL_RESULT_SUCCESS || state.count < 5) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    p_retro_run();

    if (++g_autoSaveCounter >= 300) {
        g_autoSaveCounter = 0;
        flushMemoryCardToDisk();
    }
}

const uint32_t* ps1_get_framebuffer(int& outWidth, int& outHeight) {
    std::lock_guard<std::mutex> lock(g_fbMutex);
    outWidth = g_fbWidth;
    outHeight = g_fbHeight;
    return g_frameBuffer.data();
}

bool ps1_save_state(const std::string& statePath) {
    std::lock_guard<std::mutex> lock(g_engineMutex);
    if (!g_coreReady || !p_retro_serialize_size || !p_retro_serialize) return false;
    flushMemoryCardToDisk();
    size_t sz = p_retro_serialize_size();
    if (sz == 0) return false;
    std::vector<uint8_t> buf(sz);
    if (!p_retro_serialize(buf.data(), sz)) return false;
    std::ofstream out(statePath, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(buf.data()), sz);
    return true;
}

bool ps1_load_state(const std::string& statePath) {
    std::lock_guard<std::mutex> lock(g_engineMutex);
    if (!g_coreReady || !p_retro_unserialize) return false;
    std::ifstream in(statePath, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    size_t sz = static_cast<size_t>(in.tellg());
    if (sz == 0) return false;
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(sz);
    in.read(reinterpret_cast<char*>(buf.data()), sz);
    return p_retro_unserialize(buf.data(), sz);
}

void ps1_flush_saves() {
    std::lock_guard<std::mutex> lock(g_engineMutex);
    if (g_coreReady) {
        flushMemoryCardToDisk();
    }
}

void ps1_shutdown() {
    std::lock_guard<std::mutex> lock(g_engineMutex);
    ps1_shutdown_locked();
}
