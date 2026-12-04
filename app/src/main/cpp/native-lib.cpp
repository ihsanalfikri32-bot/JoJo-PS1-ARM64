#include <jni.h>
#include <android/log.h>
#include <GLES2/gl2.h>
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#if __has_include("bios_data.h")
#include "bios_data.h"
#endif

#define LOG_TAG "JoJoPS1Native"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

enum {
    RETRO_DEVICE_NONE = 0,
    RETRO_DEVICE_JOYPAD = 1,
    RETRO_DEVICE_ANALOG = 5,

    RETRO_DEVICE_ID_JOYPAD_B = 0,
    RETRO_DEVICE_ID_JOYPAD_Y = 1,
    RETRO_DEVICE_ID_JOYPAD_SELECT = 2,
    RETRO_DEVICE_ID_JOYPAD_START = 3,
    RETRO_DEVICE_ID_JOYPAD_UP = 4,
    RETRO_DEVICE_ID_JOYPAD_DOWN = 5,
    RETRO_DEVICE_ID_JOYPAD_LEFT = 6,
    RETRO_DEVICE_ID_JOYPAD_RIGHT = 7,
    RETRO_DEVICE_ID_JOYPAD_A = 8,
    RETRO_DEVICE_ID_JOYPAD_X = 9,
    RETRO_DEVICE_ID_JOYPAD_L = 10,
    RETRO_DEVICE_ID_JOYPAD_R = 11,
    RETRO_DEVICE_ID_JOYPAD_L2 = 12,
    RETRO_DEVICE_ID_JOYPAD_R2 = 13,
    RETRO_DEVICE_ID_JOYPAD_L3 = 14,
    RETRO_DEVICE_ID_JOYPAD_R3 = 15,
    RETRO_DEVICE_ID_JOYPAD_MASK = 256,

    RETRO_DEVICE_INDEX_ANALOG_LEFT = 0,
    RETRO_DEVICE_INDEX_ANALOG_RIGHT = 1,
    RETRO_DEVICE_ID_ANALOG_X = 0,
    RETRO_DEVICE_ID_ANALOG_Y = 1,

    RETRO_PIXEL_FORMAT_0RGB1555 = 0,
    RETRO_PIXEL_FORMAT_XRGB8888 = 1,
    RETRO_PIXEL_FORMAT_RGB565 = 2,

    RETRO_MEMORY_SAVE_RAM = 0,
    RETRO_MEMORY_RTC = 1,
    RETRO_MEMORY_SYSTEM_RAM = 2,
    RETRO_MEMORY_VIDEO_RAM = 3,

    RETRO_ENVIRONMENT_GET_CAN_DUPE = 3,
    RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL = 8,
    RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY = 9,
    RETRO_ENVIRONMENT_SET_PIXEL_FORMAT = 10,
    RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS = 11,
    RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE = 13,
    RETRO_ENVIRONMENT_GET_VARIABLE = 15,
    RETRO_ENVIRONMENT_SET_VARIABLES = 16,
    RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE = 17,
    RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES = 24,
    RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY = 31,
    RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO = 32,
    RETRO_ENVIRONMENT_SET_CONTROLLER_INFO = 35,
    RETRO_ENVIRONMENT_SET_MEMORY_MAPS = 36,
    RETRO_ENVIRONMENT_SET_GEOMETRY = 37,
    RETRO_ENVIRONMENT_GET_INPUT_BITMASKS = 51,
    RETRO_ENVIRONMENT_SET_CORE_OPTIONS = 53,
    RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL = 54,
    RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY = 55,
    RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE = 58
};

struct retro_game_info {
    const char *path;
    const void *data;
    size_t size;
    const char *meta;
};

struct retro_game_geometry {
    unsigned base_width;
    unsigned base_height;
    unsigned max_width;
    unsigned max_height;
    float aspect_ratio;
};

struct retro_system_timing {
    double fps;
    double sample_rate;
};

struct retro_system_av_info {
    struct retro_game_geometry geometry;
    struct retro_system_timing timing;
};

struct retro_variable {
    const char *key;
    const char *value;
};

typedef bool (*retro_environment_t)(unsigned cmd, void *data);
typedef void (*retro_video_refresh_t)(const void *data, unsigned width, unsigned height, size_t pitch);
typedef void (*retro_audio_sample_t)(int16_t left, int16_t right);
typedef size_t (*retro_audio_sample_batch_t)(const int16_t *data, size_t frames);
typedef void (*retro_input_poll_t)(void);
typedef int16_t (*retro_input_state_t)(unsigned port, unsigned device, unsigned index, unsigned id);

static void *g_core_handle = nullptr;
static void (*fn_retro_init)(void) = nullptr;
static void (*fn_retro_deinit)(void) = nullptr;
static unsigned (*fn_retro_api_version)(void) = nullptr;
static void (*fn_retro_set_environment)(retro_environment_t) = nullptr;
static void (*fn_retro_set_video_refresh)(retro_video_refresh_t) = nullptr;
static void (*fn_retro_set_audio_sample)(retro_audio_sample_t) = nullptr;
static void (*fn_retro_set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
static void (*fn_retro_set_input_poll)(retro_input_poll_t) = nullptr;
static void (*fn_retro_set_input_state)(retro_input_state_t) = nullptr;
static void (*fn_retro_set_controller_port_device)(unsigned port, unsigned device) = nullptr;
static void (*fn_retro_reset)(void) = nullptr;
static void (*fn_retro_run)(void) = nullptr;
static size_t (*fn_retro_serialize_size)(void) = nullptr;
static bool (*fn_retro_serialize)(void *data, size_t size) = nullptr;
static bool (*fn_retro_unserialize)(const void *data, size_t size) = nullptr;
static bool (*fn_retro_load_game)(const struct retro_game_info *game) = nullptr;
static void (*fn_retro_unload_game)(void) = nullptr;
static void (*fn_retro_get_system_av_info)(struct retro_system_av_info *info) = nullptr;
static void *(*fn_retro_get_memory_data)(unsigned id) = nullptr;
static size_t (*fn_retro_get_memory_size)(unsigned id) = nullptr;

static std::mutex g_core_mutex;
static std::string g_system_dir;
static std::string g_save_dir;
static std::string g_memcard_path;
static std::string g_last_error;
static bool g_core_initialized = false;
static bool g_game_loaded = false;
static int g_pixel_format = RETRO_PIXEL_FORMAT_RGB565;

static std::vector<uint8_t> g_memcard_snapshot;
static uint32_t g_frame_counter = 0;

static std::atomic<uint32_t> g_joypad_mask{0};
static std::atomic<int16_t> g_analog_lx{0};
static std::atomic<int16_t> g_analog_ly{0};
static std::atomic<int16_t> g_analog_rx{0};
static std::atomic<int16_t> g_analog_ry{0};
static std::atomic<int> g_controller_device{RETRO_DEVICE_JOYPAD};

static std::atomic<int> g_cfg_bilinear{1};
static std::atomic<int> g_cfg_frameskip{0};
static std::atomic<int> g_cfg_sound_enabled{1};
static std::atomic<int> g_cfg_dithering{1};
static std::atomic<int> g_cfg_enhanced_res{0};
static std::atomic<int> g_cfg_analog_mode{0};
static std::atomic<bool> g_vars_dirty{false};

static std::atomic<bool> g_cheat_inf_hp{false};
static std::atomic<bool> g_cheat_inf_stand{false};
static std::atomic<bool> g_cheat_max_super{false};
static std::atomic<bool> g_cheat_inf_time{false};
static std::atomic<bool> g_cheat_unlock_all{false};

static std::mutex g_video_mutex;
static std::vector<uint16_t> g_frame_rgb565;
static unsigned g_frame_width = 320;
static unsigned g_frame_height = 240;
static bool g_frame_dirty = false;

static GLuint g_gl_program = 0;
static GLuint g_gl_texture = 0;
static GLint g_pos_loc = -1;
static GLint g_uv_loc = -1;
static GLint g_tex_loc = -1;

static SLObjectItf g_sl_engine_obj = nullptr;
static SLEngineItf g_sl_engine = nullptr;
static SLObjectItf g_sl_mix_obj = nullptr;
static SLObjectItf g_sl_player_obj = nullptr;
static SLPlayItf g_sl_play = nullptr;
static SLAndroidSimpleBufferQueueItf g_sl_bq = nullptr;
static constexpr size_t AUDIO_BUF_SAMPLES = 2048;
static int16_t g_audio_buffers[2][AUDIO_BUF_SAMPLES];
static int g_audio_buf_idx = 0;
static std::mutex g_audio_mutex;
static std::vector<int16_t> g_audio_ring;
static size_t g_audio_read_pos = 0;

static void load_memcard_from_disk_locked() {
    if (!fn_retro_get_memory_data || !fn_retro_get_memory_size || g_memcard_path.empty()) return;
    void *mem = fn_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t sz = fn_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!mem || sz == 0) return;

    std::ifstream in(g_memcard_path, std::ios::binary | std::ios::ate);
    if (in.is_open()) {
        std::streamsize file_sz = in.tellg();
        if (file_sz > 0) {
            in.seekg(0, std::ios::beg);
            size_t to_read = static_cast<size_t>(file_sz) < sz ? static_cast<size_t>(file_sz) : sz;
            in.read(reinterpret_cast<char *>(mem), static_cast<std::streamsize>(to_read));
            LOGI("Memory Card PS1 dimuat otomatis (%zu bytes): %s", to_read, g_memcard_path.c_str());
        }
    }
    g_memcard_snapshot.resize(sz);
    std::memcpy(g_memcard_snapshot.data(), mem, sz);
}

static void flush_memcard_to_disk_locked(bool force) {
    if (!g_game_loaded || !fn_retro_get_memory_data || !fn_retro_get_memory_size || g_memcard_path.empty()) return;
    void *mem = fn_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t sz = fn_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!mem || sz == 0) return;

    if (!force && g_memcard_snapshot.size() == sz && std::memcmp(g_memcard_snapshot.data(), mem, sz) == 0) {
        return;
    }

    std::ofstream out(g_memcard_path, std::ios::binary | std::ios::trunc);
    if (out.is_open()) {
        out.write(reinterpret_cast<const char *>(mem), static_cast<std::streamsize>(sz));
        out.flush();
        g_memcard_snapshot.resize(sz);
        std::memcpy(g_memcard_snapshot.data(), mem, sz);
        LOGI("Memory Card PS1 tersimpan otomatis (%zu bytes)", sz);
    }
}

static inline void write_ram_u16(uint8_t *ram, size_t ram_size, size_t offset, uint16_t val) {
    if (offset + 2 <= ram_size) {
        ram[offset] = static_cast<uint8_t>(val & 0xFFu);
        ram[offset + 1] = static_cast<uint8_t>((val >> 8) & 0xFFu);
    }
}

static void apply_active_cheats_locked() {
    if (!g_game_loaded || !fn_retro_get_memory_data || !fn_retro_get_memory_size) return;
    bool c_hp = g_cheat_inf_hp.load(std::memory_order_relaxed);
    bool c_stand = g_cheat_inf_stand.load(std::memory_order_relaxed);
    bool c_super = g_cheat_max_super.load(std::memory_order_relaxed);
    bool c_time = g_cheat_inf_time.load(std::memory_order_relaxed);
    bool c_unlock = g_cheat_unlock_all.load(std::memory_order_relaxed);

    if (!c_hp && !c_stand && !c_super && !c_time && !c_unlock) return;

    auto *ram = static_cast<uint8_t *>(fn_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    size_t ram_sz = fn_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    if (!ram || ram_sz < 0x100000) return;

    if (c_hp) {
        write_ram_u16(ram, ram_sz, 0x0B3768, 0x0090);
    }
    if (c_stand) {
        write_ram_u16(ram, ram_sz, 0x0B387C, 0x0090);
    }
    if (c_super) {
        write_ram_u16(ram, ram_sz, 0x0B392C, 0x0300);
    }
    if (c_time) {
        write_ram_u16(ram, ram_sz, 0x0B36B0, 0x0063);
    }
    if (c_unlock) {
        write_ram_u16(ram, ram_sz, 0x0B2E30, 0xFFFF);
        write_ram_u16(ram, ram_sz, 0x0B2E32, 0xFFFF);
    }
}

static void sl_buffer_callback(SLAndroidSimpleBufferQueueItf bq, void * /*ctx*/) {
    int16_t *out = g_audio_buffers[g_audio_buf_idx];
    g_audio_buf_idx ^= 1;
    std::memset(out, 0, AUDIO_BUF_SAMPLES * sizeof(int16_t));

    if (g_cfg_sound_enabled.load(std::memory_order_relaxed) != 0) {
        std::lock_guard<std::mutex> lock(g_audio_mutex);
        size_t avail = g_audio_ring.size() - g_audio_read_pos;
        size_t to_copy = avail < AUDIO_BUF_SAMPLES ? avail : AUDIO_BUF_SAMPLES;
        if (to_copy > 0) {
            std::memcpy(out, g_audio_ring.data() + g_audio_read_pos, to_copy * sizeof(int16_t));
            g_audio_read_pos += to_copy;
            if (g_audio_read_pos >= g_audio_ring.size()) {
                g_audio_ring.clear();
                g_audio_read_pos = 0;
            } else if (g_audio_read_pos > 16384) {
                g_audio_ring.erase(g_audio_ring.begin(), g_audio_ring.begin() + g_audio_read_pos);
                g_audio_read_pos = 0;
            }
        }
    }
    (*bq)->Enqueue(bq, out, AUDIO_BUF_SAMPLES * sizeof(int16_t));
}

static void init_opensl_audio(double sample_rate) {
    if (g_sl_player_obj != nullptr) return;
    SLuint32 sr = SL_SAMPLINGRATE_44_1;
    if (sample_rate > 47000.0) sr = SL_SAMPLINGRATE_48;
    else if (sample_rate < 25000.0) sr = SL_SAMPLINGRATE_22_05;

    if (slCreateEngine(&g_sl_engine_obj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return;
    if ((*g_sl_engine_obj)->Realize(g_sl_engine_obj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return;
    if ((*g_sl_engine_obj)->GetInterface(g_sl_engine_obj, SL_IID_ENGINE, &g_sl_engine) != SL_RESULT_SUCCESS) return;
    if ((*g_sl_engine)->CreateOutputMix(g_sl_engine, &g_sl_mix_obj, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return;
    if ((*g_sl_mix_obj)->Realize(g_sl_mix_obj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return;

    SLDataLocator_AndroidSimpleBufferQueue loc_bq = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 2};
    SLDataFormat_PCM format_pcm = {
        SL_DATAFORMAT_PCM, 2, sr,
        SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
        SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT,
        SL_BYTEORDER_LITTLEENDIAN
    };
    SLDataSource audioSrc = {&loc_bq, &format_pcm};
    SLDataLocator_OutputMix loc_outmix = {SL_DATALOCATOR_OUTPUTMIX, g_sl_mix_obj};
    SLDataSink audioSnk = {&loc_outmix, nullptr};

    const SLInterfaceID ids[1] = {SL_IID_BUFFERQUEUE};
    const SLboolean req[1] = {SL_BOOLEAN_TRUE};
    if ((*g_sl_engine)->CreateAudioPlayer(g_sl_engine, &g_sl_player_obj, &audioSrc, &audioSnk, 1, ids, req) != SL_RESULT_SUCCESS) {
        return;
    }
    (*g_sl_player_obj)->Realize(g_sl_player_obj, SL_BOOLEAN_FALSE);
    (*g_sl_player_obj)->GetInterface(g_sl_player_obj, SL_IID_PLAY, &g_sl_play);
    (*g_sl_player_obj)->GetInterface(g_sl_player_obj, SL_IID_BUFFERQUEUE, &g_sl_bq);
    (*g_sl_bq)->RegisterCallback(g_sl_bq, sl_buffer_callback, nullptr);
    (*g_sl_play)->SetPlayState(g_sl_play, SL_PLAYSTATE_PLAYING);

    std::memset(g_audio_buffers, 0, sizeof(g_audio_buffers));
    (*g_sl_bq)->Enqueue(g_sl_bq, g_audio_buffers[0], AUDIO_BUF_SAMPLES * sizeof(int16_t));
}

static void write_embedded_bios_if_needed(const std::string &sys_dir) {
#if defined(PSX_HAS_EMBEDDED_BIOS) && PSX_HAS_EMBEDDED_BIOS
    const char *names[] = {"SCPH1001.BIN", "scph1001.bin"};
    for (const char *name : names) {
        std::string full_path = sys_dir + "/" + name;
        std::ifstream chk(full_path, std::ios::binary | std::ios::ate);
        if (!chk.is_open() || chk.tellg() != static_cast<std::streamsize>(PSX_EMBEDDED_BIOS_SIZE)) {
            std::ofstream out(full_path, std::ios::binary | std::ios::trunc);
            if (out.is_open()) {
                out.write(reinterpret_cast<const char *>(PSX_EMBEDDED_BIOS), PSX_EMBEDDED_BIOS_SIZE);
                out.flush();
            }
        }
    }
#else
    (void)sys_dir;
#endif
}

static bool core_environment_cb(unsigned cmd, void *data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: {
            if (data) {
                *static_cast<const char **>(data) = g_system_dir.c_str();
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: {
            if (data) {
                *static_cast<const char **>(data) = g_save_dir.c_str();
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            if (data) {
                int fmt = *static_cast<const int *>(data);
                if (fmt == RETRO_PIXEL_FORMAT_RGB565 ||
                    fmt == RETRO_PIXEL_FORMAT_XRGB8888 ||
                    fmt == RETRO_PIXEL_FORMAT_0RGB1555) {
                    g_pixel_format = fmt;
                    return true;
                }
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
            return true;
        case RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES: {
            if (data) {
                *static_cast<uint64_t *>(data) = (1ULL << RETRO_DEVICE_JOYPAD) | (1ULL << RETRO_DEVICE_ANALOG);
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_CAN_DUPE: {
            if (data) {
                *static_cast<bool *>(data) = true;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: {
            if (data) {
                *static_cast<bool *>(data) = g_vars_dirty.exchange(false, std::memory_order_relaxed);
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            if (!data) return false;
            auto *var = static_cast<struct retro_variable *>(data);
            if (!var->key) return false;

            if (std::strcmp(var->key, "pcsx_rearmed_bios") == 0) {
                var->value = "auto";
                return true;
            }
            if (std::strcmp(var->key, "pcsx_rearmed_region") == 0) {
                var->value = "auto";
                return true;
            }
            if (std::strcmp(var->key, "pcsx_rearmed_pad1type") == 0) {
                var->value = (g_cfg_analog_mode.load() != 0) ? "analog" : "standard";
                return true;
            }
            if (std::strcmp(var->key, "pcsx_rearmed_frameskip_type") == 0) {
                var->value = (g_cfg_frameskip.load() > 0) ? "auto" : "disabled";
                return true;
            }
            if (std::strcmp(var->key, "pcsx_rearmed_frameskip_threshold") == 0) {
                var->value = "33";
                return true;
            }
            if (std::strcmp(var->key, "pcsx_rearmed_dithering") == 0) {
                var->value = (g_cfg_dithering.load() != 0) ? "enabled" : "disabled";
                return true;
            }
            if (std::strcmp(var->key, "pcsx_rearmed_neon_enhancement_enable") == 0) {
                var->value = (g_cfg_enhanced_res.load() != 0) ? "enabled" : "disabled";
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_SET_VARIABLES:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
        case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
        case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
        case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
        case RETRO_ENVIRONMENT_SET_GEOMETRY:
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
            return true;
        default:
            return false;
    }
}

static void core_video_refresh_cb(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (!data || width == 0 || height == 0) return;

    std::lock_guard<std::mutex> lock(g_video_mutex);
    g_frame_width = width;
    g_frame_height = height;
    g_frame_rgb565.resize(static_cast<size_t>(width) * height);

    const auto *src_bytes = static_cast<const uint8_t *>(data);
    for (unsigned y = 0; y < height; ++y) {
        uint16_t *dst_row = g_frame_rgb565.data() + static_cast<size_t>(y) * width;
        if (g_pixel_format == RETRO_PIXEL_FORMAT_RGB565) {
            std::memcpy(dst_row, src_bytes + y * pitch, width * sizeof(uint16_t));
        } else if (g_pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
            const auto *src32 = reinterpret_cast<const uint32_t *>(src_bytes + y * pitch);
            for (unsigned x = 0; x < width; ++x) {
                uint32_t c = src32[x];
                uint16_t r = static_cast<uint16_t>((c >> 19) & 0x1F);
                uint16_t g = static_cast<uint16_t>((c >> 10) & 0x3F);
                uint16_t b = static_cast<uint16_t>((c >> 3) & 0x1F);
                dst_row[x] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            }
        } else {
            const auto *src15 = reinterpret_cast<const uint16_t *>(src_bytes + y * pitch);
            for (unsigned x = 0; x < width; ++x) {
                uint16_t c = src15[x];
                uint16_t r = (c >> 10) & 0x1F;
                uint16_t g = (c >> 5) & 0x1F;
                uint16_t b = c & 0x1F;
                dst_row[x] = static_cast<uint16_t>((r << 11) | (g << 6) | b);
            }
        }
    }
    g_frame_dirty = true;
}

static void core_audio_sample_cb(int16_t left, int16_t right) {
    if (g_cfg_sound_enabled.load(std::memory_order_relaxed) == 0) return;
    std::lock_guard<std::mutex> lock(g_audio_mutex);
    if (g_audio_ring.size() < 32768) {
        g_audio_ring.push_back(left);
        g_audio_ring.push_back(right);
    }
}

static size_t core_audio_sample_batch_cb(const int16_t *data, size_t frames) {
    if (!data || frames == 0) return 0;
    if (g_cfg_sound_enabled.load(std::memory_order_relaxed) == 0) return frames;
    std::lock_guard<std::mutex> lock(g_audio_mutex);
    size_t samples = frames * 2;
    if (g_audio_ring.size() + samples < 48000) {
        g_audio_ring.insert(g_audio_ring.end(), data, data + samples);
    }
    return frames;
}

static void core_input_poll_cb(void) {}

static int16_t core_input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port != 0) return 0;

    if (device == RETRO_DEVICE_JOYPAD) {
        uint32_t mask = g_joypad_mask.load(std::memory_order_acquire);
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
            return static_cast<int16_t>(mask & 0xFFFFu);
        }
        if (id < 16) {
            return ((mask & (1u << id)) != 0u) ? 1 : 0;
        }
        return 0;
    }

    if (device == RETRO_DEVICE_ANALOG) {
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT) {
            if (id == RETRO_DEVICE_ID_ANALOG_X) return g_analog_lx.load(std::memory_order_acquire);
            if (id == RETRO_DEVICE_ID_ANALOG_Y) return g_analog_ly.load(std::memory_order_acquire);
        } else if (index == RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
            if (id == RETRO_DEVICE_ID_ANALOG_X) return g_analog_rx.load(std::memory_order_acquire);
            if (id == RETRO_DEVICE_ID_ANALOG_Y) return g_analog_ry.load(std::memory_order_acquire);
        }
    }

    return 0;
}

static GLuint compile_shader(GLenum type, const char *src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (!compiled) {
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static void ensure_gl_pipeline() {
    if (g_gl_program != 0 && g_gl_texture != 0) return;

    const char *vs_src =
        "attribute vec2 aPos;\n"
        "attribute vec2 aTex;\n"
        "varying vec2 vTex;\n"
        "void main() {\n"
        "  vTex = aTex;\n"
        "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
        "}\n";

    const char *fs_src =
        "precision mediump float;\n"
        "varying vec2 vTex;\n"
        "uniform sampler2D uTex;\n"
        "void main() {\n"
        "  gl_FragColor = texture2D(uTex, vTex);\n"
        "}\n";

    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
    if (!vs || !fs) return;

    g_gl_program = glCreateProgram();
    glAttachShader(g_gl_program, vs);
    glAttachShader(g_gl_program, fs);
    glLinkProgram(g_gl_program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    g_pos_loc = glGetAttribLocation(g_gl_program, "aPos");
    g_uv_loc = glGetAttribLocation(g_gl_program, "aTex");
    g_tex_loc = glGetUniformLocation(g_gl_program, "uTex");

    glGenTextures(1, &g_gl_texture);
    glBindTexture(GL_TEXTURE_2D, g_gl_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeInitCore(JNIEnv *env, jobject /*thiz*/, jstring systemDir, jstring saveDir) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    const char *sys_c = env->GetStringUTFChars(systemDir, nullptr);
    const char *sav_c = env->GetStringUTFChars(saveDir, nullptr);
    g_system_dir = sys_c ? sys_c : "";
    g_save_dir = sav_c ? sav_c : "";
    if (sys_c) env->ReleaseStringUTFChars(systemDir, sys_c);
    if (sav_c) env->ReleaseStringUTFChars(saveDir, sav_c);

    g_memcard_path = g_save_dir + "/psx_memcard_slot1.srm";
    write_embedded_bios_if_needed(g_system_dir);

    if (g_core_initialized && g_core_handle != nullptr) {
        return JNI_TRUE;
    }

    dlerror();
    g_core_handle = dlopen("libpcsx_rearmed.so", RTLD_NOW | RTLD_LOCAL);
    if (!g_core_handle) {
        const char *err = dlerror();
        g_last_error = std::string("dlopen libpcsx_rearmed.so gagal: ") + (err ? err : "unknown");
        LOGE("%s", g_last_error.c_str());
        return JNI_FALSE;
    }

    fn_retro_init = reinterpret_cast<void (*)(void)>(dlsym(g_core_handle, "retro_init"));
    fn_retro_deinit = reinterpret_cast<void (*)(void)>(dlsym(g_core_handle, "retro_deinit"));
    fn_retro_api_version = reinterpret_cast<unsigned (*)(void)>(dlsym(g_core_handle, "retro_api_version"));
    fn_retro_set_environment = reinterpret_cast<void (*)(retro_environment_t)>(dlsym(g_core_handle, "retro_set_environment"));
    fn_retro_set_video_refresh = reinterpret_cast<void (*)(retro_video_refresh_t)>(dlsym(g_core_handle, "retro_set_video_refresh"));
    fn_retro_set_audio_sample = reinterpret_cast<void (*)(retro_audio_sample_t)>(dlsym(g_core_handle, "retro_set_audio_sample"));
    fn_retro_set_audio_sample_batch = reinterpret_cast<void (*)(retro_audio_sample_batch_t)>(dlsym(g_core_handle, "retro_set_audio_sample_batch"));
    fn_retro_set_input_poll = reinterpret_cast<void (*)(retro_input_poll_t)>(dlsym(g_core_handle, "retro_set_input_poll"));
    fn_retro_set_input_state = reinterpret_cast<void (*)(retro_input_state_t)>(dlsym(g_core_handle, "retro_set_input_state"));
    fn_retro_set_controller_port_device = reinterpret_cast<void (*)(unsigned, unsigned)>(dlsym(g_core_handle, "retro_set_controller_port_device"));
    fn_retro_reset = reinterpret_cast<void (*)(void)>(dlsym(g_core_handle, "retro_reset"));
    fn_retro_run = reinterpret_cast<void (*)(void)>(dlsym(g_core_handle, "retro_run"));
    fn_retro_serialize_size = reinterpret_cast<size_t (*)(void)>(dlsym(g_core_handle, "retro_serialize_size"));
    fn_retro_serialize = reinterpret_cast<bool (*)(void *, size_t)>(dlsym(g_core_handle, "retro_serialize"));
    fn_retro_unserialize = reinterpret_cast<bool (*)(const void *, size_t)>(dlsym(g_core_handle, "retro_unserialize"));
    fn_retro_load_game = reinterpret_cast<bool (*)(const struct retro_game_info *)>(dlsym(g_core_handle, "retro_load_game"));
    fn_retro_unload_game = reinterpret_cast<void (*)(void)>(dlsym(g_core_handle, "retro_unload_game"));
    fn_retro_get_system_av_info = reinterpret_cast<void (*)(struct retro_system_av_info *)>(dlsym(g_core_handle, "retro_get_system_av_info"));
    fn_retro_get_memory_data = reinterpret_cast<void *(*)(unsigned)>(dlsym(g_core_handle, "retro_get_memory_data"));
    fn_retro_get_memory_size = reinterpret_cast<size_t (*)(unsigned)>(dlsym(g_core_handle, "retro_get_memory_size"));

    if (!fn_retro_init || !fn_retro_set_environment || !fn_retro_load_game || !fn_retro_run || !fn_retro_set_input_state) {
        g_last_error = "Simbol wajib libretro tidak ditemukan pada libpcsx_rearmed.so";
        LOGE("%s", g_last_error.c_str());
        return JNI_FALSE;
    }

    fn_retro_set_environment(core_environment_cb);
    fn_retro_set_video_refresh(core_video_refresh_cb);
    fn_retro_set_audio_sample(core_audio_sample_cb);
    fn_retro_set_audio_sample_batch(core_audio_sample_batch_cb);
    fn_retro_set_input_poll(core_input_poll_cb);
    fn_retro_set_input_state(core_input_state_cb);

    fn_retro_init();
    if (fn_retro_set_controller_port_device) {
        fn_retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    }

    g_core_initialized = true;
    g_last_error.clear();
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeLoadGame(JNIEnv *env, jobject /*thiz*/, jstring romPath) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    if (!g_core_initialized || !fn_retro_load_game) {
        if (g_last_error.empty()) {
            g_last_error = "Core PS1 belum siap saat memuat ROM.";
        }
        return JNI_FALSE;
    }

    if (g_game_loaded) {
        flush_memcard_to_disk_locked(true);
        if (fn_retro_unload_game) {
            fn_retro_unload_game();
        }
        g_game_loaded = false;
    }

    const char *path_c = env->GetStringUTFChars(romPath, nullptr);
    std::string path_str = path_c ? path_c : "";
    if (path_c) env->ReleaseStringUTFChars(romPath, path_c);

    struct retro_game_info info {};
    info.path = path_str.c_str();
    info.data = nullptr;
    info.size = 0;
    info.meta = nullptr;

    bool ok = fn_retro_load_game(&info);
    if (!ok) {
        g_last_error = "retro_load_game gagal untuk file: " + path_str;
        LOGE("%s", g_last_error.c_str());
        return JNI_FALSE;
    }

    load_memcard_from_disk_locked();

    int dev = (g_cfg_analog_mode.load() != 0) ? RETRO_DEVICE_ANALOG : RETRO_DEVICE_JOYPAD;
    g_controller_device.store(dev, std::memory_order_release);
    if (fn_retro_set_controller_port_device) {
        fn_retro_set_controller_port_device(0, static_cast<unsigned>(dev));
        fn_retro_set_controller_port_device(1, RETRO_DEVICE_NONE);
    }

    struct retro_system_av_info av {};
    if (fn_retro_get_system_av_info) {
        fn_retro_get_system_av_info(&av);
    }
    init_opensl_audio(av.timing.sample_rate > 0 ? av.timing.sample_rate : 44100.0);

    g_game_loaded = true;
    g_frame_counter = 0;
    g_last_error.clear();
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeRunFrame(JNIEnv * /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    if (g_game_loaded && fn_retro_run) {
        apply_active_cheats_locked();
        fn_retro_run();
        apply_active_cheats_locked();
        g_frame_counter++;
        if ((g_frame_counter % 180u) == 0u) {
            flush_memcard_to_disk_locked(false);
        }
    }
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeRenderGl(JNIEnv * /*env*/, jobject /*thiz*/, jint viewWidth, jint viewHeight) {
    if (viewWidth <= 0 || viewHeight <= 0) return;

    if (g_gl_program != 0 && !glIsProgram(g_gl_program)) {
        g_gl_program = 0;
        g_gl_texture = 0;
    }
    ensure_gl_pipeline();
    if (g_gl_program == 0 || g_gl_texture == 0) return;

    unsigned fw = 320;
    unsigned fh = 240;
    {
        std::lock_guard<std::mutex> lock(g_video_mutex);
        fw = g_frame_width;
        fh = g_frame_height;
        glBindTexture(GL_TEXTURE_2D, g_gl_texture);
        GLint filter = (g_cfg_bilinear.load(std::memory_order_relaxed) != 0) ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);

        if (g_frame_dirty && !g_frame_rgb565.empty()) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
            glTexImage2D(
                GL_TEXTURE_2D, 0, GL_RGB,
                static_cast<GLsizei>(fw), static_cast<GLsizei>(fh),
                0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, g_frame_rgb565.data()
            );
            g_frame_dirty = false;
        }
    }

    glViewport(0, 0, viewWidth, viewHeight);
    glClearColor(0.03f, 0.04f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    float target_aspect = 4.0f / 3.0f;
    float screen_aspect = static_cast<float>(viewWidth) / static_cast<float>(viewHeight);
    float sx = 1.0f;
    float sy = 1.0f;
    if (screen_aspect > target_aspect) {
        sx = target_aspect / screen_aspect;
    } else {
        sy = screen_aspect / target_aspect;
    }

    const GLfloat verts[] = {
        -sx, -sy, 0.0f, 1.0f,
         sx, -sy, 1.0f, 1.0f,
        -sx,  sy, 0.0f, 0.0f,
         sx,  sy, 1.0f, 0.0f
    };

    glUseProgram(g_gl_program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_gl_texture);
    glUniform1i(g_tex_loc, 0);

    glEnableVertexAttribArray(g_pos_loc);
    glEnableVertexAttribArray(g_uv_loc);
    glVertexAttribPointer(g_pos_loc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), verts);
    glVertexAttribPointer(g_uv_loc, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), verts + 2);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray(g_pos_loc);
    glDisableVertexAttribArray(g_uv_loc);
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeSetInputState(
    JNIEnv * /*env*/, jobject /*thiz*/,
    jint mask, jint lx, jint ly, jint rx, jint ry
) {
    g_joypad_mask.store(static_cast<uint32_t>(mask), std::memory_order_release);
    g_analog_lx.store(static_cast<int16_t>(lx), std::memory_order_release);
    g_analog_ly.store(static_cast<int16_t>(ly), std::memory_order_release);
    g_analog_rx.store(static_cast<int16_t>(rx), std::memory_order_release);
    g_analog_ry.store(static_cast<int16_t>(ry), std::memory_order_release);
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeSetControllerMode(JNIEnv * /*env*/, jobject /*thiz*/, jint deviceType) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    int dev = (deviceType == RETRO_DEVICE_ANALOG) ? RETRO_DEVICE_ANALOG : RETRO_DEVICE_JOYPAD;
    g_controller_device.store(dev, std::memory_order_release);
    g_cfg_analog_mode.store(dev == RETRO_DEVICE_ANALOG ? 1 : 0, std::memory_order_release);
    g_vars_dirty.store(true, std::memory_order_release);
    if (g_core_initialized && fn_retro_set_controller_port_device) {
        fn_retro_set_controller_port_device(0, static_cast<unsigned>(dev));
    }
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeResetGame(JNIEnv * /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    if (g_game_loaded) {
        flush_memcard_to_disk_locked(true);
        if (fn_retro_reset) {
            fn_retro_reset();
        }
    }
}

JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeSaveState(JNIEnv * /*env*/, jobject /*thiz*/, jint slot) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    if (!g_game_loaded || !fn_retro_serialize_size || !fn_retro_serialize) return JNI_FALSE;
    size_t sz = fn_retro_serialize_size();
    if (sz == 0) return JNI_FALSE;
    std::vector<uint8_t> buf(sz);
    if (!fn_retro_serialize(buf.data(), sz)) return JNI_FALSE;
    std::string path = g_save_dir + "/slot_" + std::to_string(slot) + ".state";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return JNI_FALSE;
    out.write(reinterpret_cast<const char *>(buf.data()), static_cast<std::streamsize>(sz));
    return out.good() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_jojo_psx_NativeCore_nativeLoadState(JNIEnv * /*env*/, jobject /*thiz*/, jint slot) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    if (!g_game_loaded || !fn_retro_unserialize) return JNI_FALSE;
    std::string path = g_save_dir + "/slot_" + std::to_string(slot) + ".state";
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return JNI_FALSE;
    std::streamsize sz = in.tellg();
    if (sz <= 0) return JNI_FALSE;
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    if (!in.read(reinterpret_cast<char *>(buf.data()), sz)) return JNI_FALSE;
    return fn_retro_unserialize(buf.data(), buf.size()) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeApplyConfig(
    JNIEnv * /*env*/, jobject /*thiz*/,
    jint bilinear, jint frameskip, jint soundEnabled,
    jint dithering, jint enhancedRes, jint analogMode
) {
    g_cfg_bilinear.store(bilinear, std::memory_order_relaxed);
    g_cfg_frameskip.store(frameskip, std::memory_order_relaxed);
    g_cfg_sound_enabled.store(soundEnabled, std::memory_order_relaxed);
    g_cfg_dithering.store(dithering, std::memory_order_relaxed);
    g_cfg_enhanced_res.store(enhancedRes, std::memory_order_relaxed);
    g_cfg_analog_mode.store(analogMode, std::memory_order_relaxed);
    g_vars_dirty.store(true, std::memory_order_release);

    std::lock_guard<std::mutex> lock(g_core_mutex);
    if (g_core_initialized && fn_retro_set_controller_port_device) {
        unsigned dev = (analogMode != 0) ? RETRO_DEVICE_ANALOG : RETRO_DEVICE_JOYPAD;
        fn_retro_set_controller_port_device(0, dev);
    }
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeSetCheats(
    JNIEnv * /*env*/, jobject /*thiz*/,
    jboolean infHp, jboolean infStand, jboolean maxSuper,
    jboolean infTime, jboolean unlockAll
) {
    g_cheat_inf_hp.store(infHp == JNI_TRUE, std::memory_order_relaxed);
    g_cheat_inf_stand.store(infStand == JNI_TRUE, std::memory_order_relaxed);
    g_cheat_max_super.store(maxSuper == JNI_TRUE, std::memory_order_relaxed);
    g_cheat_inf_time.store(infTime == JNI_TRUE, std::memory_order_relaxed);
    g_cheat_unlock_all.store(unlockAll == JNI_TRUE, std::memory_order_relaxed);
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeFlushMemoryCard(JNIEnv * /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    flush_memcard_to_disk_locked(true);
}

JNIEXPORT jstring JNICALL
Java_com_jojo_psx_NativeCore_nativeGetLastError(JNIEnv *env, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    return env->NewStringUTF(g_last_error.c_str());
}

JNIEXPORT void JNICALL
Java_com_jojo_psx_NativeCore_nativeDestroyCore(JNIEnv * /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_core_mutex);
    if (g_game_loaded) {
        flush_memcard_to_disk_locked(true);
        if (fn_retro_unload_game) {
            fn_retro_unload_game();
        }
        g_game_loaded = false;
    }
    if (g_core_initialized && fn_retro_deinit) {
        fn_retro_deinit();
        g_core_initialized = false;
    }
    if (g_core_handle) {
        dlclose(g_core_handle);
        g_core_handle = nullptr;
    }
}

}
