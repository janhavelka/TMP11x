#pragma once

#include <TMP11x/CommandTable.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>

#ifdef ESP_PLATFORM
#include <esp_idf_version.h>
#include <freertos/FreeRTOS.h>
static_assert(ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(5, 5, 5), "Reaudit the native I2C driver");
#if CONFIG_FREERTOS_SMP || !(CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3)
#error "These wait counts require the audited S2/S3 IDF kernel"
#endif
static_assert(sizeof(TickType_t) == 4 && configTICK_RATE_HZ == 1000, "Reaudit tick conversion");
static_assert(pdMS_TO_TICKS(4294967U) == 4294967U && pdMS_TO_TICKS(4294968U) == 0,
              "Unexpected SDK timeout conversion");
#endif

namespace tmp11x_idf {

namespace timing {
enum class Chip { s2, s3 };
constexpr bool clockSupported(Chip chip, std::uint32_t hz) {
  // S2: floor(80 MHz / SCL / 2) must fit the unshifted 10-bit setup field.
  return hz >= (chip == Chip::s2 ? 39063U : 1000U) && hz <= 400000U;
}

constexpr std::uint32_t tickHz = 1000;
constexpr std::uint32_t tickMs = 1000 / tickHz;
constexpr int clipSdkMs(std::uint64_t ms) {
  return static_cast<int>(std::min<std::uint64_t>({ms, INT_MAX, UINT32_MAX / tickHz}));
}
constexpr std::uint32_t ticks(std::uint32_t safeMs) {
#ifdef ESP_PLATFORM
  return pdMS_TO_TICKS(safeMs);
#else
  return (safeMs * tickHz) / 1000U;
#endif
}

// Configured allowances for the example. Board/RTOS qualification is separate.
constexpr std::uint32_t setupMs = 2, recoveryMs = 3, scheduleMs = 8, cleanupMs = 2;
constexpr std::uint32_t controllerUs = 100, interruptUs = 200;
constexpr std::uint32_t fixedMs = setupMs + recoveryMs + scheduleMs + cleanupMs +
    2 * (ticks(50) + 1) * tickMs + tickMs;  // Two clears and the strict-> NACK tick.

constexpr int timeoutFor(std::uint64_t remainingMs, Chip chip, std::uint32_t hz, bool read) {
  if (!clockSupported(chip, hz) || remainingMs <= fixedMs) return 0;
  // Bus lock, 3/6 command semaphores, one event and one NACK wait.
  const unsigned waitCount = read ? 9 : 6;
  const int ms = clipSdkMs((remainingMs - fixedMs) / waitCount);
  const auto t = ticks(static_cast<std::uint32_t>(ms));
  // 25% period allowance, plus one period for each START/repeated START/STOP.
  const auto maxPeriodUs = (1250000U + hz - 1) / hz;
  const auto transferUs = (read ? 45U + 3U : 36U + 2U) * maxPeriodUs + controllerUs + interruptUs;
  if (t < 2 || std::uint64_t(t - 1) * tickMs * 1000 < transferUs) return 0;
  return ms;
}
}  // namespace timing

struct Attempts {
  std::uint64_t session{};
  std::uint32_t pointerWrites{}, dataWrites{}, reads{}, muxWrites{};
  bool saturated{};

  void increment(std::uint32_t& count) {
    if (count < UINT32_MAX) ++count;
    if (count == UINT32_MAX) saturated = true;
  }
};

inline TMP11x::Status sdkStatus(int error, int timeoutCode) {
  if (!error) return TMP11x::Status::Ok();
  // The synchronous backend also returns INVALID_STATE for several distinct bus errors.
  return TMP11x::Status::Error(error == timeoutCode ? TMP11x::Err::I2C_TIMEOUT : TMP11x::Err::I2C_ERROR,
                               "IDF I2C transfer failed", error);
}

// One instance per bus, with the same lifetime as its SDK handles and IRQ.
// The SDK sees only these private fixed buffers. Any failed/late SDK call
// retires the bus for the session, so delayed work cannot touch a new frame.
template<class Backend>
class Transport {
 public:
  using Status = TMP11x::Status;
  using Err = TMP11x::Err;

  Transport(Backend& backend, timing::Chip chip, std::uint32_t hz, std::uint64_t session)
      : backend_(backend), chip_(chip), hz_(hz) { counts_.session = session; }
  Transport(const Transport&) = delete;
  Transport& operator=(const Transport&) = delete;
  Attempts snapshot() const { return counts_; }

  static Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                      std::uint32_t budgetMs, void* user) {
    if (!user) return invalid();
    auto& bus = *static_cast<Transport*>(user);
    const auto start = bus.backend_.nowUs();
    if (!tx || txLen != 3 || !TMP11x::isValidAddress(address)) return invalid();
    const auto access = TMP11x::command::accessFor(TMP11x::Model::TMP117, tx[0]);
    using Access = TMP11x::command::Access;
    if (access != Access::STABLE_CONFIG && access != Access::GUARDED_LIMIT &&
        access != Access::GUARDED_OFFSET) return invalid();
    return bus.transfer(address, tx, nullptr, budgetMs, start);
  }

  static Status writeRead(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                          std::uint8_t* rx, std::size_t rxLen, std::uint32_t budgetMs, void* user) {
    if (!user) return invalid();
    auto& bus = *static_cast<Transport*>(user);
    const auto start = bus.backend_.nowUs();
    if (!tx || txLen != 1 || !rx || rxLen != 2 || !TMP11x::isValidAddress(address) ||
        TMP11x::command::accessFor(TMP11x::Model::TMP117, tx[0]) == TMP11x::command::Access::INVALID)
      return invalid();
    return bus.transfer(address, tx, rx, budgetMs, start);
  }

 private:
  static Status invalid() { return Status::Error(Err::INVALID_PARAM, "Invalid TMP117 IDF frame"); }
  static Status exhausted(std::int32_t detail = 0) {
    return Status::Error(Err::I2C_TIMEOUT, "Insufficient IDF callback budget", detail);
  }
  std::uint64_t remainingUs(std::uint64_t start, std::uint64_t budgetUs) const {
    const auto elapsedUs = backend_.nowUs() - start;
    return elapsedUs < budgetUs ? budgetUs - elapsedUs : 0;
  }
  Status transfer(std::uint8_t address, const std::uint8_t* tx, std::uint8_t* rx,
                  std::uint32_t budgetMs, std::uint64_t start) {
    const std::uint64_t budgetUs = std::uint64_t(budgetMs) * 1000;
    if (retired_) return Status::Error(Err::I2C_BUS, "IDF bus retired after transfer fault");
    const auto beforeRouteMs = static_cast<std::uint32_t>(remainingUs(start, budgetUs) / 1000);
    if (!timing::timeoutFor(beforeRouteMs, chip_, hz_, rx != nullptr)) return exhausted();
    typename Backend::Handle handle{};
    const auto route = backend_.select(address, beforeRouteMs, counts_, handle);
    const auto afterRouteUs = remainingUs(start, budgetUs);
    if (!afterRouteUs) return exhausted(route.detail);
    if (!route.ok()) return route;
    const auto ms = timing::timeoutFor(afterRouteUs / 1000, chip_, hz_, rx != nullptr);
    if (!ms) return exhausted();

    Status status;
    if (rx) {
      tx_[0] = tx[0];
      counts_.increment(counts_.pointerWrites);
      counts_.increment(counts_.reads);
      status = backend_.read(handle, tx_, rx_, ms);
    } else {
      std::memcpy(tx_, tx, sizeof(tx_));
      counts_.increment(counts_.dataWrites);
      status = backend_.write(handle, tx_, ms);
    }
    if (backend_.nowUs() - start >= budgetUs) {
      status = Status::Error(Err::I2C_TIMEOUT, "IDF callback deadline reached", status.detail);
    }
    retired_ = !status.ok();
    if (status.ok() && rx) std::memcpy(rx, rx_, sizeof(rx_));
    return status;
  }

  Backend& backend_;
  timing::Chip chip_;
  std::uint32_t hz_;
  Attempts counts_{};
  bool retired_{};
  std::uint8_t tx_[3]{}, rx_[2]{};
};

}  // namespace tmp11x_idf
