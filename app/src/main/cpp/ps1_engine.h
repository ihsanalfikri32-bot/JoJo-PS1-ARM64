#pragma once
#include <cstdint>
#include <string>
#include <android/native_window.h>

std::string ps1_init(const std::string& romPath, const std::string& saveBaseDir);
void ps1_set_pad_mask(uint16_t mask);
void ps1_step_frame();
const uint32_t* ps1_get_framebuffer(int& outWidth, int& outHeight);
bool ps1_save_state(const std::string& statePath);
bool ps1_load_state(const std::string& statePath);
void ps1_flush_saves();
void ps1_shutdown();

// Video & Display Settings (Shared between Vulkan & OpenGL ES 3.0)
void video_set_config(int filterMode, bool crtScanline, int aspectMode);
int video_get_filter_mode();
bool video_get_crt_scanline();
int video_get_aspect_mode();

// OpenGL ES 3.0 Renderer
void gles3_init();
void gles3_resize(int width, int height);
void gles3_render_frame(const uint32_t* rgbaBuffer, int texWidth, int texHeight);
void gles3_shutdown();

// Vulkan 1.0/1.1 Renderer
bool vk_init(ANativeWindow* window);
void vk_resize(int width, int height);
void vk_render_frame(const uint32_t* rgbaBuffer, int texWidth, int texHeight);
void vk_shutdown();
