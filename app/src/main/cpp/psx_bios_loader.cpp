#include "psx_bios_loader.h"
#include <cstring>

#if defined(__ANDROID__)
#include <android/log.h>
#define BIOS_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "PSX_BIOS", __VA_ARGS__)
#define BIOS_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "PSX_BIOS", __VA_ARGS__)
#else
#include <cstdio>
#define BIOS_LOGI(...) std::printf(__VA_ARGS__)
#define BIOS_LOGE(...) std::fprintf(stderr, __VA_ARGS__)
#endif

#if defined(__has_include)
#  if __has_include("bios_data.h")
#    include "bios_data.h"
#  endif
#endif

#ifndef PSX_HAS_EMBEDDED_BIOS
#error "File bios_data.h belum di-generate! Pastikan file SCPH1001.BIN (512 KB) berada di app/src/main/cpp/ lalu jalankan build GitHub Actions."
#endif

static_assert(PSX_EMBEDDED_BIOS_SIZE == psx::bios::kBiosSize,
              "Ukuran PSX_EMBEDDED_BIOS harus tepat 524288 bytes (512 KB).");

namespace psx::bios {

bool LoadEmbeddedBiosToBuffer(uint8_t* destBuffer, size_t destCapacity) noexcept {
    if (destBuffer == nullptr) {
        BIOS_LOGE("LoadEmbeddedBiosToBuffer gagal: destBuffer bernilai nullptr.");
        return false;
    }
    if (destCapacity < kBiosSize) {
        BIOS_LOGE("LoadEmbeddedBiosToBuffer gagal: kapasitas buffer (%zu) kurang dari %zu bytes.",
                  destCapacity, kBiosSize);
        return false;
    }

    std::memcpy(destBuffer, PSX_EMBEDDED_BIOS, kBiosSize);
    BIOS_LOGI("Embedded BIOS SCPH1001 berhasil dimuat ke RAM (%zu bytes).", kBiosSize);
    return true;
}

const uint8_t* GetEmbeddedBiosData() noexcept {
    return PSX_EMBEDDED_BIOS;
}

} // namespace psx::bios
