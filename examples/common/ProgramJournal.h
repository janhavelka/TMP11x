#pragma once

#include <TMP11x/TMP11x.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace tmp11x_cli {

/// Versioned, fixed-size owner record. Contains no native object representations.
using ProgramBytes = std::array<std::uint8_t, 208>;

/// Exclusive owner of one direct target. Keep the label and context alive
/// and unchanged throughout the boot. Callbacks are synchronous and bus-silent.
struct ProgramStorage {
  std::string_view unit{};  ///< Owner-assigned physical unit label, independent of the sensor ID.
  void* context{};
  /// Read the exact stored length and an independently trusted latest generation.
  /// Return zero on loss, uncertainty or a missing generation.
  std::size_t (*read)(void*, ProgramBytes&, std::uint64_t& generation){};
  /// Compare the previous generation and atomically persist bytes and the next
  /// generation. Return true only after durable commit. Never fall back to an
  /// older record after interruption. An uncertain commit must fail closed.
  bool (*replace)(void*, std::uint64_t previous, const ProgramBytes&){};
};

/// Reboot interlock for the direct PROGRAM console. Endurance reservations
/// and per-write evidence remain the responsibility of the external owner.
class ProgramJournal {
 public:
  enum class State : std::uint8_t { UNKNOWN, CLEAN, DISPATCH, PENDING };

  /// Provision generation one only for an independently established clean
  /// unit. The CLI never initializes storage on boot or repairs missing data.
  static ProgramBytes initial(std::string_view unit, TMP11x::Model model);

  struct Envelope {
    State state{};
    std::uint64_t session{};
    std::uint32_t token{}, firstPoll{}, resultRequest{};
  };

  /// Validate a stored envelope against its owner and slot. The driver
  /// must still validate a pending plan before any use on a new boot.
  static Envelope inspect(ProgramBytes bytes, std::string_view unit, TMP11x::Model model,
                          std::uint64_t generation);

  /// Read before bus use. Only PENDING supplies a plan for driver validation.
  State open(ProgramStorage storage, TMP11x::Model model, std::uint64_t session,
             TMP11x::ProgramPlan& plan, std::uint32_t& resultRequest);
  bool current() const;
  std::uint64_t generation() const { return generation_; }
  State state() const { return state_; }
  bool confirm(std::uint32_t token, std::uint32_t request);
  bool retrieved(std::uint32_t token, std::uint32_t request, const TMP11x::ProgramPlan& plan);
  bool verified();

 private:
  bool commit(State next, std::uint32_t request = 0, const TMP11x::ProgramPlan* plan = nullptr);
  ProgramStorage storage_{};
  ProgramBytes saved_{};
  TMP11x::Model model_{};
  std::uint64_t generation_{}, session_{};
  std::uint32_t token_{}, firstPoll_{};
  State state_{State::UNKNOWN};
};

}  // namespace tmp11x_cli
