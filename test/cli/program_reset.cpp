#include "Harness.h"
#include "ObservationProfile.h"

void checkS3Console();

namespace {
using namespace cli_test;
using TMP11x::Model;

constexpr auto idle = "program-idle 1 same-target exclusive sole-alias";
constexpr auto consent = "75 same-target exclusive sole-alias confirm-general-call-reset";

std::string reset(unsigned proof, const std::string& tail = consent, unsigned token = 1) {
  return "program-reset " + std::to_string(token) + " " + std::to_string(proof) + " " + tail;
}

std::string reload(unsigned id) {
  return "program-reload 1 " + std::to_string(id) +
         " witnessed-general-call same-target stable-power exclusive no-writes";
}

tmp11x_cli::Platform setup(Fixture& f) {
  f.chip.words[1] |= 0x0400;
  f.enableReset(f.config);
  CHECK(f.enableProgram(262));
  f.advanceClock = true;
  auto p = f.platform(37);
  p.protocol = tmp11x_cli::Protocol::V2;
  return p;
}

void start(Harness& h, bool config = false) {
  CHECK(field(h.run("job auto 0"), "auto", "0"));
  CHECK(field(h.run("power-on-image witnessed-reload same-target stable-power exclusive no-writes"),
              "qualified", "1"));
  const bool four = h.f.config.model == Model::TMP116 || h.f.config.model == Model::TMP116N;
  const std::string program = config
      ? "job start program 1000 1 shutdown 0 1 0 0 therm low threshold unmanaged keep keep keep keep "
        "confirm-nonvolatile preserve"
      : std::string("job start program 1000 4 shutdown 0 1 -1 1200 alert low threshold unmanaged keep keep ") +
        (four ? "keep 42330" : "42330 keep") + " confirm-nonvolatile acknowledge-traceability-loss";
  CHECK(field(h.run(program), "token", "1"));
}

std::string retrieve(Harness& h, const char* status = "OK") {
  for (int i = 0; i < 100; ++i) {
    const auto poll = h.run("job program-step 1 confirm-nonvolatile");
    if (field(poll, "status", "IN_PROGRESS")) continue;
    CHECK(field(poll, "status", status));
    const auto result = h.run("job result 1");
    CHECK(field(result, "op_status", status) && field(result, "log_state", "PENDING"));
    return result;
  }
  CHECK(false);
  return {};
}

unsigned proof(Harness& h) {
  CHECK(field(h.run(idle), "idle_verified", "1"));
  return h.next;
}

void admission() {
  constexpr tmp11x_cli::ObservationProfile board{"Arduino", "esp32s3", "program", 8, 100000};
  static_assert(!board.validProgram() && !board.validFrames());
  using Profile = tmp11x_cli::ObservationProfile;
  constexpr Profile combined{"Arduino", "esp32s3", "program-reset", 8, 100000};
  static_assert(combined.validProgram() && !combined.validFrames());
  static_assert(combined.frames.matchesProgram(true) && !combined.frames.matchesProgram(false));
  static_assert(std::string_view(combined.declaration) ==
                "TMP11X-CLI:2:Arduino:esp32s3:program-reset:8:100000:addressed-reset,general-call-reset,"
                "nonvolatile,observe,trace,traceability-loss,trigger-only,volatile-cycle");
  static_assert(Profile{"IDF", "esp32s3", "program-reset", 8, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s2", "program-reset", 8, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "program-reset", 9, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "program-reset", 8, 400000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "broadcast", 8, 100000}.validProgram());
  for (int i = 0; i < 4; ++i) {
    Harness h(Model::TMP117, [i](Fixture& f) {
      auto p = setup(f);
      if (i == 0) p.counters = nullptr;
      if (i == 1) f.config.i2cGeneralCall = nullptr;
      if (i == 2) p.bindMask |= 1;
      if (i == 3) f.config.i2cReceive = Fixture::receive;
      return p;
    }, 0x4B);
    CHECK(field(h.banner, "program_blocked", "1"));
    CHECK(field(h.run("caps"), "program_reset", "0"));
    CHECK(field(h.run(reset(1)), "status", "EEPROM_UNSAFE") && h.f.bus.trace.empty());
  }
  Harness h(Model::TMP117, setup, 0x4B);
  CHECK(field(h.run("caps"), "program_reset", "1"));
  const auto help = h.run("help");
  CHECK(field(help, "status", "OK") && help.find("program-reset") != std::string::npos);
  CHECK(field(h.run(reset(1)), "status", "RESULT_NOT_AVAILABLE"));
  start(h);
  const auto before = h.f.bus.trace.size();
  CHECK(field(h.run(reset(1)), "status", "BUSY") && h.f.bus.trace.size() == before);
  retrieve(h);
  CHECK(field(h.run(reload(1)), "status", "INVALID_CONFIG"));
  for (auto tail : {"75 same-target exclusive sole-alias", "75 same-target exclusive confirm-general-call-reset",
                    "75 same-target sole-alias confirm-general-call-reset",
                    "74 same-target exclusive sole-alias confirm-general-call-reset",
                    "75,75 same-target exclusive sole-alias confirm-general-call-reset"}) {
    const auto id = proof(h);
    CHECK(field(h.run(reset(id, tail)), "status", "INVALID_PARAM"));
    CHECK(field(h.run(reset(id)), "status", "INVALID_CONFIG"));
  }
  CHECK(field(h.run(reset(proof(h), consent, 2)), "status", "TOKEN_MISMATCH"));
  CHECK(field(h.run(reset(proof(h) - 1)), "status", "INVALID_CONFIG"));
  for (auto cmd : {"caps", "identity", "version", "bad"}) {
    const auto id = proof(h);
    h.run(cmd);
    CHECK(field(h.run(reset(id)), "status", "INVALID_CONFIG"));
  }
  const auto id = proof(h);
  h.send("broken\n");
  CHECK(field(h.run(reset(id)), "status", "INVALID_CONFIG"));
  CHECK(field(h.run("program-reload 1 1 witnessed-power-cycle same-target stable-power exclusive no-writes"),
              "status", "INVALID_PARAM"));
  h.f.counts.saturated = true;
  CHECK(field(h.run(reset(proof(h))), "status", "WORK_LIMIT"));
  CHECK(h.f.counts.generalCalls == 0 && h.f.medium.generation == 3);
}

void capacity() {
  for (auto member : {&tmp11x_cli::Counters::reads, &tmp11x_cli::Counters::pointerWrites}) {
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    retrieve(h);
    const auto id = proof(h);
    const auto before = h.f.bus.trace.size();
    h.f.counts.*member = UINT32_MAX - 256;
    CHECK(field(h.run(reset(id)), "status", "WORK_LIMIT"));
    CHECK(h.f.bus.trace.size() == before && h.f.medium.generation == 3);
    const auto fresh = proof(h);
    h.f.counts.*member = UINT32_MAX - 257;
    CHECK(field(h.run(reset(fresh)), "status", "OK"));
    CHECK(field(h.run(reload(h.next)), "log_state", "CLEAN"));
  }
  for (unsigned remaining : {0u, 1u, 2u, 3u}) {
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    retrieve(h);
    const auto id = proof(h);
    h.next = UINT32_MAX - remaining - 1;
    const auto before = h.f.bus.trace.size();
    const auto response = h.run(reset(id));
    if (remaining < 3) {
      CHECK(field(response, "status", "WORK_LIMIT"));
      CHECK(h.f.bus.trace.size() == before && h.f.medium.generation == 3);
    } else {
      CHECK(field(response, "status", "OK"));
      const auto ack = h.next;
      CHECK(field(h.run("xfer"), "general_calls", "1"));
      CHECK(field(h.run(reload(ack)), "log_state", "CLEAN"));
      CHECK(field(h.run("xfer"), "reads", "24") && h.next == UINT32_MAX);
    }
  }
  Harness h(Model::TMP117, setup, 0x4B);
  start(h);
  retrieve(h);
  const auto id = proof(h);
  h.f.counts.generalCalls = UINT32_MAX - 1;
  const auto before = h.f.bus.trace.size();
  CHECK(field(h.run(reset(id)), "status", "WORK_LIMIT"));
  CHECK(h.f.bus.trace.size() == before && h.f.medium.generation == 3);
  h.f.counts.generalCalls = UINT32_MAX - 1 - h.f.counts.dataWrites;
  CHECK(field(h.run(reset(proof(h))), "status", "WORK_LIMIT"));
  CHECK(h.f.bus.trace.size() == before + 1 && h.f.medium.generation == 3);
}

void verify() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, setup, 0x4B);
    start(h);
    CHECK(field(retrieve(h), "completed", "260"));
    const auto id = proof(h);
    CHECK(field(h.run("xfer"), "general_calls", "0"));
    h.f.bus.trace.clear();
    const auto reply = h.run(reset(id));
    const auto ack = h.next;
    CHECK(field(reply, "status", "OK") && field(reply, "log_state", "PENDING"));
    CHECK(field(reply, "attempted", "1") && field(reply, "aggregate_ack", "1"));
    CHECK(field(reply, "idle_req", std::to_string(id)) && field(reply, "participants", "75"));
    CHECK(h.f.bus.trace.size() == 1 && h.f.medium.generation == 3);
    const auto& frame = h.f.bus.trace.front();
    CHECK(frame.address == 0 && frame.tx == std::vector<std::uint8_t>{6} && !frame.rxLen);
    CHECK(h.f.device.getSettingsSnapshot().eepromUnsafe && !h.f.device.getSettingsSnapshot().config);
    CHECK(field(h.run("xfer"), "general_calls", "1"));
    const auto checked = h.run(reload(ack));
    CHECK(field(checked, "status", "OK") && field(checked, "reset_req", std::to_string(ack)));
    CHECK(field(checked, "checked", "260") && field(checked, "mismatched", "0"));
    CHECK(field(checked, "readback_2", "1200") && field(checked, "readback_8", "42330"));
    CHECK(field(checked, "log_state", "CLEAN") && field(checked, "eeprom_unsafe", "0"));
    CHECK(field(h.run(reload(ack)), "status", "RESULT_NOT_AVAILABLE"));
    CHECK(h.f.bus.trace.size() == 5 && h.f.counts.dataWrites == 4 && !h.f.counts.alertResponses);
    unsigned index = 1;
    for (std::uint8_t p : {15, 4, 2, 8}) CHECK(h.f.bus.trace[index++].tx == std::vector<std::uint8_t>{p});
  }
  Harness config(Model::TMP117, setup, 0x4B);
  start(config, true);
  CHECK(field(retrieve(config), "completed", "2"));
  CHECK(field(config.run(reset(proof(config))), "status", "OK"));
  const auto checked = config.run(reload(config.next));
  CHECK(field(checked, "status", "OK") && field(checked, "checked", "2"));
  CHECK(field(checked, "route_may_clear", "57344") && field(checked, "last_config_source", "9"));
  CHECK(config.f.bus.trace.back().tx == std::vector<std::uint8_t>{1});
}

void faults() {
  Harness lost(Model::TMP117, setup, 0x4B);
  start(lost);
  lost.f.bus.script.resize(11);
  lost.f.bus.script.back().status = TMP11x::Status::Error(TMP11x::Err::I2C_TIMEOUT, "Lost ACK");
  lost.f.bus.script.back().failedWriteWord = 0x1234;
  CHECK(field(retrieve(lost, "I2C_TIMEOUT"), "power_cycle_required", "1"));
  const auto veto = lost.run(reset(proof(lost)));
  CHECK(field(veto, "status", "EEPROM_UNSAFE") && field(veto, "attempted", "0"));
  CHECK(field(veto, "transfer_status", "null") && !lost.f.counts.generalCalls);
  CHECK(lost.f.medium.generation == 3);

  for (int fault = 0; fault < 4; ++fault) {
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    retrieve(h);
    const auto id = proof(h);
    if (fault == 0) h.f.bus.script.push_back({TMP11x::Status::Error(TMP11x::Err::I2C_NACK_ADDR, "NACK", -9)});
    if (fault == 1) h.f.bus.script.push_back({TMP11x::Status::Error(TMP11x::Err::I2C_NOT_STARTED, "Refused")});
    if (fault == 2) h.f.config.operationTimeoutMs = 2;
    if (fault == 3) h.f.config.i2cGeneralCall = [](std::uint8_t, const std::uint8_t*, std::size_t,
                                                   std::uint32_t, void*) { return TMP11x::Status::Ok(); };
    const auto response = h.run(reset(id));
    const char* errors[]{"I2C_NACK_ADDR", "I2C_NOT_STARTED", "OPERATION_TIMEOUT", "WORK_LIMIT"};
    CHECK(field(response, "status", errors[fault]));
    CHECK(field(response, "attempted", fault == 1 ? "0" : "1"));
    CHECK(field(response, "aggregate_ack", fault >= 2 ? "1" : "0"));
    CHECK(field(response, "transfer_status", fault >= 2 ? "OK" : errors[fault]));
    CHECK(field(response, "transfer_detail", fault == 0 ? "-9" : "0"));
    CHECK(field(h.run(reload(h.next)), "status", "INVALID_CONFIG"));
    CHECK(field(h.run(reset(proof(h))), "status", "INVALID_CONFIG"));
    CHECK(h.f.medium.generation == 3 && h.f.counts.generalCalls == unsigned(fault == 0 || fault == 2));
  }
}

void readback() {
  for (int i = 0; i < 6; ++i) {
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    retrieve(h);
    if (i == 0) h.f.chip.generalCallImage.reset();  // ACK from elsewhere. EUN stays set.
    if (i == 1) (*h.f.chip.generalCallImage)[8] ^= 1;
    CHECK(field(h.run(reset(proof(h))), "status", "OK"));
    const auto ack = h.next;
    if (i == 2) h.f.shortAt = h.f.counts.reads + 4;
    if (i == 3) h.run("caps");
    if (i == 4) h.send("broken\n");
    const auto result = h.run(reload(i == 5 ? ack - 1 : ack));
    if (i == 0) CHECK(field(result, "status", "EEPROM_UNSAFE") && field(result, "checked", "0"));
    if (i == 1) CHECK(field(result, "status", "CONFIG_MISMATCH") && field(result, "mismatched", "256"));
    if (i == 2) CHECK(field(result, "checked", "4") && field(result, "failed_ptr", "8"));
    if (i >= 3) CHECK(field(result, "status", "INVALID_CONFIG"));
    const auto before = h.f.bus.trace.size();
    CHECK(!field(h.run(reload(ack)), "status", "OK") && h.f.bus.trace.size() == before);
    CHECK(h.f.device.getSettingsSnapshot().eepromUnsafe == (i != 1));
    CHECK(h.f.medium.generation == (i == 1 ? 4u : 3u) && h.f.counts.generalCalls == 1);
  }
}

void restart() {
  Harness h(Model::TMP117, setup, 0x4B);
  start(h);
  retrieve(h);
  const auto token = h.next;
  Harness fresh(Model::TMP117, [&](Fixture& f) {
    auto p = setup(f);
    f.chip = h.f.chip;
    f.medium = h.f.medium;
    p.session = 38;
    return p;
  }, 0x4B);
  CHECK(field(fresh.banner, "result_req", std::to_string(token)));
  const auto prove = "program-idle " + std::to_string(token) + " same-target exclusive sole-alias";
  CHECK(field(fresh.run(prove), "idle_verified", "1"));
  CHECK(field(fresh.run("identity"), "compatible", "1"));
  CHECK(field(fresh.run(prove), "idle_verified", "1"));
  CHECK(field(fresh.run(reset(fresh.next, consent, token)), "status", "INVALID_CONFIG"));
  CHECK(fresh.f.medium.generation == 3 && !fresh.f.counts.generalCalls && !fresh.f.counts.dataWrites);
}
}  // namespace

int main() {
  checkS3Console();
  admission();
  verify();
  faults();
  readback();
  restart();
  capacity();
}
