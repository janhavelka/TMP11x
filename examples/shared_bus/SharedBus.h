#pragma once

#include "../esp_idf/basic/main/IdfTransport.h"
#include <TMP11x/Config.h>
#if TMP11X_WITH_TMP1X2
#include <TMP1x2/Config.h>
#endif

namespace tmp11x_shared {

struct Endpoint {
  std::uint8_t address;
  int channel;  // -1 for a device on the root bus, otherwise one TCA9548A channel.
};

inline bool validTopology(Endpoint first, const Endpoint* second, int muxAddress) {
  if (muxAddress != -1 && (muxAddress < 0x70 || muxAddress > 0x77)) return false;
  const auto valid = [muxAddress](Endpoint e) {
    return TMP11x::isValidAddress(e.address) &&
           (e.channel == -1 || (muxAddress != -1 && e.channel >= 0 && e.channel <= 7));
  };
  if (!valid(first)) return false;
  if (!second) return true;
  if (!valid(*second)) return false;
  // Root devices stay visible when a downstream channel is selected.
  return first.address != second->address ||
         (first.channel >= 0 && second->channel >= 0 && first.channel != second->channel);
}

/// One application task owns the mux and every device on this HP master.
/// Hardware, the bus and each callback binding outlive every poll and SDK IRQ.
template<class Hardware>
class SharedBus {
  using Transport = tmp11x_idf::Transport<Hardware>;
  using Status = TMP11x::Status;
  using Err = TMP11x::Err;
  using Attempts = tmp11x_idf::Attempts;
  using Handle = typename Hardware::Handle;
  static constexpr auto chip = tmp11x_idf::timing::Chip::p4;

 public:
  static constexpr std::uint32_t clockHz = 100000;
  static constexpr std::uint32_t muxBudgetMs = 250;

  SharedBus(Hardware& hardware, int muxAddress, std::uint64_t session)
      : hardware_(hardware), muxAddress_(muxAddress), transport_(hardware, chip, clockHz, session) {}
  Attempts snapshot() const { return transport_.snapshot(); }
  int muxAddress() const { return muxAddress_; }

  /// Notify the owner of a foreign selection or lost mux continuity before the next callback.
  void invalidateRoute() { selectedChannel_ = unknownChannel; }
  /// A failed or late target transfer permanently retires the transport and its route.
  bool routeSelected(int channel) const {
    return !transport_.retired() && selectedChannel_ != unknownChannel && selectedChannel_ == channel;
  }

  class Binding {
   public:
    Binding(SharedBus& bus, Endpoint endpoint) : bus_(bus), endpoint_(endpoint) {}
    Binding(const Binding&) = delete;
    Binding& operator=(const Binding&) = delete;

    std::uint32_t nowMs() const {
      return static_cast<std::uint32_t>(bus_.hardware_.nowUs() / 1000);
    }

    TMP11x::Config tmp117Config() & {
      TMP11x::Config c{};
      c.model = TMP11x::Model::TMP117;
      setBusAndClock(c);
      c.i2cWrite = [](auto a, auto tx, auto n, auto ms, void* ctx) {
        return write(a, tx, n, ms, ctx, Transport::tmp117Writable);
      };
      c.i2cWriteRead = [](auto a, auto tx, auto n, auto rx, auto m, auto ms, void* ctx) {
        return read(a, tx, n, rx, m, ms, ctx, Transport::tmp117Readable);
      };
      return c;
    }

#if TMP11X_WITH_TMP1X2
    TMP1x2::Config tmp102Config() & {
      TMP1x2::Config c{};
      c.model = TMP1x2::Model::TMP102;
      setBusAndClock(c);
      c.i2cWrite = [](auto a, auto tx, auto n, auto ms, void* ctx) {
        return peerStatus(write(a, tx, n, ms, ctx, [](std::uint8_t p) { return p >= 1 && p <= 3; }));
      };
      c.i2cWriteRead = [](auto a, auto tx, auto n, auto rx, auto m, auto ms, void* ctx) {
        return peerStatus(read(a, tx, n, rx, m, ms, ctx, [](std::uint8_t p) { return p <= 3; }));
      };
      return c;
    }
#endif

   private:
    template<class Config>
    void setBusAndClock(Config& c) {
      c.i2cAddress = endpoint_.address;
      c.i2cTimeoutMs = 1000;
      c.i2cUser = this;
      c.timeUser = this;
      c.nowMs = [](void* ctx) { return static_cast<Binding*>(ctx)->nowMs(); };
    }
    using Policy = bool (*)(std::uint8_t);
    static Status invalidBinding() { return Status::Error(Err::INVALID_CONFIG, "Address differs from binding"); }
    static Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t n,
                        std::uint32_t ms, void* ctx, Policy allowed) {
      auto* self = static_cast<Binding*>(ctx);
      if (!self || self->endpoint_.address != address) return invalidBinding();
      return self->bus_.transport_.writeOn(address, tx, n, ms, allowed, self->selector());
    }
    static Status read(std::uint8_t address, const std::uint8_t* tx, std::size_t n, std::uint8_t* rx,
                       std::size_t m, std::uint32_t ms, void* ctx, Policy allowed) {
      auto* self = static_cast<Binding*>(ctx);
      if (!self || self->endpoint_.address != address) return invalidBinding();
      return self->bus_.transport_.readOn(address, tx, n, rx, m, ms, allowed, self->selector());
    }
    auto selector() {
      return [this](tmp11x_idf::timing::Deadline deadline, Attempts& counts, Handle& handle) {
        return bus_.select(endpoint_, deadline, counts, handle);
      };
    }
#if TMP11X_WITH_TMP1X2
    static TMP1x2::Status peerStatus(Status status) {
      using Peer = TMP1x2::Err;
      if (status.ok()) return TMP1x2::Status::Ok();
      Peer error = Peer::I2C_ERROR;
      switch (status.code) {
        case Err::INVALID_CONFIG: error = Peer::INVALID_CONFIG; break;
        case Err::INVALID_PARAM: error = Peer::INVALID_PARAM; break;
        case Err::I2C_TIMEOUT: error = Peer::I2C_TIMEOUT; break;
        case Err::I2C_BUS: error = Peer::I2C_BUS; break;
        default: break;
      }
      return TMP1x2::Status::Error(error, status.msg, status.detail);
    }
#endif
    SharedBus& bus_;
    const Endpoint endpoint_;
  };

  Binding binding(Endpoint endpoint) { return Binding(*this, endpoint); }

 private:
  Status select(Endpoint endpoint, tmp11x_idf::timing::Deadline deadline, Attempts& counts, Handle& handle) {
    if (!validTopology(endpoint, nullptr, muxAddress_)) {
      invalidateRoute();
      return Status::Error(Err::INVALID_CONFIG, "Invalid mux topology");
    }
    handle = hardware_.device(endpoint.address);
    if (!handle) {
      invalidateRoute();
      return Status::Error(Err::INVALID_CONFIG, "Missing device handle");
    }
    if (muxAddress_ == -1 || routeSelected(endpoint.channel)) return Status::Ok();

    invalidateRoute();
    const auto start = hardware_.nowUs();
    const auto grant = std::min<std::uint64_t>(deadline.remainingUs(start) / 1000, muxBudgetMs);
    // The existing three-byte write allowance also bounds the one-byte selector frame.
    const auto sdkMs = tmp11x_idf::timing::timeoutFor(grant, chip, clockHz, false);
    if (!sdkMs) return Status::Error(Err::I2C_TIMEOUT, "Insufficient selector budget");
    mask_ = endpoint.channel < 0 ? 0 : static_cast<std::uint8_t>(1U << endpoint.channel);
    counts.increment(counts.muxWrites);
    auto status = hardware_.selectMask(&mask_, sdkMs);
    if (hardware_.nowUs() - start >= std::uint64_t(grant) * 1000)
      status = Status::Error(Err::I2C_TIMEOUT, "Mux deadline reached", status.detail);
    if (status.ok()) selectedChannel_ = endpoint.channel;
    else transport_.retire();
    return status;
  }

  static constexpr int unknownChannel = -2;
  Hardware& hardware_;
  const int muxAddress_;
  Transport transport_;
  int selectedChannel_ = unknownChannel;
  std::uint8_t mask_{};  // Persistent SDK TX storage, including after an ambiguous return.
};
}  // namespace tmp11x_shared
