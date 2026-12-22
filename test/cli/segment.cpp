#include "Harness.h"
#include "ObservationProfile.h"

namespace {
using namespace cli_test;
using TMP11x::Err;
using TMP11x::Model;
using TMP11x::Status;

constexpr auto reset = "general-call-reset 72,72,73 exclusive confirm-general-call-reset";
constexpr auto scan = "alert-response 72,72,73 3 exclusive confirm-alert-response";

auto setup(bool general) {
  return [general](Fixture& f) {
    CHECK(f.enableSegment(general ? "general-call-reset" : "alert-response"));
    f.advanceClock = true;
    auto platform = f.platform(37);
    platform.protocol = tmp11x_cli::Protocol::V2;
    return platform;
  };
}

void admission(bool general) {
  const auto command = general ? reset : scan;
  Harness h(Model::TMP117, setup(general));
  const auto help = h.run("help");
  CHECK(help.find(",alert-response:PARTICIPANTS:CAPACITY:exclusive:confirm-alert-response,") != std::string::npos);
  CHECK(help.find(",general-call-reset:PARTICIPANTS:exclusive:confirm-general-call-reset,") != std::string::npos);
  CHECK(help.find("scratch-write") == std::string::npos && help.find("program-step") == std::string::npos);
  CHECK(field(h.run(general ? scan : reset), "status", "UNSUPPORTED"));
  for (auto bad : {"general-call-reset 72,73 exclusive confirm-general-call-reset",
                   "general-call-reset 72,72,73 exclusive confirm-alert-response",
                   "general-call-reset 72,72,73 confirm-general-call-reset",
                   "alert-response 72,72,73 1 exclusive confirm-general-call-reset",
                   "alert-response 72,72,73 3 exclusive", "general-call-reset 72,72,73 exclusive",
                   "alert-response 72,73,72 1 exclusive confirm-alert-response",
                   "alert-response 72,72,73 0 exclusive confirm-alert-response",
                   "alert-response 72,72,73 6 exclusive confirm-alert-response",
                   "alert-response 72,72,73 03 exclusive confirm-alert-response",
                   "scratch-write 1 1 acknowledge-traceability-loss", "job program-step 1 confirm-nonvolatile"}) {
    CHECK(field(h.run(bad), "status", "INVALID_PARAM"));
  }
  auto& f = h.f;
  f.segment.alias = &f.device;
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH"));
  f.segment.alias = &f.alias;
  CHECK(f.alias.unbind().ok());
  CHECK(field(h.run(command), "status", "NOT_BOUND"));
  CHECK(f.alias.bind(f.config).ok());
  CHECK(field(h.run("bind TMP117M 72"), "status", "OK"));
  CHECK(field(h.run(command), "status", "IDENTITY_MISMATCH"));
  CHECK(field(h.run("bind TMP117 72"), "status", "OK"));
  TMP11x::OperationToken token;
  TMP11x::OperationResult result;
  for (auto* device : {&f.device, &f.alias, &f.peer}) {
    CHECK(device->startInitialize(0, 100, token).inProgress());
    CHECK(field(h.run(command), "status", "BUSY"));
    CHECK(device->cancel().is(Err::CANCELLED));
    CHECK(field(h.run(command), "status", "BUSY"));
    CHECK(device->takeResult(token, result).ok());
  }
  CHECK(f.alias.restoreProgrammingSession(TMP11x::ProgramHistory::UNKNOWN, {}).is(Err::EEPROM_UNSAFE));
  CHECK(field(h.run(command), "status", "EEPROM_UNSAFE"));
  CHECK(!f.counts.generalCalls && !f.counts.alertResponses && f.bus.trace.empty());
}

void broadcast(Model model, Status outcome, bool late = false) {
  Harness h(model, setup(true));
  auto& f = h.f;
  for (auto* participant : {&f.device, &f.alias, &f.peer}) {
    TMP11x::RegisterObservation word;
    CHECK(participant->readRegister(1, word).ok());
    CHECK(participant->getSettingsSnapshot().config);
    CHECK(!participant->healthSnapshot().totalSuccess && !participant->healthSnapshot().totalFailures);
  }
  f.bus.trace.clear();
  if (late) f.segment.transport.operationTimeoutMs = 2;
  f.bus.script.push_back({outcome});
  const auto reply = h.run(reset);
  const bool attempted = !outcome.is(Err::I2C_NOT_STARTED);
  CHECK(field(reply, "status", late ? "OPERATION_TIMEOUT" : TMP11x::errorName(outcome.code)));
  CHECK(field(reply, "transfer_status", TMP11x::errorName(outcome.code)));
  CHECK(field(reply, "attempted", attempted ? "1" : "0"));
  CHECK(field(reply, "aggregate_ack", outcome.ok() ? "1" : "0"));
  CHECK(f.bus.trace.size() == 1 && f.counts.generalCalls == unsigned(attempted));
  const auto& frame = f.bus.trace.front();
  CHECK(frame.address == 0 && frame.tx == std::vector<std::uint8_t>{6} && !frame.rxLen);
  for (auto* participant : {&f.device, &f.alias, &f.peer}) {
    CHECK(participant->getSettingsSnapshot().config.has_value() == !attempted);
    CHECK(!participant->healthSnapshot().totalSuccess && !participant->healthSnapshot().totalFailures);
  }
  CHECK(!f.counts.alertResponses && !f.counts.dataWrites && f.counts.reads == 3);
}

void arbitration(Model model) {
  Harness h(model, setup(false));
  auto& f = h.f;
  const auto reply = h.run(scan);
  CHECK(field(reply, "status", "OK") && field(reply, "stop", "ADDRESS_NACK"));
  CHECK(field(reply, "callbacks", "3") && field(reply, "rows", "2"));
  CHECK(field(reply, "transfer_status", "I2C_NACK_ADDR") && field(reply, "last_received", "0"));
  CHECK(f.bus.trace.size() == 3 && f.counts.alertResponses == 3);
  CHECK(f.bus.trace[0].rx == std::vector<std::uint8_t>{145});
  CHECK(f.bus.trace[1].rx == std::vector<std::uint8_t>{146} && f.bus.trace[2].rx.empty());
  for (const auto& frame : f.bus.trace) {
    CHECK(frame.address == 12 && !frame.txLen && frame.rxLen == 1 && frame.timeoutMs);
  }
  for (auto* participant : {&f.device, &f.alias, &f.peer}) {
    const auto alerts = participant->getAlertStatus();
    CHECK(alerts.possibleLoss && alerts.lastResponse && !alerts.pendingHigh && !alerts.pendingLow);
    CHECK(alerts.lastResponse->raw == (participant == &f.peer ? 146 : 145));
    CHECK(!participant->healthSnapshot().totalSuccess && !participant->healthSnapshot().totalFailures);
  }
  const auto events = h.run("take-events");
  CHECK(field(events, "status", "OK") && field(events, "alert_loss", "1"));
  CHECK(field(events, "ara_raw", "145") && field(events, "ara_ok", "1") && field(events, "ara_listed", "1"));
  CHECK(field(events, "pending_high", "0") && field(events, "pending_low", "0"));
  const auto empty = h.run("take-events");
  CHECK(field(empty, "ara_raw", "null") && field(empty, "alert_loss", "0"));
  CHECK(f.alias.getAlertStatus().lastResponse && f.peer.getAlertStatus().lastResponse);
  CHECK(f.bus.trace.size() == 3 && f.counts.alertResponses == 3);
  CHECK(!f.counts.generalCalls && !f.counts.dataWrites && !f.counts.reads);
}

void faults() {
  Harness h(Model::TMP117, setup(false));
  auto& f = h.f;
  TMP11x::test::TransferOutcome fault{};
  fault.alertByte = 0xff;
  fault.status = Status::Error(Err::I2C_ERROR, "Lost", -7);
  fault.receivedBytes = 1;
  f.bus.script.push_back({});
  f.bus.script.push_back(fault);
  const auto failed = h.run(scan);
  CHECK(field(failed, "stop", "INDETERMINATE") && field(failed, "transfer_detail", "-7"));
  CHECK(field(failed, "rows", "2") && field(failed, "raw", "255") && field(failed, "listed", "0"));
  CHECK(field(failed, "transfer_ok", "0") && f.counts.alertResponses == 2);
  f.second->words[1] |= 0x10;  // A threshold therm assertion survives the first receive.
  const auto repeat = h.run(scan);
  CHECK(field(repeat, "stop", "REPEATED_ADDRESS") && field(repeat, "rows", "2"));
  f.segment.transport.operationTimeoutMs = 2;
  const auto expired = h.run(scan);
  CHECK(field(expired, "stop", "DEADLINE") && field(expired, "transfer_status", "OK"));
  CHECK(field(expired, "rows", "1") && field(expired, "transfer_ok", "1"));
  CHECK(f.bus.trace.size() == 5 && f.counts.alertResponses == 5);
}

void ordinaryRead() {
  Harness h(Model::TMP117, setup(false));
  auto& f = h.f;
  CHECK(field(h.run("config"), "status", "OK"));
  CHECK(f.bus.trace.size() == 1 && f.bus.trace.front().address == 72);
  CHECK(f.counts.reads == 1 && !f.counts.alertResponses && !f.counts.generalCalls);
  const auto remaining = h.run(scan);
  CHECK(field(remaining, "rows", "1") && field(remaining, "responder", "73"));
  CHECK(field(remaining, "stop", "ADDRESS_NACK") && f.counts.alertResponses == 2);
  CHECK(f.counts.reads == 1 && !f.counts.dataWrites && !f.counts.generalCalls);
}

}  // namespace

int main() {
  static_assert(!tmp11x_cli::ObservationProfile{"IDF", "esp32s3", "dedicated", 8, 100000}.validFrames());
  Harness legacy;
  CHECK(field(legacy.run(scan), "status", "INVALID_PARAM"));
  CHECK(field(legacy.run(reset), "status", "INVALID_PARAM") && legacy.f.bus.trace.empty());
  admission(true);
  admission(false);
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    broadcast(model, Status::Ok());
    broadcast(model, Status::Ok(), true);
    broadcast(model, Status::Error(Err::I2C_NACK_ADDR, "NACK"));
    broadcast(model, Status::Error(Err::I2C_NOT_STARTED, "Refused"));
    arbitration(model);
  }
  faults();
  ordinaryRead();
}
