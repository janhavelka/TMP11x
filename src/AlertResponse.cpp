#include <array>
#include <bitset>
#include <optional>

#include "DeviceEvidence.h"
#include "OperationBudget.h"

namespace TMP11x {
namespace {

// Resolve all aliases before the first receive. Even a failed receive with
// no bytes can affect any one of the four physical addresses on this route.
using Routes = std::array<std::optional<AlertPinEffect>, 4>;

Routes resolveRoutes(TMP11x* const* list, std::size_t count) noexcept {
  Routes routes{};
  for (std::size_t i = 0; i < count; ++i) {
    auto& route = routes[list[i]->identityInfo().i2cAddress - 0x48];
    const auto effect = detail::DeviceEvidence{*list[i]}.alertPinEffect();
    route = route && *route != effect ? AlertPinEffect::UNSPECIFIED : effect;
  }
  return routes;
}

}  // namespace

AlertScanResult scanAlertResponses(const Config& transport, TMP11x* const* participants, std::size_t count,
                                   AlertResponse* responses, std::size_t capacity) {
  if (!transport.i2cReceive || transport.receiveScope == ReceiveScope::RETAINED_TEMP_ONLY)
    return {Status::Error(Err::UNSUPPORTED, "Alert response receive unavailable")};
  if (transport.receiveScope > ReceiveScope::RETAINED_TEMP_ONLY)
    return {Status::Error(Err::INVALID_CONFIG, "Invalid receive scope")};
  if (!responses || !capacity) return {Status::Error(Err::INVALID_PARAM, "Missing alert response storage")};
  if (!detail::isValidInterval(transport.i2cTimeoutMs)) {
    return {Status::Error(Err::INVALID_CONFIG, "Invalid alert response timeout")};
  }
  const auto timing = detail::OperationBudget::validateTiming(transport);
  if (!timing.ok()) return {timing};
  detail::OperationBudget budget;
  budget.start(transport, transport.operationTimeoutMs);
  if (count) {
    const auto admission = detail::checkParticipants(participants, count);
    if (!admission.ok()) return {admission};
    for (std::size_t i = 0; i < count; ++i) {
      if (detail::DeviceEvidence{*participants[i]}.possiblyProgramming()) {
        return {Status::Error(Err::EEPROM_UNSAFE, "Programming participant needs idle proof")};
      }
    }
  }

  const auto routes = resolveRoutes(participants, count);
  AlertScanResult result{};
  const auto finish = [&](AlertScanStop stop, Status status) {
    result.stop = stop;
    result.status = status;
    return result;
  };
  std::bitset<128> seen;
  while (result.callbackCount < capacity) {
    const auto grant = budget.beforeDispatch(transport.nowMs(transport.timeUser));
    if (!grant.ok()) return finish(AlertScanStop::DEADLINE, grant);
    std::uint8_t raw = 0;
    const auto transfer = detail::receiveAlertResponse(transport, budget.remainingMs, raw, result.lastReceived);
    ++result.callbackCount;
    result.lastTransferStatus = transfer.status;
    const auto status = budget.finishTransfer(transfer);
    const bool empty = transfer.status.is(Err::I2C_NACK_ADDR) && result.lastReceived == 0;

    // Retain even late and failed observations before resolving the deadline.
    AlertResponse reply{raw, transfer.status.ok()};
    if (result.lastReceived) {
      if (isValidAddress(reply.address())) {
        const auto route = routes[reply.address() - 0x48];
        reply.listed = route.has_value();
        if (route && reply.transferOk) reply.pinEffect = *route;
      }
      responses[result.responseCount++] = reply;
    }
    for (std::size_t i = 0; i < count; ++i) {
      auto& device = *participants[i];
      if (!transfer.status.ok()) device.invalidateRetainedPointer();
      const auto address = device.identityInfo().i2cAddress;
      const bool match = result.lastReceived && address == reply.address();
      if (match || (!transfer.status.ok() && !empty)) {
        detail::DeviceEvidence{device}.observeAlertResponse(match ? &reply : nullptr, *routes[address - 0x48]);
      }
    }
    if (status.is(Err::OPERATION_TIMEOUT)) return finish(AlertScanStop::DEADLINE, status);
    if (empty) return finish(AlertScanStop::ADDRESS_NACK, Status::Ok());
    if (!status.ok()) return finish(AlertScanStop::INDETERMINATE, status);
    if (seen[reply.address()]) {
      return finish(AlertScanStop::REPEATED_ADDRESS, Status::Error(Err::WORK_LIMIT, "Repeated alert responder"));
    }
    seen[reply.address()] = true;
  }
  return finish(AlertScanStop::WORK_LIMIT, Status::Error(Err::WORK_LIMIT, "Alert response capacity reached"));
}

}  // namespace TMP11x
