#pragma once

#include "SharedBus.h"
#include <TMP11x/TMP11x.h>
#if TMP11X_WITH_TMP1X2
#include <TMP1x2/TMP1x2.h>
#endif

namespace tmp11x_shared {

/// One device's terminal observation, in its owner's monotonic clock domain.
struct Receipt {
  const char* status = "IDLE";
  std::int32_t detail{};
  bool writePossible{};
  bool hasSample{};
  double celsius{};
  std::uint32_t observedAtMs{};
  bool timestampValid{};
  bool freshConversion{};
};

namespace detail {
constexpr std::uint32_t jobMs = 5000;

inline TMP11x::Status startShot(TMP11x::TMP11x& driver, TMP11x::OperationToken& token) {
  return driver.startRead(TMP11x::ReadKind::ONE_SHOT, 0, jobMs, token);
}
inline bool pollDone(TMP11x::TMP11x& driver) { return !driver.poll(0, 1).inProgress(); }
inline bool due(const TMP11x::TMP11x& driver, std::uint32_t now) {
  const auto wake = driver.getOperationSnapshot().nextPollAtMs;
  // This owner services each five-second job well within half a clock wrap.
  return !wake || now - *wake <= INT32_MAX;
}
inline void observe(Receipt& receipt, const TMP11x::OperationResult& result) {
  receipt.writePossible |= result.writePossible;  // Initialization and the shot share this receipt.
  if (!result.sample) return;
  const auto& sample = *result.sample;
  receipt.hasSample = true;
  receipt.celsius = sample.celsius;
  receipt.observedAtMs = sample.observedAtMs;
  receipt.timestampValid = sample.timestampValid;
  receipt.freshConversion = sample.freshConversion;
}

#if TMP11X_WITH_TMP1X2
inline TMP1x2::Status startShot(TMP1x2::TMP1x2& driver, TMP1x2::OperationToken& token) {
  return driver.startRead(0, jobMs, token);  // Shutdown profile requests a one-shot.
}
inline bool pollDone(TMP1x2::TMP1x2& driver) { return driver.poll(0, 1).done; }
// Leave the peer's independent wait policy to its own poll implementation.
inline bool due(const TMP1x2::TMP1x2&, std::uint32_t) { return true; }
inline void observe(Receipt& receipt, const TMP1x2::OperationResult& result) {
  receipt.writePossible |= result.hardwareEffectPossible;
  if (!result.hasSample) return;
  receipt.hasSample = true;
  receipt.celsius = result.sample.celsius;
  receipt.observedAtMs = result.sample.timestampMs;
  receipt.timestampValid = result.sample.timestampValid;
  receipt.freshConversion = result.sample.freshConversion;
}
#endif

// Each device owns its job and token. All callbacks, including the clock hook,
// borrow its stable binding until both jobs have finished.
template<class Driver, class Token, class Result>
struct DeviceJob {
  enum class Phase { idle, initialize, shot, done };
  Phase phase{Phase::idle};
  Driver driver;
  Token token{};
  Receipt receipt;
  template<class Status> void record(Status status) {
    receipt.status = errorName(status.code);
    receipt.detail = status.detail;
  }
  bool start() {
    const auto status = driver.startInitialize(0, jobMs, token);
    record(status);
    phase = status.inProgress() ? Phase::initialize : Phase::done;
    return status.inProgress();
  }
  void finish() {
    Result result;
    const auto taken = driver.takeResult(token, result);
    const auto status = taken.ok() ? result.status : taken;
    record(status);
    if (taken.ok()) observe(receipt, result);
    if (phase == Phase::initialize && status.ok()) {
      const auto admitted = startShot(driver, token);
      record(admitted);
      if (admitted.inProgress()) {
        phase = Phase::shot;
        return;
      }
    }
    phase = Phase::done;
  }
  bool active() const { return phase == Phase::initialize || phase == Phase::shot; }
  bool pollIfDue(std::uint32_t now) {
    if (!active() || !due(driver, now)) return false;
    if (pollDone(driver)) finish();
    return true;
  }
  void cancel() {
    if (active()) {
      driver.cancel();
      finish();
    }
  }
  bool done() const { return phase == Phase::done; }
};
using Tmp117Job = DeviceJob<TMP11x::TMP11x, TMP11x::OperationToken, TMP11x::OperationResult>;
}  // namespace detail

/// Single-owner, one-run example. Bind is bus-silent. Start admits managed
/// initialization and each subsequent poll services at most one sensor callback.
template<class Hardware>
class Consumer {
 public:
  /// In a TMP117-only build, {0, -1} omits the second sensor.
  Consumer(SharedBus<Hardware>& bus, Endpoint first, Endpoint second)
      : secondPresent_(second.address != 0 || second.channel != -1),
        topologyOk_(validTopology(first, secondPresent_ ? &second : nullptr, bus.muxAddress())),
        firstBinding_(bus.binding(first)), secondBinding_(bus.binding(second)) {}

  unsigned deviceCount() const { return secondPresent_ ? 2 : 1; }
  bool bind() {
    if (started_) return false;
    if (!topologyOk_
#if TMP11X_WITH_TMP1X2
        || !secondPresent_
#endif
    ) {
      primary_.receipt.status = "INVALID_CONFIG";
      secondary_.receipt.status = "INVALID_CONFIG";
      return false;
    }
    auto first = firstBinding_.tmp117Config();
    first.settings.mode = TMP11x::Mode::SHUTDOWN;
    const auto a = primary_.driver.bind(first);
    primary_.record(a);
    if (!secondPresent_) {
      bound_ = a.ok();
      return bound_;
    }
#if TMP11X_WITH_TMP1X2
    auto second = secondBinding_.tmp102Config();
    second.mode = TMP1x2::Mode::SHUTDOWN;
#else
    auto second = secondBinding_.tmp117Config();
    second.settings.mode = TMP11x::Mode::SHUTDOWN;
#endif
    const auto b = secondary_.driver.bind(second);
    secondary_.record(b);
    bound_ = a.ok() && b.ok();
    return bound_;
  }
  bool start() {
    if (!bound_ || started_) return false;
    started_ = true;
    const bool a = primary_.start();
    const bool b = !secondPresent_ || secondary_.start();
    if (!a || !b) {
      primary_.cancel();
      secondary_.cancel();
    }
    return a && b;
  }
  void poll() {
    const auto now = firstBinding_.nowMs();
    if (secondaryTurn_ && secondary_.pollIfDue(now)) {
      secondaryTurn_ = false;
    } else if (primary_.pollIfDue(now)) {
      secondaryTurn_ = secondPresent_;
    } else if (secondPresent_ && !secondaryTurn_) {
      secondary_.pollIfDue(now);
    }
  }
  void cancel(unsigned index) {
    if (index == 0) primary_.cancel();
    if (index == 1) secondary_.cancel();
  }
  bool done() const { return primary_.done() && (!secondPresent_ || secondary_.done()); }
  bool ok() const { return done() && primary_.receipt.hasSample && (!secondPresent_ || secondary_.receipt.hasSample); }
  /// Index 0 selects the primary TMP117 and 1 the second device.
  const Receipt& receipt(unsigned index) const { return index == 0 ? primary_.receipt : secondary_.receipt; }

 private:
  bool secondPresent_, topologyOk_, bound_{}, started_{}, secondaryTurn_{};
  typename SharedBus<Hardware>::Binding firstBinding_, secondBinding_;
  detail::Tmp117Job primary_;
#if TMP11X_WITH_TMP1X2
  detail::DeviceJob<TMP1x2::TMP1x2, TMP1x2::OperationToken, TMP1x2::OperationResult> secondary_;
#else
  detail::Tmp117Job secondary_;
#endif
};
}  // namespace tmp11x_shared
