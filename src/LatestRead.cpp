#include "LatestRead.h"

#include "DeviceEvidence.h"
#include "TMP11x/CommandTable.h"
#include "TMP11x/Temperature.h"

namespace TMP11x::detail {

LatestRead::LatestRead(TMP11x& device) noexcept
    : trust(device._live.trust), generation(device._live.profileGeneration),
      cache(device._lastSample), _device(device) {}

LatestReadResult LatestRead::read(Sample& out, OperationBudget* budget, ReadKind kind) const {
  const auto transport = RegisterTransport::tracked(_device);
  const auto& binding = transport.binding;
  auto remaining = binding.i2cTimeoutMs;
  if (budget) {
    if (binding.nowMs == nullptr) {
      const auto status = Status::Error(Err::CLOCK_REQUIRED, "Timed read requires a clock");
      return {status, {status, false}, std::nullopt};
    }
    // Transport authorization must count from this reading, even across wrap.
    budget->advance(binding.nowMs(binding.timeUser));
    remaining = budget->remainingMs;
  }

  std::uint16_t raw = 0;
  const auto transfer = readWord(transport, command::temperature, raw, remaining);
  return finish(out, transfer, raw, budget, kind);
}

Status LatestRead::readRetained(Sample& out) const {
  std::uint16_t raw = 0;
  const auto transfer = RegisterTransport::tracked(_device).receiveTemperature(raw);
  return finish(out, transfer, raw, nullptr, ReadKind::LATEST).status;
}

LatestReadResult LatestRead::finish(Sample& out, const TransferResult& transfer, std::uint16_t raw,
                                    OperationBudget* budget, ReadKind kind) const {
  const auto& binding = _device._config;
  DeviceEvidence{_device}.observeTemperature(transfer);
  LatestReadResult result{transfer.status, transfer, std::nullopt};
  if (transfer.status.ok()) result.raw = raw;
  if (budget && transfer.attempted && budget->finishTransfer(transfer).is(Err::OPERATION_TIMEOUT)) {
    result.status = Status::Error(Err::OPERATION_TIMEOUT, "TEMP read reached the operation deadline");
  }
  if (!result.status.ok()) return result;

  Sample sample{};
  sample.acquisitionKind = kind;
  sample.freshConversion = kind != ReadKind::LATEST;
  sample.raw = raw;
  sample.counts = temperature::decodeCounts(raw);
  sample.celsius = temperature::toCelsius(sample.counts);
  sample.timestampValid = transfer.completedMs.has_value();
  sample.observedAtMs = transfer.completedMs.value_or(0);
  sample.configTrust = trust;
  sample.profileGeneration = generation;
  if (command::accessFor(binding.model, command::offset) != command::Access::GUARDED_OFFSET) {
    sample.offset.state = OffsetState::UNAVAILABLE;
  } else if (sample.freshConversion && _device._live.offset) {
    const auto state = binding.settings.managedOffsetCounts ? OffsetState::VERIFIED_MANAGED
                                                           : OffsetState::OBSERVED_UNMANAGED;
    sample.offset = {state, _device._live.offset->counts, true};
  }
  // The job owner checks time once more after this step before publishing.
  if (!_device.operationActive()) _device.publishSample(sample);
  out = sample;
  return result;
}

}  // namespace TMP11x::detail
