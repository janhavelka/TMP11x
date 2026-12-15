#pragma once

#include "esp_flash.h"
#include <cstddef>
#include <cstdint>

// Only the subset used by the S3 log. There is deliberately no erase API.
constexpr int ESP_OK = 0;
constexpr int ESP_PARTITION_TYPE_ANY = 255;
constexpr int ESP_PARTITION_SUBTYPE_ANY = 255;
struct esp_partition_t {
  esp_flash_t* flash_chip;
  int type, subtype;
  std::uint32_t address, size, erase_size;
  const char* label;
  bool encrypted, readonly;
};
using esp_partition_iterator_t = const esp_partition_t*;
esp_partition_iterator_t esp_partition_find(int type, int subtype, const char* label);
esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t it);
const esp_partition_t* esp_partition_get(esp_partition_iterator_t it);
int esp_partition_read(const esp_partition_t*, std::size_t offset, void* data, std::size_t size);
int esp_partition_write(const esp_partition_t*, std::size_t offset, const void* data, std::size_t size);
