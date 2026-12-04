#pragma once

#include <cstddef>
#include <cstdint>
#include "libretro_minimal.h"

namespace psx::render {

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
void SetVideoOptions(bool widescreenStretch, bool bilinearFilter) noexcept;
void SetPixelFormat(enum retro_pixel_format fmt) noexcept;
void ClearFrameBuffer() noexcept;

void SubmitCoreFrame(const void* data, unsigned width, unsigned height, size_t pitch) noexcept;
void DrawCurrentTexture() noexcept;

} // namespace psx::render
