#include "S3ProgramStorage.h"

#include <esp_flash.h>
#include <algorithm>
#include <atomic>

#if !CONFIG_IDF_TARGET_ESP32S3
#error "The PROGRAM partition is specific to the 4 MiB ESP32-S3 fixture"
#endif

namespace tmp11x_cli {
namespace {
constexpr std::size_t base = 0x290000;
constexpr std::size_t length = 0x100000;
constexpr std::size_t stride = 256;
constexpr std::size_t slots = length / stride;
using Page = std::array<std::uint8_t, stride>;
using State = ProgramJournal::State;
std::atomic_flag claimed = ATOMIC_FLAG_INIT;

const esp_partition_t* findLog() {
  const esp_partition_t* log = nullptr;
  bool valid = true;
  auto it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
  for (; it; it = esp_partition_next(it)) {
    const auto* part = esp_partition_get(it);
    if (std::string_view(part->label) == "tmp11x_log") {
      if (log || !part->flash_chip || part->flash_chip != esp_flash_default_chip ||
          part->type != 0x40 || part->subtype != 0 || part->address != base ||
          part->size != length || part->erase_size != 4096 || part->encrypted || part->readonly) valid = false;
      log = part;
    } else if (part->flash_chip == esp_flash_default_chip && part->address < base + length &&
               std::uint64_t{part->address} + part->size > base) {
      valid = false;
    }
  }
  return valid ? log : nullptr;
}

bool load(const esp_partition_t* part, std::size_t slot, Page& page) {
  return slot < slots && esp_partition_read(part, slot * stride, page.data(), stride) == ESP_OK;
}

bool blank(const Page& page) {
  return std::all_of(page.begin(), page.end(), [](auto byte) { return byte == 0xff; });
}

bool sealed(const Page& page) {
  return std::all_of(page.begin() + ProgramBytes{}.size(), page.end(), [](auto byte) { return byte == 0; });
}

bool follows(const ProgramJournal::Envelope& before, const ProgramJournal::Envelope& after, std::size_t slot) {
  if (!slot) return after.state == State::CLEAN;
  switch (before.state) {
    case State::CLEAN: return after.state == State::DISPATCH && slots - slot >= 3;
    case State::DISPATCH:
      return after.state == State::CLEAN ||
             (after.state == State::PENDING && after.session == before.session &&
              after.token == before.token && after.firstPoll == before.firstPoll);
    case State::PENDING: return after.state == State::CLEAN;
    default: return false;
  }
}
}  // namespace

S3ProgramStorage::~S3ProgramStorage() {
  if (partition_) claimed.clear();
}

bool S3ProgramStorage::claim(std::string_view unit, TMP11x::Model model) {
  if (partition_ || ProgramJournal::initial(unit, model) == ProgramBytes{} || claimed.test_and_set()) return false;
  partition_ = findLog();
  if (!partition_) {
    claimed.clear();
    return false;
  }
  std::copy(unit.begin(), unit.end(), label_.begin());
  model_ = model;
  return true;
}

// Inspect the whole partition once. Even a single programmed bit beyond
// the owner's head may be the start of an interrupted newer dispatch.
bool S3ProgramStorage::scan(std::size_t latest) {
  Page page{};
  for (std::size_t i = 0; i < slots; ++i) {
    if (!load(partition_, i, page)) return false;
    if (i >= latest) {
      if (!blank(page)) return false;
      continue;
    }
    if (!sealed(page)) return false;
    std::copy_n(page.begin(), saved_.size(), saved_.begin());
    const auto record = ProgramJournal::inspect(saved_, label_.data(), model_, i + 1);
    if (!follows(head_, record, i)) return false;
    head_ = record;
  }
  generation_ = latest;
  return true;
}

bool S3ProgramStorage::current() const {
  Page page{};
  if (generation_ && (!load(partition_, generation_ - 1, page) || !sealed(page) ||
                      !std::equal(saved_.begin(), saved_.end(), page.begin()))) return false;
  return generation_ == slots || (load(partition_, generation_, page) && blank(page));
}

bool S3ProgramStorage::append(const ProgramBytes& next) {
  const auto record = ProgramJournal::inspect(next, label_.data(), model_, generation_ + 1);
  if (generation_ >= slots || !follows(head_, record, generation_) || !current()) return false;

  // Never erase or retry. Verify the entire body before committing by
  // programming the remaining bytes of this page from ff to 00.
  const auto offset = generation_ * stride;
  Page expected{}, observed{};
  expected.fill(0xff);
  std::copy(next.begin(), next.end(), expected.begin());
  if (esp_partition_write(partition_, offset, next.data(), next.size()) != ESP_OK ||
      !load(partition_, generation_, observed) || observed != expected) return false;
  std::fill(expected.begin() + next.size(), expected.end(), 0);
  if (esp_partition_write(partition_, offset + next.size(), expected.data() + next.size(),
                          stride - next.size()) != ESP_OK ||
      !load(partition_, generation_, observed) || observed != expected) return false;
  ++generation_;
  saved_ = next;
  head_ = record;
  return true;
}

bool S3ProgramStorage::provision(std::string_view unit, TMP11x::Model model, Enrollment evidence) {
  S3ProgramStorage first;
  return evidence == Enrollment::VERIFIED_CLEAN_FIRST_USE && first.claim(unit, model) &&
         first.scan(0) && first.append(ProgramJournal::initial(unit, model));
}

ProgramStorage S3ProgramStorage::open(std::string_view unit, TMP11x::Model model, std::uint64_t latest) {
  if (!latest || latest > slots || !claim(unit, model) || !scan(static_cast<std::size_t>(latest)) ||
      head_.state == State::DISPATCH) return {};
  live_ = true;
  return {label_.data(), this, read, replace};
}

std::size_t S3ProgramStorage::read(void* owner, ProgramBytes& out, std::uint64_t& generation) {
  auto& log = *static_cast<S3ProgramStorage*>(owner);
  log.live_ = log.live_ && log.current();
  if (!log.live_) return 0;
  out = log.saved_;
  generation = log.generation_;
  return out.size();
}

bool S3ProgramStorage::replace(void* owner, std::uint64_t previous, const ProgramBytes& next) {
  auto& log = *static_cast<S3ProgramStorage*>(owner);
  log.live_ = log.live_ && log.generation_ == previous && log.append(next);
  return log.live_;
}

}  // namespace tmp11x_cli
