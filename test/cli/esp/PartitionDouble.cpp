#include "PartitionDouble.h"
#include "../Harness.h"

using namespace partition_double;

esp_flash_t* esp_flash_default_chip = &chip;

void resetS3Flash() {
  flash.fill(0xff);
  table[0] = app;
  table[1] = logPartition;
  writes = failWrite = prefix = 0;
  failReadAfter = SIZE_MAX;
  absent = corruptWrite = false;
}

esp_partition_iterator_t esp_partition_find(int type, int subtype, const char* label) {
  CHECK(type == 255 && subtype == 255 && !label);
  return absent ? nullptr : table;
}

esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t it) {
  return it == table ? table + 1 : nullptr;
}

const esp_partition_t* esp_partition_get(esp_partition_iterator_t it) { return it; }

int esp_partition_read(const esp_partition_t* part, std::size_t offset, void* data, std::size_t size) {
  CHECK(part == table + 1 && size == 256 && offset % 256 == 0 && offset <= flash.size() - size);
  if (writes == failReadAfter) return -1;
  std::copy_n(flash.data() + offset, size, static_cast<std::uint8_t*>(data));
  return ESP_OK;
}

int esp_partition_write(const esp_partition_t* part, std::size_t offset, const void* data, std::size_t size) {
  CHECK(part == table + 1 && offset <= flash.size() - size);
  CHECK((size == 208 && offset % 256 == 0) || (size == 48 && offset % 256 == 208));
  const bool fail = ++writes == failWrite;
  const auto count = fail ? prefix : size;
  CHECK(count <= size);
  for (std::size_t i = 0; i < count; ++i) {
    CHECK(flash[offset + i] == 0xff);
    flash[offset + i] = static_cast<const std::uint8_t*>(data)[i];
  }
  if (corruptWrite) flash[offset] ^= 1;
  return fail ? -1 : ESP_OK;
}
