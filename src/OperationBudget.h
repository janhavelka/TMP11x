#pragma once

#include "RegisterTransport.h"

namespace TMP11x::detail {

inline constexpr std::uint32_t addressedResetUs = 2000;  // Documented Soft_Reset duration.
inline constexpr std::uint32_t programWaitUs = 7000;   // Minimum wait before polling, no silicon maximum.
inline constexpr std::uint32_t startupWaitUs = 3000;     // Stable-power policy from compatible ID completion.

// OperationBudget is stored by value by both the synchronous engines and
// the owner slot. Its clock and work-limit calculations live in OperationBudget.cpp.

}  // namespace TMP11x::detail
