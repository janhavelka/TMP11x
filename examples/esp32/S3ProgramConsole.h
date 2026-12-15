#pragma once

#include "ObservationProfile.h"
#include "S3ProgramExchange.h"
#include <type_traits>

#if !CONFIG_IDF_TARGET_ESP32S3 || !TMP11X_CLI_DIRECT_PROGRAM
#error "Only the dedicated direct PROGRAM owner can start this S3 console"
#endif

namespace tmp11x_cli {

/// One S3 boot, one direct sensor. Keep in application storage. The board
/// owns the exclusive port, controller and clock until after destruction.
class S3ProgramConsole {
 public:
  using State = S3ProgramExchange::State;
  using Enrollment = S3ProgramExchange::Enrollment;
  static constexpr std::uint8_t address = 0x4B;
  static constexpr std::uint32_t hz = 100000;

  /// Metadata supplies the firmware, build and optional microsecond clock.
  /// Both clocks use metadata.user. No incoming binding or session is used.
  S3ProgramConsole(Platform metadata, TMP11x::NowMsFn nowMs, std::uint64_t nonce,
                   std::string_view unit, TMP11x::Model model, Enrollment permission = Enrollment::UNKNOWN)
      : exchange_(nowMs ? nowMs(metadata.user) : 0, nonce, unit, model, permission),
        metadata_(metadata), nowMs_(nowMs) {}

  /// Call until terminal. Only after matching owner history, open the sole
  /// address without transferring bytes. Return a fresh WireTransport or
  /// IDF Transport pointer, or nullptr on failure. Never retry on this boot.
  template<class Port, class Open>
  State start(Port& port, Open open) {
    if (state_ != State::WAITING) return state_;
    if (!nowMs_) return state_ = State::FAILED;
    const auto now = [this] { return nowMs_(metadata_.user); };
    const auto state = exchange_.turn(port, now);
    if (state != State::ADMITTED) return state_ = state;

    tmp11x_example::BusFrames frames{};
    frames.sessionWrite = true;
    auto* bus = open(address, hz, exchange_.session(), frames);
    if (!bus || !bus->freshSession(hz, exchange_.session())) return state_ = State::FAILED;
    using Transport = std::remove_pointer_t<decltype(bus)>;
    binding_.model = exchange_.model();
    binding_.i2cAddress = address;
    binding_.i2cUser = bus;
    binding_.nowMs = nowMs_;
    binding_.timeUser = metadata_.user;
    binding_.i2cTimeoutMs = 1000;
    Transport::configure(binding_);
    if (!device_.bind(binding_).ok() || !device_.invalidateDeviceState().ok()) return state_ = State::FAILED;

    Platform platform{};
    platform.protocol = Protocol::V2;
    platform.target = "esp32s3";
    platform.firmware = metadata_.firmware;
    platform.build = metadata_.build;
    platform.busHz = hz;
    platform.session = exchange_.session();
    platform.programStorage = exchange_.storage();
    platform.discoveryBinding = &binding_;
    platform.bindMask = platform.discoverMask = 8;
    // Same exact model and address on rebind. Keep the original callbacks.
    platform.user = this;
    platform.counters = [](void* owner) {
      auto* transport = static_cast<Transport*>(static_cast<S3ProgramConsole*>(owner)->binding_.i2cUser);
      return ObservationProfile::counters(transport->snapshot(), 0);
    };
    if (metadata_.nowUs) {
      platform.nowUs = [](void* owner) {
        const auto& meta = static_cast<S3ProgramConsole*>(owner)->metadata_;
        return meta.nowUs(meta.user);
      };
      platform.resolutionUs = metadata_.resolutionUs;
    }
    cli_.emplace(device_, platform);
    return state_ = State::ADMITTED;
  }

  /// Pass to CliConsole only after start admits this boot. The initial
  /// session record includes driver restoration status for pending plans.
  Cli* processor() { return cli_ ? &*cli_ : nullptr; }

 private:
  S3ProgramExchange exchange_;
  const Platform metadata_;
  const TMP11x::NowMsFn nowMs_;
  State state_{State::WAITING};
  TMP11x::Config binding_{};
  TMP11x::TMP11x device_;
  std::optional<Cli> cli_;
};

}  // namespace tmp11x_cli
