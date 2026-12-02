#include "ps1_engine.h"
#include <fstream>
#include <vector>
#include <cstring>
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "JoJoPS1Core", __VA_ARGS__)

static std::vector<uint32_t> g_frameBuffer(PS1_FB_WIDTH * PS1_FB_HEIGHT, 0xFF101018);
static uint16_t g_padMask = 0xFFFF;
static std::string g_loadedRom;
static std::string g_memcard1Path;
static uint32_t g_frameCounter = 0;
static bool g_romValid = false;

bool ps1_init(const std::string& romPath, const std::string& saveBaseDir) {
    g_loadedRom = romPath;
    g_memcard1Path = saveBaseDir + "/saves/memcard1.mcr";

    std::ifstream romFile(g_loadedRom, std::ios::binary | std::ios::ate);
    if (!romFile.is_open()) {
        LOGI("Gagal membuka ROM: %s", g_loadedRom.c_str());
        g_romValid = false;
        return false;
    }

    std::streamsize romSize = romFile.tellg();
    romFile.seekg(0, std::ios::beg);
    char header[16] = {0};
    romFile.read(header, sizeof(header));
    romFile.close();

    g_romValid = (romSize > 0);
    LOGI("ROM berhasil dimuat (%lld bytes) | Save path: %s", (long long)romSize, g_memcard1Path.c_str());
    return g_romValid;
}

void ps1_set_pad_mask(uint16_t mask) {
    g_padMask = mask;
}

void ps1_step_frame() {
    g_frameCounter++;

    for (int y = 0; y < PS1_FB_HEIGHT; ++y) {
        for (int x = 0; x < PS1_FB_WIDTH; ++x) {
            uint8_t r = static_cast<uint8_t>((x + g_frameCounter) & 0x3F);
            uint8_t g = static_cast<uint8_t>((y + (g_frameCounter >> 1)) & 0x2F);
            uint8_t b = g_romValid ? 0x68 : 0x20;
            g_frameBuffer[y * PS1_FB_WIDTH + x] = (0xFFu << 24) | (b << 16) | (g << 8) | r;
        }
    }

    for (int bit = 0; bit < 16; ++bit) {
        bool pressed = ((g_padMask & (1u << bit)) == 0);
        uint32_t color = pressed ? 0xFF00E5FF : 0xFF2A2A3A;
        int startX = 16 + bit * 18;
        for (int py = 12; py < 24; ++py) {
            for (int px = startX; px < startX + 12; ++px) {
                g_frameBuffer[py * PS1_FB_WIDTH + px] = color;
            }
        }
    }
}

const uint32_t* ps1_get_framebuffer() {
    return g_frameBuffer.data();
}

bool ps1_save_state(const std::string& statePath) {
    std::ofstream out(statePath, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(&g_frameCounter), sizeof(g_frameCounter));
    out.write(reinterpret_cast<const char*>(g_frameBuffer.data()), g_frameBuffer.size() * sizeof(uint32_t));
    return true;
}

bool ps1_load_state(const std::string& statePath) {
    std::ifstream in(statePath, std::ios::binary);
    if (!in.is_open()) return false;
    in.read(reinterpret_cast<char*>(&g_frameCounter), sizeof(g_frameCounter));
    in.read(reinterpret_cast<char*>(g_frameBuffer.data()), g_frameBuffer.size() * sizeof(uint32_t));
    return true;
}

void ps1_shutdown() {
    g_romValid = false;
}
