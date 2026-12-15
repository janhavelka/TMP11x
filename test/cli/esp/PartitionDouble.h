#pragma once

#include "esp_partition.h"
#include <array>

namespace partition_double {
inline esp_flash_t chip, foreign;
inline const esp_partition_t logPartition{&chip, 0x40, 0, 0x290000, 0x100000, 4096, "tmp11x_log", false, false};
inline const esp_partition_t app{&chip, 0, 0, 0x10000, 0x100000, 4096, "factory", false, false};
inline esp_partition_t table[]{app, logPartition};
inline std::array<std::uint8_t, 0x100000> flash;
inline std::size_t writes, failWrite, prefix, failReadAfter;
inline bool absent, corruptWrite;
}  // namespace partition_double

void resetS3Flash();
