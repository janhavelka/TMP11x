#pragma once

#include <limits>
#include <optional>

#include "TMP11x/TMP11x.h"

namespace TMP11x::detail {

// Positive intervals below the half-range of the wrapping millisecond clock.
constexpr bool isValidInterval(std::uint32_t ms) noexcept {
  return ms > 0 && ms <= static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max());
}

Status validateTransportBinding(const Config& binding) noexcept;
// Terminal callback codes possible after a target START, including lost completion.
bool isAttemptResult(Err code) noexcept;
// Validate a nonempty list before borrowing any participants for a segment operation.
Status checkParticipants(TMP11x* const* list, std::size_t count) noexcept;
// Separate segment callbacks, never register transfers or tracked device attempts.
TransferResult writeGeneralCallReset(const Config& binding, std::uint32_t remainingMs);
TransferResult receiveAlertResponse(const Config& binding, std::uint32_t remainingMs,
                                    std::uint8_t& raw, std::size_t& received);

// Borrow the target and optional history for one owner-serialized operation.
// A bare binding selects the health-neutral transport used by diagnostics.
struct RegisterTransport {
  RegisterTransport(const Config& config, HealthSnapshot* history = nullptr) noexcept
      : binding(config), health(history) {}

  static RegisterTransport tracked(TMP11x& device) noexcept {
    RegisterTransport transport{device._config, &device._health};
    transport.tempSelected = &device._live.tempSelected;
    transport.owner = &device;
    return transport;
  }

  Status authorizeJobTransfer(std::uint32_t& remainingMs) const;
  TransferResult receiveTemperature(std::uint16_t& out) const;
  const Config& binding;
  HealthSnapshot* health;
  bool* tempSelected = nullptr;  // Tracked callbacks revoke the previous selection.
  TMP11x* owner = nullptr;
  bool inJob() const noexcept { return owner && owner->operationActive(); }
  bool hasSession() const noexcept { return owner && owner->_session.has_value(); }
};

constexpr bool isOnline(bool initialized, DriverState state) noexcept {
  return initialized && (state == DriverState::READY || state == DriverState::DEGRADED);
}

// attempted describes the sensor transaction. A refused write callback
// still consumes its owner allowance and can have a completion timestamp.
struct TransferResult {
  Status status;
  bool attempted;
  std::optional<std::uint32_t> completedMs{};  // Callback return tick for deadline accounting.
};

enum class WritePurpose { STABLE_CONFIG, LIMIT, MANAGED_OFFSET, ONE_SHOT, ADDRESSED_RESET, LOCKED_SCRATCH, SESSION_UNLOCK, SESSION_PROGRAM };

// Supplied by the typed operation owner. Both proofs belong to the current
// target and uninterrupted operation. The serializer never acquires a guard.
struct WriteAccess {
  WritePurpose purpose;
  bool startupReady;
  bool lockedIdle;
  OperationToken session{};  // The active PROGRAM job alone can supply a session frame.
};

// Borrow an owner-serialized binding for the call. Timed owners supply the
// current remaining budget; untimed observations can pass the per-callback cap.
TransferResult readWord(RegisterTransport transport, std::uint8_t pointer, std::uint16_t& out,
                        std::uint32_t remainingMs);
TransferResult writeWord(RegisterTransport transport, std::uint8_t pointer, std::uint16_t value,
                         WriteAccess access, std::uint32_t remainingMs);

// Checked frame boundary used by the word helpers. Only one complete word is
// legal. A failure leaves rx untouched, including an adapter-reported short.
TransferResult readFrame(RegisterTransport transport, const std::uint8_t* tx, std::size_t txLen,
                         std::uint8_t* rx, std::size_t rxLen, std::uint32_t remainingMs);
TransferResult writeFrame(RegisterTransport transport, const std::uint8_t* tx, std::size_t txLen,
                          WriteAccess access, std::uint32_t remainingMs);

}  // namespace TMP11x::detail
