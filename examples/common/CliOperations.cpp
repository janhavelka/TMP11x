#include "Tmp11xCli.h"

#include <TMP11x/CommandTable.h>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <iterator>

namespace tmp11x_cli {
namespace {
using namespace ::TMP11x;
using Word = std::string_view;

constexpr auto busy = Status::Error(Err::BUSY, "Device is owned");
constexpr auto missingBoard = Status::Error(Err::INVALID_CONFIG, "Missing board binding");

// The shared route grammar checks each selector, numeric range and arity before dispatch.
template<class T>
T number(Word arg) {
  T value{};
  std::from_chars(arg.data(), arg.data() + arg.size(), value);
  return value;
}

Mode mode(Word value) { return value == "shutdown" ? Mode::SHUTDOWN : Mode::CONTINUOUS; }
Averaging averaging(Word value) {
  if (value == "1") return Averaging::SAMPLES_1;
  if (value == "8") return Averaging::SAMPLES_8;
  if (value == "32") return Averaging::SAMPLES_32;
  return Averaging::SAMPLES_64;
}

Limits limits(const Word* args) { return {number<std::int16_t>(args[0]), number<std::int16_t>(args[1])}; }
AlertMode alertMode(Word arg) { return arg == "therm" ? AlertMode::THERM : AlertMode::ALERT; }
Polarity polarity(Word arg) { return arg == "high" ? Polarity::ACTIVE_HIGH : Polarity::ACTIVE_LOW; }
PinFunction pin(Word arg) { return arg == "ready" ? PinFunction::DATA_READY : PinFunction::THRESHOLD; }

SensorSettings profile(const Word* args) {
  SensorSettings settings{};
  settings.mode = mode(args[0]);
  settings.cycle = static_cast<Cycle>(number<unsigned>(args[1]));
  settings.averaging = averaging(args[2]);
  settings.limits = limits(args + 3);
  settings.alertMode = alertMode(args[5]);
  settings.polarity = polarity(args[6]);
  settings.pinFunction = pin(args[7]);
  if (args[8] != "unmanaged") settings.managedOffsetCounts = number<std::int16_t>(args[8]);
  return settings;
}

void adoptionFields(Fields& fields, const AdoptionEvidence& evidence) {
  const auto word = [&](const char* name, const char* at, const std::optional<LimitObservation>& value) {
    if (value) fields.number(name, value->raw);
    else fields.add(name, "null");
    if (value && value->observedAtMs) fields.number(at, *value->observedAtMs);
    else fields.add(at, "null");
  };
  if (evidence.config) fields.number("config_raw", evidence.config->raw);
  else fields.add("config_raw", "null");
  if (evidence.config && evidence.config->timestampValid) fields.number("config_at", evidence.config->observedAtMs);
  else fields.add("config_at", "null");
  word("high_raw", "high_at", evidence.high);
  word("low_raw", "low_at", evidence.low);
  word("offset_raw", "offset_at", evidence.offset);
  if (evidence.failedPointer) fields.number("failed_ptr", *evidence.failedPointer);
  else fields.add("failed_ptr", "null");
  fields.number("observed_flags", evidence.observedFlags);
  fields.flag("possible_loss", evidence.possibleLoss);
  fields.flag("live_match", evidence.liveMatch);
  fields.flag("defaults_match", evidence.comparedDefaultsMatch);
}

void operationFields(Fields& fields, const OperationResult& result) {
  fields.number("token", result.token.serial);
  fields.add("kind", jobName(result.kind));
  fields.add("read_kind", result.readKind ? readName(*result.readKind) : "null");
  fields.add("op_status", errorName(result.status.code));
  fields.number("op_detail", result.status.detail);
  fields.flag("write_possible", result.writePossible);
  fields.number("callbacks", result.callbackCount);
  fields.add("last_physical_status", result.lastPhysicalStatus ? errorName(result.lastPhysicalStatus->code) : "null");
  if (result.lastPhysicalStatus) fields.number("last_detail", result.lastPhysicalStatus->detail);
  if (result.writeRefusal) {
    fields.number("write_refused_detail", result.writeRefusal->detail);
    fields.number("target_attempts", result.targetAttemptCount());
  }
  fields.number("cleared", result.readClearMask);
  fields.number("possible_cleared", result.possibleReadClearMask);
  fields.number("observed_flags", result.observedFlags);
  if (result.readKind == ReadKind::CONTINUOUS_FRESH) fields.flag("ready_at_admission", result.readyAtAdmission);
  if (result.lastRead) {
    const auto& word = *result.lastRead;
    fields.number("last_ptr", word.pointer);
    fields.number("last_raw", word.raw);
    if (word.observedAtMs) fields.number("last_at", *word.observedAtMs);
    else fields.add("last_at", "null");
    fields.number("last_cleared", word.readClearMask);
    fields.add("last_trust", trustName(word.trust));
    fields.number("last_generation", word.profileGeneration);
    fields.flag("last_startup_proven", word.startupReady);
  } else {
    fields.add("last_raw", "null");
  }
  fields.flag("valid", result.sample.has_value());
  if (result.sample) sampleFields(fields, *result.sample);
}

#if TMP11X_CLI_SEGMENT || TMP11X_CLI_ARA
const char* stopName(AlertScanStop stop) {
  switch (stop) {
    case AlertScanStop::ADDRESS_NACK: return "ADDRESS_NACK";
    case AlertScanStop::REPEATED_ADDRESS: return "REPEATED_ADDRESS";
    case AlertScanStop::WORK_LIMIT: return "WORK_LIMIT";
    case AlertScanStop::DEADLINE: return "DEADLINE";
    case AlertScanStop::INDETERMINATE: return "INDETERMINATE";
    case AlertScanStop::REFUSED: return "REFUSED";
  }
  return "UNKNOWN";
}
#endif

}  // namespace

#if TMP11X_CLI_HAS_SEGMENT
Status Cli::runSegment([[maybe_unused]] bool reset, [[maybe_unused]] const Word* args) {
#if TMP11X_CLI_SEGMENT
  const auto* segment = platform_.segment;
  if (!segment) return Status::Error(Err::UNSUPPORTED, "No exclusive segment");
  auto& transport = segment->transport;
  ::TMP11x::TMP11x* list[] = {&device_, segment->alias, segment->peer};
  // Match every slot of the literal 72,72,73 request to the owner's bindings.
  // The driver then checks ownership and programming hazards on all three.
  for (unsigned i = 0; i < std::size(list); ++i) {
    if (!list[i] || !list[i]->isBound()) return Status::Error(Err::NOT_BOUND, "Missing participant");
    const auto target = list[i]->identityInfo();
    if ((i == 1 && list[i] == &device_) || target.i2cAddress != (i == 2 ? 0x49 : 0x48) ||
        target.model != transport.model || (target.rawValid && !target.compatible)) {
      return Status::Error(Err::IDENTITY_MISMATCH, "Changed segment participant");
    }
  }
#else
  // Direct S3 profiles own exactly one instance. A rebind must establish
  // compatibility again. No implicit identity read inside a segment command.
  if (!device_.isBound()) return Status::Error(Err::NOT_BOUND, "Missing participant");
  if (!platform_.discoveryBinding || platform_.bindMask != 8 || platform_.discoverMask != 8 ||
      platform_.discoveryBinding->i2cAddress != 0x4B) return missingBoard;
  const auto& transport = *platform_.discoveryBinding;
  const auto target = device_.identityInfo();
  if (!segmentIdentity_ || target.i2cAddress != 0x4B || !target.rawValid || !target.compatible)
    return Status::Error(Err::IDENTITY_MISMATCH, "Need compatible segment participant");
  ::TMP11x::TMP11x* list[] = {&device_};
#endif
  auto& end = reply_.terminal;
  end.add("participants", participants);
  const auto transfer = [&](const std::optional<Status>& result) {
    end.add("transfer_status", result ? errorName(result->code) : "null");
    if (result) end.number("transfer_detail", result->detail);
    else end.add("transfer_detail", "null");
  };
#if TMP11X_CLI_SEGMENT || TMP11X_CLI_BROADCAST
  if (TMP11X_CLI_BROADCAST || reset) {
    const auto result = generalCallReset(transport, list, std::size(list));
    transfer(result.transferStatus);
    end.flag("attempted", result.attempted());
    end.flag("aggregate_ack", result.aggregateAck());
    return result.status;
  }
#endif
#if TMP11X_CLI_SEGMENT || TMP11X_CLI_ARA
  AlertResponse responses[alertCapacity]{};
  const auto capacity = number<std::size_t>(args[1]);
  const auto scan = scanAlertResponses(transport, list, std::size(list), responses, capacity);
  for (std::size_t i = 0; i < scan.responseCount; ++i) {
    const auto& item = responses[i];
    auto& row = reply_.addRow();
    row.number("raw", item.raw);
    row.number("responder", item.address());
    row.flag("high", item.high());
    row.flag("listed", item.listed);
    row.flag("transfer_ok", item.transferOk);
    row.add("pin_effect", item.pinEffect == AlertPinEffect::MAY_DEASSERT ? "MAY_DEASSERT" :
                          item.pinEffect == AlertPinEffect::THERM_HELD ? "THERM_HELD" : "UNSPECIFIED");
  }
  end.number("capacity", capacity);
  end.number("callbacks", scan.callbackCount);
  end.add("stop", stopName(scan.stop));
  end.number("last_received", scan.lastReceived);
  transfer(scan.lastTransferStatus);
  return scan.status;
#endif
}
#endif

Config Cli::currentBinding() const {
  auto binding = platform_.discoveryBinding ? *platform_.discoveryBinding : Config{};
  const auto identity = device_.identityInfo();
  binding.model = identity.model;
  binding.i2cAddress = identity.i2cAddress;
  binding.settings = device_.getSettingsSnapshot().desired;
  if (platform_.configureTransport) platform_.configureTransport(binding);
  return binding;
}

Status Cli::operate(Word name, const Word* args, std::size_t count) {
  if (name == "trace-page") return tracePage(number<std::uint32_t>(args[0]), number<std::uint32_t>(args[1]));
  if (name == "trace-release") return releaseTrace(number<std::uint32_t>(args[0]));
  if (trace_.token) {
    if (name != "stop") return busy;
    const bool running = trace_.outcome == Err::IN_PROGRESS;
    if (running) finishTrace(Err::CANCELLED);
    reply_.terminal.number("trace_req", trace_.token);
    reply_.terminal.number("polls", trace_.polls);
    reply_.terminal.add("capture_status", errorName(trace_.outcome));
    reply_.terminal.flag("retained", running);
    if (!running) trace_.token = 0;
    return Status::Ok();
  }
  if (name == "stop") return stopWatch();
  if (watch_.remaining) return busy;
  if (name == "job") return job(args, count);
  if (name == "watch") return startWatch(args, count);
  if (device_.getOperationSnapshot().state != OperationState::FREE) return busy;
  if (name == "forget-pointer") {
    device_.invalidateRetainedPointer();
    return Status::Ok();
  }
#if TMP11X_CLI_SEGMENT || TMP11X_CLI_BROADCAST
  if (name == "general-call-reset") return runSegment(true, args);
#endif
#if TMP11X_CLI_SEGMENT || TMP11X_CLI_ARA
  if (name == "alert-response") return runSegment(false, args);
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE
  if (name == "fixture-restart") {
    auto* saved = platform_.restart;
    if (!saved) return Status::Error(Err::UNSUPPORTED, "No controller restart hook");
    if (saved->request || cycleRequest_ || !finishToken_ || !saved->resultRequest) {
      return Status::Error(Err::INVALID_CONFIG, "Need retrieved session before power cycle");
    }
    if (number<std::uint32_t>(args[0]) != finishToken_ ||
        number<std::uint32_t>(args[1]) != saved->resultRequest) {
      return Status::Error(Err::TOKEN_MISMATCH, "Wrong programming result");
    }
    const auto current = device_.identityInfo();
    if (!device_.isBound() || current.model != programTarget_.model ||
        current.i2cAddress != programTarget_.i2cAddress || !current.rawValid || current.raw != programTarget_.raw) {
      return Status::Error(Err::IDENTITY_MISMATCH, "Programming target changed");
    }
    const auto* binding = platform_.discoveryBinding;
    if (!binding || current.model != binding->model || current.i2cAddress != binding->i2cAddress) {
      return Status::Error(Err::INVALID_CONFIG, "Restart would change the binding");
    }
    saved->request = request_;
    if (args[5] == "complete") saved->history = ProgramHistory::SAME_UNIT_COMPLETE;
    else saved->plan = {};
    reply_.terminal.number("token", finishToken_);
    reply_.terminal.number("result_req", saved->resultRequest);
    reply_.terminal.flag("complete", saved->history == ProgramHistory::SAME_UNIT_COMPLETE);
    return Status::Ok();
  }
  if (name == "fixture-power-cycle") return finishProgram(name, number<std::uint32_t>(args[0]), 0);
  if (name == "bind" || name == "unbind" || name == "end" || name == "invalidate") idleVerified_ = false;
#endif
#if TMP11X_CLI_PROGRAM
#if TMP11X_CLI_PROGRAM_RESET
  if (name == "program-reset") {
    return finishProgram(name, number<std::uint32_t>(args[0]), number<std::uint32_t>(args[1]));
  }
#endif
  if (name == "program-idle" || name == "program-reload") {
    return finishProgram(name, number<std::uint32_t>(args[0]),
                         name == "program-reload" ? number<std::uint32_t>(args[1]) : 0);
  }
#endif
  if (name == "trace-ready") return startTrace(number<std::uint32_t>(args[0]),
      number<std::uint32_t>(args[1]), number<std::uint32_t>(args[2]));
  if (name == "bind") {
    if (!platform_.discoveryBinding) return missingBoard;
    auto binding = *platform_.discoveryBinding;
    binding.settings = {};
    for (unsigned m = 1; m <= static_cast<unsigned>(Model::TMP119); ++m) {
      if (modelName(static_cast<Model>(m)) == args[0]) binding.model = static_cast<Model>(m);
    }
    const auto address = args[1];
    if (address.substr(0, 2) == "0x") {
      std::from_chars(address.data() + 2, address.data() + address.size(), binding.i2cAddress, 16);
    } else binding.i2cAddress = number<std::uint8_t>(address);
    if (!(platform_.bindMask & (1u << (binding.i2cAddress - 0x48)))) {
      return Status::Error(Err::INVALID_CONFIG, "Address outside board routes");
    }
#if TMP11X_CLI_DIRECT_PROGRAM
    if (binding.model != platform_.discoveryBinding->model) {
      return Status::Error(Err::INVALID_CONFIG, "Restore the programming model");
    }
#endif
    if (platform_.configureTransport) platform_.configureTransport(binding);
    return device_.bind(binding);
  }
  if (name == "end") return device_.end();
  if (name == "unbind") return device_.unbind();
  if (name == "invalidate") return device_.invalidateDeviceState();
  if (name == "power-on-image") return capturePowerOnImage();
  if (name == "compare-defaults") {
    const auto request = number<std::uint32_t>(args[0]);
    const auto fields = number<std::uint8_t>(args[1]);
    std::uint8_t matching = 0;
    const auto status = request == imageRequest_
        ? device_.comparePowerOnDefaults(profile(args + 2), fields, matching)
        : Status::Error(Err::RESULT_NOT_AVAILABLE, "No image for this request");
    reply_.terminal.number("image_req", request);
    reply_.terminal.number("selected_fields", fields);
    reply_.terminal.number("matching_fields", matching);
    return status;
  }

  const auto before = platform_.counters ? platform_.counters(platform_.user) : Counters{};
  Status status{};
  bool mayClear = true;
  if (name == "begin") status = device_.begin();
#if TMP11X_CLI_SCRATCH
  else if (name == "scratch-write") {
    mayClear = false;
    status = scratchWrite(number<std::uint8_t>(args[0]), number<std::uint16_t>(args[1]));
  }
#endif
  else if (name == "adopt") {
    AdoptionEvidence evidence{};
    status = device_.adopt(profile(args), evidence);
    adoptionFields(reply_.terminal, evidence);
  } else if (name == "recover") status = device_.recover();
  else if (name == "reset") status = device_.reset();
  else if (name == "reset-unverified") status = resetUnverified();
  else if (name == "shutdown" || name == "mode") {
    status = device_.setMode(name == "shutdown" ? Mode::SHUTDOWN : mode(args[0]));
  } else if (name == "cycle") status = device_.setCycle(static_cast<Cycle>(number<unsigned>(args[0])));
  else if (name == "avg") status = device_.setAveraging(averaging(args[0]));
  else if (name == "limits") status = device_.setLimits(limits(args));
  else if (name == "alert") status = device_.setAlert(alertMode(args[0]), polarity(args[1]), pin(args[2]));
  else if (name == "offset") {
    if (args[0] != "unmanaged") {
      status = device_.setTemperatureOffset(number<std::int16_t>(args[0]) / 128.0);
    } else if (!device_.isBound()) {
      status = Status::Error(Err::NOT_BOUND, "Sensor is unbound");
    } else if (command::accessFor(device_.identityInfo().model, command::offset) != command::Access::GUARDED_OFFSET) {
      status = Status::Error(Err::UNSUPPORTED, "No hardware offset");
    } else if (!platform_.discoveryBinding) {
      status = missingBoard;
    } else {
      auto binding = currentBinding();
      binding.settings.managedOffsetCounts.reset();
      status = device_.configure(binding);
    }
  } else if (name == "trigger-only") {
    mayClear = false;
    TriggerResult result{};
    status = device_.triggerOneShot(result);
    // The operation may time out even when the write was acknowledged.
    reply_.terminal.flag("acknowledged", result.acknowledged);
    if (result.completedAtMs) {
      reply_.terminal.number("completed_at", *result.completedAtMs);
      reply_.terminal.number("generation", result.profileGeneration);
    } else {
      reply_.terminal.add("completed_at", "null");
      reply_.terminal.add("generation", "null");
    }
  } else if (name == "oneshot") {
    Sample sample{};
    status = device_.readOneShotBlocking(sample, number<std::uint32_t>(args[0]));
    reply_.terminal.flag("valid", status.ok());
    if (status.ok()) sampleFields(reply_.terminal, sample);
  } else return Status::Error(Err::INVALID_PARAM, "Unknown operation");
  reply_.terminal.number("route_may_clear", mayClear ? command::dataReady | command::highFlag | command::lowFlag : 0);
  if (platform_.counters) {
    const auto after = platform_.counters(platform_.user);
    if (before.dataWrites != after.dataWrites) reply_.terminal.flag("write_possible", true);
    else if (!before.saturated && !after.saturated) reply_.terminal.flag("write_possible", false);
    else reply_.terminal.add("write_possible", "null");
    if (!before.saturated && !after.saturated && after.dataWrites >= before.dataWrites) {
      reply_.terminal.number("write_attempts", after.dataWrites - before.dataWrites);
    } else reply_.terminal.add("write_attempts", "null");
  } else {
    reply_.terminal.add("write_possible", "null");
    reply_.terminal.add("write_attempts", "null");
  }
  reply_.terminal.add("profile_trust", trustName(device_.configTrust()));
  return status;
}

#if TMP11X_CLI_DIRECT_PROGRAM
void Cli::programLogFields() {
  char text[21];
  std::snprintf(text, sizeof(text), "%llu", static_cast<unsigned long long>(journal_.generation()));
  reply_.terminal.add("log_generation", text);
  const auto state = journal_.state();
  reply_.terminal.add("log_state", state == ProgramJournal::State::CLEAN ? "CLEAN" :
                      state == ProgramJournal::State::DISPATCH ? "DISPATCH" : "PENDING");
}

Status Cli::blockProgram() {
  automatic_ = false;
  programBlocked_ = true;
  idleRequest_ = 0;
  reply_.terminal.flag("program_blocked", true);
  return Status::Error(Err::EEPROM_UNSAFE, "Unresolved PROGRAM history");
}
#endif

Status Cli::job(const Word* args, std::size_t count) {
  const auto current = device_.getOperationSnapshot();
  const bool programming = current.kind == OperationKind::PROGRAM;
#if TMP11X_CLI_PROGRAM
  if (programming && current.token != programToken_) return busy;
  if (args[0] == "program-step") {
    if (!programming || current.state != OperationState::ACTIVE) {
      return Status::Error(Err::RESULT_NOT_AVAILABLE, "No active programming job");
    }
    if (current.token.serial != number<std::uint32_t>(args[1])) {
      return Status::Error(Err::TOKEN_MISMATCH, "Wrong programming token");
    }
#if TMP11X_CLI_DIRECT_PROGRAM
    // The marker must survive a power cut anywhere inside the poll. Recheck
    // it on every subsequent confirmation before giving the driver control.
    if (!journal_.confirm(current.token.serial, request_)) {
      device_.cancel();
      reply_.terminal.number("token", current.token.serial);
      reply_.terminal.flag("write_possible", current.writePossible);
      return blockProgram();
    }
    programLogFields();
#endif
    stepped_ = true;
    const auto status = device_.poll(0, 1);
    const auto after = device_.getOperationSnapshot();
    reply_.terminal.number("token", current.token.serial);
    reply_.terminal.flag("write_possible", after.writePossible);
    if (after.nextPollAtMs) reply_.terminal.number("next_poll_at", *after.nextPollAtMs);
    else reply_.terminal.add("next_poll_at", "null");
    return status;
  }
#else
  // Never consume an externally admitted PROGRAM result without its plan.
  if (programming && args[0] == "result") return busy;
#endif
  if (programming && (args[0] == "step" || (args[0] == "auto" && count == 2 && args[1] == "1"))) {
    return busy;
  }
  if (args[0] == "auto") {
    if (count == 2) automatic_ = args[1] == "1";
    reply_.terminal.flag("auto", automatic_);
    return Status::Ok();
  }
  if (args[0] == "step") {
    stepped_ = true;
    return device_.poll(0, 1);
  }
  if (args[0] == "cancel") {
    const auto status = device_.cancel();
    const auto slot = device_.getOperationSnapshot();
    if (slot.token.issuer) {
      reply_.terminal.number("token", slot.token.serial);
      reply_.terminal.flag("write_possible", slot.writePossible);
    }
    return status;
  }
  if (args[0] == "result") {
    OperationResult result{};
    const auto status = device_.takeResult({&device_, number<std::uint32_t>(args[1])}, result);
    if (status.ok()) {
      operationFields(reply_.addOperation(), result);
      if (platform_.protocol == Protocol::V2 && result.adoption) adoptionFields(reply_.terminal, *result.adoption);
#if TMP11X_CLI_PROGRAM
      if (result.program) {
        const auto& plan = *result.program;
        programFields(plan);
#if TMP11X_CLI_DIRECT_PROGRAM
        if (programBlocked_ || !journal_.retrieved(programToken_.serial, request_, plan)) {
          programToken_ = {};
          return blockProgram();
        }
        programLogFields();
#endif
        // Only a possible unlock leaves a session for this token to finish.
        if (plan.unlockStatus && !plan.unlockStatus->is(Err::I2C_NOT_STARTED)) {
          programTarget_ = plan.original.identity;
          finishToken_ = programToken_.serial;
#if TMP11X_CLI_PROGRAM_RESET
          resetAvailable_ = true;
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE
          if (auto* saved = platform_.restart; saved && !saved->request) {
            saved->plan = plan;
            saved->plan.unlockStatus.reset();
            saved->unlockCode = plan.unlockStatus->code;
            saved->unlockDetail = plan.unlockStatus->detail;
            saved->resultRequest = request_;
          }
#endif
        }
        programToken_ = {};
      }
#endif
    }
    return status;
  }

  OperationToken token{};
  const auto timeout = number<std::uint32_t>(args[2]);
  const auto kind = args[1];
  Status status{};
  if (kind == "init") status = device_.startInitialize(0, timeout, token);
#if TMP11X_CLI_PROGRAM
  else if (kind == "program") {
    if (automatic_) return Status::Error(Err::INVALID_CONFIG, "Disable automatic polling for PROGRAM");
#if TMP11X_CLI_DIRECT_PROGRAM
    if (!programPreimage_) return Status::Error(Err::INVALID_CONFIG, "Need fresh power-on image");
    if (!journal_.current()) return blockProgram();
#endif
    ProgramRequest request{};
    request.fields = number<std::uint8_t>(args[3]);
    request.settings = profile(args + 4);
    bool data = false;
    for (std::size_t i = 0; i < request.data.size(); ++i) {
      if (args[13 + i] == "keep") continue;
      request.data[i] = number<std::uint16_t>(args[13 + i]);
      data = true;
    }
    if (data != (args[18] == "acknowledge-traceability-loss")) {
      return Status::Error(Err::INVALID_PARAM, "Traceability consent differs from selected data");
    }
    if (data) request.consent = TraceabilityLoss::ACKNOWLEDGE;
    if (!request.fields && device_.isBound()) {
      // The driver ignores settings for data-only requests. The wire still
      // supplies a complete profile, so reject impossible model settings.
      status = validateSettings(device_.identityInfo().model, request.settings);
      if (!status.ok()) return status;
    }
    status = device_.startProgram(request, 0, timeout, token);
    if (status.inProgress()) programToken_ = token;
  }
#endif
  else if (kind == "adopt") status = device_.startAdopt(profile(args + 3), 0, timeout, token);
  else if (kind == "recover") status = device_.startRecover(0, timeout, token);
  else if (kind == "configure") {
    if (!platform_.discoveryBinding) return missingBoard;
    auto candidate = currentBinding();
    candidate.settings = profile(args + 3);
    status = device_.startConfigure(candidate, 0, timeout, token);
  } else {
    auto read = ReadKind::LATEST;
    if (kind == "tryfresh") read = ReadKind::CONTINUOUS_FRESH;
    if (kind == "oneshot") read = ReadKind::ONE_SHOT;
    status = device_.startRead(read, 0, timeout, token);
  }
  if (!status.inProgress()) return status;
  const auto slot = device_.getOperationSnapshot();
  reply_.terminal.number("token", token.serial);
  reply_.terminal.add("kind", jobName(*slot.kind));
  reply_.terminal.add("read_kind", slot.readKind ? readName(*slot.readKind) : "null");
  return Status::Ok();
}

Status Cli::startWatch(const Word* args, std::size_t count) {
  if (device_.getOperationSnapshot().state != OperationState::FREE) return busy;
  if (!device_.isBound()) return Status::Error(Err::NOT_BOUND, "Sensor is unbound");
  if (!platform_.discoveryBinding || !platform_.discoveryBinding->nowMs) {
    return Status::Error(Err::CLOCK_REQUIRED, "Watch needs board clock");
  }
  Watch next{};
  next.request = request_;
  next.remaining = number<std::uint32_t>(args[0]);
  next.interval = number<std::uint32_t>(args[1]);
  if (count == 4) {
    next.timeout = number<std::uint32_t>(args[3]);
    const auto status = device_.startRead(ReadKind::ONE_SHOT, 0, next.timeout, next.token);
    if (!status.inProgress()) return status;
  }
  watch_ = next;
  reply_.terminal.number("remaining", next.remaining);
  return Status::Ok();
}

Status Cli::stopWatch() {
  reply_.terminal.flag("active", watch_.remaining != 0);
  if (watch_.remaining) {
    reply_.terminal.number("watch_req", watch_.request);
    reply_.terminal.number("completed", watch_.index);
    if (watch_.token.issuer) {
      if (device_.operationActive()) device_.cancel();
      OperationResult result{};
      const auto taken = device_.takeResult(watch_.token, result);
      if (!taken.ok()) return taken;
      watch_.writePossible |= result.writePossible;
      operationFields(reply_.addOperation(), result);
    }
  }
  reply_.terminal.flag("write_possible", watch_.writePossible);
  watch_ = {};
  return Status::Ok();
}

void Cli::service() {
  if (stepped_) {
    stepped_ = false;
    return;
  }
  if (trace_.token) serviceTrace();
  else if (watch_.remaining) serviceWatch();
  else if (automatic_ && device_.operationActive() && device_.getOperationSnapshot().kind != OperationKind::PROGRAM) {
    device_.poll(0, 1);
  }
}

void Cli::serviceWatch() {
  const auto& clock = *platform_.discoveryBinding;
  if (watch_.token.issuer && device_.operationActive()) {
    device_.poll(0, 1);
  }
  if (pending()) return;  // A completed poll retains its result while the console drains.
  if (watch_.token.issuer && device_.operationActive()) return;
  const auto now = clock.nowMs(clock.timeUser);
  if (!watch_.token.issuer && watch_.index && now - watch_.lastTick < watch_.interval) return;
  reply_.reset();
  auto& fields = reply_.terminal;
  if (watch_.timeout) {
    if (!watch_.token.issuer) {
      reply_.status = device_.startRead(ReadKind::ONE_SHOT, 0, watch_.timeout, watch_.token);
      if (reply_.status.inProgress()) return;
    } else {
      OperationResult result{};
      reply_.status = device_.takeResult(watch_.token, result);
      if (reply_.status.ok()) {
        watch_.writePossible |= result.writePossible;
        operationFields(fields, result);
        reply_.status = result.status;
      }
      watch_.token = {};
    }
  } else {
    observe(device_, platform_, "read", false, reply_);
  }
  const auto status = reply_.status;
  --watch_.remaining;
  const bool done = !watch_.remaining || !status.ok();
  fields.add("status", errorName(status.code));
  fields.number("detail", status.detail);
  fields.number("remaining", watch_.remaining);
  fields.flag("done", done);
  fields.flag("campaign_write_possible", watch_.writePossible);
  request_ = watch_.request;
  command_ = "watch";
  nextRow_ = watch_.index++;
  moreRecords_ = false;
  responseIdentity_ = device_.identityInfo();
  if (!reply_.valid()) {
    watch_ = {};
    frameError("output_loss");
    return;
  }
  prepareRecord("watch", fields);
  if (done) watch_ = {};
  else watch_.lastTick = clock.nowMs(clock.timeUser);
}
}  // namespace tmp11x_cli
