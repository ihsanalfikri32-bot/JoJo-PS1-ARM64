#pragma once

#include <cstddef>
#include <cstdint>

namespace psx::audio {

void InitAudio(int sampleRate) noexcept;
void ShutdownAudio() noexcept;
void ClearAudioBuffer() noexcept;
void SetAudioOptions(bool enabled, float volume0to1) noexcept;
void PushStereoFrames(const int16_t* stereoData, size_t frameCount) noexcept;

} // namespace psx::audio
