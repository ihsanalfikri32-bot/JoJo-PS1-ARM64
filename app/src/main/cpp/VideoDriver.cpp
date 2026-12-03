#include "VideoDriver.h"
#include <android/log.h>
#include <vector>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "JoJoPort_Video", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN,  "JoJoPort_Video", __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "JoJoPort_Video", __VA_ARGS__)

VideoDriver::VideoDriver() = default;

VideoDriver::~VideoDriver() {
    std::lock_guard<std::mutex> lock(driverMutex_);
    destroyVulkan();
}

void VideoDriver::attachEGLContext(EGLDisplay display, EGLSurface surface, EGLContext context) {
    std::lock_guard<std::mutex> lock(driverMutex_);
    eglDisplay_ = display;
    eglSurface_ = surface;
    eglContext_ = context;
}

void VideoDriver::setCoreVulkanSupport(bool supported) {
    std::lock_guard<std::mutex> lock(driverMutex_);
    coreSupportsVulkan_ = supported;
}

void VideoDriver::onSurfaceCreated(ANativeWindow* window) {
    std::lock_guard<std::mutex> lock(driverMutex_);
    currentWindow_ = window;
}

void VideoDriver::onSurfaceDestroyed() {
    std::lock_guard<std::mutex> lock(driverMutex_);
    if (vkSurface_ != VK_NULL_HANDLE && vkInstance_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(vkInstance_, vkSurface_, nullptr);
        vkSurface_ = VK_NULL_HANDLE;
    }
    currentWindow_ = nullptr;
}

VideoBackend VideoDriver::getActiveBackend() const {
    std::lock_guard<std::mutex> lock(driverMutex_);
    return activeBackend_;
}

std::string VideoDriver::getLastErrorMessage() const {
    std::lock_guard<std::mutex> lock(driverMutex_);
    return lastError_;
}

void VideoDriver::destroyVulkan() {
    if (vkSurface_ != VK_NULL_HANDLE && vkInstance_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(vkInstance_, vkSurface_, nullptr);
        vkSurface_ = VK_NULL_HANDLE;
    }
    if (vkInstance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(vkInstance_, nullptr);
        vkInstance_ = VK_NULL_HANDLE;
    }
    vkPhysicalDevice_ = VK_NULL_HANDLE;
}

bool VideoDriver::restoreOpenGLES3(ANativeWindow* window) {
    if (eglDisplay_ == EGL_NO_DISPLAY || eglContext_ == EGL_NO_CONTEXT) {
        lastError_ = "EGLDisplay/EGLContext belum terpasang.";
        LOGE("%s", lastError_.c_str());
        return false;
    }

    if (eglSurface_ == EGL_NO_SURFACE && window != nullptr) {
        EGLint numConfigs = 0;
        EGLConfig config = nullptr;
        const EGLint attribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8,
            EGL_NONE
        };
        if (eglChooseConfig(eglDisplay_, attribs, &config, 1, &numConfigs) && numConfigs > 0) {
            eglSurface_ = eglCreateWindowSurface(eglDisplay_, config, window, nullptr);
        }
    }

    if (eglSurface_ != EGL_NO_SURFACE) {
        if (eglMakeCurrent(eglDisplay_, eglSurface_, eglSurface_, eglContext_) == EGL_TRUE) {
            activeBackend_ = VideoBackend::OPENGL_ES3;
            LOGI("OpenGL ES 3.0 aktif & terikat kembali dengan aman.");
            return true;
        }
    }

    lastError_ = "Gagal mengikat ulang EGLContext OpenGL ES 3.0.";
    LOGE("%s", lastError_.c_str());
    return false;
}

bool VideoDriver::initVulkanSafe(ANativeWindow* window) {
    if (window == nullptr) {
        lastError_ = "ANativeWindow bernilai NULL saat inisialisasi Vulkan.";
        LOGE("%s", lastError_.c_str());
        return false;
    }

    // Core PS1 cepat (seperti PCSX-ReARMed) hanya memakai Software / OpenGL ES.
    // Memaksa Vulkan tanpa dukungan core akan menyebabkan SIGSEGV.
    if (!coreSupportsVulkan_) {
        lastError_ = "Core PS1 aktif tidak mendukung Vulkan (hanya Software/GLES).";
        LOGW("%s", lastError_.c_str());
        return false;
    }

    // Bersihkan instance lama jika ada sebelum membuat baru
    destroyVulkan();

    // 1. Buat VkInstance dengan API 1.1 (kompatibel penuh dengan GPU Mali-G52)
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "JoJoPS1Port";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "LibretroARM64";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    const char* extensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
    };

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = 2;
    createInfo.ppEnabledExtensionNames = extensions;

    VkResult res = vkCreateInstance(&createInfo, nullptr, &vkInstance_);
    if (res != VK_SUCCESS || vkInstance_ == VK_NULL_HANDLE) {
        lastError_ = "vkCreateInstance gagal di GPU perangkat ini.";
        LOGE("%s (VkResult=%d)", lastError_.c_str(), static_cast<int>(res));
        vkInstance_ = VK_NULL_HANDLE;
        return false;
    }

    // 2. Enumerasi Physical Device (Mali-G52) dan cek Queue Graphics
    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(vkInstance_, &gpuCount, nullptr);
    if (gpuCount == 0) {
        lastError_ = "Tidak ditemukan GPU fisik yang mendukung Vulkan.";
        LOGE("%s", lastError_.c_str());
        destroyVulkan();
        return false;
    }

    std::vector<VkPhysicalDevice> devices(gpuCount);
    vkEnumeratePhysicalDevices(vkInstance_, &gpuCount, devices.data());

    VkPhysicalDevice selectedGpu = VK_NULL_HANDLE;
    uint32_t selectedQueueFamily = UINT32_MAX;

    for (VkPhysicalDevice gpu : devices) {
        uint32_t queueCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &queueCount, nullptr);
        std::vector<VkQueueFamilyProperties> queues(queueCount);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &queueCount, queues.data());

        for (uint32_t i = 0; i < queueCount; ++i) {
            if (queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                selectedGpu = gpu;
                selectedQueueFamily = i;
                break;
            }
        }
        if (selectedGpu != VK_NULL_HANDLE) break;
    }

    if (selectedGpu == VK_NULL_HANDLE) {
        lastError_ = "GPU tidak memiliki Graphics Queue Family Vulkan.";
        LOGE("%s", lastError_.c_str());
        destroyVulkan();
        return false;
    }
    vkPhysicalDevice_ = selectedGpu;

    // 3. Lepas konteks EGL SEBELUM mengambil alih ANativeWindow untuk VkSurfaceKHR
    if (eglDisplay_ != EGL_NO_DISPLAY) {
        eglMakeCurrent(eglDisplay_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }

    VkAndroidSurfaceCreateInfoKHR surfaceInfo{};
    surfaceInfo.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    surfaceInfo.window = window;

    res = vkCreateAndroidSurfaceKHR(vkInstance_, &surfaceInfo, nullptr, &vkSurface_);
    if (res != VK_SUCCESS || vkSurface_ == VK_NULL_HANDLE) {
        lastError_ = "vkCreateAndroidSurfaceKHR gagal pada ANativeWindow.";
        LOGE("%s (VkResult=%d)", lastError_.c_str(), static_cast<int>(res));
        destroyVulkan();
        return false;
    }

    // 4. Verifikasi dukungan presentasi surface pada Mali-G52
    VkBool32 presentSupported = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(vkPhysicalDevice_, selectedQueueFamily, vkSurface_, &presentSupported);
    if (presentSupported != VK_TRUE) {
        lastError_ = "GPU tidak mendukung presentasi Vulkan ke surface layar Android.";
        LOGE("%s", lastError_.c_str());
        destroyVulkan();
        return false;
    }

    activeBackend_ = VideoBackend::VULKAN;
    lastError_.clear();
    LOGI("Driver Vulkan berhasil diinisialisasi.");
    return true;
}

bool VideoDriver::switchDriver(VideoBackend requested, ANativeWindow* window) {
    std::lock_guard<std::mutex> lock(driverMutex_);
    ANativeWindow* targetWindow = (window != nullptr) ? window : currentWindow_;

    if (requested == VideoBackend::VULKAN) {
        if (initVulkanSafe(targetWindow)) {
            return true;
        }
        // Anti Force-Close: Jika Vulkan gagal, wajib ikat kembali OpenGL ES 3.0!
        LOGW("Fallback otomatis ke OpenGL ES 3.0 agar game tidak keluar sendiri.");
        restoreOpenGLES3(targetWindow);
        return false;
    } else {
        destroyVulkan();
        return restoreOpenGLES3(targetWindow);
    }
}
