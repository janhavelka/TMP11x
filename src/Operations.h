#pragma once

#include "RegisterTransport.h"

namespace TMP11x::detail {

// Private interface shared by the owner slot and register phase engines.
// A step does bounded local work and at most one tracked sensor callback.
struct Operations {
  TMP11x& device;
  explicit Operations(TMP11x& owner) noexcept : device(owner) {}

  Status admit(OperationKind kind, ReadKind readKind, const Config& candidate, std::uint32_t timeoutMs,
               TMP11x::OperationStep step, OperationToken& token);
  const SensorSettings& staged() const noexcept { return device._job.staged; }
  Status waitForUs(std::uint32_t durationUs) noexcept { return device._job.budget.waitForUs(durationUs); }
  void stageSample(const Sample& sample) noexcept { device._job.result.sample = sample; }

  // Invoked only by the active job's tracked transport, at the physical callback boundary.
  void recordRead(std::uint8_t pointer, std::uint16_t raw, const TransferResult& transfer) noexcept;
  void recordWrite(const TransferResult& transfer) noexcept;

 private:
  void recordCallback(const TransferResult& transfer) noexcept;
};

}  // namespace TMP11x::detail
