#include "Tmp11xCli.h"

#include "TMP11x/CommandTable.h"

#include <cstring>

namespace tmp11x_cli {
namespace {
using namespace ::TMP11x;
using Device = ::TMP11x::TMP11x;
constexpr auto configFlags = command::highFlag | command::lowFlag | command::dataReady;

template<class T>
void optionalNumber(Fields& fields, const char* key, const std::optional<T>& value) {
  if (value) fields.number(key, static_cast<std::int64_t>(*value));
  else fields.add(key, "null");
}

}  // namespace

const char* trustName(ConfigTrust trust) {
  switch (trust) {
    case ConfigTrust::UNKNOWN: return "UNKNOWN";
    case ConfigTrust::DIRTY: return "DIRTY";
    case ConfigTrust::VERIFIED: return "VERIFIED";
  }
  return "UNKNOWN";
}

const char* readName(ReadKind kind) {
  switch (kind) {
    case ReadKind::LATEST: return "LATEST";
    case ReadKind::CONTINUOUS_FRESH: return "CONTINUOUS_FRESH";
    case ReadKind::ONE_SHOT: return "ONE_SHOT";
  }
  return "UNKNOWN";
}

const char* jobName(OperationKind kind) {
  switch (kind) {
    case OperationKind::INITIALIZE: return "INITIALIZE";
    case OperationKind::CONFIGURE: return "CONFIGURE";
    case OperationKind::RECOVER: return "RECOVER";
    case OperationKind::READ: return "READ";
    case OperationKind::ADOPT: return "ADOPT";
    case OperationKind::PROGRAM: return "PROGRAM";
  }
  return "UNKNOWN";
}

void sampleFields(Fields& fields, const Sample& sample) {
  fields.number("raw", sample.raw);
  fields.number("counts", sample.counts);
  if (sample.timestampValid) fields.number("at", sample.observedAtMs);
  else fields.add("at", "null");
  fields.add("source", readName(sample.acquisitionKind));
  fields.flag("fresh", sample.freshConversion);
  fields.add("trust", trustName(sample.configTrust));
  fields.number("generation", sample.profileGeneration);
  fields.number("offset_state", static_cast<unsigned>(sample.offset.state));
  if (sample.offset.countsValid) fields.number("offset_counts", sample.offset.counts);
  else fields.add("offset_counts", "null");
}

namespace {
bool transportError(Status status) {
  // The driver normalizes callback failures into these terminal transport codes.
  switch (status.code) {
    case Err::I2C_ERROR: case Err::I2C_NACK: case Err::I2C_NACK_ADDR:
    case Err::I2C_NACK_DATA: case Err::I2C_SHORT_TRANSFER: case Err::I2C_TIMEOUT:
    case Err::I2C_BUS: return true;
    default: return false;
  }
}

void jobs(Device& device, Fields& fields, bool hint) {
  const auto slot = device.getOperationSnapshot();
  const char* state = "FREE";
  if (slot.state == OperationState::ACTIVE) state = "ACTIVE";
  if (slot.state == OperationState::RESULT_PENDING) state = "RESULT_PENDING";
  fields.add("state", state);
  if (slot.token.issuer) fields.number("token", slot.token.serial);
  else fields.add("token", "null");
  fields.add("kind", slot.kind ? jobName(*slot.kind) : "null");
  fields.add("read_kind", slot.readKind ? readName(*slot.readKind) : "null");
  fields.add("op_status", slot.terminalStatus ? errorName(slot.terminalStatus->code) : "null");
  if (hint) optionalNumber(fields, "next_poll_ms", slot.nextPollAtMs);
}

void settings(Device& device, Reply& out) {
  if (!device.isBound()) {
    out.status = Status::Error(Err::NOT_BOUND, "No desired sensor profile");
    return;
  }
  const auto snapshot = device.getSettingsSnapshot();
  const auto& desired = snapshot.desired;
  auto& fields = out.terminal;
  fields.add("trust", trustName(snapshot.trust));
  fields.number("generation", snapshot.verifiedGeneration);
  optionalNumber(fields, "verified_at", snapshot.verifiedAtMs);
  fields.number("dirty_reason", static_cast<unsigned>(snapshot.dirtyReason));
  fields.number("affected", snapshot.affectedFields);
  fields.number("verified_fields", snapshot.verificationReads);
  fields.number("mode", static_cast<unsigned>(desired.mode));
  fields.number("cycle", static_cast<unsigned>(desired.cycle));
  fields.number("avg_code", static_cast<unsigned>(desired.averaging));
  fields.number("alert_mode", static_cast<unsigned>(desired.alertMode));
  fields.number("polarity", static_cast<unsigned>(desired.polarity));
  fields.number("pin", static_cast<unsigned>(desired.pinFunction));
  fields.number("low_counts", desired.limits.lowCounts);
  fields.number("high_counts", desired.limits.highCounts);
  optionalNumber(fields, "managed_offset", desired.managedOffsetCounts);
}

void health(Device& device, Fields& fields) {
  const auto snapshot = device.healthSnapshot();
  fields.number("state", static_cast<unsigned>(snapshot.state));
  fields.flag("initialized", snapshot.initialized);
  fields.flag("online", device.isOnline());
  fields.number("successes", snapshot.totalSuccess);
  fields.number("failures", snapshot.totalFailures);
  fields.number("streak", snapshot.consecutiveFailures);
  if (snapshot.lastSuccessMsValid) fields.number("success_at", snapshot.lastSuccessMs);
  else fields.add("success_at", "null");
  if (snapshot.lastErrorMsValid) fields.number("error_at", snapshot.lastErrorMs);
  else fields.add("error_at", "null");
  fields.add("last_error", errorName(snapshot.lastError.code));
  fields.number("last_detail", snapshot.lastError.detail);
}

void alertHistory(const AlertStatus& alerts, Fields& fields) {
  fields.flag("pending_high", alerts.pendingHigh);
  fields.flag("pending_low", alerts.pendingLow);
  fields.flag("alert_loss", alerts.possibleLoss);
  fields.flag("mixed", alerts.mixedOrUnknown);
  optionalNumber(fields, "therm_high", alerts.thermHigh);
  optionalNumber(fields, "last_config_at", alerts.lastConfigAtMs);
  optionalNumber(fields, "last_config_source", alerts.lastConfigSource);
  if (alerts.firstEvent) {
    fields.number("first_source", static_cast<unsigned>(alerts.firstEvent->source));
    fields.number("first_mode", static_cast<unsigned>(alerts.firstEvent->mode));
    fields.number("first_generation", alerts.firstEvent->profileGeneration);
    optionalNumber(fields, "first_at", alerts.firstEvent->observedAtMs);
  } else {
    fields.add("first_source", "null");
    fields.add("first_mode", "null");
    fields.add("first_generation", "null");
    fields.add("first_at", "null");
  }
}

void alertHistory(Device& device, Fields& fields) {
  alertHistory(device.getAlertStatus(), fields);
}

void registerWord(Fields& fields, const RegisterObservation& word) {
  fields.number("ptr", word.pointer);
  fields.add("reg", word.name());
  fields.number("raw", word.raw);
  optionalNumber(fields, "counts", word.signedCounts());
  optionalNumber(fields, "at", word.observedAtMs);
  fields.number("cleared", word.readClearMask);
  fields.add("trust", trustName(word.trust));
  fields.number("generation", word.profileGeneration);
  fields.flag("startup_proven", word.startupReady);
}

void identityFields(Fields& fields, const IdentityInfo& id) {
  const char* group = "UNKNOWN";
  if (id.group == IdentityGroup::TMP116) group = "TMP116";
  if (id.group == IdentityGroup::TMP117_LIKE) group = "TMP117_LIKE";
  fields.add("group", group);
  fields.flag("compatible", id.compatible);
  if (id.revisionValid) fields.number("revision", id.revision);
  else fields.add("revision", "null");
}

void scalar(Device& device, std::uint8_t pointer, Reply& out) {
  auto& fields = out.terminal;
  RegisterObservation word{};
  out.status = device.readRegister(pointer, word);
  if (out.status.ok() || (pointer == command::deviceId && word.identity.rawValid)) {
    registerWord(fields, word);
    if (pointer == command::deviceId) identityFields(fields, word.identity);
    if (pointer == command::config) {
      const auto config = decodeConfiguration(word.raw);
      fields.flag("high", config.high);
      fields.flag("low", config.low);
      fields.flag("ready", config.dataReady);
      fields.flag("busy", config.eepromBusy);
      fields.flag("therm", config.alertMode == AlertMode::THERM);
    }
  } else {
    fields.add("raw", "null");
    fields.add("at", "null");
    unsigned possible = 0;
    if (transportError(out.status)) {
      if (pointer == command::temperature) possible = command::dataReady;
      if (pointer == command::config) possible = configFlags;
    }
    fields.number("possible_cleared", possible);
  }
  if (pointer == command::config) alertHistory(device, fields);
}

void temperature(Device& device, std::string_view name, bool fresh, Reply& out) {
  auto& fields = out.terminal;
  const bool cached = name == "latest";
  if (name == "read" && !fresh && !device.isInitialized()) {
    scalar(device, command::temperature, out);
    fields.add("source", "REGISTER");
    fields.add("fresh", "null");
    return;
  }
  Sample sample{};
  if (cached) out.status = device.getLastSample(sample);
  else if (fresh) out.status = device.tryReadFresh(sample);
  else if (name == "read-retained") {
    // The core also supports dirty LATEST. This CLI route requires verified ownership.
    if (device.getOperationSnapshot().state != OperationState::FREE)
      out.status = Status::Error(Err::BUSY, "Operation or result owns the device");
    else if (device.isInitialized() && device.configTrust() != ConfigTrust::VERIFIED)
      out.status = Status::Error(Err::CONFIG_DIRTY, "Retained TEMP requires verified settings");
    else out.status = device.readRetainedTemperature(sample);
  } else out.status = device.readLatest(sample);
  fields.flag("valid", out.status.ok());
  if (out.status.ok()) {
    sampleFields(fields, sample);
    fields.number("cleared", cached ? 0 : command::dataReady);
    if (cached) {
      std::uint32_t age{};
      if (device.getLastSampleAgeMs(age).ok()) fields.number("age_ms", age);
      else fields.add("age_ms", "null");
    }
  } else {
    fields.add("raw", "null");
    fields.add("at", "null");
    if (!cached && !fresh) fields.number("possible_cleared", transportError(out.status) ? command::dataReady : 0);
  }
  if (fresh) {
    // tryReadFresh can reuse earlier ready evidence. Its public contract does
    // not attribute each intermediate CONFIG/guard read to this request.
    fields.number("route_may_clear", configFlags);
    alertHistory(device, fields);
  }
}

void snapshotFields(Device& device, const RegisterSnapshot& scan, Reply& out) {
  for (std::size_t i = 0; i < scan.wordCount; ++i) registerWord(out.addRow(), scan.words[i]);
  optionalNumber(out.terminal, "failed_ptr", scan.failedPointer);
  out.terminal.number("possible_cleared", scan.possibleReadClearMask);
  alertHistory(device, out.terminal);
}

void dump(Device& device, Reply& out) {
  RegisterSnapshot scan{};
  out.status = device.readRegisterSnapshot(scan);
  snapshotFields(device, scan, out);
}

void eepromFields(const EepromSnapshot& scan, Reply& out, bool guardLast) {
  if (scan.identity.rawValid) {
    auto& row = out.addRow();
    row.add("reg", "DEVICE_ID");
    row.number("ptr", command::deviceId);
    row.number("raw", scan.identity.raw);
    optionalNumber(row, "at", scan.identityAtMs);
    identityFields(row, scan.identity);
  }
  const auto emitLock = [&] {
    if (!scan.lock) return;
    auto& row = out.addRow();
    row.add("reg", "EEPROM_UL");
    row.number("ptr", command::eepromUnlock);
    row.number("raw", scan.lock->raw);
    optionalNumber(row, "at", scan.lock->observedAtMs);
    row.flag("unlocked", scan.lock->unlocked());
    row.flag("busy", scan.lock->busy());
  };
  if (!guardLast) emitLock();
  for (std::size_t i = 0; i < scan.wordCount; ++i) {
    const auto& word = scan.words[i];
    auto& row = out.addRow();
    row.add("reg", "SHADOW");
    row.number("shadow", i + 1);
    row.number("ptr", word.pointer);
    row.number("raw", word.raw);
    optionalNumber(row, "at", word.observedAtMs);
  }
  if (guardLast) emitLock();
  out.terminal.number("shadows", scan.wordCount);
  optionalNumber(out.terminal, "failed_ptr", scan.failedPointer);
}

void discovery(Device& device, const Platform& platform, Reply& out) {
  if (device.getOperationSnapshot().state != OperationState::FREE) {
    out.status = Status::Error(Err::BUSY, "Operation or result owns the device");
    return;
  }
  if (!platform.discoverMask || !platform.discoveryBinding) {
    out.status = Status::Error(Err::UNSUPPORTED, "No authorized discovery candidates");
    return;
  }
  if (platform.discoverMask > 15) {
    out.status = Status::Error(Err::INVALID_CONFIG, "Invalid discovery address mask");
    return;
  }
  const auto owner = device.identityInfo();
  Config binding = *platform.discoveryBinding;
  for (unsigned index = 0; index < 4; ++index) {
    if (!(platform.discoverMask & (1u << index))) continue;
    binding.i2cAddress = static_cast<std::uint8_t>(0x48 + index);
    Device candidate;
    auto* reader = &candidate;
    Status status{};
    if (device.isBound() && binding.i2cAddress == owner.i2cAddress) reader = &device;
    else status = candidate.bind(binding);
    RegisterObservation word{};
    if (status.ok()) {
      // A probe on a different route cannot leave the owner's selection proven.
      if (reader != &device) device.invalidateRetainedPointer();
      status = reader->readRegister(command::deviceId, word);
    }
    auto& row = out.addRow();
    row.number("candidate_addr", binding.i2cAddress);
    row.add("candidate_model", modelName(reader == &device ? owner.model : binding.model));
    row.add("candidate_status", errorName(status.code));
    if (word.identity.rawValid) {
      row.number("raw", word.raw);
      optionalNumber(row, "at", word.observedAtMs);
      identityFields(row, word.identity);
    } else {
      row.add("raw", "null");
      row.add("at", "null");
    }
    if (!status.ok() && out.status.ok()) out.status = status;
  }
}
}  // namespace

#if TMP11X_CLI_SCRATCH
::TMP11x::Status Cli::scratchWrite(std::uint8_t index, std::uint16_t value) {
  ScratchResult result{};
  // Only the grammar with the literal loss acknowledgement reaches this call.
  const auto status = device_.writeEepromScratch(index, value, TraceabilityLoss::ACKNOWLEDGE, result);
  eepromFields(result.original, reply_, true);
  auto& end = reply_.terminal;
  end.add("provenance", "UNKNOWN");
  end.number("selected_shadow", index);
  end.number("requested_raw", value);
  end.flag("attempted", result.attempted());
  end.add("transfer_status", result.transferStatus ? errorName(result.transferStatus->code) : "null");
  if (result.transferStatus) end.number("transfer_detail", result.transferStatus->detail);
  else end.add("transfer_detail", "null");
  return status;
}
#endif

#if TMP11X_CLI_PROGRAM
namespace {
void planFields(Fields& end, const ProgramPlan& plan) {
  end.add("provenance", "UNKNOWN");
  end.number("selected", plan.selected);
  end.number("skipped", plan.skipped);
  end.number("issued", plan.issued);
  end.number("ambiguous", plan.ambiguous);
  end.number("completed", plan.completed);
  end.number("failed", plan.failed);
  end.flag("awaiting_reload", plan.awaitingReload);
  end.flag("power_cycle_required", plan.powerCycleRequired);
  end.add("unlock_status", plan.unlockStatus ? errorName(plan.unlockStatus->code) : "null");
  if (plan.unlockStatus) end.number("unlock_detail", plan.unlockStatus->detail);
  else end.add("unlock_detail", "null");
  optionalNumber(end, "last_possible_write_ms", plan.lastPossibleWriteMs);
  for (std::size_t p = 1; p < plan.words.size(); ++p) {
    if (!(plan.selected & (1u << p))) continue;
    char name[] = "target_0";
    name[7] = static_cast<char>('0' + p);
    end.number(name, plan.words[p]);
  }
}
}  // namespace

void Cli::programFields(const ProgramPlan& plan) {
  // The operation row carries callback and read-effect evidence. Append only
  // originals the driver actually observed, including a failed scan's prefix.
  eepromFields(plan.original, reply_, true);
  planFields(reply_.terminal, plan);
}

Status Cli::finishProgram(std::string_view command, std::uint32_t token, std::uint32_t witness) {
  if (!finishToken_ || !programTarget_.rawValid) {
    return Status::Error(Err::RESULT_NOT_AVAILABLE, "No retrieved PROGRAM session");
  }
  if (token != finishToken_) return Status::Error(Err::TOKEN_MISMATCH, "Wrong programming token");
  const auto current = device_.identityInfo();
  if (!device_.isBound() || current.model != programTarget_.model ||
      current.i2cAddress != programTarget_.i2cAddress) {
    return Status::Error(Err::INVALID_CONFIG, "Restore the programming target");
  }
  auto& end = reply_.terminal;
  end.number("token", token);
#if TMP11X_CLI_DIRECT_PROGRAM
  if (!journal_.current()) return blockProgram();
  if (current.rawValid && current.raw != programTarget_.raw) {
    idleRequest_ = 0;
    return Status::Error(Err::IDENTITY_MISMATCH, "Programming target changed", current.raw);
  }
#endif
  if (command == "program-idle") {
#if TMP11X_CLI_PROGRAM_FIXTURE
    if (cycleRequest_) return Status::Error(Err::INVALID_CONFIG, "Already power cycled");
#endif
    // Both profiles require the owner to assert a single binding explicitly.
    Device* aliases[]{&device_};
    const auto status = device_.verifyProgrammingIdle(aliases, 1);
#if TMP11X_CLI_PROGRAM_FIXTURE
    idleVerified_ = status.ok();
#else
    idleRequest_ = status.ok() ? request_ : 0;
#endif
    end.flag("idle_verified", status.ok());
    return status;
  }
#if TMP11X_CLI_PROGRAM_FIXTURE
  if (command == "fixture-power-cycle") {
    if (!platform_.cycleFixture) return Status::Error(Err::UNSUPPORTED, "No fixture power control");
    if (!idleVerified_ || cycleRequest_) return Status::Error(Err::EEPROM_UNSAFE, "Need fresh idle proof");
    idleVerified_ = false;
    if (current.rawValid && current.raw != programTarget_.raw) {
      return Status::Error(Err::IDENTITY_MISMATCH, "Programming target changed", current.raw);
    }
    const auto status = platform_.cycleFixture(platform_.user);
    if (!status.ok()) return status;
    cycleRequest_ = request_;
    end.number("cycle_req", cycleRequest_);
    end.flag("simulated", true);
    return device_.invalidateDeviceState();
  }
  if (!cycleRequest_ || witness != cycleRequest_) {
    return Status::Error(Err::INVALID_CONFIG, "Missing matching power cycle");
  }
#elif TMP11X_CLI_PROGRAM_RESET
  if (command == "program-reset") {
    const auto& binding = *platform_.discoveryBinding;
    if (!resetAvailable_ || !idleRequest_ || witness != idleRequest_ ||
        !current.rawValid || !current.compatible || binding.model != current.model ||
        binding.i2cAddress != 0x4B || !binding.i2cGeneralCall) {
      return Status::Error(Err::INVALID_CONFIG, "Need same-boot result and matching idle proof");
    }
    // Reserve the reset counter snapshot, witnessed readback and final counters.
    if (request_ > UINT32_MAX - 3) {
      return Status::Error(Err::WORK_LIMIT, "Insufficient requests for reload evidence");
    }
    const auto before = platform_.counters(platform_.user);
    // Both adapters count general calls in their write total. Leave room
    // for the full 256-dispatch verification budget without saturation.
    if (before.saturated || before.generalCalls >= UINT32_MAX - 1 ||
        before.dataWrites >= UINT32_MAX - 1 - before.generalCalls ||
        before.reads >= UINT32_MAX - 256 || before.pointerWrites >= UINT32_MAX - 256) {
      return Status::Error(Err::WORK_LIMIT, "No reset counter capacity");
    }
    // Consume permission before entering the callback, including on an uncertain return.
    resetAvailable_ = false;
    idleRequest_ = 0;
    Device* list[]{&device_};
    const auto result = generalCallReset(binding, list, 1);
    const auto after = platform_.counters(platform_.user);
    end.add("participants", participants);
    end.number("idle_req", witness);
    end.flag("attempted", result.attempted());
    end.flag("aggregate_ack", result.aggregateAck());
    end.add("transfer_status", result.transferStatus ? errorName(result.transferStatus->code) : "null");
    if (result.transferStatus) end.number("transfer_detail", result.transferStatus->detail);
    else end.add("transfer_detail", "null");
    programLogFields();
    if (after.saturated || after.generalCalls != before.generalCalls + unsigned(result.attempted()) ||
        after.alertResponses != before.alertResponses || after.dataWrites != before.dataWrites ||
        after.pointerWrites != before.pointerWrites || after.reads != before.reads ||
        after.retainedReads != before.retainedReads || after.muxWrites != before.muxWrites) {
      return Status::Error(Err::WORK_LIMIT, "Inconsistent reset counters");
    }
    if (result.status.ok() && result.aggregateAck()) resetRequest_ = request_;
    return result.status;
  }
  if (!resetRequest_ || witness != resetRequest_) {
    return Status::Error(Err::INVALID_CONFIG, "Missing matching general call");
  }
  resetRequest_ = 0;
#else
  // The owner witnesses an external power cycle after this idle check.
  // Correlation alone never establishes a reload. Verify through the driver.
  if (!idleRequest_ || witness != idleRequest_) {
    return Status::Error(Err::INVALID_CONFIG, "Missing matching idle request");
  }
  idleRequest_ = 0;
#endif

  ProgramVerification out{};
  constexpr auto reload = TMP11X_CLI_PROGRAM_RESET ? ProgramReload::SAME_UNIT_GENERAL_CALL
                                                  : ProgramReload::SAME_UNIT_POWER_CYCLE;
  const auto status = device_.verifyProgrammingReload(reload, out);
  auto& session = reply_.addRow();
  session.number("original_id", out.session.original.identity.raw);
  planFields(session, out.session);
  alertHistory(device_, reply_.addRow());
#if TMP11X_CLI_PROGRAM_FIXTURE
  end.number("cycle_req", cycleRequest_);
#elif TMP11X_CLI_PROGRAM_RESET
  end.number("reset_req", witness);
#else
  end.number("idle_req", witness);
#endif
  if (out.identity.rawValid) {
    end.number("raw", out.identity.raw);
    identityFields(end, out.identity);
  } else end.add("raw", "null");
  if (out.lock) {
    end.number("guard_raw", out.lock->raw);
    optionalNumber(end, "guard_at", out.lock->observedAtMs);
  } else {
    end.add("guard_raw", "null");
    end.add("guard_at", "null");
  }
  optionalNumber(end, "failed_ptr", out.failedPointer);
  end.number("checked", out.checked);
  end.number("mismatched", out.mismatched);
  end.flag("reloaded_locked", out.reloadedLocked);
  end.flag("eeprom_unsafe", device_.getSettingsSnapshot().eepromUnsafe);
  end.number("route_may_clear", out.session.issued & (1u << command::config) ? configFlags : 0);
  for (std::size_t p = 1; p < out.words.size(); ++p) {
    if (!(out.checked & (1u << p))) continue;
    char name[] = "readback_0";
    name[9] = static_cast<char>('0' + p);
    end.number(name, out.words[p]);
  }
  if (out.reloadedLocked) {
#if TMP11X_CLI_DIRECT_PROGRAM
    if (out.checked != out.session.issued || !journal_.verified()) {
      end.add("verification_status", errorName(status.code));
      return blockProgram();
    }
    programLogFields();
#endif
    finishToken_ = 0;
    programTarget_ = {};
#if TMP11X_CLI_PROGRAM_FIXTURE
    cycleRequest_ = 0;
#endif
  }
  return status;
}
#endif

::TMP11x::Status Cli::resetUnverified() {
  ResetEvidence result{};
  const auto status = device_.resetUnverified(result);
  // The write invalidates live settings. Report only the driver's saved preflight words.
  auto& row = reply_.addRow();
  optionalNumber(row, "id_at", result.identityAtMs);
  row.number("guard_reads", result.guardReads);
  row.number("config_reads", result.configReads);
  optionalNumber(row, "failed_read", result.failedRead);
  if (result.lock) {
    row.number("guard_raw", result.lock->raw);
    optionalNumber(row, "guard_at", result.lock->observedAtMs);
  } else {
    row.add("guard_raw", "null");
    row.add("guard_at", "null");
  }
  if (result.config) {
    row.number("config_raw", result.config->raw);
    row.number("config_at", result.config->observedAtMs);
  } else {
    row.add("config_raw", "null");
    row.add("config_at", "null");
  }
  row.number("observed_flags", result.observedFlags);
  alertHistory(device_, row);
  optionalNumber(reply_.terminal, "command_word", result.commandWord);
  optionalNumber(reply_.terminal, "completed_at", result.completedAtMs);
  reply_.terminal.flag("acknowledged", result.acknowledged);
  reply_.terminal.flag("initialized", device_.isInitialized());
  reply_.terminal.flag("startup_proven", device_.getSettingsSnapshot().startupReady);
  return status;
}

::TMP11x::Status Cli::capturePowerOnImage() {
  // The v2 grammar requires all five owner assertions before dispatch.
  ::TMP11x::RegisterSnapshot scan{};
  const auto status = device_.readPowerOnImage(::TMP11x::ReloadEvidence::SAME_TARGET_UNCHANGED, scan);
  imageRequest_ = status.ok() ? request_ : 0;
  snapshotFields(device_, scan, reply_);
  reply_.terminal.flag("qualified", status.ok());
  return status;
}

void observe(::TMP11x::TMP11x& device, const Platform& platform, const char* commandName, bool fresh, Reply& out) {
  const auto is = [commandName](const char* name) { return std::strcmp(commandName, name) == 0; };
  auto& fields = out.terminal;
  if (is("model") || is("addr") || is("version")) {
    // The common record envelope supplies the requested identity.
    return;
  }
  if (is("caps")) {
    ::TMP11x::Capabilities caps{};
    out.status = ::TMP11x::getCapabilities(device.identityInfo().model, caps);
    if (out.status.ok()) {
      fields.flag("offset", caps.hasOffset);
      fields.flag("addressed_reset", caps.hasAddressedReset);
      fields.number("eeprom_words", caps.eepromWordCount);
      fields.flag("trace", platform.nowUs && platform.resolutionUs && platform.busHz);
      fields.number("clock_us", platform.nowUs ? platform.resolutionUs : 0);
    }
  } else if (is("health")) health(device, fields);
  else if (is("settings")) settings(device, out);
  else if (is("jobs") || is("wait-hint")) jobs(device, fields, is("wait-hint"));
  else if (is("take-events")) {
    AlertStatus events{};
    out.status = device.takeAlertEvents(events);
    alertHistory(events, fields);
    fields.number("last_clear_mask", events.readClearMask);
    if (events.lastResponse) {
      fields.number("ara_raw", events.lastResponse->raw);
      fields.flag("ara_ok", events.lastResponse->transferOk);
      fields.flag("ara_listed", events.lastResponse->listed);
    } else fields.add("ara_raw", "null");
  } else if (is("probe")) {
    out.status = device.probe();
    if (out.status.ok() || out.status.is(Err::IDENTITY_MISMATCH)) identityFields(fields, device.identityInfo());
  } else if (is("verify")) {
    out.status = device.verifyConfiguration();
    fields.number("route_may_clear", configFlags);
    if (device.isBound()) settings(device, out);
  } else if (is("read-limits")) {
    Limits limits{};
    out.status = device.readLimits(limits);
    if (out.status.ok()) {
      fields.number("low_counts", limits.lowCounts);
      fields.number("high_counts", limits.highCounts);
    }
  } else if (is("read-offset")) {
    std::int16_t counts{};
    out.status = device.readTemperatureOffset(counts);
    if (out.status.ok()) fields.number("offset_counts", counts);
  } else if (is("bus")) {
    if (platform.busHz) fields.number("bus_hz", platform.busHz);
    else fields.add("bus_hz", "null");
    fields.number("authorized_mask", platform.discoverMask);
  } else if (is("xfer")) {
    if (!platform.counters) {
      out.status = ::TMP11x::Status::Error(::TMP11x::Err::UNSUPPORTED, "Missing adapter counter snapshot");
      return;
    }
    const auto counts = platform.counters(platform.user);
    fields.number("pointer_writes", counts.pointerWrites);
    fields.number("data_writes", counts.dataWrites);
    if (platform.protocol == Protocol::V2) {
      // Adapter totals include receives. Keep the two wire counters disjoint.
      fields.number("reads", std::int64_t{counts.reads} - counts.retainedReads);
      fields.number("retained_reads", counts.retainedReads);
#if TMP11X_CLI_HAS_SEGMENT || TMP11X_CLI_PROGRAM_RESET
      fields.number("general_calls", counts.generalCalls);
      fields.number("alert_responses", counts.alertResponses);
#endif
    } else fields.number("reads", counts.reads);
    fields.number("mux_writes", counts.muxWrites);
    fields.flag("saturated", counts.saturated);
  } else if (is("read") || is("latest") || is("read-retained")) temperature(device, commandName, fresh, out);
  else if (is("identity")) scalar(device, ::TMP11x::command::deviceId, out);
  else if (is("status") || is("config")) {
    scalar(device, ::TMP11x::command::config, out);
    if (platform.protocol == Protocol::V2 && out.status.ok()) {
      // readRegister captured this observation. A second read would consume flags again.
      fields.flag("trigger_ready", device.getSettingsSnapshot().config->triggerReady);
    }
  } else if (is("dump")) dump(device, out);
  else if (is("eeprom") || is("unique-id")) {
    EepromSnapshot scan{};
    out.status = device.readEepromSnapshot(scan);
    eepromFields(scan, out, false);
    // Scratch and persistent writes can both change the factory words.
    if (is("unique-id")) fields.add("provenance", "UNKNOWN");
  } else if (is("discover")) discovery(device, platform, out);
  else out.status = ::TMP11x::Status::Error(::TMP11x::Err::UNSUPPORTED, "Unavailable observation");
}
}  // namespace tmp11x_cli
