#pragma once

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>
#include <android/native_window.h>
#include <mutex>
#include <string>

enum class VideoBackend {
    OPENGL_ES3 = 0,
    VULKAN = 1
};

class VideoDriver {
public:
    VideoDriver();
    ~VideoDriver();

    // Konfigurasi awal EGL dari surface OpenGL ES utama
    void attachEGLContext(EGLDisplay display, EGLSurface surface, EGLContext context);

    // Dipanggil oleh libretro core saat RETRO_ENVIRONMENT_SET_HW_RENDER
    void setCoreVulkanSupport(bool supported);

    // Lifecycle ANativeWindow agar tidak terjadi dangling pointer / crash saat minimize
    void onSurfaceCreated(ANativeWindow* window);
    void onSurfaceDestroyed();

    // Berpindah driver secara aman dengan auto-fallback ke OpenGL ES 3.0 jika Vulkan gagal
    bool switchDriver(VideoBackend requested, ANativeWindow* window);

    VideoBackend getActiveBackend() const;
    std::string getLastErrorMessage() const;

    // Bersihkan seluruh resource Vulkan secara menyeluruh (anti memory leak)
    void destroyVulkan();

private:
    bool initVulkanSafe(ANativeWindow* window);
    bool restoreOpenGLES3(ANativeWindow* window);

    mutable std::mutex driverMutex_;
    VideoBackend activeBackend_ = VideoBackend::OPENGL_ES3;
    bool coreSupportsVulkan_ = false;
    std::string lastError_;

    // Handle OpenGL ES / EGL yang disimpan untuk pemulihan cepat
    EGLDisplay eglDisplay_ = EGL_NO_DISPLAY;
    EGLSurface eglSurface_ = EGL_NO_SURFACE;
    EGLContext eglContext_ = EGL_NO_CONTEXT;
    ANativeWindow* currentWindow_ = nullptr;

    // Handle Vulkan yang dikelola lifecycle-nya secara eksplisit
    VkInstance vkInstance_ = VK_NULL_HANDLE;
    VkPhysicalDevice vkPhysicalDevice_ = VK_NULL_HANDLE;
    VkSurfaceKHR vkSurface_ = VK_NULL_HANDLE;
};
