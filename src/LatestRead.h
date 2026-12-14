#pragma once

#include "RegisterTransport.h"

namespace TMP11x::detail {

// One TEMP (0x00) observation. A complete raw word acknowledges DATA_READY,
// including at expiry. An attempted transfer without a word may have consumed
// readiness. With no attempt there was no read effect or physical outcome.
struct LatestReadResult {
  Status status;
  TransferResult transfer;
  std::optional<std::uint16_t> raw;
};

// Borrow the binding and cache for one owner-serialized read after admission.
struct LatestRead {
  explicit LatestRead(TMP11x& device) noexcept;

  ConfigTrust trust;
  std::uint32_t generation;
  std::optional<Sample>& cache;

  LatestReadResult read(Sample& out, OperationBudget* budget = nullptr,
                        ReadKind kind = ReadKind::LATEST) const;
  Status readRetained(Sample& out) const;

 private:
  LatestReadResult finish(Sample& out, const TransferResult& transfer, std::uint16_t raw,
                          OperationBudget* budget, ReadKind kind) const;
  TMP11x& _device;
};

}  // namespace TMP11x::detail
