#pragma once
#include <cstdint>
#include <string>

std::string ps1_init(const std::string& romPath, const std::string& saveBaseDir);
void ps1_set_pad_mask(uint16_t mask);
void ps1_step_frame();
const uint32_t* ps1_get_framebuffer(int& outWidth, int& outHeight);
bool ps1_save_state(const std::string& statePath);
bool ps1_load_state(const std::string& statePath);
void ps1_flush_saves();
void ps1_shutdown();

void gles3_init();
void gles3_resize(int width, int height);
void gles3_render_frame(const uint32_t* rgbaBuffer, int texWidth, int texHeight);
