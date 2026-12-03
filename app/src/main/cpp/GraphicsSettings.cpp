#include "GraphicsSettings.h"
#include <cstring>

void GraphicsSettings::setAspectRatio(AspectRatioMode mode) {
    std::lock_guard<std::mutex> lock(settingsMutex_);
    currentRatio_ = mode;
}

AspectRatioMode GraphicsSettings::getAspectRatio() const {
    std::lock_guard<std::mutex> lock(settingsMutex_);
    return currentRatio_;
}

void GraphicsSettings::setTextureFilter(TextureFilterMode mode) {
    std::lock_guard<std::mutex> lock(settingsMutex_);
    if (currentTexture_ != mode) {
        currentTexture_ = mode;
        coreOptionDirty_ = true; // Beri tahu libretro core jika Enhanced 3D 2x berubah
    }
}

TextureFilterMode GraphicsSettings::getTextureFilter() const {
    std::lock_guard<std::mutex> lock(settingsMutex_);
    return currentTexture_;
}

ViewportRect GraphicsSettings::calculateViewport(int screenW, int screenH, int baseW, int baseH) const {
    if (screenW <= 0) screenW = 1;
    if (screenH <= 0) screenH = 1;
    if (baseW <= 0) baseW = 320;
    if (baseH <= 0) baseH = 240;

    AspectRatioMode ratio;
    {
        std::lock_guard<std::mutex> lock(settingsMutex_);
        ratio = currentRatio_;
    }

    if (ratio == AspectRatioMode::STRETCH_FULL) {
        return {0, 0, screenW, screenH};
    }

    if (ratio == AspectRatioMode::PIXEL_PERFECT) {
        int scaleX = screenW / baseW;
        int scaleY = screenH / baseH;
        int scale = (scaleX < scaleY) ? scaleX : scaleY;
        if (scale < 1) scale = 1;
        int vpW = baseW * scale;
        int vpH = baseH * scale;
        return {(screenW - vpW) / 2, (screenH - vpH) / 2, vpW, vpH};
    }

    float targetRatio = 4.0f / 3.0f;
    switch (ratio) {
        case AspectRatioMode::RATIO_4_3:    targetRatio = 4.0f / 3.0f; break;
        case AspectRatioMode::RATIO_16_9:   targetRatio = 16.0f / 9.0f; break;
        case AspectRatioMode::RATIO_16_10:  targetRatio = 16.0f / 10.0f; break;
        case AspectRatioMode::RATIO_18_9:   targetRatio = 18.0f / 9.0f; break;
        case AspectRatioMode::RATIO_19_5_9: targetRatio = 19.5f / 9.0f; break;
        case AspectRatioMode::RATIO_20_9:   targetRatio = 20.0f / 9.0f; break;
        case AspectRatioMode::RATIO_21_9:   targetRatio = 21.0f / 9.0f; break;
        case AspectRatioMode::RATIO_1_1:    targetRatio = 1.0f; break;
        default: break;
    }

    float screenRatio = static_cast<float>(screenW) / static_cast<float>(screenH);
    int vpW = screenW;
    int vpH = screenH;

    if (screenRatio > targetRatio) {
        vpW = static_cast<int>(screenH * targetRatio);
    } else {
        vpH = static_cast<int>(screenW / targetRatio);
    }

    return {(screenW - vpW) / 2, (screenH - vpH) / 2, vpW, vpH};
}

ViewportRect GraphicsSettings::applyViewportAndClearBorders(int screenW, int screenH, int baseW, int baseH) const {
    // Bersihkan seluruh layar (termasuk area pillarbox/letterbox) agar tidak membekas
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, screenW, screenH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ViewportRect vp = calculateViewport(screenW, screenH, baseW, baseH);
    glViewport(vp.x, vp.y, vp.width, vp.height);
    return vp;
}

void GraphicsSettings::applyTextureFilter(GLuint textureId, GLuint shaderProgram,
                                          int baseW, int baseH, int vpW, int vpH) const {
    TextureFilterMode mode;
    {
        std::lock_guard<std::mutex> lock(settingsMutex_);
        mode = currentTexture_;
    }

    glBindTexture(GL_TEXTURE_2D, textureId);

    // Wajib CLAMP_TO_EDGE agar tepi sprite/layar PS1 tidak bocor piksel saat bilinear/xBRZ
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    GLint glFilter = (mode == TextureFilterMode::NEAREST ||
                      mode == TextureFilterMode::LCD_GRID)
                     ? GL_NEAREST : GL_LINEAR;

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, glFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, glFilter);

    if (shaderProgram != 0) {
        glUseProgram(shaderProgram);
        GLint locMode = glGetUniformLocation(shaderProgram, "u_filterMode");
        GLint locTexSize = glGetUniformLocation(shaderProgram, "u_textureSize");
        GLint locOutSize = glGetUniformLocation(shaderProgram, "u_outputSize");

        if (locMode >= 0) glUniform1i(locMode, static_cast<int>(mode));
        if (locTexSize >= 0) glUniform2f(locTexSize, static_cast<float>(baseW), static_cast<float>(baseH));
        if (locOutSize >= 0) glUniform2f(locOutSize, static_cast<float>(vpW), static_cast<float>(vpH));
    }
}

bool GraphicsSettings::consumeCoreOptionDirty() {
    std::lock_guard<std::mutex> lock(settingsMutex_);
    bool wasDirty = coreOptionDirty_;
    coreOptionDirty_ = false;
    return wasDirty;
}

bool GraphicsSettings::getCoreVariable(const char* key, const char** outValue) const {
    if (!key || !outValue) return false;

    TextureFilterMode mode;
    {
        std::lock_guard<std::mutex> lock(settingsMutex_);
        mode = currentTexture_;
    }

    bool enhanced = (mode == TextureFilterMode::ENHANCED_3D_2X);

    // Opsi standar PCSX-ReARMed untuk resolusi poligon 3D 2x + Speed Hack
    if (std::strcmp(key, "pcsx_rearmed_neon_enhancement_enable") == 0) {
        *outValue = enhanced ? "enabled" : "disabled";
        return true;
    }
    if (std::strcmp(key, "pcsx_rearmed_neon_enhancement_no_main") == 0) {
        *outValue = enhanced ? "enabled" : "disabled";
        return true;
    }
    return false;
}

std::vector<std::string> GraphicsSettings::getAspectRatioLabels() {
    return {
        "4:3 (Original PS1)",
        "16:9 (Widescreen)",
        "16:10",
        "18:9 (2:1)",
        "19.5:9",
        "20:9 (Full Screen Redmi 14C)",
        "21:9 (Ultrawide)",
        "1:1 (Square Arcade)",
        "Pixel Perfect (Integer Scale)",
        "Stretch to Fit (Penuh Tanpa Border)"
    };
}

std::vector<std::string> GraphicsSettings::getTextureFilterLabels() {
    return {
        "Nearest (Sharp Pixel Original)",
        "Bilinear (Smooth)",
        "Sharp Bilinear (Anti-Shimmer)",
        "xBRZ 2x (HD Sprite Smoothing)",
        "xBRZ 4x (Ultra HD Sprite)",
        "CRT Scanlines (Arcade 90-an)",
        "LCD Grid (Handheld)",
        "Enhanced 3D 2x + Speed Hack"
    };
}
