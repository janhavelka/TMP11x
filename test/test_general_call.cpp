#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>

namespace TMP11x::detail {

// Seed the two persisted commissioning vetoes independently of the job slot.
// Production sequences have separate literal traces in test_programming.cpp.
struct OperationTestAccess {
  static void interruptSession(TMP11x& device, bool powerCycle) {
    auto& session = device._session.emplace();
    session.original.identity = device._identity;
    session.awaitingReload = powerCycle;
    session.powerCycleRequired = powerCycle;
  }
  static bool selected(const TMP11x& device) { return device._live.tempSelected; }
};

}  // namespace TMP11x::detail

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Device = ::TMP11x::TMP11x;
using Bytes = std::vector<std::uint8_t>;

#define CHECK(condition)                                                    \
  do {                                                                      \
    if (!(condition)) {                                                     \
      std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition);   \
      std::exit(EXIT_FAILURE);                                              \
    }                                                                       \
  } while (false)

struct Segment {
  FakeTmp11xBus bus;
  FakeTmp11xDevice a, b;
  Device first, second, alias;
  Device* participants[3]{&first, &second, &alias};
  Device* aliases[2]{&first, &alias};
  Config binding, transport;
  std::uint32_t tick = 0, step = 1;

  explicit Segment(Model model) : a(model), b(model) {
    CHECK(bus.attach(0x49, a) && bus.attach(0x4B, b));
    bus.allowGeneralCall = bus.allowRetainedTemperature = true;
    binding.model = model;
    binding.i2cAddress = 0x49;
    binding.i2cWrite = FakeTmp11xBus::write;
    binding.i2cWriteRead = FakeTmp11xBus::writeRead;
    binding.i2cReceive = FakeTmp11xBus::receive;
    binding.i2cUser = transport.i2cUser = &bus;
    binding.timeUser = transport.timeUser = this;
    binding.nowMs = transport.nowMs = [](void* user) {
      auto& f = *static_cast<Segment*>(user);
      auto now = f.tick;
      f.tick += f.step;
      return now;
    };
    CHECK(!transport.i2cGeneralCall);
    transport.i2cGeneralCall = FakeTmp11xBus::generalCall;
    transport.operationTimeoutMs = 16;
    transport.i2cTimeoutMs = 25;
    a.words[15] = b.words[15] = model == Model::TMP116 || model == Model::TMP116N ? 0x1116 : 0xB117;
    a.generalCallImage.emplace();
    (*a.generalCallImage)[1] = 0xFE23;  // Shutdown after reload. Only 07FC persists.
    (*a.generalCallImage)[2] = 0xABCD;
    (*a.generalCallImage)[7] = 0x1234;
    CHECK(alias.bind(binding).ok());
    CHECK(first.begin(binding).ok());
    auto other = binding;
    other.i2cAddress = 0x4B;
    other.settings.alertMode = AlertMode::THERM;
    CHECK(second.begin(other).ok());
    a.words[0] = 0x0C80;
    a.words[1] |= 0x8000;
    b.words[1] |= 0xA000;
    ConfigurationObservation config;
    CHECK(first.readConfiguration(config).ok() && first.getAlertStatus().pendingHigh);
    CHECK(second.readConfiguration(config).ok() && second.getAlertStatus().thermHigh == true);
    CHECK(second.getSettingsSnapshot().readyPending);
    Sample sample;
    CHECK(first.readLatest(sample).ok() && detail::OperationTestAccess::selected(first));
    bus.trace.clear();
  }

  GeneralCallResult reset() { return generalCallReset(transport, participants, 3); }

  void blocked(Err code) {
    const auto before = bus.trace.size();
    const auto result = reset();
    CHECK(result.status.is(code) && !result.transferStatus && !result.attempted() && !result.aggregateAck());
    CHECK(before == bus.trace.size());
  }
};

void refusal(Model model) {
  Segment f{model};
  CHECK(generalCallReset(f.binding, f.participants, 3).status.is(Err::UNSUPPORTED));
  CHECK(generalCallReset(f.transport, nullptr, 1).status.is(Err::INVALID_PARAM));
  CHECK(generalCallReset(f.transport, f.participants, 0).status.is(Err::INVALID_PARAM));
  f.participants[2] = nullptr;
  f.blocked(Err::INVALID_PARAM);
  CHECK(f.alias.unbind().ok());
  f.participants[2] = &f.alias;
  f.blocked(Err::NOT_BOUND);
  CHECK(f.alias.bind(f.binding).ok());
  auto invalid = f.transport;
  invalid.nowMs = nullptr;
  CHECK(generalCallReset(invalid, f.participants, 3).status.is(Err::CLOCK_REQUIRED));
  invalid = f.transport;
  invalid.i2cTimeoutMs = 0;
  CHECK(generalCallReset(invalid, f.participants, 3).status.is(Err::INVALID_CONFIG));
  f.transport.operationTimeoutMs = 1;
  f.blocked(Err::OPERATION_TIMEOUT);
  f.transport.operationTimeoutMs = 16;

  OperationToken token;
  OperationResult result;
  CHECK(f.alias.startInitialize(0, 100, token).inProgress());
  f.blocked(Err::BUSY);
  CHECK(verifyGeneralCallIdle(f.aliases, 2).is(Err::BUSY));
  CHECK(f.alias.cancel().is(Err::CANCELLED));
  f.blocked(Err::BUSY);
  CHECK(verifyGeneralCallIdle(f.aliases, 2).is(Err::BUSY));
  CHECK(f.alias.takeResult(token, result).ok() && result.status.is(Err::CANCELLED));
  CHECK(verifyGeneralCallIdle(f.participants, 3).is(Err::INVALID_PARAM));
  CHECK(f.bus.trace.empty());

  f.bus.script.push_back({Status::Error(Err::I2C_NOT_STARTED, "Route refused")});
  const auto refused = f.reset();
  CHECK(refused.status.is(Err::I2C_NOT_STARTED) && refused.transferStatus && !refused.attempted());
  CHECK(!refused.aggregateAck() && f.bus.trace.size() == 1 && f.a.words[0] == 0x0C80);
  CHECK(f.first.isInitialized() && f.first.configTrust() == ConfigTrust::VERIFIED);
  CHECK(f.first.getAlertStatus().pendingHigh && !f.first.getAlertStatus().possibleLoss);
  CHECK(f.second.getSettingsSnapshot().readyPending && f.second.getAlertStatus().thermHigh == true);
  Sample sample;
  CHECK(f.first.readRetainedTemperature(sample).ok() && sample.raw == 0x0C80);
}

void attempted(Model model, Status outcome, bool late = false) {
  Segment f{model};
  const auto otherImage = f.b.words;
  const auto previous = f.first.getSettingsSnapshot();
  const auto health = f.first.healthSnapshot();
  if (late) f.transport.operationTimeoutMs = 2;
  f.bus.script.push_back({outcome});
  const auto result = f.reset();
  CHECK(result.attempted() && result.aggregateAck() == outcome.ok());
  const auto normalized = outcome.is(Err::INVALID_PARAM) ? Err::I2C_ERROR : outcome.code;
  CHECK(result.transferStatus->is(normalized) && result.status.is(late ? Err::OPERATION_TIMEOUT : normalized));
  CHECK(f.bus.trace.size() == 1);
  const auto& frame = f.bus.trace.front();
  CHECK(!frame.combinedRead && frame.address == 0 && frame.tx == Bytes{0x06});
  CHECK(frame.txLen == 1 && frame.rxLen == 0 && frame.rx.empty() && frame.result.is(outcome.code));
  CHECK(frame.timeoutMs == (late ? 1u : 15u));
  CHECK(f.a.words[0] == 0x8000 && f.a.words[1] == 0x0620 && f.a.words[2] == 0xABCD);
  CHECK(f.a.words[4] == 0 && f.a.words[7] == 0x1234 && f.a.selectedPointer == 0);
  CHECK(f.b.words == otherImage);  // Same segment, missed the command.
  for (auto* device : f.participants) {
    const auto state = device->getSettingsSnapshot();
    CHECK(!device->isInitialized() && !state.startupReady && !state.config && !state.readyPending);
    CHECK(state.trust == ConfigTrust::UNKNOWN && !detail::OperationTestAccess::selected(*device));
    CHECK(!device->getAlertStatus().thermHigh && device->getAlertStatus().possibleLoss);
    Sample sample;
    CHECK(device->readRetainedTemperature(sample).is(Err::NOT_INITIALIZED));
  }
  CHECK(f.first.healthSnapshot().totalSuccess == health.totalSuccess);
  CHECK(f.first.healthSnapshot().totalFailures == health.totalFailures);
  CHECK(f.first.getAlertStatus().pendingHigh && f.first.getAlertStatus().mixedOrUnknown);
  CHECK(f.first.getSettingsSnapshot().verifiedAtMs == previous.verifiedAtMs);
  CHECK(f.first.desiredSettings().mode == Mode::CONTINUOUS);
  Sample sample;
  CHECK(f.first.getLastSample(sample).ok() && sample.raw == 0x0C80 && f.bus.trace.size() == 1);

  // BUSY clear is insufficient even if the device missed the broadcast.
  for (auto* device : {&f.first, &f.second}) {
    f.step = 0;
    RegisterObservation guard;
    CHECK(device->readRegister(4, guard).ok() && guard.raw == 0);
    CHECK(!device->getSettingsSnapshot().startupReady);
    f.bus.trace.clear();
    OperationToken token;
    CHECK(device->startRecover(0, 300, token).inProgress());
    CHECK(device->poll(0, 4).inProgress() && f.bus.trace.size() == 1);
    CHECK(f.bus.trace.front().tx == Bytes{0x0F});
    f.tick += 3;
    CHECK(device->poll(0, 4).inProgress() && f.bus.trace.size() == 1);
    ++f.tick;
    CHECK(device->poll(0, 1).inProgress() && f.bus.trace.size() == 2);
    CHECK(f.bus.trace.back().tx == Bytes{4} && f.bus.trace.back().rx == Bytes({0, 0}));
    CHECK(device->getSettingsSnapshot().startupReady);
    CHECK(device->cancel().is(Err::CANCELLED));
    OperationResult cancelled;
    CHECK(device->takeResult(token, cancelled).ok());
    f.step = 1;
    CHECK(device->recover().ok() && device->configTrust() == ConfigTrust::VERIFIED);
  }
}

void foreignUnlock(Model model) {
  Segment f{model};
  RegisterObservation word;
  f.a.words[4] = 0xC000;
  CHECK(f.alias.readRegister(4, word).ok() && word.raw == 0xC000);
  CHECK(f.bus.trace.front().tx == Bytes{4} && f.bus.trace.front().rx == Bytes({0xC0, 0}));
  f.blocked(Err::EEPROM_UNSAFE);
  f.a.words[4] = 0;
  CHECK(f.alias.readRegister(4, word).ok() && word.raw == 0);
  f.blocked(Err::EEPROM_UNSAFE);
  CHECK(f.alias.invalidateDeviceState().ok() && f.alias.end().ok() && f.alias.unbind().ok());
  auto other = f.binding;
  other.i2cAddress = 0x4B;
  CHECK(f.alias.bind(other).ok());
  CHECK(verifyGeneralCallIdle(&f.participants[1], 2).ok());
  f.blocked(Err::EEPROM_UNSAFE);  // Wrong physical target.
  CHECK(f.alias.bind(f.binding).ok());
  f.blocked(Err::EEPROM_UNSAFE);

  f.bus.trace.clear();
  auto limited = f.binding;
  limited.operationTimeoutMs = 8;
  CHECK(f.first.bind(limited).ok());
  CHECK(verifyGeneralCallIdle(f.aliases, 2).is(Err::OPERATION_TIMEOUT) && f.bus.trace.empty());
  limited.operationTimeoutMs = 9;
  CHECK(f.first.bind(limited).ok());
  CHECK(verifyGeneralCallIdle(f.aliases, 2).is(Err::OPERATION_TIMEOUT));
  CHECK(f.bus.trace.size() == 1 && f.bus.trace.back().timeoutMs == 1);
  f.blocked(Err::EEPROM_UNSAFE);
  limited.operationTimeoutMs = 20;
  limited.clockResolutionMs = 2;
  CHECK(f.first.bind(limited).ok());
  f.step = 2;
  f.a.words[4] = 0x4000;
  CHECK(verifyGeneralCallIdle(f.aliases, 2).is(Err::MEASUREMENT_NOT_READY));
  f.blocked(Err::EEPROM_UNSAFE);
  f.a.words[4] = 0;
  f.bus.script.push_back({Status::Ok(), 1});
  CHECK(verifyGeneralCallIdle(f.aliases, 2).is(Err::I2C_SHORT_TRANSFER));
  f.blocked(Err::EEPROM_UNSAFE);
  f.a.words[4] = 0x8000;
  f.tick = 0xFFFFFFFC;
  const auto success = f.first.healthSnapshot().totalSuccess;
  CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
  CHECK(f.tick == 10 && f.bus.trace.size() == 4);  // 10 ms rounded wait across wrap, then completion.
  const auto& read = f.bus.trace.back();
  CHECK(read.address == 0x49 && read.tx == Bytes{4} && read.rx == Bytes({0x80, 0}));
  CHECK(read.timeoutMs == 10 && f.first.healthSnapshot().totalSuccess == success + 1);
  CHECK(f.alias.healthSnapshot().totalSuccess == 0);
  CHECK(f.first.getSettingsSnapshot().eepromUnsafe && f.alias.getSettingsSnapshot().eepromUnsafe);
  CHECK(f.first.recover().is(Err::EEPROM_UNSAFE));
  CHECK(f.alias.readRegister(4, word).ok());  // Another foreign unlock observation.
  f.blocked(Err::EEPROM_UNSAFE);
  CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
  CHECK(f.alias.invalidateDeviceState().ok());
  f.blocked(Err::EEPROM_UNSAFE);
  CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
  CHECK(f.alias.unbind().ok() && f.alias.bind(f.binding).ok());
  f.blocked(Err::EEPROM_UNSAFE);
  CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
  f.transport.i2cTimeoutMs = 5;
  CHECK(f.reset().aggregateAck() && f.bus.trace.back().timeoutMs == 5);
  f.blocked(Err::EEPROM_UNSAFE);  // Reload and lock remain unproven.
  CHECK(f.a.words[4] == 0 && f.first.recover().is(Err::EEPROM_UNSAFE));
  CHECK(f.first.invalidateDeviceState().ok() && f.alias.invalidateDeviceState().ok());
  f.step = 1;
  CHECK(f.first.bind(f.binding).ok() && f.first.recover().ok());
  CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
  CHECK(f.reset().aggregateAck());
}

void lostIdleProof(Model model) {
  for (const auto idle : {0x0000, 0x8000}) {
    Segment f{model};
    RegisterObservation word;
    f.a.words[4] = 0xC000;
    CHECK(f.alias.readRegister(4, word).ok() && word.raw == 0xC000);
    f.a.words[4] = idle;
    CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
    CHECK(f.bus.trace.back().rx == Bytes({static_cast<std::uint8_t>(idle >> 8), 0}));
    f.a.words[4] = 0;  // Ownership interrupted and the owner reports a power cycle.
    for (auto* alias : f.aliases) CHECK(alias->invalidateDeviceState().ok());
    f.bus.trace.clear();
    f.blocked(Err::EEPROM_UNSAFE);
    CHECK(f.first.readRegister(4, word).ok() && word.raw == 0);
    f.blocked(Err::EEPROM_UNSAFE);
    CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
    CHECK(f.reset().aggregateAck());
    CHECK(f.bus.trace.size() == 3 && f.bus.trace.back().tx == Bytes{6});
  }
}

void twoTargets(Model model) {
  Segment f{model};
  RegisterObservation word;
  f.a.words[4] = f.b.words[4] = 0x8000;
  CHECK(f.alias.readRegister(4, word).ok());
  auto other = f.binding;
  other.i2cAddress = 0x4B;
  CHECK(f.alias.bind(other).ok() && f.alias.readRegister(4, word).ok());
  CHECK(verifyGeneralCallIdle(&f.participants[1], 2).ok());
  f.blocked(Err::EEPROM_UNSAFE);
  CHECK(f.alias.bind(f.binding).ok());
  CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
  f.b.words[1] |= 0x1000;
  CHECK(f.second.readRegister(1, word).ok());
  f.blocked(Err::EEPROM_UNSAFE);
  f.b.words[1] &= 0xEFFF;
  CHECK(verifyGeneralCallIdle(&f.participants[1], 1).ok());
  CHECK(f.reset().aggregateAck());
  CHECK(f.a.words[4] == 0 && f.b.words[4] == 0x8000);
  CHECK(f.second.getSettingsSnapshot().eepromUnsafe);
}

void pendingAddressedReset(Model model) {
  Segment f{model};
  if (model == Model::TMP116 || model == Model::TMP116N) {
    CHECK(f.alias.resetUnverified().is(Err::UNSUPPORTED));
    CHECK(f.bus.trace.empty() && f.reset().aggregateAck());
    return;
  }
  CHECK(f.alias.resetUnverified().ok());
  f.step = 0;
  CHECK(f.reset().aggregateAck());
  f.bus.trace.clear();
  OperationToken token;
  CHECK(f.alias.startRecover(0, 100, token).inProgress());
  CHECK(f.alias.poll(0, 1).inProgress() && f.bus.trace.empty());
  ++f.tick;
  CHECK(f.alias.poll(0, 1).inProgress() && f.bus.trace.empty());
  ++f.tick;
  CHECK(f.alias.poll(0, 1).inProgress() && f.bus.trace.size() == 1);
  CHECK(f.bus.trace.back().tx == Bytes{15});
  OperationResult result;
  CHECK(f.alias.cancel().is(Err::CANCELLED) && f.alias.takeResult(token, result).ok());
}

void interruptedSession(Model model, bool powerCycle) {
  Segment f{model};
  CHECK(f.alias.probe().ok());  // The seeded session retains the target ID across teardown.
  f.bus.trace.clear();
  OperationToken token;
  OperationResult result;
  CHECK(f.alias.startInitialize(0, 100, token).inProgress());
  detail::OperationTestAccess::interruptSession(f.alias, powerCycle);
  CHECK(f.alias.cancel().is(Err::CANCELLED) && f.alias.takeResult(token, result).ok());
  f.blocked(Err::EEPROM_UNSAFE);
  CHECK(f.alias.end().ok() && f.alias.unbind().ok() && f.alias.bind(f.binding).ok());
  CHECK(f.alias.invalidateDeviceState().ok());
  CHECK(verifyGeneralCallIdle(f.aliases, 2).ok());
  CHECK(f.bus.trace.size() == 1 && f.bus.trace.back().rx == Bytes({0, 0}));
  CHECK(!detail::OperationTestAccess::selected(f.first));
  f.blocked(Err::EEPROM_UNSAFE);
}

}  // namespace

int main() {
  for (const auto model : {Model::TMP116, Model::TMP116N, Model::TMP117,
                           Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    refusal(model);
    attempted(model, Status::Ok());
    attempted(model, Status::Error(Err::I2C_NACK, "Aggregate NACK"));
    attempted(model, Status::Error(Err::I2C_BUS, "Bus fault"));
    attempted(model, Status::Error(Err::INVALID_PARAM, "Malformed callback"));
    attempted(model, Status::Ok(), true);
    foreignUnlock(model);
    lostIdleProof(model);
    twoTargets(model);
    pendingAddressedReset(model);
    interruptedSession(model, false);
    interruptedSession(model, true);
  }
}
