#include "Harness.h"
#include "ObservationProfile.h"

namespace {
using namespace cli_test;
using TMP11x::Err;
using TMP11x::Model;

constexpr auto step = "job program-step 1 confirm-nonvolatile";
constexpr auto idle = "program-idle 1 same-target exclusive sole-alias";
constexpr auto cycle = "fixture-power-cycle 1 confirm-power-cycle";
constexpr auto witness = " witnessed-power-cycle same-target stable-power exclusive no-writes";
constexpr auto preserve = "keep keep keep keep confirm-nonvolatile preserve";
constexpr auto image = "power-on-image witnessed-reload same-target stable-power exclusive no-writes";

std::string command(const std::string& mask, const std::string& tail = preserve, const char* mode = "shutdown") {
  return "job start program 1000 " + mask + " " + mode + " 0 1 -1 1200 alert low threshold unmanaged " + tail;
}

const auto high = command("4");

std::string reload(unsigned id) {
  return "program-reload 1 " + std::to_string(id) + witness;
}

unsigned powerCycle(Harness& h) {
  const auto before = h.f.bus.trace.size();
  const auto proof = h.run(idle);
  CHECK(field(proof, "status", "OK") && field(proof, "idle_verified", "1"));
  CHECK(h.f.bus.trace.size() == before + 1 && h.f.bus.trace.back().tx == std::vector<std::uint8_t>{4});
  const auto receipt = h.run(cycle);
  CHECK(field(receipt, "status", "OK") && field(receipt, "simulated", "1"));
  CHECK(field(receipt, "cycle_req", std::to_string(h.next)) && h.f.bus.trace.size() == before + 1);
  return h.next;
}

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
  for (auto cmd : {idle, cycle, "program-reload 1 1"}) CHECK(field(legacy.run(cmd), "status", "INVALID_PARAM"));
  Harness disabled(Model::TMP117, setup(0));
  CHECK(field(disabled.run("caps"), "program", "0"));
  disabled.run("job auto 0");
  CHECK(field(disabled.run(high), "status", "UNSUPPORTED") && disabled.f.bus.trace.empty());

  Harness h(Model::TMP117, setup());
  CHECK(h.run("help").find("job:program-step:TOKEN:confirm-nonvolatile") != std::string::npos);
  CHECK(h.run("help").find("program-reload:TOKEN:ID:witnessed-power-cycle") != std::string::npos);
  CHECK(h.run("help").find("fixture-restart:TOKEN:ID:same-target:exclusive:sole-alias:HISTORY") != std::string::npos);
  CHECK(field(h.run(idle), "status", "RESULT_NOT_AVAILABLE"));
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
  for (auto other : {"job step", "job auto 1", "watch 2 10", "job start init 100", "begin", idle, cycle}) {
    CHECK(field(h.run(other), "status", "BUSY"));
  }
  CHECK(field(h.run("job program-step 1"), "status", "INVALID_PARAM"));
  CHECK(field(h.run("job program-step 2 confirm-nonvolatile"), "status", "TOKEN_MISMATCH"));
  h.cli.service();
  CHECK(field(h.run("job cancel"), "status", "CANCELLED"));
  CHECK(field(h.run(idle), "status", "BUSY"));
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
    h.f.bus.trace.clear();
    const auto request = powerCycle(h);
    CHECK(field(h.run("program-reload 1 " + std::to_string(request)), "status", "INVALID_PARAM"));
    CHECK(field(h.run(reload(request - 1)), "status", "INVALID_CONFIG"));
    CHECK(field(h.run(cycle), "status", "EEPROM_UNSAFE"));
    const auto checked = h.run(reload(request));
    for (auto key : {"selected", "issued", "completed", "checked"}) CHECK(field(checked, key, "494"));
    CHECK(field(checked, "status", "OK") && field(checked, "mismatched", "0"));
    CHECK(field(checked, "reloaded_locked", "1") && field(checked, "eeprom_unsafe", "0"));
    CHECK(field(checked, "route_may_clear", "57344") && field(checked, "last_config_source", "9"));
    CHECK(field(checked, "guard_raw", "0") && field(checked, "failed_ptr", "null"));
    for (auto p : {1, 2, 3, 5, 6, 7, 8}) {
      CHECK(field(checked, "readback_" + std::to_string(p), std::to_string(words[p])));
      CHECK(h.f.chip.cycles[p] == 1);
    }
    CHECK(!h.f.device.isInitialized() && h.f.counts.dataWrites == 9);
    CHECK(field(h.run(reload(request)), "status", "RESULT_NOT_AVAILABLE"));
    CHECK(h.f.bus.trace.size() == 10);
    unsigned index = 0;
    for (auto p : {4, 15, 4, 1, 2, 3, 5, 6, 7, 8}) {
      const auto& frame = h.f.bus.trace[index++];
      CHECK(frame.combinedRead && frame.address == 72 && frame.tx.size() == 1 && frame.tx[0] == p);
    }
  }
}

void faults() {
  Harness skip(Model::TMP117, setup());
  skip.f.chip.words[2] = 1200;
  CHECK(field(skip.run(image), "status", "OK"));
  start(skip);
  const auto same = finish(skip, "OK");
  CHECK(field(same, "skipped", "4") && field(same, "unlock_status", "null") && !skip.f.counts.dataWrites);
  CHECK(field(skip.run(idle), "status", "RESULT_NOT_AVAILABLE"));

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
  const auto changed = lost.run(reload(powerCycle(lost)));
  CHECK(field(changed, "status", "CONFIG_MISMATCH") && field(changed, "readback_2", "4660"));
  for (auto key : {"issued", "failed", "ambiguous", "checked", "mismatched"}) CHECK(field(changed, key, "4"));
  CHECK(field(changed, "power_cycle_required", "1") && field(changed, "reloaded_locked", "1"));
  CHECK(field(changed, "completed", "0") && !lost.f.device.getSettingsSnapshot().eepromUnsafe);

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
    const auto verified = h.run(reload(powerCycle(h)));
    CHECK(field(verified, "status", "OK") && field(verified, "failed", "4") && field(verified, "checked", "4"));
    CHECK(field(verified, "power_cycle_required", cancel ? "0" : "1"));
    CHECK(h.f.bus.trace.size() == 12 && h.f.counts.dataWrites == 3 && h.f.chip.cycles[2] == 1);
  }
}

void restartFaults() {
  // A compatible ID cannot carry a different model into the supervisor's fixed binding.
  Harness rebound(Model::TMP117, setup());
  CHECK(field(rebound.run("bind TMP117M 72"), "status", "OK"));
  start(rebound);
  finish(rebound, "OK");
  const auto id = std::to_string(rebound.f.restart.resultRequest);
  CHECK(field(rebound.run("fixture-restart 1 " + id + " same-target exclusive sole-alias complete"),
              "status", "INVALID_CONFIG"));
  CHECK(!rebound.f.restart.request);
  CHECK(field(rebound.run(reload(powerCycle(rebound))), "status", "OK"));

  for (auto mode : {"unknown", "damaged", "lost-ack", "deadline"}) {
    const bool lost = std::string_view(mode) == "lost-ack";
    const bool expired = std::string_view(mode) == "deadline";
    Harness h(Model::TMP117, setup());
    if (lost) {
      h.f.bus.script.resize(8);
      auto& fault = h.f.bus.script.back();
      fault.status = TMP11x::Status::Error(Err::I2C_TIMEOUT, "Lost ACK", -17);
      fault.failedWriteWord = 0x1234;
    }
    start(h);
    CHECK(field(h.run("fixture-restart 1 1 same-target exclusive sole-alias complete"), "status", "BUSY"));
    if (expired) {
      for (int i = 0; i < 30 && !h.f.chip.cycles[2]; ++i) h.run(step);
      h.f.tick += 1000;
    }
    finish(h, lost ? "I2C_TIMEOUT" : expired ? "OPERATION_TIMEOUT" : "OK");
    const auto frames = h.f.bus.trace.size();
    const auto result = std::to_string(h.f.restart.resultRequest);
    const auto suffix = " " + result + " same-target exclusive sole-alias ";
    CHECK(field(h.run("fixture-restart 2" + suffix + "complete"), "status", "TOKEN_MISMATCH"));
    CHECK(field(h.run("fixture-restart 1 1 same-target exclusive sole-alias complete"), "status", "TOKEN_MISMATCH"));
    CHECK(field(h.run("fixture-restart 1" + suffix + "maybe"), "status", "INVALID_PARAM"));
    CHECK(!h.f.restart.request && !h.f.restart.plan.unlockStatus);
    const bool unknown = std::string_view(mode) == "unknown";
    CHECK(field(h.run("fixture-restart 1" + suffix + (unknown ? "unknown" : "complete")), "status", "OK"));
    if (std::string_view(mode) == "damaged") h.f.restart.plan.original.lock.reset();
    CHECK(h.f.replaceController() && !h.f.replaceController());
    CHECK(!h.f.device.isBound() && !h.f.tick && h.f.chip.cycles[2] == 1);
    auto& owner = *h.f.successor;
    auto platform = h.platform;
    platform.session = 38;
    tmp11x_cli::Cli fresh(owner, platform);
    Recorder banner;
    while (fresh.pending()) CHECK(fresh.drain(&banner, Recorder::write));
    CHECK(field(banner.data, "restore_status", lost || expired ? "OK" : "EEPROM_UNSAFE"));
    CHECK(!owner.identityInfo().rawValid && owner.getSettingsSnapshot().eepromUnsafe);
    CHECK(owner.recover().is(Err::EEPROM_UNSAFE));
    TMP11x::TMP11x* aliases[]{&owner};
    TMP11x::ProgramVerification out;
    CHECK(owner.verifyProgrammingReload(TMP11x::ProgramReload::SAME_UNIT_GENERAL_CALL, out).is(Err::EEPROM_UNSAFE));
    CHECK(h.f.bus.trace.size() == frames && h.f.counts.dataWrites == 0);
    if (!lost && !expired) {
      CHECK(owner.verifyProgrammingIdle(aliases, 1).is(Err::EEPROM_UNSAFE));
      CHECK(h.f.bus.trace.size() == frames);
      continue;
    }
    CHECK(owner.restoreProgrammingSession(TMP11x::ProgramHistory::UNKNOWN, {}).is(Err::EEPROM_UNSAFE));
    const auto begin = h.f.tick;
    CHECK(owner.verifyProgrammingIdle(aliases, 1).ok() && h.f.tick - begin == 10);
    CHECK(owner.verifyProgrammingReload(TMP11x::ProgramReload::SAME_UNIT_GENERAL_CALL, out).is(Err::EEPROM_UNSAFE));
    CHECK(out.session.powerCycleRequired && out.session.failed == 4 && out.session.ambiguous == (lost ? 4 : 0));
    CHECK(h.f.bus.trace.size() == frames + 1);
    h.f.chip.powerOn();
    const auto status = owner.verifyProgrammingReload(TMP11x::ProgramReload::SAME_UNIT_POWER_CYCLE, out);
    CHECK(status.is(lost ? Err::CONFIG_MISMATCH : Err::OK));
    CHECK(out.checked == 4 && out.mismatched == (lost ? 4 : 0) && out.session.issued == 4);
    CHECK(out.session.lastPossibleWriteMs == h.f.restart.plan.lastPossibleWriteMs);
    CHECK(h.f.counts.dataWrites == 0 && h.f.chip.cycles[2] == 1);
  }
}

void finishFaults() {
  Harness changed(Model::TMP117, setup());
  start(changed);
  finish(changed, "OK");
  CHECK(field(changed.run(idle), "status", "OK"));
  changed.f.chip.words[15] = 0x1117;
  CHECK(field(changed.run("identity"), "raw", "4375"));
  CHECK(field(changed.run(cycle), "status", "IDENTITY_MISMATCH"));
  CHECK(changed.f.chip.words[4] == 0x8000);

  Harness pair(Model::TMP117, setup());
  pair.f.armRestoration = true;
  start(pair);
  finish(pair, "OK");
  const auto witnessId = powerCycle(pair);
  pair.f.shortAt = pair.f.counts.reads + 3;
  CHECK(field(pair.run(reload(witnessId)), "status", "I2C_SHORT_TRANSFER"));
  CHECK(field(pair.run(reload(witnessId)), "status", "OK"));
  CHECK(field(pair.run(high), "token", "2"));
  std::string poll;
  for (int i = 0; i < 30; ++i) {
    poll = pair.run("job program-step 2 confirm-nonvolatile");
    if (!field(poll, "status", "IN_PROGRESS")) break;
  }
  CHECK(field(poll, "status", "I2C_NOT_STARTED") && pair.f.counts.dataWrites == 3);

  Harness h(Model::TMP117, setup());
  h.f.chip.programMs = 100;
  start(h);
  for (int i = 0; i < 30 && !h.f.chip.cycles[2]; ++i) h.run(step);
  CHECK(h.f.chip.cycles[2] == 1);
  h.run("job cancel");
  h.run("job result 1");
  const auto before = h.f.bus.trace.size();
  CHECK(field(h.run("program-idle 1 same-target exclusive"), "status", "INVALID_PARAM"));
  CHECK(field(h.run("program-idle 2 same-target exclusive sole-alias"), "status", "TOKEN_MISMATCH"));
  CHECK(field(h.run("fixture-power-cycle 1"), "status", "INVALID_PARAM"));
  CHECK(field(h.run(cycle), "status", "EEPROM_UNSAFE"));
  CHECK(field(h.run(reload(1)), "status", "INVALID_CONFIG"));
  CHECK(field(h.run("unbind"), "status", "OK"));
  CHECK(field(h.run("discover"), "status", "EEPROM_UNSAFE"));
  CHECK(field(h.run("bind TMP119 72"), "status", "OK"));
  CHECK(field(h.run(idle), "status", "INVALID_CONFIG"));
  CHECK(field(h.run("bind TMP117 72"), "status", "OK"));
  CHECK(h.f.bus.trace.size() == before);
  CHECK(field(h.run(idle), "status", "MEASUREMENT_NOT_READY"));
  CHECK(field(h.run(cycle), "status", "EEPROM_UNSAFE") && h.f.bus.trace.size() == before + 1);
  h.f.tick += 100;
  const auto request = powerCycle(h);
  h.f.chip.words[15] = 0x1117;
  const auto replaced = h.run(reload(request));
  CHECK(field(replaced, "status", "IDENTITY_MISMATCH") && field(replaced, "failed_ptr", "15"));
  CHECK(field(replaced, "original_id", "279") && field(replaced, "raw", "4375"));
  CHECK(field(replaced, "eeprom_unsafe", "1") && h.f.bus.trace.size() == before + 3);

  for (unsigned cut = 0; cut < 5; ++cut) {
    Harness scan(Model::TMP117, setup());
    start(scan, command("5"));
    finish(scan, "OK");
    const auto cycleId = powerCycle(scan);
    scan.f.chip.words[1] ^= 4;
    scan.f.shortAt = scan.f.counts.reads + cut + 1;
    const auto result = scan.run(reload(cycleId));
    const char* failed[] = {"15", "4", "1", "2", "null"};
    CHECK(field(result, "failed_ptr", failed[cut]));
    CHECK(field(result, "status", cut == 4 ? "CONFIG_MISMATCH" : "I2C_SHORT_TRANSFER"));
    CHECK(field(result, "checked", cut == 4 ? "6" : cut == 3 ? "2" : "0"));
    CHECK(field(result, "mismatched", cut >= 3 ? "2" : "0"));
    CHECK(field(result, "reloaded_locked", cut == 4 ? "1" : "0"));
    CHECK(field(result, "eeprom_unsafe", cut == 4 ? "0" : "1"));
    CHECK((result.find("readback_1=") != std::string::npos) == (cut >= 3));
    CHECK((result.find("readback_2=") != std::string::npos) == (cut == 4));
    CHECK(scan.f.counts.reads == scan.f.shortAt - (cut == 4) && scan.f.counts.dataWrites == 4);
    if (cut < 4) CHECK(field(scan.run(high), "status", "EEPROM_UNSAFE"));
  }
}
}  // namespace

int main() {
  admission();
  models();
  faults();
  finishFaults();
  restartFaults();
}
