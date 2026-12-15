#pragma once

#include "OperationBudget.h"

namespace TMP11x::detail {

// One synchronous addressed reset. The command and subsequent observations
// share the deadline established during preflight.
struct Reset {
  explicit Reset(TMP11x& device) noexcept : _device(device) {}
  Reset(TMP11x& device, ResetEvidence& preflight) noexcept : _device(device), _unverified(&preflight) {}
  Reset(const Reset&) = delete;
  Reset& operator=(const Reset&) = delete;

  Status run();

 private:
  Status readGuard(std::uint32_t delayUs = 0);
  Status identifyAndGuard();
  Status readCommandInput(std::uint16_t& stableWord);
  Status issueCommand();
  Status readProfile();
  TMP11x& _device;
  ResetEvidence* _unverified{};  // Only resetUnverified uses observed CONFIG and ends at issuance.
  OperationBudget _budget;
};

}  // namespace TMP11x::detail
