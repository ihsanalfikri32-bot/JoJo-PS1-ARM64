#include "ps1_engine.h"
#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <atomic>
#include <algorithm>

static std::atomic<int> g_filterMode(0);      // 0 = Nearest, 1 = Bilinear
static std::atomic<bool> g_crtScanline(false);
static std::atomic<int> g_aspectMode(0);      // 0 = 4:3 Classic, 1 = 16:9 Full

void video_set_config(int filterMode, bool crtScanline, int aspectMode) {
    g_filterMode.store(filterMode);
    g_crtScanline.store(crtScanline);
    g_aspectMode.store(aspectMode);
}

int video_get_filter_mode() { return g_filterMode.load(); }
bool video_get_crt_scanline() { return g_crtScanline.load(); }
int video_get_aspect_mode() { return g_aspectMode.load(); }

static GLuint g_program = 0;
static GLuint g_texture = 0;
static GLuint g_vao = 0;
static GLuint g_vbo = 0;
static GLint g_locScale = -1;
static GLint g_locScanline = -1;
static int g_surfW = 1280;
static int g_surfH = 720;
static int g_lastTexW = 0;
static int g_lastTexH = 0;
static int g_lastAppliedFilter = -1;

static const char* VERT_SRC = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTex;
uniform vec2 uScale;
out vec2 vTex;
void main() {
    vTex = aTex;
    gl_Position = vec4(aPos * uScale, 0.0, 1.0);
}
)";

static const char* FRAG_SRC = R"(#version 300 es
precision mediump float;
in vec2 vTex;
uniform sampler2D uTex;
uniform float uScanline;
out vec4 fragColor;
void main() {
    vec3 col = texture(uTex, vTex).rgb;
    if (uScanline > 0.5 && mod(gl_FragCoord.y, 4.0) >= 2.0) {
        col *= 0.72;
    }
    fragColor = vec4(col, 1.0);
}
)";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    return shader;
}

void gles3_init() {
    gles3_shutdown();
    GLuint vs = compileShader(GL_VERTEX_SHADER, VERT_SRC);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, FRAG_SRC);
    g_program = glCreateProgram();
    glAttachShader(g_program, vs);
    glAttachShader(g_program, fs);
    glLinkProgram(g_program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    g_locScale = glGetUniformLocation(g_program, "uScale");
    g_locScanline = glGetUniformLocation(g_program, "uScanline");

    static const float QUAD[] = {
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f
    };

    glGenVertexArrays(1, &g_vao);
    glBindVertexArray(g_vao);
    glGenBuffers(1, &g_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(QUAD), QUAD, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));

    glGenTextures(1, &g_texture);
    glBindTexture(GL_TEXTURE_2D, g_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    g_lastTexW = 0;
    g_lastTexH = 0;
    g_lastAppliedFilter = -1;
}

void gles3_resize(int width, int height) {
    if (width > 0 && height > 0) {
        g_surfW = width;
        g_surfH = height;
        glViewport(0, 0, width, height);
    }
}

void gles3_render_frame(const uint32_t* rgbaBuffer, int texWidth, int texHeight) {
    if (!g_program || !rgbaBuffer || texWidth <= 0 || texHeight <= 0) return;

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(g_program);
    glBindVertexArray(g_vao);
    glBindTexture(GL_TEXTURE_2D, g_texture);

    int filter = g_filterMode.load();
    if (filter != g_lastAppliedFilter) {
        GLint glFilter = (filter == 1) ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, glFilter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, glFilter);
        g_lastAppliedFilter = filter;
    }

    if (texWidth != g_lastTexW || texHeight != g_lastTexH) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texWidth, texHeight, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, rgbaBuffer);
        g_lastTexW = texWidth;
        g_lastTexH = texHeight;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, texWidth, texHeight,
                        GL_RGBA, GL_UNSIGNED_BYTE, rgbaBuffer);
    }

    float scaleX = 1.0f;
    float scaleY = 1.0f;
    if (g_aspectMode.load() == 0 && g_surfW > 0 && g_surfH > 0) {
        float surfAspect = static_cast<float>(g_surfW) / static_cast<float>(g_surfH);
        const float targetAspect = 4.0f / 3.0f;
        if (surfAspect > targetAspect) {
            scaleX = targetAspect / surfAspect;
        } else {
            scaleY = surfAspect / targetAspect;
        }
    }

    if (g_locScale >= 0) glUniform2f(g_locScale, scaleX, scaleY);
    if (g_locScanline >= 0) glUniform1f(g_locScanline, g_crtScanline.load() ? 1.0f : 0.0f);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void gles3_shutdown() {
    bool hasContext = (eglGetCurrentContext() != EGL_NO_CONTEXT);
    if (hasContext) {
        if (g_texture) glDeleteTextures(1, &g_texture);
        if (g_vbo) glDeleteBuffers(1, &g_vbo);
        if (g_vao) glDeleteVertexArrays(1, &g_vao);
        if (g_program) glDeleteProgram(g_program);
    }
    g_texture = 0;
    g_vbo = 0;
    g_vao = 0;
    g_program = 0;
    g_lastTexW = 0;
    g_lastTexH = 0;
    g_lastAppliedFilter = -1;
}
