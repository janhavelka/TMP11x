#include "PartitionDouble.h"
#include "../Harness.h"

using namespace partition_double;

esp_flash_t* esp_flash_default_chip = &chip;

void resetS3Flash(std::string_view label, TMP11x::Model model) {
  flash.fill(0xff);
  table[0] = app;
  table[1] = logPartition;
  table[2] = unitPartition;
  table[3] = firstPartition;
  permitWrites = 0;
  permitCut = SIZE_MAX;
  failPermitReadback = false;
  for (auto* sector : {&assignment, &permit}) {
    sector->fill(0xff);
    const auto body = (sector == &assignment ? "U1 " : "P1 ") + std::string(label) + " " +
                      tmp11x_cli::modelName(model) + " 75 100000";
    const auto frame = body + " *" + cli_test::checksum(body) + "\n";
    CHECK(frame.size() <= 256);
    std::copy(frame.begin(), frame.end(), sector->begin());
  }
  writes = failWrite = prefix = 0;
  failReadAfter = SIZE_MAX;
  absent = corruptWrite = false;
}

esp_partition_iterator_t esp_partition_find(int type, int subtype, const char* label) {
  CHECK(type == 255 && subtype == 255 && !label);
  return absent ? nullptr : table;
}

esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t it) {
  return it == table + 3 ? nullptr : it + 1;
}

const esp_partition_t* esp_partition_get(esp_partition_iterator_t it) { return it; }

int esp_partition_read(const esp_partition_t* part, std::size_t offset, void* data, std::size_t size) {
  CHECK(size == 256 && offset % 256 == 0);
  if (part == table + 2 || part == table + 3) {
    if (failPermitReadback && permitWrites) return -1;
    const auto& sector = part == table + 2 ? assignment : permit;
    CHECK(offset <= sector.size() - size);
    std::copy_n(sector.data() + offset, size, static_cast<std::uint8_t*>(data));
    return ESP_OK;
  }
  CHECK(part == table + 1 && offset <= flash.size() - size);
  if (writes == failReadAfter) return -1;
  std::copy_n(flash.data() + offset, size, static_cast<std::uint8_t*>(data));
  return ESP_OK;
}

int esp_partition_write(const esp_partition_t* part, std::size_t offset, const void* data, std::size_t size) {
  if (part == table + 3) {
    CHECK(offset == 256 && size == 256 && !part->readonly && !writes);
    ++permitWrites;
    for (std::size_t i = 0; i < std::min(size, permitCut); ++i) {
      CHECK(permit[offset + i] == 0xff && static_cast<const std::uint8_t*>(data)[i] == 0);
      permit[offset + i] = 0;
    }
    return permitCut == SIZE_MAX ? ESP_OK : -1;
  }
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
