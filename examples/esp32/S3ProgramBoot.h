#pragma once

#include "S3ProgramStorage.h"

namespace tmp11x_cli {

/// One pre-console exchange on an exclusive owner transport. The application
/// supplies a fresh nonzero nonce, the independent binding and any first-use
/// permission. Keep this object alive until console teardown.
class S3ProgramBoot {
 public:
  using Enrollment = S3ProgramStorage::Enrollment;
  S3ProgramBoot(std::uint64_t nonce, std::string_view unit, TMP11x::Model model,
                Enrollment enrollment = Enrollment::UNKNOWN);

  /// Empty for an invalid local binding. Send the entire line before receiving.
  std::string_view challenge() const { return frame_; }

  /// Consume one complete LF-terminated frame, at most 257 bytes. On timeout,
  /// truncation or rejection abandon this boot. Never run the CLI on failure.
  ProgramStorage accept(std::string_view line, std::uint64_t& session);

 private:
  S3ProgramStorage storage_;
  char unit_[65]{};
  TMP11x::Model model_;
  Enrollment enrollment_;
  char frame_[128]{};
  std::size_t bodySize_{};
};

}  // namespace tmp11x_cli
