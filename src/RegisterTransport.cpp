#include "RegisterTransport.h"

#include <algorithm>

#include "ModelDescriptor.h"
#include "Operations.h"
#include "Programming.h"
#include "TMP11x/CommandTable.h"

namespace TMP11x::detail {

Status validateTransportBinding(const Config& binding) noexcept {
  if (!isValidModel(binding.model) || !isValidAddress(binding.i2cAddress) ||
      binding.i2cWrite == nullptr || binding.i2cWriteRead == nullptr ||
      binding.receiveScope > ReceiveScope::RETAINED_TEMP_ONLY ||
      !isValidInterval(binding.i2cTimeoutMs)) {
    return Status::Error(Err::INVALID_CONFIG, "Invalid register transport binding");
  }
  return Status::Ok();
}

bool isAttemptResult(Err code) noexcept {
  switch (code) {
    case Err::OK:
    case Err::I2C_ERROR:
    case Err::I2C_NACK:
    case Err::I2C_NACK_ADDR:
    case Err::I2C_NACK_DATA:
    case Err::I2C_SHORT_TRANSFER:
    case Err::I2C_TIMEOUT:
    case Err::I2C_BUS: return true;
    default: return false;
  }
}

namespace {

Status admitTransfer(const Config& binding, std::uint32_t remainingMs) {
  const auto status = validateTransportBinding(binding);
  if (!status.ok()) return status;
  if (remainingMs == 0) return Status::Error(Err::OPERATION_TIMEOUT, "Transfer budget expired");
  return Status::Ok();
}

Status normalizeCallbackStatus(Status status) {
  if (isAttemptResult(status.code)) return status;
  return Status::Error(Err::I2C_ERROR, "Invalid I2C callback status", status.detail);
}

template<typename Counter>
void incrementSaturating(Counter& counter) noexcept {
  if (counter < std::numeric_limits<Counter>::max()) ++counter;
}

// Called exactly once on return from each bus callback. Admission failures
// and logical operation results never pass through this boundary.
TransferResult callbackResult(RegisterTransport transport, Status rawStatus, bool write) {
  // Only successful sample publication can establish or renew TEMP ownership.
  if (transport.tempSelected) *transport.tempSelected = false;
  const bool refused = write && rawStatus.is(Err::I2C_NOT_STARTED);
  const auto status = refused ? rawStatus : normalizeCallbackStatus(rawStatus);
  if (transport.health == nullptr) return {status, !refused};

  auto& health = *transport.health;
  const auto& binding = transport.binding;
  std::optional<std::uint32_t> completedMs;
  if (binding.nowMs != nullptr) completedMs = binding.nowMs(binding.timeUser);
  if (refused) return {status, false, completedMs};
  if (status.ok()) {
    incrementSaturating(health.totalSuccess);
    health.consecutiveFailures = 0;
    health.state = DriverState::READY;
    health.lastSuccessMs = completedMs.value_or(0);
    health.lastSuccessMsValid = completedMs.has_value();
  } else {
    incrementSaturating(health.totalFailures);
    incrementSaturating(health.consecutiveFailures);
    health.state = health.consecutiveFailures >= binding.offlineThreshold
                       ? DriverState::OFFLINE : DriverState::DEGRADED;
    health.lastError = status;
    health.lastErrorMs = completedMs.value_or(0);
    health.lastErrorMsValid = completedMs.has_value();
  }
  return {status, true, completedMs};
}

std::uint16_t decodeWord(const std::uint8_t* bytes) {
  return static_cast<std::uint16_t>((static_cast<std::uint16_t>(bytes[0]) << 8) | bytes[1]);
}

Status checkWrite(Model model, std::uint8_t pointer, std::uint16_t value, WriteAccess access) {
  switch (command::accessFor(model, pointer)) {
    case command::Access::INVALID:
      return Status::Error(Err::INVALID_PARAM, "Unmapped register pointer");
    case command::Access::OBSERVE:
      return Status::Error(Err::UNSUPPORTED, "Register writes are prohibited");
    case command::Access::PROTECTED_WORD:
      if (access.purpose != WritePurpose::LOCKED_SCRATCH || pointer == command::eepromUnlock ||
          !(findModelDescriptor(model)->capabilities.traceabilityMask & (1u << pointer))) {
        return Status::Error(Err::UNSUPPORTED, "Register writes are prohibited");
      }
      break;
    case command::Access::STABLE_CONFIG:
      if (access.purpose == WritePurpose::ONE_SHOT) {
        if ((value & command::modeMask) != command::modeMask ||
            (value & ~(command::stableConfigMask | command::modeMask)) != 0) {
          return Status::Error(Err::INVALID_PARAM, "Expected one-shot CONFIG command");
        }
      } else if (access.purpose == WritePurpose::ADDRESSED_RESET) {
        if (!findModelDescriptor(model)->capabilities.hasAddressedReset) {
          return Status::Error(Err::UNSUPPORTED, "Model has no addressed reset");
        }
        if ((value & ~command::stableConfigMask) != command::softReset) {
          return Status::Error(Err::INVALID_PARAM, "Expected stable CONFIG fields and Soft_Reset");
        }
      } else if (access.purpose != WritePurpose::STABLE_CONFIG || (value & ~command::stableConfigMask) != 0) {
        return Status::Error(Err::INVALID_PARAM, "Expected canonical stable CONFIG fields");
      }
      break;
    case command::Access::GUARDED_LIMIT:
      if (access.purpose != WritePurpose::LIMIT) {
        return Status::Error(Err::INVALID_PARAM, "Expected limit write");
      }
      break;
    case command::Access::GUARDED_OFFSET:
      if (access.purpose != WritePurpose::MANAGED_OFFSET) {
        return Status::Error(Err::INVALID_PARAM, "Expected managed offset write");
      }
      break;
  }
  if (!access.startupReady || !access.lockedIdle) {
    return Status::Error(Err::INVALID_CONFIG, "Missing startup or locked-idle write guard");
  }
  return Status::Ok();
}

}  // namespace

Status checkParticipants(TMP11x* const* list, std::size_t count) noexcept {
  if (!list || !count) return Status::Error(Err::INVALID_PARAM, "Missing segment participants");
  for (std::size_t i = 0; i < count; ++i) {
    const auto* device = list[i];
    if (!device) return Status::Error(Err::INVALID_PARAM, "Null segment participant");
    if (!device->isBound()) return Status::Error(Err::NOT_BOUND, "Unbound segment participant");
    if (device->operationActive() || device->resultPending()) {
      return Status::Error(Err::BUSY, "Operation or result owns a segment participant");
    }
  }
  return Status::Ok();
}

TransferResult receiveAlertResponse(const Config& binding, std::uint32_t remainingMs,
                                    std::uint8_t& raw, std::size_t& received) {
  const auto grant = std::min(binding.i2cTimeoutMs, remainingMs);
  received = 0;
  auto status = binding.i2cReceive(0x0C, &raw, 1, received, grant, binding.i2cUser);
  if (status.ok() && received != 1) {
    status = Status::Error(Err::I2C_SHORT_TRANSFER, "Expected one alert response byte");
  }
  return {normalizeCallbackStatus(status), true, binding.nowMs(binding.timeUser)};
}

TransferResult writeGeneralCallReset(const Config& binding, std::uint32_t remainingMs) {
  const std::uint8_t reset = 0x06;
  const auto grant = std::min(binding.i2cTimeoutMs, remainingMs);
  const auto status = binding.i2cGeneralCall(0x00, &reset, 1, grant, binding.i2cUser);
  const bool refused = status.is(Err::I2C_NOT_STARTED);
  return {refused ? status : normalizeCallbackStatus(status), !refused, binding.nowMs(binding.timeUser)};
}

Status RegisterTransport::authorizeJobTransfer(std::uint32_t& remainingMs) const {
  if (!inJob()) return Status::Ok();
  auto& job = owner->_job;
  job.budget.advance(binding.nowMs(binding.timeUser));
  remainingMs = std::min(remainingMs, job.budget.remainingMs);
  if (!remainingMs) return OperationBudget::timeout;
  if (!job.transferAvailable) return OperationBudget::workLimit;
  job.transferAvailable = false;
  return Status::Ok();
}

TransferResult RegisterTransport::receiveTemperature(std::uint16_t& out) const {
  if (!binding.i2cReceive || binding.receiveScope == ReceiveScope::ALERT_RESPONSE_ONLY) {
    return {Status::Error(Err::UNSUPPORTED, "Retained TEMP receive unavailable"), false};
  }
  if (!tempSelected || !*tempSelected) {
    return {Status::Error(Err::MEASUREMENT_NOT_READY, "Select TEMP with an acquisition first"), false};
  }
  std::uint8_t bytes[2]{};
  std::size_t received = 0;
  auto status = binding.i2cReceive(binding.i2cAddress, bytes, sizeof(bytes), received,
                                   binding.i2cTimeoutMs, binding.i2cUser);
  if (status.ok() && received != sizeof(bytes)) {
    status = Status::Error(Err::I2C_SHORT_TRANSFER, "Expected two TEMP bytes");
  }
  const auto result = callbackResult(*this, status, false);
  if (result.status.ok()) out = decodeWord(bytes);
  return result;
}

TransferResult readFrame(RegisterTransport transport, const std::uint8_t* tx, std::size_t txLen,
                         std::uint8_t* rx, std::size_t rxLen, std::uint32_t remainingMs) {
  const auto& binding = transport.binding;
  const auto admission = admitTransfer(binding, remainingMs);
  if (!admission.ok()) return {admission, false};
  if (tx == nullptr || txLen != 1 || rx == nullptr || rxLen != 2) {
    return {Status::Error(Err::INVALID_PARAM, "Expected one pointer and two receive bytes"), false};
  }
  if (command::accessFor(binding.model, tx[0]) == command::Access::INVALID) {
    return {Status::Error(Err::INVALID_PARAM, "Unmapped register pointer"), false};
  }

  std::uint8_t scratch[2]{};
  const auto allowed = transport.authorizeJobTransfer(remainingMs);
  if (!allowed.ok()) return {allowed, false};
  const auto grant = std::min(binding.i2cTimeoutMs, remainingMs);
  const auto status = binding.i2cWriteRead(binding.i2cAddress, tx, txLen, scratch,
                                           sizeof(scratch), grant, binding.i2cUser);
  const auto result = callbackResult(transport, status, false);
  if (transport.inJob()) Operations{*transport.owner}.recordRead(tx[0], decodeWord(scratch), result);
  if (result.status.ok()) {
    rx[0] = scratch[0];
    rx[1] = scratch[1];
  }
  return result;
}

TransferResult writeFrame(RegisterTransport transport, const std::uint8_t* tx, std::size_t txLen,
                          WriteAccess access, std::uint32_t remainingMs) {
  const auto& binding = transport.binding;
  const auto admission = admitTransfer(binding, remainingMs);
  if (!admission.ok()) return {admission, false};
  if (tx == nullptr || txLen != 3) {
    return {Status::Error(Err::INVALID_PARAM, "Expected a pointer and two data bytes"), false};
  }
  const auto value = decodeWord(tx + 1);
  auto write = binding.i2cWrite;
  if (access.purpose == WritePurpose::SESSION_UNLOCK || access.purpose == WritePurpose::SESSION_PROGRAM) {
    if (!ProgramSteps::allows(transport, access, tx[0], value)) {
      return {Status::Error(Err::EEPROM_UNSAFE, "Frame outside active programming step"), false};
    }
    write = binding.i2cSessionWrite;
  } else {
    if (transport.hasSession()) {
      return {Status::Error(Err::EEPROM_UNSAFE, "Session forbids ordinary and scratch writes"), false};
    }
    const auto permission = checkWrite(binding.model, tx[0], value, access);
    if (!permission.ok()) return {permission, false};
    if (access.purpose == WritePurpose::LOCKED_SCRATCH) write = binding.i2cScratchWrite;
  }
  if (!write) return {Status::Error(Err::UNSUPPORTED, "Missing dedicated write callback"), false};

  const auto allowed = transport.authorizeJobTransfer(remainingMs);
  if (!allowed.ok()) return {allowed, false};
  const auto grant = std::min(binding.i2cTimeoutMs, remainingMs);
  const auto status = write(binding.i2cAddress, tx, txLen, grant, binding.i2cUser);
  const auto result = callbackResult(transport, status, true);
  if (transport.inJob()) Operations{*transport.owner}.recordWrite(result);
  return result;
}

TransferResult readWord(RegisterTransport transport, std::uint8_t pointer, std::uint16_t& out,
                        std::uint32_t remainingMs) {
  std::uint8_t bytes[2]{};
  const auto result = readFrame(transport, &pointer, 1, bytes, sizeof(bytes), remainingMs);
  if (result.status.ok()) out = decodeWord(bytes);
  return result;
}

TransferResult writeWord(RegisterTransport transport, std::uint8_t pointer, std::uint16_t value,
                         WriteAccess access, std::uint32_t remainingMs) {
  const std::uint8_t bytes[] = {pointer, static_cast<std::uint8_t>(value >> 8),
                                static_cast<std::uint8_t>(value & 0xFF)};
  return writeFrame(transport, bytes, sizeof(bytes), access, remainingMs);
}

}  // namespace TMP11x::detail
