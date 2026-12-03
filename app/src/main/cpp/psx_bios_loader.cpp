#include "psx_bios_loader.h"
#include <cstring>
#include <fstream>
#include <sys/stat.h>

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

namespace {

bool WriteBiosFileIfNeeded(const std::string& filePath, const uint8_t* data, size_t size) noexcept {
    struct stat st{};
    if (stat(filePath.c_str(), &st) == 0 && static_cast<size_t>(st.st_size) == size) {
        return true;
    }

    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        BIOS_LOGE("Gagal membuka tujuan BIOS: %s", filePath.c_str());
        return false;
    }
    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    out.flush();
    return out.good();
}

} // namespace

namespace psx::bios {

bool LoadEmbeddedBiosToBuffer(uint8_t* destBuffer, size_t destCapacity) noexcept {
    if (destBuffer == nullptr || destCapacity < kBiosSize) {
        BIOS_LOGE("LoadEmbeddedBiosToBuffer gagal: buffer tidak valid.");
        return false;
    }
    std::memcpy(destBuffer, PSX_EMBEDDED_BIOS, kBiosSize);
    return true;
}

const uint8_t* GetEmbeddedBiosData() noexcept {
    return PSX_EMBEDDED_BIOS;
}

bool EnsureEmbeddedBiosInstalledToDir(const std::string& systemDir) noexcept {
    if (systemDir.empty()) {
        BIOS_LOGE("EnsureEmbeddedBiosInstalledToDir gagal: systemDir kosong.");
        return false;
    }

    mkdir(systemDir.c_str(), 0755);

    const std::string lowerPath = systemDir + "/scph1001.bin";
    const std::string upperPath = systemDir + "/SCPH1001.BIN";

    const bool okLower = WriteBiosFileIfNeeded(lowerPath, PSX_EMBEDDED_BIOS, kBiosSize);
    const bool okUpper = WriteBiosFileIfNeeded(upperPath, PSX_EMBEDDED_BIOS, kBiosSize);

    if (okLower || okUpper) {
        BIOS_LOGI("BIOS tertanam SCPH1001.BIN siap di: %s", systemDir.c_str());
        return true;
    }
    return false;
}

} // namespace psx::bios
