#include "FakeTmp11xDevice.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace TMP11x::test {
namespace {

// These literals are independent of the production register and capability tables.
bool isTmp117Like(Model model) {
  return model == Model::TMP117 || model == Model::TMP117M ||
         model == Model::TMP117N || model == Model::TMP119;
}

bool targetAddress(std::uint8_t address) {
  return address >= 0x48 && address <= 0x4B;
}

bool dataShadow(Model model, std::uint8_t pointer) {
  return pointer == 5 || pointer == 6 || pointer == 8 || (pointer == 7 && !isTmp117Like(model));
}

[[noreturn]] void forbidden(std::uint8_t pointer) {
  char message[80];
  std::snprintf(message, sizeof(message), "Forbidden fixture transfer at pointer 0x%02X", unsigned(pointer));
  throw std::logic_error(message);
}

std::int32_t signedCounts(std::uint16_t word) {
  return word < 0x8000u ? word : static_cast<std::int32_t>(word) - 65536;
}

void consumeFlags(FakeTmp11xDevice& device, std::uint8_t pointer) {
  auto& config = device.words[0x01];
  if (pointer == 0x00 || pointer == 0x01) {
    config &= 0xDFFF;  // TEMP and CONFIG both acknowledge DATA_READY.
  }
  if (pointer == 0x01 && (config & 0x0010) == 0) {
    config &= 0x3FFF;  // Alert-mode HIGH/LOW latches acknowledge on CONFIG.
    device.activeAlertHigh.reset();
  }
}

Status readWord(FakeTmp11xDevice& device, std::uint8_t pointer, std::uint8_t* rx,
                TransferTrace& frame, const TransferOutcome& outcome) {
  const auto word = device.words[pointer];
  const std::uint8_t bytes[] = {static_cast<std::uint8_t>(word >> 8),
                                static_cast<std::uint8_t>(word)};
  const auto delivered = std::min(outcome.receivedBytes.value_or(outcome.status.ok() ? sizeof(bytes) : 0),
                                  sizeof(bytes));
  std::copy_n(bytes, delivered, rx);
  frame.rx.assign(bytes, bytes + delivered);
  const bool complete = delivered == frame.rxLen;
  if ((outcome.status.ok() && complete) || outcome.consumeOnFailure) {
    consumeFlags(device, pointer);
  }
  if (outcome.status.ok() && !complete) {
    return Status::Error(Err::I2C_SHORT_TRANSFER, "Incomplete fixture read", static_cast<int>(delivered));
  }
  return outcome.status;
}

Status writeVolatile(FakeTmp11xDevice& device, const std::uint8_t* tx,
                     const TransferOutcome& outcome) {
  const auto pointer = tx[0];
  const auto value = static_cast<std::uint16_t>((tx[1] << 8) | tx[2]);
  const bool reset = pointer == 0x01 && isTmp117Like(device.model) && (value & 0xF803) == 0x0002;
  // The device also accepts the external writer's alternate continuous encoding.
  // Rejection here does not prescribe a silicon NACK for a policy violation.
  const bool settingsOrShot = (value & 0xF003) == 0;
  const bool allowed = reset || (pointer == 0x01 && settingsOrShot) ||
                       pointer == 0x02 || pointer == 0x03 ||
                       (pointer == 0x07 && isTmp117Like(device.model));
  if (!allowed) {
    return Status::Error(Err::I2C_ERROR, "Unexpected fixture write");
  }
  if (device.startupIgnoresWrite(pointer)) return outcome.status;
  if (reset) {
    if (outcome.addressedResetWords) device.loadResetImage(*outcome.addressedResetWords);
    device.words[1] &= 0xFFFD;  // Soft_Reset always reads zero.
    return outcome.status;
  }
  if (outcome.status.ok()) {
    if (outcome.ignoreSuccessfulWrite) return outcome.status;
    if (pointer == 0x01) {
      const auto previous = device.words[pointer];
      auto status = previous & 0xF000;
      if (((previous ^ value) & 0x0010) != 0) {
        const auto comparatorMask = (value & 0x0010) != 0 ? 0x8000 : 0xC000;
        status = (status & 0x3000) | (outcome.comparatorFlagsOnModeChange & comparatorMask);
      }
      const auto mode = value & 0x0C00;
      if (mode == 0x0400) {
        const auto uncertain = (value & 0x0010) ? 0x2000 : 0xE000;
        status &= ~(outcome.clearOnShutdown & uncertain);
      }
      const auto readback = mode == 0x0800 ? value & 0xF7FF : value;
      device.applyConfigWord(static_cast<std::uint16_t>(status | readback));
      if (mode == 0x0C00 && device.reportShutdownForOneShot) device.words[pointer] &= 0xF7FF;
    } else {
      device.words[pointer] = value;
    }
  } else if (outcome.failedWriteWord) {
    if (pointer == 0x01) {
      device.applyConfigWord(*outcome.failedWriteWord);
    } else {
      device.words[pointer] = *outcome.failedWriteWord;
    }
  }
  return outcome.status;
}

}  // namespace

void FakeTmp11xDevice::armSession(std::uint16_t locations) {
  if (!generalCallImage || !locations || (locations & ~0x01EE) || _gate != Gate::OFF) {
    throw std::logic_error("Expected seeded cells and a nonempty selection of stored words");
  }
  _selected = locations;
  _guard = false;
  _gate = Gate::SHUTDOWN;
}

void FakeTmp11xDevice::armScratch(std::uint8_t pointer) {
  if (!generalCallImage || !dataShadow(model, pointer) || _gate != Gate::OFF) {
    throw std::logic_error("Expected seeded cells and one mapped scratch word with no other gate armed");
  }
  _selected = 1u << pointer;
  _guard = false;
  _gate = Gate::SCRATCH;
}

void FakeTmp11xDevice::observeRead(std::uint8_t pointer, Status status) {
  if (_gate == Gate::OFF || _gate == Gate::STOPPED) return;
  if (!status.ok()) {
    _gate = Gate::STOPPED;
    return;
  }
  if (pointer == 4) {
    const bool unlocked = (words[4] & 0x8000) != 0;
    if (unlocked != (_gate == Gate::PROGRAM)) _gate = Gate::STOPPED;
    _guard = !(words[4] & 0x4000) && !_loading;
    if (!_guard && _gate == Gate::UNLOCK) _gate = Gate::VERIFY;
    return;
  }
  if (pointer == 1 && (_gate == Gate::VERIFY || _gate == Gate::UNLOCK)) {
    if ((words[1] & 0x1C00) != 0x0400) _gate = Gate::VERIFY;
    else if (_guard) _gate = Gate::UNLOCK;
  }
  // A BUSY CONFIG needs a renewed guard before verification. Even successful
  // verification consumes the earlier guard, so unlock always needs another.
  _guard = false;
}

bool FakeTmp11xDevice::permitsWrite(std::uint8_t pointer, std::uint16_t value) const {
  const auto lock = words[4] & 0xC000;
  if (_gate == Gate::OFF) {
    // External startup probes exercise model-specific ignored writes in writeVolatile.
    return pointer != 4 && !dataShadow(model, pointer) && (!lock || _loading);
  }
  if (!_guard || _loading || _pending || (words[1] & 0x1000)) return false;
  const bool selected = (_selected & (1u << pointer)) != 0;
  const bool shutdownWord = (value & 0xFC03) == 0x0400;
  const bool inShutdown = (words[1] & 0x0C00) == 0x0400;
  switch (_gate) {
    case Gate::SCRATCH: return !lock && selected && dataShadow(model, pointer);
    case Gate::SHUTDOWN: return !lock && pointer == 1 && shutdownWord;
    case Gate::UNLOCK: return !lock && inShutdown && pointer == 4 && value == 0x8000;
    case Gate::PROGRAM: return lock == 0x8000 && inShutdown && selected && (pointer != 1 || shutdownWord);
    default: return false;
  }
}

Status FakeTmp11xDevice::writeRegister(const std::uint8_t* tx, const TransferOutcome& outcome) {
  const auto pointer = tx[0];
  const auto value = static_cast<std::uint16_t>((tx[1] << 8) | tx[2]);
  // Enforce the wire policy before applying even a scripted refusal.
  if (!permitsWrite(pointer, value)) forbidden(pointer);
  if (outcome.status.is(Err::I2C_NOT_STARTED)) {
    if (_gate != Gate::OFF) _gate = Gate::STOPPED;
    return outcome.status;
  }
  selectedPointer = pointer;
  if (_gate == Gate::OFF) return writeVolatile(*this, tx, outcome);

  const auto action = _gate;
  _gate = Gate::STOPPED;  // Ambiguous completion never authorizes another write.
  _guard = false;
  if (action == Gate::SHUTDOWN) {
    const auto status = writeVolatile(*this, tx, outcome);
    if (status.ok() && !outcome.ignoreSuccessfulWrite) {
      _gate = Gate::VERIFY;
      _guard = true;
    }
    return status;
  }
  const bool applied = outcome.status.ok() ? !outcome.ignoreSuccessfulWrite : outcome.failedWriteWord.has_value();
  if (!applied) return outcome.status;
  const auto effect = outcome.status.ok() ? value : *outcome.failedWriteWord;
  if (action == Gate::SCRATCH) {
    words[pointer] = effect;
    if (outcome.status.ok()) _gate = Gate::OFF;
  } else if (action == Gate::UNLOCK) {
    words[4] = effect;
    if (outcome.status.ok()) _gate = Gate::PROGRAM;
  } else {
    _selected &= ~(1u << pointer);
    ++cycles[pointer];
    _pending = PendingWord{pointer, effect};
    _remainingMs = programMs;
    words[1] |= 0x1000;
    words[4] |= 0x4000;
    if (outcome.status.ok()) _gate = Gate::PROGRAM;
    advanceMs(0);
  }
  return outcome.status;
}

void FakeTmp11xDevice::finishProgram(InterruptedWord outcome, std::uint16_t unknownReadback) {
  const auto [pointer, value] = *_pending;
  if (outcome != InterruptedWord::OLD) {
    auto& cell = generalCallImage->at(pointer);
    cell = outcome == InterruptedWord::NEW ? value : unknownReadback;
    if (pointer == 1) cell &= 0x07FC;
    if (outcome == InterruptedWord::UNKNOWN) unknownCells |= 1u << pointer;
    else unknownCells &= ~(1u << pointer);
  }
  // This scenario leaves live shadows unchanged until reload.
  _pending.reset();
  words[1] &= ~0x1000;
  words[4] &= ~0x4000;
}

void FakeTmp11xDevice::advanceMs(std::uint32_t elapsed) {
  if (!_pending && !_remainingMs) return;
  if (elapsed < _remainingMs) {
    _remainingMs -= elapsed;
    return;
  }
  _remainingMs = 0;
  if (_pending) finishProgram(InterruptedWord::NEW, 0);
  else loadProgrammedStartup(generalCallImage.value());
}

void FakeTmp11xDevice::powerOn() {
  if (_pending) throw std::logic_error("Choose the interrupted programming outcome first");
  if (!reloadMs) return loadProgrammedStartup(generalCallImage.value());
  beginStartupLoad(loadBusy);
  _remainingMs = reloadMs;
}

void FakeTmp11xDevice::interruptPower(InterruptedWord outcome, bool unlocked, std::uint16_t unknownReadback) {
  if (_pending) finishProgram(outcome, unknownReadback);
  loadProgrammedStartup(generalCallImage.value());
  if (unlocked) words[4] = 0x8000;  // Partial supply interruption, not a confirmed POR.
}

void FakeTmp11xDevice::loadResetImage(const RegisterWords& image) {
  if (_pending) throw std::logic_error("Reset during programming");
  _gate = Gate::OFF;
  _guard = false;
  _remainingMs = 0;
  words = image;
  activeAlertHigh.reset();
  selectedPointer = 0;
  _loading = false;
  _sum = 0;
  _count = 0;
  _blockUncertain = false;
  _explicitShutdown = false;
  _oneShotActive = false;
}

void FakeTmp11xDevice::beginStartupLoad(Tmp116LoadBusy tmp116Busy) {
  if (_pending) throw std::logic_error("Reload during programming");
  _gate = Gate::OFF;
  _guard = false;
  _remainingMs = 0;
  selectedPointer.reset();
  _loading = true;
  const bool busy = isTmp117Like(model) || tmp116Busy == Tmp116LoadBusy::SET;
  // The scenario seeds the other readable bits during the load.
  words[1] = static_cast<std::uint16_t>((words[1] & 0xEFFF) | (busy ? 0x1000 : 0));
  words[4] = busy ? 0x4000 : 0;  // EUN is locked.
}

bool FakeTmp11xDevice::startupIgnoresWrite(std::uint8_t pointer) const {
  // SBOS740A p.17: all writes. SNOSD82D p.18 / SNIS236 p.20: CONFIG and
  // limits. For OFFSET the scenario selects applied or ignored via the outcome.
  return _loading && (!isTmp117Like(model) || (pointer >= 1 && pointer <= 3));
}

void FakeTmp11xDevice::loadProgrammedStartup(const RegisterWords& programmed) {
  RegisterWords image{};
  image[0] = 0x8000;
  image[1] = programmed[1] & 0x07FC;  // Only MOD0 and CONFIG bits 9:2 persist.
  image[2] = programmed[2];
  image[3] = programmed[3];
  // Three shadows and OFFSET on TMP117-like parts, four shadows on TMP116/N.
  std::copy_n(programmed.begin() + 5, 4, image.begin() + 5);
  image[0x0F] = words[0x0F];
  loadResetImage(image);
}

void FakeTmp11xDevice::applyConfigWord(std::uint16_t word) {
  const auto mode = word & 0x0C00u;
  // Synthetic OS results require an explicit SD boundary before the trigger.
  _oneShotActive = mode == 0x0C00u && _explicitShutdown;
  _explicitShutdown = mode == 0x0400u;
  if (mode == 0x0400u) {
    _sum = 0;
    _count = 0;
    _blockUncertain = false;
  } else if (_count != 0) {
    _blockUncertain = true;
  }
  words[0x01] = word;
}

bool FakeTmp11xDevice::addContinuousConversion(std::int16_t counts) {
  if ((words[0x01] & 0x0400u) != 0) return false;
  return addConversion(counts);
}

bool FakeTmp11xDevice::addOneShotConversion(std::int16_t counts) {
  if (!_oneShotActive) return false;
  return addConversion(counts);
}

bool FakeTmp11xDevice::addConversion(std::int16_t counts) {
  auto& config = words[0x01];
  const bool therm = (config & 0x0010u) != 0;
  const auto low = signedCounts(words[0x03]);
  const auto high = signedCounts(words[0x02]);
  if (_loading || (words[4] & 0x8000) || _blockUncertain || (therm && low > high)) return false;
  constexpr unsigned lengths[] = {1, 8, 32, 64};
  const auto length = lengths[(config >> 5) & 3u];
  const auto sum = _sum + counts;
  if (_count + 1 < length) {
    _sum = sum;
    ++_count;
    return true;
  }
  const auto divisor = static_cast<std::int32_t>(length);
  if (sum % divisor != 0) return false;  // Fractional rounding is unspecified.
  const auto mean = sum / divisor;
  const auto offset = isTmp117Like(model) ? signedCounts(words[0x07]) : 0;
  const auto reported = std::clamp<std::int32_t>(mean + offset, -32768, 32767);
  words[0x00] = static_cast<std::uint16_t>(reported);
  config |= 0x2000u;
  if (therm) config &= 0xBFFFu;  // LOW always reads zero in THERM.
  // With nonzero calibration, the scenario supplies HIGH/LOW independently.
  // TI specifies the offset in TEMP but leaves comparator ordering open.
  if (offset == 0) {
    // Block-end comparison is inferred for TMP116/N and explicit for TMP117/M/N and TMP119.
    if (mean > high) config |= 0x8000u;
    if (therm) {
      if (mean < low) config &= 0x7FFFu;
    } else if (mean < low) {
      config |= 0x4000u;
    }
  }
  _sum = 0;
  _count = 0;
  _oneShotActive = false;
  return true;
}

bool FakeTmp11xBus::attach(std::uint8_t address, FakeTmp11xDevice& device) {
  if (!targetAddress(address) ||
      (device.model != Model::TMP116 && device.model != Model::TMP116N && !isTmp117Like(device.model))) {
    return false;
  }
  _devices[address - 0x48] = &device;
  return true;
}

Status FakeTmp11xBus::write(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                            std::uint32_t timeoutMs, void* user) {
  return static_cast<FakeTmp11xBus*>(user)->transfer(false, address, tx, txLen,
                                                     nullptr, 0, timeoutMs);
}

Status FakeTmp11xBus::writeRead(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                                std::uint8_t* rx, std::size_t rxLen, std::uint32_t timeoutMs,
                                void* user) {
  return static_cast<FakeTmp11xBus*>(user)->transfer(true, address, tx, txLen,
                                                     rx, rxLen, timeoutMs);
}

Status FakeTmp11xBus::generalCall(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                                 std::uint32_t timeoutMs, void* user) {
  auto& bus = *static_cast<FakeTmp11xBus*>(user);
  bus.trace.push_back({false, address, txLen, 0, timeoutMs, {}, {}, {}});
  auto& frame = bus.trace.back();
  if (tx && txLen) frame.tx.push_back(tx[0]);
  if (!bus.allowGeneralCall || address != 0 || !tx || txLen != 1 || tx[0] != 0x06 || !timeoutMs) {
    throw std::logic_error("Forbidden fixture transfer on general call");
  }
  frame.result = bus.nextOutcome().status;
  if (!frame.result.is(Err::I2C_NOT_STARTED)) {
    for (auto* device : bus._devices) {
      if (device && device->_pending) throw std::logic_error("Forbidden fixture transfer during programming");
    }
    for (auto* device : bus._devices) {
      if (device && device->generalCallImage) device->powerOn();
    }
  }
  return frame.result;
}

TransferOutcome FakeTmp11xBus::nextOutcome() {
  if (script.empty()) return {};
  const auto outcome = script.front();
  script.pop_front();
  return outcome;
}

Status FakeTmp11xBus::alertResponse(TransferTrace& frame, std::uint8_t& raw, std::size_t& received) {
  const auto outcome = nextOutcome();
  auto byte = outcome.alertByte;
  FakeTmp11xDevice* winner = nullptr;
  if (!byte) {
    for (std::size_t i = 0; i < _devices.size(); ++i) {
      auto* device = _devices[i];
      if (!device || !device->activeAlertHigh || (device->words[1] & 0x0004)) continue;
      winner = device;
      byte = static_cast<std::uint8_t>(((0x48 + i) << 1) | *device->activeAlertHigh);
      break;
    }
  }
  if (!byte && outcome.status.ok() && !outcome.receivedBytes) {
    return Status::Error(Err::I2C_NACK_ADDR, "No active fixture responder");
  }
  received = outcome.receivedBytes.value_or(outcome.status.ok() ? 1 : 0);
  if (received) {
    if (!byte) throw std::logic_error("Missing fixture alert response byte");
    raw = *byte;
    frame.rx.push_back(raw);
  }
  if (winner && ((outcome.status.ok() && received == 1) || outcome.consumeOnFailure) &&
      !(winner->words[1] & 0x0010)) {
    // Model the timing diagrams. Only the winning alert-mode pin releases.
    winner->activeAlertHigh.reset();
  }
  return outcome.status;
}

Status FakeTmp11xBus::receive(std::uint8_t address, std::uint8_t* rx, std::size_t rxLen,
                             std::size_t& received, std::uint32_t timeoutMs, void* user) {
  auto& bus = *static_cast<FakeTmp11xBus*>(user);
  bus.trace.push_back({false, address, 0, rxLen, timeoutMs, {}, {}, {}});
  auto& frame = bus.trace.back();
  received = 0;
  if (bus.allowAlertResponse && address == 0x0C && rx && rxLen == 1 && timeoutMs) {
    frame.result = bus.alertResponse(frame, rx[0], received);
    return frame.result;
  }
  if (!bus.allowRetainedTemperature || !targetAddress(address) || !rx || rxLen != 2 || !timeoutMs) {
    throw std::logic_error("Forbidden fixture transfer on receive");
  }
  auto* device = bus._devices[address - 0x48];
  const auto outcome = bus.nextOutcome();
  if (!device) {
    frame.result = Status::Error(Err::I2C_NACK_ADDR, "No device at fixture address");
  } else {
    if (device->selectedPointer != 0) throw std::logic_error("Forbidden fixture transfer without TEMP selected");
    frame.result = readWord(*device, *device->selectedPointer, rx, frame, outcome);
    received = frame.rx.size();
    if (!frame.result.ok()) device->selectedPointer.reset();
  }
  return frame.result;
}

Status FakeTmp11xBus::transfer(bool combinedRead, std::uint8_t address, const std::uint8_t* tx,
                               std::size_t txLen, std::uint8_t* rx, std::size_t rxLen,
                               std::uint32_t timeoutMs) {
  trace.push_back({combinedRead, address, txLen, rxLen, timeoutMs, {}, {}, {}});
  auto& frame = trace.back();
  if (tx != nullptr) {
    frame.tx.assign(tx, tx + std::min(txLen, std::size_t{3}));
  }
  const auto outcome = nextOutcome();
  const bool valid = tx && (combinedRead ? txLen == 1 && rx && rxLen == 2 : txLen == 3 && !rxLen);
  if (!valid || !targetAddress(address) || (tx[0] > 8 && tx[0] != 15)) forbidden(tx && txLen ? tx[0] : 0);
  auto* device = _devices[address - 0x48];
  if (!device) {
    if (!combinedRead && tx[0] >= 4 && tx[0] <= 8) forbidden(tx[0]);
    frame.result = !combinedRead && outcome.status.is(Err::I2C_NOT_STARTED) ? outcome.status :
                   Status::Error(Err::I2C_NACK_ADDR, "No device at fixture address");
    return frame.result;
  }
  if (combinedRead) {
    device->selectedPointer = tx[0];
    frame.result = readWord(*device, tx[0], rx, frame, outcome);
    device->observeRead(tx[0], frame.result);
  } else {
    frame.result = device->writeRegister(tx, outcome);
    if (frame.result.is(Err::I2C_NOT_STARTED)) return frame.result;
  }
  if (!frame.result.ok()) device->selectedPointer.reset();
  return frame.result;
}

}  // namespace TMP11x::test
