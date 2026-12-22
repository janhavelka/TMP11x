// Standalone C++17 client of the installed API. No source-tree fixture or board.
#include <TMP11x/CommandTable.h>
#include <TMP11x/TMP11x.h>
#include <TMP11x/Temperature.h>
#include <TMP11x/Timing.h>
#include <TMP11x/Version.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>

namespace {
using namespace TMP11x;
using Device = ::TMP11x::TMP11x;

// Keep checks and the calls they guard active in a Release consumer.
void check(bool ok, const char* expression, int line) {
  if (!ok) {
    std::fprintf(stderr, "public_routes.cpp:%d failed %s\n", line, expression);
    std::exit(EXIT_FAILURE);
  }
}
#define CHECK(expression) check((expression), #expression, __LINE__)

// A read-only script with a witnessed boot, existing 25 C reading and a
// distinct word at 07. The owner injects one further conversion below.
struct Bus {
  std::uint16_t words[16]{3200, 0x0220, 0x6000, 0x8000, 0, 5, 6, 0xff80, 8};
  std::uint32_t now{};
  std::uint8_t pointer{};
  unsigned reads{};
  unsigned forbidden{};

  Status deliver(std::uint8_t* rx) {
    ++reads;
    const auto raw = words[pointer];
    rx[0] = static_cast<std::uint8_t>(raw >> 8);
    rx[1] = static_cast<std::uint8_t>(raw);
    if (pointer == command::config) words[1] &= 0x1fff;  // Alert mode.
    if (pointer == command::temperature) words[1] &= 0xdfff;
    return Status::Ok();
  }

  static Status read(std::uint8_t address, const std::uint8_t* tx, std::size_t n,
                     std::uint8_t* rx, std::size_t length, std::uint32_t timeout, void* context) {
    auto& bus = *static_cast<Bus*>(context);
    CHECK(address == 0x48 && timeout && n == 1 && length == 2 && (*tx <= 8 || *tx == 15));
    bus.pointer = *tx;
    return bus.deliver(rx);
  }

  static Status receive(std::uint8_t address, std::uint8_t* rx, std::size_t length,
                        std::size_t& received, std::uint32_t timeout, void* context) {
    auto& bus = *static_cast<Bus*>(context);
    CHECK(address == 0x48 && timeout && length == 2 && bus.pointer == command::temperature);
    received = 2;
    return bus.deliver(rx);
  }

  static Status deny(std::uint8_t, const std::uint8_t*, std::size_t, std::uint32_t, void* context) {
    ++static_cast<Bus*>(context)->forbidden;
    return Status::Error(Err::I2C_NOT_STARTED, "No writes authorized");
  }
};

void helpers(const Config& cfg, bool is116) {
  const auto& s = cfg.settings;
  CHECK(isValidModel(cfg.model) && isValidAddress(cfg.i2cAddress));
  CHECK(isValidMode(s.mode) && isValidCycle(s.cycle) && isValidAveraging(s.averaging));
  CHECK(isValidAlertMode(s.alertMode) && isValidPolarity(s.polarity) && isValidPinFunction(s.pinFunction));
  Capabilities caps;
  CHECK(getCapabilities(cfg.model, caps).ok() && caps.hasEepromProgramming);
  CHECK(caps.hasOffset == !is116 && caps.hasAddressedReset == !is116);
  CHECK(caps.eepromWordCount == (is116 ? 4 : 3));
  CHECK(command::configReserved(caps.hasAddressedReset) == (is116 ? 3 : 1));
  CHECK(command::accessFor(cfg.model, 7) ==
        (is116 ? command::Access::PROTECTED_WORD : command::Access::GUARDED_OFFSET));
  std::uint16_t raw{};
  CHECK(validateSettings(cfg.model, s).ok() && encodeConfiguration(cfg.model, s, raw).ok());
  CHECK(raw == 0x0220 && decodeConfiguration(raw).rawMode() == 0);
  CHECK(compareExpectedRegister(cfg.model, s, command::config, raw).ok());
  ConversionTiming timing;
  CHECK(getConversionTiming(cfg.model, s.cycle, s.averaging, timing).ok());
  CHECK(timing.conversionsPerResult == 8 && timing.nominalPeriodUs == 1000000);
  CHECK(temperature::encodeCelsius(-1.0, raw).ok() && raw == 0xff80);
  CHECK(temperature::toCelsius(temperature::decodeCounts(raw)) == -1.0);
  CHECK(temperature::celsiusToFahrenheit(25) == 77 && temperature::fahrenheitToCelsius(77) == 25);
}

void beforeAdoption(Device& d, const Config& cfg, bool is116) {
  CHECK(d.bind(cfg).ok() && d.isBound() && !d.isInitialized());
  CHECK(d.configure(cfg).is(Err::NOT_INITIALIZED));
  CHECK(d.setMode(Mode::SHUTDOWN).is(Err::NOT_INITIALIZED));
  CHECK(d.setCycle(Cycle::CODE_0).is(Err::NOT_INITIALIZED));
  CHECK(d.setAveraging(Averaging::SAMPLES_1).is(Err::NOT_INITIALIZED));
  CHECK(d.setLimits({0, 128}).is(Err::NOT_INITIALIZED));
  CHECK(d.setAlert(AlertMode::THERM, Polarity::ACTIVE_HIGH, PinFunction::THRESHOLD).is(Err::NOT_INITIALIZED));
  const auto refusal = is116 ? Err::UNSUPPORTED : Err::NOT_INITIALIZED;
  CHECK(d.setTemperatureOffset(0.5).is(refusal) && d.reset().is(refusal));

  OperationToken token;
  CHECK(d.startInitialize(0, 100, token).inProgress());
  CHECK(d.begin(cfg).is(Err::BUSY) && d.begin().is(Err::BUSY) && d.recover().is(Err::BUSY));
  CHECK(d.startRecover(0, 100, token).is(Err::BUSY));
  CHECK(d.startConfigure(cfg, 0, 100, token).is(Err::BUSY));
  CHECK(d.startAdopt(cfg.settings, 0, 100, token).is(Err::BUSY));
  CHECK(d.startAdopt(cfg.settings, ReloadEvidence::SAME_TARGET_UNCHANGED, 0, 100, token).is(Err::BUSY));
  OperationResult result;
  CHECK(d.cancel().is(Err::CANCELLED) && d.takeResult(token, result).ok());
  CHECK(!result.writePossible && result.callbackCount == 0);
}

void observeAndAdopt(Device& d, const Config& cfg, bool is116) {
  IdentityInfo id;
  CHECK(d.probe().ok() && d.readIdentity(id).ok() && id.compatible && d.identityInfo().model == cfg.model);
  RegisterObservation word;
  CHECK(d.readRegister(7, word).ok() && std::string_view{word.name()} == (is116 ? "EEPROM3" : "OFFSET"));
  CHECK(is116 ? !word.signedCounts() : word.signedCounts() == -128);
  RegisterSnapshot snapshot;
  CHECK(d.readRegisterSnapshot(snapshot).ok() && snapshot.wordCount == 10);
  EepromSnapshot shadows;
  CHECK(d.readEepromSnapshot(shadows).ok() && shadows.wordCount == (is116 ? 4 : 3));
  CHECK(shadows.lock && !shadows.lock->unlocked() && !shadows.lock->busy());
  std::uint16_t raw{};
  CHECK(d.readEepromWord(3, raw).ok() && raw == (is116 ? 0xff80 : 8));

  constexpr auto reload = ReloadEvidence::SAME_TARGET_UNCHANGED;
  constexpr auto high = static_cast<std::uint8_t>(SettingsField::HIGH_LIMIT);
  std::uint8_t match{};
  CHECK(d.readPowerOnImage(reload, snapshot).ok() && snapshot.wordCount == 9);
  CHECK(d.comparePowerOnDefaults(cfg.settings, high, match).ok() && match == high);
  AdoptionEvidence evidence;
  CHECK(d.adopt(cfg.settings, evidence, reload).ok() && evidence.liveMatch && evidence.comparedDefaultsMatch);
  CHECK(d.adopt(cfg.settings).is(Err::INVALID_CONFIG));
  CHECK(d.isOnline() && d.healthSnapshot().initialized && d.configTrust() == ConfigTrust::VERIFIED);
  CHECK(d.desiredSettings().mode == Mode::CONTINUOUS && d.verifyConfiguration().ok());
  CHECK(d.getSettingsSnapshot().verificationReads == (is116 ? 0x07 : 0x0f));  // SettingsField mask
  ConfigurationObservation config;
  Limits limits;
  std::int16_t offset{};
  CHECK(d.readConfiguration(config).ok() && config.raw == 0x0220);
  CHECK(d.readLimits(limits).ok() && limits.highCounts == 24576 && limits.lowCounts == -32768);
  CHECK(d.readTemperatureOffset(offset).is(is116 ? Err::UNSUPPORTED : Err::OK));
  CHECK(is116 || offset == -128);
  bool level{};
  const auto gpio = d.readAlertPinLevel(level);
  CHECK(gpio.is(Err::UNSUPPORTED) && gpio.detail == -1);
  ResetEvidence reset;
  const auto refusal = is116 ? Err::UNSUPPORTED : Err::INVALID_CONFIG;
  CHECK(d.resetUnverified().is(refusal) && d.resetUnverified(reset).is(refusal) && !reset.commandWord);
}

void sample(Device& d, Bus& bus) {
  OperationToken token;
  CHECK(d.startRead(ReadKind::CONTINUOUS_FRESH, bus.now, 2000, token).inProgress());
  CHECK(d.operationActive() && d.poll(bus.now, 1).inProgress());
  const auto wait = d.getOperationSnapshot();
  CHECK(wait.token == token && token != OperationToken{} && wait.nextPollAtMs);
  CHECK(d.cancel().is(Err::CANCELLED) && d.resultPending());
  OperationResult result;
  CHECK(d.takeResult(token, result).ok() && result.status.is(Err::CANCELLED));
  CHECK(result.targetAttemptCount() == 1 && !result.sample && !result.writePossible);

  Sample value;
  double celsius{};
  CHECK(d.readLatest(value).ok() && !value.freshConversion && value.counts == 3200);
  CHECK(d.readTemperature(celsius).ok() && celsius == 25);
  CHECK(d.readRetainedTemperature(value).ok() && !value.freshConversion && value.counts == 3200);
  d.invalidateRetainedPointer();
  CHECK(d.readRetainedTemperature(value).is(Err::MEASUREMENT_NOT_READY));
  CHECK(d.tryReadFresh(value).is(Err::MEASUREMENT_NOT_READY));
  bus.now += 1001;
  bus.words[0] = 3328;
  bus.words[1] |= command::dataReady;
  CHECK(d.readFreshBlocking(value, 2000).ok() && value.freshConversion && value.celsius == 26);
  std::uint32_t age{};
  CHECK(d.getLastSample(value).ok() && value.freshConversion && value.timestampValid);
  const auto now = bus.now;
  CHECK(d.getLastSampleAgeMs(age).ok() && age == now - value.observedAtMs);
  TriggerResult trigger;
  CHECK(d.triggerOneShot(trigger).is(Err::INVALID_CONFIG) && !trigger.acknowledged);
  CHECK(d.readOneShotBlocking(value, 100).is(Err::INVALID_CONFIG));
  CHECK(d.invalidateDeviceState().ok() && d.getAlertStatus().possibleLoss);
  AlertStatus alerts;
  CHECK(d.takeAlertEvents(alerts).ok() && alerts.possibleLoss && !d.getAlertStatus().possibleLoss);
}

void protectedRoutes(Device& d, const Config& cfg) {
  ScratchResult scratch;
  CHECK(d.writeEepromScratch(1, 0x1234, TraceabilityLoss::REFUSE, scratch).is(Err::INVALID_PARAM));
  CHECK(!scratch.attempted());
  ProgramRequest request;
  request.data[0] = 0x1234;  // Default consent must refuse even with a session callback.
  OperationToken token;
  OperationResult result;
  CHECK(d.startProgram(request, 0, 100, token).is(Err::INVALID_PARAM));
  CHECK(d.programPowerOnDefaults(request, result).is(Err::INVALID_PARAM));
  CHECK(d.programPowerOnDefaults(cfg.settings, static_cast<std::uint8_t>(SettingsField::CONFIG), result)
            .is(Err::UNSUPPORTED));  // Continuous startup cannot be programmed.
  CHECK(!result.writePossible && !result.program && result.targetAttemptCount() == 0);

  // Missing history vetoes both segment commands even with callbacks installed.
  Device* participants[]{&d};
  ProgramVerification verification;
  CHECK(d.restoreProgrammingSession(ProgramHistory::UNKNOWN, {}).is(Err::EEPROM_UNSAFE));
  CHECK(d.verifyProgrammingIdle(participants, 1).is(Err::EEPROM_UNSAFE));
  CHECK(d.verifyProgrammingReload(ProgramReload::UNKNOWN, verification).is(Err::EEPROM_UNSAFE));
  const auto reset = generalCallReset(cfg, participants, 1);
  CHECK(reset.status.is(Err::EEPROM_UNSAFE) && !reset.attempted() && !reset.aggregateAck());
  AlertResponse reply{0x91};
  const auto scan = scanAlertResponses(cfg, participants, 1, &reply, 1);
  CHECK(scan.status.is(Err::EEPROM_UNSAFE) && scan.stop == AlertScanStop::REFUSED && !scan.callbackCount);
  CHECK(reply.address() == 0x48 && reply.high());
}

void exercise(Model model) {
  const bool is116 = model == Model::TMP116 || model == Model::TMP116N;
  Bus bus;
  bus.words[15] = is116 ? 0x1116 : 0x0117;
  Config cfg;
  cfg.model = model;
  cfg.i2cAddress = 0x48;
  cfg.i2cUser = cfg.timeUser = &bus;
  cfg.nowMs = [](void* p) { return static_cast<Bus*>(p)->now++; };
  cfg.i2cWriteRead = Bus::read;
  cfg.i2cWrite = cfg.i2cSessionWrite = cfg.i2cScratchWrite = cfg.i2cGeneralCall = Bus::deny;
  cfg.i2cReceive = Bus::receive;
  cfg.readAlertPin = [](bool&, void*) { return Status::Error(Err::UNSUPPORTED, "No GPIO", -1); };
  Device device;
  helpers(cfg, is116);
  beforeAdoption(device, cfg, is116);
  CHECK(bus.reads == 0);
  observeAndAdopt(device, cfg, is116);
  sample(device, bus);
  Device* aliases[]{&device};
  CHECK(verifyGeneralCallIdle(aliases, 1).ok());
  const auto reads = bus.reads;
  protectedRoutes(device, cfg);
  CHECK(device.end().ok() && device.unbind().ok() && !device.isBound());
  CHECK(bus.reads == reads && bus.forbidden == 0);
}
}  // namespace

int main() {
  const auto* version = ::TMP11x::version();
  CHECK(version && std::string_view{version} == ::TMP11x::VERSION);
  CHECK(std::string_view{::TMP11x::errorName(::TMP11x::Err::EEPROM_UNSAFE)} == "EEPROM_UNSAFE");
  using ::TMP11x::Model;
  for (const auto model : {Model::TMP116, Model::TMP116N, Model::TMP117,
                           Model::TMP117M, Model::TMP117N, Model::TMP119}) exercise(model);
  std::puts("public routes OK");
}
