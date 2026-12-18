#include "Tmp11xCli.h"

#if TMP11X_CLI_DIRECT_PROGRAM

namespace tmp11x_cli {
namespace {
using State = ProgramJournal::State;
using ::TMP11x::Err;
using ::TMP11x::Model;
using ::TMP11x::ProgramPlan;
using ::TMP11x::errorName;

bool validUnit(std::string_view label) {
  if (label.empty() || label.size() > 64) return false;
  for (std::size_t i = 0; i < label.size(); ++i) {
    const auto c = label[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) continue;
    if (!i || (c != '_' && c != '.' && c != '-')) return false;
  }
  return true;
}

// One fixed layout in both directions. The last four bytes hold a checksum
// against accidental corruption. Only the owner can establish freshness.
struct Codec {
  ProgramBytes& bytes;
  bool reading;
  std::size_t pos{};
  bool valid{true};

  template<class T>
  void number(T& field) {
    if (pos + sizeof(T) > bytes.size() - 4) {
      valid = false;
      return;
    }
    std::uint64_t value = reading ? 0 : static_cast<std::uint64_t>(field);
    for (unsigned i = 0; i < sizeof(T); ++i) {
      auto& byte = bytes[pos++];
      if (reading) value |= std::uint64_t{byte} << (8 * i);
      else byte = static_cast<std::uint8_t>(value >> (8 * i));
    }
    if (reading) field = static_cast<T>(value);
  }

  void flag(bool& field) {
    std::uint8_t value = field;
    number(value);
    if (value > 1) valid = false;
    field = value != 0;
  }

  void tick(std::optional<std::uint32_t>& field) {
    bool present = field.has_value();
    auto value = field.value_or(0);
    flag(present);
    number(value);
    if (present) field = value;
    else if (value) valid = false;
  }

  void history(ProgramPlan& plan) {
    auto& original = plan.original;
    auto& id = original.identity;
    number(id.raw);
    flag(id.rawValid);
    number(id.group);
    number(id.revision);
    flag(id.revisionValid);
    flag(id.compatible);
    tick(original.identityAtMs);
    if (reading) {
      original.lock.emplace();
      plan.unlockStatus.emplace();
    }
    number(original.lock->raw);
    tick(original.lock->observedAtMs);
    number(original.wordCount);
    for (auto& word : original.words) {
      number(word.pointer);
      number(word.raw);
      tick(word.observedAtMs);
    }
    for (auto& word : plan.words) number(word);
    number(plan.selected);
    number(plan.skipped);
    number(plan.issued);
    number(plan.ambiguous);
    number(plan.completed);
    number(plan.failed);
    flag(plan.awaitingReload);
    flag(plan.powerCycleRequired);
    tick(plan.lastPossibleWriteMs);
    auto& status = *plan.unlockStatus;
    number(status.code);
    auto detail = static_cast<std::uint32_t>(status.detail);
    number(detail);
    if (reading) {
      status.detail = detail <= INT32_MAX ? static_cast<std::int32_t>(detail)
                                         : -1 - static_cast<std::int32_t>(UINT32_MAX - detail);
      status.msg = errorName(status.code);
    }
    if (original.wordCount > original.words.size() ||
        (!status.ok() && (status.code < Err::I2C_ERROR || status.code >= Err::I2C_NOT_STARTED))) valid = false;
  }

  bool record(std::string_view unit, Model model, std::uint64_t generation, State& state,
              std::uint64_t& session, std::uint32_t& token, std::uint32_t& poll,
              std::uint32_t& result, ProgramPlan& plan) {
    if (!validUnit(unit) || model < Model::TMP116 || model > Model::TMP119 || !generation) return false;
    std::uint32_t version = 0x01313150;  // P11, format 1
    number(version);
    auto sequence = generation;
    number(sequence);
    auto& id = plan.original.identity;
    number(id.model);
    number(id.i2cAddress);
    for (std::size_t i = 0; i < 64; ++i) {
      const auto expected = i < unit.size() ? static_cast<std::uint8_t>(unit[i]) : std::uint8_t{};
      auto byte = expected;
      number(byte);
      if (byte != expected) return false;
    }
    if (version != 0x01313150 || sequence != generation || id.model != model || id.i2cAddress != 75) return false;
    number(state);
    if (state == State::DISPATCH || state == State::PENDING) {
      number(session);
      number(token);
      number(poll);
      if (!session || !token || !poll) return false;
      if (state == State::PENDING) {
        number(result);
        if (result <= poll) return false;
        history(plan);
      }
    } else if (state != State::CLEAN) return false;
    if (!valid) return false;
    std::uint32_t hash = 2166136261u;
    for (std::size_t i = 0; i < bytes.size() - 4; ++i) {
      if (i >= pos && bytes[i]) return false;
      hash = (hash ^ bytes[i]) * 16777619u;
    }
    for (unsigned i = 0; i < 4; ++i) {
      auto& byte = bytes[bytes.size() - 4 + i];
      const auto expected = static_cast<std::uint8_t>(hash >> (8 * i));
      if (reading && byte != expected) return false;
      byte = expected;
    }
    return true;
  }
};

bool encode(ProgramBytes& bytes, std::string_view unit, Model model, std::uint64_t generation,
            State state, std::uint64_t session = 0, std::uint32_t token = 0, std::uint32_t poll = 0,
            std::uint32_t result = 0, const ProgramPlan* pending = nullptr) {
  ProgramPlan plan{};
  if (pending) {
    if (!pending->original.lock || pending->original.failedPointer || !pending->unlockStatus) return false;
    plan = *pending;
  } else {
    plan.original.identity.model = model;
    plan.original.identity.i2cAddress = 75;
  }
  return Codec{bytes, false}.record(unit, model, generation, state, session, token, poll, result, plan);
}
}  // namespace

ProgramBytes ProgramJournal::initial(std::string_view unit, TMP11x::Model model) {
  ProgramBytes bytes{};
  if (!encode(bytes, unit, model, 1, State::CLEAN)) return {};
  return bytes;
}

ProgramJournal::Envelope ProgramJournal::inspect(ProgramBytes bytes, std::string_view unit, TMP11x::Model model,
                                                 std::uint64_t generation) {
  Envelope record{};
  TMP11x::ProgramPlan plan{};
  if (!Codec{bytes, true}.record(unit, model, generation, record.state, record.session,
                                 record.token, record.firstPoll, record.resultRequest, plan)) return {};
  return record;
}

ProgramJournal::State ProgramJournal::open(ProgramStorage storage, TMP11x::Model model, std::uint64_t session,
                                           TMP11x::ProgramPlan& plan, std::uint32_t& resultRequest) {
  storage_ = storage;
  model_ = model;
  session_ = session;
  saved_ = {};
  generation_ = 0;
  token_ = firstPoll_ = 0;
  state_ = State::UNKNOWN;
  plan = {};
  resultRequest = 0;
  std::uint64_t previous{};
  State state{};
  if (!session || !storage.read || !storage.replace ||
      storage.read(storage.context, saved_, generation_) != saved_.size() ||
      !Codec{saved_, true}.record(storage.unit, model, generation_, state, previous, token_, firstPoll_,
                                 resultRequest, plan) || previous == session) {
    plan = {};
    resultRequest = 0;
    return State::UNKNOWN;
  }
  if (state != State::PENDING) plan = {};
  // Only a live owner can continue a dispatch. A reboot cannot replay a poll.
  if (state != State::DISPATCH) state_ = state;
  return state;
}

bool ProgramJournal::current() const {
  ProgramBytes bytes{};
  std::uint64_t generation{};
  return state_ != State::UNKNOWN && storage_.read(storage_.context, bytes, generation) == bytes.size() &&
         generation == generation_ && bytes == saved_;
}

bool ProgramJournal::commit(State next, std::uint32_t request, const TMP11x::ProgramPlan* plan) {
  ProgramBytes bytes{};
  if (generation_ == UINT64_MAX || !current() ||
      !encode(bytes, storage_.unit, model_, generation_ + 1, next, session_, token_, firstPoll_, request, plan) ||
      !storage_.replace(storage_.context, generation_, bytes)) return false;
  ++generation_;
  saved_ = bytes;
  state_ = next;
  return current();
}

bool ProgramJournal::confirm(std::uint32_t token, std::uint32_t request) {
  if (state_ == State::DISPATCH) return token == token_ && request > firstPoll_ && current();
  // Keep generation space for the marker, the retrieved plan and a verified release.
  if (state_ != State::CLEAN || generation_ > UINT64_MAX - 3) return false;
  token_ = token;
  firstPoll_ = request;
  return commit(State::DISPATCH);
}

bool ProgramJournal::retrieved(std::uint32_t token, std::uint32_t request, const TMP11x::ProgramPlan& plan) {
  const bool pending = plan.unlockStatus && !plan.unlockStatus->is(TMP11x::Err::I2C_NOT_STARTED);
  if (state_ == State::CLEAN) return !pending && current();  // Cancelled before the first poll.
  if (state_ != State::DISPATCH || token != token_) return false;
  return pending ? commit(State::PENDING, request, &plan) : commit(State::CLEAN);
}

bool ProgramJournal::verified() {
  return state_ == State::PENDING && commit(State::CLEAN);
}
}  // namespace tmp11x_cli
#endif
