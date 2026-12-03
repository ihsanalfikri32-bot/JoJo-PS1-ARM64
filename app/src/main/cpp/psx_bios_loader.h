#pragma once

#include <cstddef>
#include <cstdint>

namespace psx::bios {

constexpr size_t kBiosSize = 524288;

bool LoadEmbeddedBiosToBuffer(uint8_t* destBuffer, size_t destCapacity) noexcept;
const uint8_t* GetEmbeddedBiosData() noexcept;

constexpr size_t GetEmbeddedBiosSize() noexcept {
    return kBiosSize;
}

} // namespace psx::bios
