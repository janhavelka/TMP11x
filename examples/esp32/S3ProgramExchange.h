#pragma once

#include "S3ProgramBoot.h"

#include <algorithm>

namespace tmp11x_cli {

/// One exclusive, nonblocking owner stream. Keep this object alive until
/// teardown. A failed exchange requires a fresh boot and owner decision.
class S3ProgramExchange {
 public:
  using Enrollment = S3ProgramBoot::Enrollment;
  enum class State { WAITING, ADMITTED, FAILED };

  S3ProgramExchange(std::uint32_t startMs, std::uint64_t nonce, std::string_view unit,
                    TMP11x::Model model, Enrollment permission = Enrollment::UNKNOWN)
      : boot_(nonce, unit, model, permission), start_(startMs), model_(model) {}

  /// Service at most one packet per turn. The port returns a byte count,
  /// zero for backpressure, or SIZE_MAX for loss, EOF or error. The clock
  /// advances modulo 2^32 milliseconds, including time inside callbacks.
  template<class Port, class Clock>
  State turn(Port& port, Clock nowMs) {
    if (state_ != State::WAITING) return state_;
    const auto expired = [&] { return std::uint32_t(nowMs() - start_) >= 5000; };
    const auto challenge = boot_.challenge();
    if (challenge.empty() || expired()) return fail();
    if (sent_ < challenge.size()) {
      const auto count = std::min(packet, challenge.size() - sent_);
      const std::size_t n = port.writeBytes(challenge.data() + sent_, count);
      if (n > count || expired()) return fail();
      sent_ += n;
      return state_;
    }

    // Exactly one reply. Also check for a queued suffix when LF landed
    // on a packet boundary. The owner must wait for the R2 session.
    std::uint8_t bytes[packet]{};
    const std::size_t n = port.readBytes(bytes, packet);
    if (n > packet || expired()) return fail();
    if (used_ && line_[used_ - 1] == '\n') {
      if (n) return fail();
      std::uint64_t session{};
      const auto storage = boot_.accept({line_, used_}, session);
      if (!storage.read || expired()) return fail();
      session_ = session;
      storage_ = storage;
      return state_ = State::ADMITTED;
    }
    for (std::size_t i = 0; i < n; ++i) {
      const auto byte = bytes[i];
      if (byte == '\n') {
        if (i + 1 != n) return fail();
      } else if (byte < 32 || byte > 126 || used_ == sizeof(line_) - 1) return fail();
      line_[used_++] = static_cast<char>(byte);
    }
    return state_;
  }

  /// No session or storage is published before admission.
  std::uint64_t session() const { return session_; }
  ProgramStorage storage() const { return storage_; }
  TMP11x::Model model() const { return model_; }

 private:
  State fail() { return state_ = State::FAILED; }
  static constexpr std::size_t packet = 64;
  S3ProgramBoot boot_;
  const std::uint32_t start_;
  const TMP11x::Model model_;
  State state_{State::WAITING};
  std::size_t sent_{}, used_{};
  char line_[257]{};
  std::uint64_t session_{};
  ProgramStorage storage_{};
};

}  // namespace tmp11x_cli
