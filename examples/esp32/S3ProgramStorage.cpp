#include "S3ProgramStorage.h"
#include "CliFrame.h"
#include "Tmp11xCli.h"

#include <esp_flash.h>
#include <algorithm>
#include <atomic>
#include <cstdio>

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

struct Layout {
  const esp_partition_t *log{}, *unit{}, *first{};
};

Layout findLayout() {
  Layout result{};
  bool valid = esp_flash_default_chip != nullptr;
  auto it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
  for (; it; it = esp_partition_next(it)) {
    const auto* part = esp_partition_get(it);
    const auto check = [&](const esp_partition_t*& found, std::uint8_t subtype, unsigned offset,
                           unsigned size, bool readonly) {
      if (found || part->flash_chip != esp_flash_default_chip ||
          part->type != 0x40 || part->subtype != subtype || part->address != offset ||
          part->size != size || part->erase_size != 4096 || part->encrypted ||
          part->readonly != readonly) valid = false;
      found = part;
    };
    const std::string_view name(part->label);
    if (name == "tmp11x_log") check(result.log, 0, base, length, false);
    else if (name == "tmp11x_unit") check(result.unit, 1, base + length, 4096, true);
    else if (name == "tmp11x_first") check(result.first, 2, base + length + 4096, 4096, false);
    else if (part->flash_chip == esp_flash_default_chip && part->address < base + length + 8192 &&
               std::uint64_t{part->address} + part->size > base) {
      valid = false;
    }
  }
  return valid && result.log && result.unit && result.first ? result : Layout{};
}

bool load(const esp_partition_t* part, std::size_t slot, Page& page) {
  return slot < slots && esp_partition_read(part, slot * stride, page.data(), stride) == ESP_OK;
}

bool blank(const Page& page) {
  return std::all_of(page.begin(), page.end(), [](auto byte) { return byte == 0xff; });
}

// Owner-written, independent records. Neither a blank sector nor the first
// journal page identifies a unit. Check the entire sector, including padding.
bool matches(const Page& page, char tag, const S3ProgramStorage::Assignment& local) {
  char line[128];
  const int n = std::snprintf(line, sizeof(line), "%c1 %s %s 75 100000", tag, local.unit, modelName(local.model));
  if (n <= 0 || static_cast<std::size_t>(n) + 12 > sizeof(line)) return false;
  const auto hash = checksum({line, static_cast<std::size_t>(n)});
  if (std::snprintf(line + n, 12, " *%08x\n", static_cast<unsigned>(hash)) != 11) return false;
  Page expected;
  expected.fill(0xff);
  std::copy_n(line, n + 11, expected.begin());
  return page == expected;
}

S3ProgramStorage::Assignment readAssignment(const Layout& layout) {
  Page page{};
  if (!layout.unit || !load(layout.unit, 0, page)) return {};
  const std::string_view line(reinterpret_cast<const char*>(page.data()), page.size());
  const auto end = line.find(' ', 3);
  if (end == std::string_view::npos || end > 67) return {};
  const auto unit = line.substr(3, end - 3);
  const auto model = line.substr(end + 1, line.find(' ', end + 1) - end - 1);
  S3ProgramStorage::Assignment local{};
  for (unsigned i = 1; i < modelNames.size(); ++i) {
    if (model == modelNames[i]) local.model = static_cast<TMP11x::Model>(i);
  }
  if (ProgramJournal::initial(unit, local.model) == ProgramBytes{}) return {};
  unit.copy(local.unit, sizeof(local.unit) - 1);
  if (!matches(page, 'U', local) || !load(layout.first, 0, page) || !matches(page, 'P', local) ||
      !load(layout.first, 1, page)) return {};
  if (blank(page)) local.permission = S3ProgramStorage::Enrollment::VERIFIED_CLEAN_FIRST_USE;
  else if (page != Page{}) return {};  // Torn consumption cannot authorize either action.
  for (std::size_t i = 1; i < 4096 / stride; ++i) {
    if (!load(layout.unit, i, page) || !blank(page)) return {};
    if (i > 1 && (!load(layout.first, i, page) || !blank(page))) return {};
  }
  return local;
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

S3ProgramStorage::Assignment S3ProgramStorage::assignment() {
  return readAssignment(findLayout());
}

bool S3ProgramStorage::claim(std::string_view unit, TMP11x::Model model, Enrollment permission) {
  if (partition_ || ProgramJournal::initial(unit, model) == ProgramBytes{} || claimed.test_and_set()) return false;
  const auto layout = findLayout();
  const auto local = readAssignment(layout);
  if (unit != local.unit || model != local.model || permission != local.permission) {
    claimed.clear();
    return false;
  }
  partition_ = layout.log;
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
  if (evidence != Enrollment::VERIFIED_CLEAN_FIRST_USE || !first.claim(unit, model, evidence) ||
      !first.scan(0)) return false;
  // Spend local permission before writing generation one. Even a failed
  // append cannot make a blank log eligible for provisioning on the next boot.
  const auto layout = findLayout();
  Page spent{}, observed{};
  return layout.first && esp_partition_write(layout.first, stride, spent.data(), stride) == ESP_OK &&
         load(layout.first, 1, observed) && observed == spent &&
         first.append(ProgramJournal::initial(unit, model));
}

ProgramStorage S3ProgramStorage::open(std::string_view unit, TMP11x::Model model, std::uint64_t latest) {
  if (!latest || latest > slots || !claim(unit, model, Enrollment::UNKNOWN) || !scan(static_cast<std::size_t>(latest)) ||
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
