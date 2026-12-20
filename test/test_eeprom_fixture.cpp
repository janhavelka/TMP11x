#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Loss = FakeTmp11xDevice::InterruptedWord;
using Bytes = std::vector<std::uint8_t>;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

template<typename Action>
void rejected(Action action) {
  try {
    action();
  } catch (const std::logic_error&) {
    return;
  }
  CHECK(false);
}

// Literal frames exercise the fixture independently of the driver's write policy.
struct Fixture {
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  const bool four;

  explicit Fixture(Model model) : chip(model), four(model == Model::TMP116 || model == Model::TMP116N) {
    chip.words[15] = four ? 0x1116 : 0x2117;
    chip.generalCallImage = FakeTmp11xDevice::RegisterWords{
        0, 0x0220, 0x1200, 0xFE00, 0, 0x1234, 0x5678, 0xFFFE, 0xABCD};
    chip.powerOn();
    CHECK(bus.attach(0x49, chip));
  }

  Status write(std::uint8_t pointer, std::uint16_t value) {
    const std::uint8_t bytes[]{pointer, static_cast<std::uint8_t>(value >> 8), static_cast<std::uint8_t>(value)};
    return bus.write(0x49, bytes, 3, 10, &bus);
  }

  void deny(std::uint8_t pointer, std::uint16_t value) {
    const auto words = chip.words;
    const auto cells = chip.generalCallImage;
    const auto cycles = chip.cycles;
    const auto count = bus.trace.size();
    rejected([&] { write(pointer, value); });
    CHECK(bus.trace.size() == count + 1);
    CHECK(chip.words == words && chip.generalCallImage == cells && chip.cycles == cycles);
  }

  std::uint16_t read(std::uint8_t pointer) {
    std::uint8_t bytes[2]{};
    CHECK(bus.writeRead(0x49, &pointer, 1, bytes, 2, 10, &bus).ok());
    return static_cast<std::uint16_t>((bytes[0] << 8) | bytes[1]);
  }

  Status reset() {
    const std::uint8_t command = 6;
    return bus.generalCall(0, &command, 1, 10, &bus);
  }

  void shutdown(std::uint16_t locations) {
    chip.armSession(locations);
    CHECK(read(15) == (four ? 0x1116 : 0x2117));
    CHECK(read(4) == 0);
    CHECK(write(1, 0x0620).ok());
  }

  void unlock(std::uint16_t locations) {
    shutdown(locations);
    CHECK(read(1) == 0x0620 && read(4) == 0);
    CHECK(write(4, 0x8000).ok());
    CHECK(read(4) == 0x8000);
  }
};

void programAndReload(Model model) {
  Fixture f(model);
  f.unlock(0x01EE);
  const std::vector<Bytes> entry{{15}, {4}, {1, 6, 0x20}, {1}, {4}, {4, 0x80, 0}, {4}};
  CHECK(f.bus.trace.size() == entry.size());
  for (std::size_t i = 0; i < entry.size(); ++i) {
    CHECK(f.bus.trace[i].tx == entry[i] && f.bus.trace[i].address == 0x49);
    CHECK(f.bus.trace[i].combinedRead == (entry[i].size() == 1));
  }
  CHECK(!f.chip.addContinuousConversion(42) && !f.chip.addOneShotConversion(42));
  const std::vector<Bytes> frames{{2, 0x45, 0x67}, {3, 0x80, 0x01}, {5, 0, 0}, {6, 0xFE, 0xDC},
                                 {7, 0xFF, 0x81}, {8, 0x01, 0x23}, {1, 0x04, 0x24}};
  for (const auto& frame : frames) {
    const auto pointer = frame[0];
    const auto value = static_cast<std::uint16_t>((frame[1] << 8) | frame[2]);
    const auto old = f.chip.generalCallImage->at(pointer);
    CHECK(f.write(pointer, value).ok() && f.bus.trace.back().tx == frame);
    CHECK(f.chip.cycles[pointer] == 1 && f.chip.cycles[4] == 0);
    CHECK(f.chip.words[4] == 0xC000 && f.chip.words[1] == 0x1620);
    f.chip.advanceMs(6);
    CHECK(f.chip.generalCallImage->at(pointer) == old && f.chip.words[4] == 0xC000);
    f.chip.advanceMs(1);
    CHECK(f.read(4) == 0x8000 && f.chip.words[1] == 0x0620);
    CHECK(f.chip.generalCallImage->at(pointer) == value);
  }
  f.bus.allowGeneralCall = true;
  CHECK(f.reset().ok());
  CHECK(f.bus.trace.back().address == 0 && f.bus.trace.back().tx == Bytes{6});
  CHECK(f.read(4) == 0 && f.read(0) == 0x8000 && f.read(1) == 0x0424);
  CHECK(f.read(2) == 0x4567 && f.read(3) == 0x8001);
  CHECK(f.read(5) == 0 && f.read(6) == 0xFEDC && f.read(7) == 0xFF81 && f.read(8) == 0x0123);
  f.deny(4, 0x8000);
  CHECK(f.write(2, 0x9999).ok() && f.read(2) == 0x9999);
  f.chip.powerOn();
  CHECK(f.read(2) == 0x4567 && f.chip.cycles[2] == 1);
  f.unlock(0x0004);
  CHECK(f.write(2, 0x1200).ok());
  f.chip.advanceMs(7);
  CHECK(f.read(4) == 0x8000);
  f.chip.powerOn();
  CHECK(f.read(2) == 0x1200 && f.chip.cycles[2] == 2 && f.chip.cycles[1] == 1);
  CHECK(f.read(1) == 0x0424 && f.read(7) == 0xFF81 && f.read(8) == 0x0123);
}

void scratch(Model model) {
  for (const std::uint8_t pointer : {5, 6, 7, 8}) {
    Fixture f(model);
    if (pointer == 7 && !f.four) {
      rejected([&] { f.chip.armScratch(7); });
      continue;
    }
    const auto original = f.read(pointer);
    CHECK(f.read(4) == 0);
    f.chip.armScratch(pointer);
    rejected([&] { f.chip.armSession(4); });
    f.deny(pointer, 0xAAAA);  // Pre-arm guard has no authority.
    CHECK(f.read(4) == 0 && f.read(pointer) == original);
    f.deny(pointer, 0xAAAA);  // The final guard must be adjacent.
    CHECK(f.read(4) == 0);
    f.deny(4, 0x8000);
    f.deny(4, 0);
    f.deny(4, 0xFFFF);
    f.deny(pointer == 5 ? 6 : 5, 0xAAAA);
    CHECK(f.write(pointer, 0xA55A).ok() && f.read(pointer) == 0xA55A);
    CHECK(f.chip.cycles[pointer] == 0 && f.chip.generalCallImage->at(pointer) == original);
    CHECK(f.read(4) == 0);
    f.deny(pointer, 0xBBBB);
    f.chip.powerOn();
    CHECK(f.read(pointer) == original);
  }
  for (const auto lock : {0x4000, 0x8000, 0xC000}) {
    Fixture f(model);
    f.chip.armScratch(5);
    f.chip.words[4] = static_cast<std::uint16_t>(lock);
    CHECK(f.read(4) == lock);
    f.deny(5, 1);
  }
}

void interruptedVerification(Model model) {
  for (const bool busyFinalGuard : {false, true}) {
    Fixture f(model);
    f.shutdown(4);
    CHECK(f.read(1) == 0x0620);
    if (busyFinalGuard) {
      f.chip.words[4] = 0x4000;
      CHECK(f.read(4) == 0x4000);
      f.chip.words[4] = 0;
    } else {
      f.chip.words[1] |= 0x1000;
      CHECK(f.read(1) == 0x1620);
      f.chip.words[1] &= ~0x1000;
    }
    CHECK(f.read(4) == 0);
    f.deny(4, 0x8000);  // Idle alone cannot restore the shutdown proof.
    CHECK(f.read(1) == 0x0620 && f.read(4) == 0);
    CHECK(f.write(4, 0x8000).ok());
  }

  FakeTmp11xDevice blank(model);
  rejected([&] { blank.armSession(4); });
  rejected([&] { blank.armScratch(5); });
}

void gates(Model model) {
  Fixture f(model);
  for (const auto mask : {0, 1, 0x10, 0x8000, 0x01FF}) {
    rejected([&] { f.chip.armSession(static_cast<std::uint16_t>(mask)); });
  }
  for (const std::uint8_t pointer : {0, 1, 2, 3, 4, 9, 15, 255}) {
    rejected([&] { f.chip.armScratch(pointer); });
  }
  f.chip.armSession(0x000C);
  rejected([&] { f.chip.armScratch(5); });
  f.deny(1, 0x0620);
  CHECK(f.read(4) == 0);
  f.deny(4, 0x8000);
  f.deny(1, 0x0220);
  f.deny(1, 0x0622);
  CHECK(f.write(1, 0x0620).ok());
  f.deny(4, 0x8000);
  f.chip.words[1] |= 0x1000;
  CHECK(f.read(1) == 0x1620);
  f.chip.words[1] &= ~0x1000;
  CHECK(f.read(1) == 0x0620 && f.read(4) == 0);
  f.deny(4, 0x8000);  // Missing renewed guard before the second CONFIG.
  CHECK(f.read(1) == 0x0620);
  f.deny(4, 0x8000);
  CHECK(f.read(4) == 0);
  for (const auto value : {0, 0x4000, 0x8001, 0xC000, 0xFFFF}) {
    f.deny(4, static_cast<std::uint16_t>(value));
  }
  CHECK(f.write(4, 0x8000).ok());
  f.deny(2, 0x4444);
  CHECK(f.read(4) == 0x8000);
  f.deny(1, 0x0620);
  f.deny(4, 0);
  f.deny(5, 1);
  f.deny(7, 1);
  f.chip.programMs = 12;
  CHECK(f.write(2, 0x4444).ok());
  f.chip.advanceMs(7);
  CHECK(f.read(4) == 0xC000);
  f.deny(3, 1);
  f.bus.allowGeneralCall = true;
  rejected([&] { f.reset(); });
  f.chip.advanceMs(5);
  f.deny(3, 1);
  CHECK(f.read(4) == 0x8000);
  f.deny(2, 0x5555);  // A selected location is consumed once.
  f.chip.words[4] = 0;
  CHECK(f.read(4) == 0);
  f.deny(3, 1);

  Fixture config(model);
  config.unlock(2);
  for (const auto raw : {0x0220, 0x0621, 0x0622, 0x0A20, 0x0E20, 0x1620, 0x8620}) {
    config.deny(1, static_cast<std::uint16_t>(raw));
  }
}

void powerLoss(Model model) {
  for (const auto outcome : {Loss::OLD, Loss::NEW, Loss::UNKNOWN}) {
    for (const bool unlocked : {false, true}) {
      for (const std::uint8_t pointer : {1, 2, 3, 5, 6, 7, 8}) {
        Fixture f(model);
        const auto old = f.read(pointer);
        const std::uint16_t value = pointer == 1 ? 0x0450 : 0xBEEF;
        const std::uint16_t unknown = pointer == 1 ? 0x07FC : 0x1357;
        const auto expected = outcome == Loss::OLD ? old : outcome == Loss::NEW ? value : unknown;
        f.unlock(1u << pointer);
        CHECK(f.write(pointer, value).ok());
        f.chip.advanceMs(3);
        rejected([&] { f.chip.powerOn(); });  // Scenarios must choose a physical outcome.
        f.chip.interruptPower(outcome, unlocked, pointer == 1 ? 0xFFFF : 0x1357);
        CHECK(f.read(4) == (unlocked ? 0x8000 : 0));
        CHECK(f.read(pointer) == expected && f.chip.cycles[pointer] == 1);
        CHECK(f.chip.unknownCells == (outcome == Loss::UNKNOWN ? 1u << pointer : 0));
        if (unlocked) f.deny(1, 0x0620);
        f.chip.advanceMs(1000);  // No delayed completion after interruption.
        f.chip.powerOn();
        CHECK(f.read(4) == 0 && f.read(pointer) == expected);
        CHECK(f.chip.generalCallImage->at(pointer) == expected && f.chip.cycles[pointer] == 1);
      }
    }
  }
  Fixture interrupted(model);
  interrupted.unlock(0x100);
  interrupted.chip.interruptPower(Loss::UNKNOWN, true, 0x1234);
  CHECK(interrupted.read(4) == 0x8000 && interrupted.read(8) == 0xABCD);
  CHECK(!interrupted.chip.cycles[8] && !interrupted.chip.unknownCells);
  interrupted.deny(8, 0xFFFF);
}

void failedWrites(Model model) {
  for (const bool applied : {false, true}) {
    TransferOutcome fault;
    fault.status = Status::Error(Err::I2C_TIMEOUT, "lost acknowledgement");
    if (applied) fault.failedWriteWord = 0x8000;
    Fixture entry(model);
    entry.shutdown(0x100);
    CHECK(entry.read(1) == 0x0620 && entry.read(4) == 0);
    entry.bus.script.push_back(fault);
    CHECK(entry.write(4, 0x8000).is(Err::I2C_TIMEOUT));
    CHECK(entry.read(4) == (applied ? 0x8000 : 0));
    entry.deny(4, 0x8000);
    entry.deny(8, 0x1234);

    Fixture word(model);
    word.unlock(0x104);
    if (applied) fault.failedWriteWord = 0x4321;
    word.bus.script.push_back(fault);
    CHECK(word.write(8, 0x4321).is(Err::I2C_TIMEOUT));
    CHECK(word.chip.cycles[8] == (applied ? 1u : 0u));
    word.chip.advanceMs(7);
    CHECK(word.read(4) == 0x8000);
    word.deny(8, 0x4321);
    word.deny(2, 0x1111);
    word.chip.powerOn();
    CHECK(word.read(8) == (applied ? 0x4321 : 0xABCD));
  }

  Fixture refused(model);
  refused.unlock(4);
  TransferOutcome noStart;
  noStart.status = Status::Error(Err::I2C_NOT_STARTED, "refused");
  noStart.failedWriteWord = 0x8888;
  refused.bus.script.push_back(noStart);
  CHECK(refused.write(2, 0x8888).is(Err::I2C_NOT_STARTED));
  CHECK(refused.chip.selectedPointer == 4 && refused.chip.cycles[2] == 0);
  CHECK(refused.read(4) == 0x8000 && refused.read(2) == 0x1200);

  Fixture ordinary(model);
  ordinary.bus.script.push_back(noStart);
  ordinary.deny(4, 0x8000);
  ordinary.bus.script.push_back(noStart);
  ordinary.deny(8, 0xFFFF);
}

void timedReload(Model model) {
  using Indication = FakeTmp11xDevice::Tmp116LoadBusy;
  for (const auto indication : {Indication::SET, Indication::CLEAR}) {
    Fixture f(model);
    f.chip.loadBusy = indication;
    f.chip.reloadMs = 3;
    f.chip.armScratch(6);
    CHECK(f.read(4) == 0 && f.write(6, 0x0123).ok());
    f.bus.allowGeneralCall = true;
    f.bus.script.push_back({Status::Error(Err::I2C_NOT_STARTED, "no broadcast")});
    CHECK(f.reset().is(Err::I2C_NOT_STARTED) && f.read(6) == 0x0123);
    CHECK(f.reset().ok());
    const bool busy = !f.four || indication == Indication::SET;
    f.chip.advanceMs(2);
    CHECK(f.read(4) == (busy ? 0x4000 : 0));
    CHECK(f.write(1, 0x0400).ok() && f.write(2, 0xA000).ok() && f.write(3, 0x4321).ok());
    CHECK(f.read(1) == (busy ? 0x1220 : 0x0220) && f.read(2) == 0x1200 && f.read(3) == 0xFE00);
    CHECK(!f.chip.addContinuousConversion(42));
    f.chip.advanceMs(1);
    CHECK(f.read(1) == 0x0220 && f.read(4) == 0 && f.read(6) == 0x5678);
    CHECK(f.chip.cycles[6] == 0);
  }
}

void aliasAndReadback(Model model) {
  Fixture f(model);
  FakeTmp11xBus alias;
  CHECK(alias.attach(0x49, f.chip));
  f.unlock(0x0100);
  CHECK(f.write(8, 0xCAFE).ok());
  ::TMP11x::TMP11x device;
  Config binding;
  binding.i2cAddress = 0x49;
  binding.model = model;
  binding.i2cUser = &alias;
  binding.i2cWriteRead = FakeTmp11xBus::writeRead;
  binding.i2cWrite = FakeTmp11xBus::write;
  binding.i2cGeneralCall = FakeTmp11xBus::generalCall;
  std::uint32_t tick = 0;
  binding.timeUser = &tick;
  binding.nowMs = [](void* user) { return (*static_cast<std::uint32_t*>(user))++; };
  CHECK(device.bind(binding).ok());
  RegisterObservation lock;
  CHECK(device.readRegister(4, lock).ok() && lock.raw == 0xC000);
  ::TMP11x::TMP11x* segment[] = {&device};
  alias.allowGeneralCall = true;
  CHECK(generalCallReset(binding, segment, 1).status.is(Err::EEPROM_UNSAFE));
  CHECK(alias.trace.size() == 1);
  f.chip.advanceMs(7);
  CHECK(verifyGeneralCallIdle(segment, 1).ok());
  CHECK(generalCallReset(binding, segment, 1).status.ok());
  CHECK(device.invalidateDeviceState().ok());
  RegisterSnapshot scan;
  CHECK(device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, scan).ok());
  CHECK(scan.wordCount == 9 && scan.words[8].pointer == 8 && scan.words[8].raw == 0xCAFE);
  CHECK(scan.words[2].raw == 0x0220 && scan.words[7].raw == 0xFFFE);
  CHECK(scan.words[7].signedCounts().has_value() == !f.four);
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    programAndReload(model);
    scratch(model);
    gates(model);
    interruptedVerification(model);
    powerLoss(model);
    failedWrites(model);
    timedReload(model);
    aliasAndReadback(model);
  }
}
