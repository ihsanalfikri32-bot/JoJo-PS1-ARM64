#pragma once

#include <GLES3/gl3.h>
#include <mutex>
#include <string>
#include <vector>

enum class AspectRatioMode {
    RATIO_4_3 = 0,       // Original PS1
    RATIO_16_9 = 1,      // Widescreen
    RATIO_16_10 = 2,     // Tablet / Wide
    RATIO_18_9 = 3,      // 2:1
    RATIO_19_5_9 = 4,    // Modern Notch
    RATIO_20_9 = 5,      // Full Screen Redmi 14C
    RATIO_21_9 = 6,      // Ultrawide
    RATIO_1_1 = 7,       // Square Arcade
    PIXEL_PERFECT = 8,   // Integer Scale
    STRETCH_FULL = 9     // Penuh Tanpa Border
};

enum class TextureFilterMode {
    NEAREST = 0,         // Sharp Pixel Original
    BILINEAR = 1,        // Smooth Linear
    SHARP_BILINEAR = 2,  // Anti-Shimmer Sharp
    XBRZ_2X = 3,         // HD Sprite Smoothing 2x
    XBRZ_4X = 4,         // Ultra HD Sprite Smoothing 4x
    CRT_SCANLINES = 5,   // CRT Arcade 90-an
    LCD_GRID = 6,        // Handheld LCD Grid
    ENHANCED_3D_2X = 7   // Resolusi Internal 3D 2x + Speed Hack
};

struct ViewportRect {
    int x = 0;
    int y = 0;
    int width = 320;
    int height = 240;
};

class GraphicsSettings {
public:
    GraphicsSettings() = default;

    void setAspectRatio(AspectRatioMode mode);
    AspectRatioMode getAspectRatio() const;

    void setTextureFilter(TextureFilterMode mode);
    TextureFilterMode getTextureFilter() const;

    ViewportRect calculateViewport(int screenW, int screenH, int baseW = 320, int baseH = 240) const;

    // Membersihkan border hitam agar tidak ada sisa frame saat ganti dari 20:9 ke 4:3,
    // lalu mengatur glViewport sesuai rasio terpilih.
    ViewportRect applyViewportAndClearBorders(int screenW, int screenH, int baseW = 320, int baseH = 240) const;

    // Mengatur parameter tekstur & uniform shader OpenGL ES 3.0
    void applyTextureFilter(GLuint textureId, GLuint shaderProgram,
                            int baseW, int baseH, int vpW, int vpH) const;

    // Integrasi ke libretro RETRO_ENVIRONMENT_GET_VARIABLE & GET_VARIABLE_UPDATE
    bool consumeCoreOptionDirty();
    bool getCoreVariable(const char* key, const char** outValue) const;

    static std::vector<std::string> getAspectRatioLabels();
    static std::vector<std::string> getTextureFilterLabels();

private:
    mutable std::mutex settingsMutex_;
    AspectRatioMode currentRatio_ = AspectRatioMode::RATIO_4_3;
    TextureFilterMode currentTexture_ = TextureFilterMode::NEAREST;
    bool coreOptionDirty_ = false;
};
