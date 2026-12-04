#include <jni.h>
#include <android/log.h>
#include <dlfcn.h>
#include <dirent.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include <mutex>

#define LOG_TAG "JoJoPSXNative"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ============================================================================
// Libretro Definitions
// ============================================================================
#define RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY 9
#define RETRO_ENVIRONMENT_SET_PIXEL_FORMAT     10
#define RETRO_ENVIRONMENT_GET_VARIABLE         15
#define RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE  17
#define RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME  18
#define RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY   31

#define RETRO_PIXEL_FORMAT_0RGB1555 0
#define RETRO_PIXEL_FORMAT_XRGB8888 1
#define RETRO_PIXEL_FORMAT_RGB565   2

#define RETRO_DEVICE_JOYPAD 1
#define RETRO_DEVICE_ANALOG 5

#define RETRO_MEMORY_SAVE_RAM   0
#define RETRO_MEMORY_RTC        1
#define RETRO_MEMORY_SYSTEM_RAM 2
#define RETRO_MEMORY_VIDEO_RAM  3

struct retro_game_info {
    const char *path;
    const void *data;
    size_t size;
    const char *meta;
};

struct retro_variable {
    const char *key;
    const char *value;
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

typedef bool (*retro_environment_t)(unsigned cmd, void *data);
typedef void (*retro_video_refresh_t)(const void *data, unsigned width, unsigned height, size_t pitch);
typedef void (*retro_audio_sample_t)(int16_t left, int16_t right);
typedef size_t (*retro_audio_sample_batch_t)(const int16_t *data, size_t frames);
typedef void (*retro_input_poll_t)(void);
typedef int16_t (*retro_input_state_t)(unsigned port, unsigned device, unsigned index, unsigned id);

// Core Function Pointers
static void *g_core_handle = nullptr;
static void (*p_retro_init)(void) = nullptr;
static void (*p_retro_deinit)(void) = nullptr;
static void (*p_retro_set_environment)(retro_environment_t) = nullptr;
static void (*p_retro_set_video_refresh)(retro_video_refresh_t) = nullptr;
static void (*p_retro_set_audio_sample)(retro_audio_sample_t) = nullptr;
static void (*p_retro_set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
static void (*p_retro_set_input_poll)(retro_input_poll_t) = nullptr;
static void (*p_retro_set_input_state)(retro_input_state_t) = nullptr;
static void (*p_retro_set_controller_port_device)(unsigned port, unsigned device) = nullptr;
static void (*p_retro_reset)(void) = nullptr;
static void (*p_retro_run)(void) = nullptr;
static bool (*p_retro_load_game)(const struct retro_game_info *game) = nullptr;
static void (*p_retro_unload_game)(void) = nullptr;
static void (*p_retro_get_system_av_info)(struct retro_system_av_info *info) = nullptr;
static void* (*p_retro_get_memory_data)(unsigned id) = nullptr;
static size_t (*p_retro_get_memory_size)(unsigned id) = nullptr;

// ============================================================================
// Global State
// ============================================================================
static std::string g_sys_dir;
static std::string g_save_dir;
static std::string g_current_rom_path;
static std::string g_last_error;
static bool g_core_initialized = false;
static bool g_game_loaded = false;
static bool g_vars_dirty = true;

// Video Buffer (RGBA8888)
static std::mutex g_video_mutex;
static std::vector<uint32_t> g_frame_buffer;
static unsigned g_video_width = 320;
static unsigned g_video_height = 240;
static unsigned g_pixel_format = RETRO_PIXEL_FORMAT_RGB565;

// Audio Buffer
static std::mutex g_audio_mutex;
static std::vector<int16_t> g_audio_buffer;

// Input State
static uint16_t g_joypad_mask = 0;
static int16_t g_analog_lx = 0;
static int16_t g_analog_ly = 0;
static int16_t g_analog_rx = 0;
static int16_t g_analog_ry = 0;

// Options & Cheats State
static bool g_bilinear = true;
static int  g_frameskip = 0;
static bool g_sound_enabled = true;
static bool g_dithering = true;
static bool g_enhanced_res = false;
static bool g_analog_mode = false;

static bool g_cheat_inf_hp = false;
static bool g_cheat_inf_stand = false;
static bool g_cheat_max_super = false;
static bool g_cheat_inf_time = false;
static bool g_cheat_unlock_all = false;

static int g_sram_autosave_counter = 0;

// ============================================================================
// PS1 Memory Card (128 KB) Formatting & Persistence
// ============================================================================
static std::string get_rom_stem(const std::string &rom_path) {
    size_t slash = rom_path.find_last_of("/\\");
    std::string filename = (slash == std::string::npos) ? rom_path : rom_path.substr(slash + 1);
    size_t dot = filename.find_last_of('.');
    if (dot != std::string::npos && dot > 0) {
        return filename.substr(0, dot);
    }
    return filename.empty() ? "jojo_ps1_usa" : filename;
}

static void format_blank_ps1_memcard(uint8_t *buf) {
    std::memset(buf, 0x00, 131072);

    // Block 0: Header frame ("MC")
    buf[0] = 'M';
    buf[1] = 'C';
    buf[127] = 0x0E; // XOR checksum ('M' ^ 'C')

    // Blocks 1..15: Directory frames (0xA0 = free block)
    for (int block = 1; block < 16; ++block) {
        uint8_t *dir = buf + (block * 128);
        dir[0] = 0xA0;
        dir[8] = 0xFF;
        dir[9] = 0xFF;
        uint8_t xor_sum = 0;
        for (int i = 0; i < 127; ++i) {
            xor_sum ^= dir[i];
        }
        dir[127] = xor_sum;
    }

    // Blocks 16..35: Broken sector replacement table
    for (int block = 16; block < 36; ++block) {
        uint8_t *sec = buf + (block * 128);
        sec[0] = 0xFF;
        sec[1] = 0xFF;
        sec[2] = 0xFF;
        sec[3] = 0xFF;
        sec[8] = 0xFF;
        sec[9] = 0xFF;
        uint8_t xor_sum = 0;
        for (int i = 0; i < 127; ++i) {
            xor_sum ^= sec[i];
        }
        sec[127] = xor_sum;
    }

    // Block 63: Header backup frame
    std::memcpy(buf + (63 * 128), buf, 128);
}

static void ensure_valid_memcard_file(const std::string &filepath) {
    struct stat st{};
    if (stat(filepath.c_str(), &st) == 0 && st.st_size >= 131072) {
        FILE *f = std::fopen(filepath.c_str(), "rb");
        if (f) {
            uint8_t hdr[2] = {0, 0};
            std::fread(hdr, 1, 2, f);
            std::fclose(f);
            if (hdr[0] == 'M' && hdr[1] == 'C') {
                return;
            }
        }
    }

    std::vector<uint8_t> card(131072);
    format_blank_ps1_memcard(card.data());
    FILE *f = std::fopen(filepath.c_str(), "wb");
    if (f) {
        std::fwrite(card.data(), 1, card.size(), f);
        std::fflush(f);
        std::fclose(f);
    }
}

static void save_sram_from_core() {
    if (!p_retro_get_memory_data || !p_retro_get_memory_size || g_save_dir.empty()) return;
    auto *sram = static_cast<uint8_t *>(p_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
    size_t size = p_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!sram || size == 0) return;

    std::string stem = get_rom_stem(g_current_rom_path);
    std::string srm_path = g_save_dir + "/" + stem + ".srm";

    FILE *f = std::fopen(srm_path.c_str(), "wb");
    if (f) {
        std::fwrite(sram, 1, size, f);
        std::fflush(f);
        std::fclose(f);
    }
}

static void load_sram_into_core() {
    if (!p_retro_get_memory_data || !p_retro_get_memory_size || g_save_dir.empty()) return;
    auto *sram = static_cast<uint8_t *>(p_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
    size_t size = p_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!sram || size == 0) return;

    std::string stem = get_rom_stem(g_current_rom_path);
    std::string srm_path = g_save_dir + "/" + stem + ".srm";
    ensure_valid_memcard_file(srm_path);

    FILE *f = std::fopen(srm_path.c_str(), "rb");
    if (f) {
        std::fread(sram, 1, size, f);
        std::fclose(f);
    }

    if (size >= 131072 && (sram[0] != 'M' || sram[1] != 'C')) {
        format_blank_ps1_memcard(sram);
        save_sram_from_core();
    }
}

// ============================================================================
// JoJo's Bizarre Adventure USA (SLUS-01060) RAM Cheats
// ============================================================================
static uint8_t *get_ps1_main_ram(size_t *out_size) {
    if (p_retro_get_memory_data && p_retro_get_memory_size) {
        auto *ram = static_cast<uint8_t *>(p_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        size_t sz = p_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
        if (ram && sz >= 0x100000) {
            if (out_size) *out_size = sz;
            return ram;
        }
    }
    if (g_core_handle) {
        auto **psxm_sym = reinterpret_cast<uint8_t **>(dlsym(g_core_handle, "psxM"));
        if (psxm_sym && *psxm_sym) {
            if (out_size) *out_size = 0x200000;
            return *psxm_sym;
        }
    }
    return nullptr;
}

static inline void write_ram8(uint8_t *ram, size_t ram_size, uint32_t offset, uint8_t val) {
    if (offset < ram_size) {
        ram[offset] = val;
    }
}

static inline void write_ram16(uint8_t *ram, size_t ram_size, uint32_t offset, uint16_t val) {
    if (offset + 1 < ram_size) {
        ram[offset]     = static_cast<uint8_t>(val & 0xFF);
        ram[offset + 1] = static_cast<uint8_t>((val >> 8) & 0xFF);
    }
}

static void apply_jojo_usa_cheats() {
    if (!g_cheat_inf_hp && !g_cheat_inf_stand && !g_cheat_max_super &&
        !g_cheat_inf_time && !g_cheat_unlock_all) {
        return;
    }

    size_t ram_size = 0;
    uint8_t *ram = get_ps1_main_ram(&ram_size);
    if (!ram || ram_size < 0x100000) return;

    // 1. Infinite HP Player 1 (SLUS-01060: 800C4F98 & 800C4F9A)
    if (g_cheat_inf_hp) {
        write_ram16(ram, ram_size, 0x0C4F98, 0x0090);
        write_ram16(ram, ram_size, 0x0C4F9A, 0x0090);
    }

    // 2. Infinite Stand Gauge Player 1 (SLUS-01060: 800C523E & 800C5240)
    if (g_cheat_inf_stand) {
        write_ram16(ram, ram_size, 0x0C523E, 0x0064);
        write_ram16(ram, ram_size, 0x0C5240, 0x0064);
    }

    // 3. Max Super Combo Gauge Player 1 (SLUS-01060: 800C5262 & 800C5264)
    if (g_cheat_max_super) {
        write_ram8(ram, ram_size, 0x0C5262, 0x64);
        write_ram8(ram, ram_size, 0x0C5264, 0x0A);
    }

    // 4. Infinite Round Timer (SLUS-01060: 800C4A50)
    if (g_cheat_inf_time) {
        write_ram8(ram, ram_size, 0x0C4A50, 0x63);
    }

    // 5. Unlock All Secret Characters, Modes & Gallery (SLUS-01060: 800BF854..800BF866)
    if (g_cheat_unlock_all) {
        for (uint32_t addr = 0x0BF854; addr <= 0x0BF866; addr += 2) {
            write_ram16(ram, ram_size, addr, 0xFFFF);
        }
    }
}

// ============================================================================
// Libretro Callbacks
// ============================================================================
static bool core_environment_cb(unsigned cmd, void *data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            if (data) {
                *static_cast<const char **>(data) = g_sys_dir.c_str();
                return true;
            }
            return false;

        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            if (data) {
                *static_cast<const char **>(data) = g_save_dir.c_str();
                return true;
            }
            return false;

        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
            if (data) {
                g_pixel_format = *static_cast<const unsigned *>(data);
                return true;
            }
            return false;

        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            if (data) {
                *static_cast<bool *>(data) = g_vars_dirty;
                g_vars_dirty = false;
                return true;
            }
            return false;

        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            if (!data) return false;
            auto *var = static_cast<struct retro_variable *>(data);
            if (!var->key) return false;

            std::string key(var->key);
            if (key == "pcsx_rearmed_frameskip") {
                var->value = (g_frameskip > 0) ? "1" : "0";
                return true;
            }
            if (key == "pcsx_rearmed_dithering") {
                var->value = g_dithering ? "enabled" : "disabled";
                return true;
            }
            // Keep internal GPU NEON enhancement disabled on ARM64 to prevent gpu_unai SIGSEGV;
            // 2x sharp scaling is performed safely in core_video_refresh_cb instead.
            if (key == "pcsx_rearmed_neon_enhancement_enable") {
                var->value = "disabled";
                return true;
            }
            if (key == "pcsx_rearmed_pad1type") {
                var->value = g_analog_mode ? "analog" : "standard";
                return true;
            }
            if (key == "pcsx_rearmed_memcard2") {
                var->value = "disabled";
                return true;
            }
            return false;
        }

        case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
            return true;

        default:
            return false;
    }
}

static void core_video_refresh_cb(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (!data || width == 0 || height == 0 || width > 1024 || height > 1024) return;

    std::lock_guard<std::mutex> lock(g_video_mutex);

    const bool scale2x = g_enhanced_res && (width <= 512 && height <= 384);
    const unsigned out_w = scale2x ? (width * 2) : width;
    const unsigned out_h = scale2x ? (height * 2) : height;

    g_video_width = out_w;
    g_video_height = out_h;
    g_frame_buffer.resize(static_cast<size_t>(out_w) * out_h);

    const auto *src_bytes = static_cast<const uint8_t *>(data);

    for (unsigned y = 0; y < height; ++y) {
        const uint8_t *row = src_bytes + y * pitch;

        if (!scale2x) {
            uint32_t *dst_row = g_frame_buffer.data() + static_cast<size_t>(y) * out_w;
            if (g_pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
                const auto *src32 = reinterpret_cast<const uint32_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint32_t c = src32[x];
                    uint8_t r = (c >> 16) & 0xFF;
                    uint8_t g = (c >> 8) & 0xFF;
                    uint8_t b = c & 0xFF;
                    dst_row[x] = (0xFFu << 24) | (static_cast<uint32_t>(b) << 16) |
                                 (static_cast<uint32_t>(g) << 8) | r;
                }
            } else {
                const auto *src16 = reinterpret_cast<const uint16_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint16_t p = src16[x];
                    uint8_t r = ((p >> 11) & 0x1F) * 255 / 31;
                    uint8_t g = ((p >> 5) & 0x3F) * 255 / 63;
                    uint8_t b = (p & 0x1F) * 255 / 31;
                    dst_row[x] = (0xFFu << 24) | (static_cast<uint32_t>(b) << 16) |
                                 (static_cast<uint32_t>(g) << 8) | r;
                }
            }
        } else {
            uint32_t *dst_row0 = g_frame_buffer.data() + static_cast<size_t>(y * 2) * out_w;
            uint32_t *dst_row1 = dst_row0 + out_w;

            if (g_pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
                const auto *src32 = reinterpret_cast<const uint32_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint32_t c = src32[x];
                    uint8_t r = (c >> 16) & 0xFF;
                    uint8_t g = (c >> 8) & 0xFF;
                    uint8_t b = c & 0xFF;
                    uint32_t rgba = (0xFFu << 24) | (static_cast<uint32_t>(b) << 16) |
                                    (static_cast<uint32_t>(g) << 8) | r;
                    dst_row0[x * 2]     = rgba;
                    dst_row0[x * 2 + 1] = rgba;
                    dst_row1[x * 2]     = rgba;
                    dst_row1[x * 2 + 1] = rgba;
                }
            } else {
                const auto *src16 = reinterpret_cast<const uint16_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint16_t p = src16[x];
                    uint8_t r = ((p >> 11) & 0x1F) * 255 / 31;
                    uint8_t g = ((p >> 5) & 0x3F) * 255 / 63;
                    uint8_t b = (p & 0x1F) * 255 / 31;
                    uint32_t rgba = (0xFFu << 24) | (static_cast<uint32_t>(b) << 16) |
                                    (static_cast<uint32_t>(g) << 8) | r;
                    dst_row0[x * 2]     = rgba;
                    dst_row0[x * 2 + 1] = rgba;
                    dst_row1[x * 2]     = rgba;
                    dst_row1[x * 2 + 1] = rgba;
                }
            }
        }
    }
}

static void core_audio_sample_cb(int16_t left, int16_t right) {
    if (!g_sound_enabled) return;
    std::lock_guard<std::mutex> lock(g_audio_mutex);
    if (g_audio_buffer.size() < 32768) {
        g_audio_buffer.push_back(left);
        g_audio_buffer.push_back(right);
    }
}

static size_t core_audio_sample_batch_cb(const int16_t *data, size_t frames) {
    if (!g_sound_enabled || !data || frames == 0) return frames;
    std::lock_guard<std::mutex> lock(g_audio_mutex);
    size_t samples = frames * 2;
    if (g_audio_buffer.size() + samples < 32768) {
        g_audio_buffer.insert(g_audio_buffer.end(), data, data + samples);
    }
    return frames;
}

static void core_input_poll_cb(void) {}

static int16_t core_input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port != 0) return 0;
    if (device == RETRO_DEVICE_JOYPAD && id < 16) {
        return (g_joypad_mask & (1u << id)) ? 1 : 0;
    }
    if (device == RETRO_DEVICE_ANALOG) {
        if (index == 0) {
            if (id == 0) return g_analog_lx;
            if (id == 1) return g_analog_ly;
        } else if (index == 1) {
            if (id == 0) return g_analog_rx;
            if (id == 1) return g_analog_ry;
        }
    }
    return 0;
}

// ============================================================================
// Auto-Discovery for Static or Shared Libretro PS1 Core
// ============================================================================
static void *find_libretro_core_handle(std::string &out_diag) {
    if (dlsym(RTLD_DEFAULT, "retro_init") != nullptr &&
        dlsym(RTLD_DEFAULT, "retro_run") != nullptr) {
        return RTLD_DEFAULT;
    }

    const char *candidates[] = {
        "libpcsx_rearmed_libretro_android.so",
        "libpcsx_rearmed_libretro.so",
        "libswanstation_libretro_android.so",
        "libswanstation_libretro.so",
        "libmednafen_psx_hw_libretro_android.so",
        "libmednafen_psx_libretro_android.so",
        "libduckstation_libretro_android.so",
        "libretro.so",
        "libretro_psx.so"
    };

    for (const char *lib_name : candidates) {
        void *h = dlopen(lib_name, RTLD_LAZY);
        if (h) {
            if (dlsym(h, "retro_init") != nullptr) {
                return h;
            }
            dlclose(h);
        }
    }

    Dl_info dl_info{};
    std::string found_files;
    if (dladdr(reinterpret_cast<void *>(&find_libretro_core_handle), &dl_info) && dl_info.dli_fname) {
        std::string self_path(dl_info.dli_fname);
        size_t slash = self_path.find_last_of('/');
        if (slash != std::string::npos) {
            std::string lib_dir = self_path.substr(0, slash);
            DIR *dir = opendir(lib_dir.c_str());
            if (dir) {
                struct dirent *ent = nullptr;
                while ((ent = readdir(dir)) != nullptr) {
                    std::string fname(ent->d_name);
                    if (fname.size() < 4 || fname.substr(fname.size() - 3) != ".so") continue;
                    if (!found_files.empty()) found_files += ", ";
                    found_files += fname;

                    if (fname == "libnative-lib.so" || fname == "libc++_shared.so") continue;

                    std::string full_path = lib_dir + "/" + fname;
                    void *h = dlopen(full_path.c_str(), RTLD_LAZY);
                    if (h) {
                        if (dlsym(h, "retro_init") != nullptr) {
                            closedir(dir);
                            return h;
                        }
                        dlclose(h);
                    }
                }
                closedir(dir);
            }
        }
    }

    out_diag = found_files.empty()
        ? "Core PS1 (.so) tidak ditemukan di APK"
        : ("Core PS1 tidak ditemukan. File .so terpasang: " + found_files);
    return nullptr;
}

// ============================================================================
// Shared Native Implementations
// ============================================================================
static jboolean impl_init_core(JNIEnv *env, jstring sysDir, jstring saveDir) {
    const char *sys_c = env->GetStringUTFChars(sysDir, nullptr);
    const char *save_c = env->GetStringUTFChars(saveDir, nullptr);
    g_sys_dir = sys_c ? sys_c : "";
    g_save_dir = save_c ? save_c : "";
    if (sys_c) env->ReleaseStringUTFChars(sysDir, sys_c);
    if (save_c) env->ReleaseStringUTFChars(saveDir, save_c);

    mkdir(g_sys_dir.c_str(), 0775);
    mkdir(g_save_dir.c_str(), 0775);

    ensure_valid_memcard_file(g_save_dir + "/card1.mcd");
    ensure_valid_memcard_file(g_save_dir + "/default.srm");

    if (g_core_initialized) {
        return JNI_TRUE;
    }

    std::string diag;
    g_core_handle = find_libretro_core_handle(diag);
    if (!g_core_handle) {
        g_last_error = diag;
        return JNI_FALSE;
    }

    #define LOAD_SYM(name) p_##name = reinterpret_cast<decltype(p_##name)>(dlsym(g_core_handle, #name))
    LOAD_SYM(retro_init);
    LOAD_SYM(retro_deinit);
    LOAD_SYM(retro_set_environment);
    LOAD_SYM(retro_set_video_refresh);
    LOAD_SYM(retro_set_audio_sample);
    LOAD_SYM(retro_set_audio_sample_batch);
    LOAD_SYM(retro_set_input_poll);
    LOAD_SYM(retro_set_input_state);
    LOAD_SYM(retro_set_controller_port_device);
    LOAD_SYM(retro_reset);
    LOAD_SYM(retro_run);
    LOAD_SYM(retro_load_game);
    LOAD_SYM(retro_unload_game);
    LOAD_SYM(retro_get_system_av_info);
    LOAD_SYM(retro_get_memory_data);
    LOAD_SYM(retro_get_memory_size);
    #undef LOAD_SYM

    if (!p_retro_init || !p_retro_run || !p_retro_load_game || !p_retro_set_environment) {
        g_last_error = "Simbol libretro core tidak lengkap";
        return JNI_FALSE;
    }

    p_retro_set_environment(core_environment_cb);
    p_retro_set_video_refresh(core_video_refresh_cb);
    p_retro_set_audio_sample(core_audio_sample_cb);
    p_retro_set_audio_sample_batch(core_audio_sample_batch_cb);
    p_retro_set_input_poll(core_input_poll_cb);
    p_retro_set_input_state(core_input_state_cb);

    p_retro_init();
    g_core_initialized = true;
    return JNI_TRUE;
}

static jboolean impl_load_game(JNIEnv *env, jstring romPath) {
    if (!g_core_initialized) {
        g_last_error = "Core belum siap";
        return JNI_FALSE;
    }

    const char *path_c = env->GetStringUTFChars(romPath, nullptr);
    g_current_rom_path = path_c ? path_c : "";
    if (path_c) env->ReleaseStringUTFChars(romPath, path_c);

    if (g_game_loaded && p_retro_unload_game) {
        save_sram_from_core();
        p_retro_unload_game();
        g_game_loaded = false;
    }

    std::string stem = get_rom_stem(g_current_rom_path);
    ensure_valid_memcard_file(g_save_dir + "/" + stem + ".srm");
    ensure_valid_memcard_file(g_save_dir + "/" + stem + "_1.mcd");

    struct retro_game_info info{};
    info.path = g_current_rom_path.c_str();
    info.data = nullptr;
    info.size = 0;
    info.meta = nullptr;

    if (!p_retro_load_game(&info)) {
        g_last_error = "Gagal memuat file ROM PS1";
        return JNI_FALSE;
    }

    if (p_retro_get_system_av_info) {
        struct retro_system_av_info av_info{};
        p_retro_get_system_av_info(&av_info);
    }

    if (p_retro_set_controller_port_device) {
        p_retro_set_controller_port_device(0, g_analog_mode ? RETRO_DEVICE_ANALOG : RETRO_DEVICE_JOYPAD);
    }

    load_sram_into_core();
    g_game_loaded = true;
    return JNI_TRUE;
}

static void impl_run_frame() {
    if (!g_core_initialized || !g_game_loaded || !p_retro_run) return;

    apply_jojo_usa_cheats();
    p_retro_run();

    if (++g_sram_autosave_counter >= 180) {
        g_sram_autosave_counter = 0;
        save_sram_from_core();
    }
}

// ============================================================================
// JNI Exports (com.jojo.psx & com.jojo.ps1)
// ============================================================================
#define DEFINE_JNI_BRIDGE(PKG_PREFIX) \
JNIEXPORT jboolean JNICALL PKG_PREFIX##_nativeInitCore(JNIEnv *env, jobject, jstring sysDir, jstring saveDir) { \
    return impl_init_core(env, sysDir, saveDir); \
} \
JNIEXPORT jstring JNICALL PKG_PREFIX##_nativeGetLastError(JNIEnv *env, jobject) { \
    return env->NewStringUTF(g_last_error.c_str()); \
} \
JNIEXPORT jboolean JNICALL PKG_PREFIX##_nativeLoadGame(JNIEnv *env, jobject, jstring romPath) { \
    return impl_load_game(env, romPath); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeRunFrame(JNIEnv *, jobject) { \
    impl_run_frame(); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeSaveMemoryCard(JNIEnv *, jobject) { \
    if (g_game_loaded) save_sram_from_core(); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeSetInputState(JNIEnv *, jobject, jint buttonMask, jint lx, jint ly, jint rx, jint ry) { \
    g_joypad_mask = static_cast<uint16_t>(buttonMask & 0xFFFF); \
    g_analog_lx = static_cast<int16_t>(lx); \
    g_analog_ly = static_cast<int16_t>(ly); \
    g_analog_rx = static_cast<int16_t>(rx); \
    g_analog_ry = static_cast<int16_t>(ry); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeApplyConfig( \
    JNIEnv *, jobject, \
    jint bilinear, jint frameskip, jint soundEnabled, \
    jint dithering, jint enhancedRes, jint analogMode \
) { \
    g_bilinear = (bilinear != 0); \
    g_frameskip = frameskip; \
    g_sound_enabled = (soundEnabled != 0); \
    g_dithering = (dithering != 0); \
    g_enhanced_res = (enhancedRes != 0); \
    g_analog_mode = (analogMode != 0); \
    g_vars_dirty = true; \
    if (g_game_loaded && p_retro_set_controller_port_device) { \
        p_retro_set_controller_port_device(0, g_analog_mode ? RETRO_DEVICE_ANALOG : RETRO_DEVICE_JOYPAD); \
    } \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeSetCheats( \
    JNIEnv *, jobject, \
    jboolean infHp, jboolean infStand, jboolean maxSuper, \
    jboolean infTime, jboolean unlockAll \
) { \
    g_cheat_inf_hp = (infHp == JNI_TRUE); \
    g_cheat_inf_stand = (infStand == JNI_TRUE); \
    g_cheat_max_super = (maxSuper == JNI_TRUE); \
    g_cheat_inf_time = (infTime == JNI_TRUE); \
    g_cheat_unlock_all = (unlockAll == JNI_TRUE); \
    if (g_game_loaded) { \
        apply_jojo_usa_cheats(); \
    } \
} \
JNIEXPORT jint JNICALL PKG_PREFIX##_nativeGetVideoWidth(JNIEnv *, jobject) { \
    return static_cast<jint>(g_video_width); \
} \
JNIEXPORT jint JNICALL PKG_PREFIX##_nativeGetVideoHeight(JNIEnv *, jobject) { \
    return static_cast<jint>(g_video_height); \
} \
JNIEXPORT jint JNICALL PKG_PREFIX##_nativeCopyVideoFrame(JNIEnv *env, jobject, jintArray outPixels) { \
    std::lock_guard<std::mutex> lock(g_video_mutex); \
    if (g_frame_buffer.empty() || !outPixels) return 0; \
    jsize len = env->GetArrayLength(outPixels); \
    jsize count = static_cast<jsize>(g_frame_buffer.size()); \
    if (len < count) count = len; \
    env->SetIntArrayRegion(outPixels, 0, count, reinterpret_cast<const jint *>(g_frame_buffer.data())); \
    return count; \
} \
JNIEXPORT jint JNICALL PKG_PREFIX##_nativeReadAudioSamples(JNIEnv *env, jobject, jshortArray outSamples) { \
    std::lock_guard<std::mutex> lock(g_audio_mutex); \
    if (g_audio_buffer.empty() || !outSamples) return 0; \
    jsize len = env->GetArrayLength(outSamples); \
    jsize count = static_cast<jsize>(g_audio_buffer.size()); \
    if (len < count) count = len; \
    env->SetShortArrayRegion(outSamples, 0, count, g_audio_buffer.data()); \
    g_audio_buffer.erase(g_audio_buffer.begin(), g_audio_buffer.begin() + count); \
    return count; \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeResetGame(JNIEnv *, jobject) { \
    if (g_core_initialized && g_game_loaded && p_retro_reset) p_retro_reset(); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeShutdown(JNIEnv *, jobject) { \
    if (g_game_loaded) { \
        save_sram_from_core(); \
        if (p_retro_unload_game) p_retro_unload_game(); \
        g_game_loaded = false; \
    } \
    if (g_core_initialized && p_retro_deinit) { \
        p_retro_deinit(); \
        g_core_initialized = false; \
    } \
}

extern "C" {
    DEFINE_JNI_BRIDGE(Java_com_jojo_psx_NativeCore)
    DEFINE_JNI_BRIDGE(Java_com_jojo_ps1_NativeCore)
}
