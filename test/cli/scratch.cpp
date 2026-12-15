#include "Harness.h"
#include "ObservationProfile.h"

namespace {
using namespace cli_test;
using TMP11x::Err;
using TMP11x::Model;
using tmp11x_cli::Protocol;
using Bytes = std::vector<std::uint8_t>;

constexpr auto confirm = " acknowledge-traceability-loss";

auto setup(unsigned index) {
  return [index](Fixture& f) {
    if (index) CHECK(f.enableScratch(index));
    f.advanceClock = true;
    auto p = f.platform(37);
    p.protocol = Protocol::V2;
    return p;
  };
}

std::string command(unsigned index = 1) {
  return "scratch-write " + std::to_string(index) + " 42330" + confirm;
}

void admission() {
  using tmp11x_cli::ObservationProfile;
  constexpr ObservationProfile board{"IDF", "esp32s3", "dedicated", 8, 100000};
  static_assert(board.validFrames() && board.frames.scratchWrite);
  static_assert(!ObservationProfile{"Arduino", "esp32s3", "address", 8, 100000}.validFrames());
  static_assert(!ObservationProfile{"IDF", "esp32s3", "retained", 8, 100000}.validFrames());
  static_assert(!ObservationProfile{"IDF", "esp32s2", "dedicated", 8, 100000}.validFrames());
  static_assert(!ObservationProfile{"IDF", "esp32s3", "dedicated", 3, 100000}.validFrames());
  static_assert(!ObservationProfile{"Arduino", "esp32s3", "dedicated", 8, 400000}.validFrames());
  CHECK(std::string_view(board.declaration) == "TMP11X-CLI:2:IDF:esp32s3:dedicated:8:100000:"
        "addressed-reset,observe,scratch-write,trace,traceability-loss,trigger-only,volatile-cycle");
  Harness legacy;
  CHECK(legacy.run("help").find("scratch-write") == std::string::npos);
  CHECK(field(legacy.run(command()), "cmd", "null") && legacy.f.bus.trace.empty());
  Harness disabled(Model::TMP117, setup(0));
  CHECK(field(disabled.run("caps"), "scratch_write", "0"));
  CHECK(field(disabled.run(command()), "status", "UNSUPPORTED") && disabled.f.bus.trace.empty());

  Harness isolated(Model::TMP117, setup(1));
  CHECK(field(isolated.run("begin"), "status", "I2C_NOT_STARTED"));
  CHECK(!isolated.f.counts.dataWrites);
  Harness mismatch(Model::TMP117, setup(1));
  mismatch.f.chip.words[15] = 0x1116;
  const auto wrong = mismatch.run(command());
  CHECK(field(wrong, "status", "IDENTITY_MISMATCH") && field(wrong, "failed_ptr", "15"));
  CHECK(mismatch.f.counts.reads == 1 && !mismatch.f.counts.dataWrites);

  Harness h(Model::TMP117, setup(1));
  CHECK(h.run("help").find("scratch-write:SHADOW:RAW:acknowledge-traceability-loss") != std::string::npos);
  CHECK(field(h.run("caps"), "scratch_write", "1"));
  for (auto args : {"0 1", "4 1", "5 1", "01 0", "1 -1", "1 00", "1 +1", "1 65536", "1 0x07"}) {
    CHECK(field(h.run(std::string("scratch-write ") + args + confirm), "status", "INVALID_PARAM"));
  }
  for (auto bad : {"scratch-write 1 1", "scratch-write 1 1 yes", "scratch-write 1 1 acknowledge-traceability-loss extra",
                   "eeprom unlock", "eeprom 5 1", "general-call-reset", "alert-response"}) {
    CHECK(field(h.run(bad), "status", "INVALID_PARAM"));
  }
  CHECK(field(h.run("watch 2 10"), "status", "OK"));
  CHECK(field(h.run(command()), "status", "BUSY"));
  CHECK(field(h.run("stop"), "status", "OK"));
  CHECK(field(h.run("trace-ready 2 500 3000"), "status", "OK"));
  for (int i = 0; i < 2; ++i) {
    CHECK(field(h.run(command()), "status", "BUSY"));
    CHECK(field(h.run("stop"), "status", "OK"));
  }
  CHECK(field(h.run("job start init 1000"), "status", "OK"));
  CHECK(field(h.run(command()), "status", "BUSY"));
  CHECK(field(h.run("job cancel"), "status", "CANCELLED"));
  CHECK(field(h.run(command()), "status", "BUSY"));
  CHECK(field(h.run("job result 1"), "status", "OK"));
  CHECK(field(h.run("unbind"), "status", "OK"));
  CHECK(field(h.run(command()), "status", "NOT_BOUND"));
  CHECK(h.f.bus.trace.empty());
}

void mappedWords(Model model) {
  const bool four = model == Model::TMP116 || model == Model::TMP116N;
  const Bytes reads = four ? Bytes{15, 5, 6, 7, 8, 4} : Bytes{15, 5, 6, 8, 4};
  for (unsigned index = 1; index + 1 < reads.size(); ++index) {
    Harness h(model, setup(index));
    const auto pointer = reads[index];
    auto& f = h.f;
    const auto original = f.chip.words;
    CHECK(!f.config.i2cGeneralCall && !f.config.i2cReceive && !f.config.i2cSessionWrite);
    CHECK(field(h.run("unique-id"), "status", "OK"));
    f.bus.trace.clear();
    f.tick = UINT32_MAX - 4;
    const auto issue = h.run(command(index));
    CHECK(field(issue, "status", "OK") && field(issue, "transfer_status", "OK"));
    CHECK(field(issue, "attempted", "1") && field(issue, "write_attempts", "1"));
    CHECK(field(issue, "route_may_clear", "0") && field(issue, "provenance", "UNKNOWN"));
    CHECK(field(issue, "shadows", four ? "4" : "3") && field(issue, "failed_ptr", "null"));
    CHECK(f.bus.trace.size() == reads.size() + 1 && !f.scratchPointer);
    for (std::size_t i = 0; i < reads.size(); ++i) {
      const auto& frame = f.bus.trace[i];
      CHECK(frame.combinedRead && frame.address == 0x48 && frame.tx == Bytes{reads[i]} && frame.rxLen == 2);
    }
    const auto& write = f.bus.trace.back();
    CHECK(write.address == 0x48 && !write.combinedRead && write.tx == Bytes({pointer, 0xA5, 0x5A}));
    CHECK(field(h.send(request(h.next, command(index), 37, Protocol::V2)), "reason", "request_order"));
    CHECK(field(h.run("unique-id"), "raw", "42330"));
    CHECK(f.counts.dataWrites == 1 && f.counts.reads == 3 * reads.size());
    CHECK(f.chip.generalCallImage == original);
    for (auto cycles : f.chip.cycles) CHECK(!cycles);
    auto expected = original;
    expected[pointer] = 0xA55A;
    CHECK(f.chip.words == expected);
  }
  for (unsigned i = 0; i < reads.size(); ++i) {
    Harness h(model, setup(1));
    h.f.shortAt = i + 1;
    const auto partial = h.run(command());
    CHECK(field(partial, "status", "I2C_SHORT_TRANSFER") && field(partial, "rows", std::to_string(i)));
    CHECK(field(partial, "failed_ptr", std::to_string(reads[i])) && field(partial, "attempted", "0"));
    CHECK(field(partial, "transfer_status", "null") && h.f.bus.trace.size() == i + 1 && !h.f.counts.dataWrites);
  }
}

void writeOutcomes() {
  for (auto guard : {0x4000, 0x8000, 0xC000}) {
    Harness h(Model::TMP117, setup(1));
    CHECK(field(h.run("unique-id"), "unlocked", "0"));
    h.f.chip.words[4] = guard;
    const auto reply = h.run(command());
    CHECK(field(reply, "status", guard == 0x4000 ? "MEASUREMENT_NOT_READY" : "EEPROM_UNSAFE"));
    CHECK(field(reply, "failed_ptr", "4") && field(reply, "raw", std::to_string(guard)));
    CHECK(!h.f.counts.dataWrites && h.f.counts.reads == 10);
  }
  for (auto code : {Err::I2C_NOT_STARTED, Err::I2C_TIMEOUT, Err::OK}) {
    Harness h(Model::TMP117, setup(1));
    auto& f = h.f;
    f.bus.script.resize(6);
    auto& outcome = f.bus.script.back();
    if (code == Err::OK) {
      f.config.operationTimeoutMs = 15;  // Callback completes at expiry.
      CHECK(f.device.bind(f.config).ok());
    } else {
      outcome.status = TMP11x::Status::Error(code, "scripted", -17);
      outcome.failedWriteWord = 0xA55A;
    }
    const auto result = h.run(command());
    const bool attempted = code != Err::I2C_NOT_STARTED;
    CHECK(field(result, "status", code == Err::OK ? "OPERATION_TIMEOUT" : TMP11x::errorName(code)));
    CHECK(field(result, "transfer_status", TMP11x::errorName(code)));
    CHECK(field(result, "transfer_detail", code == Err::OK ? "0" : "-17"));
    CHECK(field(result, "attempted", attempted ? "1" : "0"));
    CHECK(field(result, "write_possible", attempted ? "1" : "0"));
    CHECK(field(result, "raw", "4369") && f.bus.trace.size() == 6);
    CHECK(field(h.run("unique-id"), "raw", attempted ? "42330" : "4369"));
    CHECK(!f.chip.cycles[5] && f.counts.dataWrites == unsigned(attempted));
  }
}
}  // namespace

int main() {
  admission();
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    mappedWords(model);
  }
  writeOutcomes();
}
