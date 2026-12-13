#pragma once

#include "OperationBudget.h"

namespace TMP11x::detail {

// One synchronous addressed reset. The command and subsequent observations
// share the deadline established during preflight.
struct Reset {
  explicit Reset(TMP11x& device) noexcept : _device(device) {}
  Reset(const Reset&) = delete;
  Reset& operator=(const Reset&) = delete;

  enum class Source { VERIFIED, OBSERVED };
  Status run(Source source);

 private:
  Status awaitDispatch(std::uint32_t delayUs = 0, std::uint32_t elapsedMs = 0);
  Status readGuard(std::uint32_t delayUs = 0);
  Status identifyAndGuard();
  Status readCommandInput(std::uint16_t& stableWord);
  Status issueCommand(Source source);
  Status readProfile();
  TMP11x& _device;
  OperationBudget _budget;
};

}  // namespace TMP11x::detail
