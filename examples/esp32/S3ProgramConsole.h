#pragma once

#include "CliConsole.h"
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
  static constexpr std::uint8_t address = 0x4B;
  static constexpr std::uint32_t hz = 100000;

  /// Metadata supplies the S3 profile target, firmware, build and optional microsecond clock.
  /// Both clocks use metadata.user. Only the local assignment can select
  /// the unit, exact BOM and whether first use is permitted on this boot.
  S3ProgramConsole(Platform metadata, TMP11x::NowMsFn nowMs, std::uint64_t nonce)
      : S3ProgramConsole(metadata, nowMs, nonce, S3ProgramStorage::assignment()) {}

  /// Call until terminal. Only after matching owner history, open the sole
  /// address without transferring bytes. Return a fresh WireTransport or
  /// IDF Transport pointer, or nullptr on failure. Never retry on this boot.
  template<class Port, class Open>
  State start(Port& port, Open open) {
    if (port_ && port_ != &port) return state_ = State::FAILED;
    if (state_ != State::WAITING) return state_;
    port_ = &port;
    if (!nowMs_ || !metadata_.target || std::string_view(metadata_.target) != "esp32s3") return state_ = State::FAILED;
    const auto now = [this] { return nowMs_(metadata_.user); };
    const auto state = exchange_.turn(port, now);
    if (state != State::ADMITTED) return state_ = state;
    if (!port.readyForOutput()) return state_ = State::FAILED;

    tmp11x_example::BusFrames frames{};
    frames.sessionWrite = true;
    frames.generalCallReset = TMP11X_CLI_PROGRAM_RESET;
    auto* bus = open(address, hz, exchange_.session(), frames);
    if (!bus || !bus->freshSession(hz, exchange_.session(), TMP11X_CLI_PROGRAM_RESET) ||
        !port.readyForOutput()) return state_ = State::FAILED;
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
    platform.target = metadata_.target;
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

  /// Service the admitted stream. A transport failure retires this boot,
  /// even if the host reconnects while a command or reply is pending.
  template<class Port>
  bool turn(Port& port) {
    if (state_ != State::ADMITTED) return false;
    if (port_ != &port || (cli_->pending() && !port.readyForOutput()) || !console_.turn(*cli_, port)) {
      state_ = State::FAILED;
      return false;
    }
    return true;
  }

  bool pending() const { return state_ == State::ADMITTED && cli_->pending(); }
  std::optional<std::uint32_t> traceWaitUs() const {
    return state_ == State::ADMITTED ? cli_->traceWaitUs() : std::nullopt;
  }

 private:
  S3ProgramConsole(Platform metadata, TMP11x::NowMsFn nowMs, std::uint64_t nonce,
                   const S3ProgramStorage::Assignment& local)
      : exchange_(nowMs ? nowMs(metadata.user) : 0, nonce, local.unit, local.model, local.permission),
        metadata_(metadata), nowMs_(nowMs) {}

  S3ProgramExchange exchange_;
  const Platform metadata_;
  const TMP11x::NowMsFn nowMs_;
  const void* port_{};
  State state_{State::WAITING};
  TMP11x::Config binding_{};
  TMP11x::TMP11x device_;
  std::optional<Cli> cli_;
  CliConsole console_;
};

}  // namespace tmp11x_cli
