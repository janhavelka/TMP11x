#pragma once

#include "../esp_idf/basic/main/IdfTransport.h"
#include <TMP11x/Config.h>
#include <array>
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

  SharedBus(Hardware& hardware, int muxAddress, std::uint64_t session, tmp11x_example::BusFrames enabled = {})
      : hardware_(hardware), muxAddress_(muxAddress), transport_(hardware, chip, clockHz, session, enabled) {}
  Attempts snapshot() const { return transport_.snapshot(); }
  int muxAddress() const { return muxAddress_; }

  /// Notify the owner of a foreign selection or lost mux continuity before the next callback.
  void invalidateRoute() {
    selectedChannel_ = unknownChannel;
    tempOwners_.fill(nullptr);
  }
  /// A retired transport cannot vouch for a selection.
  bool routeSelected(int channel) const {
    return !transport_.retired() && selectedChannel_ != unknownChannel && selectedChannel_ == channel;
  }

  class Binding {
   public:
    Binding(SharedBus& bus, Endpoint endpoint) : bus_(bus), endpoint_(endpoint) {}
    ~Binding() {
      for (auto& owner : bus_.tempOwners_) if (owner == this) owner = nullptr;
    }
    Binding(const Binding&) = delete;
    Binding& operator=(const Binding&) = delete;

    std::uint32_t nowMs() const {
      return static_cast<std::uint32_t>(bus_.hardware_.nowUs() / 1000);
    }

    TMP11x::Config tmp11xConfig(TMP11x::Model model) & {
      TMP11x::Config c{};
      c.model = model;
      setBusAndClock(c);
      tmp11x_example::bindFrames<Binding>(c, bus_.transport_.frames());
      return c;
    }

    TMP11x::Config tmp117Config() & { return tmp11xConfig(TMP11x::Model::TMP117); }

    static Status generalCall(std::uint8_t address, const std::uint8_t* tx, std::size_t n,
                              std::uint32_t ms, void* ctx) {
      auto* self = static_cast<Binding*>(ctx);
      if (!self) return Status::Error(Err::I2C_NOT_STARTED, "No segment binding");
      auto& bus = self->bus_;
      const auto status = bus.transport_.generalCallOn(address, tx, n, ms, self->selector(address));
      if (!status.is(Err::I2C_NOT_STARTED)) bus.tempOwners_.fill(nullptr);
      return status;
    }

    static Status receive(std::uint8_t address, std::uint8_t* rx, std::size_t len,
                          std::size_t& received, std::uint32_t ms, void* ctx) {
      received = 0;
      auto* self = static_cast<Binding*>(ctx);
      if (!self) return invalidBinding();
      auto& bus = self->bus_;
      if (!rx || !bus.transport_.frames().allowsReceive(address, len))
        return Status::Error(Err::INVALID_PARAM, "Invalid shared receive frame");
      if (address != 0x0C) {
        if (!TMP11x::isValidAddress(address) || address != self->endpoint_.address) return invalidBinding();
        // Never reselect a route to justify a receive. Even switching away
        // and back loses the original pointer evidence.
        if (bus.tempOwners_[address - 0x48] != self)
          return Status::Error(Err::I2C_BUS, "Lost TEMP route ownership");
      }
      const auto status = bus.transport_.receiveOn(address, rx, len, received, ms, self->selector(address));
      if (!status.ok()) bus.tempOwners_.fill(nullptr);
      return status;
    }

    template<TMP11x::Model model, tmp11x_example::WriteClass kind = tmp11x_example::WriteClass::ORDINARY>
    static Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t n,
                        std::uint32_t ms, void* ctx) {
      auto* self = static_cast<Binding*>(ctx);
      if (!self || !self->bus_.transport_.frames().allowsWrite(kind))
        return Status::Error(Err::I2C_NOT_STARTED, "Write class disabled");
      return writeWord(address, tx, n, ms, ctx, tmp11x_example::writable<model, kind>);
    }

    template<TMP11x::Model model>
    static Status writeRead(std::uint8_t address, const std::uint8_t* tx, std::size_t n, std::uint8_t* rx,
                            std::size_t m, std::uint32_t ms, void* ctx) {
      return read(address, tx, n, rx, m, ms, ctx, tmp11x_example::readable<model>);
    }

#if TMP11X_WITH_TMP1X2
    TMP1x2::Config tmp102Config() & {
      TMP1x2::Config c{};
      c.model = TMP1x2::Model::TMP102;
      setBusAndClock(c);
      c.i2cWrite = [](auto a, auto tx, auto n, auto ms, void* ctx) {
        return peerStatus(writeWord(a, tx, n, ms, ctx, [](const std::uint8_t* frame) {
          return frame[0] >= 1 && frame[0] <= 3;
        }));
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
    static Status writeWord(std::uint8_t address, const std::uint8_t* tx, std::size_t n,
                            std::uint32_t ms, void* ctx, bool (*allowed)(const std::uint8_t*)) {
      auto* self = static_cast<Binding*>(ctx);
      if (!self || self->endpoint_.address != address || !TMP11x::isValidAddress(address)) return invalidBinding();
      self->bus_.tempOwners_[address - 0x48] = nullptr;
      return self->bus_.transport_.writeOn(address, tx, n, ms, allowed, self->selector(address));
    }
    static Status read(std::uint8_t address, const std::uint8_t* tx, std::size_t n, std::uint8_t* rx,
                       std::size_t m, std::uint32_t ms, void* ctx, Policy allowed) {
      auto* self = static_cast<Binding*>(ctx);
      if (!self || self->endpoint_.address != address || !TMP11x::isValidAddress(address)) return invalidBinding();
      auto& bus = self->bus_;
      const auto status = bus.transport_.readOn(address, tx, n, rx, m, ms, allowed, self->selector(address));
      // The core additionally requires successful publication of a TEMP sample.
      bus.tempOwners_[address - 0x48] = status.ok() && tx[0] == 0 ? self : nullptr;
      return status;
    }
    auto selector(std::uint8_t address) {
      return [this, address](tmp11x_idf::timing::Deadline deadline, Attempts& counts, Handle& handle) {
        return bus_.select(endpoint_, address, deadline, counts, handle);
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
  Status select(Endpoint endpoint, std::uint8_t address, tmp11x_idf::timing::Deadline deadline,
                Attempts& counts, Handle& handle) {
    if (!validTopology(endpoint, nullptr, muxAddress_)) {
      invalidateRoute();
      return Status::Error(Err::INVALID_CONFIG, "Invalid mux topology");
    }
    handle = hardware_.device(address);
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
  std::array<const Binding*, 4> tempOwners_{};  // One owner per address on the current route.
  std::uint8_t mask_{};  // Persistent SDK TX storage, including after an ambiguous return.
};
}  // namespace tmp11x_shared
