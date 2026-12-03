#include "psx_renderer.h"
#include <GLES2/gl2.h>
#include <android/log.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#define RLOG_TAG "PSX_GLES2"
#define RLOGI(...) __android_log_print(ANDROID_LOG_INFO, RLOG_TAG, __VA_ARGS__)
#define RLOGE(...) __android_log_print(ANDROID_LOG_ERROR, RLOG_TAG, __VA_ARGS__)

namespace {

GLuint g_program = 0;
GLuint g_texture = 0;
GLint g_posAttr = -1;
GLint g_uvAttr = -1;
GLint g_texUniform = -1;

int g_surfaceWidth = 1280;
int g_surfaceHeight = 720;
uint32_t g_frameCounter = 0;

alignas(16) std::array<uint32_t, psx::render::kDefaultFbWidth * psx::render::kDefaultFbHeight> g_framebuffer{};

constexpr const char* kVertexShaderSrc = R"(
attribute vec2 aPos;
attribute vec2 aUv;
varying vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

constexpr const char* kFragmentShaderSrc = R"(
precision mediump float;
varying vec2 vUv;
uniform sampler2D uTex;
void main() {
    gl_FragColor = texture2D(uTex, vUv);
}
)";

// Font bitmap 5x7 ASCII minimal untuk menampilkan status BIOS/ROM & input di layar OpenGL ES
struct Glyph5x7 {
    char ch;
    uint8_t rows[7];
};

constexpr Glyph5x7 kFontTable[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
    {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}},
    {'/', {0x01, 0x02, 0x04, 0x08, 0x10, 0x00, 0x00}},
    {'_', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}},
    {'(', {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}},
    {')', {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}},
    {'[', {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}},
    {']', {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}},
    {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
    {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
    {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
    {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
    {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
    {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}},
    {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
    {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
};

constexpr uint32_t PackRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) noexcept {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8)  |
           static_cast<uint32_t>(r);
}

void FillRect(int x, int y, int w, int h, uint32_t color) noexcept {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(psx::render::kDefaultFbWidth, x + w);
    const int y1 = std::min(psx::render::kDefaultFbHeight, y + h);
    for (int py = y0; py < y1; ++py) {
        uint32_t* row = &g_framebuffer[static_cast<size_t>(py) * psx::render::kDefaultFbWidth];
        for (int px = x0; px < x1; ++px) {
            row[px] = color;
        }
    }
}

void DrawChar(int x, int y, char c, uint32_t color) noexcept {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - ('a' - 'A'));
    }
    const Glyph5x7* glyph = &kFontTable[0];
    for (const auto& entry : kFontTable) {
        if (entry.ch == c) {
            glyph = &entry;
            break;
        }
    }
    for (int row = 0; row < 7; ++row) {
        const int py = y + row;
        if (py < 0 || py >= psx::render::kDefaultFbHeight) continue;
        const uint8_t bits = glyph->rows[row];
        for (int col = 0; col < 5; ++col) {
            if ((bits & (1u << (4 - col))) != 0) {
                const int px = x + col;
                if (px >= 0 && px < psx::render::kDefaultFbWidth) {
                    g_framebuffer[static_cast<size_t>(py) * psx::render::kDefaultFbWidth + px] = color;
                }
            }
        }
    }
}

void DrawText(int x, int y, const std::string& text, uint32_t color) noexcept {
    int cursorX = x;
    for (char c : text) {
        if (cursorX + 6 >= psx::render::kDefaultFbWidth) break;
        DrawChar(cursorX, y, c, color);
        cursorX += 6;
    }
}

void DrawPadIndicator(int x, int y, const char* label, bool pressed) noexcept {
    const uint32_t bg = pressed ? PackRGBA(37, 99, 235) : PackRGBA(30, 41, 59);
    const uint32_t fg = pressed ? PackRGBA(255, 255, 255) : PackRGBA(148, 163, 184);
    const int len = static_cast<int>(std::strlen(label));
    const int boxW = len * 6 + 6;
    FillRect(x, y, boxW, 13, bg);
    DrawText(x + 3, y + 3, label, fg);
}

GLuint CompileShader(GLenum type, const char* src) noexcept {
    GLuint shader = glCreateShader(type);
    if (shader == 0) return 0;
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == 0) {
        char infoLog[256] = {0};
        glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
        RLOGE("Shader compile failed: %s", infoLog);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

void UpdateViewportAspect4x3() noexcept {
    if (g_surfaceWidth <= 0 || g_surfaceHeight <= 0) return;
    // Pertahankan rasio layar PS1 4:3 di tengah layar landscape HP
    const float targetAspect = 4.0f / 3.0f;
    const float screenAspect = static_cast<float>(g_surfaceWidth) / static_cast<float>(g_surfaceHeight);
    int vpW = g_surfaceWidth;
    int vpH = g_surfaceHeight;
    int vpX = 0;
    int vpY = 0;
    if (screenAspect > targetAspect) {
        vpW = static_cast<int>(static_cast<float>(g_surfaceHeight) * targetAspect);
        vpX = (g_surfaceWidth - vpW) / 2;
    } else {
        vpH = static_cast<int>(static_cast<float>(g_surfaceWidth) / targetAspect);
        vpY = (g_surfaceHeight - vpH) / 2;
    }
    glViewport(vpX, vpY, vpW, vpH);
}

void RenderBootAndStatusFrame(const uint8_t* biosRam,
                              bool biosReady,
                              const std::string& discTitle,
                              const std::string& discSerial,
                              uint64_t discBytes,
                              uint16_t padMask) noexcept {
    // Latar belakang khas boot screen PS1 (biru gelap ke hitam)
    for (int y = 0; y < psx::render::kDefaultFbHeight; ++y) {
        const uint8_t blue = static_cast<uint8_t>(18 + (y * 22) / psx::render::kDefaultFbHeight);
        const uint32_t rowColor = PackRGBA(10, 14, blue);
        uint32_t* row = &g_framebuffer[static_cast<size_t>(y) * psx::render::kDefaultFbWidth];
        for (int x = 0; x < psx::render::kDefaultFbWidth; ++x) {
            row[x] = rowColor;
        }
    }

    // Header bar
    FillRect(12, 12, 296, 22, PackRGBA(24, 34, 56));
    DrawText(18, 19, "SONY COMPUTER ENTERTAINMENT PS1 ARM64", PackRGBA(255, 255, 255));

    // Diamond logo PS1 sederhana di tengah atas
    const int cx = 160;
    const int cy = 62;
    const int pulse = static_cast<int>(std::sin(static_cast<float>(g_frameCounter) * 0.08f) * 3.0f);
    for (int dy = -16; dy <= 16; ++dy) {
        const int span = 16 - std::abs(dy);
        FillRect(cx - span, cy + dy, span * 2 + 1, 1,
                 (dy < 0) ? PackRGBA(245, 158, 11) : PackRGBA(239, 68, 68));
    }
    FillRect(cx - 4 + pulse, cy - 4, 8, 8, PackRGBA(255, 255, 255));

    // Panel informasi BIOS & Disc
    FillRect(12, 92, 296, 76, PackRGBA(15, 23, 42));
    if (biosReady && biosRam != nullptr) {
        DrawText(18, 100, "BIOS : SCPH1001.BIN EMBEDDED (512 KB OK)", PackRGBA(74, 222, 128));
    } else {
        DrawText(18, 100, "BIOS : NOT READY", PackRGBA(248, 113, 113));
    }

    std::string romLine = "DISC : " + (discTitle.empty() ? std::string("NONE") : discTitle);
    DrawText(18, 114, romLine, PackRGBA(226, 232, 240));

    std::string idLine = "ID   : " + (discSerial.empty() ? std::string("PSX CD-ROM") : discSerial) +
                         " (" + std::to_string(discBytes / (1024ULL * 1024ULL)) + " MB)";
    DrawText(18, 128, idLine, PackRGBA(147, 197, 253));

    DrawText(18, 144, "CORE : READY (HOOK CPU/GPU IN NATIVE_BRIDGE)", PackRGBA(250, 204, 21));

    // Visualisasi tombol controller sentuh secara real-time
    FillRect(12, 176, 296, 52, PackRGBA(15, 23, 42));
    DrawText(18, 182, "CONTROLLER HUD TEST:", PackRGBA(148, 163, 184));

    DrawPadIndicator(18,  194, "UP",   (padMask & psx::render::PAD_UP) != 0);
    DrawPadIndicator(38,  194, "DN",   (padMask & psx::render::PAD_DOWN) != 0);
    DrawPadIndicator(58,  194, "LT",   (padMask & psx::render::PAD_LEFT) != 0);
    DrawPadIndicator(78,  194, "RT",   (padMask & psx::render::PAD_RIGHT) != 0);

    DrawPadIndicator(112, 194, "TRI",  (padMask & psx::render::PAD_TRIANGLE) != 0);
    DrawPadIndicator(138, 194, "CIR",  (padMask & psx::render::PAD_CIRCLE) != 0);
    DrawPadIndicator(164, 194, "CRS",  (padMask & psx::render::PAD_CROSS) != 0);
    DrawPadIndicator(190, 194, "SQR",  (padMask & psx::render::PAD_SQUARE) != 0);

    DrawPadIndicator(18,  211, "L1",   (padMask & psx::render::PAD_L1) != 0);
    DrawPadIndicator(38,  211, "L2",   (padMask & psx::render::PAD_L2) != 0);
    DrawPadIndicator(58,  211, "R1",   (padMask & psx::render::PAD_R1) != 0);
    DrawPadIndicator(78,  211, "R2",   (padMask & psx::render::PAD_R2) != 0);
    DrawPadIndicator(112, 211, "SELECT", (padMask & psx::render::PAD_SELECT) != 0);
    DrawPadIndicator(156, 211, "START",  (padMask & psx::render::PAD_START) != 0);
}

} // namespace

namespace psx::render {

void OnSurfaceCreated() noexcept {
    const GLuint vs = CompileShader(GL_VERTEX_SHADER, kVertexShaderSrc);
    const GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kFragmentShaderSrc);
    if (vs == 0 || fs == 0) {
        return;
    }

    if (g_program != 0) {
        glDeleteProgram(g_program);
    }
    g_program = glCreateProgram();
    glAttachShader(g_program, vs);
    glAttachShader(g_program, fs);
    glLinkProgram(g_program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(g_program, GL_LINK_STATUS, &linked);
    if (linked == 0) {
        RLOGE("Gagal me-link program shader OpenGL ES 2.0");
        glDeleteProgram(g_program);
        g_program = 0;
        return;
    }

    g_posAttr = glGetAttribLocation(g_program, "aPos");
    g_uvAttr = glGetAttribLocation(g_program, "aUv");
    g_texUniform = glGetUniformLocation(g_program, "uTex");

    if (g_texture != 0) {
        glDeleteTextures(1, &g_texture);
    }
    glGenTextures(1, &g_texture);
    glBindTexture(GL_TEXTURE_2D, g_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    g_framebuffer.fill(PackRGBA(0, 0, 0));
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kDefaultFbWidth, kDefaultFbHeight, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, g_framebuffer.data());

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    RLOGI("OpenGL ES 2.0 Surface siap (320x240 RGBA8888).");
}

void OnSurfaceChanged(int surfaceWidth, int surfaceHeight) noexcept {
    g_surfaceWidth = surfaceWidth;
    g_surfaceHeight = surfaceHeight;
    UpdateViewportAspect4x3();
}

void RenderFrame(const uint8_t* biosRam,
                 bool biosReady,
                 const std::string& discTitle,
                 const std::string& discSerial,
                 uint64_t discBytes,
                 uint16_t padMask) noexcept {
    ++g_frameCounter;

    // =========================================================================
    // [INTEGRASI GPU FRAMEBUFFER CORE PS1 KAMU]
    // Jika core CPU/GPU PS1 kamu sudah berjalan, isi `g_framebuffer` (320x240
    // RGBA8888) dari output VRAM GPU PS1 lalu lewati RenderBootAndStatusFrame().
    // =========================================================================
    RenderBootAndStatusFrame(biosRam, biosReady, discTitle, discSerial, discBytes, padMask);

    if (g_program == 0 || g_texture == 0) {
        return;
    }

    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(g_program);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kDefaultFbWidth, kDefaultFbHeight,
                    GL_RGBA, GL_UNSIGNED_BYTE, g_framebuffer.data());
    glUniform1i(g_texUniform, 0);

    static constexpr GLfloat kQuadVertices[] = {
        // X,    Y,    U,    V
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };

    glEnableVertexAttribArray(static_cast<GLuint>(g_posAttr));
    glVertexAttribPointer(static_cast<GLuint>(g_posAttr), 2, GL_FLOAT, GL_FALSE,
                          4 * sizeof(GLfloat), kQuadVertices);

    glEnableVertexAttribArray(static_cast<GLuint>(g_uvAttr));
    glVertexAttribPointer(static_cast<GLuint>(g_uvAttr), 2, GL_FLOAT, GL_FALSE,
                          4 * sizeof(GLfloat), kQuadVertices + 2);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glDisableVertexAttribArray(static_cast<GLuint>(g_posAttr));
    glDisableVertexAttribArray(static_cast<GLuint>(g_uvAttr));
}

uint32_t* GetFramebufferRGBA() noexcept {
    return g_framebuffer.data();
}

} // namespace psx::render
