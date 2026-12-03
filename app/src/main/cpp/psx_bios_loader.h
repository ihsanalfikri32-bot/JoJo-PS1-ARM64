#pragma once

#include <cstddef>
#include <cstdint>

namespace psx::bios {

// Ukuran standar BIOS PlayStation 1 (512 KB)
constexpr size_t kBiosSize = 524288;

/**
 * Menyalin data BIOS yang tertanam di dalam binary (.so) ke buffer RAM BIOS emulator.
 * Aman dipanggil berkali-kali; melakukan pengecekan null dan kapasitas buffer.
 */
bool LoadEmbeddedBiosToBuffer(uint8_t* destBuffer, size_t destCapacity) noexcept;

/**
 * Mengembalikan pointer read-only langsung ke array BIOS di segmen .rodata (zero-copy).
 * Berguna jika core PS1 membaca memori BIOS secara langsung tanpa menyalin ulang.
 */
const uint8_t* GetEmbeddedBiosData() noexcept;

/**
 * Mengembalikan ukuran BIOS tertanam dalam byte (selalu 524288).
 */
constexpr size_t GetEmbeddedBiosSize() noexcept {
    return kBiosSize;
}

} // namespace psx::bios
