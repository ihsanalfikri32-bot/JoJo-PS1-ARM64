#include "psx_audio.h"
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <vector>

#define ALOG_TAG "PSX_AAUDIO"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, ALOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, ALOG_TAG, __VA_ARGS__)

namespace {

constexpr size_t kRingCapacitySamples = 32768;
std::vector<int16_t> g_ringBuffer(kRingCapacitySamples, 0);
std::atomic<size_t> g_writePos{0};
std::atomic<size_t> g_readPos{0};

std::atomic<bool> g_audioEnabled{true};
std::atomic<float> g_audioVolume{1.0f};
AAudioStream* g_stream = nullptr;
int g_currentSampleRate = 0;

aaudio_data_callback_result_t AudioDataCallback(
        AAudioStream* /* stream */,
        void* /* userData */,
        void* audioData,
        int32_t numFrames) {
    auto* out = static_cast<int16_t*>(audioData);
    const size_t neededSamples = static_cast<size_t>(numFrames) * 2;

    const bool enabled = g_audioEnabled.load(std::memory_order_relaxed);
    const float vol = g_audioVolume.load(std::memory_order_relaxed);

    size_t r = g_readPos.load(std::memory_order_relaxed);
    const size_t w = g_writePos.load(std::memory_order_acquire);

    for (size_t i = 0; i < neededSamples; ++i) {
        if (r != w) {
            int16_t sample = g_ringBuffer[r];
            r = (r + 1) % kRingCapacitySamples;
            if (!enabled || vol <= 0.001f) {
                out[i] = 0;
            } else {
                const float scaled = static_cast<float>(sample) * vol;
                out[i] = static_cast<int16_t>(std::clamp(scaled, -32768.0f, 32767.0f));
            }
        } else {
            out[i] = 0;
        }
    }

    g_readPos.store(r, std::memory_order_release);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

} // namespace

namespace psx::audio {

void InitAudio(int sampleRate) noexcept {
    if (sampleRate <= 0) sampleRate = 44100;
    if (g_stream != nullptr && g_currentSampleRate == sampleRate) {
        return;
    }

    ShutdownAudio();

    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || builder == nullptr) {
        ALOGE("Gagal membuat AAudioStreamBuilder.");
        return;
    }

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setSampleRate(builder, sampleRate);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(builder, AudioDataCallback, nullptr);

    AAudioStream* stream = nullptr;
    const aaudio_result_t openRes = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);

    if (openRes != AAUDIO_OK || stream == nullptr) {
        ALOGE("Gagal membuka AAudioStream (err=%d).", static_cast<int>(openRes));
        return;
    }

    if (AAudioStream_requestStart(stream) != AAUDIO_OK) {
        ALOGE("Gagal memulai AAudioStream.");
        AAudioStream_close(stream);
        return;
    }

    g_stream = stream;
    g_currentSampleRate = sampleRate;
    ALOGI("AAudio PS1 aktif pada %d Hz stereo.", sampleRate);
}

void ShutdownAudio() noexcept {
    if (g_stream != nullptr) {
        AAudioStream_requestStop(g_stream);
        AAudioStream_close(g_stream);
        g_stream = nullptr;
        g_currentSampleRate = 0;
    }
    ClearAudioBuffer();
}

void ClearAudioBuffer() noexcept {
    g_readPos.store(0, std::memory_order_relaxed);
    g_writePos.store(0, std::memory_order_relaxed);
}

void SetAudioOptions(bool enabled, float volume0to1) noexcept {
    g_audioEnabled.store(enabled, std::memory_order_relaxed);
    g_audioVolume.store(std::clamp(volume0to1, 0.0f, 1.0f), std::memory_order_relaxed);
}

void PushStereoFrames(const int16_t* stereoData, size_t frameCount) noexcept {
    if (stereoData == nullptr || frameCount == 0) return;

    const size_t totalSamples = frameCount * 2;
    size_t w = g_writePos.load(std::memory_order_relaxed);
    const size_t r = g_readPos.load(std::memory_order_acquire);

    for (size_t i = 0; i < totalSamples; ++i) {
        const size_t nextW = (w + 1) % kRingCapacitySamples;
        if (nextW == r) {
            break;
        }
        g_ringBuffer[w] = stereoData[i];
        w = nextW;
    }
    g_writePos.store(w, std::memory_order_release);
}

} // namespace psx::audio
