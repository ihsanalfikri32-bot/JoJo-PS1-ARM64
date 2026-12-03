#pragma once

#include <cstdint>
#include <string>

namespace psx::render {

// Resolusi internal default PS1 (320x240)
constexpr int kDefaultFbWidth = 320;
constexpr int kDefaultFbHeight = 240;

// Bitmask tombol digital PlayStation 1 standar
enum PadButton : uint16_t {
    PAD_SELECT   = 1u << 0,
    PAD_L3       = 1u << 1,
    PAD_R3       = 1u << 2,
    PAD_START    = 1u << 3,
    PAD_UP       = 1u << 4,
    PAD_RIGHT    = 1u << 5,
    PAD_DOWN     = 1u << 6,
    PAD_LEFT     = 1u << 7,
    PAD_L2       = 1u << 8,
    PAD_R2       = 1u << 9,
    PAD_L1       = 1u << 10,
    PAD_R1       = 1u << 11,
    PAD_TRIANGLE = 1u << 12,
    PAD_CIRCLE   = 1u << 13,
    PAD_CROSS    = 1u << 14,
    PAD_SQUARE   = 1u << 15,
};

void OnSurfaceCreated() noexcept;
void OnSurfaceChanged(int surfaceWidth, int surfaceHeight) noexcept;
void RenderFrame(const uint8_t* biosRam,
                 bool biosReady,
                 const std::string& discTitle,
                 const std::string& discSerial,
                 uint64_t discBytes,
                 uint16_t padMask) noexcept;

// Mengembalikan pointer RGBA8888 (320x240) bila core C++ eksternal ingin menulis piksel langsung
uint32_t* GetFramebufferRGBA() noexcept;

} // namespace psx::render
