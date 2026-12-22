#include "Harness.h"
#include "ObservationProfile.h"
#include "../../examples/common/RegisterPolicy.h"

namespace {
using namespace cli_test;
using TMP11x::Model;
using TMP11x::OperationState;

void status(Harness& h, const std::string& command, const char* expected = "OK") {
  const auto reply = h.run(command);
  if (!field(reply, "status", expected)) {
    std::fprintf(stderr, "%s expected %s, received %s", command.c_str(), expected, reply.c_str());
    std::exit(1);
  }
}

void allowedTransfers(const Harness& h, bool supportsOffset) {
  for (const auto& t : h.f.bus.trace) {
    CHECK(t.address == 0x48 && !t.tx.empty());
    if (t.combinedRead) {
      CHECK(t.tx.size() == 1 && (t.tx[0] <= 8 || t.tx[0] == 15));
    } else {
      CHECK(t.tx.size() == 3);
      CHECK(t.tx[0] == 1 || t.tx[0] == 2 || t.tx[0] == 3 || (supportsOffset && t.tx[0] == 7));
    }
  }
}

void excludesScratch(Harness& h) {
  CHECK(h.run("help").find("scratch-write") == std::string::npos);
  CHECK(h.run("caps").find("scratch_write") == std::string::npos);
  const auto refusal = h.run("scratch-write 1 0 acknowledge-traceability-loss");
  CHECK(field(refusal, "cmd", "null") && field(refusal, "status", "INVALID_PARAM"));
  CHECK(h.f.bus.trace.empty());
}

void ordinaryBoardProfiles() {
  using tmp11x_cli::ObservationProfile;
  static constexpr ObservationProfile wire{"Arduino", "esp32s2", "boundary", 8, 39063};
  static constexpr ObservationProfile idf{"IDF", "esp32s3", "two-address", 3, 100000};
  static_assert(wire.validFrames() && !wire.frames.retainedTemperature);
  static_assert(idf.validFrames() && !idf.frames.retainedTemperature);
  static_assert(!ObservationProfile{"IDF", "esp32s3", "dedicated", 8, 100000}.validFrames());
  CHECK(std::string_view(wire.declaration) == "TMP11X-CLI:2:Arduino:esp32s2:boundary:8:39063:"
        "addressed-reset,observe,trace,trigger-only,volatile-cycle");
  CHECK(std::string_view(idf.declaration) == "TMP11X-CLI:2:IDF:esp32s3:two-address:3:100000:"
        "addressed-reset,observe,trace,trigger-only,volatile-cycle");
  const auto unbound = wire.platform();
  CHECK(unbound.protocol == tmp11x_cli::Protocol::V2 && unbound.busHz == 39063);
  CHECK(!unbound.discoveryBinding && !unbound.bindMask && !unbound.discoverMask);
  Harness h(Model::TMP117, [](Fixture& f) {
    f.advanceClock = true;
    auto p = idf.platform();
    p.session = 37;
    p.nowUs = f.platform(37).nowUs;
    p.user = &f;
    p.resolutionUs = 1;
    p.discoveryBinding = &f.config;
    p.bindMask = p.discoverMask = idf.mask;
    return p;
  });
  CHECK(field(h.send(request(1, "identity")), "reason", "envelope"));
  const auto version = h.send(request(1, "version", 0, tmp11x_cli::Protocol::V2));
  CHECK(field(version, "target", "esp32s3") && field(version, "protocol", "2"));
  const auto bus = h.run("bus");
  CHECK(field(bus, "bus_hz", "100000") && field(bus, "authorized_mask", "3"));
  const auto caps = h.run("caps");
  CHECK(field(caps, "trace", "1") && field(caps, "retained_temp", "0"));
  excludesScratch(h);
  for (auto cmd : {"general-call-reset", "alert-response", "eeprom unlock", "eeprom program",
                   "write 4 32768", "bind TMP117 0x00", "bind TMP117 0x0C"})
    status(h, cmd, "INVALID_PARAM");
  const auto second = h.run("bind TMP117M 73");
  CHECK(field(second, "status", "OK") && field(second, "model", "TMP117M") && field(second, "addr", "73"));
  status(h, "bind TMP117 74", "INVALID_CONFIG");
  CHECK(field(h.run("addr"), "addr", "73"));
  status(h, "bind TMP117 72");
  CHECK(h.f.bus.trace.empty());
  status(h, "adopt continuous 0 1 0 0 alert low threshold unmanaged");
  status(h, "read");
  const auto before = h.f.bus.trace.size();
  status(h, "read-retained", "UNSUPPORTED");
  CHECK(h.f.bus.trace.size() == before && h.f.counts.dataWrites == 0);
  allowedTransfers(h, true);
}

void retainedBoardProfile() {
  using tmp11x_cli::ObservationProfile;
  static constexpr ObservationProfile profile{"IDF", "esp32s3", "retained", 8, 100000};
  static_assert(profile.validFrames() && profile.frames.retainedTemperature);
  static_assert(!ObservationProfile{"IDF", "esp32s2", "retained", 8, 100000}.validFrames());
  static_assert(!ObservationProfile{"Arduino", "esp32s3", "retained", 3, 100000}.validFrames());
  static_assert(!ObservationProfile{"Arduino", "esp32s3", "retained", 8, 400000}.validFrames());
  CHECK(std::string_view(profile.declaration) == "TMP11X-CLI:2:IDF:esp32s3:retained:8:100000:"
        "addressed-reset,observe,retained-temp,trace,trigger-only,volatile-cycle");
  Harness h(Model::TMP117, [](Fixture& f) {
    f.advanceClock = true;
    if (profile.frames.retainedTemperature) f.enableRetainedTemperature();
    auto p = f.platform(37);
    p.protocol = profile.protocol;
    p.target = profile.target;
    p.busHz = profile.hz;
    p.bindMask = p.discoverMask = profile.mask;
    return p;
  }, 0x4B);
  CHECK(field(h.run("bus"), "authorized_mask", "8") && field(h.run("caps"), "retained_temp", "1"));
  excludesScratch(h);
  for (auto cmd : {"general-call-reset", "alert-response", "eeprom unlock", "eeprom program"})
    status(h, cmd, "INVALID_PARAM");
  CHECK(h.f.bus.trace.empty());
  status(h, "adopt continuous 0 1 0 0 alert low threshold unmanaged");
  status(h, "read");
  status(h, "read-retained");
  const auto& frame = h.f.bus.trace.back();
  CHECK(frame.address == 0x4B && frame.tx.empty() && frame.rxLen == 2);
  CHECK(h.f.counts.retainedReads == 1 && !h.f.counts.dataWrites);
}

void invalidAndForbidden() {
  Harness h;
  for (auto cmd : {"read 0x00", "bind TMP117 0x00", "bind TMP117 0x0C", "bind TMP114 72",
                   "bind TMP118 72", "reset general", "ara", "uid", "eeprom unlock", "eeprom program",
                   "eeprom 7 0", "write 4 32768", "raw 7 0", "alert-response", "general-call",
                   "average 8", "threshold 1 2", "stress", "mode oneshot", "avg 0", "limits 1",
                   "oneshot 2147483648", "watch 0 1", "watch 65536 1", "watch 1 0", "job start reset 99",
                   "job step 2", "job cancel 1", "job result 0", "offset -32769", "discover 12",
                   "begin --startup 1", "recover --startup 0", "invalidate 100", "stop 1"}) {
    status(h, cmd, "INVALID_PARAM");
  }
  // Every valid command name rejects extra arguments without dispatch.
  for (auto cmd : {"help", "version", "model", "addr", "caps", "health", "settings", "jobs", "bus",
                   "latest", "xfer", "read", "identity", "config", "status", "dump", "eeprom",
                   "discover", "unbind", "end", "shutdown", "reset"}) {
    status(h, std::string(cmd) + " unexpected", "INVALID_PARAM");
  }
  for (auto cmd : {"begin", "reset", "oneshot 500", "job start init 100", "offset 0"}) {
    CHECK(field(h.send(request(h.next + 1, cmd, 38)), "reason", "session"));
  }
  const auto help = h.run("help");
  CHECK(field(help, "status", "OK"));
  for (auto term : {"shutdown", "oneshot", "job:start", "job:result", "watch", "offset", "alert", "limits"}) {
    CHECK(help.find(term) != std::string::npos);
  }
  status(h, "bind TMP117 0x49", "INVALID_CONFIG");
  CHECK(h.f.bus.trace.empty());

  Harness noRoutes(Model::TMP117, [](Fixture& f) {
    tmp11x_cli::Platform platform{};
    platform.session = 37;
    platform.discoveryBinding = &f.config;
    platform.discoverMask = 1;
    return platform;
  });
  status(noRoutes, "bind TMP117 0x49", "INVALID_CONFIG");
  status(noRoutes, "bind TMP117 0x48", "INVALID_CONFIG");
  CHECK(noRoutes.f.device.identityInfo().i2cAddress == 0x48 && noRoutes.f.bus.trace.empty());
}

// Detect a stale discovery policy on the first frame after rebinding.
struct ModelProbe {
  template<Model model>
  static TMP11x::Status write(std::uint8_t a, const std::uint8_t* tx, std::size_t n,
                              std::uint32_t ms, void* ctx) {
    CHECK(static_cast<Fixture*>(ctx)->chip.model == model && n == 3 && tmp11x_example::writable<model>(tx));
    return Fixture::write(a, tx, n, ms, ctx);
  }
  template<Model model>
  static TMP11x::Status writeRead(std::uint8_t a, const std::uint8_t* tx, std::size_t n,
                                  std::uint8_t* rx, std::size_t m, std::uint32_t ms, void* ctx) {
    CHECK(static_cast<Fixture*>(ctx)->chip.model == model);
    return Fixture::read(a, tx, n, rx, m, ms, ctx);
  }
};

void modelRebind() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, [](Fixture& f) {
      auto p = f.platform(37);
      p.configureTransport = tmp11x_example::bindRegisters<ModelProbe>;
      f.config.model = f.chip.model == Model::TMP117 ? Model::TMP116 : Model::TMP117;
      p.configureTransport(f.config);
      return p;
    });
    h.f.advanceClock = true;
    status(h, std::string("bind ") + tmp11x_cli::modelName(model) + " 0x48");
    status(h, "bind TMP116 0x49", "INVALID_CONFIG");
    CHECK(h.f.bus.trace.empty() && h.f.device.identityInfo().model == model);
    status(h, "begin");
    const bool offset = model != Model::TMP116 && model != Model::TMP116N;
    status(h, "offset -384", offset ? "OK" : "UNSUPPORTED");
    status(h, "offset unmanaged", offset ? "OK" : "UNSUPPORTED");
    CHECK(h.f.chip.words[7] == (offset ? 0xFE80 : 0x3333));
    allowedTransfers(h, offset);
  }
}

void lifecycleAndSettings() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model);
    const bool offset = model != Model::TMP116 && model != Model::TMP116N;
    h.f.advanceClock = true;
    status(h, "end");
    status(h, "unbind");
    status(h, "read", "NOT_BOUND");
    for (auto cmd : {"offset 0", "offset unmanaged"}) {
      const auto refused = h.run(cmd);
      CHECK(field(refused, "status", "NOT_BOUND") && field(refused, "profile_trust", "UNKNOWN"));
      CHECK(field(refused, "write_possible", "0"));
    }
    status(h, std::string("bind ") + tmp11x_cli::modelName(model) + " 0x48");
    CHECK(h.f.bus.trace.empty());
    status(h, "begin");
    CHECK(h.f.device.isInitialized() && h.f.bus.trace.front().tx == std::vector<std::uint8_t>{15});
    const auto transfers = h.f.bus.trace.size();
    CHECK(!field(h.run("oneshot 100"), "status", "OK"));
    CHECK(!field(h.run("job start oneshot 100"), "status", "OK"));
    CHECK(!field(h.run("watch 1 1 --oneshot 100"), "status", "OK"));
    CHECK(h.f.bus.trace.size() == transfers);
    const auto changed = h.run("cycle 7");
    CHECK(field(changed, "status", "OK") && field(changed, "route_may_clear", "57344"));
    h.f.chip.words[1] |= 0x2000;
    h.f.chip.words[3] ^= 1;  // CONFIG is read before low-limit drift stops the setter.
    const auto priorWrites = h.f.counts.dataWrites;
    const auto drift = h.run("cycle 7");
    CHECK(field(drift, "status", "CONFIG_MISMATCH") && field(drift, "route_may_clear", "57344"));
    CHECK(field(drift, "profile_trust", "DIRTY") && field(drift, "write_possible", "0"));
    CHECK(h.f.counts.dataWrites == priorWrites);
    CHECK((h.f.chip.words[1] & 0x2000) == 0);
    status(h, "recover");
    status(h, "avg 64");
    status(h, "limits -32768 32767");
    for (auto comp : {"alert", "therm"}) for (auto pol : {"low", "high"}) for (auto pin : {"threshold", "ready"}) {
      status(h, std::string("alert ") + comp + " " + pol + " " + pin);
      const auto bits = (comp[0] == 't' ? 16 : 0) | (pol[0] == 'h' ? 8 : 0) | (pin[0] == 'r' ? 4 : 0);
      CHECK((h.f.chip.words[1] & 28) == bits);
    }
    CHECK(h.f.chip.words[2] == 0x7fff && h.f.chip.words[3] == 0x8000);
    CHECK((h.f.chip.words[1] & 0x03e0) == 0x03e0);
    if (offset) {
      status(h, "offset -32768");
      CHECK(h.f.chip.words[7] == 0x8000);
      CHECK(field(h.run("settings"), "managed_offset", "-32768"));
      status(h, "offset unmanaged");
      CHECK(h.f.chip.words[7] == 0x8000 && field(h.run("settings"), "managed_offset", "null"));
      status(h, "offset 0");
    } else {
      const auto before = h.f.bus.trace.size();
      for (auto cmd : {"offset 0", "offset unmanaged"}) {
        const auto refused = h.run(cmd);
        CHECK(field(refused, "status", "UNSUPPORTED") && field(refused, "profile_trust", "VERIFIED"));
        CHECK(field(refused, "write_possible", "0"));
      }
      status(h, "reset", "UNSUPPORTED");
      CHECK(!field(h.run("job start configure 500 shutdown 0 1 -12 45 alert low threshold 1"), "status", "OK"));
      CHECK(h.f.bus.trace.size() == before && h.f.chip.words[7] == 0x3333);
    }
    status(h, "shutdown");
    const auto shutdownWord = h.f.chip.words[1];
    status(h, "mode continuous");
    status(h, "mode shutdown");
    CHECK(h.f.chip.words[1] == shutdownWord && (shutdownWord & 0x0c00) == 0x0400);
    status(h, "avg 1");
    h.f.shotCounts = -23;
    const auto one = h.run("oneshot 1000");
    CHECK(field(one, "source", "ONE_SHOT") && field(one, "fresh", "1") && field(one, "counts", "-23"));
    const auto beforeEnd = h.f.bus.trace.size();
    status(h, "end");
    CHECK(!h.f.device.isInitialized() && h.f.device.isBound() && h.f.bus.trace.size() == beforeEnd);
    h.f.advanceClock = false;
    status(h, "begin", "WORK_LIMIT");
    CHECK(h.f.bus.trace.size() == beforeEnd + 1);  // FIRST_ACK cannot reach the guard on a frozen clock.
    CHECK(h.f.bus.trace[beforeEnd].tx == std::vector<std::uint8_t>{15});
    h.f.advanceClock = true;
    status(h, "begin");
    CHECK(h.f.device.getSettingsSnapshot().desired.mode == TMP11x::Mode::SHUTDOWN);
    const auto beforeInvalidate = h.f.bus.trace.size();
    status(h, "invalidate");
    CHECK(h.f.bus.trace.size() == beforeInvalidate && !h.f.device.isInitialized());
    status(h, "recover");
    if (offset) status(h, "reset");
    allowedTransfers(h, offset);
  }
  for (const auto guard : {0x8000, 0x4000}) {
    Harness h;
    h.f.advanceClock = true;
    status(h, "begin");
    const auto writes = h.f.counts.dataWrites;
    h.f.chip.words[4] = static_cast<std::uint16_t>(guard);
    const auto result = h.run("limits -30 20");
    CHECK(!field(result, "status", "OK") && h.f.counts.dataWrites == writes);
    allowedTransfers(h, true);
  }
}

void serviceOnce(Harness& h) {
  const auto before = h.f.bus.trace.size();
  h.cli.service();
  CHECK(h.f.bus.trace.size() <= before + 1);
}

tmp11x_cli::Platform protocol2(Fixture& f) {
  f.advanceClock = true;
  auto platform = f.platform(37);
  platform.protocol = tmp11x_cli::Protocol::V2;
  return platform;
}

tmp11x_cli::Platform withRetainedTemp(Fixture& f) {
  f.enableRetainedTemperature();
  return protocol2(f);
}

void typedChecks() {
  Harness legacy;
  for (auto cmd : {"wait-hint", "take-events", "verify", "probe", "read-limits", "read-offset", "forget-pointer"})
    status(legacy, cmd, "INVALID_PARAM");
  CHECK(legacy.f.bus.trace.empty());
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, withRetainedTemp);
    const bool offset = model != Model::TMP116 && model != Model::TMP116N;
    for (auto cmd : {"bind TMP119M 72", "pec", "crc", "fault-queue 1", "extended-mode 1", "sample-count",
                     "probe 15", "take-events 1", "verify 0", "read-limits 1", "read-offset 7", "wait-hint 1"})
      status(h, cmd, "INVALID_PARAM");
    status(h, "verify", "NOT_INITIALIZED");
    status(h, "read-limits", "NOT_INITIALIZED");
    CHECK(h.f.bus.trace.empty());
    status(h, "probe");
    CHECK(h.f.counts.reads == 1 && h.f.bus.trace.back().tx[0] == 15);
    CHECK(field(h.run("health"), "successes", "0"));
    status(h, "config");
    const auto events = h.run("take-events");
    CHECK(field(events, "pending_high", "1") && field(events, "pending_low", "1"));
    CHECK(field(h.run("take-events"), "pending_high", "0") && h.f.counts.reads == 2);
    status(h, "job auto 0");
    status(h, "job start init 100");
    status(h, "job step", "IN_PROGRESS");
    const auto slot = h.f.device.getOperationSnapshot();
    CHECK(slot.nextPollAtMs);
    const auto before = h.f.counts.reads;
    CHECK(field(h.run("wait-hint"), "next_poll_ms", std::to_string(*slot.nextPollAtMs)));
    status(h, "verify", "BUSY");
    status(h, "forget-pointer", "BUSY");
    status(h, "job cancel", "CANCELLED");
    CHECK(field(h.run("wait-hint"), "op_status", "CANCELLED"));
    status(h, "job result 1");
    CHECK(field(h.run("wait-hint"), "next_poll_ms", "null") && h.f.counts.reads == before);
    status(h, "adopt continuous 0 1 0 0 alert low threshold unmanaged");
    const auto adopted = h.f.counts.reads;
    const auto verify = h.run("verify");
    CHECK(field(verify, "trust", "VERIFIED") && field(verify, "route_may_clear", "57344"));
    CHECK(h.f.counts.reads == adopted + (offset ? 4 : 3));
    const auto limits = h.run("read-limits");
    CHECK(field(limits, "low_counts", "0") && field(limits, "high_counts", "0"));
    if (offset) CHECK(field(h.run("read-offset"), "offset_counts", "13107"));
    else status(h, "read-offset", "UNSUPPORTED");
    CHECK(h.f.counts.reads == adopted + (offset ? 7 : 5));
    status(h, "read");
    status(h, "forget-pointer");
    status(h, "read-retained", "MEASUREMENT_NOT_READY");
    CHECK(h.f.counts.retainedReads == 0 && h.f.counts.dataWrites == 0);
    h.f.shortAt = h.f.counts.reads + 2;
    const auto partial = h.run("read-limits");
    CHECK(field(partial, "status", "I2C_SHORT_TRANSFER") && partial.find("low_counts=") == std::string::npos);
    h.f.shortAt = h.f.counts.reads + 1;
    CHECK(field(h.run("verify"), "status", "I2C_SHORT_TRANSFER"));
    CHECK(field(h.run("take-events"), "alert_loss", "1"));
    CHECK(h.f.counts.reads == h.f.shortAt && h.f.counts.dataWrites == 0);
  }
}

void resetUnverified() {
  constexpr auto reset = "reset-unverified";
  Harness legacy;
  status(legacy, reset, "INVALID_PARAM");
  CHECK(legacy.run("help").find(reset) == std::string::npos && legacy.f.bus.trace.empty());
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, protocol2);
    auto& trace = h.f.bus.trace;
    CHECK(h.run("help").find(reset) != std::string::npos);
    status(h, "reset-unverified 0", "INVALID_PARAM");
    if (model == Model::TMP116 || model == Model::TMP116N) {
      status(h, reset, "UNSUPPORTED");
      CHECK(trace.empty());
      continue;
    }
    status(h, "reset", "NOT_INITIALIZED");
    h.f.chip.words[1] = 0xEDAD;
    const auto issued = h.run(reset);
    CHECK(field(issued, "status", "OK") && field(issued, "acknowledged", "1"));
    CHECK(field(issued, "config_raw", std::to_string(0xEDAD)) && field(issued, "command_word", "1454"));
    CHECK(field(issued, "observed_flags", "57344") && field(issued, "first_source", "7"));
    CHECK(field(issued, "pending_high", "1") && field(issued, "pending_low", "1") && field(issued, "alert_loss", "1"));
    CHECK(field(issued, "write_attempts", "1") && field(issued, "completed_at", std::to_string(h.f.tick)));
    CHECK(field(issued, "profile_trust", "UNKNOWN") && field(issued, "startup_proven", "0"));
    CHECK(field(issued, "initialized", "0") && !h.f.device.getSettingsSnapshot().config);
    CHECK(trace.size() == 4 && trace[0].tx[0] == 15 && trace[1].tx[0] == 4 && trace[2].tx[0] == 1);
    CHECK(trace[3].tx == std::vector<std::uint8_t>({1, 5, 0xAE}));
    allowedTransfers(h, true);
    status(h, "reset", "NOT_INITIALIZED");
    CHECK(trace.size() == 4);
    status(h, "begin");
    trace.clear();
    status(h, reset, "INVALID_CONFIG");
    CHECK(trace.empty());
    h.f.chip.words[1] ^= 8;
    status(h, "config");
    trace.clear();
    status(h, reset, "CONFIG_DIRTY");
    status(h, "invalidate");
    status(h, reset, "CONFIG_DIRTY");
    status(h, "unbind");
    status(h, reset, "NOT_BOUND");
    CHECK(trace.empty());
  }

  Harness h(Model::TMP117, protocol2);
  status(h, "watch 2 10");
  status(h, reset, "BUSY");
  status(h, "stop");
  status(h, "trace-ready 2 500 3000");
  status(h, reset, "BUSY");
  status(h, "stop");
  status(h, reset, "BUSY");
  status(h, "stop");
  status(h, "job start init 1000");
  status(h, reset, "BUSY");
  status(h, "job cancel", "CANCELLED");
  status(h, reset, "BUSY");
  status(h, "job result 1");
  CHECK(h.f.bus.trace.empty());
  status(h, "identity");
  h.f.chip.words[15] = 0x3117;
  status(h, reset, "INVALID_CONFIG");
  CHECK(h.f.bus.trace.size() == 2);
  h.f.chip.words[15] = 0x1116;
  status(h, reset, "IDENTITY_MISMATCH");
  CHECK(h.f.bus.trace.size() == 3 && !h.f.counts.dataWrites);

  Harness unsafe(Model::TMP119, protocol2);
  unsafe.f.chip.words[4] = 0x8000;
  const auto refusal = unsafe.run(reset);
  CHECK(field(refusal, "status", "EEPROM_UNSAFE") && field(refusal, "guard_raw", "32768"));
  unsafe.f.chip.words[4] = 0;
  status(unsafe, reset, "EEPROM_UNSAFE");
  CHECK(unsafe.f.bus.trace.size() == 2 && !unsafe.f.counts.dataWrites);
  for (auto outcome : {TMP11x::Err::I2C_SHORT_TRANSFER, TMP11x::Err::I2C_NACK_DATA, TMP11x::Err::OPERATION_TIMEOUT}) {
    Harness fault(Model::TMP117, protocol2);
    if (outcome == TMP11x::Err::I2C_SHORT_TRANSFER) fault.f.shortAt = 3;
    if (outcome == TMP11x::Err::I2C_NACK_DATA) {
      fault.f.bus.script.resize(4);
      fault.f.bus.script.back().status = TMP11x::Status::Error(outcome, "ambiguous");
    }
    if (outcome == TMP11x::Err::OPERATION_TIMEOUT) {
      fault.f.config.operationTimeoutMs = 11;  // Completion at tick 112, origin at tick 101.
      CHECK(fault.f.device.bind(fault.f.config).ok());
    }
    const auto reply = fault.run(reset);
    CHECK(field(reply, "status", TMP11x::errorName(outcome)) && field(reply, "alert_loss", "1"));
    CHECK(field(reply, "acknowledged", outcome == TMP11x::Err::OPERATION_TIMEOUT ? "1" : "0"));
    if (outcome == TMP11x::Err::I2C_SHORT_TRANSFER) {
      CHECK(field(reply, "failed_read", "1") && field(reply, "config_raw", "null"));
      CHECK(field(reply, "command_word", "null") && fault.f.bus.trace.size() == 3);
    } else {
      CHECK(field(reply, "command_word", "2") && field(reply, "write_possible", "1"));
      CHECK(fault.f.bus.trace.size() == 4 && fault.f.counts.dataWrites == 1);
    }
    allowedTransfers(fault, true);
  }
}

void triggerOnly() {
  const auto adopt = "adopt shutdown 0 1 0 0 alert low threshold unmanaged";
  Harness legacy;
  status(legacy, "trigger-only", "INVALID_PARAM");
  CHECK(legacy.run("help").find("trigger-only") == std::string::npos && legacy.f.bus.trace.empty());
  CHECK(legacy.run("config").find("trigger_ready") == std::string::npos);
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, protocol2);
    CHECK(h.run("help").find("trigger-only") != std::string::npos);
    status(h, "trigger-only 100", "INVALID_PARAM");
    status(h, "trigger-only", "NOT_INITIALIZED");
    CHECK(h.f.bus.trace.empty());
    status(h, "adopt continuous 0 1 0 0 alert low threshold unmanaged");
    h.f.bus.trace.clear();
    status(h, "trigger-only", "INVALID_CONFIG");
    CHECK(h.f.bus.trace.empty());
    status(h, "end");
    h.f.chip.applyConfigWord(0x2400);
    status(h, adopt);
    status(h, "read");
    h.f.bus.trace.clear();
    const auto issued = h.run("trigger-only");
    CHECK(field(issued, "status", "OK") && field(issued, "acknowledged", "1"));
    CHECK(field(issued, "completed_at", std::to_string(h.f.tick)) && field(issued, "generation", "1"));
    CHECK(field(issued, "route_may_clear", "0") && field(issued, "write_attempts", "1"));
    CHECK(issued.find("fresh=") == std::string::npos && issued.find("raw=") == std::string::npos);
    const auto& trace = h.f.bus.trace;
    CHECK(trace.size() == 2 && trace[0].combinedRead && trace[0].rxLen == 2);
    CHECK(trace[0].tx == std::vector<std::uint8_t>({4}));
    CHECK(!trace[1].combinedRead && trace[1].tx == std::vector<std::uint8_t>({1, 12, 0}));
    CHECK(field(h.run("config"), "trigger_ready", "0"));
    CHECK(h.f.chip.addOneShotConversion(3200));
    const auto ready = h.run("status");
    CHECK(field(ready, "ready", "1") && field(ready, "trigger_ready", "1") && trace.size() == 4);
    CHECK(field(h.run("config"), "trigger_ready", "0"));
    CHECK(field(h.run("latest"), "counts", "-128"));
    status(h, "trigger-only");
    status(h, "trigger-only");
    h.f.chip.words[1] |= 0x2000;
    const auto lost = h.run("config");
    CHECK(field(lost, "ready", "1") && field(lost, "trigger_ready", "0"));
    h.f.chip.words[1] |= 8;
    status(h, "config");
    allowedTransfers(h, model != Model::TMP116 && model != Model::TMP116N);
    h.f.bus.trace.clear();
    status(h, "trigger-only", "CONFIG_DIRTY");
    CHECK(trace.empty());
  }

  Harness h(Model::TMP117, protocol2);
  h.f.chip.words[1] = 0x0400;
  status(h, adopt);
  h.f.bus.trace.clear();
  status(h, "watch 2 10");
  status(h, "trigger-only", "BUSY");
  status(h, "stop");
  status(h, "trace-ready 2 500 3000");
  status(h, "trigger-only", "BUSY");
  status(h, "stop");
  status(h, "trigger-only", "BUSY");
  status(h, "stop");
  status(h, "job start read 1000");
  status(h, "trigger-only", "BUSY");
  status(h, "job cancel", "CANCELLED");
  status(h, "trigger-only", "BUSY");
  status(h, "job result 1");
  CHECK(h.f.bus.trace.empty());
  h.f.chip.words[4] = 0x4000;
  const auto busy = h.run("trigger-only");
  CHECK(field(busy, "status", "MEASUREMENT_NOT_READY") && field(busy, "completed_at", "null"));
  CHECK(field(busy, "acknowledged", "0") && field(busy, "generation", "null"));
  h.f.chip.words[4] = 0x8000;
  status(h, "trigger-only", "EEPROM_UNSAFE");
  h.f.chip.words[4] = 0;
  status(h, "trigger-only", "EEPROM_UNSAFE");
  CHECK(h.f.bus.trace.size() == 2 && !h.f.counts.dataWrites);

  for (bool late : {false, true}) {
    Harness fault(Model::TMP117, protocol2);
    fault.f.config.i2cWrite = [](std::uint8_t addr, const std::uint8_t* tx, std::size_t n,
                                 std::uint32_t timeout, void* user) {
      auto& f = *static_cast<Fixture*>(user);
      auto result = Fixture::write(addr, tx, n, timeout, user);
      if (result.ok()) f.tick += f.config.operationTimeoutMs;
      return result;
    };
    CHECK(fault.f.device.bind(fault.f.config).ok());
    fault.f.chip.words[1] = 0x0400;
    status(fault, adopt);
    if (!late) {
      fault.f.bus.script.resize(2);
      auto& write = fault.f.bus.script.back();
      write.status = TMP11x::Status::Error(TMP11x::Err::I2C_NACK_DATA, "lost write");
      write.failedWriteWord = 0x0C00;
    }
    const auto result = fault.run("trigger-only");
    CHECK(field(result, "status", late ? "OPERATION_TIMEOUT" : "I2C_NACK_DATA"));
    CHECK(field(result, "acknowledged", late ? "1" : "0") && field(result, "generation", "1"));
    CHECK(field(result, "profile_trust", late ? "VERIFIED" : "DIRTY"));
    CHECK(field(result, "completed_at", std::to_string(fault.f.tick)) && fault.f.counts.dataWrites == 1);
    fault.f.shortAt = fault.f.counts.reads + 1;
    const auto missing = fault.run("config");
    CHECK(field(missing, "possible_cleared", "57344") && missing.find("trigger_ready") == std::string::npos);
    fault.f.chip.words[1] |= 0x2000;
    CHECK(field(fault.run("config"), "trigger_ready", "0"));
    allowedTransfers(fault, true);
  }
}

void retainedTemperature() {
  const auto adopt = "adopt continuous 0 1 0 0 alert low threshold unmanaged";
  Harness legacy;
  status(legacy, "read-retained", "INVALID_PARAM");
  CHECK(legacy.run("help").find("read-retained") == std::string::npos && legacy.f.bus.trace.empty());
  CHECK(legacy.run("xfer").find("retained_reads") == std::string::npos);

  Harness disabled(Model::TMP117, protocol2);
  CHECK(field(disabled.run("caps"), "retained_temp", "0"));
  status(disabled, adopt);
  status(disabled, "read");
  status(disabled, "read-retained", "UNSUPPORTED");
  CHECK(disabled.f.counts.reads == 7 && disabled.f.counts.retainedReads == 0);

  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, withRetainedTemp);
    CHECK(h.run("help").find("read-retained") != std::string::npos);
    CHECK(field(h.run("caps"), "retained_temp", "1"));
    status(h, "read-retained extra", "INVALID_PARAM");
    status(h, "read-retained", "NOT_INITIALIZED");
    CHECK(h.f.bus.trace.empty());
    CHECK(field(h.run("read"), "source", "REGISTER"));
    status(h, "read-retained", "NOT_INITIALIZED");
    status(h, adopt);
    status(h, "read-retained", "MEASUREMENT_NOT_READY");
    status(h, "read");
    allowedTransfers(h, model != Model::TMP116 && model != Model::TMP116N);
    const auto combined = h.f.counts.pointerWrites;
    h.f.chip.words[0] = 0xff81;
    h.f.chip.words[1] |= 0xe000;
    const auto read = h.run("read-retained");
    CHECK(field(read, "status", "OK") && field(read, "raw", "65409") && field(read, "counts", "-127"));
    CHECK(field(read, "source", "LATEST") && field(read, "fresh", "0") && field(read, "cleared", "8192"));
    CHECK(field(read, "trust", "VERIFIED") && h.f.chip.words[1] == 0xc000);
    const auto& frame = h.f.bus.trace.back();
    CHECK(!frame.combinedRead && frame.tx.empty() && frame.txLen == 0 && frame.address == 0x48);
    CHECK(frame.rxLen == 2 && frame.rx == (std::vector<std::uint8_t>{0xff, 0x81}));
    CHECK(field(h.run("latest"), "raw", "65409"));
    status(h, "read-retained");
    h.f.shortAt = h.f.counts.reads + 1;
    h.f.chip.words[0] = 0x8000;
    h.f.chip.words[1] |= 0x2000;
    const auto shortRead = h.run("read-retained");
    CHECK(field(shortRead, "status", "I2C_SHORT_TRANSFER") && field(shortRead, "possible_cleared", "8192"));
    CHECK(field(shortRead, "raw", "null") && h.f.chip.words[1] == 0xc000);
    CHECK(field(h.run("latest"), "raw", "65409"));
    status(h, "read-retained", "MEASUREMENT_NOT_READY");
    CHECK(field(h.run("xfer"), "retained_reads", "3") && h.f.counts.reads == combined + 3);
    CHECK(h.f.counts.pointerWrites == combined && h.f.bus.trace.size() == combined + 3);

    for (auto cmd : {"config", "identity", "dump", "unique-id", "discover"}) {
      status(h, "read");
      status(h, cmd);
      status(h, "read-retained", "MEASUREMENT_NOT_READY");
    }
    status(h, "read");
    h.f.device.invalidateRetainedPointer();
    status(h, "read-retained", "MEASUREMENT_NOT_READY");
    h.f.chip.words[1] ^= 4;
    status(h, "config");
    status(h, "read");
    status(h, "read-retained", "CONFIG_DIRTY");
    CHECK(h.f.counts.retainedReads == 3 && !h.f.counts.dataWrites);
  }

  Harness probe(Model::TMP117, [](Fixture& f) {
    auto platform = withRetainedTemp(f);
    platform.discoverMask = 2;  // Probe another target only.
    return platform;
  });
  status(probe, adopt);
  status(probe, "read");
  status(probe, "discover", "I2C_NACK_ADDR");
  status(probe, "read-retained", "MEASUREMENT_NOT_READY");
  CHECK(probe.f.bus.trace.back().address == 0x49 && !probe.f.counts.retainedReads);

  Harness h(Model::TMP117, withRetainedTemp);
  status(h, adopt);
  status(h, "watch 2 10");
  status(h, "read-retained", "BUSY");
  status(h, "stop");
  status(h, "trace-ready 2 500 3000");
  status(h, "read-retained", "BUSY");
  status(h, "stop");
  status(h, "read-retained", "BUSY");
  status(h, "stop");
  status(h, "job start read 1000");
  status(h, "read-retained", "BUSY");
  status(h, "job step");
  status(h, "read-retained", "BUSY");
  status(h, "job result 1");
  status(h, "read-retained");
  CHECK(h.f.counts.retainedReads == 1 && h.f.counts.pointerWrites == 7 && !h.f.counts.dataWrites);
}

void powerOnImage() {
  const std::string capture = "power-on-image witnessed-reload same-target stable-power exclusive no-writes";
  const std::string profile = " continuous 0 1 0 0 alert low threshold unmanaged";
  const auto compare = "compare-defaults 1 7" + profile;
  Harness legacy;
  status(legacy, capture, "INVALID_PARAM");
  status(legacy, compare, "INVALID_PARAM");
  CHECK(legacy.run("help").find("power-on-image") == std::string::npos && legacy.f.bus.trace.empty());

  Harness guarded(Model::TMP117, protocol2);
  CHECK(guarded.run("help").find("compare-defaults:ID:FIELDS") != std::string::npos);
  for (auto arg : {"witnessed-reload", "same-target", "stable-power", "exclusive", "no-writes"}) {
    auto invalid = capture;
    invalid.replace(invalid.find(arg), std::string(arg).size(), "unknown");
    status(guarded, invalid, "INVALID_PARAM");
  }
  status(guarded, "power-on-image", "INVALID_PARAM");
  status(guarded, capture + " extra", "INVALID_PARAM");
  for (auto args : {"0 7", "1 0", "1 16", "1 01"}) {
    status(guarded, std::string("compare-defaults ") + args + profile, "INVALID_PARAM");
  }
  status(guarded, compare, "RESULT_NOT_AVAILABLE");
  auto busy = [&] {
    status(guarded, capture, "BUSY");
    status(guarded, compare, "BUSY");
  };
  status(guarded, "watch 2 10");
  busy();
  status(guarded, "stop");
  status(guarded, "trace-ready 2 500 3000");
  busy();
  status(guarded, "stop");
  busy();
  status(guarded, "stop");
  status(guarded, "job start init 100");
  busy();
  status(guarded, "job cancel", "CANCELLED");
  busy();
  status(guarded, "job result 1");
  CHECK(guarded.f.bus.trace.empty());

  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    const bool offset = model != Model::TMP116 && model != Model::TMP116N;
    Harness h(model, protocol2);
    h.f.chip.words[1] = 0xe801;  // Flags, MOD1 and bit 0 are outside the stored mask.
    h.f.chip.words[7] = 0xfffe;
    const auto image = h.run(capture);
    CHECK(field(image, "qualified", "1") && field(image, "rows", "9") && field(image, "failed_ptr", "null"));
    CHECK(field(image, "last_config_source", "8") && field(image, "first_source", "8"));
    CHECK(field(image, "cleared", "57344") && field(image, "pending_high", "1"));
    CHECK(image.find(offset ? "ptr=7 reg=OFFSET raw=65534 counts=-2" :
                              "ptr=7 reg=EEPROM3 raw=65534 counts=null") != std::string::npos);
    CHECK(!h.f.device.isInitialized() && field(h.run("settings"), "trust", "UNKNOWN"));
    CHECK(field(h.run(compare), "matching_fields", "7"));
    CHECK(field(h.run("compare-defaults 1 6 continuous 0 1 -1 0 alert low threshold unmanaged"),
                "matching_fields", "4"));
    status(h, "compare-defaults 1 8" + profile, offset ? "INVALID_PARAM" : "UNSUPPORTED");
    const auto managed = h.run("compare-defaults 1 15 continuous 0 1 0 0 alert low threshold -2");
    CHECK(field(managed, "status", offset ? "OK" : "UNSUPPORTED"));
    CHECK(field(managed, "matching_fields", offset ? "15" : "0"));
    status(h, "compare-defaults 2 7" + profile, "RESULT_NOT_AVAILABLE");
    status(h, compare);
    status(h, "invalidate");
    status(h, compare, "RESULT_NOT_AVAILABLE");
    const std::uint8_t expected[]{15, 4, 1, 2, 3, 5, 6, 7, 8};
    CHECK(h.f.bus.trace.size() == 9 && h.f.counts.dataWrites == 0);
    for (std::size_t n = 0; n < 9; ++n) {
      const auto& t = h.f.bus.trace[n];
      CHECK(t.combinedRead && t.address == 0x48 && t.tx == std::vector<std::uint8_t>{expected[n]});
    }
  }
  Harness fresh(Model::TMP117, protocol2);
  status(fresh, capture);
  status(fresh, capture);
  status(fresh, compare, "RESULT_NOT_AVAILABLE");
  status(fresh, "compare-defaults 2 7" + profile);
  CHECK(fresh.f.counts.reads == 18 && fresh.f.counts.dataWrites == 0);

  for (auto guard : {0x4000, 0x8000, 0xc000}) {
    Harness h(Model::TMP117, protocol2);
    h.f.chip.words[4] = static_cast<std::uint16_t>(guard);
    const auto end = h.run(capture);
    CHECK(field(end, "status", guard & 0x8000 ? "EEPROM_UNSAFE" : "MEASUREMENT_NOT_READY"));
    CHECK(field(end, "failed_ptr", "4") && field(end, "qualified", "0") && h.f.counts.reads == 2);
    status(h, compare, "RESULT_NOT_AVAILABLE");
    CHECK(h.f.counts.dataWrites == 0 && h.f.chip.words[1] == 0xe000);
  }
  Harness h(Model::TMP117, protocol2);
  h.f.chip.words[1] |= 0x1000;
  const auto busyConfig = h.run(capture);
  CHECK(field(busyConfig, "status", "MEASUREMENT_NOT_READY") && field(busyConfig, "failed_ptr", "1"));
  CHECK(field(busyConfig, "qualified", "0") && field(busyConfig, "last_config_source", "8"));
  CHECK(h.f.counts.reads == 3 && h.f.chip.words[1] == 0x1000);
  h.f.chip.words[15] = 0x1117;
  status(h, capture, "INVALID_CONFIG");
  h.f.chip.words[15] = 0x1116;
  status(h, capture, "IDENTITY_MISMATCH");
  CHECK(h.f.counts.reads == 5 && h.f.counts.dataWrites == 0);
}

void adoption() {
  const std::string candidate = "continuous 0 1 0 0 alert low threshold unmanaged";
  const auto sync = "adopt " + candidate;
  const auto start = "job start adopt 1000 " + candidate;
  Harness legacy;
  CHECK(legacy.run("help").find("adopt") == std::string::npos);
  status(legacy, sync, "INVALID_PARAM");
  status(legacy, start, "INVALID_PARAM");
  CHECK(legacy.f.bus.trace.empty());
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    const bool offset = model != Model::TMP116 && model != Model::TMP116N;
    for (bool job : {false, true}) {
      Harness h(model, protocol2);
      const std::string prefix = job ? "job start adopt 1000 " : "adopt ";
      status(h, prefix + candidate + " reload", "INVALID_PARAM");
      status(h, prefix + "continuous 0 1 1 0 therm low threshold unmanaged", "INVALID_CONFIG");
      if (!offset) status(h, prefix + "continuous 0 1 0 0 alert low threshold 0", "UNSUPPORTED");
      CHECK(h.f.bus.trace.empty());
      std::string result;
      if (job) {
        status(h, "job auto 0");
        CHECK(field(h.run(start), "kind", "ADOPT"));
        status(h, sync, "BUSY");
        CHECK(h.f.bus.trace.empty());
        for (int step = 0; step < 20 && h.f.device.operationActive(); ++step) {
          const auto before = h.f.bus.trace.size();
          h.run("job step");
          CHECK(h.f.bus.trace.size() <= before + 1);
        }
        status(h, sync, "BUSY");
        status(h, "job result 2", "TOKEN_MISMATCH");
        result = h.run("job result 1");
        CHECK(field(result, "op_status", "OK") && field(result, "kind", "ADOPT"));
        CHECK(field(result, "callbacks", offset ? "6" : "5"));
      } else {
        result = h.run(sync);
        CHECK(field(result, "profile_trust", "VERIFIED") && field(result, "write_attempts", "0"));
      }
      CHECK(field(result, "status", "OK") && field(result, "write_possible", "0"));
      CHECK(field(result, "live_match", "1") && field(result, "defaults_match", "0"));
      CHECK(field(result, "config_raw", "57344") && field(result, "observed_flags", "57344"));
      CHECK(field(result, "offset_raw", offset ? "13107" : "null"));
      CHECK(field(h.run("settings"), "managed_offset", "null") && h.f.device.isInitialized());
      status(h, sync, "INVALID_CONFIG");
      const std::uint8_t expected[]{15, 4, 1, 2, 3, 7};
      CHECK(h.f.bus.trace.size() == (offset ? 6u : 5u) && h.f.counts.dataWrites == 0);
      for (std::size_t n = 0; n < h.f.bus.trace.size(); ++n) {
        const auto& transfer = h.f.bus.trace[n];
        CHECK(transfer.combinedRead && transfer.tx == std::vector<std::uint8_t>{expected[n]});
      }
      allowedTransfers(h, offset);
    }
  }
  Harness h(Model::TMP119, protocol2);
  h.f.chip.words[1] = 0x0c00;
  status(h, "adopt shutdown 0 1 0 0 alert low threshold unmanaged", "CONFIG_MISMATCH");
  h.f.chip.words[1] = 0x0800;
  const auto mismatch = h.run("adopt continuous 0 1 0 0 alert low threshold -1");
  CHECK(field(mismatch, "status", "CONFIG_MISMATCH") && field(mismatch, "failed_ptr", "7"));
  CHECK(field(mismatch, "offset_raw", "13107") && field(mismatch, "profile_trust", "UNKNOWN"));
  CHECK(!h.f.device.isInitialized() && field(h.run("settings"), "managed_offset", "null"));
  status(h, "adopt continuous 0 1 0 0 alert low threshold 13107");
  CHECK(field(h.run("settings"), "managed_offset", "13107") && h.f.counts.dataWrites == 0);
}

void manualAndAutomatic() {
  Harness h;
  CHECK(field(h.run("job auto"), "auto", "1"));
  status(h, "job auto 0");
  CHECK(field(h.run("job start init 10"), "token", "1"));
  h.f.tick += 10;
  serviceOnce(h);
  CHECK(field(h.run("jobs"), "state", "ACTIVE"));
  CHECK(!field(h.run("job step"), "status", "OK"));
  CHECK(field(h.run("jobs"), "state", "RESULT_PENDING"));
  status(h, "read", "BUSY");
  status(h, "job result 2", "TOKEN_MISMATCH");
  const auto expired = h.run("job result 1");
  const auto end = expired.find('\n');
  CHECK(end != std::string::npos && field(expired.substr(0, end), "type", "operation"));
  CHECK(field(expired.substr(0, end), "op_status", "OPERATION_TIMEOUT") && field(expired.substr(0, end), "token", "1"));
  CHECK(field(expired.substr(end + 1), "type", "end") && field(expired.substr(end + 1), "rows", "1"));
  status(h, "job result 1", "RESULT_NOT_AVAILABLE");
  CHECK(h.f.bus.trace.empty());

  h.f.advanceClock = true;
  status(h, "job auto 1");
  status(h, "job start init 1000");
  const auto before = h.f.bus.trace.size();
  h.run("job step");
  serviceOnce(h);
  CHECK(h.f.bus.trace.size() <= before + 1);
  // Leave the passive jobs reply stalled while the owner drives initialization.
  const auto pending = request(++h.next, "jobs");
  CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(pending.data()), pending.size()) == pending.size());
  for (int i = 0; i < 500 && h.f.device.getOperationSnapshot().state == OperationState::ACTIVE; ++i) serviceOnce(h);
  CHECK(h.cli.pending() && h.f.device.getOperationSnapshot().state == OperationState::RESULT_PENDING);
  h.drain(1);
  CHECK(field(h.run("job result 2"), "op_status", "OK"));

  for (const auto cmd : {"recover", "configure 1000 continuous 0 1 -12 45 alert low threshold 0", "read", "tryfresh"}) {
    std::string start = std::string("job start ") + cmd;
    if (start.find("configure") == std::string::npos) start += " 1000";
    h.f.chip.words[1] |= 0x2000;
    status(h, start);
    auto serial = h.f.device.getOperationSnapshot().token.serial;
    for (int i = 0; i < 500 && h.f.device.getOperationSnapshot().state == OperationState::ACTIVE; ++i) serviceOnce(h);
    const auto result = h.run("job result " + std::to_string(serial));
    if (!field(result, "op_status", "OK")) std::fprintf(stderr, "%s -> %s", cmd, result.c_str());
    CHECK(field(result, "type", "operation") && field(result, "op_status", "OK"));
    CHECK(field(result, "last_physical_status", "OK"));
    if (std::string_view(cmd) == "tryfresh") {
      CHECK(field(result, "ready_at_admission", "0") && field(result, "observed_flags", "8192"));
    }
  }
  // An earlier diagnostic can acknowledge READY and leave it with this generation.
  h.f.chip.words[1] |= 0x2000;
  status(h, "config");
  status(h, "job start tryfresh 1000");
  const auto retained = h.f.device.getOperationSnapshot().token.serial;
  serviceOnce(h);  // EEPROM guard
  serviceOnce(h);  // TEMP
  const auto fresh = h.run("job result " + std::to_string(retained));
  CHECK(field(fresh, "op_status", "OK") && field(fresh, "callbacks", "2"));
  CHECK(field(fresh, "ready_at_admission", "1") && field(fresh, "observed_flags", "0"));
  CHECK(field(h.run("settings"), "low_counts", "-12"));
  status(h, "shutdown");
  h.f.shotCounts = 37;
  status(h, "job start oneshot 1000");
  const auto token = h.f.device.getOperationSnapshot().token.serial;
  for (int i = 0; i < 500 && h.f.device.getOperationSnapshot().state == OperationState::ACTIVE; ++i) serviceOnce(h);
  CHECK(field(h.run("job result " + std::to_string(token)), "op_status", "OK"));
  CHECK(field(h.run("latest"), "counts", "37"));
  status(h, "job start recover 1000");
  const auto writes = h.f.counts.dataWrites;
  for (int i = 0; i < 100 && h.f.counts.dataWrites == writes; ++i) serviceOnce(h);
  CHECK(h.f.counts.dataWrites > writes);
  const auto transfers = h.f.bus.trace.size();
  const auto cancelledToken = std::to_string(h.f.device.getOperationSnapshot().token.serial);
  const auto cancel = h.run("job cancel");
  CHECK(field(cancel, "status", "CANCELLED") && field(cancel, "write_possible", "1") && field(cancel, "token", cancelledToken));
  const auto cancelled = h.run("job result " + cancelledToken);
  CHECK(field(cancelled, "op_status", "CANCELLED") && field(cancelled, "write_possible", "1"));
  CHECK(h.f.bus.trace.size() == transfers);
  allowedTransfers(h, true);
}

void writeRefusal() {
  Harness h;
  h.f.advanceClock = true;
  h.f.config.i2cWrite = [](std::uint8_t, const std::uint8_t*, std::size_t, std::uint32_t, void*) {
    return TMP11x::Status::Error(TMP11x::Err::I2C_NOT_STARTED, "route refused", 73);
  };
  CHECK(h.f.device.bind(h.f.config).ok());
  const auto sync = h.run("begin");
  CHECK(field(sync, "status", "I2C_NOT_STARTED") && field(sync, "write_attempts", "0"));
  CHECK(field(sync, "write_possible", "0"));
  status(h, "job auto 0");
  status(h, "job start init 1000");
  for (int i = 0; i < 50 && h.f.device.operationActive(); ++i) h.run("job step");
  const auto op = h.run("job result 1");
  CHECK(field(op, "op_status", "I2C_NOT_STARTED") && field(op, "op_detail", "73"));
  CHECK(field(op, "write_refused_detail", "73") && field(op, "write_possible", "0"));
  CHECK(field(op, "last_physical_status", "OK") && field(op, "last_raw", "null"));
  CHECK(field(op, "callbacks", "6") && field(op, "target_attempts", "5"));
  CHECK(!h.f.counts.dataWrites && !h.f.device.healthSnapshot().totalFailures);
}

void destructiveJobFailure() {
  Harness h;
  h.f.advanceClock = true;
  status(h, "begin");
  status(h, "read");
  h.f.shortAt = h.f.counts.reads + 1;
  status(h, "job start read 100");
  for (int i = 0; i < 10 && h.f.device.getOperationSnapshot().state == OperationState::ACTIVE; ++i) serviceOnce(h);
  const auto failure = h.run("job result 1");
  CHECK(field(failure, "op_status", "I2C_SHORT_TRANSFER") && field(failure, "last_physical_status", "I2C_SHORT_TRANSFER"));
  CHECK(field(failure, "possible_cleared", "8192") && field(failure, "last_raw", "null") && field(failure, "valid", "0"));
  h.f.chip.words[0] = 123;
  CHECK(field(h.run("latest"), "counts", "-128"));
}

void finiteWatch() {
  Harness h;
  status(h, "watch 2 50");
  const auto owner = h.next;
  std::string events;
  for (int i = 0; i < 110; ++i) {
    ++h.f.tick;
    serviceOnce(h);
    events += h.drain(2);
  }
  CHECK(std::count(events.begin(), events.end(), '\n') == 2);
  const auto first = events.substr(0, events.find('\n'));
  const auto last = events.substr(events.find('\n') + 1);
  CHECK(field(first, "type", "watch") && field(first, "req", std::to_string(owner)) && field(first, "index", "0"));
  CHECK(field(last, "req", std::to_string(owner)) && field(last, "index", "1") && field(last, "done", "1"));
  CHECK(h.f.bus.trace.size() == 2 && h.f.counts.dataWrites == 0 && h.f.counts.reads == 2);
  status(h, "watch 2 1");
  serviceOnce(h);
  CHECK(h.cli.pending());
  h.f.tick += 1000;
  serviceOnce(h);
  CHECK(h.f.bus.trace.size() == 3);  // Backpressure retains the first sample.
  CHECK(field(h.drain(1), "index", "0"));
  CHECK(field(h.run("stop"), "completed", "1"));
  CHECK(field(h.run("watch 65535 2147483647"), "remaining", "65535"));
  status(h, "begin", "BUSY");
  const auto stopped = h.run("stop");
  CHECK(field(stopped, "status", "OK") && field(stopped, "completed", "0") && h.f.bus.trace.size() == 3);

  h.f.advanceClock = true;
  status(h, "begin");
  status(h, "shutdown");
  status(h, "avg 1");
  status(h, "offset 0");
  h.f.shotCounts = -2741;
  const auto watchId = ++h.next;
  const auto start = request(watchId, "watch 1 1 --oneshot 1000");
  CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(start.data()), start.size()) == start.size());
  Recorder stalled{{}, 0};
  // Keep the admission terminal stalled until the driver finishes. The later
  // watch record must still carry this job's sample and the original request.
  for (int i = 0; i < 500 && h.f.device.getOperationSnapshot().state == OperationState::ACTIVE; ++i) {
    CHECK(h.cli.drain(&stalled, Recorder::write) == 0);
    serviceOnce(h);
  }
  CHECK(h.f.device.getOperationSnapshot().state == OperationState::RESULT_PENDING);
  const auto admitted = h.drain(1);
  CHECK(field(admitted, "type", "end") && field(admitted, "req", std::to_string(watchId)));
  serviceOnce(h);
  const auto shot = h.drain(1);
  CHECK(field(shot, "type", "watch") && field(shot, "index", "0") && field(shot, "req", std::to_string(watchId)));
  CHECK(field(shot, "op_status", "OK") && field(shot, "last_physical_status", "OK") && field(shot, "write_possible", "1"));
  CHECK(field(shot, "source", "ONE_SHOT") && field(shot, "fresh", "1") && field(shot, "counts", "-2741"));
  CHECK(field(shot, "done", "1") && field(shot, "remaining", "0"));
  status(h, "watch 5 1 --oneshot 500");
  auto writes = h.f.counts.dataWrites;
  for (int i = 0; i < 100 && h.f.counts.dataWrites == writes; ++i) serviceOnce(h);
  CHECK(h.f.counts.dataWrites > writes && !h.cli.pending());
  const auto before = h.f.bus.trace.size();
  const auto stop = h.run("stop");
  const auto boundary = stop.find('\n');
  CHECK(boundary != std::string::npos);
  const auto op = stop.substr(0, boundary), end = stop.substr(boundary + 1);
  CHECK(field(op, "type", "operation") && field(op, "op_status", "CANCELLED") && field(op, "write_possible", "1"));
  CHECK(field(end, "type", "end") && field(end, "status", "OK") && field(end, "rows", "1"));
  CHECK(field(end, "watch_req", std::to_string(watchId + 1)) && field(end, "completed", "0"));
  CHECK(field(end, "write_possible", "1") && h.f.device.getOperationSnapshot().state == OperationState::FREE);
  for (int i = 0; i < 3; ++i) serviceOnce(h);
  CHECK(h.f.bus.trace.size() == before && !h.cli.pending());
  allowedTransfers(h, true);
}
}  // namespace

int main() {
  typedChecks();
  ordinaryBoardProfiles();
  retainedBoardProfile();
  invalidAndForbidden();
  modelRebind();
  lifecycleAndSettings();
  adoption();
  powerOnImage();
  retainedTemperature();
  resetUnverified();
  triggerOnly();
  manualAndAutomatic();
  destructiveJobFailure();
  writeRefusal();
  finiteWatch();
}
