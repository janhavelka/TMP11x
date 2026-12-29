#include "Harness.h"
#include "ObservationProfile.h"
#include "S3ProgramStorage.h"
#include "esp/PartitionDouble.h"

void checkS3Storage(const TMP11x::ProgramPlan& plan);
void checkS3Console();

namespace {
using namespace cli_test;
using TMP11x::Model;
using tmp11x_cli::ProgramJournal;
using Fault = ProgramMedium::Fault;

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
  return p;
}

void admission() {
  using Profile = tmp11x_cli::ObservationProfile;
  constexpr Profile direct{"Arduino", "esp32s3", "program", 8, 100000};
  static_assert(direct.validProgram() && !direct.validFrames());
  static_assert(direct.frames.matchesProgram(false) && !direct.frames.matchesProgram(true));
  static_assert(std::string_view(direct.declaration) ==
                "TMP11X-CLI:2:Arduino:esp32s3:program:8:100000:addressed-reset,nonvolatile,observe,"
                "trace,traceability-loss,trigger-only,volatile-cycle");
  static_assert(Profile{"IDF", "esp32s3", "program", 8, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "program-reset", 8, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s2", "program", 8, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "program", 9, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "program", 8, 400000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "dedicated", 8, 100000}.validProgram());
  static_assert(!Profile{"IDF", "esp32s3", "dedicated", 8, 100000}.validFrames());
  for (int fault = 0; fault < 10; ++fault) {
    Harness h(Model::TMP117, [fault](Fixture& f) {
      auto p = setup(f);
      if (fault == 0) p.programStorage = {};
      if (fault == 1) f.medium.generation = 0;
      if (fault == 2) p.busHz = 400000;
      if (fault == 3) p.discoverMask |= 1;
      if (fault == 4) p.bindMask |= 1;
      if (fault == 6) f.config.i2cSessionWrite = nullptr;
      if (fault == 7) f.config.i2cScratchWrite = f.config.i2cWrite;
      if (fault == 8) f.config.i2cGeneralCall = f.config.i2cWrite;
      if (fault == 9) f.config.i2cReceive = Fixture::receive;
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
  CHECK(h.f.medium.attempts == 0);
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
  CHECK(h.f.medium.attempts == 2 && h.f.medium.generation == 3);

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
  CHECK(lost.f.medium.generation == 4);  // Complete locked readback also releases a mismatch.
}

// Only chip and medium cross the boundary. In particular do not carry the
// controller, timer, token, result, power witness or a C++ plan into setup.
auto reboot(const Harness& previous) {
  return [&](Fixture& f) {
    auto p = setup(f);
    p.session = previous.platform.session + 1;
    f.chip = previous.f.chip;
    f.medium = previous.f.medium;
    f.medium.fault = Fault::NONE;
    f.tick = f.programTick = 0;
    CHECK(f.device.invalidateDeviceState().ok());
    return p;
  };
}

void blocked(Harness& h) {
  CHECK(field(h.banner, "restore_status", "EEPROM_UNSAFE") && field(h.banner, "program_blocked", "1"));
  CHECK(field(h.run("caps"), "program", "0"));
  CHECK(field(h.run("wait-hint"), "state", "FREE"));
  for (auto cmd : {idle, step, image, "discover", "identity", "job auto 1", "unbind",
                   "probe", "verify", "read-limits", "read-offset", "take-events", "forget-pointer"}) {
    CHECK(field(h.run(cmd), "status", "EEPROM_UNSAFE"));
  }
  CHECK(h.f.bus.trace.empty());
}

void restart() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness first(model, setup, 0x4B);
    start(first);
    finish(first, "OK");
    const auto request = first.next;
    CHECK(field(first.run(idle), "idle_verified", "1") && first.f.medium.attempts == 2);
    Harness h(model, reboot(first), 0x4B);
    CHECK(field(h.banner, "restore_status", "OK") && field(h.banner, "result_req", std::to_string(request)));
    CHECK(field(h.banner, "log_generation", "3") && field(h.banner, "log_state", "PENDING"));
    CHECK(field(h.banner, "physical_unit", "native-unit.1"));
    CHECK(field(h.banner, "eeprom_unsafe", "1"));
    CHECK(field(h.run("unbind"), "status", "OK"));
    const auto probe = h.run("discover");
    CHECK(h.f.bus.trace.empty() && field(probe, "status", "EEPROM_UNSAFE"));
    CHECK(field(h.run(std::string("bind ") + tmp11x_cli::modelName(model) + " 75"), "status", "OK"));
    CHECK(field(h.run(idle), "status", "TOKEN_MISMATCH"));
    CHECK(field(h.run(reload(first.next, request)), "status", "INVALID_CONFIG") && h.f.bus.trace.empty());
    const auto proof = h.run("program-idle " + std::to_string(request) + " same-target exclusive sole-alias");
    CHECK(field(proof, "idle_verified", "1"));
    h.f.chip.powerOn();
    const auto checked = h.run(reload(h.next, request));
    CHECK(field(checked, "log_generation", "4") && field(checked, "log_state", "CLEAN"));
    CHECK(field(checked, "checked", "260") && field(checked, "reloaded_locked", "1"));
    CHECK(field(checked, "target_8", "42330") && h.f.counts.reads == 5 && !h.f.counts.dataWrites);
    CHECK(h.f.medium.generation == 4);
    Harness clean(model, reboot(h), 0x4B);
    CHECK(field(clean.banner, "log_generation", "4") && field(clean.banner, "log_state", "CLEAN"));
    CHECK(field(clean.banner, "program_blocked", "0") && field(clean.run(idle), "status", "RESULT_NOT_AVAILABLE"));
    CHECK(clean.f.bus.trace.empty());
  }
}

void flashRestart() {
  using tmp11x_cli::S3ProgramStorage;
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    resetS3Flash("owner-1", model);
    CHECK(S3ProgramStorage::provision("owner-1", model, S3ProgramStorage::Enrollment::VERIFIED_CLEAN_FIRST_USE));
    TMP11x::test::FakeTmp11xDevice chip(model);
    std::uint32_t request{};
    {
      S3ProgramStorage owner;
      Harness first(model, [&](Fixture& f) {
        auto p = setup(f);
        p.programStorage = owner.open("owner-1", model, 1);
        return p;
      }, 0x4B);
      start(first);
      CHECK(field(finish(first, "OK"), "completed", "260"));
      request = first.next;
      chip = first.f.chip;
    }
    for (auto expected : {1, 2, 3}) {
      S3ProgramStorage owner;
      Harness next(model, [&](Fixture& f) {
        auto p = setup(f);
        p.session = 38;
        f.chip = chip;
        CHECK(f.device.invalidateDeviceState().ok());
        p.programStorage = owner.open("owner-1", model, expected);
        return p;
      }, 0x4B);
      if (expected != 3) {
        blocked(next);
        continue;
      }
      CHECK(field(next.banner, "restore_status", "OK") && field(next.banner, "result_req", std::to_string(request)));
      CHECK(field(next.run("program-idle " + std::to_string(request) + " same-target exclusive sole-alias"),
                  "idle_verified", "1"));
      next.f.chip.powerOn();
      CHECK(field(next.run(reload(next.next, request)), "checked", "260") && !next.f.counts.dataWrites);
    }
    S3ProgramStorage clean;
    CHECK(clean.open("owner-1", model, 4).read);
  }
}

void cutPoints() {
  Harness h(Model::TMP117, setup, 0x4B);
  start(h);
  const auto clean = h.f.medium.bytes;
  for (int i = 0; i < 100; ++i) {
    const auto poll = h.run(step);
    CHECK(h.f.medium.generation == 2 && h.f.medium.attempts == 1);
    // At every cut, including after both writes and before result retrieval,
    // the next controller has no complete record. It cannot issue even an ID read.
    Harness next(Model::TMP117, reboot(h), 0x4B);
    blocked(next);
    if (field(poll, "status", "OK")) break;
    CHECK(field(poll, "status", "IN_PROGRESS"));
  }
  CHECK(h.f.chip.cycles[2] == 1 && h.f.chip.cycles[8] == 1);
  CHECK(field(h.run("job result 2"), "status", "TOKEN_MISMATCH") && h.f.medium.generation == 2);
  CHECK(field(h.run("job result 1"), "completed", "260") && h.f.medium.generation == 3);
  h.f.medium.bytes = clean;  // A checksummed earlier generation cannot clear a pending lockout.
  Harness stale(Model::TMP117, reboot(h), 0x4B);
  blocked(stale);
  const auto before = h.f.bus.trace.size();
  CHECK(field(h.run(idle), "program_blocked", "1") && h.f.bus.trace.size() == before);
}

void storageFaults() {
  for (auto fault : {Fault::REFUSE, Fault::TORN, Fault::LOST_ACK}) {
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    h.f.medium.fault = fault;
    const auto before = h.f.bus.trace.size();
    CHECK(field(h.run(step), "program_blocked", "1"));
    CHECK(field(h.run(step), "status", "EEPROM_UNSAFE"));
    const auto cancelled = h.run("job result 1");
    CHECK(field(cancelled, "op_status", "CANCELLED") && field(cancelled, "program_blocked", "1"));
    CHECK(h.f.medium.attempts == 1 && h.f.bus.trace.size() == before);
    Harness again(Model::TMP117, reboot(h), 0x4B);
    if (fault == Fault::REFUSE) CHECK(field(again.banner, "program_blocked", "0"));
    else blocked(again);
  }

  Harness active(Model::TMP117, setup, 0x4B);
  start(active);
  for (int i = 0; i < 30 && !active.f.chip.cycles[2]; ++i) {
    CHECK(field(active.run(step), "status", "IN_PROGRESS"));
  }
  active.f.medium.length--;
  const auto before = active.f.bus.trace.size();
  CHECK(field(active.run(step), "program_blocked", "1") && active.f.bus.trace.size() == before);
  const auto cancelled = active.run("job result 1");
  CHECK(field(cancelled, "issued", "4") && field(cancelled, "failed", "4"));
  CHECK(!active.f.chip.cycles[8] && active.f.medium.attempts == 1);

  for (auto fault : {Fault::REFUSE, Fault::TORN, Fault::LOST_ACK}) {
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    CHECK(field(h.run(step), "status", "IN_PROGRESS"));
    h.f.medium.fault = fault;
    const auto result = finish(h, "OK");
    CHECK(field(result, "program_blocked", "1") && field(result, "status", "EEPROM_UNSAFE"));
    CHECK(field(result, "issued", "260") && h.f.medium.attempts == 2);
    Harness again(Model::TMP117, reboot(h), 0x4B);
    if (fault == Fault::LOST_ACK) CHECK(field(again.banner, "restore_status", "OK"));
    else blocked(again);
  }

  Harness release(Model::TMP117, setup, 0x4B);
  start(release);
  finish(release, "OK");
  CHECK(field(release.run(idle), "idle_verified", "1"));
  release.f.chip.powerOn();
  release.f.medium.fault = Fault::REFUSE;
  const auto verified = release.run(reload(release.next));
  CHECK(field(verified, "checked", "260") && field(verified, "verification_status", "OK"));
  CHECK(field(verified, "status", "EEPROM_UNSAFE") && field(verified, "program_blocked", "1"));
  CHECK(field(release.run("identity"), "status", "EEPROM_UNSAFE"));
  Harness held(Model::TMP117, reboot(release), 0x4B);
  CHECK(field(held.banner, "restore_status", "OK") && field(held.banner, "eeprom_unsafe", "1"));
}

void evidence() {
  for (auto transfer : {9, 11}) {  // Lost unlock ACK, then lost first location ACK.
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    h.f.bus.script.resize(transfer);
    auto& fault = h.f.bus.script.back();
    fault.status = TMP11x::Status::Error(TMP11x::Err::I2C_TIMEOUT, "Lost ACK", INT32_MIN);
    fault.failedWriteWord = transfer == 9 ? 0x8000 : 0x1234;
    const auto result = finish(h, "I2C_TIMEOUT");
    const auto request = h.next;
    ProgramJournal journal;
    TMP11x::ProgramPlan plan{};
    std::uint32_t recovered{};
    CHECK(journal.open(h.f.medium.storage(), Model::TMP117, 38, plan, recovered) == ProgramJournal::State::PENDING);
    CHECK(recovered == request && plan.selected == 260 && plan.words[2] == 1200 && plan.words[8] == 42330);
    CHECK(plan.original.identityAtMs && plan.original.lock && plan.original.lock->observedAtMs);
    CHECK(plan.original.wordCount == 3 && plan.original.words[2].pointer == 8);
    CHECK(plan.original.words[2].raw == 0x4444 && plan.original.words[2].observedAtMs);
    CHECK(plan.lastPossibleWriteMs && field(result, "last_possible_write_ms", std::to_string(*plan.lastPossibleWriteMs)));
    CHECK(plan.unlockStatus && std::string_view(plan.unlockStatus->msg) == TMP11x::errorName(plan.unlockStatus->code));
    if (transfer == 9) {
      CHECK(plan.unlockStatus->is(TMP11x::Err::I2C_TIMEOUT) && plan.unlockStatus->detail == INT32_MIN);
      CHECK(!plan.issued && !plan.ambiguous && !plan.failed);
    } else {
      CHECK(plan.unlockStatus->ok() && plan.issued == 4 && plan.failed == 4 && plan.ambiguous == 4);
      CHECK(plan.powerCycleRequired && !plan.completed && !plan.awaitingReload);
      checkS3Storage(plan);
    }
    Harness fresh(Model::TMP117, reboot(h), 0x4B);
    CHECK(field(fresh.banner, "restore_status", "OK"));
    CHECK(field(fresh.run("program-idle " + std::to_string(request) + " same-target exclusive sole-alias"),
                "idle_verified", "1"));
    fresh.f.chip.powerOn();
    const auto checked = fresh.run(reload(fresh.next, request));
    CHECK(field(checked, "reloaded_locked", "1") && !fresh.f.counts.dataWrites);
    if (transfer == 9) CHECK(field(checked, "unlock_detail", "-2147483648") && field(checked, "checked", "0"));
    else CHECK(field(checked, "power_cycle_required", "1") && field(checked, "ambiguous", "4"));
  }
}

void malformed() {
  Harness h(Model::TMP117, setup, 0x4B);
  const auto clean = h.f.medium;
  start(h);
  finish(h, "OK");
  for (auto medium : {clean, h.f.medium}) {
    ProgramJournal journal;
    TMP11x::ProgramPlan plan{};
    std::uint32_t id{};
    const auto reject = [&](tmp11x_cli::ProgramStorage storage) {
      CHECK(journal.open(storage, Model::TMP117, 38, plan, id) == ProgramJournal::State::UNKNOWN);
      CHECK(!id && !journal.current());
      CHECK(!plan.original.identity.rawValid && !plan.original.wordCount && !plan.original.lock);
      CHECK(!plan.unlockStatus && !plan.issued && !plan.selected);
    };
    auto storage = medium.storage();
    for (auto& byte : medium.bytes) {
      byte ^= 1;
      reject(storage);
      byte ^= 1;
    }
    for (auto length : {0u, 1u, 207u, 209u}) {
      medium.length = length;
      reject(storage);
    }
    medium.length = medium.bytes.size();
    CHECK(journal.open(storage, Model::TMP117M, 38, plan, id) == ProgramJournal::State::UNKNOWN);
    for (auto unit : {"", ".invalid", "native-unit.2"}) {
      storage.unit = unit;
      reject(storage);
    }
    storage = medium.storage();
    storage.replace = nullptr;
    reject(storage);
  }
  Harness replay(Model::TMP117, [&](Fixture& f) {
    auto p = reboot(h)(f);
    p.session = h.platform.session;
    return p;
  }, 0x4B);
  blocked(replay);

  // Even with a valid checksum and matching media generation, an internally
  // inconsistent plan must be rejected by the driver before the first read.
  Harness inconsistent(Model::TMP117, [](Fixture& f) {
    auto p = setup(f);
    ProgramJournal prior;
    TMP11x::ProgramPlan plan{};
    std::uint32_t id{};
    CHECK(prior.open(p.programStorage, f.config.model, 36, plan, id) == ProgramJournal::State::CLEAN);
    CHECK(prior.confirm(1, 4));
    plan.original.identity = f.device.identityInfo();
    plan.original.lock.emplace();
    plan.unlockStatus.emplace();
    plan.issued = 4;
    CHECK(prior.retrieved(1, 35, plan));
    return p;
  }, 0x4B);
  blocked(inconsistent);
}

// Independent generation and checksum encoding for the version-one record.
void setGeneration(ProgramMedium& medium, std::uint64_t generation) {
  medium.generation = generation;
  for (unsigned i = 0; i < 8; ++i) medium.bytes[4 + i] = static_cast<std::uint8_t>(generation >> (8 * i));
  const auto length = medium.bytes.size() - 4;
  std::uint32_t hash = 2166136261u;
  for (std::size_t i = 0; i < length; ++i) hash = (hash ^ medium.bytes[i]) * 16777619u;
  for (unsigned i = 0; i < 4; ++i) medium.bytes[length + i] = static_cast<std::uint8_t>(hash >> (8 * i));
}

void exhaustion() {
  for (unsigned remaining = 0; remaining <= 3; ++remaining) {
    Harness h(Model::TMP117, [remaining](Fixture& f) {
      auto p = setup(f);
      setGeneration(f.medium, UINT64_MAX - remaining);
      return p;
    }, 0x4B);
    start(h);
    if (remaining < 3) {
      const auto before = h.f.bus.trace.size();
      CHECK(field(h.run(step), "program_blocked", "1"));
      CHECK(!h.f.medium.attempts && h.f.bus.trace.size() == before);
    } else {
      CHECK(field(finish(h, "OK"), "status", "OK"));
      CHECK(field(h.run(idle), "idle_verified", "1"));
      h.f.chip.powerOn();
      CHECK(field(h.run(reload(h.next)), "status", "OK") && h.f.medium.generation == UINT64_MAX);
    }
  }
}

void noUnlock() {
  for (bool skip : {false, true}) {
    Harness h(Model::TMP117, setup, 0x4B);
    if (skip) {
      h.f.chip.words[2] = 1200;
      h.f.chip.words[8] = 42330;
    }
    start(h);
    if (!skip) {
      h.f.bus.script.resize(9);
      h.f.bus.script.back().status = TMP11x::Status::Error(TMP11x::Err::I2C_NOT_STARTED, "Refused unlock");
    }
    const auto taken = finish(h, skip ? "OK" : "I2C_NOT_STARTED");
    CHECK(field(taken, "skipped", skip ? "260" : "0"));
    CHECK(field(taken, "unlock_status", skip ? "null" : "I2C_NOT_STARTED"));
    CHECK(field(taken, "issued", "0") && !h.f.chip.cycles[2] && !h.f.chip.cycles[8]);
    CHECK(h.f.medium.attempts == 2 && h.f.counts.dataWrites == (skip ? 0u : 1u));
    Harness fresh(Model::TMP117, reboot(h), 0x4B);
    CHECK(field(fresh.banner, "program_blocked", "0") && field(fresh.run(idle), "status", "RESULT_NOT_AVAILABLE"));
  }
  for (bool polled : {false, true}) {
    Harness h(Model::TMP117, setup, 0x4B);
    start(h);
    if (polled) CHECK(field(h.run(step), "status", "IN_PROGRESS"));
    CHECK(field(h.run("job cancel"), "status", "CANCELLED"));
    const auto taken = h.run("job result 1");
    CHECK(field(taken, "op_status", "CANCELLED") && field(taken, "unlock_status", "null"));
    CHECK(h.f.medium.attempts == (polled ? 2u : 0u));
    Harness fresh(Model::TMP117, reboot(h), 0x4B);
    CHECK(field(fresh.banner, "program_blocked", "0") && !fresh.f.counts.dataWrites);
  }
}
}  // namespace

int main() {
  checkS3Console();
  admission();
  verify();
  failures();
  restart();
  flashRestart();
  cutPoints();
  storageFaults();
  evidence();
  exhaustion();
  malformed();
  noUnlock();
}
