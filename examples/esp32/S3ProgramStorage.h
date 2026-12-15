#pragma once

#include "ProgramJournal.h"
#include <esp_partition.h>

namespace tmp11x_cli {

/// One exclusive, serialized owner of the direct S3 PROGRAM partition.
/// Keep the owner alive until the console and all its callbacks have retired.
class S3ProgramStorage {
 public:
  S3ProgramStorage() = default;
  ~S3ProgramStorage();
  S3ProgramStorage(const S3ProgramStorage&) = delete;
  S3ProgramStorage& operator=(const S3ProgramStorage&) = delete;

  enum class Enrollment { UNKNOWN, VERIFIED_CLEAN_FIRST_USE };

  struct Assignment {
    char unit[65]{};
    TMP11x::Model model{};
    Enrollment permission{Enrollment::UNKNOWN};
  };

  /// Read the independent local assignment and single-use first enrollment
  /// record. An empty label forbids even sending a challenge.
  static Assignment assignment();

  /// Separate owner operation for a never-enrolled unit on blank media.
  /// Never call at startup, to replace lost history or after a failed open.
  static bool provision(std::string_view unit, TMP11x::Model model, Enrollment evidence);

  /// Supply the independently established latest generation on every boot.
  /// Never derive it from flash. Zero or uncertain history must stay blocked.
  ProgramStorage open(std::string_view unit, TMP11x::Model model, std::uint64_t latest);

 private:
  using State = ProgramJournal::State;
  bool claim(std::string_view unit, TMP11x::Model model, Enrollment permission);
  bool scan(std::size_t latest);
  bool current() const;
  bool append(const ProgramBytes& next);
  static std::size_t read(void* owner, ProgramBytes& out, std::uint64_t& generation);
  static bool replace(void* owner, std::uint64_t previous, const ProgramBytes& next);

  const esp_partition_t* partition_{};
  std::array<char, 65> label_{};
  TMP11x::Model model_{};
  std::size_t generation_{};
  ProgramBytes saved_{};
  ProgramJournal::Envelope head_{};
  bool live_{};
};

}  // namespace tmp11x_cli
