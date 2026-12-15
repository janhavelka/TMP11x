#include "Harness.h"
#include "ObservationProfile.h"

namespace {
using namespace cli_test;
using TMP11x::Model;

constexpr auto image = "power-on-image witnessed-reload same-target stable-power exclusive no-writes";
constexpr auto step = "job program-step 1 confirm-nonvolatile";
constexpr auto idle = "program-idle 1 same-target exclusive sole-alias";

std::string reload(unsigned id, unsigned token = 1) {
  return "program-reload " + std::to_string(token) + " " + std::to_string(id) +
         " witnessed-power-cycle same-target stable-power exclusive no-writes";
}

std::string program(Model model = Model::TMP117) {
  const bool four = model == Model::TMP116 || model == Model::TMP116N;
  return std::string("job start program 1000 4 shutdown 0 1 -1 1200 alert low threshold unmanaged keep keep ") +
         (four ? "keep 42330" : "42330 keep") + " confirm-nonvolatile acknowledge-traceability-loss";
}

tmp11x_cli::Platform setup(Fixture& f) {
  f.chip.words[1] |= 0x0400;
  CHECK(f.enableProgram(260));
  f.advanceClock = true;
  auto p = f.platform(37);
  p.protocol = tmp11x_cli::Protocol::V2;
  p.programBoot.noPendingSession = true;
  return p;
}

void admission() {
  static_assert(!tmp11x_cli::ObservationProfile{"IDF", "esp32s3", "dedicated", 8, 100000}.validFrames());
  for (int fault = 0; fault < 6; ++fault) {
    Harness h(Model::TMP117, [fault](Fixture& f) {
      auto p = setup(f);
      if (fault == 0) p.programBoot = {};
      if (fault == 1) p.programBoot.resultRequest = 4;
      if (fault == 2) p.busHz = 400000;
      if (fault == 3) p.discoverMask |= 1;
      if (fault == 4) p.bindMask |= 1;
      return p;
    }, fault == 5 ? 0x48 : 0x4B);
    CHECK(field(h.banner, "program_blocked", "1"));
    if (fault < 2) CHECK(field(h.banner, "restore_status", "EEPROM_UNSAFE"));
    CHECK(field(h.run("caps"), "program", "0"));
    for (auto cmd : {image, "identity", "bind TMP117 75", "job auto 1"}) {
      CHECK(field(h.run(cmd), "status", "EEPROM_UNSAFE"));
    }
    CHECK(h.f.bus.trace.empty());
  }
  Harness h(Model::TMP117, setup, 0x4B);
  CHECK(field(h.banner, "program_blocked", "0") && field(h.run("caps"), "program", "1"));
  const auto help = h.run("help");
  for (auto name : {"fixture-", "scratch-write", "general-call-reset", "alert-response"}) {
    CHECK(help.find(name) == std::string::npos);
  }
  for (auto cmd : {"fixture-restart 1 1 same-target exclusive sole-alias complete",
                   "fixture-power-cycle 1 confirm-power-cycle", "job program-step 1"}) {
    CHECK(field(h.run(cmd), "status", "INVALID_PARAM"));
  }
  CHECK(field(h.run("bind TMP117M 75"), "status", "INVALID_CONFIG"));
  CHECK(field(h.run("bind TMP117 72"), "status", "INVALID_CONFIG"));
  CHECK(field(h.run(program()), "status", "INVALID_CONFIG") && h.f.bus.trace.empty());
  CHECK(field(h.run(image), "status", "OK"));
  CHECK(field(h.run(program()), "status", "INVALID_CONFIG"));  // Automatic mode.
  h.run("job auto 0");
  CHECK(field(h.run(program()), "status", "INVALID_CONFIG"));
  CHECK(field(h.run(image), "status", "OK"));
  const auto consent = program().substr(0, program().find("confirm-nonvolatile"));
  CHECK(field(h.run(consent + "preserve"), "status", "INVALID_PARAM"));
  CHECK(field(h.run(consent + "confirm-nonvolatile preserve"), "status", "INVALID_PARAM"));
  CHECK(field(h.run(program()), "status", "INVALID_CONFIG"));
  for (auto boundary : {"identity", "bind TMP117 75", "bootstrap", "broken"}) {
    CHECK(field(h.run(image), "status", "OK"));
    if (std::string_view(boundary) == "bootstrap") h.send(request(1, "version", 0, h.platform.protocol));
    else if (std::string_view(boundary) == "broken") h.send("broken\n");
    else CHECK(field(h.run(boundary), "status", "OK"));
    const auto before = h.f.bus.trace.size();
    CHECK(field(h.run(program()), "status", "INVALID_CONFIG") && h.f.bus.trace.size() == before);
  }
  h.f.shortAt = h.f.counts.reads + 2;
  CHECK(!field(h.run(image), "status", "OK"));
  CHECK(field(h.run(program()), "status", "INVALID_CONFIG") && !h.f.counts.dataWrites);
}

void start(Harness& h) {
  CHECK(field(h.run("job auto 0"), "auto", "0"));
  CHECK(field(h.run(image), "status", "OK"));
  CHECK(field(h.run("xfer"), "data_writes", "0"));
  const auto before = h.f.bus.trace.size();
  CHECK(field(h.run(program(h.f.config.model)), "token", "1"));
  for (auto cmd : {"job auto 1", "job step"}) CHECK(field(h.run(cmd), "status", "BUSY"));
  CHECK(field(h.run("job program-step 2 confirm-nonvolatile"), "status", "TOKEN_MISMATCH"));
  h.cli.service();
  CHECK(h.f.bus.trace.size() == before);
}

std::string finish(Harness& h, const char* status) {
  for (int i = 0; i < 100; ++i) {
    const auto before = h.f.bus.trace.size();
    const auto poll = h.run(step);
    CHECK(field(poll, "token", "1") && h.f.bus.trace.size() <= before + 1);
    if (field(poll, "status", "IN_PROGRESS")) continue;
    CHECK(field(poll, "status", status));
    const auto after = h.f.bus.trace.size();
    const auto result = h.run("job result 1");
    CHECK(field(result, "op_status", status) && h.f.bus.trace.size() == after);
    return result;
  }
  CHECK(false);
  return {};
}

void verify() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, setup, 0x4B);
    start(h);
    const auto result = finish(h, "OK");
    CHECK(field(result, "completed", "260") && field(result, "target_8", "42330"));
    h.f.bus.trace.clear();
    CHECK(field(h.run(reload(1)), "status", "INVALID_CONFIG") && h.f.bus.trace.empty());
    CHECK(field(h.run(idle), "idle_verified", "1"));
    const auto stale = h.next;
    h.send(request(1, "version", 0, h.platform.protocol));
    CHECK(field(h.run(reload(stale)), "status", "INVALID_CONFIG"));
    CHECK(field(h.run(idle), "idle_verified", "1"));
    const auto proof = h.next;
    CHECK(field(h.run(reload(stale)), "status", "INVALID_CONFIG"));
    CHECK(field(h.run("xfer"), "data_writes", "4") && h.f.bus.trace.size() == 2);
    h.f.chip.powerOn();  // Outside the CLI, after verifying idle.
    const auto checked = h.run(reload(proof));
    CHECK(field(checked, "idle_req", std::to_string(proof)) && field(checked, "status", "OK"));
    CHECK(field(checked, "checked", "260") && field(checked, "reloaded_locked", "1"));
    CHECK(field(checked, "eeprom_unsafe", "0") && field(checked, "readback_8", "42330"));
    CHECK(field(h.run(reload(proof)), "status", "RESULT_NOT_AVAILABLE"));
    CHECK(h.f.bus.trace.size() == 6 && h.f.counts.dataWrites == 4);
    unsigned index = 0;
    for (std::uint8_t p : {4, 4, 15, 4, 2, 8}) CHECK(h.f.bus.trace[index++].tx == std::vector<std::uint8_t>{p});
  }
}

void failures() {
  Harness cancelled(Model::TMP117, setup, 0x4B);
  start(cancelled);
  cancelled.f.chip.programMs = 100;
  for (int i = 0; i < 30 && !cancelled.f.chip.cycles[2]; ++i) {
    CHECK(field(cancelled.run(step), "status", "IN_PROGRESS"));
  }
  CHECK(field(cancelled.run("job cancel"), "status", "CANCELLED"));
  const auto stopped = cancelled.run("job result 1");
  CHECK(field(stopped, "issued", "4") && field(stopped, "failed", "4"));
  CHECK(field(cancelled.run(idle), "status", "MEASUREMENT_NOT_READY"));
  const auto busy = cancelled.f.bus.trace.size();
  CHECK(field(cancelled.run(reload(cancelled.next)), "status", "INVALID_CONFIG"));
  CHECK(cancelled.f.bus.trace.size() == busy && !cancelled.f.chip.cycles[8]);

  Harness h(Model::TMP117, setup, 0x4B);
  start(h);
  finish(h, "OK");
  CHECK(field(h.run(idle), "idle_verified", "1"));
  const auto falseClaim = h.run(reload(h.next));
  CHECK(field(falseClaim, "status", "EEPROM_UNSAFE") && field(falseClaim, "checked", "0"));
  CHECK(field(h.run(idle), "idle_verified", "1"));
  const auto proof = h.next;
  h.f.chip.powerOn();
  h.f.shortAt = h.f.counts.reads + 4;
  const auto partial = h.run(reload(proof));
  CHECK(field(partial, "checked", "4") && field(partial, "eeprom_unsafe", "1"));
  const auto before = h.f.bus.trace.size();
  CHECK(field(h.run(reload(proof)), "status", "INVALID_CONFIG") && h.f.bus.trace.size() == before);

  Harness lost(Model::TMP117, setup, 0x4B);
  start(lost);
  lost.f.bus.script.resize(11);  // Three shadow reads precede the shutdown and unlock guards.
  auto& fault = lost.f.bus.script.back();
  fault.status = TMP11x::Status::Error(TMP11x::Err::I2C_TIMEOUT, "Lost ACK", -17);
  fault.failedWriteWord = 0x1234;
  const auto result = finish(lost, "I2C_TIMEOUT");
  for (auto key : {"issued", "failed", "ambiguous"}) CHECK(field(result, key, "4"));
  CHECK(field(result, "power_cycle_required", "1") && lost.f.chip.cycles[2] == 1);
  CHECK(field(lost.run(idle), "idle_verified", "1"));
  lost.f.chip.powerOn();
  const auto mismatch = lost.run(reload(lost.next));
  CHECK(field(mismatch, "status", "CONFIG_MISMATCH") && field(mismatch, "mismatched", "4"));
  CHECK(field(mismatch, "power_cycle_required", "1") && !lost.f.chip.cycles[8]);
}

void restart() {
  for (int fault = 0; fault < 3; ++fault) {
    TMP11x::OperationResult result{};
    Harness h(Model::TMP117, [&](Fixture& f) {
      auto p = setup(f);
      TMP11x::ProgramRequest request{};
      request.fields = 4;
      CHECK(f.device.unbind().ok());
      TMP11x::TMP11x previous;
      CHECK(previous.bind(f.config).ok() && previous.programPowerOnDefaults(request, result).ok());
      CHECK(previous.unbind().ok() && result.program && result.program->issued == 4);
      f.counts = {};
      f.bus.trace.clear();
      f.tick = f.programTick = 0;
      CHECK(f.device.bind(f.config).ok() && f.device.invalidateDeviceState().ok());
      if (fault == 1) result.program->original.identity.i2cAddress = 0x48;
      p.programBoot = {false, &*result.program, fault == 2 ? 0u : 35u};
      return p;
    }, 0x4B);
    CHECK(field(h.banner, "eeprom_unsafe", "1"));
    if (fault) {
      CHECK(field(h.banner, "restore_status", "EEPROM_UNSAFE") && field(h.banner, "program_blocked", "1"));
      CHECK(field(h.run(idle), "status", "EEPROM_UNSAFE") && h.f.bus.trace.empty());
      continue;
    }
    CHECK(field(h.banner, "restore_status", "OK") && field(h.banner, "result_req", "35"));
    CHECK(field(h.run("unbind"), "status", "OK"));
    const auto probe = h.run("discover");
    CHECK(h.f.bus.trace.empty() && field(probe, "status", "EEPROM_UNSAFE"));
    CHECK(field(h.run("bind TMP117 75"), "status", "OK"));
    CHECK(field(h.run(idle), "status", "TOKEN_MISMATCH"));
    CHECK(field(h.run(reload(1, 35)), "status", "INVALID_CONFIG") && h.f.bus.trace.empty());
    CHECK(field(h.run("program-idle 35 same-target exclusive sole-alias"), "idle_verified", "1"));
    h.f.chip.powerOn();
    const auto checked = h.run(reload(h.next, 35));
    CHECK(field(checked, "checked", "4") && field(checked, "reloaded_locked", "1"));
    CHECK(h.f.counts.reads == 4 && !h.f.counts.dataWrites);
  }
}
}  // namespace

int main() {
  admission();
  verify();
  failures();
  restart();
}
