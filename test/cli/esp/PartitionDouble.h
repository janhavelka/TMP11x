#pragma once

#include "esp_partition.h"
#include <TMP11x/Config.h>
#include <array>
#include <string_view>

namespace partition_double {
inline esp_flash_t chip, foreign;
inline const esp_partition_t logPartition{&chip, 0x40, 0, 0x290000, 0x100000, 4096, "tmp11x_log", false, false};
inline const esp_partition_t app{&chip, 0, 0, 0x10000, 0x100000, 4096, "factory", false, false};
inline const esp_partition_t unitPartition{&chip, 0x40, 1, 0x390000, 4096, 4096, "tmp11x_unit", false, true};
inline const esp_partition_t firstPartition{&chip, 0x40, 2, 0x391000, 4096, 4096, "tmp11x_first", false, false};
inline esp_partition_t table[]{app, logPartition, unitPartition, firstPartition};
inline std::array<std::uint8_t, 4096> assignment, permit;
inline std::size_t permitWrites, permitCut;
inline bool failPermitReadback;
inline std::array<std::uint8_t, 0x100000> flash;
inline std::size_t writes, failWrite, prefix, failReadAfter;
inline bool absent, corruptWrite;
}  // namespace partition_double

void resetS3Flash(std::string_view label = "native-unit.1", TMP11x::Model model = TMP11x::Model::TMP117);
