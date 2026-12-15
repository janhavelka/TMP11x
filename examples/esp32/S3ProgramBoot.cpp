#include "S3ProgramBoot.h"

#include "CliFrame.h"
#include "Tmp11xCli.h"
#include <cstdio>

namespace tmp11x_cli {

S3ProgramBoot::S3ProgramBoot(std::uint64_t nonce, std::string_view unit, TMP11x::Model model,
                             Enrollment enrollment)
    : model_(model), enrollment_(enrollment) {
  if (!nonce || ProgramJournal::initial(unit, model) == ProgramBytes{}) return;
  unit.copy(unit_, sizeof(unit_) - 1);
  const auto n = std::snprintf(frame_, sizeof(frame_), "B2 %llu %s %s 75 100000",
                               static_cast<unsigned long long>(nonce), unit_, modelName(model));
  if (n <= 0 || static_cast<std::size_t>(n) + 12 > sizeof(frame_)) {
    frame_[0] = 0;
    return;
  }
  bodySize_ = static_cast<std::size_t>(n);
  std::snprintf(frame_ + n, 12, " *%08x\n", static_cast<unsigned>(checksum({frame_, bodySize_})));
}

ProgramStorage S3ProgramBoot::accept(std::string_view line, std::uint64_t& session) {
  session = 0;
  const auto length = bodySize_;
  bodySize_ = 0;  // A second frame cannot repair the first one.
  if (!length || line.size() > 257 || line.size() < length + 12) return {};
  const auto body = line.substr(0, line.size() - 11);
  char trailer[12];
  std::snprintf(trailer, sizeof(trailer), " *%08x\n", static_cast<unsigned>(checksum(body)));
  if (line.substr(body.size()) != trailer || body[0] != 'A' ||
      body.substr(1, length - 1) != std::string_view(frame_ + 1, length - 1) || body[length] != ' ') return {};
  auto fields = body.substr(length + 1);
  auto take = [&]() {
    const auto word = fields.substr(0, fields.find(' '));
    fields.remove_prefix(word.size() + (word.size() < fields.size()));
    return word;
  };
  std::uint64_t fresh{}, generation{};
  if (!decimal(take(), fresh) || !fresh) return {};
  const auto action = take();
  if (!decimal(take(), generation) || !generation) return {};
  const bool clean = fields == "CLEAN";
  ProgramJournal::Envelope expected{};
  if (!clean && (take() != "PENDING" || !decimal(take(), expected.session) ||
                 !decimal(take(), expected.token) || !decimal(take(), expected.firstPoll) ||
                 !decimal(fields, expected.resultRequest) || fresh == expected.session)) return {};

  if (action == "provision") {
    if (!clean || generation != 1 || !S3ProgramStorage::provision(unit_, model_, enrollment_)) return {};
  } else if (action != "open" || enrollment_ != Enrollment::UNKNOWN) return {};
  auto storage = storage_.open(unit_, model_, generation);
  ProgramBytes bytes{};
  std::uint64_t actual{};
  if (!storage.read || storage.read(storage.context, bytes, actual) != bytes.size() || actual != generation) return {};
  const auto head = ProgramJournal::inspect(bytes, unit_, model_, generation);
  if (head.state != (clean ? ProgramJournal::State::CLEAN : ProgramJournal::State::PENDING) ||
      head.session != expected.session || head.token != expected.token || head.firstPoll != expected.firstPoll ||
      head.resultRequest != expected.resultRequest) return {};
  session = fresh;
  return storage;
}

}  // namespace tmp11x_cli
