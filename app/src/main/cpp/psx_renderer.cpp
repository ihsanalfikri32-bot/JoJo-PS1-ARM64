#include "psx_renderer.h"
#include <GLES2/gl2.h>
#include <android/log.h>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

#define RLOG_TAG "PSX_GLES2"
#define RLOGI(...) __android_log_print(ANDROID_LOG_INFO, RLOG_TAG, __VA_ARGS__)
#define RLOGE(...) __android_log_print(ANDROID_LOG_ERROR, RLOG_TAG, __VA_ARGS__)

namespace {

std::mutex g_fbMutex;
std::vector<uint32_t> g_rgbaBuffer(320 * 240, 0xFF000000u);
unsigned g_frameWidth = 320;
unsigned g_frameHeight = 240;
bool g_frameDirty = true;

unsigned g_uploadedWidth = 0;
unsigned g_uploadedHeight = 0;
enum retro_pixel_format g_pixelFormat = RETRO_PIXEL_FORMAT_RGB565;

GLuint g_program = 0;
GLuint g_texture = 0;
GLint g_posAttr = -1;
GLint g_uvAttr = -1;
GLint g_texUniform = -1;

int g_surfaceWidth = 1280;
int g_surfaceHeight = 720;
bool g_widescreenStretch = false;
bool g_bilinearFilter = false;
bool g_filterDirty = true;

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

void UpdateViewport() noexcept {
    if (g_surfaceWidth <= 0 || g_surfaceHeight <= 0) return;

    if (g_widescreenStretch) {
        glViewport(0, 0, g_surfaceWidth, g_surfaceHeight);
        return;
    }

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

} // namespace

namespace psx::render {

void OnSurfaceCreated() noexcept {
    const GLuint vs = CompileShader(GL_VERTEX_SHADER, kVertexShaderSrc);
    const GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kFragmentShaderSrc);
    if (vs == 0 || fs == 0) return;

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
        RLOGE("Gagal me-link shader program OpenGL ES 2.0");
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
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    g_uploadedWidth = 0;
    g_uploadedHeight = 0;
    g_filterDirty = true;
    g_frameDirty = true;

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    RLOGI("OpenGL ES 2.0 Surface siap untuk framebuffer PS1 dinamis.");
}

void OnSurfaceChanged(int surfaceWidth, int surfaceHeight) noexcept {
    g_surfaceWidth = surfaceWidth;
    g_surfaceHeight = surfaceHeight;
    UpdateViewport();
}

void SetVideoOptions(bool widescreenStretch, bool bilinearFilter) noexcept {
    g_widescreenStretch = widescreenStretch;
    if (g_bilinearFilter != bilinearFilter) {
        g_bilinearFilter = bilinearFilter;
        g_filterDirty = true;
    }
}

void SetPixelFormat(enum retro_pixel_format fmt) noexcept {
    g_pixelFormat = fmt;
}

void ClearFrameBuffer() noexcept {
    std::lock_guard<std::mutex> lock(g_fbMutex);
    std::fill(g_rgbaBuffer.begin(), g_rgbaBuffer.end(), 0xFF000000u);
    g_frameDirty = true;
}

void SubmitCoreFrame(const void* data, unsigned width, unsigned height, size_t pitch) noexcept {
    if (data == nullptr || width == 0 || height == 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_fbMutex);
    const size_t totalPixels = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (g_rgbaBuffer.size() < totalPixels) {
        g_rgbaBuffer.resize(totalPixels);
    }
    g_frameWidth = width;
    g_frameHeight = height;

    const auto* srcBytes = static_cast<const uint8_t*>(data);

    if (g_pixelFormat == RETRO_PIXEL_FORMAT_XRGB8888) {
        for (unsigned y = 0; y < height; ++y) {
            const auto* srcRow = reinterpret_cast<const uint32_t*>(srcBytes + y * pitch);
            uint32_t* dstRow = &g_rgbaBuffer[static_cast<size_t>(y) * width];
            for (unsigned x = 0; x < width; ++x) {
                const uint32_t xrgb = srcRow[x];
                const uint32_t r = (xrgb >> 16) & 0xFFu;
                const uint32_t g = (xrgb >> 8) & 0xFFu;
                const uint32_t b = xrgb & 0xFFu;
                dstRow[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
            }
        }
    } else if (g_pixelFormat == RETRO_PIXEL_FORMAT_RGB565) {
        for (unsigned y = 0; y < height; ++y) {
            const auto* srcRow = reinterpret_cast<const uint16_t*>(srcBytes + y * pitch);
            uint32_t* dstRow = &g_rgbaBuffer[static_cast<size_t>(y) * width];
            for (unsigned x = 0; x < width; ++x) {
                const uint16_t rgb = srcRow[x];
                const uint32_t r5 = (rgb >> 11) & 0x1Fu;
                const uint32_t g6 = (rgb >> 5) & 0x3Fu;
                const uint32_t b5 = rgb & 0x1Fu;
                const uint32_t r = (r5 << 3) | (r5 >> 2);
                const uint32_t g = (g6 << 2) | (g6 >> 4);
                const uint32_t b = (b5 << 3) | (b5 >> 2);
                dstRow[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
            }
        }
    } else {
        for (unsigned y = 0; y < height; ++y) {
            const auto* srcRow = reinterpret_cast<const uint16_t*>(srcBytes + y * pitch);
            uint32_t* dstRow = &g_rgbaBuffer[static_cast<size_t>(y) * width];
            for (unsigned x = 0; x < width; ++x) {
                const uint16_t rgb = srcRow[x];
                const uint32_t r5 = (rgb >> 10) & 0x1Fu;
                const uint32_t g5 = (rgb >> 5) & 0x1Fu;
                const uint32_t b5 = rgb & 0x1Fu;
                const uint32_t r = (r5 << 3) | (r5 >> 2);
                const uint32_t g = (g5 << 3) | (g5 >> 2);
                const uint32_t b = (b5 << 3) | (b5 >> 2);
                dstRow[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
            }
        }
    }

    g_frameDirty = true;
}

void DrawCurrentTexture() noexcept {
    if (g_program == 0 || g_texture == 0) return;

    UpdateViewport();
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(g_program);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    if (g_filterDirty) {
        const GLint filter = g_bilinearFilter ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        g_filterDirty = false;
    }

    {
        std::lock_guard<std::mutex> lock(g_fbMutex);
        if (g_frameWidth > 0 && g_frameHeight > 0) {
            if (g_frameWidth != g_uploadedWidth || g_frameHeight != g_uploadedHeight) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                             static_cast<GLsizei>(g_frameWidth),
                             static_cast<GLsizei>(g_frameHeight),
                             0, GL_RGBA, GL_UNSIGNED_BYTE, g_rgbaBuffer.data());
                g_uploadedWidth = g_frameWidth;
                g_uploadedHeight = g_frameHeight;
                g_frameDirty = false;
            } else if (g_frameDirty) {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
                                static_cast<GLsizei>(g_frameWidth),
                                static_cast<GLsizei>(g_frameHeight),
                                GL_RGBA, GL_UNSIGNED_BYTE, g_rgbaBuffer.data());
                g_frameDirty = false;
            }
        }
    }

    glUniform1i(g_texUniform, 0);

    static constexpr GLfloat kQuadVertices[] = {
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

} // namespace psx::render
