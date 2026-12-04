#include <jni.h>
#include <android/log.h>
#include <dlfcn.h>
#include <dirent.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cmath>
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

#define RETRO_DEVICE_ID_JOYPAD_B      0
#define RETRO_DEVICE_ID_JOYPAD_Y      1
#define RETRO_DEVICE_ID_JOYPAD_SELECT 2
#define RETRO_DEVICE_ID_JOYPAD_START  3
#define RETRO_DEVICE_ID_JOYPAD_UP     4
#define RETRO_DEVICE_ID_JOYPAD_DOWN   5
#define RETRO_DEVICE_ID_JOYPAD_LEFT   6
#define RETRO_DEVICE_ID_JOYPAD_RIGHT  7
#define RETRO_DEVICE_ID_JOYPAD_A      8
#define RETRO_DEVICE_ID_JOYPAD_X      9
#define RETRO_DEVICE_ID_JOYPAD_L      10
#define RETRO_DEVICE_ID_JOYPAD_R      11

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

// Video Buffer (ARGB_8888)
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

// Port 2 Input State (Manual Character Select vs Autonomous Combat Bot)
static bool g_p2_manual_mode = false;
static uint16_t g_p2_manual_mask = 0;
static uint16_t g_p2_cpu_mask = 0;

// Options State
static bool g_bilinear = true;
static int  g_frameskip = 0;
static bool g_sound_enabled = true;
static bool g_dithering = true;
static bool g_enhanced_res = false;
static bool g_analog_mode = false;
static bool g_vs_cpu_bot = true;
static int  g_bot_difficulty = 2; // 0=Easy, 1=Normal, 2=Hard, 3=Nightmare

static int g_sram_autosave_counter = 0;
static std::vector<uint8_t> g_last_saved_sram;

// Region Detection (0 = USA SLUS-01060, -0x2260 = JPN SLPS-02236, +0x340 = EUR SLES-02111)
static bool g_region_detected = false;
static int32_t g_region_delta = 0;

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
    return filename.empty() ? "jojo_ps1_save" : filename;
}

static void format_blank_ps1_memcard(uint8_t *buf) {
    std::memset(buf, 0x00, 131072);

    buf[0] = 'M';
    buf[1] = 'C';
    buf[127] = 0x0E;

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

    std::memcpy(buf + (63 * 128), buf, 128);
}

static bool is_memcard_non_blank(const uint8_t *buf, size_t len) {
    if (!buf || len < 131072) return false;
    if (buf[0] != 'M' || buf[1] != 'C') return false;
    for (int block = 1; block < 16; ++block) {
        uint8_t flag = buf[block * 128];
        if (flag == 0x51 || flag == 0x52 || flag == 0x53) {
            return true;
        }
    }
    return false;
}

static bool read_memcard_file(const std::string &path, std::vector<uint8_t> &out_buf) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out_buf.resize(131072);
    size_t n = std::fread(out_buf.data(), 1, 131072, f);
    std::fclose(f);
    return (n == 131072 && out_buf[0] == 'M' && out_buf[1] == 'C');
}

static void write_memcard_file(const std::string &path, const uint8_t *data, size_t size) {
    if (!data || size < 131072) return;
    FILE *f = std::fopen(path.c_str(), "wb");
    if (f) {
        std::fwrite(data, 1, 131072, f);
        std::fflush(f);
        std::fclose(f);
    }
}

static void sync_all_memcard_files(const uint8_t *data, size_t size) {
    if (!data || size < 131072 || g_save_dir.empty()) return;
    mkdir(g_save_dir.c_str(), 0775);

    std::string stem = get_rom_stem(g_current_rom_path);
    write_memcard_file(g_save_dir + "/card1.mcd", data, size);
    write_memcard_file(g_save_dir + "/" + stem + ".srm", data, size);
    write_memcard_file(g_save_dir + "/default.srm", data, size);
}

static void prepare_memcards_before_load() {
    if (g_save_dir.empty()) return;
    mkdir(g_save_dir.c_str(), 0775);

    std::string stem = get_rom_stem(g_current_rom_path);
    std::string paths[3] = {
        g_save_dir + "/card1.mcd",
        g_save_dir + "/" + stem + ".srm",
        g_save_dir + "/default.srm"
    };

    std::vector<uint8_t> best_card;
    for (const auto &p : paths) {
        std::vector<uint8_t> tmp;
        if (read_memcard_file(p, tmp)) {
            if (is_memcard_non_blank(tmp.data(), tmp.size())) {
                best_card = tmp;
                break;
            }
            if (best_card.empty()) {
                best_card = tmp;
            }
        }
    }

    if (best_card.empty()) {
        best_card.resize(131072);
        format_blank_ps1_memcard(best_card.data());
    }

    sync_all_memcard_files(best_card.data(), best_card.size());
}

static void save_sram_from_core(bool force_write) {
    if (!p_retro_get_memory_data || !p_retro_get_memory_size || g_save_dir.empty()) return;
    auto *sram = static_cast<uint8_t *>(p_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
    size_t size = p_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!sram || size < 131072) return;

    if (sram[0] != 'M' || sram[1] != 'C') return;

    if (!force_write && g_last_saved_sram.size() == 131072 &&
        std::memcmp(g_last_saved_sram.data(), sram, 131072) == 0) {
        return;
    }

    g_last_saved_sram.assign(sram, sram + 131072);
    sync_all_memcard_files(sram, 131072);
}

static void load_sram_into_core() {
    if (!p_retro_get_memory_data || !p_retro_get_memory_size || g_save_dir.empty()) return;
    auto *sram = static_cast<uint8_t *>(p_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
    size_t size = p_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if (!sram || size < 131072) return;

    std::string stem = get_rom_stem(g_current_rom_path);
    std::string paths[3] = {
        g_save_dir + "/card1.mcd",
        g_save_dir + "/" + stem + ".srm",
        g_save_dir + "/default.srm"
    };

    std::vector<uint8_t> loaded_card;
    for (const auto &p : paths) {
        std::vector<uint8_t> tmp;
        if (read_memcard_file(p, tmp)) {
            if (is_memcard_non_blank(tmp.data(), tmp.size())) {
                loaded_card = tmp;
                break;
            }
            if (loaded_card.empty()) {
                loaded_card = tmp;
            }
        }
    }

    if (loaded_card.empty()) {
        loaded_card.resize(131072);
        format_blank_ps1_memcard(loaded_card.data());
    }

    std::memcpy(sram, loaded_card.data(), 131072);
    g_last_saved_sram = loaded_card;
    sync_all_memcard_files(sram, 131072);
}

// ============================================================================
// PS1 RAM Inspection & Region Detection (Read-Only for Smart AI)
// ============================================================================
static const uint8_t *get_ps1_main_ram(size_t *out_size) {
    if (p_retro_get_memory_data && p_retro_get_memory_size) {
        const auto *ram = static_cast<const uint8_t *>(p_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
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

static inline uint8_t read_ram8(const uint8_t *ram, size_t ram_size, int32_t offset) {
    if (offset >= 0 && static_cast<size_t>(offset) < ram_size) {
        return ram[offset];
    }
    return 0;
}

static inline uint16_t read_ram16(const uint8_t *ram, size_t ram_size, int32_t offset) {
    if (offset >= 0 && static_cast<size_t>(offset + 1) < ram_size) {
        return static_cast<uint16_t>(ram[offset]) |
               (static_cast<uint16_t>(ram[offset + 1]) << 8);
    }
    return 0;
}

static void detect_jojo_region(const uint8_t *ram, size_t ram_size) {
    if (g_region_detected || !ram || ram_size < 0x100000) return;

    const size_t scan_limit = (ram_size < 0x0A0000) ? ram_size : 0x0A0000;
    for (size_t i = 0; i + 11 < scan_limit; ++i) {
        if (ram[i] == 'S' && ram[i + 1] == 'L') {
            if (std::memcmp(ram + i, "SLUS_010.60", 11) == 0 ||
                std::memcmp(ram + i, "SLUS-01060", 10) == 0) {
                g_region_delta = 0;
                g_region_detected = true;
                return;
            }
            if (std::memcmp(ram + i, "SLPS_022.36", 11) == 0 ||
                std::memcmp(ram + i, "SLPS-02236", 10) == 0) {
                g_region_delta = -0x2260;
                g_region_detected = true;
                return;
            }
            if (std::memcmp(ram + i, "SLES_021.11", 11) == 0 ||
                std::memcmp(ram + i, "SLES-02111", 10) == 0) {
                g_region_delta = 0x340;
                g_region_detected = true;
                return;
            }
        }
    }

    const int32_t deltas[3] = { 0, -0x2260, 0x340 };
    for (int32_t d : deltas) {
        uint8_t t = read_ram8(ram, ram_size, 0x0C4A50 + d);
        uint16_t hp1 = read_ram16(ram, ram_size, 0x0C4F98 + d);
        uint16_t hp2 = read_ram16(ram, ram_size, 0x0C53B8 + d);
        uint16_t st1 = read_ram16(ram, ram_size, 0x0C523E + d);
        uint16_t st2 = read_ram16(ram, ram_size, 0x0C565E + d);
        int16_t x1 = static_cast<int16_t>(read_ram16(ram, ram_size, 0x0C4FA8 + d));
        int16_t x2 = static_cast<int16_t>(read_ram16(ram, ram_size, 0x0C53C8 + d));
        if (t >= 1 && t <= 0x63 &&
            hp1 >= 1 && hp1 <= 0x90 &&
            hp2 >= 1 && hp2 <= 0x90 &&
            st1 <= 0x64 && st2 <= 0x64 &&
            x1 != x2 && std::abs(static_cast<int>(x1) - static_cast<int>(x2)) <= 700) {
            g_region_delta = d;
            g_region_detected = true;
            return;
        }
    }
}

// ============================================================================
// High-Intelligence Versus Mode Combat Bot AI (4 Difficulty Levels)
// Strictly active ONLY during verified fight rounds; NEVER presses menu buttons!
// ============================================================================
static uint32_t g_ai_rng = 0x2468ACE1u;
static int g_active_round_streak = 0;

struct AiStep {
    uint16_t mask;
    int frames;
};

static constexpr int MAX_AI_SEQ = 12;
static AiStep g_ai_seq[MAX_AI_SEQ];
static int g_ai_seq_len = 0;
static int g_ai_seq_idx = 0;
static int g_ai_step_rem = 0;
static int g_ai_stand_cooldown = 0;

static inline uint32_t ai_rand() {
    g_ai_rng = g_ai_rng * 1664525u + 1013904223u;
    return g_ai_rng;
}

static void clear_ai_sequence() {
    g_ai_seq_len = 0;
    g_ai_seq_idx = 0;
    g_ai_step_rem = 0;
}

static void push_ai_step(uint16_t mask, int frames) {
    if (g_ai_seq_len < MAX_AI_SEQ && frames > 0) {
        g_ai_seq[g_ai_seq_len++] = { mask, frames };
    }
}

static void start_ai_sequence() {
    if (g_ai_seq_len > 0) {
        g_ai_seq_idx = 0;
        g_ai_step_rem = g_ai_seq[0].frames;
    }
}

static void update_p2_cpu_ai() {
    if (!g_vs_cpu_bot) {
        g_p2_cpu_mask = 0;
        g_active_round_streak = 0;
        clear_ai_sequence();
        return;
    }

    size_t ram_size = 0;
    const uint8_t *ram = get_ps1_main_ram(&ram_size);
    if (!ram || ram_size < 0x100000) {
        g_p2_cpu_mask = 0;
        g_active_round_streak = 0;
        clear_ai_sequence();
        return;
    }

    detect_jojo_region(ram, ram_size);
    if (!g_region_detected) {
        // Never send any button until JoJo PS1 region & match state are confirmed
        g_p2_cpu_mask = 0;
        g_active_round_streak = 0;
        clear_ai_sequence();
        return;
    }

    int32_t d = g_region_delta;
    uint8_t timer = read_ram8(ram, ram_size, 0x0C4A50 + d);
    uint16_t p1_hp = read_ram16(ram, ram_size, 0x0C4F98 + d);
    uint16_t p2_hp = read_ram16(ram, ram_size, 0x0C53B8 + d);
    uint16_t p1_stand = read_ram16(ram, ram_size, 0x0C523E + d);
    uint16_t p2_stand = read_ram16(ram, ram_size, 0x0C565E + d);
    int16_t p1_x = static_cast<int16_t>(read_ram16(ram, ram_size, 0x0C4FA8 + d));
    int16_t p2_x = static_cast<int16_t>(read_ram16(ram, ram_size, 0x0C53C8 + d));
    int dist_x = std::abs(static_cast<int>(p1_x) - static_cast<int>(p2_x));

    bool valid_fight_frame = (timer >= 1 && timer <= 0x63 &&
                              p1_hp >= 1 && p1_hp <= 0x90 &&
                              p2_hp >= 1 && p2_hp <= 0x90 &&
                              p1_stand <= 0x64 && p2_stand <= 0x64 &&
                              p1_x != p2_x && dist_x <= 700);

    if (!valid_fight_frame) {
        // On menus, character select, or KO transition: Bot stays 100% silent!
        g_active_round_streak = 0;
        g_p2_cpu_mask = 0;
        clear_ai_sequence();
        return;
    }

    // Require 8 consecutive valid fight frames before activating Bot AI
    if (g_active_round_streak < 8) {
        g_active_round_streak++;
        g_p2_cpu_mask = 0;
        return;
    }

    // Once active fight begins, automatically return manual control back to Player 1
    if (g_p2_manual_mode) {
        g_p2_manual_mode = false;
        g_p2_manual_mask = 0;
    }

    if (g_ai_stand_cooldown > 0) g_ai_stand_cooldown--;

    constexpr uint16_t BTN_STAND = (1u << RETRO_DEVICE_ID_JOYPAD_B); // Cross
    constexpr uint16_t BTN_LIGHT = (1u << RETRO_DEVICE_ID_JOYPAD_Y); // Square
    constexpr uint16_t BTN_MED   = (1u << RETRO_DEVICE_ID_JOYPAD_X); // Triangle
    constexpr uint16_t BTN_HEAVY = (1u << RETRO_DEVICE_ID_JOYPAD_A); // Circle
    constexpr uint16_t BTN_SUPER = (1u << RETRO_DEVICE_ID_JOYPAD_R); // R1 (L+M+H)
    constexpr uint16_t BTN_UP    = (1u << RETRO_DEVICE_ID_JOYPAD_UP);
    constexpr uint16_t BTN_DOWN  = (1u << RETRO_DEVICE_ID_JOYPAD_DOWN);

    int diff = static_cast<int>(p1_x) - static_cast<int>(p2_x);
    uint16_t toward = (diff >= 0) ? (1u << RETRO_DEVICE_ID_JOYPAD_RIGHT)
                                  : (1u << RETRO_DEVICE_ID_JOYPAD_LEFT);
    uint16_t away   = (diff >= 0) ? (1u << RETRO_DEVICE_ID_JOYPAD_LEFT)
                                  : (1u << RETRO_DEVICE_ID_JOYPAD_RIGHT);

    uint8_t p2_super_stocks = read_ram8(ram, ram_size, 0x0C5684 + d);
    bool p1_is_attacking = (g_joypad_mask & (BTN_LIGHT | BTN_MED | BTN_HEAVY | BTN_SUPER)) != 0;
    bool p1_is_jumping   = (g_joypad_mask & BTN_UP) != 0;

    // Reactive Guard / Counter-Interrupt on Hard (2) & Nightmare (3)
    if (g_bot_difficulty >= 2 && dist_x < 85 && p1_is_attacking) {
        uint32_t react_roll = (ai_rand() >> 8) % 100u;
        uint32_t block_chance = (g_bot_difficulty == 3) ? 72u : 45u;
        if (react_roll < block_chance) {
            clear_ai_sequence();
            // High/Low alternating guard
            uint16_t guard_mask = away | (((ai_rand() & 1u) != 0) ? BTN_DOWN : 0);
            push_ai_step(guard_mask, (g_bot_difficulty == 3) ? 10 : 14);
            if (g_bot_difficulty == 3 && dist_x < 65) {
                // Punish right after block
                push_ai_step(BTN_LIGHT, 4);
                push_ai_step(BTN_MED, 5);
                push_ai_step(BTN_HEAVY, 6);
            }
            start_ai_sequence();
        }
    }

    // Continue executing active combo / movement sequence
    if (g_ai_seq_idx < g_ai_seq_len && g_ai_step_rem > 0) {
        g_p2_cpu_mask = g_ai_seq[g_ai_seq_idx].mask;
        g_ai_step_rem--;
        if (g_ai_step_rem <= 0) {
            g_ai_seq_idx++;
            if (g_ai_seq_idx < g_ai_seq_len) {
                g_ai_step_rem = g_ai_seq[g_ai_seq_idx].frames;
            } else {
                clear_ai_sequence();
            }
        }
        return;
    }

    // Plan next tactical action based on Difficulty (0=Easy, 1=Normal, 2=Hard, 3=Nightmare)
    clear_ai_sequence();
    uint32_t roll = (ai_rand() >> 8) % 100u;

    // Summon Stand periodically if Stand gauge is healthy (Normal+)
    if (g_bot_difficulty >= 1 && p2_stand >= 40 && g_ai_stand_cooldown == 0 && roll < 14u) {
        g_ai_stand_cooldown = 240;
        push_ai_step(BTN_STAND, 4);
        push_ai_step(0, 3);
        start_ai_sequence();
        g_p2_cpu_mask = g_ai_seq[0].mask;
        return;
    }

    if (g_bot_difficulty == 0) {
        // EASY: Slow, predictable, basic pokes
        if (dist_x > 100) {
            if (roll < 55) {
                push_ai_step(toward, 22);
            } else if (roll < 75) {
                push_ai_step(0, 20);
            } else {
                push_ai_step(toward | BTN_MED, 7);
                push_ai_step(0, 16);
            }
        } else {
            if (roll < 30) {
                push_ai_step(BTN_LIGHT, 6);
                push_ai_step(0, 18);
            } else if (roll < 50) {
                push_ai_step(BTN_MED, 7);
                push_ai_step(0, 20);
            } else if (roll < 75) {
                push_ai_step(away, 18);
            } else {
                push_ai_step(0, 22);
            }
        }
    } else if (g_bot_difficulty == 1) {
        // NORMAL: Steady pressure, 2-hit combos, projectiles
        if (dist_x > 120) {
            if (roll < 45) {
                push_ai_step(toward, 16);
            } else if (roll < 75) {
                // QCF + Heavy (Projectile / Special)
                push_ai_step(BTN_DOWN, 3);
                push_ai_step(BTN_DOWN | toward, 3);
                push_ai_step(toward | BTN_HEAVY, 6);
                push_ai_step(0, 10);
            } else {
                push_ai_step(toward | BTN_UP, 10);
                push_ai_step(BTN_HEAVY, 6);
            }
        } else if (dist_x > 65) {
            if (roll < 40) {
                push_ai_step(toward, 12);
            } else if (roll < 70) {
                push_ai_step(BTN_MED, 5);
                push_ai_step(BTN_HEAVY, 7);
                push_ai_step(0, 10);
            } else {
                push_ai_step(away, 12);
            }
        } else {
            if (roll < 45) {
                push_ai_step(BTN_LIGHT, 4);
                push_ai_step(BTN_MED, 5);
                push_ai_step(0, 10);
            } else if (roll < 70) {
                push_ai_step(BTN_DOWN | BTN_HEAVY, 6);
                push_ai_step(0, 10);
            } else {
                push_ai_step(away | BTN_DOWN, 14);
            }
        }
    } else {
        // HARD (2) & NIGHTMARE (3): Dashes, 3-hit BnB Combos, Anti-Air, Super Combos!
        bool is_nightmare = (g_bot_difficulty == 3);
        int recovery = is_nightmare ? 2 : 6;

        // Anti-air when P1 jumps in
        if (p1_is_jumping && dist_x < 120 && roll < (is_nightmare ? 75u : 50u)) {
            push_ai_step(BTN_DOWN | BTN_HEAVY, 7);
            push_ai_step(0, recovery);
        }
        // Unleash Super Combo (QCF + R1) when meter >= 1
        else if (p2_super_stocks >= 1 && dist_x < 150 && roll < (is_nightmare ? 34u : 20u)) {
            push_ai_step(BTN_DOWN, 2);
            push_ai_step(BTN_DOWN | toward, 2);
            push_ai_step(toward, 2);
            push_ai_step(toward | BTN_SUPER, 6);
            push_ai_step(0, recovery);
        }
        else if (dist_x > 125) {
            if (roll < 45) {
                // Real Forward Dash (toward -> neutral -> toward)
                push_ai_step(toward, 2);
                push_ai_step(0, 2);
                push_ai_step(toward, 10);
            } else if (roll < 78) {
                // QCF + Heavy Special / Projectile
                push_ai_step(BTN_DOWN, 2);
                push_ai_step(BTN_DOWN | toward, 2);
                push_ai_step(toward | BTN_HEAVY, 6);
                push_ai_step(0, recovery);
            } else {
                // Jump-in heavy pressure
                push_ai_step(toward | BTN_UP, 11);
                push_ai_step(BTN_HEAVY, 6);
            }
        } else if (dist_x > 62) {
            if (roll < 38) {
                // Dash-in attack
                push_ai_step(toward, 2);
                push_ai_step(0, 2);
                push_ai_step(toward, 7);
                push_ai_step(BTN_MED, 5);
                push_ai_step(BTN_HEAVY, 6);
            } else if (roll < 72) {
                // Mid-range Special Move
                push_ai_step(BTN_DOWN, 2);
                push_ai_step(BTN_DOWN | toward, 2);
                push_ai_step(toward | BTN_MED, 6);
                push_ai_step(0, recovery);
            } else {
                // Low sweep poke
                push_ai_step(BTN_DOWN | BTN_HEAVY, 6);
                push_ai_step(0, recovery);
            }
        } else {
            // Close-quarters relentless combo pressure
            if (roll < 42) {
                // Full 3-hit Light -> Medium -> Heavy -> Special cancel!
                push_ai_step(BTN_LIGHT, 4);
                push_ai_step(BTN_MED, 4);
                push_ai_step(BTN_HEAVY, 5);
                push_ai_step(BTN_DOWN, 2);
                push_ai_step(BTN_DOWN | toward, 2);
                push_ai_step(toward | BTN_HEAVY, 6);
                push_ai_step(0, recovery);
            } else if (roll < 68) {
                // Low-to-Overhead mixup
                push_ai_step(BTN_DOWN | BTN_LIGHT, 4);
                push_ai_step(BTN_DOWN | BTN_MED, 5);
                push_ai_step(toward | BTN_HEAVY, 6);
                push_ai_step(0, recovery);
            } else if (roll < 85) {
                // Throw / Heavy grab attempt
                push_ai_step(toward | BTN_HEAVY, 5);
                push_ai_step(0, recovery);
            } else {
                // Defensive crouch guard
                push_ai_step(away | BTN_DOWN, is_nightmare ? 8 : 12);
            }
        }
    }

    start_ai_sequence();
    if (g_ai_seq_len > 0) {
        g_p2_cpu_mask = g_ai_seq[0].mask;
    } else {
        g_p2_cpu_mask = 0;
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
            if (key == "pcsx_rearmed_neon_enhancement_enable") {
                var->value = "disabled";
                return true;
            }
            if (key == "pcsx_rearmed_pad1type") {
                var->value = g_analog_mode ? "analog" : "standard";
                return true;
            }
            if (key == "pcsx_rearmed_pad2type") {
                var->value = "standard";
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

static inline uint32_t pack_argb8888(uint8_t r, uint8_t g, uint8_t b) {
    return (0xFFu << 24) |
           (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(b);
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
                    dst_row[x] = 0xFF000000u | (src32[x] & 0x00FFFFFFu);
                }
            } else if (g_pixel_format == RETRO_PIXEL_FORMAT_0RGB1555) {
                const auto *src16 = reinterpret_cast<const uint16_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint16_t p = src16[x];
                    uint8_t r = ((p >> 10) & 0x1F) * 255 / 31;
                    uint8_t g = ((p >> 5) & 0x1F) * 255 / 31;
                    uint8_t b = (p & 0x1F) * 255 / 31;
                    dst_row[x] = pack_argb8888(r, g, b);
                }
            } else {
                const auto *src16 = reinterpret_cast<const uint16_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint16_t p = src16[x];
                    uint8_t r = ((p >> 11) & 0x1F) * 255 / 31;
                    uint8_t g = ((p >> 5) & 0x3F) * 255 / 63;
                    uint8_t b = (p & 0x1F) * 255 / 31;
                    dst_row[x] = pack_argb8888(r, g, b);
                }
            }
        } else {
            uint32_t *dst_row0 = g_frame_buffer.data() + static_cast<size_t>(y * 2) * out_w;
            uint32_t *dst_row1 = dst_row0 + out_w;

            if (g_pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
                const auto *src32 = reinterpret_cast<const uint32_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint32_t argb = 0xFF000000u | (src32[x] & 0x00FFFFFFu);
                    dst_row0[x * 2]     = argb;
                    dst_row0[x * 2 + 1] = argb;
                    dst_row1[x * 2]     = argb;
                    dst_row1[x * 2 + 1] = argb;
                }
            } else if (g_pixel_format == RETRO_PIXEL_FORMAT_0RGB1555) {
                const auto *src16 = reinterpret_cast<const uint16_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint16_t p = src16[x];
                    uint8_t r = ((p >> 10) & 0x1F) * 255 / 31;
                    uint8_t g = ((p >> 5) & 0x1F) * 255 / 31;
                    uint8_t b = (p & 0x1F) * 255 / 31;
                    uint32_t argb = pack_argb8888(r, g, b);
                    dst_row0[x * 2]     = argb;
                    dst_row0[x * 2 + 1] = argb;
                    dst_row1[x * 2]     = argb;
                    dst_row1[x * 2 + 1] = argb;
                }
            } else {
                const auto *src16 = reinterpret_cast<const uint16_t *>(row);
                for (unsigned x = 0; x < width; ++x) {
                    uint16_t p = src16[x];
                    uint8_t r = ((p >> 11) & 0x1F) * 255 / 31;
                    uint8_t g = ((p >> 5) & 0x3F) * 255 / 63;
                    uint8_t b = (p & 0x1F) * 255 / 31;
                    uint32_t argb = pack_argb8888(r, g, b);
                    dst_row0[x * 2]     = argb;
                    dst_row0[x * 2 + 1] = argb;
                    dst_row1[x * 2]     = argb;
                    dst_row1[x * 2 + 1] = argb;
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
    if (port == 0) {
        if (g_p2_manual_mode) return 0;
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

    if (port == 1) {
        if (device == RETRO_DEVICE_JOYPAD && id < 16) {
            if (g_p2_manual_mode) {
                return (g_p2_manual_mask & (1u << id)) ? 1 : 0;
            }
            if (g_vs_cpu_bot) {
                return (g_p2_cpu_mask & (1u << id)) ? 1 : 0;
            }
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
    prepare_memcards_before_load();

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
        save_sram_from_core(true);
        p_retro_unload_game();
        g_game_loaded = false;
    }

    g_region_detected = false;
    g_region_delta = 0;
    g_active_round_streak = 0;
    g_p2_manual_mode = false;
    g_p2_manual_mask = 0;
    g_p2_cpu_mask = 0;
    clear_ai_sequence();
    g_last_saved_sram.clear();

    prepare_memcards_before_load();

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
        p_retro_set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
    }

    load_sram_into_core();
    g_game_loaded = true;
    return JNI_TRUE;
}

static void impl_run_frame() {
    if (!g_core_initialized || !g_game_loaded || !p_retro_run) return;

    update_p2_cpu_ai();
    p_retro_run();

    if (++g_sram_autosave_counter >= 60) {
        g_sram_autosave_counter = 0;
        save_sram_from_core(false);
    }
}

// ============================================================================
// JNI Exports (com.jojo.psx & com.jojo.ps1)
// ============================================================================
#define DEFINE_JNI_BRIDGE(PKG_PREFIX) \
JNIEXPORT jboolean JNICALL PKG_PREFIX##_nativeInitCore(JNIEnv *env, jobject, jstring sysDir, jstring saveDir) { \
    return impl_init_core(env, sysDir, saveDir); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeUpdateSaveDir(JNIEnv *env, jobject, jstring saveDir) { \
    const char *save_c = env->GetStringUTFChars(saveDir, nullptr); \
    std::string new_dir = save_c ? save_c : ""; \
    if (save_c) env->ReleaseStringUTFChars(saveDir, save_c); \
    if (!new_dir.empty() && new_dir != g_save_dir) { \
        g_save_dir = new_dir; \
        mkdir(g_save_dir.c_str(), 0775); \
        if (g_game_loaded) { \
            save_sram_from_core(true); \
        } else { \
            prepare_memcards_before_load(); \
        } \
    } \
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
    if (g_game_loaded) save_sram_from_core(true); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeSetInputState(JNIEnv *, jobject, jint buttonMask, jint lx, jint ly, jint rx, jint ry) { \
    g_joypad_mask = static_cast<uint16_t>(buttonMask & 0xFFFF); \
    g_analog_lx = static_cast<int16_t>(lx); \
    g_analog_ly = static_cast<int16_t>(ly); \
    g_analog_rx = static_cast<int16_t>(rx); \
    g_analog_ry = static_cast<int16_t>(ry); \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeSetP2ManualInput(JNIEnv *, jobject, jboolean active, jint buttonMask) { \
    g_p2_manual_mode = (active == JNI_TRUE); \
    g_p2_manual_mask = static_cast<uint16_t>(buttonMask & 0xFFFF); \
} \
JNIEXPORT jboolean JNICALL PKG_PREFIX##_nativeIsP2ManualActive(JNIEnv *, jobject) { \
    return g_p2_manual_mode ? JNI_TRUE : JNI_FALSE; \
} \
JNIEXPORT void JNICALL PKG_PREFIX##_nativeApplyConfig( \
    JNIEnv *, jobject, \
    jint bilinear, jint frameskip, jint soundEnabled, \
    jint dithering, jint enhancedRes, jint analogMode, \
    jint vsCpuBot, jint botDifficulty \
) { \
    g_bilinear = (bilinear != 0); \
    g_frameskip = frameskip; \
    g_sound_enabled = (soundEnabled != 0); \
    g_dithering = (dithering != 0); \
    g_enhanced_res = (enhancedRes != 0); \
    g_analog_mode = (analogMode != 0); \
    g_vs_cpu_bot = (vsCpuBot != 0); \
    g_bot_difficulty = botDifficulty; \
    g_vars_dirty = true; \
    if (g_game_loaded && p_retro_set_controller_port_device) { \
        p_retro_set_controller_port_device(0, g_analog_mode ? RETRO_DEVICE_ANALOG : RETRO_DEVICE_JOYPAD); \
        p_retro_set_controller_port_device(1, RETRO_DEVICE_JOYPAD); \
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
        save_sram_from_core(true); \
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
