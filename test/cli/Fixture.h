#pragma once

#include "Tmp11xCli.h"
#include "../support/FakeTmp11xDevice.h"

#include <cstdint>
#include <cstdlib>
#include <chrono>

namespace cli_test {

#if TMP11X_CLI_DIRECT_PROGRAM
// Copyable nonvolatile medium, independent of the test controller and sensor.
struct ProgramMedium {
  static constexpr std::string_view unit = "native-unit.1";
  tmp11x_cli::ProgramBytes bytes{};
  std::uint64_t generation{};
  std::size_t length{bytes.size()};
  enum class Fault { NONE, REFUSE, TORN, LOST_ACK };
  Fault fault{};
  unsigned attempts{};

  tmp11x_cli::ProgramStorage storage() {
    return {unit, this,
      [](void* context, tmp11x_cli::ProgramBytes& out, std::uint64_t& latest) {
        const auto& medium = *static_cast<ProgramMedium*>(context);
        out = medium.bytes;
        latest = medium.generation;
        return medium.length;
      },
      [](void* context, std::uint64_t previous, const tmp11x_cli::ProgramBytes& next) {
        auto& medium = *static_cast<ProgramMedium*>(context);
        ++medium.attempts;
        if (previous != medium.generation || medium.fault == Fault::REFUSE) return false;
        ++medium.generation;
        if (medium.fault == Fault::TORN) {
          medium.bytes[12] ^= 1;
          return true;  // A readback must catch an incorrect success report.
        }
        medium.bytes = next;
        return medium.fault != Fault::LOST_ACK;
      }};
  }
};
#endif

// The host application owns the emulated bus and clock just as the firmware
// owns its adapter. Counters survive trace clearing and include failed calls.
struct Fixture {
  explicit Fixture(TMP11x::Model model = TMP11x::Model::TMP117, bool live = false,
                   std::uint8_t address = 0x48)
      : chip(model), liveClock(live) {
    chip.words[0] = 0xff80;  // A synthetic -1 C sample.
    chip.words[1] = 0xe000;  // HIGH, LOW and READY in alert mode.
    chip.words[5] = 0x1111;
    chip.words[6] = 0x2222;
    chip.words[7] = 0x3333;
    chip.words[8] = 0x4444;
    chip.words[15] = model == TMP11x::Model::TMP116 || model == TMP11x::Model::TMP116N
        ? 0x1116 : 0x0117;
    config.model = model;
#if TMP11X_CLI_DIRECT_PROGRAM
    // This constructor created the new, locked fake. Restart tests keep the
    // medium across owners instead of re-enrolling an existing target.
    medium.bytes = tmp11x_cli::ProgramJournal::initial(ProgramMedium::unit, model);
    medium.generation = 1;
#endif
    config.i2cAddress = address;
    config.i2cUser = this;
    config.i2cWrite = write;
    config.i2cWriteRead = read;
    config.timeUser = this;
    config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      auto now = f.tick;
      if (f.liveClock) {
        const auto elapsed = std::chrono::steady_clock::now() - f.boot;
        now += static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
      } else if (f.advanceClock && !f.traceReadUs) {
        now = ++f.tick;
        ++f.advanced;
      }
#if TMP11X_CLI_PROGRAM
      f.chip.advanceMs(now - f.programTick);
      f.programTick = now;
#endif
      if (!f.liveClock) f.stimulate();
      return now;
    };
    if (!bus.attach(address, chip) || !device.bind(config).ok()) std::abort();
  }

  void enableRetainedTemperature() {
    config.i2cReceive = receive;
    config.receiveScope = TMP11x::ReceiveScope::RETAINED_TEMP_ONLY;
    bus.allowRetainedTemperature = true;
    if (!device.bind(config).ok()) std::abort();
  }

#if TMP11X_CLI_SEGMENT || TMP11X_CLI_PROGRAM_RESET
  void enableReset(TMP11x::Config& transport) {
    bus.allowGeneralCall = true;
    transport.i2cGeneralCall = [](std::uint8_t addr, const std::uint8_t* tx, std::size_t length,
                                  std::uint32_t timeout, void* user) {
      auto& f = *static_cast<Fixture*>(user);
      const auto status = TMP11x::test::FakeTmp11xBus::generalCall(addr, tx, length, timeout, &f.bus);
      if (!status.is(TMP11x::Err::I2C_NOT_STARTED)) f.increment(f.counts.generalCalls);
#if TMP11X_CLI_PROGRAM_RESET
      if (status.ok() && f.armRestoration) {
        f.chip.armSession(f.programMask);
        f.armRestoration = false;
        f.shutdownArmed = true;
      }
#endif
      return status;
    };
  }
#endif
#if TMP11X_CLI_SEGMENT
  TMP11x::TMP11x alias, peer;
  std::optional<TMP11x::test::FakeTmp11xDevice> second;
  tmp11x_cli::FixtureSegment segment{};

  bool enableSegment(std::string_view action) {
    const bool reset = action == "general-call-reset";
    if ((!reset && action != "alert-response") || second || config.i2cAddress != 0x48) return false;
    second.emplace(config.model);
    second->words = chip.words;
    if (!bus.attach(0x49, *second)) return false;
    // Keep bus-wide hooks outside the ordinary binding. No data writes.
    config.i2cWrite = [](std::uint8_t, const std::uint8_t*, std::size_t, std::uint32_t, void*) {
      return TMP11x::Status::Error(TMP11x::Err::I2C_NOT_STARTED, "Segment fixture only");
    };
    auto other = config;
    other.i2cAddress = 0x49;
    if (!device.bind(config).ok() || !alias.bind(config).ok() || !peer.bind(other).ok()) return false;
    segment = {config, &alias, &peer};
    if (reset) {
      enableReset(segment.transport);
      chip.generalCallImage = chip.words;
      second->generalCallImage = second->words;
    } else {
      bus.allowAlertResponse = true;
      chip.words[1] = 0x8000;
      second->words[1] = 0x4000;
      chip.activeAlertHigh = true;
      second->activeAlertHigh = false;
      segment.transport.receiveScope = TMP11x::ReceiveScope::ALERT_RESPONSE_ONLY;
      segment.transport.i2cReceive = [](std::uint8_t addr, std::uint8_t* rx, std::size_t length,
                                        std::size_t& received, std::uint32_t timeout, void* user) {
        auto& f = *static_cast<Fixture*>(user);
        f.increment(f.counts.alertResponses);
        return TMP11x::test::FakeTmp11xBus::receive(addr, rx, length, received, timeout, &f.bus);
      };
    }
    return true;
  }
#endif

#if TMP11X_CLI_SCRATCH
  // The fake independently permits exactly one selected data word after a guard.
  std::uint8_t scratchPointer{};
  bool enableScratch(unsigned index) {
    const bool four = chip.model == TMP11x::Model::TMP116 || chip.model == TMP11x::Model::TMP116N;
    if (!index || index > (four ? 4u : 3u)) return false;
    scratchPointer = !four && index == 3 ? 8 : static_cast<std::uint8_t>(4 + index);
    chip.generalCallImage = chip.words;
    chip.armScratch(scratchPointer);
    // The scenario grants no other data writes, even through a valid setter.
    config.i2cWrite = [](std::uint8_t, const std::uint8_t*, std::size_t, std::uint32_t, void*) {
      return TMP11x::Status::Error(TMP11x::Err::I2C_NOT_STARTED, "Scratch fixture only");
    };
    config.i2cScratchWrite = [](std::uint8_t addr, const std::uint8_t* tx, std::size_t length,
                                std::uint32_t timeout, void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (!f.scratchPointer || length != 3 || tx[0] != f.scratchPointer) {
        return TMP11x::Status::Error(TMP11x::Err::I2C_NOT_STARTED, "Fixture word not armed");
      }
      f.scratchPointer = 0;
      auto status = TMP11x::test::FakeTmp11xBus::write(addr, tx, length, timeout, &f.bus);
      if (!status.is(TMP11x::Err::I2C_NOT_STARTED)) f.increment(f.counts.dataWrites);
      return status;
    };
    return device.bind(config).ok();
  }
#endif

#if TMP11X_CLI_PROGRAM
  std::uint32_t programTick{};
  std::uint16_t programMask{};
  bool shutdownArmed{};
#if TMP11X_CLI_DIRECT_PROGRAM
  ProgramMedium medium{};
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE || TMP11X_CLI_PROGRAM_RESET
  bool armRestoration{};
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE
  tmp11x_cli::FixtureRestart restart{};
#endif
  std::optional<TMP11x::TMP11x> successor;

  bool replaceController() {
#if TMP11X_CLI_PROGRAM_FIXTURE
    if (!restart.request) return false;
#endif
    if (successor || liveClock || !device.unbind().ok()) return false;
    // Keep chip, bus, pending BUSY interval and write gates. Only the controller
    // clock and since-boot counters start over. Fault indices span both boots.
    if (shortAt) shortAt = shortAt > counts.reads ? shortAt - counts.reads : 0;
    counts = {};
    tick = programTick = advanced = 0;
    auto& fresh = successor.emplace();
    return fresh.bind(config).ok() && fresh.invalidateDeviceState().ok();
  }
  bool enableProgram(std::uint16_t locations) {
    if (!locations || (locations & ~0x01EE)) return false;
    programMask = locations;
    shutdownArmed = true;
    chip.generalCallImage = chip.words;
    chip.armSession(locations);
    config.i2cWrite = programWrite<false>;
    config.i2cSessionWrite = programWrite<true>;
    return device.bind(config).ok();
  }

  template<bool session>
  static TMP11x::Status programWrite(std::uint8_t addr, const std::uint8_t* tx, std::size_t length,
                                     std::uint32_t timeout, void* user) {
    auto& f = *static_cast<Fixture*>(user);
    // The ordinary callback may prepare shutdown once. Only the session
    // callback may unlock or visit an independently armed location.
    const bool allowed = length == 3 && (session
        ? tx[0] == 4 || (tx[0] <= 8 && (f.programMask & (1u << tx[0])))
        : f.shutdownArmed && tx[0] == 1 && (tx[1] & 0xFC) == 4 && !(tx[2] & 3));
    if (!allowed) return TMP11x::Status::Error(TMP11x::Err::I2C_NOT_STARTED, "Fixture write not armed");
    if (!session) f.shutdownArmed = false;
    const auto status = TMP11x::test::FakeTmp11xBus::write(addr, tx, length, timeout, &f.bus);
    if (!status.is(TMP11x::Err::I2C_NOT_STARTED)) f.increment(f.counts.dataWrites);
    return status;
  }
#endif

  tmp11x_cli::Platform platform(std::uint64_t session) {
    tmp11x_cli::Platform p{};
    p.session = session;
    p.firmware = "host-fixture";
    p.build = "scripted";
    p.target = "native";
    p.busHz = busHz;
    p.discoveryBinding = &config;
    p.bindMask = p.discoverMask = 1u << (config.i2cAddress - 0x48);
#if TMP11X_CLI_DIRECT_PROGRAM
    p.programStorage = medium.storage();
#endif
    p.user = this;
    p.counters = [](void* user) { return static_cast<Fixture*>(user)->counts; };
#if TMP11X_CLI_SEGMENT
    if (second) p.segment = &segment;
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE
    if (programMask && !liveClock) p.restart = &restart;
    if (programMask) p.cycleFixture = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.chip.words[4] & 0x4000) return TMP11x::Status::Error(TMP11x::Err::EEPROM_UNSAFE, "Still busy");
      f.chip.powerOn();
      if (f.armRestoration) {
        f.chip.armSession(f.programMask);
        f.armRestoration = false;
        f.shutdownArmed = true;
      }
      return TMP11x::Status::Ok();
    };
#endif
    p.resolutionUs = 1;
    p.nowUs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.liveClock) {
        const auto elapsed = std::chrono::steady_clock::now() - f.boot;
        return f.tick * 1000u + static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
      }
      return f.tick * 1000u + f.subtickUs;
    };
    return p;
  }

  // Complete one continuous conversion per elapsed stimulus period, including
  // time that passes inside a blocking driver operation.
  void stimulate() {
    if (!periodUs) return;
    if (profileCadence) {
      // The bench rehearsal supplies an ideal 1 s cycle (AVG 8) and a 15.5 ms
      // conversion stimulus at CONV 0. No physical clock accuracy is implied.
      const auto now = std::uint64_t{tick} * 1000u + subtickUs;
      const std::uint32_t interval = (chip.words[1] & 0x03e0) == 0x0220 ? 125000u : periodUs;
      while (lastStimulusUs + interval <= now) {
        lastStimulusUs += interval;
        chip.addContinuousConversion(stimulusCounts);
        ++conversions;
      }
      return;
    }
    const auto due = (std::uint64_t{tick} * 1000u + subtickUs) / periodUs;
    for (; conversions < due; ++conversions) chip.addContinuousConversion(stimulusCounts);
  }

  void advanceUs(std::uint32_t us) {
    const auto elapsed = subtickUs + std::uint64_t{us};
    const auto ms = static_cast<std::uint32_t>(elapsed / 1000u);
    tick += ms;
    advanced += ms;
    subtickUs = static_cast<std::uint32_t>(elapsed % 1000u);
    stimulate();
  }

  void increment(std::uint32_t& value) {
    if (value < UINT32_MAX) ++value;
    if (value == UINT32_MAX) counts.saturated = true;
  }

  static TMP11x::Status write(std::uint8_t addr, const std::uint8_t* tx, std::size_t length,
                              std::uint32_t timeout, void* user) {
    auto& f = *static_cast<Fixture*>(user);
    f.increment(f.counts.dataWrites);
    if (f.absent) return TMP11x::Status::Error(TMP11x::Err::I2C_NACK_ADDR, "No device at address");
    auto status = TMP11x::test::FakeTmp11xBus::write(addr, tx, length, timeout, &f.bus);
    if (status.ok() && length == 3 && tx[0] == 1 && f.resetImage &&
        ((tx[1] << 8 | tx[2]) & 0xF803) == 0x0002) {
      // An addressed soft reset reloads the configured power-on image.
      f.chip.loadResetImage(*f.resetImage);
    }
    if (status.ok() && length == 3 && tx[0] == 1 && (tx[1] & 12) == 12 && f.shotCounts) {
      // The scripted ADC supplies one complete averaging block per explicit trigger.
      // The host still needs the driver's guarded baseline, wait and hardware READY.
      for (unsigned i = 0; i < 64 && !(f.chip.words[1] & 0x2000); ++i) {
        f.chip.addOneShotConversion(*f.shotCounts);
      }
    }
    return status;
  }

  static TMP11x::Status read(std::uint8_t addr, const std::uint8_t* tx, std::size_t length,
                             std::uint8_t* rx, std::size_t capacity, std::uint32_t timeout, void* user) {
    auto& f = *static_cast<Fixture*>(user);
    f.increment(f.counts.pointerWrites);
    f.increment(f.counts.reads);
    if (f.traceReadUs) {
      const auto before = f.conversions;
      const auto latched = f.chip.words[1] & 0x2000;
      f.advanceUs(f.traceReadUs);
      // Optional synthetic alignment: the specified set occurs inside this
      // CONFIG read and goes unseen. TI does not define the coincident edge.
      if (length == 1 && tx[0] == 1 && before < f.loseSet && f.loseSet == f.conversions && !latched)
        f.chip.words[1] &= static_cast<std::uint16_t>(~0x2000u);
    }
    if (f.absent) return TMP11x::Status::Error(TMP11x::Err::I2C_NACK_ADDR, "No device at address");
    f.injectShortRead();
    const auto status = TMP11x::test::FakeTmp11xBus::writeRead(addr, tx, length, rx, capacity, timeout, &f.bus);
#if TMP11X_CLI_SCRATCH
    if (!status.ok()) f.scratchPointer = 0;  // A read fault stops the fake's commissioning scenario.
#endif
#if TMP11X_CLI_PROGRAM
    // The fake stops its write gate on a read fault, even if a later
    // explicit verification finishes the pending session.
    if (!status.ok()) f.shutdownArmed = false;
#endif
    return status;
  }

  static TMP11x::Status receive(std::uint8_t addr, std::uint8_t* rx, std::size_t length,
                                std::size_t& received, std::uint32_t timeout, void* user) {
    auto& f = *static_cast<Fixture*>(user);
    received = 0;
    f.increment(f.counts.reads);
    f.increment(f.counts.retainedReads);
    if (f.absent) return TMP11x::Status::Error(TMP11x::Err::I2C_NACK_ADDR, "No device at address");
    f.injectShortRead();
    return TMP11x::test::FakeTmp11xBus::receive(addr, rx, length, received, timeout, &f.bus);
  }

  void injectShortRead() {
    if (shortAt && counts.reads == shortAt) {
      TMP11x::test::TransferOutcome fault{};
      fault.receivedBytes = 1;
      fault.consumeOnFailure = true;
      bus.script.push_front(fault);
    }
  }

  TMP11x::TMP11x device;
  TMP11x::test::FakeTmp11xDevice chip;
  TMP11x::test::FakeTmp11xBus bus;
  TMP11x::Config config{};
  tmp11x_cli::Counters counts{};
  std::uint32_t tick = 100;
  std::uint32_t subtickUs{}, traceReadUs{};
  bool advanceClock = false;
  std::uint32_t shortAt = 0;
  std::optional<std::int16_t> shotCounts;
  std::optional<TMP11x::test::FakeTmp11xDevice::RegisterWords> resetImage;
  bool absent = false;  // No device answers at the bound address.
  std::uint32_t advanced = 0;  // Milliseconds the driver's own clock reads added.
  std::uint32_t periodUs = 0;  // Zero disables the continuous stimulus.
  std::uint32_t busHz = 100000;
  bool profileCadence = false;
  std::uint64_t lastStimulusUs = 0;
  std::uint64_t conversions = 0;
  std::uint64_t loseSet = 0;
  std::int16_t stimulusCounts = -128;
  bool liveClock;
  std::chrono::steady_clock::time_point boot = std::chrono::steady_clock::now();
};

}  // namespace cli_test
