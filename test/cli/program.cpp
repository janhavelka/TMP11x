#include "Harness.h"
#include "ObservationProfile.h"

namespace {
using namespace cli_test;
using TMP11x::Err;
using TMP11x::Model;

constexpr auto step = "job program-step 1 confirm-nonvolatile";
constexpr auto preserve = "keep keep keep keep confirm-nonvolatile preserve";
constexpr auto image = "power-on-image witnessed-reload same-target stable-power exclusive no-writes";

std::string command(const std::string& mask, const std::string& tail = preserve, const char* mode = "shutdown") {
  return "job start program 1000 " + mask + " " + mode + " 0 1 -1 1200 alert low threshold unmanaged " + tail;
}

const auto high = command("4");

auto setup(std::uint16_t locations = 494) {
  return [locations](Fixture& f) {
    if (locations) CHECK(f.enableProgram(locations));
    f.advanceClock = true;
    auto platform = f.platform(37);
    platform.protocol = tmp11x_cli::Protocol::V2;
    return platform;
  };
}

void start(Harness& h, const std::string& command = high) {
  CHECK(field(h.run("job auto 0"), "auto", "0"));
  const auto before = h.f.bus.trace.size();
  const auto admission = h.run(command);
  CHECK(field(admission, "status", "OK") && field(admission, "kind", "PROGRAM"));
  CHECK(field(admission, "token", "1") && h.f.bus.trace.size() == before);
}

std::string finish(Harness& h, const char* outcome) {
  for (int i = 0; i < 100; ++i) {
    const auto before = h.f.bus.trace.size();
    const auto poll = h.run(step);
    CHECK(field(poll, "token", "1") && h.f.bus.trace.size() <= before + 1);
    if (field(poll, "status", "IN_PROGRESS")) continue;
    CHECK(field(poll, "status", outcome));
    const auto after = h.f.bus.trace.size();
    CHECK(field(h.run(step), "status", "RESULT_NOT_AVAILABLE"));
    CHECK(field(h.run("job result 2"), "status", "TOKEN_MISMATCH"));
    const auto result = h.run("job result 1");
    CHECK(field(result, "status", "OK") && field(result, "op_status", outcome));
    CHECK(field(result, "kind", "PROGRAM") && field(result, "provenance", "UNKNOWN"));
    CHECK(field(h.run("job result 1"), "status", "RESULT_NOT_AVAILABLE"));
    CHECK(h.f.bus.trace.size() == after);
    return result;
  }
  CHECK(false);
  return {};
}

void admission() {
  static_assert(!tmp11x_cli::ObservationProfile{"IDF", "esp32s3", "dedicated", 8, 100000}.validFrames());
  Harness legacy;
  CHECK(legacy.run("help").find("program-step") == std::string::npos);
  CHECK(field(legacy.run(high), "status", "INVALID_PARAM"));
  Harness disabled(Model::TMP117, setup(0));
  CHECK(field(disabled.run("caps"), "program", "0"));
  disabled.run("job auto 0");
  CHECK(field(disabled.run(high), "status", "UNSUPPORTED") && disabled.f.bus.trace.empty());

  Harness h(Model::TMP117, setup());
  CHECK(h.run("help").find("job:program-step:TOKEN:confirm-nonvolatile") != std::string::npos);
  CHECK(field(h.run("caps"), "program", "1"));
  CHECK(field(h.run(high), "status", "INVALID_CONFIG"));
  h.run("job auto 0");
  for (auto mask : {"0", "16", "04", "8"}) {
    CHECK(field(h.run(command(mask)), "status", "INVALID_PARAM"));
  }
  for (auto tail : {"65536 keep keep keep confirm-nonvolatile acknowledge-traceability-loss",
                    "keep keep keep 1 confirm-nonvolatile acknowledge-traceability-loss",
                    "0 keep keep keep confirm-nonvolatile preserve",
                    "keep keep keep keep confirm-nonvolatile acknowledge-traceability-loss",
                    "keep keep keep keep preserve", "keep keep keep keep yes preserve"}) {
    CHECK(field(h.run(command("4", tail)), "status", "INVALID_PARAM"));
  }
  CHECK(field(h.run(command("1", preserve, "continuous")), "status", "UNSUPPORTED"));
  Harness old(Model::TMP116, setup());
  old.run("job auto 0");
  CHECK(field(old.run(command("8")), "status", "UNSUPPORTED"));
  CHECK(field(old.run("job start program 1000 0 shutdown 0 1 -1 1200 alert low threshold 1 "
                      "keep keep 0 keep confirm-nonvolatile acknowledge-traceability-loss"), "status", "UNSUPPORTED"));
  CHECK(old.f.bus.trace.empty());
  start(h);
  for (auto other : {"job step", "job auto 1", "watch 2 10", "job start init 100", "begin"}) {
    CHECK(field(h.run(other), "status", "BUSY"));
  }
  CHECK(field(h.run("job program-step 1"), "status", "INVALID_PARAM"));
  CHECK(field(h.run("job program-step 2 confirm-nonvolatile"), "status", "TOKEN_MISMATCH"));
  h.cli.service();
  CHECK(field(h.run("job cancel"), "status", "CANCELLED"));
  CHECK(field(h.run("job result 1"), "issued", "0") && h.f.bus.trace.empty());

  Harness external(Model::TMP117, setup());
  TMP11x::OperationToken token{};
  TMP11x::ProgramRequest request{};
  request.fields = 4;
  CHECK(external.f.device.startProgram(request, 0, 1000, token).inProgress());
  external.cli.service();
  CHECK(field(external.run(step), "status", "BUSY") && external.f.bus.trace.empty());
}

void models() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    const bool four = model == Model::TMP116 || model == Model::TMP116N;
    Harness h(model, setup());
    start(h, std::string("job start program 1000 ") + (four ? "7" : "15") +
             " shutdown 0 1 -32768 32767 alert low threshold " +
             (four ? "unmanaged 0 65535 1 2" : "-2 0 65535 1 keep") +
             " confirm-nonvolatile acknowledge-traceability-loss");
    const auto result = finish(h, "OK");
    for (auto key : {"selected", "issued", "completed"}) CHECK(field(result, key, "494"));
    for (auto key : {"failed", "ambiguous", "skipped", "power_cycle_required"}) CHECK(field(result, key, "0"));
    CHECK(field(result, "awaiting_reload", "1") && field(result, "unlock_status", "OK"));
    CHECK(field(result, "shadows", four ? "4" : "3") && field(result, "raw", "17476"));
    CHECK(field(result, "rows", four ? "7" : "6"));
    const unsigned words[] = {0, 1024, 32767, 32768, 0, 0, 65535, four ? 1u : 65534u, four ? 2u : 1u};
    for (auto p : {1, 2, 3, 5, 6, 7, 8}) {
      CHECK(field(result, "target_" + std::to_string(p), std::to_string(words[p])));
      CHECK(h.f.chip.cycles[p] == 1 && h.f.chip.generalCallImage && (*h.f.chip.generalCallImage)[p] == words[p]);
    }
    CHECK(h.f.counts.dataWrites == 9);
    CHECK(field(h.run(high), "status", "EEPROM_UNSAFE"));
  }
}

void faults() {
  Harness skip(Model::TMP117, setup());
  skip.f.chip.words[2] = 1200;
  CHECK(field(skip.run(image), "status", "OK"));
  start(skip);
  const auto same = finish(skip, "OK");
  CHECK(field(same, "skipped", "4") && field(same, "unlock_status", "null") && !skip.f.counts.dataWrites);

  const auto data = command("0", "4369 keep 123 keep confirm-nonvolatile acknowledge-traceability-loss");
  Harness mixed(Model::TMP117, setup(256));
  CHECK(field(mixed.run(image), "status", "OK"));
  start(mixed, data);
  const auto partial = finish(mixed, "OK");
  CHECK(field(partial, "selected", "288") && field(partial, "skipped", "32") && field(partial, "issued", "256"));
  CHECK(mixed.f.chip.cycles[5] == 0 && mixed.f.chip.cycles[8] == 1);

  Harness scan(Model::TMP117, setup());
  scan.f.shortAt = 3;
  start(scan, data);
  const auto prefix = finish(scan, "I2C_SHORT_TRANSFER");
  CHECK(field(prefix, "failed_ptr", "6") && field(prefix, "shadows", "1") && field(prefix, "raw", "4369"));
  CHECK(field(prefix, "unlock_status", "null") && !scan.f.counts.dataWrites);

  Harness guard(Model::TMP117, setup());
  guard.f.shortAt = 2;
  start(guard);
  CHECK(field(finish(guard, "I2C_SHORT_TRANSFER"), "failed_ptr", "4") && !guard.f.counts.dataWrites);

  Harness mismatch(Model::TMP117, setup());
  mismatch.f.bus.script.resize(3);
  mismatch.f.bus.script.back().ignoreSuccessfulWrite = true;
  start(mismatch);
  CHECK(field(finish(mismatch, "CONFIG_MISMATCH"), "unlock_status", "null"));
  CHECK(mismatch.f.counts.dataWrites == 1 && mismatch.f.bus.trace.size() == 4);

  Harness refused(Model::TMP117, setup(8));
  start(refused);
  const auto rejected = finish(refused, "I2C_NOT_STARTED");
  CHECK(field(rejected, "failed", "4") && field(rejected, "issued", "0") && field(rejected, "ambiguous", "0"));
  CHECK(field(rejected, "write_refused_detail", "0") && !refused.f.chip.cycles[2]);

  Harness lost(Model::TMP117, setup());
  lost.f.bus.script.resize(8);
  auto& fault = lost.f.bus.script.back();
  fault.status = TMP11x::Status::Error(Err::I2C_TIMEOUT, "Lost ACK", -17);
  fault.failedWriteWord = 0x1234;
  start(lost);
  const auto result = finish(lost, "I2C_TIMEOUT");
  for (auto key : {"issued", "failed", "ambiguous"}) CHECK(field(result, key, "4"));
  CHECK(field(result, "completed", "0") && field(result, "power_cycle_required", "1"));
  CHECK(field(result, "last_detail", "-17") && field(result, "callbacks", "8"));
  CHECK(lost.f.chip.cycles[2] == 1 && lost.f.bus.trace.size() == 8);

  for (bool cancel : {false, true}) {
    Harness h(Model::TMP117, setup());
    start(h);
    for (int i = 0; i < 30 && !h.f.chip.cycles[2]; ++i) CHECK(field(h.run(step), "status", "IN_PROGRESS"));
    CHECK(h.f.chip.cycles[2] == 1);
    h.f.tick += 1000;
    CHECK(field(h.run(cancel ? "job cancel" : step), "status", cancel ? "CANCELLED" : "OPERATION_TIMEOUT"));
    const auto stopped = h.run("job result 1");
    CHECK(field(stopped, "issued", "4") && field(stopped, "failed", "4") && field(stopped, "completed", "0"));
    CHECK(h.f.bus.trace.size() == 8);
  }
}
}  // namespace

int main() {
  admission();
  models();
  faults();
}
