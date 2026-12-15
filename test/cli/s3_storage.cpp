#include "Harness.h"
#include "S3ProgramStorage.h"

namespace {
using namespace tmp11x_cli;
using State = ProgramJournal::State;
constexpr auto model = TMP11x::Model::TMP117;
constexpr auto firstUse = S3ProgramStorage::Enrollment::VERIFIED_CLEAN_FIRST_USE;
constexpr auto unit = cli_test::ProgramMedium::unit;
esp_flash_t chip, foreign;
const esp_partition_t logPartition{&chip, 0x40, 0, 0x290000, 0x100000, 4096, "tmp11x_log", false, false};
const esp_partition_t app{&chip, 0, 0, 0x10000, 0x100000, 4096, "factory", false, false};
esp_partition_t table[]{app, logPartition};
std::array<std::uint8_t, 0x100000> flash;
std::size_t writes, failWrite, prefix, failReadAfter;
bool absent, corruptWrite;
}  // namespace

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

namespace {
bool opens(std::uint64_t generation, std::string_view label = unit, TMP11x::Model selected = model) {
  S3ProgramStorage owner;
  return owner.open(label, selected, generation).read != nullptr;
}

void enrollment() {
  for (int fault = 0; fault < 12; ++fault) {
    resetS3Flash();
    auto& p = table[1];
    switch (fault) {
      case 0: absent = true; break;
      case 1: p.type = 1; break;
      case 2: p.subtype = 1; break;
      case 3: p.flash_chip = &foreign; break;
      case 4: p.address += 4096; break;
      case 5: p.size -= 4096; break;
      case 6: p.label = "nvs"; break;
      case 7: p.encrypted = true; break;
      case 8: p.readonly = true; break;
      case 9: p.erase_size = 512; break;
      case 10: table[0] = p; break;
      case 11: table[0].size = p.address - app.address + 1; break;
    }
    CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && !writes);
  }
  resetS3Flash();
  CHECK(!opens(1) && !opens(0) && !opens(UINT64_MAX));
  CHECK(!S3ProgramStorage::provision(unit, model, S3ProgramStorage::Enrollment::UNKNOWN));
  CHECK(!S3ProgramStorage::provision(".bad", model, firstUse));
  CHECK(!S3ProgramStorage::provision(unit, static_cast<TMP11x::Model>(0), firstUse));
  failReadAfter = 0;
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
  failReadAfter = SIZE_MAX;
  flash.back() = 0xfe;
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && !writes);
  flash.back() = 0xff;
  CHECK(S3ProgramStorage::provision(unit, model, firstUse) && writes == 2);
  CHECK(!opens(2) && !opens(1, "other") && !opens(1, unit, TMP11x::Model::TMP117M));
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
  flash.back() = 0xfe;
  CHECK(!opens(1));
  flash.back() = 0xff;
  S3ProgramStorage owner;
  std::string label(unit);
  auto storage = owner.open(label, model, 1);
  label[0] = 'X';
  CHECK(storage.unit == unit && !opens(1) && !owner.open(unit, model, 1).read);
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
  ProgramBytes out{};
  std::uint64_t latest{};
  CHECK(storage.read(storage.context, out, latest) == 208 && latest == 1);
  CHECK(out == ProgramJournal::initial(unit, model));
  cli_test::ProgramMedium other;
  other.bytes = out;
  other.generation = 1;
  ProgramJournal journal;
  TMP11x::ProgramPlan plan{};
  std::uint32_t result{};
  CHECK(journal.open(other.storage(), model, 37, plan, result) == State::CLEAN && journal.confirm(1, 4));
  CHECK(!storage.replace(storage.context, 0, other.bytes) && writes == 2);
  CHECK(storage.read(storage.context, out, latest) == 0);
}

void start(ProgramJournal& journal, S3ProgramStorage& owner) {
  TMP11x::ProgramPlan plan{};
  std::uint32_t result{};
  CHECK(journal.open(owner.open(unit, model, 1), model, 37, plan, result) == State::CLEAN);
}

void cuts() {
  // Every prefix of either SDK write, including a complete write with a lost ACK.
  for (std::size_t length = 0; length <= 256; ++length) {
    resetS3Flash();
    failWrite = length <= 208 ? 1 : 2;
    prefix = length <= 208 ? length : length - 208;
    CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
    CHECK(writes == failWrite && opens(1) == (length == 256));
    if (length) CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    {
      S3ProgramStorage owner;
      ProgramJournal journal;
      start(journal, owner);
      failWrite = length <= 208 ? 3 : 4;
      prefix = length <= 208 ? length : length - 208;
      CHECK(!journal.confirm(1, 4) && !journal.current() && writes == failWrite);
    }
    CHECK(opens(1) == (length == 0));
    CHECK(!opens(2) && !S3ProgramStorage::provision(unit, model, firstUse));
  }
  for (int fault = 0; fault < 6; ++fault) {
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    S3ProgramStorage owner;
    ProgramJournal journal;
    start(journal, owner);
    if (fault == 0) flash[255] = 0xff;
    if (fault == 1) flash[20] ^= 1;
    if (fault == 2) flash[511] = 0;
    if (fault == 3) corruptWrite = true;
    if (fault >= 4) failReadAfter = fault - 1;
    CHECK(!journal.confirm(1, 4) && !journal.current());
    CHECK(writes == (fault < 3 ? 2u : fault == 5 ? 4u : 3u));
  }
}

void correlation(const TMP11x::ProgramPlan& plan) {
  for (int changed = 0; changed < 3; ++changed) {
    // Same physical unit, model, plan and generation, different dispatch.
    cli_test::ProgramMedium other;
    other.bytes = ProgramJournal::initial(unit, model);
    other.generation = 1;
    ProgramJournal previous;
    TMP11x::ProgramPlan unused{};
    std::uint32_t result{};
    CHECK(previous.open(other.storage(), model, changed == 0 ? 99 : 37, unused, result) == State::CLEAN);
    const unsigned token = changed == 1 ? 2 : 1;
    CHECK(previous.confirm(token, changed == 2 ? 5 : 4));
    CHECK(previous.retrieved(token, 35, plan));
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    {
      S3ProgramStorage owner;
      auto storage = owner.open(unit, model, 1);
      ProgramJournal journal;
      CHECK(journal.open(storage, model, 37, unused, result) == State::CLEAN && journal.confirm(1, 4));
      CHECK(!storage.replace(storage.context, 2, other.bytes) && writes == 4);
    }
    std::copy(other.bytes.begin(), other.bytes.end(), flash.begin() + 512);
    std::fill(flash.begin() + 720, flash.begin() + 768, 0);
    CHECK(!opens(3));
  }
}

void terminalCuts(const TMP11x::ProgramPlan& plan) {
  for (bool release : {false, true}) {
    for (std::size_t length = 0; length <= 256; ++length) {
      resetS3Flash();
      CHECK(S3ProgramStorage::provision(unit, model, firstUse));
      {
        S3ProgramStorage owner;
        ProgramJournal journal;
        start(journal, owner);
        CHECK(journal.confirm(1, 4));
        if (release) CHECK(journal.retrieved(1, 35, plan));
        failWrite = writes + (length <= 208 ? 1 : 2);
        prefix = length <= 208 ? length : length - 208;
        CHECK(!(release ? journal.verified() : journal.retrieved(1, 35, plan)));
        CHECK(!journal.current() && writes == failWrite);
      }
      CHECK(!opens(1) && !opens(2));
      CHECK(opens(3) == (length == (release ? 0u : 256u)));
      CHECK(opens(4) == (release && length == 256));
      CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
    }
  }
}

void capacity(const TMP11x::ProgramPlan& plan) {
  const auto fill = [&](bool pending) {
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    S3ProgramStorage owner;
    ProgramJournal journal;
    start(journal, owner);
    // A cancelled poll with no unlock takes two pages. Leave three pages.
    for (unsigned i = 0; i < 2046; ++i) {
      CHECK(journal.confirm(i + 1, 2 * i + 1));
      CHECK(journal.retrieved(i + 1, 2 * i + 2, {}));
    }
    CHECK(journal.confirm(2047, 4093));
    if (pending) {
      CHECK(journal.retrieved(2047, 4094, plan) && journal.verified());
    } else {
      CHECK(journal.retrieved(2047, 4094, {}));
    }
    CHECK(!journal.confirm(2048, 4095) && writes == (pending ? 8192u : 8190u));
  };
  fill(true);
  CHECK(opens(4096) && !opens(4095));
  fill(false);
  CHECK(opens(4095) && !opens(4096));
  flash[256] ^= 1;
  CHECK(!opens(4095));  // Even an earlier damaged dispatch breaks the sequence.
  flash.fill(0xff);
  CHECK(!opens(4095) && !opens(1) && writes == 8190);
}
}  // namespace

void checkS3Storage(const TMP11x::ProgramPlan& plan) {
  enrollment();
  cuts();
  correlation(plan);
  terminalCuts(plan);
  capacity(plan);
}
