#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Device = ::TMP11x::TMP11x;

#define CHECK(condition)                                                    \
  do {                                                                      \
    if (!(condition)) {                                                     \
      std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition);   \
      std::exit(EXIT_FAILURE);                                              \
    }                                                                       \
  } while (false)

struct Segment {
  FakeTmp11xBus bus;
  FakeTmp11xDevice low, high;
  Device first, second;
  Device* participants[2]{&second, &first};
  Config binding, transport;
  AlertResponse replies[6]{};
  std::uint32_t tick = 0;
  bool advance = true;

  explicit Segment(Model model, AlertMode mode = AlertMode::ALERT,
                   PinFunction pin = PinFunction::THRESHOLD) : low(model), high(model) {
    CHECK(bus.attach(0x4B, high) && bus.attach(0x48, low));
    low.words[15] = high.words[15] = model == Model::TMP116 || model == Model::TMP116N ? 0x1116 : 0xA117;
    bus.allowAlertResponse = true;
    binding.model = model;
    binding.i2cWrite = FakeTmp11xBus::write;
    binding.i2cWriteRead = FakeTmp11xBus::writeRead;
    binding.i2cReceive = transport.i2cReceive = FakeTmp11xBus::receive;
    binding.i2cUser = transport.i2cUser = &bus;
    binding.timeUser = transport.timeUser = this;
    binding.nowMs = transport.nowMs = [](void* user) {
      auto& f = *static_cast<Segment*>(user);
      return f.advance ? f.tick++ : f.tick;
    };
    binding.i2cAddress = 0x4B;
    CHECK(second.begin(binding).ok());
    binding.i2cAddress = 0x48;
    binding.settings.alertMode = mode;
    binding.settings.pinFunction = pin;
    binding.settings.polarity = Polarity::ACTIVE_HIGH;
    CHECK(first.begin(binding).ok());
    transport.operationTimeoutMs = 20;
    transport.i2cTimeoutMs = 7;
    bus.trace.clear();
  }

  AlertScanResult scan(std::size_t capacity = 6) {
    return scanAlertResponses(transport, participants, 2, replies, capacity);
  }

  void inject(std::uint8_t raw) {
    TransferOutcome script;
    script.alertByte = raw;
    bus.script.push_back(script);
  }

  // -1 represents a receive that delivered no bytes.
  void trace(std::initializer_list<int> bytes) const {
    CHECK(bus.trace.size() == bytes.size());
    std::size_t index = 0;
    for (int byte : bytes) {
      const auto& frame = bus.trace[index++];
      CHECK(frame.address == 0x0C && !frame.combinedRead && frame.txLen == 0 && frame.tx.empty());
      CHECK(frame.rxLen == 1 && frame.timeoutMs > 0 && frame.timeoutMs <= transport.i2cTimeoutMs);
      if (byte < 0) CHECK(frame.rx.empty());
      else CHECK(frame.rx.size() == 1 && frame.rx[0] == byte);
    }
  }
};

void admission(Model model) {
  Segment f{model};
  Sample sample;
  f.bus.allowRetainedTemperature = true;
  CHECK(f.first.readLatest(sample).ok());
  f.bus.trace.clear();
  auto invalid = f.transport;
  invalid.i2cReceive = nullptr;
  CHECK(scanAlertResponses(invalid, f.participants, 2, f.replies, 6).status.is(Err::UNSUPPORTED));
  invalid = f.transport;
  invalid.receiveScope = ReceiveScope::RETAINED_TEMP_ONLY;
  CHECK(scanAlertResponses(invalid, f.participants, 2, f.replies, 6).status.is(Err::UNSUPPORTED));
  invalid.receiveScope = static_cast<ReceiveScope>(255);
  CHECK(scanAlertResponses(invalid, f.participants, 2, f.replies, 6).status.is(Err::INVALID_CONFIG));
  invalid = f.transport;
  invalid.nowMs = nullptr;
  CHECK(scanAlertResponses(invalid, f.participants, 2, f.replies, 6).status.is(Err::CLOCK_REQUIRED));
  invalid = f.transport;
  invalid.i2cTimeoutMs = 0;
  CHECK(scanAlertResponses(invalid, f.participants, 2, f.replies, 6).status.is(Err::INVALID_CONFIG));
  CHECK(f.scan(0).status.is(Err::INVALID_PARAM));
  CHECK(scanAlertResponses(f.transport, nullptr, 1, f.replies, 6).status.is(Err::INVALID_PARAM));
  CHECK(scanAlertResponses(f.transport, f.participants, 2, nullptr, 6).status.is(Err::INVALID_PARAM));
  Device unbound;
  f.participants[1] = &unbound;
  CHECK(f.scan().status.is(Err::NOT_BOUND));
  f.participants[1] = &f.first;
  OperationToken token;
  OperationResult job;
  CHECK(f.second.startRead(ReadKind::LATEST, 0, 100, token).inProgress());
  CHECK(f.scan().status.is(Err::BUSY));
  CHECK(f.second.cancel().is(Err::CANCELLED));
  const auto pending = f.scan();
  CHECK(pending.status.is(Err::BUSY) && pending.stop == AlertScanStop::REFUSED);
  CHECK(!pending.callbackCount && !pending.responseCount && !pending.lastTransferStatus);
  CHECK(f.second.takeResult(token, job).ok());
  f.trace({});
  CHECK(f.first.readRetainedTemperature(sample).ok());
  f.bus.trace.clear();
  const auto empty = f.scan();
  CHECK(empty.status.ok() && empty.stop == AlertScanStop::ADDRESS_NACK);
  CHECK(!empty.responseCount && empty.callbackCount == 1 && empty.lastReceived == 0);
  CHECK(empty.lastTransferStatus->is(Err::I2C_NACK_ADDR));
  CHECK(!f.first.getAlertStatus().possibleLoss && !f.second.getAlertStatus().lastResponse);
  CHECK(f.first.readRetainedTemperature(sample).is(Err::MEASUREMENT_NOT_READY));
  f.trace({-1});
}

void arbitration(Model model, bool direction) {
  Segment f{model};
  const auto before = f.first.healthSnapshot();
  f.low.activeAlertHigh = direction;
  f.high.activeAlertHigh = !direction;
  f.low.words[1] |= direction ? 0x8000 : 0x4000;
  f.high.words[1] |= direction ? 0x4000 : 0x8000;
  const auto low = f.low.words;
  const auto high = f.high.words;
  f.tick = 0xFFFFFFFD;
  f.transport.operationTimeoutMs = 10;
  const auto result = f.scan();
  CHECK(result.status.ok() && result.stop == AlertScanStop::ADDRESS_NACK);
  CHECK(result.responseCount == 2 && result.callbackCount == 3 && !result.lastReceived);
  CHECK(result.lastTransferStatus->is(Err::I2C_NACK_ADDR));
  f.trace({direction ? 0x91 : 0x90, direction ? 0x96 : 0x97, -1});
  CHECK(f.bus.trace[0].timeoutMs == 7 && f.bus.trace[1].timeoutMs == 7 && f.bus.trace[2].timeoutMs == 5);
  CHECK(f.replies[0].address() == 0x48 && f.replies[0].high() == direction);
  CHECK(f.replies[1].address() == 0x4B && f.replies[1].high() != direction);
  CHECK(!f.low.activeAlertHigh && !f.high.activeAlertHigh);
  CHECK(f.low.words == low && f.high.words == high);
  for (std::size_t i = 0; i < 2; ++i) {
    const auto& reply = f.replies[i];
    CHECK(reply.listed && reply.transferOk && reply.pinEffect == AlertPinEffect::MAY_DEASSERT);
    const auto evidence = f.participants[1 - i]->getAlertStatus();
    CHECK(evidence.possibleLoss && evidence.lastResponse && evidence.lastResponse->raw == reply.raw);
    CHECK(!evidence.firstEvent && !evidence.pendingHigh && !evidence.pendingLow);
  }
  CHECK(f.first.healthSnapshot().totalSuccess == before.totalSuccess);
  CHECK(f.first.healthSnapshot().totalFailures == before.totalFailures);
  ConfigurationObservation observation;
  CHECK(f.first.readConfiguration(observation).ok());
  CHECK(observation.high == direction && observation.low != direction);
  AlertStatus taken;
  CHECK(f.first.takeAlertEvents(taken).ok() && taken.lastResponse && taken.possibleLoss);
  CHECK(taken.pendingHigh == direction && taken.pendingLow != direction && taken.firstEvent);
  CHECK(!f.first.getAlertStatus().lastResponse && !f.first.getAlertStatus().possibleLoss);
  CHECK(f.second.getAlertStatus().lastResponse);
}

void separateHistory(Model model, bool direction) {
  Segment f{model};
  ConfigurationObservation config;
  f.low.words[1] |= 0xA000;
  CHECK(f.first.readConfiguration(config).ok() && f.first.getSettingsSnapshot().readyPending);
  const auto history = f.first.getAlertStatus();
  CHECK(history.pendingHigh && !history.pendingLow && history.firstEvent);
  f.bus.trace.clear();
  f.low.activeAlertHigh = direction;
  CHECK(f.scan().status.ok());
  f.trace({direction ? 0x91 : 0x90, -1});
  const auto after = f.first.getAlertStatus();
  CHECK(after.lastResponse && after.lastResponse->high() == direction);
  CHECK(after.pendingHigh && !after.pendingLow && after.firstEvent);
  CHECK(after.firstEvent->observedAtMs == history.firstEvent->observedAtMs);
  CHECK(after.lastConfigAtMs == history.lastConfigAtMs && after.readClearMask == history.readClearMask);
  CHECK(f.first.getSettingsSnapshot().readyPending && f.first.configTrust() == ConfigTrust::VERIFIED);
  CHECK(!f.second.getAlertStatus().possibleLoss && !f.second.getAlertStatus().lastResponse);
}

void routes(Model model) {
  Segment therm{model, AlertMode::THERM};
  therm.low.words[1] |= 0x8000;
  ConfigurationObservation config;
  CHECK(therm.first.readConfiguration(config).ok() && config.high);
  therm.bus.trace.clear();
  therm.low.activeAlertHigh = true;
  therm.high.activeAlertHigh = false;
  const auto stuck = therm.scan();
  CHECK(stuck.stop == AlertScanStop::REPEATED_ADDRESS && stuck.status.is(Err::WORK_LIMIT));
  CHECK(stuck.responseCount == 2 && stuck.callbackCount == 2 && stuck.lastTransferStatus->ok());
  therm.trace({0x91, 0x91});
  CHECK(therm.low.activeAlertHigh == true && therm.high.activeAlertHigh == false);
  CHECK(therm.replies[0].pinEffect == AlertPinEffect::THERM_HELD);
  CHECK(therm.first.getAlertStatus().thermHigh == true && !therm.second.getAlertStatus().lastResponse);

  for (auto mode : {AlertMode::THERM, AlertMode::ALERT}) {
    Segment ready{model, mode, PinFunction::DATA_READY};
    ready.low.words[1] |= 0x2000;
    CHECK(ready.first.readConfiguration(config).ok() && ready.first.getSettingsSnapshot().readyPending);
    ready.bus.trace.clear();
    ready.inject(0x90);
    CHECK(ready.scan().status.ok());
    ready.trace({0x90, -1});
    CHECK(ready.replies[0].listed && ready.replies[0].pinEffect == AlertPinEffect::UNSPECIFIED);
    CHECK(!ready.first.getSettingsSnapshot().readyPending);
    CHECK(ready.first.getAlertStatus().possibleLoss && !ready.first.getAlertStatus().pendingLow);
    // An ambiguous READY cannot qualify the first subsequent conversion.
    Sample sample;
    ready.low.words[1] |= 0x2000;
    CHECK(ready.first.tryReadFresh(sample).is(Err::MEASUREMENT_NOT_READY));
    ready.low.words[1] |= 0x2000;
    CHECK(ready.first.tryReadFresh(sample).ok() && sample.freshConversion);
  }
}

void rawEvidence(Model model) {
  Segment f{model};
  f.inject(0x93);  // Unlisted, but in the supported address range.
  f.inject(0x00);
  f.inject(0xFF);
  f.inject(0x18);
  const auto unknown = f.scan();
  CHECK(unknown.status.ok() && unknown.responseCount == 4);
  f.trace({0x93, 0x00, 0xFF, 0x18, -1});
  for (std::size_t i = 0; i < unknown.responseCount; ++i) {
    CHECK(f.replies[i].raw == f.bus.trace[i].rx.front());
    CHECK(!f.replies[i].listed && f.replies[i].pinEffect == AlertPinEffect::UNSPECIFIED);
  }
  CHECK(!f.first.getAlertStatus().possibleLoss && !f.second.getAlertStatus().possibleLoss);
  f.bus.trace.clear();
  f.inject(0x91);
  f.inject(0x96);
  f.inject(0x90);
  const auto repeat = f.scan();
  CHECK(repeat.stop == AlertScanStop::REPEATED_ADDRESS && repeat.responseCount == 3);
  f.trace({0x91, 0x96, 0x90});
  CHECK(f.replies[0].high() && !f.replies[2].high());
  CHECK(f.first.getAlertStatus().lastResponse->raw == 0x90);
  f.bus.trace.clear();
  f.inject(0xFF);
  f.inject(0xFE);
  const auto other = scanAlertResponses(f.transport, nullptr, 0, f.replies, 6);
  CHECK(other.stop == AlertScanStop::REPEATED_ADDRESS && other.responseCount == 2);
  CHECK(!f.replies[0].listed && f.replies[0].address() == 0x7F);
  f.trace({0xFF, 0xFE});

  Device alias;
  CHECK(alias.bind(f.binding).ok());
  f.participants[0] = &alias;
  f.low.words[1] |= 0x2000;
  ConfigurationObservation config;
  CHECK(f.first.readConfiguration(config).ok() && f.first.getSettingsSnapshot().readyPending);
  f.low.activeAlertHigh = false;
  CHECK(f.scan().status.ok());
  CHECK(f.replies[0].listed && f.replies[0].pinEffect == AlertPinEffect::UNSPECIFIED);
  CHECK(alias.getAlertStatus().lastResponse->raw == 0x90);
  CHECK(f.first.getAlertStatus().lastResponse->pinEffect == AlertPinEffect::UNSPECIFIED);
  CHECK(!f.first.getSettingsSnapshot().readyPending);
}

void uncertainAlias(Model model, std::size_t delivered) {
  Segment f{model};
  Device alias;
  CHECK(alias.bind(f.binding).ok());
  f.participants[0] = &alias;
  f.low.words[1] |= 0xA000;
  ConfigurationObservation config;
  CHECK(f.first.readConfiguration(config).ok() && f.first.getSettingsSnapshot().readyPending);
  const auto before = f.first.getAlertStatus();
  f.low.activeAlertHigh = false;
  f.bus.trace.clear();
  f.bus.script.push_back({Status::Error(Err::I2C_ERROR, "Uncertain responder"), delivered, true});
  CHECK(f.scan().stop == AlertScanStop::INDETERMINATE);
  f.trace({delivered ? 0x90 : -1});
  const auto after = f.first.getAlertStatus();
  CHECK(after.possibleLoss && alias.getAlertStatus().possibleLoss);
  CHECK(after.lastResponse.has_value() == (delivered != 0));
  CHECK(after.pendingHigh && !after.pendingLow && after.lastConfigAtMs == before.lastConfigAtMs);
  CHECK(after.readClearMask == before.readClearMask);
  CHECK(!f.first.getSettingsSnapshot().readyPending);
  Sample sample;
  f.low.words[1] |= 0x2000;
  CHECK(f.first.tryReadFresh(sample).is(Err::MEASUREMENT_NOT_READY));
  f.low.words[1] |= 0x2000;
  CHECK(f.first.tryReadFresh(sample).ok() && sample.freshConversion);
}

void failures(Model model) {
  Segment lost{model, AlertMode::ALERT, PinFunction::DATA_READY};
  lost.low.words[1] |= 0x2000;
  ConfigurationObservation ready;
  CHECK(lost.first.readConfiguration(ready).ok() && lost.first.getSettingsSnapshot().readyPending);
  lost.bus.trace.clear();
  lost.high.activeAlertHigh = true;
  lost.bus.script.push_back({Status::Error(Err::I2C_ERROR, "Unidentified failure"), 0, true});
  const auto ambiguous = lost.scan();
  CHECK(ambiguous.stop == AlertScanStop::INDETERMINATE && !ambiguous.responseCount);
  lost.trace({-1});
  CHECK(!lost.high.activeAlertHigh && lost.second.getAlertStatus().possibleLoss);
  CHECK(!lost.first.getSettingsSnapshot().readyPending && lost.first.getAlertStatus().possibleLoss);
  CHECK(!lost.first.getAlertStatus().lastResponse && !lost.second.getAlertStatus().lastResponse);

  for (auto code : {Err::I2C_NACK_ADDR, Err::I2C_NACK, Err::I2C_ERROR, Err::I2C_TIMEOUT,
                    Err::I2C_BUS, Err::I2C_NOT_STARTED, Err::IN_PROGRESS, Err::OK}) {
    for (std::size_t delivered : {0u, 1u, 2u}) {
      if ((code == Err::I2C_NACK_ADDR && delivered == 0) || (code == Err::OK && delivered == 1)) continue;
      Segment f{model};
      f.inject(0x91);
      TransferOutcome fault{};
      fault.alertByte = 0x96;
      fault.receivedBytes = delivered;
      if (code != Err::OK) fault.status = Status::Error(code, "Scripted receive failure", 13);
      f.bus.script.push_back(fault);
      const auto scan = f.scan();
      const auto expected = code == Err::OK ? Err::I2C_SHORT_TRANSFER :
          (code == Err::IN_PROGRESS || code == Err::I2C_NOT_STARTED) ? Err::I2C_ERROR : code;
      CHECK(scan.stop == AlertScanStop::INDETERMINATE && scan.status.is(expected));
      CHECK(scan.lastTransferStatus->is(expected) && scan.lastReceived == delivered);
      CHECK(scan.callbackCount == 2 && scan.responseCount == (delivered ? 2u : 1u));
      CHECK(f.first.getAlertStatus().lastResponse->raw == 0x91 && f.replies[0].transferOk);
      CHECK(f.second.getAlertStatus().possibleLoss && !f.second.getAlertStatus().pendingLow);
      f.trace({0x91, delivered ? 0x96 : -1});
      if (delivered) {
        CHECK(f.replies[1].raw == 0x96 && !f.replies[1].transferOk && f.replies[1].listed);
        CHECK(f.replies[1].pinEffect == AlertPinEffect::UNSPECIFIED);
        CHECK(f.second.getAlertStatus().lastResponse->raw == 0x96);
      } else {
        CHECK(!f.second.getAlertStatus().lastResponse);
      }
    }
  }
}

void bounds(Model model) {
  Segment f{model};
  f.advance = false;
  f.low.activeAlertHigh = false;
  f.high.activeAlertHigh = true;
  f.replies[1].raw = 0xCA;
  const auto cap = f.scan(1);
  CHECK(cap.stop == AlertScanStop::WORK_LIMIT && cap.status.is(Err::WORK_LIMIT));
  CHECK(cap.callbackCount == 1 && cap.responseCount == 1 && f.replies[1].raw == 0xCA);
  f.trace({0x90});
  CHECK(!f.low.activeAlertHigh && f.high.activeAlertHigh == true);
  CHECK(!f.second.getAlertStatus().lastResponse);
  f.advance = true;
  f.bus.trace.clear();
  f.transport.operationTimeoutMs = 1;
  const auto before = f.scan();
  CHECK(before.stop == AlertScanStop::DEADLINE && before.status.is(Err::OPERATION_TIMEOUT));
  CHECK(!before.callbackCount && !before.lastTransferStatus);
  f.trace({});
  f.transport.operationTimeoutMs = 2;
  const auto late = f.scan();
  CHECK(late.stop == AlertScanStop::DEADLINE && late.status.is(Err::OPERATION_TIMEOUT));
  CHECK(late.responseCount == 1 && late.lastTransferStatus->ok() && f.replies[0].transferOk);
  CHECK(f.second.getAlertStatus().lastResponse->raw == 0x97);
  f.trace({0x97});
  CHECK(f.bus.trace[0].timeoutMs == 1);
  f.bus.trace.clear();
  const auto lateEmpty = f.scan();
  CHECK(lateEmpty.stop == AlertScanStop::DEADLINE && lateEmpty.lastTransferStatus->is(Err::I2C_NACK_ADDR));
  f.trace({-1});
  f.bus.trace.clear();
  f.transport.operationTimeoutMs = 3;
  f.inject(0x92);
  const auto between = f.scan();
  CHECK(between.stop == AlertScanStop::DEADLINE && between.responseCount == 1);
  f.trace({0x92});
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117,
                     Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    admission(model);
    for (bool direction : {false, true}) {
      arbitration(model, direction);
      separateHistory(model, direction);
    }
    routes(model);
    rawEvidence(model);
    uncertainAlias(model, 0);
    uncertainAlias(model, 1);
    failures(model);
    bounds(model);
  }
}
