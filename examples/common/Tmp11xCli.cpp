#include "Tmp11xCli.h"
#include "CliFrame.h"

#include <TMP11x/Version.h>
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>

namespace tmp11x_cli {
namespace {
using Word = std::string_view;
constexpr std::size_t chunk = 64;

bool safeValue(const char* value, std::size_t limit) {
  if (!value || !*value) return false;
  for (std::size_t i = 0; i <= limit; ++i) {
    const unsigned char c = value[i];
    if (!c) return true;
    if (c <= ' ' || c > '~' || c == '=' || c == '*') return false;
  }
  return false;
}

bool inRange(Word word, std::int64_t low, std::int64_t high) {
  std::int64_t value{};
  return decimal(word, value) && value >= low && value <= high;
}

// Each command shape has a fixed arity. Uppercase terms are validated domains.
bool argument(Word term, Word word) {
  if (term == "MODEL") {
    return std::find(modelNames.begin() + 1, modelNames.end(), word) != modelNames.end();
  }
  if (term == "ADDR") return inRange(word, 72, 75) || word == "0x48" || word == "0x49" ||
                             word == "0x4A" || word == "0x4B";
  if (term == "MODE") return word == "continuous" || word == "shutdown";
  if (term == "CYCLE") return inRange(word, 0, 7);
  if (term == "AVG") return word == "1" || word == "8" || word == "32" || word == "64";
  if (term == "COUNT") return inRange(word, -32768, 32767);
#if TMP11X_CLI_HAS_SEGMENT || TMP11X_CLI_PROGRAM_RESET
  if (term == "PARTICIPANTS") return word == participants;
#endif
#if TMP11X_CLI_SEGMENT || TMP11X_CLI_ARA
  if (term == "CAPACITY") return inRange(word, 1, alertCapacity);
#endif
#if TMP11X_CLI_SCRATCH
  if (term == "SHADOW") return inRange(word, 1, 4);
  if (term == "RAW") return inRange(word, 0, UINT16_MAX);
#endif
#if TMP11X_CLI_PROGRAM
  if (term == "MASK") return inRange(word, 0, 15);
  if (term == "DATA") return word == "keep" || inRange(word, 0, UINT16_MAX);
  if (term == "LOSS") return word == "preserve" || word == "acknowledge-traceability-loss";
#if TMP11X_CLI_PROGRAM_FIXTURE
  if (term == "HISTORY") return word == "complete" || word == "unknown";
#endif
#endif
  if (term == "FIELDS") return inRange(word, 1, 15);
  if (term == "OFFSET") return word == "unmanaged" || inRange(word, -32768, 32767);
  if (term == "ALERT") return word == "alert" || word == "therm";
  if (term == "POL") return word == "low" || word == "high";
  if (term == "PIN") return word == "threshold" || word == "ready";
  if (term == "MS") return inRange(word, 1, INT32_MAX);
  if (term == "US") return inRange(word, 1, INT32_MAX);
  if (term == "PAGE") return inRange(word, 0, 65535);
  if (term == "N") return inRange(word, 1, 65535);
  if (term == "TOKEN" || term == "ID") return inRange(word, 1, UINT32_MAX);
  if (term == "BIT") return word == "0" || word == "1";
  if (term == "JOB") return word == "init" || word == "recover" || word == "read" ||
                            word == "tryfresh" || word == "oneshot";
  return term == word;
}

struct Route {
  const char* name;
  Word arguments;
  bool observation;
  Protocol since = Protocol::V1;
#if TMP11X_CLI_PROGRAM
  bool finish = false;
#endif
};
constexpr Route routes[] = {
    {"help", "", true}, {"version", "", true}, {"model", "", true}, {"addr", "", true},
    {"caps", "", true}, {"health", "", true}, {"settings", "", true}, {"jobs", "", true},
    {"bus", "", true}, {"latest", "", true}, {"xfer", "", true}, {"read", "", true},
    {"read", "--fresh", true}, {"identity", "", true}, {"config", "", true},
    {"status", "", true}, {"dump", "", true}, {"eeprom", "", true}, {"discover", "", true},
    {"unique-id", "", true, Protocol::V2},
    {"wait-hint", "", true, Protocol::V2}, {"take-events", "", true, Protocol::V2},
    {"probe", "", true, Protocol::V2}, {"verify", "", true, Protocol::V2},
    {"read-limits", "", true, Protocol::V2}, {"read-offset", "", true, Protocol::V2},
    {"forget-pointer", "", false, Protocol::V2},
#if TMP11X_CLI_SEGMENT || TMP11X_CLI_BROADCAST
    {"general-call-reset", "PARTICIPANTS exclusive confirm-general-call-reset", false, Protocol::V2},
#endif
#if TMP11X_CLI_SEGMENT || TMP11X_CLI_ARA
    {"alert-response", "PARTICIPANTS CAPACITY exclusive confirm-alert-response", false, Protocol::V2},
#endif
#if TMP11X_CLI_SCRATCH
    {"scratch-write", "SHADOW RAW acknowledge-traceability-loss", false, Protocol::V2},
#endif
#if TMP11X_CLI_PROGRAM
    {"job", "start program MS MASK MODE CYCLE AVG COUNT COUNT ALERT POL PIN OFFSET "
            "DATA DATA DATA DATA confirm-nonvolatile LOSS", false, Protocol::V2},
    {"job", "program-step TOKEN confirm-nonvolatile", false, Protocol::V2},
    {"program-idle", "TOKEN same-target exclusive sole-alias", false, Protocol::V2, true},
#if TMP11X_CLI_PROGRAM_FIXTURE
    {"fixture-restart", "TOKEN ID same-target exclusive sole-alias HISTORY", false, Protocol::V2, true},
    {"fixture-power-cycle", "TOKEN confirm-power-cycle", false, Protocol::V2, true},
#endif
#if TMP11X_CLI_PROGRAM_RESET
    {"program-reset", "TOKEN ID PARTICIPANTS same-target exclusive sole-alias confirm-general-call-reset",
     false, Protocol::V2, true},
    {"program-reload", "TOKEN ID witnessed-general-call same-target stable-power exclusive no-writes",
     false, Protocol::V2, true},
#else
    {"program-reload", "TOKEN ID witnessed-power-cycle same-target stable-power exclusive no-writes", false, Protocol::V2, true},
#endif
#endif
    {"read-retained", "", true, Protocol::V2},
    {"trigger-only", "", false, Protocol::V2},
    {"reset-unverified", "", false, Protocol::V2},
    {"power-on-image", "witnessed-reload same-target stable-power exclusive no-writes", false, Protocol::V2},
    {"compare-defaults", "ID FIELDS MODE CYCLE AVG COUNT COUNT ALERT POL PIN OFFSET", false, Protocol::V2},
    {"adopt", "MODE CYCLE AVG COUNT COUNT ALERT POL PIN OFFSET", false, Protocol::V2},
    {"job", "start adopt MS MODE CYCLE AVG COUNT COUNT ALERT POL PIN OFFSET", false, Protocol::V2},
    {"bind", "MODEL ADDR", false}, {"unbind", "", false}, {"end", "", false},
    {"begin", "", false}, {"invalidate", "", false}, {"mode", "MODE", false},
    {"cycle", "CYCLE", false}, {"avg", "AVG", false}, {"limits", "COUNT COUNT", false},
    {"alert", "ALERT POL PIN", false}, {"offset", "OFFSET", false},
    {"shutdown", "", false}, {"oneshot", "MS", false}, {"recover", "", false},
    {"reset", "", false}, {"job", "start JOB MS", false},
    {"job", "start configure MS MODE CYCLE AVG COUNT COUNT ALERT POL PIN OFFSET", false},
    {"job", "step", false}, {"job", "cancel", false}, {"job", "result TOKEN", false},
    {"job", "auto", false}, {"job", "auto BIT", false},
    {"watch", "N MS", false}, {"watch", "N MS --oneshot MS", false}, {"stop", "", false},
    {"trace-ready", "N US US", false}, {"trace-page", "ID PAGE", false}, {"trace-release", "ID", false}
};

Word takeWord(Word& tail) {
  const auto space = tail.find(' ');
  const auto value = tail.substr(0, space);
  if (space == Word::npos) tail = {};
  else tail.remove_prefix(space + 1);
  return value;
}

bool matches(Word syntax, const Word* words, std::size_t count) {
  for (std::size_t i = 0; i < count; ++i) {
    if (syntax.empty() || !argument(takeWord(syntax), words[i])) return false;
  }
  return syntax.empty();
}

void helpCommands(Fields& fields, Protocol since, [[maybe_unused]] bool finish = false) {
  char names[640]{};
  std::size_t used = 0;
  for (const auto& route : routes) {
    if (route.since != since) continue;
#if TMP11X_CLI_PROGRAM
    if (finish != route.finish) continue;
#endif
    const auto start = used;
    const int n = std::snprintf(names + used, sizeof(names) - used, "%s%s%s%s",
        used ? "," : "", route.name, route.arguments.empty() ? "" : ":",
        route.arguments.empty() ? "" : route.arguments.data());
    if (n < 0 || static_cast<std::size_t>(n) >= sizeof(names) - used) {
      fields.add("commands", nullptr);
      return;
    }
    used += static_cast<std::size_t>(n);
    std::replace(names + start, names + used, ' ', ':');
  }
  fields.add("commands", names);
}

void help(Reply& reply, Protocol protocol) {
  // The original list and job selectors already fill the terminal buffer.
  if (protocol == Protocol::V2) helpCommands(reply.addRow(), Protocol::V2);
#if TMP11X_CLI_PROGRAM
  if (protocol == Protocol::V2) helpCommands(reply.addRow(), Protocol::V2, true);
#endif
  helpCommands(reply.terminal, Protocol::V1);
  reply.terminal.add("job_kinds", "init,configure,recover,read,tryfresh,oneshot");
}

}  // namespace

void Fields::reset(char* buffer, std::size_t capacity) {
  data_ = buffer;
  capacity_ = capacity;
  used_ = 0;
  valid_ = true;
  data_[0] = '\0';
}

void Fields::add(const char* key, const char* value) {
  if (!valid_) return;
  if (!safeValue(key, 40) || !safeValue(value, capacity_)) {
    valid_ = false;
    return;
  }
  const int count = std::snprintf(data_ + used_, capacity_ - used_, " %s=%s", key, value);
  if (count < 0 || static_cast<std::size_t>(count) >= capacity_ - used_) valid_ = false;
  else used_ += static_cast<std::size_t>(count);
}

void Fields::number(const char* key, std::int64_t value) {
  char text[24];
  std::snprintf(text, sizeof(text), "%lld", static_cast<long long>(value));
  add(key, text);
}

void Reply::reset() {
  count_ = 0;
  overflow_ = false;
  operation_ = false;
  status = TMP11x::Status::Ok();
  terminal.reset(terminalData_, sizeof(terminalData_));
}

Fields& Reply::addRow() {
  if (count_ == maxRows) {
    overflow_ = true;
    return terminal;  // The processor rejects this reply in full before transmission.
  }
  auto& fields = rows_[count_];
  if (count_ == 0) fields.reset(firstRow_, sizeof(firstRow_));
  else fields.reset(rowData_[count_ - 1], sizeof(rowData_[0]));
  ++count_;
  return fields;
}

Fields& Reply::addOperation() {
  operation_ = true;
  return addRow();
}

bool Reply::valid() const {
  if (overflow_ || !terminal.valid_) return false;
  for (std::size_t i = 0; i < count_; ++i) {
    if (!rows_[i].valid_) return false;
  }
  return true;
}

Cli::Cli(TMP11x::TMP11x& device, Platform platform) : device_(device), platform_(platform) {
  reply_.reset();
  metadata();
#if TMP11X_CLI_PROGRAM_FIXTURE
  if (const auto* saved = platform_.restart; saved && saved->request) {
    // The supervisor bound a fresh owner. Do not recover any live proof, job
    // token or permission to broadcast from the preceding clock epoch.
    automatic_ = false;
    TMP11x::ProgramPlan history{};
    if (saved->history == TMP11x::ProgramHistory::SAME_UNIT_COMPLETE) {
      history = saved->plan;
      history.unlockStatus = TMP11x::Status{saved->unlockCode, saved->unlockDetail,
                                            TMP11x::errorName(saved->unlockCode)};
    }
    const auto status = device_.restoreProgrammingSession(saved->history, history);
    if (status.ok()) {
      finishToken_ = saved->request;
      programTarget_ = history.original.identity;
    }
    reply_.terminal.add("restore_status", TMP11x::errorName(status.code));
    reply_.terminal.number("restart_req", saved->request);
    reply_.terminal.number("result_req", saved->resultRequest);
    reply_.terminal.flag("eeprom_unsafe", device_.getSettingsSnapshot().eepromUnsafe);
  }
#elif TMP11X_CLI_DIRECT_PROGRAM
  const auto* binding = platform_.discoveryBinding;
  programBlocked_ = platform_.protocol != Protocol::V2 || platform_.bindMask != 8 || platform_.discoverMask != 8 ||
                    platform_.busHz != 100000 || !binding || binding->i2cAddress != 0x4B ||
                    !binding->i2cSessionWrite || binding->i2cScratchWrite || binding->i2cReceive ||
#if TMP11X_CLI_PROGRAM_RESET
                    !binding->i2cGeneralCall || !platform_.counters ||
#else
                    binding->i2cGeneralCall ||
#endif
                    !device_.isBound() || device_.identityInfo().i2cAddress != 0x4B ||
                    device_.identityInfo().model != binding->model;
  TMP11x::ProgramPlan plan{};
  std::uint32_t resultRequest{};
  const auto boot = journal_.open(platform_.programStorage, device_.identityInfo().model,
                                  platform_.session, plan, resultRequest);
  if (boot != ProgramJournal::State::CLEAN) {
    // Unknown history must reach the driver even if the owner lost the
    // correlation. The previous clock epoch supplies no live idle proof.
    automatic_ = false;
    const auto status = boot == ProgramJournal::State::PENDING
        ? device_.restoreProgrammingSession(TMP11x::ProgramHistory::SAME_UNIT_COMPLETE, plan)
        : device_.restoreProgrammingSession(TMP11x::ProgramHistory::UNKNOWN, {});
    if (status.ok()) {
      finishToken_ = resultRequest;
      programTarget_ = plan.original.identity;
    } else programBlocked_ = true;
    reply_.terminal.add("restore_status", TMP11x::errorName(status.code));
    reply_.terminal.number("result_req", resultRequest);
    reply_.terminal.flag("eeprom_unsafe", device_.getSettingsSnapshot().eepromUnsafe);
  }
  if (programBlocked_) automatic_ = false;
  reply_.terminal.flag("program_blocked", programBlocked_);
  if (!programBlocked_) {
    char unit[65]{};
    platform_.programStorage.unit.copy(unit, sizeof(unit) - 1);
    reply_.terminal.add("physical_unit", unit);
    programLogFields();
  }
#endif
  responseIdentity_ = device_.identityInfo();
  prepareRecord("session", reply_.terminal);
}

void Cli::metadata() {
  auto& fields = reply_.terminal;
  fields.number("protocol", static_cast<unsigned>(platform_.protocol));
  fields.add("library", TMP11x::version());
  fields.add("firmware", safeValue(platform_.firmware, 96) ? platform_.firmware : "null");
  fields.add("build", safeValue(platform_.build, 96) ? platform_.build : "null");
  fields.add("target", safeValue(platform_.target, 64) ? platform_.target : "null");
  fields.number("last_req", lastRequest_);
}

void Cli::inputLost() { discard_ = "rx_loss"; }

std::size_t Cli::feed(const std::uint8_t* bytes, std::size_t size) {
  if (!bytes || pending()) return 0;
  const auto limit = std::min(size, chunk);
  for (std::size_t i = 0; i < limit; ++i) {
    const auto c = bytes[i];
    if (c == '\r' || c == '\n') {
      if (discard_) frameError(discard_);
      else if (length_) completeLine();
      discard_ = nullptr;
      length_ = 0;
      if (pending()) return i + 1;
    } else if (!discard_) {
      if (c < 32 || c > 126) discard_ = "invalid_byte";
      else if (length_ == sizeof(line_) - 1) discard_ = "line_too_long";
      else line_[length_++] = static_cast<char>(c);
    }
  }
  return limit;
}

void Cli::endInput() {
  if (!pending() && (discard_ || length_)) {
    frameError(discard_ ? discard_ : "unterminated");
    discard_ = nullptr;
    length_ = 0;
  }
}

void Cli::frameError(const char* reason) {
#if TMP11X_CLI_PROGRAM_RESET
  resetRequest_ = 0;
#endif
#if TMP11X_CLI_DIRECT_PROGRAM
  programPreimage_ = false;
  idleRequest_ = 0;
#endif
#if TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA
  segmentIdentity_ = false;
#endif
  command_ = "null";
  request_ = 0;
  moreRecords_ = false;
  nextRow_ = 0;
  reply_.reset();
  reply_.terminal.add("reason", reason);
  responseIdentity_ = device_.identityInfo();
  prepareRecord("error", reply_.terminal);
}

void Cli::completeLine() {
  Word body{line_, length_};
  if (body.size() < 11 || body.substr(body.size() - 10, 2) != " *") {
    frameError("envelope");
    return;
  }
  const auto digest = body.substr(body.size() - 8);
  body.remove_suffix(10);
  char expected[9];
  std::snprintf(expected, sizeof(expected), "%08x", static_cast<unsigned>(checksum(body)));
  if (digest != expected) {
    frameError("checksum");
    return;
  }

  Word words[24];
  std::size_t count = 0;
  if (body.empty() || body.back() == ' ') {
    frameError("envelope");
    return;
  }
  while (!body.empty()) {
    if (count == std::size(words) || (words[count++] = takeWord(body)).empty()) {
      frameError("envelope");
      return;
    }
  }
  std::uint64_t session{};
  std::uint32_t id{};
  const bool matchingProtocol = (platform_.protocol == Protocol::V1 && words[0] == "Q1") ||
                                (platform_.protocol == Protocol::V2 && words[0] == "Q2");
  if (count < 4 || !matchingProtocol || !decimal(words[1], session) ||
      !decimal(words[2], id) || !id) {
    frameError("envelope");
    return;
  }
  const bool bootstrap = session == 0 && words[3] == "version" && count == 4;
#if TMP11X_CLI_DIRECT_PROGRAM
  if (bootstrap) {
    programPreimage_ = false;
    idleRequest_ = 0;
  }
#endif
#if TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA
  if (bootstrap) segmentIdentity_ = false;
#endif
  if (!bootstrap && (!session || session != platform_.session)) {
    frameError("session");
    return;
  }
  if (!bootstrap && id <= lastRequest_) {
    frameError("request_order");
    return;
  }
  if (!bootstrap) lastRequest_ = id;
  request_ = id;
  nextRow_ = 0;
  command_ = "null";
  const bool hadTrace = trace_.token != 0;
  reply_.reset();
  reply_.status = TMP11x::Status::Error(TMP11x::Err::INVALID_PARAM, "Unknown command or invalid arguments");
  for (const auto& route : routes) {
    if (route.since > platform_.protocol || words[3] != route.name) continue;
    command_ = route.name;
    if (!matches(route.arguments, words + 4, count - 4)) continue;
    const Word name = route.name;
    reply_.status = TMP11x::Status::Ok();
    if (name == "version") metadata();
    else if (name == "help") help(reply_, platform_.protocol);
    else if (route.observation) {
      const bool live = name == "read" || name == "read-retained" || name == "identity" ||
                        name == "config" || name == "status" || name == "dump" || name == "eeprom" ||
                        name == "unique-id" || name == "discover" || name == "probe" || name == "verify" ||
                        name == "read-limits" || name == "read-offset" || name == "take-events";
#if TMP11X_CLI_DIRECT_PROGRAM
      if (live) {
        programPreimage_ = false;
        idleRequest_ = 0;
      }
      if (live && programBlocked_) {
        reply_.status = TMP11x::Status::Error(TMP11x::Err::EEPROM_UNSAFE, "Unresolved PROGRAM boot");
        break;
      }
#endif
#if TMP11X_CLI_PROGRAM
      // Discovery can create a temporary reader after unbind. It would not
      // carry this owner's programming lockout.
      if (name == "discover" && finishToken_) {
        reply_.status = TMP11x::Status::Error(TMP11x::Err::EEPROM_UNSAFE, "Pending PROGRAM session");
        break;
      }
#endif
      if (live && (watch_.remaining || trace_.token)) {
        reply_.status = TMP11x::Status::Error(TMP11x::Err::BUSY, "Device is owned");
      } else {
        observe(device_, platform_, command_, name == "read" && count == 5, reply_);
        if (name == "caps" && platform_.protocol == Protocol::V2 && reply_.status.ok()) {
          const auto binding = currentBinding();
          reply_.terminal.flag("retained_temp", device_.isBound() && binding.i2cReceive &&
              binding.receiveScope != TMP11x::ReceiveScope::ALERT_RESPONSE_ONLY);
#if TMP11X_CLI_SEGMENT
          const auto* segment = platform_.segment;
          reply_.terminal.flag("general_call_reset", segment && segment->transport.i2cGeneralCall);
          reply_.terminal.flag("alert_response", segment && segment->transport.i2cReceive);
#elif TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA
          reply_.terminal.flag("general_call_reset", TMP11X_CLI_BROADCAST && device_.isBound() && binding.i2cGeneralCall);
          reply_.terminal.flag("alert_response", TMP11X_CLI_ARA && device_.isBound() && binding.i2cReceive &&
              binding.receiveScope == TMP11x::ReceiveScope::ALERT_RESPONSE_ONLY);
#endif
#if TMP11X_CLI_SCRATCH
          reply_.terminal.flag("scratch_write", device_.isBound() && binding.i2cScratchWrite);
#elif TMP11X_CLI_PROGRAM_FIXTURE
          reply_.terminal.flag("scratch_write", false);  // Preserve the host runner's v2 capability record.
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE
          reply_.terminal.flag("program", device_.isBound() && binding.i2cSessionWrite);
#elif TMP11X_CLI_DIRECT_PROGRAM
          reply_.terminal.flag("program", !programBlocked_ && device_.isBound() && binding.i2cSessionWrite);
#if TMP11X_CLI_PROGRAM_RESET
          reply_.terminal.flag("program_reset", !programBlocked_ && device_.isBound() && binding.i2cGeneralCall);
#endif
#endif
        }
      }
#if TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA
      if (live) segmentIdentity_ = name == "identity" && reply_.status.ok() && reply_.valid();
#endif
    } else {
#if TMP11X_CLI_DIRECT_PROGRAM
#if !TMP11X_CLI_PROGRAM_RESET
      if (name != "program-reload") idleRequest_ = 0;
#endif
      // A storage fault cancels a live job. Allow only its bus-silent result
      // retrieval so a failed checkpoint cannot hide the original evidence.
      const bool take = programToken_.issuer && name == "job" && words[4] == "result";
      reply_.status = programBlocked_ && !take
          ? TMP11x::Status::Error(TMP11x::Err::EEPROM_UNSAFE, "Unresolved PROGRAM history")
          : operate(name, words + 4, count - 4);
      programPreimage_ = name == "power-on-image" && reply_.status.ok() && reply_.valid();
#else
      reply_.status = operate(name, words + 4, count - 4);
#endif
#if TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA
      segmentIdentity_ = false;
#endif
      if (!reply_.status.ok() && !reply_.status.inProgress()) {
        char reason[96]{};
        std::snprintf(reason, sizeof(reason), "%s", reply_.status.msg ? reply_.status.msg : "unknown");
        for (char& byte : reason) {
          if (byte == ' ' || byte == '=' || byte == '*') byte = '_';
        }
        reply_.terminal.add("reason", reason);
      }
    }
    break;
  }
  if (!reply_.valid()) {
    // The command has executed. Preserve its correlation and fail closed.
    reply_.reset();
    reply_.status = TMP11x::Status::Error(TMP11x::Err::WORK_LIMIT, "Output fields exceed bound");
    reply_.terminal.add("reason", "output_loss");
  }
#if TMP11X_CLI_PROGRAM_RESET
  // Only passive counter snapshots may separate the three finish requests.
  if (!reply_.status.ok() || words[3] != "xfer") {
    if (!reply_.status.ok() || words[3] != "program-idle") idleRequest_ = 0;
    if (!reply_.status.ok() || words[3] != "program-reset") resetRequest_ = 0;
  }
#endif
  responseIdentity_ = device_.identityInfo();
  nextRecord();
  // Commit a new trace when its admission record is ready. Formatting
  // can consume much of slot zero. Transmission still shares the deadline.
  if (!hadTrace && trace_.token) trace_.origin = platform_.nowUs(platform_.user);
}

void Cli::nextRecord() {
  moreRecords_ = nextRow_ < reply_.count_;
  if (moreRecords_) {
    prepareRecord(reply_.operation_ && nextRow_ == 0 ? "operation" : "row", reply_.rows_[nextRow_]);
    ++nextRow_;
  } else {
    prepareRecord("end", reply_.terminal);
  }
}

void Cli::prepareRecord(const char* type, const Fields& fields) {
  const auto& identity = responseIdentity_;
  char addr[8] = "null", id[8] = "null";
  if (identity.model != TMP11x::Model::UNSELECTED) std::snprintf(addr, sizeof(addr), "%u", unsigned(identity.i2cAddress));
  if (identity.rawValid) std::snprintf(id, sizeof(id), "%u", unsigned(identity.raw));
  char status[96]{};
  if (std::strcmp(type, "end") == 0) {
    std::snprintf(status, sizeof(status), " status=%s detail=%ld rows=%u",
        TMP11x::errorName(reply_.status.code), static_cast<long>(reply_.status.detail),
        static_cast<unsigned>(reply_.count_));
  }
  // The largest header, bounded fields and 11-byte trailer fit in one record.
  static_assert(700 + 300 + 11 < sizeof(output_), "reply exceeds record budget");
  const int n = std::snprintf(output_, sizeof(output_) - 11,
      "R%u session=%llu seq=%llu req=%lu cmd=%s type=%s index=%u model=%s addr=%s id=%s%s%s",
      static_cast<unsigned>(platform_.protocol),
      static_cast<unsigned long long>(platform_.session), static_cast<unsigned long long>(++sequence_),
      static_cast<unsigned long>(request_), command_, type, static_cast<unsigned>(nextRow_),
      modelName(identity.model), addr, id, status, fields.data_);
  if (n < 0 || static_cast<std::size_t>(n) >= sizeof(output_) - 11) {
    frameError("output_loss");
    return;
  }
  std::snprintf(output_ + n, 12, " *%08x\n", static_cast<unsigned>(checksum({output_, static_cast<std::size_t>(n)})));
  sent_ = 0;
  size_ = static_cast<std::size_t>(n) + 11;
}

std::size_t Cli::drain(void* user, std::size_t (*write)(void*, const std::uint8_t*, std::size_t)) {
  if (!pending() || !write) return 0;
  const auto grant = std::min(chunk, size_ - sent_);
  const auto count = write(user, reinterpret_cast<const std::uint8_t*>(output_ + sent_), grant);
  if (count > grant) {
    frameError("invalid_write_count");
    return 0;
  }
  sent_ += count;
  if (!pending() && moreRecords_) nextRecord();
  return count;
}

}  // namespace tmp11x_cli
