#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR
#endif

#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/log.h>
#include <dlfcn.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "JoJoPS1Port", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN,  "JoJoPS1Port", __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "JoJoPS1Port", __VA_ARGS__)

// ============================================================================
// 1. DEFINISI STANDAR ABI LIBRETRO (MANDIRI TANPA HEADER EKSTERNAL)
// ============================================================================
#define RETRO_API_VERSION 1
#define RETRO_DEVICE_JOYPAD 1
#define RETRO_MEMORY_SAVE_RAM 0

#define RETRO_PIXEL_FORMAT_0RGB1555 0
#define RETRO_PIXEL_FORMAT_XRGB8888 1
#define RETRO_PIXEL_FORMAT_RGB565   2

#define RETRO_ENVIRONMENT_GET_CAN_DUPE 3
#define RETRO_ENVIRONMENT_SET_MESSAGE 6
#define RETRO_ENVIRONMENT_SHUTDOWN 7
#define RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL 8
#define RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY 9
#define RETRO_ENVIRONMENT_SET_PIXEL_FORMAT 10
#define RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS 11
#define RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK 12
#define RETRO_ENVIRONMENT_SET_HW_RENDER 14
#define RETRO_ENVIRONMENT_GET_VARIABLE 15
#define RETRO_ENVIRONMENT_SET_VARIABLES 16
#define RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE 17
#define RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME 18
#define RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE 23
#define RETRO_ENVIRONMENT_GET_LOG_INTERFACE 27
#define RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY 31
#define RETRO_ENVIRONMENT_SET_CONTROLLER_INFO 35
#define RETRO_ENVIRONMENT_SET_GEOMETRY 37
#define RETRO_ENVIRONMENT_GET_LANGUAGE 39
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS 53
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL 54
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY 55
#define RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION 52
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2 67
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL 68

struct retro_game_info {
    const char* path;
    const void* data;
    size_t size;
    const char* meta;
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
    const char* key;
    const char* value;
};

struct retro_hw_render_callback {
    unsigned context_type;
    void* context_reset;
    void* get_current_framebuffer;
    void* get_proc_address;
    bool depth;
    bool stencil;
    bool bottom_left_origin;
    unsigned version_major;
    unsigned version_minor;
    bool cache_context;
    void* context_destroy;
    bool debug_context;
};

typedef bool (*retro_environment_t)(unsigned cmd, void* data);
typedef void (*retro_video_refresh_t)(const void* data, unsigned width, unsigned height, size_t pitch);
typedef void (*retro_audio_sample_t)(int16_t left, int16_t right);
typedef size_t (*retro_audio_sample_batch_t)(const int16_t* data, size_t frames);
typedef void (*retro_input_poll_t)(void);
typedef int16_t (*retro_input_state_t)(unsigned port, unsigned device, unsigned index, unsigned id);

struct LibretroCoreAPI {
    void* handle = nullptr;
    void (*retro_init)(void) = nullptr;
    void (*retro_deinit)(void) = nullptr;
    void (*retro_set_environment)(retro_environment_t) = nullptr;
    void (*retro_set_video_refresh)(retro_video_refresh_t) = nullptr;
    void (*retro_set_audio_sample)(retro_audio_sample_t) = nullptr;
    void (*retro_set_audio_sample_batch)(retro_audio_sample_batch_t) = nullptr;
    void (*retro_set_input_poll)(retro_input_poll_t) = nullptr;
    void (*retro_set_input_state)(retro_input_state_t) = nullptr;
    void (*retro_set_controller_port_device)(unsigned port, unsigned device) = nullptr;
    void (*retro_reset)(void) = nullptr;
    void (*retro_run)(void) = nullptr;
    bool (*retro_load_game)(const struct retro_game_info* game) = nullptr;
    void (*retro_unload_game)(void) = nullptr;
    void (*retro_get_system_av_info)(struct retro_system_av_info* info) = nullptr;
    void* (*retro_get_memory_data)(unsigned id) = nullptr;
    size_t (*retro_get_memory_size)(unsigned id) = nullptr;
    void (*retro_cheat_reset)(void) = nullptr;
    void (*retro_cheat_set)(unsigned index, bool enabled, const char* code) = nullptr;
};

// ============================================================================
// 2. AUDIO ENGINE (OPENSL ES RING BUFFER + AUTO-PAUSE SAAT SETTINGS/EXIT)
// ============================================================================
class OpenSLAudioEngine {
public:
    void init(int sampleRate) {
        std::lock_guard<std::mutex> lock(mutex_);
        shutdownLocked();
        if (sampleRate <= 8000) sampleRate = 44100;
        sampleRate_ = sampleRate;

        if (slCreateEngine(&engineObj_, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return;
        if ((*engineObj_)->Realize(engineObj_, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return;
        if ((*engineObj_)->GetInterface(engineObj_, SL_IID_ENGINE, &engineItf_) != SL_RESULT_SUCCESS) return;
        if ((*engineItf_)->CreateOutputMix(engineItf_, &outputMixObj_, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return;
        if ((*outputMixObj_)->Realize(outputMixObj_, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return;

        SLDataLocator_AndroidSimpleBufferQueue locBufq = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, 2};
        SLDataFormat_PCM formatPcm = {
            SL_DATAFORMAT_PCM,
            2,
            static_cast<SLuint32>(sampleRate * 1000),
            SL_PCMSAMPLEFORMAT_FIXED_16,
            SL_PCMSAMPLEFORMAT_FIXED_16,
            SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT,
            SL_BYTEORDER_LITTLEENDIAN
        };
        SLDataSource audioSrc = {&locBufq, &formatPcm};
        SLDataLocator_OutputMix locOutmix = {SL_DATALOCATOR_OUTPUTMIX, outputMixObj_};
        SLDataSink audioSnk = {&locOutmix, nullptr};

        const SLInterfaceID ids[1] = {SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
        const SLboolean req[1] = {SL_BOOLEAN_TRUE};
        if ((*engineItf_)->CreateAudioPlayer(engineItf_, &playerObj_, &audioSrc, &audioSnk, 1, ids, req) != SL_RESULT_SUCCESS) return;
        if ((*playerObj_)->Realize(playerObj_, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return;
        if ((*playerObj_)->GetInterface(playerObj_, SL_IID_PLAY, &playItf_) != SL_RESULT_SUCCESS) return;
        if ((*playerObj_)->GetInterface(playerObj_, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &bufQueueItf_) != SL_RESULT_SUCCESS) return;

        (*bufQueueItf_)->RegisterCallback(bufQueueItf_, &OpenSLAudioEngine::bqCallback, this);
        isInitialized_ = true;

        std::memset(silenceBuf_, 0, sizeof(silenceBuf_));
        (*playItf_)->SetPlayState(playItf_, paused_.load() ? SL_PLAYSTATE_PAUSED : SL_PLAYSTATE_PLAYING);
        (*bufQueueItf_)->Enqueue(bufQueueItf_, silenceBuf_, sizeof(silenceBuf_));
        (*bufQueueItf_)->Enqueue(bufQueueItf_, silenceBuf_, sizeof(silenceBuf_));
    }

    void setPaused(bool pause) {
        paused_.store(pause);
        std::lock_guard<std::mutex> lock(mutex_);
        if (isInitialized_ && playItf_) {
            (*playItf_)->SetPlayState(playItf_, pause ? SL_PLAYSTATE_PAUSED : SL_PLAYSTATE_PLAYING);
        }
    }

    void pushSamples(const int16_t* stereoFrames, size_t frames) {
        if (!stereoFrames || frames == 0 || paused_.load()) return;
        std::lock_guard<std::mutex> lock(ringMutex_);
        size_t totalSamples = frames * 2;
        for (size_t i = 0; i < totalSamples; ++i) {
            size_t nextWrite = (writePos_ + 1) % kRingSize;
            if (nextWrite == readPos_) {
                readPos_ = (readPos_ + 2) % kRingSize;
            }
            ring_[writePos_] = stereoFrames[i];
            writePos_ = nextWrite;
        }
    }

    void shutdown() {
        std::lock_guard<std::mutex> lock(mutex_);
        shutdownLocked();
    }

private:
    static void bqCallback(SLAndroidSimpleBufferQueueItf bq, void* context) {
        auto* self = static_cast<OpenSLAudioEngine*>(context);
        if (!self) return;
        self->fillAndEnqueue(bq);
    }

    void fillAndEnqueue(SLAndroidSimpleBufferQueueItf bq) {
        int16_t* target = outBuf_[bufIndex_];
        bufIndex_ = (bufIndex_ + 1) & 1;

        if (paused_.load()) {
            std::memset(target, 0, kChunkSamples * sizeof(int16_t));
        } else {
            std::lock_guard<std::mutex> lock(ringMutex_);
            for (size_t i = 0; i < kChunkSamples; ++i) {
                if (readPos_ != writePos_) {
                    target[i] = ring_[readPos_];
                    readPos_ = (readPos_ + 1) % kRingSize;
                } else {
                    target[i] = 0;
                }
            }
        }
        (*bq)->Enqueue(bq, target, kChunkSamples * sizeof(int16_t));
    }

    void shutdownLocked() {
        isInitialized_ = false;
        if (playerObj_) { (*playerObj_)->Destroy(playerObj_); playerObj_ = nullptr; playItf_ = nullptr; bufQueueItf_ = nullptr; }
        if (outputMixObj_) { (*outputMixObj_)->Destroy(outputMixObj_); outputMixObj_ = nullptr; }
        if (engineObj_) { (*engineObj_)->Destroy(engineObj_); engineObj_ = nullptr; engineItf_ = nullptr; }
    }

    static constexpr size_t kChunkFrames = 512;
    static constexpr size_t kChunkSamples = kChunkFrames * 2;
    static constexpr size_t kRingSize = 65536;

    std::mutex mutex_;
    std::mutex ringMutex_;
    std::atomic<bool> paused_{false};
    bool isInitialized_ = false;
    int sampleRate_ = 44100;

    SLObjectItf engineObj_ = nullptr;
    SLEngineItf engineItf_ = nullptr;
    SLObjectItf outputMixObj_ = nullptr;
    SLObjectItf playerObj_ = nullptr;
    SLPlayItf playItf_ = nullptr;
    SLAndroidSimpleBufferQueueItf bufQueueItf_ = nullptr;

    int16_t ring_[kRingSize]{};
    size_t readPos_ = 0;
    size_t writePos_ = 0;
    int16_t outBuf_[2][kChunkSamples]{};
    int16_t silenceBuf_[kChunkSamples]{};
    int bufIndex_ = 0;
};

// ============================================================================
// 3. VIDEO DRIVER (VULKAN ANTI-CRASH + AUTO-FALLBACK OPENGL ES 3.0)
// ============================================================================
class VideoDriver {
public:
    ~VideoDriver() {
        if (vulkanLib_) {
            dlclose(vulkanLib_);
            vulkanLib_ = nullptr;
        }
    }

    void setCoreSupportsVulkan(bool supported) {
        coreSupportsVulkan_.store(supported);
    }

    std::string switchDriver(int driverIndex, ANativeWindow* window) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (driverIndex != 1) {
            activeDriver_ = 0;
            return "Driver OpenGL ES 3.0 aktif (Stabil untuk GPU Mali-G52).";
        }

        if (!coreSupportsVulkan_.load()) {
            activeDriver_ = 0;
            return "Core PS1 ini memakai renderer Software/GLES; otomatis dialihkan ke OpenGL ES 3.0 agar tidak crash.";
        }

        if (!window) {
            activeDriver_ = 0;
            return "Surface layar belum siap; tetap memakai OpenGL ES 3.0.";
        }

        if (!vulkanLib_) {
            vulkanLib_ = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        }
        if (!vulkanLib_) {
            activeDriver_ = 0;
            return "libvulkan.so tidak tersedia; otomatis kembali ke OpenGL ES 3.0.";
        }

        auto pfnCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(dlsym(vulkanLib_, "vkCreateInstance"));
        auto pfnEnumGpus = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(dlsym(vulkanLib_, "vkEnumeratePhysicalDevices"));
        auto pfnDestroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(dlsym(vulkanLib_, "vkDestroyInstance"));

        if (!pfnCreateInstance || !pfnEnumGpus || !pfnDestroyInstance) {
            activeDriver_ = 0;
            return "Fungsi Vulkan tidak lengkap; otomatis kembali ke OpenGL ES 3.0.";
        }

        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "JoJoPS1Port";
        appInfo.apiVersion = VK_API_VERSION_1_1;

        const char* exts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
        VkInstanceCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo = &appInfo;
        ci.enabledExtensionCount = 2;
        ci.ppEnabledExtensionNames = exts;

        VkInstance inst = VK_NULL_HANDLE;
        if (pfnCreateInstance(&ci, nullptr, &inst) != VK_SUCCESS || inst == VK_NULL_HANDLE) {
            activeDriver_ = 0;
            return "Inisialisasi Vulkan gagal pada GPU; otomatis kembali ke OpenGL ES 3.0.";
        }

        uint32_t gpuCount = 0;
        pfnEnumGpus(inst, &gpuCount, nullptr);
        pfnDestroyInstance(inst, nullptr);

        if (gpuCount == 0) {
            activeDriver_ = 0;
            return "GPU Vulkan tidak ditemukan; otomatis kembali ke OpenGL ES 3.0.";
        }

        activeDriver_ = 0;
        return "GPU Vulkan terdeteksi, sinkronisasi presenter OpenGL ES 3.0 aktif.";
    }

private:
    std::mutex mutex_;
    std::atomic<bool> coreSupportsVulkan_{false};
    int activeDriver_ = 0;
    void* vulkanLib_ = nullptr;
};

// ============================================================================
// 4. GRAPHICS RENDERER (10 ASPECT RATIO + 8 TEXTURE SHADER + BORDER CLEAR)
// ============================================================================
class GraphicsRenderer {
public:
    void setAspectRatio(int mode) {
        if (mode >= 0 && mode <= 9) aspectRatio_.store(mode);
    }

    void setTextureFilter(int mode) {
        if (mode >= 0 && mode <= 7) {
            int prev = textureFilter_.exchange(mode);
            if (prev != mode) coreOptionDirty_.store(true);
        }
    }

    bool consumeCoreOptionDirty() {
        return coreOptionDirty_.exchange(false);
    }

    bool getCoreVariable(const char* key, const char** outVal) const {
        if (!key || !outVal) return false;
        bool enhanced = (textureFilter_.load() == 7);
        if (std::strcmp(key, "pcsx_rearmed_neon_enhancement_enable") == 0 ||
            std::strcmp(key, "pcsx_rearmed_neon_enhancement_no_main") == 0) {
            *outVal = enhanced ? "enabled" : "disabled";
            return true;
        }
        return false;
    }

    void setPixelFormat(unsigned fmt) {
        pixelFormat_.store(fmt);
    }

    void initGL() {
        releaseGL();

        static const char* kVert = R"(#version 300 es
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
out vec2 v_uv;
void main() {
    gl_Position = vec4(a_pos, 0.0, 1.0);
    v_uv = a_uv;
})";

        static const char* kFrag = R"(#version 300 es
precision highp float;
in vec2 v_uv;
out vec4 fragColor;
uniform sampler2D u_tex;
uniform int u_filterMode;
uniform vec2 u_texSize;
uniform vec2 u_outSize;

vec4 sampleSharpBilinear(vec2 uv) {
    vec2 texel = uv * u_texSize;
    vec2 floorT = floor(texel);
    vec2 frac = texel - floorT;
    vec2 scale = max(u_outSize / u_texSize, vec2(1.0));
    vec2 sharpFrac = clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
    return texture(u_tex, (floorT + sharpFrac) / u_texSize);
}

vec4 sampleEdgeSmooth(vec2 uv, float strength) {
    vec2 dx = vec2(1.0 / u_texSize.x, 0.0) * strength;
    vec2 dy = vec2(0.0, 1.0 / u_texSize.y) * strength;
    vec4 c  = texture(u_tex, uv);
    vec4 n  = texture(u_tex, uv - dy);
    vec4 s  = texture(u_tex, uv + dy);
    vec4 w  = texture(u_tex, uv - dx);
    vec4 e  = texture(u_tex, uv + dx);
    vec4 nw = texture(u_tex, uv - dx - dy);
    vec4 ne = texture(u_tex, uv + dx - dy);
    vec4 sw = texture(u_tex, uv - dx + dy);
    vec4 se = texture(u_tex, uv + dx + dy);
    float wD1 = 1.0 / (1.0 + distance(nw.rgb, se.rgb) * 12.0);
    float wD2 = 1.0 / (1.0 + distance(ne.rgb, sw.rgb) * 12.0);
    float wOr = 1.0 / (1.0 + (distance(n.rgb, s.rgb) + distance(w.rgb, e.rgb)) * 6.0);
    vec4 sum = c * 2.0 + (nw + se) * (0.5 * wD1) + (ne + sw) * (0.5 * wD2) + (n + s + w + e) * (0.35 * wOr);
    return sum / (2.0 + wD1 + wD2 + 1.4 * wOr);
}

void main() {
    if (u_filterMode == 2 || u_filterMode == 7) {
        fragColor = sampleSharpBilinear(v_uv);
    } else if (u_filterMode == 3) {
        fragColor = sampleEdgeSmooth(v_uv, 0.55);
    } else if (u_filterMode == 4) {
        fragColor = sampleEdgeSmooth(v_uv, 0.85);
    } else if (u_filterMode == 5) {
        vec4 base = sampleSharpBilinear(v_uv);
        float scan = 0.5 + 0.5 * sin(v_uv.y * u_texSize.y * 6.2831853);
        fragColor = vec4(base.rgb * mix(0.76, 1.0, scan), base.a);
    } else if (u_filterMode == 6) {
        vec4 base = texture(u_tex, v_uv);
        vec2 grid = abs(fract(v_uv * u_texSize) - 0.5);
        float border = smoothstep(0.42, 0.5, max(grid.x, grid.y));
        fragColor = vec4(base.rgb * mix(1.0, 0.72, border), base.a);
    } else {
        fragColor = texture(u_tex, v_uv);
    }
})";

        GLuint vs = compileShader(GL_VERTEX_SHADER, kVert);
        GLuint fs = compileShader(GL_FRAGMENT_SHADER, kFrag);
        if (!vs || !fs) return;

        program_ = glCreateProgram();
        glAttachShader(program_, vs);
        glAttachShader(program_, fs);
        glLinkProgram(program_);
        glDeleteShader(vs);
        glDeleteShader(fs);

        uTex_ = glGetUniformLocation(program_, "u_tex");
        uFilter_ = glGetUniformLocation(program_, "u_filterMode");
        uTexSize_ = glGetUniformLocation(program_, "u_texSize");
        uOutSize_ = glGetUniformLocation(program_, "u_outSize");

        const float quad[] = {
            -1.0f, -1.0f,  0.0f, 1.0f,
             1.0f, -1.0f,  1.0f, 1.0f,
            -1.0f,  1.0f,  0.0f, 0.0f,
             1.0f,  1.0f,  1.0f, 0.0f
        };
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
        glBindVertexArray(0);

        glGenTextures(1, &texture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        texW_ = 320;
        texH_ = 240;
        std::vector<uint16_t> blank(texW_ * texH_, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, texW_, texH_, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, blank.data());
    }

    void releaseGL() {
        if (texture_) { glDeleteTextures(1, &texture_); texture_ = 0; }
        if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
        if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
        if (program_) { glDeleteProgram(program_); program_ = 0; }
    }

    void uploadFrame(const void* data, unsigned width, unsigned height, size_t pitch) {
        if (!data || data == reinterpret_cast<const void*>(-1) || width == 0 || height == 0 || !texture_) return;

        std::lock_guard<std::mutex> lock(texMutex_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        unsigned fmt = pixelFormat_.load();

        if (fmt == RETRO_PIXEL_FORMAT_XRGB8888) {
            size_t rowPixels = pitch / 4;
            if (rowPixels < width) rowPixels = width;
            rgbaScratch_.resize(static_cast<size_t>(width) * height);
            const auto* src = static_cast<const uint32_t*>(data);
            for (unsigned y = 0; y < height; ++y) {
                const uint32_t* row = src + y * rowPixels;
                uint32_t* dst = rgbaScratch_.data() + y * width;
                for (unsigned x = 0; x < width; ++x) {
                    uint32_t p = row[x];
                    uint32_t r = (p >> 16) & 0xFF;
                    uint32_t g = (p >> 8) & 0xFF;
                    uint32_t b = p & 0xFF;
                    dst[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
                }
            }
            if (texW_ != static_cast<int>(width) || texH_ != static_cast<int>(height) || lastIsRGBA_ != true) {
                texW_ = static_cast<int>(width);
                texH_ = static_cast<int>(height);
                lastIsRGBA_ = true;
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texW_, texH_, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaScratch_.data());
            } else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, texW_, texH_, GL_RGBA, GL_UNSIGNED_BYTE, rgbaScratch_.data());
            }
        } else {
            size_t rowPixels = pitch / 2;
            if (rowPixels < width) rowPixels = width;
            rgb565Scratch_.resize(static_cast<size_t>(width) * height);
            const auto* src = static_cast<const uint16_t*>(data);
            for (unsigned y = 0; y < height; ++y) {
                const uint16_t* row = src + y * rowPixels;
                uint16_t* dst = rgb565Scratch_.data() + y * width;
                if (fmt == RETRO_PIXEL_FORMAT_RGB565) {
                    std::memcpy(dst, row, width * sizeof(uint16_t));
                } else {
                    for (unsigned x = 0; x < width; ++x) {
                        uint16_t c = row[x];
                        dst[x] = static_cast<uint16_t>(((c & 0x7FE0u) << 1) | (c & 0x001Fu));
                    }
                }
            }
            if (texW_ != static_cast<int>(width) || texH_ != static_cast<int>(height) || lastIsRGBA_ != false) {
                texW_ = static_cast<int>(width);
                texH_ = static_cast<int>(height);
                lastIsRGBA_ = false;
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, texW_, texH_, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, rgb565Scratch_.data());
            } else {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, texW_, texH_, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, rgb565Scratch_.data());
            }
        }
    }

    void draw(int screenW, int screenH) {
        if (!program_ || !texture_ || screenW <= 0 || screenH <= 0) return;

        std::lock_guard<std::mutex> lock(texMutex_);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);

        glViewport(0, 0, screenW, screenH);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        int vpX = 0, vpY = 0, vpW = screenW, vpH = screenH;
        computeViewport(screenW, screenH, texW_, texH_, vpX, vpY, vpW, vpH);
        glViewport(vpX, vpY, vpW, vpH);

        int filter = textureFilter_.load();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture_);
        GLint glMag = (filter == 0 || filter == 6) ? GL_NEAREST : GL_LINEAR;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, glMag);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, glMag);

        glUseProgram(program_);
        glUniform1i(uTex_, 0);
        glUniform1i(uFilter_, filter);
        glUniform2f(uTexSize_, static_cast<float>(texW_), static_cast<float>(texH_));
        glUniform2f(uOutSize_, static_cast<float>(vpW), static_cast<float>(vpH));

        glBindVertexArray(vao_);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
    }

private:
    void computeViewport(int screenW, int screenH, int baseW, int baseH,
                         int& outX, int& outY, int& outW, int& outH) const {
        int ratioMode = aspectRatio_.load();
        if (ratioMode == 9) {
            outX = 0; outY = 0; outW = screenW; outH = screenH;
            return;
        }
        if (ratioMode == 8) {
            int sx = std::max(1, screenW / std::max(1, baseW));
            int sy = std::max(1, screenH / std::max(1, baseH));
            int scale = std::min(sx, sy);
            outW = baseW * scale;
            outH = baseH * scale;
            outX = (screenW - outW) / 2;
            outY = (screenH - outH) / 2;
            return;
        }

        float target = 4.0f / 3.0f;
        switch (ratioMode) {
            case 0: target = 4.0f / 3.0f; break;
            case 1: target = 16.0f / 9.0f; break;
            case 2: target = 16.0f / 10.0f; break;
            case 3: target = 18.0f / 9.0f; break;
            case 4: target = 19.5f / 9.0f; break;
            case 5: target = 20.0f / 9.0f; break;
            case 6: target = 21.0f / 9.0f; break;
            case 7: target = 1.0f; break;
            default: break;
        }

        float screenRatio = static_cast<float>(screenW) / static_cast<float>(screenH);
        outW = screenW;
        outH = screenH;
        if (screenRatio > target) {
            outW = static_cast<int>(screenH * target);
        } else {
            outH = static_cast<int>(screenW / target);
        }
        outX = (screenW - outW) / 2;
        outY = (screenH - outH) / 2;
    }

    static GLuint compileShader(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    std::mutex texMutex_;
    std::atomic<int> aspectRatio_{0};
    std::atomic<int> textureFilter_{0};
    std::atomic<bool> coreOptionDirty_{false};
    std::atomic<unsigned> pixelFormat_{RETRO_PIXEL_FORMAT_0RGB1555};

    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint texture_ = 0;
    GLint uTex_ = -1, uFilter_ = -1, uTexSize_ = -1, uOutSize_ = -1;
    int texW_ = 320, texH_ = 240;
    bool lastIsRGBA_ = false;
    std::vector<uint16_t> rgb565Scratch_;
    std::vector<uint32_t> rgbaScratch_;
};

// ============================================================================
// 5. CHEAT MANAGER LENGKAP JOJO'S BIZARRE ADVENTURE (USA / JPN / PAL)
// ============================================================================
struct JoJoCheatItem {
    int id = 0;
    std::string name;
    std::string category;
    std::string code;
    bool enabled = false;
};

class CheatManager {
public:
    CheatManager() {
        loadRegionLocked(0);
    }

    void setRegion(int regionIndex) {
        std::lock_guard<std::mutex> lock(mutex_);
        loadRegionLocked(regionIndex);
    }

    void autoDetectFromRomPath(const std::string& path) {
        std::string u;
        for (char c : path) u.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        int reg = 0;
        if (u.find("SLPS") != std::string::npos || u.find("02236") != std::string::npos ||
            u.find("JPN") != std::string::npos || u.find("JAPAN") != std::string::npos ||
            u.find("KIMYOU") != std::string::npos) {
            reg = 1;
        } else if (u.find("SLES") != std::string::npos || u.find("02631") != std::string::npos ||
                   u.find("EUR") != std::string::npos || u.find("PAL") != std::string::npos) {
            reg = 2;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (currentRegion_ != reg) {
            std::vector<bool> prev;
            for (const auto& c : cheats_) prev.push_back(c.enabled);
            loadRegionLocked(reg);
            for (size_t i = 0; i < prev.size() && i < cheats_.size(); ++i) {
                cheats_[i].enabled = prev[i];
            }
        }
    }

    void toggleCheat(int id, bool enabled) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (id >= 0 && id < static_cast<int>(cheats_.size())) {
            cheats_[id].enabled = enabled;
        }
    }

    void setAllCheats(bool enabled) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& c : cheats_) c.enabled = enabled;
    }

    bool importExternalCHT(const std::string& filePath) {
        std::ifstream file(filePath);
        if (!file.is_open()) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        std::string line, desc;
        int nextId = static_cast<int>(cheats_.size());
        while (std::getline(file, line)) {
            if (line.find("_desc") != std::string::npos && line.find('=') != std::string::npos) {
                size_t q1 = line.find('"'), q2 = line.rfind('"');
                if (q1 != std::string::npos && q2 > q1) desc = line.substr(q1 + 1, q2 - q1 - 1);
            } else if (line.find("_code") != std::string::npos && line.find('=') != std::string::npos) {
                size_t q1 = line.find('"'), q2 = line.rfind('"');
                if (q1 != std::string::npos && q2 > q1) {
                    std::string code = line.substr(q1 + 1, q2 - q1 - 1);
                    if (desc.empty()) desc = "Custom Cheat #" + std::to_string(nextId + 1);
                    cheats_.push_back({nextId++, desc, "Custom .CHT", code, false});
                    desc.clear();
                }
            }
        }
        return true;
    }

    void applyToCore(LibretroCoreAPI& api) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!api.retro_cheat_reset || !api.retro_cheat_set) return;
        api.retro_cheat_reset();
        unsigned slot = 0;
        for (const auto& item : cheats_) {
            if (!item.enabled) continue;
            std::string part;
            for (char ch : item.code) {
                if (ch == '+' || ch == '\n' || ch == '\r' || ch == ';') {
                    if (!part.empty()) {
                        api.retro_cheat_set(slot++, true, part.c_str());
                        part.clear();
                    }
                } else {
                    part.push_back(ch);
                }
            }
            if (!part.empty()) {
                api.retro_cheat_set(slot++, true, part.c_str());
            }
        }
    }

    std::string exportJson() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::ostringstream oss;
        oss << "[";
        for (size_t i = 0; i < cheats_.size(); ++i) {
            const auto& c = cheats_[i];
            oss << "{\"id\":" << c.id
                << ",\"name\":\"" << escapeJson(c.name) << "\""
                << ",\"category\":\"" << escapeJson(c.category) << "\""
                << ",\"code\":\"" << escapeJson(c.code) << "\""
                << ",\"enabled\":" << (c.enabled ? "true" : "false") << "}";
            if (i + 1 < cheats_.size()) oss << ",";
        }
        oss << "]";
        return oss.str();
    }

private:
    void loadRegionLocked(int reg) {
        currentRegion_ = reg;
        if (reg == 1) {
            cheats_ = {
                {0, "Infinite Health (P1) [JPN]",             "Battle", "800B83CE 0090", false},
                {1, "1-Hit KO P2 (Anti Round-Lock) [JPN]",    "Battle", "D00B85FA 0090+800B85FA 0001", false},
                {2, "Infinite Super Combo Gauge (P1) [JPN]",  "Battle", "800B83EC 0090", false},
                {3, "Max Super Combo Stock Level 10 [JPN]",   "Battle", "800B83EE 000A", false},
                {4, "Infinite Stand Gauge (P1) [JPN]",        "Battle", "800B83F4 0090", false},
                {5, "P2 Stand Crash / No Stand Gauge [JPN]",  "Battle", "800B8620 0000", false},
                {6, "Infinite Round Timer [JPN]",             "Battle", "800B7C94 0063", false},
                {7, "Infinite Continues [JPN]",               "Mode",   "800B7BF8 0009", false},
                {8, "Max Secret Factor & High Score [JPN]",   "Mode",   "800B7C00 FFFF", false},
                {9, "Unlock Semua Karakter Rahasia [JPN]",    "Unlock", "800B7BF0 FFFF+800B7BF2 FFFF", false}
            };
        } else if (reg == 2) {
            cheats_ = {
                {0, "Infinite Health (P1) [PAL]",             "Battle", "800B87CE 0090", false},
                {1, "1-Hit KO P2 (Anti Round-Lock) [PAL]",    "Battle", "D00B89FA 0090+800B89FA 0001", false},
                {2, "Infinite Super Combo Gauge (P1) [PAL]",  "Battle", "800B87EC 0090", false},
                {3, "Max Super Combo Stock Level 10 [PAL]",   "Battle", "800B87EE 000A", false},
                {4, "Infinite Stand Gauge (P1) [PAL]",        "Battle", "800B87F4 0090", false},
                {5, "P2 Stand Crash / No Stand Gauge [PAL]",  "Battle", "800B8A20 0000", false},
                {6, "Infinite Round Timer [PAL]",             "Battle", "800B8094 0063", false},
                {7, "Infinite Continues [PAL]",               "Mode",   "800B7FF8 0009", false},
                {8, "Max Secret Factor & High Score [PAL]",   "Mode",   "800B8000 FFFF", false},
                {9, "Unlock Semua Karakter Rahasia [PAL]",    "Unlock", "800B7FF0 FFFF+800B7FF2 FFFF", false}
            };
        } else {
            cheats_ = {
                {0, "Infinite Health (P1)",                   "Battle", "800B866E 0090", false},
                {1, "1-Hit KO P2 (Anti Round-Lock)",          "Battle", "D00B889A 0090+800B889A 0001", false},
                {2, "Infinite Super Combo Gauge (P1)",        "Battle", "800B868C 0090", false},
                {3, "Max Super Combo Stock Level 10 (P1)",    "Battle", "800B868E 000A", false},
                {4, "Infinite Stand Gauge (P1)",              "Battle", "800B8694 0090", false},
                {5, "P2 Stand Crash / No Stand Gauge",        "Battle", "800B88C0 0000", false},
                {6, "Infinite Round Timer",                   "Battle", "800B7F34 0063", false},
                {7, "Infinite Continues (Arcade & Story)",    "Mode",   "800B7E98 0009", false},
                {8, "Max Secret Factor & High Score",         "Mode",   "800B7EA0 FFFF", false},
                {9, "Unlock Semua Karakter Rahasia & Story",  "Unlock", "800B7E90 FFFF+800B7E92 FFFF", false}
            };
        }
    }

    static std::string escapeJson(const std::string& input) {
        std::string out;
        out.reserve(input.size() + 8);
        for (char c : input) {
            switch (c) {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:   out += c; break;
            }
        }
        return out;
    }

    mutable std::mutex mutex_;
    std::vector<JoJoCheatItem> cheats_;
    int currentRegion_ = 0;
};

// ============================================================================
// 6. STATE GLOBAL EMULATOR & THREAD RENDERING (ANTI-CRASH SURFACE LIFECYCLE)
// ============================================================================
namespace {
    LibretroCoreAPI g_core;
    OpenSLAudioEngine g_audio;
    VideoDriver g_videoDriver;
    GraphicsRenderer g_renderer;
    CheatManager g_cheats;

    std::mutex g_coreMutex;
    std::string g_systemDir;
    std::string g_saveDir;
    std::string g_currentRomPath;

    std::atomic<bool> g_gameLoaded{false};
    std::atomic<bool> g_paused{false};
    std::atomic<bool> g_cheatsDirty{false};
    std::atomic<uint32_t> g_joypadMask{0};
    std::atomic<double> g_targetFps{60.0};

    std::mutex g_winMutex;
    ANativeWindow* g_pendingWindow = nullptr;
    std::atomic<bool> g_windowDirty{false};
    std::atomic<bool> g_windowDestroyedReq{false};
    std::atomic<int> g_screenW{1280};
    std::atomic<int> g_screenH{720};

    std::atomic<bool> g_threadRunning{false};
    std::thread g_emuThread;

    std::string getSrmPath() {
        if (g_saveDir.empty() || g_currentRomPath.empty()) return "";
        size_t slash = g_currentRomPath.find_last_of("/\\");
        std::string base = (slash == std::string::npos) ? g_currentRomPath : g_currentRomPath.substr(slash + 1);
        size_t dot = base.find_last_of('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        return g_saveDir + "/" + base + ".srm";
    }

    void saveMemoryCardLocked() {
        if (!g_gameLoaded.load() || !g_core.retro_get_memory_data || !g_core.retro_get_memory_size) return;
        void* data = g_core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
        size_t size = g_core.retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
        std::string srm = getSrmPath();
        if (data && size > 0 && !srm.empty()) {
            std::ofstream out(srm, std::ios::binary);
            if (out.is_open()) {
                out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
            }
        }
    }

    void loadMemoryCardLocked() {
        if (!g_gameLoaded.load() || !g_core.retro_get_memory_data || !g_core.retro_get_memory_size) return;
        void* data = g_core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
        size_t size = g_core.retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
        std::string srm = getSrmPath();
        if (data && size > 0 && !srm.empty()) {
            std::ifstream in(srm, std::ios::binary);
            if (in.is_open()) {
                in.read(static_cast<char*>(data), static_cast<std::streamsize>(size));
            }
        }
    }

    bool coreEnvironmentCb(unsigned cmd, void* data) {
        switch (cmd) {
            case RETRO_ENVIRONMENT_GET_CAN_DUPE: {
                if (data) *static_cast<bool*>(data) = true;
                return true;
            }
            case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
                if (!data) return false;
                unsigned fmt = *static_cast<unsigned*>(data);
                if (fmt == RETRO_PIXEL_FORMAT_0RGB1555 ||
                    fmt == RETRO_PIXEL_FORMAT_RGB565 ||
                    fmt == RETRO_PIXEL_FORMAT_XRGB8888) {
                    g_renderer.setPixelFormat(fmt);
                    return true;
                }
                return false;
            }
            case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: {
                if (data) *static_cast<const char**>(data) = g_systemDir.c_str();
                return true;
            }
            case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: {
                if (data) *static_cast<const char**>(data) = g_saveDir.c_str();
                return true;
            }
            case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: {
                if (data) *static_cast<bool*>(data) = g_renderer.consumeCoreOptionDirty();
                return true;
            }
            case RETRO_ENVIRONMENT_GET_VARIABLE: {
                auto* var = static_cast<struct retro_variable*>(data);
                if (var && g_renderer.getCoreVariable(var->key, &var->value)) {
                    return true;
                }
                return false;
            }
            case RETRO_ENVIRONMENT_SET_HW_RENDER: {
                auto* hw = static_cast<struct retro_hw_render_callback*>(data);
                if (hw && hw->context_type == 6) {
                    g_videoDriver.setCoreSupportsVulkan(true);
                }
                return false;
            }
            case RETRO_ENVIRONMENT_SET_GEOMETRY: {
                auto* geom = static_cast<struct retro_game_geometry*>(data);
                if (geom) {
                    LOGI("Geometry update: %ux%u", geom->base_width, geom->base_height);
                }
                return true;
            }
            default:
                return false;
        }
    }

    void coreVideoRefreshCb(const void* data, unsigned width, unsigned height, size_t pitch) {
        g_renderer.uploadFrame(data, width, height, pitch);
    }

    void coreAudioSampleCb(int16_t left, int16_t right) {
        int16_t frame[2] = {left, right};
        g_audio.pushSamples(frame, 1);
    }

    size_t coreAudioSampleBatchCb(const int16_t* data, size_t frames) {
        g_audio.pushSamples(data, frames);
        return frames;
    }

    void coreInputPollCb() {}

    int16_t coreInputStateCb(unsigned port, unsigned device, unsigned index, unsigned id) {
        if (port != 0 || device != RETRO_DEVICE_JOYPAD || index != 0 || id >= 16) return 0;
        return ((g_joypadMask.load() >> id) & 1u) ? 1 : 0;
    }

    void emuThreadLoop() {
        EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display == EGL_NO_DISPLAY || eglInitialize(display, nullptr, nullptr) != EGL_TRUE) {
            LOGE("Gagal inisialisasi EGLDisplay.");
            return;
        }

        const EGLint cfgAttribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8,
            EGL_NONE
        };
        EGLConfig config = nullptr;
        EGLint numConfigs = 0;
        eglChooseConfig(display, cfgAttribs, &config, 1, &numConfigs);

        const EGLint ctxAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttribs);
        EGLSurface surface = EGL_NO_SURFACE;
        ANativeWindow* boundWindow = nullptr;
        bool glReady = false;

        while (g_threadRunning.load()) {
            if (g_windowDestroyedReq.exchange(false)) {
                if (surface != EGL_NO_SURFACE) {
                    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                    eglDestroySurface(display, surface);
                    surface = EGL_NO_SURFACE;
                }
                std::lock_guard<std::mutex> wlock(g_winMutex);
                if (boundWindow) {
                    ANativeWindow_release(boundWindow);
                    boundWindow = nullptr;
                }
            }

            if (g_windowDirty.exchange(false)) {
                ANativeWindow* nextWin = nullptr;
                {
                    std::lock_guard<std::mutex> wlock(g_winMutex);
                    nextWin = g_pendingWindow;
                    g_pendingWindow = nullptr;
                }
                if (surface != EGL_NO_SURFACE) {
                    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                    eglDestroySurface(display, surface);
                    surface = EGL_NO_SURFACE;
                }
                if (boundWindow) {
                    ANativeWindow_release(boundWindow);
                    boundWindow = nullptr;
                }
                if (nextWin) {
                    boundWindow = nextWin;
                    surface = eglCreateWindowSurface(display, config, boundWindow, nullptr);
                    if (surface != EGL_NO_SURFACE &&
                        eglMakeCurrent(display, surface, surface, context) == EGL_TRUE) {
                        eglSwapInterval(display, 1);
                        if (!glReady) {
                            g_renderer.initGL();
                            glReady = true;
                        }
                    }
                }
            }

            auto frameStart = std::chrono::steady_clock::now();

            if (g_gameLoaded.load() && !g_paused.load()) {
                std::lock_guard<std::mutex> clock(g_coreMutex);
                if (g_cheatsDirty.exchange(false)) {
                    g_cheats.applyToCore(g_core);
                }
                if (g_core.retro_run) {
                    g_core.retro_run();
                }
            }

            if (surface != EGL_NO_SURFACE && glReady) {
                g_renderer.draw(g_screenW.load(), g_screenH.load());
                eglSwapBuffers(display, surface);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }

            double fps = g_targetFps.load();
            if (fps < 30.0 || fps > 120.0) fps = 60.0;
            auto targetDuration = std::chrono::microseconds(static_cast<int64_t>(1000000.0 / fps));
            auto elapsed = std::chrono::steady_clock::now() - frameStart;
            if (elapsed < targetDuration) {
                std::this_thread::sleep_for(targetDuration - elapsed);
            }
        }

        if (glReady) {
            g_renderer.releaseGL();
        }
        if (surface != EGL_NO_SURFACE) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroySurface(display, surface);
        }
        if (context != EGL_NO_CONTEXT) {
            eglDestroyContext(display, context);
        }
        eglTerminate(display);

        std::lock_guard<std::mutex> wlock(g_winMutex);
        if (boundWindow) {
            ANativeWindow_release(boundWindow);
            boundWindow = nullptr;
        }
    }

    void ensureEmuThreadStarted() {
        bool expected = false;
        if (g_threadRunning.compare_exchange_strong(expected, true)) {
            g_emuThread = std::thread(emuThreadLoop);
        }
    }

    void unloadCoreLocked() {
        if (g_gameLoaded.exchange(false)) {
            saveMemoryCardLocked();
            if (g_core.retro_unload_game) g_core.retro_unload_game();
        }
        if (g_core.retro_deinit) g_core.retro_deinit();
        if (g_core.handle) {
            dlclose(g_core.handle);
        }
        g_core = LibretroCoreAPI{};
    }
} // namespace

// ============================================================================
// 7. JNI BRIDGE (COCOK 100% DENGAN package com.dtoucher.jojops1.MainActivity)
// ============================================================================
extern "C" {

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeOnSurfaceCreated(JNIEnv* env, jobject, jobject surface) {
    ensureEmuThreadStarted();
    ANativeWindow* win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    {
        std::lock_guard<std::mutex> lock(g_winMutex);
        if (g_pendingWindow) {
            ANativeWindow_release(g_pendingWindow);
        }
        g_pendingWindow = win;
    }
    g_windowDirty.store(true);
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeOnSurfaceChanged(JNIEnv*, jobject, jint width, jint height) {
    if (width > 0) g_screenW.store(width);
    if (height > 0) g_screenH.store(height);
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeOnSurfaceDestroyed(JNIEnv*, jobject) {
    {
        std::lock_guard<std::mutex> lock(g_winMutex);
        if (g_pendingWindow) {
            ANativeWindow_release(g_pendingWindow);
            g_pendingWindow = nullptr;
        }
    }
    g_windowDestroyedReq.store(true);
}

JNIEXPORT jstring JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeStartCoreAndRom(
    JNIEnv* env, jobject, jstring jCorePath, jstring jRomPath, jstring jSystemDir, jstring jSaveDir) {
    ensureEmuThreadStarted();

    const char* cCore = jCorePath ? env->GetStringUTFChars(jCorePath, nullptr) : "";
    const char* cRom  = jRomPath  ? env->GetStringUTFChars(jRomPath, nullptr)  : "";
    const char* cSys  = jSystemDir ? env->GetStringUTFChars(jSystemDir, nullptr) : "";
    const char* cSave = jSaveDir  ? env->GetStringUTFChars(jSaveDir, nullptr)  : "";

    std::string corePath(cCore), romPath(cRom), sysDir(cSys), saveDir(cSave);

    if (jCorePath) env->ReleaseStringUTFChars(jCorePath, cCore);
    if (jRomPath)  env->ReleaseStringUTFChars(jRomPath, cRom);
    if (jSystemDir) env->ReleaseStringUTFChars(jSystemDir, cSys);
    if (jSaveDir)  env->ReleaseStringUTFChars(jSaveDir, cSave);

    std::lock_guard<std::mutex> lock(g_coreMutex);
    unloadCoreLocked();

    g_systemDir = sysDir;
    g_saveDir = saveDir;
    g_currentRomPath = romPath;
    g_videoDriver.setCoreSupportsVulkan(false);

    if (corePath.empty()) {
        return env->NewStringUTF("ERROR: File core PS1 ARM64 (.so) belum ditemukan.");
    }
    if (romPath.empty()) {
        return env->NewStringUTF("ERROR: File ROM JoJo PS1 belum dipilih.");
    }

    void* handle = dlopen(corePath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        const char* err = dlerror();
        std::string msg = std::string("ERROR dlopen core: ") + (err ? err : "unknown");
        LOGE("%s", msg.c_str());
        return env->NewStringUTF(msg.c_str());
    }

    g_core.handle = handle;
    g_core.retro_init = reinterpret_cast<void (*)()>(dlsym(handle, "retro_init"));
    g_core.retro_deinit = reinterpret_cast<void (*)()>(dlsym(handle, "retro_deinit"));
    g_core.retro_set_environment = reinterpret_cast<void (*)(retro_environment_t)>(dlsym(handle, "retro_set_environment"));
    g_core.retro_set_video_refresh = reinterpret_cast<void (*)(retro_video_refresh_t)>(dlsym(handle, "retro_set_video_refresh"));
    g_core.retro_set_audio_sample = reinterpret_cast<void (*)(retro_audio_sample_t)>(dlsym(handle, "retro_set_audio_sample"));
    g_core.retro_set_audio_sample_batch = reinterpret_cast<void (*)(retro_audio_sample_batch_t)>(dlsym(handle, "retro_set_audio_sample_batch"));
    g_core.retro_set_input_poll = reinterpret_cast<void (*)(retro_input_poll_t)>(dlsym(handle, "retro_set_input_poll"));
    g_core.retro_set_input_state = reinterpret_cast<void (*)(retro_input_state_t)>(dlsym(handle, "retro_set_input_state"));
    g_core.retro_set_controller_port_device = reinterpret_cast<void (*)(unsigned, unsigned)>(dlsym(handle, "retro_set_controller_port_device"));
    g_core.retro_reset = reinterpret_cast<void (*)()>(dlsym(handle, "retro_reset"));
    g_core.retro_run = reinterpret_cast<void (*)()>(dlsym(handle, "retro_run"));
    g_core.retro_load_game = reinterpret_cast<bool (*)(const struct retro_game_info*)>(dlsym(handle, "retro_load_game"));
    g_core.retro_unload_game = reinterpret_cast<void (*)()>(dlsym(handle, "retro_unload_game"));
    g_core.retro_get_system_av_info = reinterpret_cast<void (*)(struct retro_system_av_info*)>(dlsym(handle, "retro_get_system_av_info"));
    g_core.retro_get_memory_data = reinterpret_cast<void* (*)(unsigned)>(dlsym(handle, "retro_get_memory_data"));
    g_core.retro_get_memory_size = reinterpret_cast<size_t (*)(unsigned)>(dlsym(handle, "retro_get_memory_size"));
    g_core.retro_cheat_reset = reinterpret_cast<void (*)()>(dlsym(handle, "retro_cheat_reset"));
    g_core.retro_cheat_set = reinterpret_cast<void (*)(unsigned, bool, const char*)>(dlsym(handle, "retro_cheat_set"));

    if (!g_core.retro_init || !g_core.retro_set_environment || !g_core.retro_load_game || !g_core.retro_run) {
        unloadCoreLocked();
        return env->NewStringUTF("ERROR: Simbol fungsi libretro tidak lengkap di dalam .so core.");
    }

    g_core.retro_set_environment(coreEnvironmentCb);
    g_core.retro_set_video_refresh(coreVideoRefreshCb);
    g_core.retro_set_audio_sample(coreAudioSampleCb);
    g_core.retro_set_audio_sample_batch(coreAudioSampleBatchCb);
    g_core.retro_set_input_poll(coreInputPollCb);
    g_core.retro_set_input_state(coreInputStateCb);

    g_core.retro_init();

    struct retro_game_info gameInfo{};
    gameInfo.path = romPath.c_str();
    if (!g_core.retro_load_game(&gameInfo)) {
        unloadCoreLocked();
        return env->NewStringUTF("ERROR: Gagal memuat ROM PS1. Pastikan format .chd, .cue/.bin, atau .pbp valid.");
    }

    if (g_core.retro_set_controller_port_device) {
        g_core.retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
    }

    struct retro_system_av_info avInfo{};
    if (g_core.retro_get_system_av_info) {
        g_core.retro_get_system_av_info(&avInfo);
        if (avInfo.timing.fps > 20.0) g_targetFps.store(avInfo.timing.fps);
        g_audio.init(static_cast<int>(avInfo.timing.sample_rate));
    } else {
        g_audio.init(44100);
    }

    g_gameLoaded.store(true);
    loadMemoryCardLocked();
    g_cheats.autoDetectFromRomPath(romPath);
    g_cheats.applyToCore(g_core);
    g_paused.store(false);
    g_audio.setPaused(false);

    return env->NewStringUTF("OK");
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeSetJoypadMask(JNIEnv*, jobject, jint mask) {
    g_joypadMask.store(static_cast<uint32_t>(mask));
}

JNIEXPORT jstring JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeSwitchVideoDriver(JNIEnv* env, jobject, jint driverIndex) {
    std::lock_guard<std::mutex> lock(g_winMutex);
    std::string status = g_videoDriver.switchDriver(static_cast<int>(driverIndex), g_pendingWindow);
    return env->NewStringUTF(status.c_str());
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeSetAspectRatio(JNIEnv*, jobject, jint ratioIndex) {
    g_renderer.setAspectRatio(static_cast<int>(ratioIndex));
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeSetTextureFilter(JNIEnv*, jobject, jint filterIndex) {
    g_renderer.setTextureFilter(static_cast<int>(filterIndex));
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeOpenSettings(JNIEnv*, jobject) {
    g_paused.store(true);
    g_audio.setPaused(true);
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeCloseSettings(JNIEnv*, jobject) {
    g_paused.store(false);
    g_audio.setPaused(false);
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeRequestExitGame(JNIEnv*, jobject) {
    g_paused.store(true);
    g_audio.setPaused(true);
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeCancelExit(JNIEnv*, jobject) {
    g_paused.store(false);
    g_audio.setPaused(false);
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeConfirmExit(JNIEnv*, jobject) {
    g_paused.store(true);
    g_audio.setPaused(true);
    {
        std::lock_guard<std::mutex> lock(g_coreMutex);
        unloadCoreLocked();
    }
    g_audio.shutdown();
    if (g_threadRunning.exchange(false) && g_emuThread.joinable()) {
        g_emuThread.join();
    }
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeSaveMemoryCard(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lock(g_coreMutex);
    saveMemoryCardLocked();
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeSetCheatRegion(JNIEnv*, jobject, jint regionIndex) {
    g_cheats.setRegion(static_cast<int>(regionIndex));
    g_cheatsDirty.store(true);
}

JNIEXPORT jstring JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeGetCheatsJson(JNIEnv* env, jobject) {
    return env->NewStringUTF(g_cheats.exportJson().c_str());
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeToggleCheat(JNIEnv*, jobject, jint cheatId, jboolean enabled) {
    g_cheats.toggleCheat(static_cast<int>(cheatId), enabled == JNI_TRUE);
    g_cheatsDirty.store(true);
}

JNIEXPORT void JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeSetAllCheats(JNIEnv*, jobject, jboolean enabled) {
    g_cheats.setAllCheats(enabled == JNI_TRUE);
    g_cheatsDirty.store(true);
}

JNIEXPORT jboolean JNICALL
Java_com_dtoucher_jojops1_MainActivity_nativeImportChtFile(JNIEnv* env, jobject, jstring jPath) {
    if (!jPath) return JNI_FALSE;
    const char* raw = env->GetStringUTFChars(jPath, nullptr);
    bool ok = g_cheats.importExternalCHT(raw);
    env->ReleaseStringUTFChars(jPath, raw);
    if (ok) g_cheatsDirty.store(true);
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
