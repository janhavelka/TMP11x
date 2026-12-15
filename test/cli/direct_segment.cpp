#include "Harness.h"
#include "ObservationProfile.h"
#include "../../examples/esp_idf/basic/main/IdfTransport.h"

namespace {
using namespace cli_test;
using TMP11x::Model;
using TMP11x::Status;
using TMP11x::test::FakeTmp11xBus;
using tmp11x_cli::ObservationProfile;

constexpr bool broadcast = TMP11X_CLI_BROADCAST;
constexpr ObservationProfile resetProfile{"IDF", "esp32s3", "broadcast", 8, 100000};
constexpr ObservationProfile araProfile{"IDF", "esp32s3", "ara", 8, 100000};
constexpr auto profile = broadcast ? resetProfile : araProfile;
constexpr auto reset = "general-call-reset 75 exclusive confirm-general-call-reset";
constexpr auto scan = "alert-response 75 3 exclusive confirm-alert-response";
constexpr auto command = broadcast ? reset : scan;
static_assert(resetProfile.validFrames() == broadcast && araProfile.validFrames() == !broadcast);
static_assert(!ObservationProfile{"Arduino", "esp32s3", "dedicated", 8, 100000}.validFrames());
static_assert(!ObservationProfile{"Arduino", "esp32s3", "address", 8, 100000}.validFrames());
static_assert(!ObservationProfile{"Arduino", "esp32s3", "broadcast", 3, 100000}.validFrames());
static_assert(!ObservationProfile{"IDF", "esp32s2", "ara", 8, 100000}.validFrames());
static_assert(!ObservationProfile{"IDF", "esp32s3", "ara", 8, 400000}.validFrames());

// Use the board adapter and its counter projection, replacing only the SDK.
struct Backend {
  using Handle = std::uint8_t;
  FakeTmp11xBus* wire{};
  std::uint64_t nowUs() const { return 1000; }
  Status select(Handle address, std::uint32_t, tmp11x_idf::Attempts&, Handle& handle) {
    handle = address;
    return Status::Ok();
  }
  Status read(Handle address, const std::uint8_t* tx, std::uint8_t* rx, int ms) {
    return FakeTmp11xBus::writeRead(address, tx, 1, rx, 2, ms, wire);
  }
  Status write(Handle address, const std::uint8_t* tx, std::size_t len, int ms) {
    return FakeTmp11xBus::generalCall(address, tx, len, ms, wire);
  }
  Status receive(Handle address, std::uint8_t* rx, std::size_t len, std::size_t& received, int ms) {
    const auto status = FakeTmp11xBus::receive(address, rx, len, received, ms, wire);
    // Neither SDK can prove an address-phase NACK.
    return status.ok() ? status : tmp11x_idf::sdkStatus(259, 263);
  }
};

void exercise(Model model) {
  Backend backend;
  using Bus = tmp11x_idf::Transport<Backend>;
  Bus bus(backend, tmp11x_idf::timing::Chip::s3, profile.hz, 37, profile.frames);
  Harness h(model, [&](Fixture& f) {
    backend.wire = &f.bus;
    f.bus.allowGeneralCall = broadcast;
    f.bus.allowAlertResponse = !broadcast;
    f.config.i2cUser = &bus;
    f.config.i2cTimeoutMs = 1000;
    Bus::configure(f.config);
    CHECK(f.device.bind(f.config).ok());
    auto p = profile.platform();
    p.session = 37;
    p.discoveryBinding = &f.config;
    p.discoverMask = p.bindMask = profile.mask;
    p.configureTransport = Bus::configure;
    p.user = &bus;
    p.counters = [](void* user) { return profile.counters(static_cast<Bus*>(user)->snapshot(), 0); };
    return p;
  }, 0x4B);
  const auto help = h.run("help");
  CHECK((help.find("confirm-general-call-reset") != std::string::npos) == broadcast);
  CHECK((help.find("confirm-alert-response") != std::string::npos) == !broadcast);
  CHECK(help.find("scratch-write") == std::string::npos && help.find("program-step") == std::string::npos);
  const auto caps = h.run("caps");
  CHECK(field(caps, "general_call_reset", broadcast ? "1" : "0"));
  CHECK(field(caps, "alert_response", broadcast ? "0" : "1") && field(caps, "retained_temp", "0"));
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH"));
  CHECK(field(h.run("identity"), "status", "OK"));
  for (auto bad : {broadcast ? scan : reset, "general-call-reset 72,72,73 exclusive confirm-general-call-reset",
                   "alert-response 72,72,73 3 exclusive confirm-alert-response",
                   "general-call-reset 75 exclusive", "alert-response 75 3 exclusive",
                   "general-call-reset 75 exclusive confirm-alert-response",
                   "alert-response 75 3 exclusive confirm-general-call-reset",
                   "alert-response 75 6 exclusive confirm-alert-response",
                   "scratch-write 1 1 acknowledge-traceability-loss", "job program-step 1 confirm-nonvolatile"}) {
    CHECK(field(h.run(bad), "status", "INVALID_PARAM"));
  }
  CHECK(field(h.run("invalidate"), "status", "OK"));
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH"));
  CHECK(field(h.run("read-retained"), "status", "NOT_INITIALIZED"));
  CHECK(h.f.bus.trace.size() == 1 && h.f.bus.trace.front().address == 75);
  CHECK(field(h.run("identity"), "status", "OK"));
  CHECK(field(h.run("xfer"), "reads", "2"));
  h.f.chip.activeAlertHigh = true;
  const auto reply = h.run(command);
  CHECK(field(reply, "participants", "75"));
  if (broadcast) {
    CHECK(field(reply, "attempted", "1") && field(reply, "aggregate_ack", "1") && field(reply, "status", "OK"));
    CHECK(h.f.bus.trace.size() == 3 && h.f.bus.trace[2].address == 0);
  } else {
    CHECK(field(reply, "raw", "151") && field(reply, "listed", "1") && field(reply, "rows", "1"));
    CHECK(field(reply, "stop", "INDETERMINATE") && field(reply, "callbacks", "2"));
    CHECK(field(reply, "transfer_status", "I2C_ERROR") && field(reply, "status", "I2C_ERROR"));
    CHECK(h.f.bus.trace.size() == 4 && h.f.bus.trace[2].address == 12 && h.f.bus.trace[3].address == 12);
  }
  const auto counts = h.run("xfer");
  CHECK(field(counts, "general_calls", broadcast ? "1" : "0"));
  CHECK(field(counts, "alert_responses", broadcast ? "0" : "2"));
  CHECK(field(counts, "pointer_writes", "2") && field(counts, "reads", "2"));
  CHECK(field(counts, "data_writes", "0") && field(counts, "retained_reads", "0"));
  const auto before = h.f.bus.trace.size();
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH") && h.f.bus.trace.size() == before);
  CHECK(field(h.run("unbind"), "status", "OK"));
  CHECK(field(h.run(command), "status", "NOT_BOUND"));
  CHECK(field(h.run("bind TMP117 75"), "status", "OK"));
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH") && h.f.bus.trace.size() == before);
  if (model == Model::TMP116 || model == Model::TMP116N) {
    CHECK(field(h.run("identity"), "status", "IDENTITY_MISMATCH"));
    CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH") && h.f.bus.trace.size() == before + 1);
    return;
  }
  CHECK(field(h.run("identity"), "status", "OK"));
  CHECK(field(h.send(request(1, "version", 0, tmp11x_cli::Protocol::V2)), "status", "OK"));
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH") && h.f.bus.trace.size() == before + 1);
  CHECK(field(h.run("identity"), "status", "OK"));
  CHECK(field(h.send("broken\n"), "type", "error"));
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH") && h.f.bus.trace.size() == before + 2);
  if (broadcast) {
    // Foreign EUN requires timed idle evidence before a reset.
    h.f.chip.words[4] = 0x8000;
    TMP11x::RegisterObservation guard;
    CHECK(h.f.device.readRegister(4, guard).ok());
  }
  CHECK(field(h.run("identity"), "status", "OK"));
  if (!broadcast) {
    // ARA checks for a possibly programming session, independently of EUN.
    CHECK(h.f.device.restoreProgrammingSession(TMP11x::ProgramHistory::UNKNOWN, {}).is(TMP11x::Err::EEPROM_UNSAFE));
  }
  CHECK(field(h.run(command), "status", "EEPROM_UNSAFE"));
  CHECK(h.f.bus.trace.size() == before + (broadcast ? 4 : 3));
}
}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119})
    exercise(model);
}
