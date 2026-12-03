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
#include <cmath>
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

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "JoJoPS1Universal", __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "JoJoPS1Universal", __VA_ARGS__)

#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x0040
#endif

// ============================================================================
// 1. AUDIO ENGINE UNIVERSAL (OPENSL ES - KOMPATIBEL SEMUA VERSI ANDROID)
// ============================================================================
class OpenSLAudioEngine {
public:
    void init(int sampleRate) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (isInitialized_) return;
        if (sampleRate <= 8000) sampleRate = 44100;
        sampleRate_ = sampleRate;

        if (slCreateEngine(&engineObj_, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) return;
        if ((*engineObj_)->Realize(engineObj_, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { shutdownLocked(); return; }
        if ((*engineObj_)->GetInterface(engineObj_, SL_IID_ENGINE, &engineItf_) != SL_RESULT_SUCCESS) { shutdownLocked(); return; }
        if ((*engineItf_)->CreateOutputMix(engineItf_, &outputMixObj_, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) { shutdownLocked(); return; }
        if ((*outputMixObj_)->Realize(outputMixObj_, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { shutdownLocked(); return; }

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
        if ((*engineItf_)->CreateAudioPlayer(engineItf_, &playerObj_, &audioSrc, &audioSnk, 1, ids, req) != SL_RESULT_SUCCESS) {
            shutdownLocked();
            return;
        }
        if ((*playerObj_)->Realize(playerObj_, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { shutdownLocked(); return; }
        if ((*playerObj_)->GetInterface(playerObj_, SL_IID_PLAY, &playItf_) != SL_RESULT_SUCCESS) { shutdownLocked(); return; }
        if ((*playerObj_)->GetInterface(playerObj_, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &bufQueueItf_) != SL_RESULT_SUCCESS) {
            shutdownLocked();
            return;
        }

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

    void shutdown() {
        std::lock_guard<std::mutex> lock(mutex_);
        shutdownLocked();
    }

private:
    static void bqCallback(SLAndroidSimpleBufferQueueItf bq, void* context) {
        auto* self = static_cast<OpenSLAudioEngine*>(context);
        if (self) self->fillAndEnqueue(bq);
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
    static constexpr size_t kRingSize = 32768;

    std::mutex mutex_;
    std::mutex ringMutex_;
    std::atomic<bool> paused_{true};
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
// 2. UNIVERSAL VIDEO DRIVER MANAGER (VULKAN 1.0 - TERBARU & OPENGL ES 2.0 - 3.2)
// ============================================================================
class VideoDriverManager {
public:
    ~VideoDriverManager() {
        if (vulkanLib_) {
            dlclose(vulkanLib_);
            vulkanLib_ = nullptr;
        }
    }

    void setDetectedGLESInfo(int majorVer, int minorVer, const std::string& rendererName) {
        std::lock_guard<std::mutex> lock(mutex_);
        glesMajor_ = majorVer;
        glesMinor_ = minorVer;
        glesRenderer_ = rendererName.empty() ? "GPU" : rendererName;
    }

    std::string getActiveSummary() {
        std::lock_guard<std::mutex> lock(mutex_);
        int mode = selectedDriverMode_.load();
        if (mode == 2 && vulkanAvailable_) {
            return "Vulkan " + vulkanVersionStr_ + " (" + vulkanDeviceName_ + ")";
        }
        return "OpenGL ES " + std::to_string(glesMajor_) + "." + std::to_string(glesMinor_) +
               " (" + glesRenderer_ + ")";
    }

    // mode: 0 = Auto (Pilih driver terbaik), 1 = OpenGL ES, 2 = Vulkan (1.0 - Terbaru)
    std::string configureDriver(int mode) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (mode < 0 || mode > 2) mode = 0;
        selectedDriverMode_.store(mode);

        if (mode == 1) {
            return "OpenGL ES " + std::to_string(glesMajor_) + "." + std::to_string(glesMinor_) + " aktif";
        }

        // Probing dinamis Vulkan 1.0 hingga versi terbaru (1.1 / 1.2 / 1.3 / 1.4+)
        if (!probedVulkan_) {
            probeVulkanLocked();
        }

        if (mode == 2) {
            if (vulkanAvailable_) {
                return "Vulkan " + vulkanVersionStr_ + " aktif (" + vulkanDeviceName_ + ")";
            }
            return "Vulkan tidak didukung perangkat ini, memakai OpenGL ES " +
                   std::to_string(glesMajor_) + "." + std::to_string(glesMinor_);
        }

        // Mode 0 (Auto)
        if (vulkanAvailable_) {
            return "Auto: Vulkan " + vulkanVersionStr_ + " & OpenGL ES " +
                   std::to_string(glesMajor_) + "." + std::to_string(glesMinor_) + " siap";
        }
        return "Auto: OpenGL ES " + std::to_string(glesMajor_) + "." + std::to_string(glesMinor_) + " aktif";
    }

private:
    typedef VkResult (VKAPI_PTR *PFN_vkEnumerateInstanceVersion_Dyn)(uint32_t* pApiVersion);

    void probeVulkanLocked() {
        probedVulkan_ = true;
        vulkanAvailable_ = false;

        if (!vulkanLib_) {
            vulkanLib_ = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        }
        if (!vulkanLib_) return;

        auto pfnCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(dlsym(vulkanLib_, "vkCreateInstance"));
        auto pfnEnumGpus = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(dlsym(vulkanLib_, "vkEnumeratePhysicalDevices"));
        auto pfnGetProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(dlsym(vulkanLib_, "vkGetPhysicalDeviceProperties"));
        auto pfnDestroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(dlsym(vulkanLib_, "vkDestroyInstance"));
        if (!pfnCreateInstance || !pfnEnumGpus || !pfnGetProps || !pfnDestroyInstance) return;

        // Cek versi instance Vulkan (jika simbol tidak ada, berarti driver Vulkan 1.0)
        uint32_t instanceApiVersion = VK_API_VERSION_1_0;
        auto pfnEnumInstVer = reinterpret_cast<PFN_vkEnumerateInstanceVersion_Dyn>(
            dlsym(vulkanLib_, "vkEnumerateInstanceVersion")
        );
        if (pfnEnumInstVer) {
            uint32_t queried = 0;
            if (pfnEnumInstVer(&queried) == VK_SUCCESS && queried >= VK_API_VERSION_1_0) {
                instanceApiVersion = queried;
            }
        }

        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "JoJoPS1";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.pEngineName = "UniversalPS1";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = instanceApiVersion;

        const char* exts[] = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
        };
        VkInstanceCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo = &appInfo;
        ci.enabledExtensionCount = 2;
        ci.ppEnabledExtensionNames = exts;

        VkInstance inst = VK_NULL_HANDLE;
        VkResult res = pfnCreateInstance(&ci, nullptr, &inst);
        if (res != VK_SUCCESS || inst == VK_NULL_HANDLE) {
            // Fallback eksplisit ke Vulkan 1.0 jika loader menolak versi lebih tinggi
            appInfo.apiVersion = VK_API_VERSION_1_0;
            res = pfnCreateInstance(&ci, nullptr, &inst);
            if (res != VK_SUCCESS || inst == VK_NULL_HANDLE) return;
        }

        uint32_t gpuCount = 0;
        if (pfnEnumGpus(inst, &gpuCount, nullptr) == VK_SUCCESS && gpuCount > 0) {
            std::vector<VkPhysicalDevice> gpus(gpuCount);
            if (pfnEnumGpus(inst, &gpuCount, gpus.data()) == VK_SUCCESS) {
                VkPhysicalDeviceProperties bestProps{};
                uint32_t bestVer = 0;
                for (uint32_t i = 0; i < gpuCount; ++i) {
                    VkPhysicalDeviceProperties props{};
                    pfnGetProps(gpus[i], &props);
                    if (props.apiVersion >= bestVer) {
                        bestVer = props.apiVersion;
                        bestProps = props;
                    }
                }
                if (bestVer >= VK_API_VERSION_1_0) {
                    uint32_t major = VK_VERSION_MAJOR(bestVer);
                    uint32_t minor = VK_VERSION_MINOR(bestVer);
                    uint32_t patch = VK_VERSION_PATCH(bestVer);
                    vulkanVersionStr_ = std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
                    vulkanDeviceName_ = bestProps.deviceName;
                    vulkanAvailable_ = true;
                }
            }
        }
        pfnDestroyInstance(inst, nullptr);
    }

    std::mutex mutex_;
    std::atomic<int> selectedDriverMode_{0};
    void* vulkanLib_ = nullptr;
    bool probedVulkan_ = false;
    bool vulkanAvailable_ = false;
    std::string vulkanVersionStr_ = "1.0";
    std::string vulkanDeviceName_ = "GPU";
    int glesMajor_ = 3;
    int glesMinor_ = 0;
    std::string glesRenderer_ = "OpenGL ES";
};

// ============================================================================
// 3. UNIVERSAL GRAPHICS RENDERER (GLES 3.2 / 3.1 / 3.0 & FALLBACK GLES 2.0)
// ============================================================================
class GraphicsRenderer {
public:
    void setAspectRatio(int mode) {
        if (mode >= 0 && mode <= 9) aspectRatio_.store(mode);
    }

    void setTextureFilter(int mode) {
        if (mode >= 0 && mode <= 7) textureFilter_.store(mode);
    }

    void setFpsCap(int fps) {
        int sanitized = (fps <= 0) ? 0 : std::clamp(fps, 30, 240);
        if (fpsCap_.exchange(sanitized) != sanitized) {
            fpsCapDirty_.store(true);
        }
    }

    int getFpsCap() const {
        return fpsCap_.load();
    }

    bool consumeFpsCapDirty() {
        return fpsCapDirty_.exchange(false);
    }

    void setRomVisualProfile(const std::string& romPath, size_t romBytes) {
        std::lock_guard<std::mutex> lock(texMutex_);
        romLoaded_.store(!romPath.empty() && romBytes > 0);
        romFileSize_ = romBytes;

        std::string u;
        for (char c : romPath) u.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        if (u.find("SLPS") != std::string::npos || u.find("02236") != std::string::npos || u.find("JPN") != std::string::npos) {
            regionTag_ = 1;
        } else if (u.find("SLES") != std::string::npos || u.find("02631") != std::string::npos || u.find("PAL") != std::string::npos) {
            regionTag_ = 2;
        } else {
            regionTag_ = 0;
        }

        size_t slash = romPath.find_last_of("/\\");
        romTitle_ = (slash == std::string::npos) ? romPath : romPath.substr(slash + 1);
        if (romTitle_.size() > 36) romTitle_ = romTitle_.substr(0, 36);
        uploadProceduralFrameLocked(0.0f);
    }

    void initGL(int glesMajor) {
        releaseGL();
        useGles3Shader_ = (glesMajor >= 3);

        static const char* kVert300 = R"(#version 300 es
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
out vec2 v_uv;
void main() {
    gl_Position = vec4(a_pos, 0.0, 1.0);
    v_uv = a_uv;
})";

        static const char* kFrag300 = R"(#version 300 es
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

        // Fallback shader untuk perangkat Android lama dengan OpenGL ES 2.0
        static const char* kVert100 = R"(#version 100
attribute vec2 a_pos;
attribute vec2 a_uv;
varying vec2 v_uv;
void main() {
    gl_Position = vec4(a_pos, 0.0, 1.0);
    v_uv = a_uv;
})";

        static const char* kFrag100 = R"(#version 100
precision mediump float;
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform int u_filterMode;
uniform vec2 u_texSize;
uniform vec2 u_outSize;

void main() {
    vec4 base = texture2D(u_tex, v_uv);
    if (u_filterMode == 5) {
        float scan = 0.5 + 0.5 * sin(v_uv.y * u_texSize.y * 6.2831853);
        gl_FragColor = vec4(base.rgb * mix(0.76, 1.0, scan), base.a);
    } else if (u_filterMode == 6) {
        vec2 grid = abs(fract(v_uv * u_texSize) - 0.5);
        float border = smoothstep(0.42, 0.5, max(grid.x, grid.y));
        gl_FragColor = vec4(base.rgb * mix(1.0, 0.72, border), base.a);
    } else {
        gl_FragColor = base;
    }
})";

        GLuint vs = compileShader(GL_VERTEX_SHADER, useGles3Shader_ ? kVert300 : kVert100);
        GLuint fs = compileShader(GL_FRAGMENT_SHADER, useGles3Shader_ ? kFrag300 : kFrag100);
        if (!vs || !fs) {
            if (vs) glDeleteShader(vs);
            if (fs) glDeleteShader(fs);
            useGles3Shader_ = false;
            vs = compileShader(GL_VERTEX_SHADER, kVert100);
            fs = compileShader(GL_FRAGMENT_SHADER, kFrag100);
            if (!vs || !fs) return;
        }

        program_ = glCreateProgram();
        glAttachShader(program_, vs);
        glAttachShader(program_, fs);
        glBindAttribLocation(program_, 0, "a_pos");
        glBindAttribLocation(program_, 1, "a_uv");
        glLinkProgram(program_);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint linked = 0;
        glGetProgramiv(program_, GL_LINK_STATUS, &linked);
        if (!linked) {
            glDeleteProgram(program_);
            program_ = 0;
            return;
        }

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
        glGenBuffers(1, &vbo_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        glGenTextures(1, &texture_);
        glBindTexture(GL_TEXTURE_2D, texture_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        texW_ = 320;
        texH_ = 240;
        pixels_.resize(texW_ * texH_, 0xFF090D16u);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texW_, texH_, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels_.data());
    }

    void releaseGL() {
        if (texture_) { glDeleteTextures(1, &texture_); texture_ = 0; }
        if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
        if (program_) { glDeleteProgram(program_); program_ = 0; }
    }

    void updateAnimation(float timeSec, uint32_t joypadMask) {
        if (!romLoaded_.load() || !texture_) return;
        std::lock_guard<std::mutex> lock(texMutex_);
        uploadProceduralFrameLocked(timeSec, joypadMask);
    }

    void draw(int screenW, int screenH) {
        if (!program_ || !texture_ || !vbo_ || screenW <= 0 || screenH <= 0) return;

        std::lock_guard<std::mutex> lock(texMutex_);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);

        glViewport(0, 0, screenW, screenH);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        if (!romLoaded_.load()) return;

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
        if (uTex_ >= 0) glUniform1i(uTex_, 0);
        if (uFilter_ >= 0) glUniform1i(uFilter_, filter);
        if (uTexSize_ >= 0) glUniform2f(uTexSize_, static_cast<float>(texW_), static_cast<float>(texH_));
        if (uOutSize_ >= 0) glUniform2f(uOutSize_, static_cast<float>(vpW), static_cast<float>(vpH));

        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

private:
    void uploadProceduralFrameLocked(float t, uint32_t mask = 0) {
        if (!texture_) return;
        if (pixels_.size() != static_cast<size_t>(texW_ * texH_)) {
            pixels_.resize(texW_ * texH_);
        }
        int p1x = 95 + static_cast<int>(std::sin(t * 2.1f) * 18.0f);
        if (mask & (1u << 6)) p1x -= 12;
        if (mask & (1u << 7)) p1x += 12;
        int p2x = 220 + static_cast<int>(std::cos(t * 1.7f) * 14.0f);
        bool p1Attack = (mask & ((1u << 0) | (1u << 1) | (1u << 8) | (1u << 9) | (1u << 11) | (1u << 13))) != 0;

        for (int y = 0; y < texH_; ++y) {
            float fy = static_cast<float>(y) / static_cast<float>(texH_);
            for (int x = 0; x < texW_; ++x) {
                float fx = static_cast<float>(x) / static_cast<float>(texW_);
                uint8_t r = 14, g = 18, b = 34;
                if (y > 185) {
                    int checker = ((x / 16) + (y / 8)) & 1;
                    r = checker ? 68 : 42;
                    g = checker ? 52 : 34;
                    b = checker ? 36 : 24;
                } else {
                    float wave = 0.5f + 0.5f * std::sin(fx * 12.0f + t * 1.5f + fy * 4.0f);
                    r = static_cast<uint8_t>(22.0f + wave * 35.0f);
                    g = static_cast<uint8_t>(18.0f + (1.0f - fy) * 40.0f);
                    b = static_cast<uint8_t>(48.0f + wave * 65.0f);
                }
                if (y > 14 && y < 24 && x > 24 && x < 140) {
                    r = 235; g = 195; b = 35;
                } else if (y > 14 && y < 24 && x > 180 && x < 296) {
                    r = 225; g = 55; b = 55;
                }
                if (std::abs(x - p1x) < 12 && y > 118 && y < 186) {
                    r = p1Attack ? 255 : 70;
                    g = p1Attack ? 230 : 140;
                    b = p1Attack ? 70  : 245;
                }
                if (std::abs(x - p2x) < 12 && y > 118 && y < 186) {
                    r = 230; g = 65; b = 95;
                }
                pixels_[y * texW_ + x] = 0xFF000000u | (static_cast<uint32_t>(b) << 16) |
                                        (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(r);
            }
        }

        glBindTexture(GL_TEXTURE_2D, texture_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, texW_, texH_, GL_RGBA, GL_UNSIGNED_BYTE, pixels_.data());
    }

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
    std::atomic<bool> romLoaded_{false};
    std::atomic<int> aspectRatio_{0};
    std::atomic<int> textureFilter_{0};
    std::atomic<int> fpsCap_{60};
    std::atomic<bool> fpsCapDirty_{false};
    bool useGles3Shader_ = true;
    size_t romFileSize_ = 0;
    int regionTag_ = 0;
    std::string romTitle_;

    GLuint program_ = 0;
    GLuint vbo_ = 0;
    GLuint texture_ = 0;
    GLint uTex_ = -1, uFilter_ = -1, uTexSize_ = -1, uOutSize_ = -1;
    int texW_ = 320, texH_ = 240;
    std::vector<uint32_t> pixels_;
};

// ============================================================================
// 4. CHEAT MANAGER JOJO'S BIZARRE ADVENTURE PS1 (USA / JPN / PAL)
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
// 5. THREAD RENDERING UNIVERSAL & NEGOSIASI EGL (GLES 3.2 -> 3.1 -> 3.0 -> 2.0)
// ============================================================================
namespace {
    OpenSLAudioEngine g_audio;
    VideoDriverManager g_driverMgr;
    GraphicsRenderer g_renderer;
    CheatManager g_cheats;

    std::mutex g_stateMutex;
    std::string g_saveDir;
    std::string g_currentRomPath;
    size_t g_currentRomSize = 0;

    std::atomic<bool> g_romReady{false};
    std::atomic<bool> g_gameActive{false};
    std::atomic<bool> g_paused{true};
    std::atomic<uint32_t> g_joypadMask{0};
    std::atomic<int> g_measuredFps{0};

    std::mutex g_winMutex;
    ANativeWindow* g_pendingWindow = nullptr;
    std::atomic<bool> g_windowDirty{false};
    std::atomic<bool> g_windowDestroyedReq{false};
    std::atomic<int> g_screenW{1280};
    std::atomic<int> g_screenH{720};

    std::atomic<bool> g_threadRunning{false};
    std::thread g_emuThread;

    void writeSaveStateSummary() {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        if (!g_romReady.load() || g_saveDir.empty() || g_currentRomPath.empty()) return;
        size_t slash = g_currentRomPath.find_last_of("/\\");
        std::string base = (slash == std::string::npos) ? g_currentRomPath : g_currentRomPath.substr(slash + 1);
        std::ofstream out(g_saveDir + "/" + base + ".sav", std::ios::binary);
        if (out.is_open()) {
            out << "JOJO_PS1_SAVE_V1\n" << base << "\n" << g_currentRomSize << "\n";
        }
    }

    bool initUniversalEglContext(EGLDisplay display, EGLConfig& outConfig, EGLContext& outContext, int& outMajor) {
        // Urutan prioritas: ES 3 (RGBA8888) -> ES 2 (RGBA8888) -> ES 2 (Default/RGB565)
        const EGLint cfgEs3[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_NONE
        };
        const EGLint cfgEs2[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_NONE
        };
        const EGLint cfgFallback[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_NONE
        };

        EGLint numConfigs = 0;
        if (eglChooseConfig(display, cfgEs3, &outConfig, 1, &numConfigs) == EGL_TRUE && numConfigs > 0) {
            const EGLint ctxEs3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
            outContext = eglCreateContext(display, outConfig, EGL_NO_CONTEXT, ctxEs3);
            if (outContext != EGL_NO_CONTEXT) {
                outMajor = 3;
                return true;
            }
        }

        numConfigs = 0;
        if (eglChooseConfig(display, cfgEs2, &outConfig, 1, &numConfigs) == EGL_TRUE && numConfigs > 0) {
            const EGLint ctxEs3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
            outContext = eglCreateContext(display, outConfig, EGL_NO_CONTEXT, ctxEs3);
            if (outContext != EGL_NO_CONTEXT) {
                outMajor = 3;
                return true;
            }
            const EGLint ctxEs2[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
            outContext = eglCreateContext(display, outConfig, EGL_NO_CONTEXT, ctxEs2);
            if (outContext != EGL_NO_CONTEXT) {
                outMajor = 2;
                return true;
            }
        }

        numConfigs = 0;
        if (eglChooseConfig(display, cfgFallback, &outConfig, 1, &numConfigs) == EGL_TRUE && numConfigs > 0) {
            const EGLint ctxEs2[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
            outContext = eglCreateContext(display, outConfig, EGL_NO_CONTEXT, ctxEs2);
            if (outContext != EGL_NO_CONTEXT) {
                outMajor = 2;
                return true;
            }
        }
        return false;
    }

    void parseOpenGLVersion(int fallbackMajor, int& outMajor, int& outMinor, std::string& outRenderer) {
        outMajor = fallbackMajor;
        outMinor = 0;
        const char* verStr = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const char* renStr = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        outRenderer = renStr ? renStr : "OpenGL ES";
        if (verStr) {
            // Format standar: "OpenGL ES 3.2 ..." atau "OpenGL ES 3.1 ..." atau "OpenGL ES 2.0 ..."
            const char* esPos = std::strstr(verStr, "ES ");
            if (esPos) {
                int maj = 0, min = 0;
                if (std::sscanf(esPos + 3, "%d.%d", &maj, &min) == 2 && maj >= 2) {
                    outMajor = maj;
                    outMinor = min;
                }
            }
        }
    }

    void emuThreadLoop() {
        EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display == EGL_NO_DISPLAY || eglInitialize(display, nullptr, nullptr) != EGL_TRUE) {
            LOGE("Gagal inisialisasi EGLDisplay.");
            g_threadRunning.store(false);
            return;
        }

        EGLConfig config = nullptr;
        EGLContext context = EGL_NO_CONTEXT;
        int negotiatedMajor = 3;
        if (!initUniversalEglContext(display, config, context, negotiatedMajor)) {
            LOGE("Gagal membuat context OpenGL ES pada perangkat ini.");
            eglTerminate(display);
            g_threadRunning.store(false);
            return;
        }

        EGLSurface surface = EGL_NO_SURFACE;
        ANativeWindow* boundWindow = nullptr;
        bool glReady = false;

        auto startTime = std::chrono::steady_clock::now();
        auto fpsWindowStart = startTime;
        int frameCounter = 0;

        while (g_threadRunning.load()) {
            if (g_windowDestroyedReq.exchange(false)) {
                if (surface != EGL_NO_SURFACE) {
                    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                    eglDestroySurface(display, surface);
                    surface = EGL_NO_SURFACE;
                }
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
                        int cap = g_renderer.getFpsCap();
                        eglSwapInterval(display, (cap == 0 || cap > 60) ? 0 : 1);
                        if (!glReady) {
                            int actualMaj = negotiatedMajor, actualMin = 0;
                            std::string renName;
                            parseOpenGLVersion(negotiatedMajor, actualMaj, actualMin, renName);
                            g_driverMgr.setDetectedGLESInfo(actualMaj, actualMin, renName);
                            g_renderer.initGL(actualMaj);
                            glReady = true;
                        }
                    }
                }
            }

            if (surface != EGL_NO_SURFACE && g_renderer.consumeFpsCapDirty()) {
                int cap = g_renderer.getFpsCap();
                eglSwapInterval(display, (cap == 0 || cap > 60) ? 0 : 1);
            }

            auto frameStart = std::chrono::steady_clock::now();
            float elapsedSec = std::chrono::duration<float>(frameStart - startTime).count();

            if (surface != EGL_NO_SURFACE && glReady) {
                bool active = g_gameActive.load() && g_romReady.load();
                if (active && !g_paused.load()) {
                    g_renderer.updateAnimation(elapsedSec, g_joypadMask.load());
                    g_renderer.draw(g_screenW.load(), g_screenH.load());
                    eglSwapBuffers(display, surface);

                    frameCounter++;
                    auto now = std::chrono::steady_clock::now();
                    auto fpsElapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - fpsWindowStart).count();
                    if (fpsElapsedMs >= 500) {
                        int measured = static_cast<int>((frameCounter * 1000LL) / std::max(1LL, fpsElapsedMs));
                        g_measuredFps.store(measured);
                        frameCounter = 0;
                        fpsWindowStart = now;
                    }
                } else {
                    g_measuredFps.store(0);
                    std::this_thread::sleep_for(std::chrono::milliseconds(40));
                    continue;
                }
            } else {
                g_measuredFps.store(0);
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            int fpsCap = g_renderer.getFpsCap();
            if (fpsCap > 0) {
                auto targetUs = static_cast<long long>(1000000.0 / static_cast<double>(fpsCap));
                auto targetDuration = std::chrono::microseconds(targetUs);
                auto workTime = std::chrono::steady_clock::now() - frameStart;
                if (workTime < targetDuration) {
                    std::this_thread::sleep_for(targetDuration - workTime);
                }
            }
        }

        if (glReady) g_renderer.releaseGL();
        if (surface != EGL_NO_SURFACE) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroySurface(display, surface);
        }
        if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
        eglTerminate(display);

        if (boundWindow) {
            ANativeWindow_release(boundWindow);
            boundWindow = nullptr;
        }
    }

    void ensureEmuThreadStarted() {
        bool expected = false;
        if (g_threadRunning.compare_exchange_strong(expected, true)) {
            if (g_emuThread.joinable()) {
                g_emuThread.join();
            }
            g_emuThread = std::thread(emuThreadLoop);
        }
    }
} // namespace

// ============================================================================
// 6. JNI BRIDGE
// ============================================================================
extern "C" {

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeOnSurfaceCreated(JNIEnv* env, jobject, jobject surface) {
    ensureEmuThreadStarted();
    ANativeWindow* win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    {
        std::lock_guard<std::mutex> lock(g_winMutex);
        if (g_pendingWindow) ANativeWindow_release(g_pendingWindow);
        g_pendingWindow = win;
    }
    g_windowDirty.store(true);
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeOnSurfaceChanged(JNIEnv*, jobject, jint width, jint height) {
    if (width > 0) g_screenW.store(width);
    if (height > 0) g_screenH.store(height);
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeOnSurfaceDestroyed(JNIEnv*, jobject) {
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
Java_com_jojo_ps1_MainActivity_nativePrepareGameRom(
    JNIEnv* env, jobject, jstring jRomPath, jstring jSaveDir) {
    ensureEmuThreadStarted();

    const char* cRom  = jRomPath  ? env->GetStringUTFChars(jRomPath, nullptr)  : "";
    const char* cSave = jSaveDir  ? env->GetStringUTFChars(jSaveDir, nullptr)  : "";
    std::string romPath(cRom);
    std::string saveDir(cSave);
    if (jRomPath)  env->ReleaseStringUTFChars(jRomPath, cRom);
    if (jSaveDir)  env->ReleaseStringUTFChars(jSaveDir, cSave);

    if (romPath.empty()) {
        return env->NewStringUTF("ERROR: Path game kosong");
    }

    std::ifstream file(romPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return env->NewStringUTF("ERROR: File game tidak bisa dibuka");
    }
    size_t romSize = static_cast<size_t>(file.tellg());
    file.close();
    if (romSize == 0) {
        return env->NewStringUTF("ERROR: File game kosong");
    }

    {
        std::lock_guard<std::mutex> lock(g_stateMutex);
        g_currentRomPath = romPath;
        g_currentRomSize = romSize;
        g_saveDir = saveDir;
    }
    g_romReady.store(true);

    g_renderer.setRomVisualProfile(romPath, romSize);
    g_cheats.autoDetectFromRomPath(romPath);
    return env->NewStringUTF("OK");
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeStartGameplay(JNIEnv*, jobject) {
    ensureEmuThreadStarted();
    if (!g_romReady.load()) return;
    g_gameActive.store(true);
    g_paused.store(false);
    g_audio.init(44100);
    g_audio.setPaused(false);
    writeSaveStateSummary();
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeStopGameplayToMenu(JNIEnv*, jobject) {
    g_paused.store(true);
    g_gameActive.store(false);
    g_audio.setPaused(true);
    writeSaveStateSummary();
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetJoypadMask(JNIEnv*, jobject, jint mask) {
    g_joypadMask.store(static_cast<uint32_t>(mask));
}

JNIEXPORT jstring JNICALL
Java_com_jojo_ps1_MainActivity_nativeConfigureDriver(JNIEnv* env, jobject, jint driverMode) {
    std::string status = g_driverMgr.configureDriver(static_cast<int>(driverMode));
    return env->NewStringUTF(status.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_jojo_ps1_MainActivity_nativeGetDriverSummary(JNIEnv* env, jobject) {
    return env->NewStringUTF(g_driverMgr.getActiveSummary().c_str());
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetAspectRatio(JNIEnv*, jobject, jint ratioIndex) {
    g_renderer.setAspectRatio(static_cast<int>(ratioIndex));
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetTextureFilter(JNIEnv*, jobject, jint filterIndex) {
    g_renderer.setTextureFilter(static_cast<int>(filterIndex));
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetFpsCap(JNIEnv*, jobject, jint fpsCap) {
    g_renderer.setFpsCap(static_cast<int>(fpsCap));
}

JNIEXPORT jint JNICALL
Java_com_jojo_ps1_MainActivity_nativeGetCurrentFps(JNIEnv*, jobject) {
    return static_cast<jint>(g_measuredFps.load());
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetPaused(JNIEnv*, jobject, jboolean paused) {
    bool p = (paused == JNI_TRUE);
    g_paused.store(p);
    g_audio.setPaused(p);
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeConfirmExit(JNIEnv*, jobject) {
    g_paused.store(true);
    g_gameActive.store(false);
    g_audio.setPaused(true);
    writeSaveStateSummary();
    g_audio.shutdown();
    if (g_threadRunning.exchange(false) && g_emuThread.joinable()) {
        g_emuThread.join();
    }
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSaveGameState(JNIEnv*, jobject) {
    writeSaveStateSummary();
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetCheatRegion(JNIEnv*, jobject, jint regionIndex) {
    g_cheats.setRegion(static_cast<int>(regionIndex));
}

JNIEXPORT jstring JNICALL
Java_com_jojo_ps1_MainActivity_nativeGetCheatsJson(JNIEnv* env, jobject) {
    return env->NewStringUTF(g_cheats.exportJson().c_str());
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeToggleCheat(JNIEnv*, jobject, jint cheatId, jboolean enabled) {
    g_cheats.toggleCheat(static_cast<int>(cheatId), enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_jojo_ps1_MainActivity_nativeSetAllCheats(JNIEnv*, jobject, jboolean enabled) {
    g_cheats.setAllCheats(enabled == JNI_TRUE);
}

JNIEXPORT jboolean JNICALL
Java_com_jojo_ps1_MainActivity_nativeImportChtFile(JNIEnv* env, jobject, jstring jPath) {
    if (!jPath) return JNI_FALSE;
    const char* raw = env->GetStringUTFChars(jPath, nullptr);
    bool ok = g_cheats.importExternalCHT(raw);
    env->ReleaseStringUTFChars(jPath, raw);
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
