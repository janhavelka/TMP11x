#pragma once

#include "../../../common/BusFrames.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>

#ifdef ESP_PLATFORM
#include <driver/i2c_master.h>
#include <esp_idf_version.h>
#include <freertos/FreeRTOS.h>
static_assert(ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(5, 5, 5), "Reaudit the native I2C driver");
#if CONFIG_FREERTOS_SMP || !(CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3 || CONFIG_IDF_TARGET_ESP32P4)
#error "These wait counts require a reviewed target and the non-SMP IDF kernel"
#endif
#if CONFIG_IDF_TARGET_ESP32P4
#include <soc/soc_caps.h>
static_assert(SOC_I2C_FIFO_LEN == 32 && SOC_I2C_CMD_REG_NUM == 8 && SOC_I2C_SUPPORT_HW_CLR_BUS,
              "Reaudit HP master command, FIFO and clear paths");
static_assert(CONFIG_XTAL_FREQ == 40 && CONFIG_ESP_MAIN_TASK_AFFINITY == 0,
              "P4 HP I2C requires the reviewed XTAL and owner core");
#endif
static_assert(sizeof(TickType_t) == 4 && configTICK_RATE_HZ == 1000, "Reaudit tick conversion");
static_assert(pdMS_TO_TICKS(4294967U) == 4294967U && pdMS_TO_TICKS(4294968U) == 0,
              "Unexpected SDK timeout conversion");
#endif

namespace tmp11x_idf {

namespace timing {
struct Deadline {
  std::uint64_t startUs, budgetUs;

  std::uint64_t remainingUs(std::uint64_t nowUs) const {
    const auto elapsedUs = nowUs - startUs;
    return elapsedUs < budgetUs ? budgetUs - elapsedUs : 0;
  }
};

enum class Chip { s2, s3, p4 };
constexpr bool clockSupported(Chip chip, std::uint32_t hz) {
  // The P4 consumer configures every HP master handle at this one XTAL rate.
  if (chip == Chip::p4) return hz == 100000U;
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

// One draw per boot. A zero session cannot identify a controller history.
template<class Fill>
bool startSession(std::uint64_t& session, Fill fill) {
  session = 0;
  fill(&session, sizeof(session));
  return session != 0;
}

struct Attempts {
  std::uint64_t session{};
  std::uint32_t pointerWrites{}, dataWrites{}, reads{}, muxWrites{};
  bool saturated{};
  std::uint32_t retainedReads{};  // Subset of all read attempts.
  std::uint32_t generalCalls{}, alertResponses{};  // Subsets of dataWrites and reads.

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

#ifdef ESP_PLATFORM
// Synchronous, queue depth zero. IDF 5.5.5 exposes no partial byte count
// on error. Only a successful receive supplies bytes to the caller.
struct MasterTransfers {
  using Handle = i2c_master_dev_handle_t;
  TMP11x::Status receive(Handle dev, std::uint8_t* rx, std::size_t len, std::size_t& received, int ms) const {
    const auto status = sdkStatus(i2c_master_receive(dev, rx, len, ms), ESP_ERR_TIMEOUT);
    received = status.ok() ? len : 0;
    return status;
  }
  TMP11x::Status read(Handle dev, const std::uint8_t* pointer, std::uint8_t* word, int ms) const {
    return sdkStatus(i2c_master_transmit_receive(dev, pointer, 1, word, 2, ms), ESP_ERR_TIMEOUT);
  }
  TMP11x::Status write(Handle dev, const std::uint8_t* frame, std::size_t len, int ms) const {
    return sdkStatus(i2c_master_transmit(dev, frame, len, ms), ESP_ERR_TIMEOUT);
  }
};
#endif

// One instance per bus, with the same lifetime as its SDK handles and IRQ.
// The SDK sees only these private fixed buffers. An ambiguous ARA reply
// has its own byte and leaves the controller available for addressed checks.
template<class Backend>
class Transport {
 public:
  using Status = TMP11x::Status;
  using Err = TMP11x::Err;

  Transport(Backend& backend, timing::Chip chip, std::uint32_t hz, std::uint64_t session,
            tmp11x_example::BusFrames enabled = {})
      : backend_(backend), chip_(chip), hz_(hz), enabled_(enabled) { counts_.session = session; }
  Transport(const Transport&) = delete;
  Transport& operator=(const Transport&) = delete;
  Attempts snapshot() const { return counts_; }
  // A selector using this same controller can also observe a terminal fault.
  void retire() { retired_ = true; }
  bool retired() const { return retired_; }
  tmp11x_example::BusFrames frames() const { return enabled_; }

  bool freshSession(std::uint32_t hz, std::uint64_t session, bool reset = false) const {
    return session && chip_ == timing::Chip::s3 && enabled_.matchesProgram(reset) && hz_ == hz && !retired_ &&
           counts_.session == session && !counts_.dataWrites && !counts_.pointerWrites &&
           !counts_.reads && !counts_.muxWrites;
  }

  static void configure(TMP11x::Config& binding) {
    auto* bus = static_cast<Transport*>(binding.i2cUser);
    tmp11x_example::bindFrames<Transport>(binding, bus ? bus->enabled_ : tmp11x_example::BusFrames{});
  }

  static Status generalCall(std::uint8_t address, const std::uint8_t* tx, std::size_t len,
                            std::uint32_t ms, void* user) {
    auto* bus = static_cast<Transport*>(user);
    if (!bus) return Status::Error(Err::I2C_NOT_STARTED, "No IDF controller");
    return bus->generalCallOn(address, tx, len, ms, bus->direct(address));
  }

  static Status receive(std::uint8_t address, std::uint8_t* rx, std::size_t len,
                        std::size_t& received, std::uint32_t ms, void* user) {
    received = 0;
    auto* bus = static_cast<Transport*>(user);
    if (!bus) return invalid();
    return bus->receiveOn(address, rx, len, received, ms, bus->direct(address));
  }

  template<class Select>
  Status generalCallOn(std::uint8_t address, const std::uint8_t* tx, std::size_t len,
                       std::uint32_t ms, Select select) {
    if (!enabled_.generalCallReset || address != 0 || !tx || len != 1 || tx[0] != 6)
      return Status::Error(Err::I2C_NOT_STARTED, "Refused IDF general call");
    return transfer(tx, nullptr, len, nullptr, ms, backend_.nowUs(), select);
  }

  template<class Select>
  Status receiveOn(std::uint8_t address, std::uint8_t* rx, std::size_t len,
                   std::size_t& received, std::uint32_t ms, Select select) {
    received = 0;
    if (!rx || !enabled_.allowsReceive(address, len)) return invalid();
    return transfer(nullptr, rx, len, &received, ms, backend_.nowUs(), select);
  }

  template<TMP11x::Model model, tmp11x_example::WriteClass kind = tmp11x_example::WriteClass::ORDINARY>
  static Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                      std::uint32_t budgetMs, void* user) {
    if (!user) return invalid();
    auto& bus = *static_cast<Transport*>(user);
    if (!bus.enabled_.allowsWrite(kind)) return Status::Error(Err::I2C_NOT_STARTED, "Write class disabled");
    return bus.writeOn(address, tx, txLen, budgetMs, tmp11x_example::writable<model, kind>, bus.direct(address));
  }

  template<TMP11x::Model model>
  static Status writeRead(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                          std::uint8_t* rx, std::size_t rxLen, std::uint32_t budgetMs, void* user) {
    if (!user) return invalid();
    auto& bus = *static_cast<Transport*>(user);
    return bus.readOn(address, tx, txLen, rx, rxLen, budgetMs, tmp11x_example::readable<model>, bus.direct(address));
  }

  // Both supported consumers use 0x48..0x4B and word frames. Each supplies its
  // own register policy and a selector bound to its physical endpoint.
  template<class Select>
  Status writeOn(std::uint8_t address, const std::uint8_t* tx, std::size_t len,
                 std::uint32_t ms, bool (*allowed)(const std::uint8_t*), Select select) {
    const auto start = backend_.nowUs();
    if (!tx || len != 3 || !TMP11x::isValidAddress(address) || !allowed(tx)) return invalid();
    return transfer(tx, nullptr, len, nullptr, ms, start, select);
  }
  template<class Select>
  Status readOn(std::uint8_t address, const std::uint8_t* tx, std::size_t len,
                std::uint8_t* rx, std::size_t rxLen, std::uint32_t ms,
                bool (*allowed)(std::uint8_t), Select select) {
    const auto start = backend_.nowUs();
    if (!tx || len != 1 || !rx || rxLen != 2 || !TMP11x::isValidAddress(address) || !allowed(tx[0]))
      return invalid();
    return transfer(tx, rx, rxLen, nullptr, ms, start, select);
  }

 private:
  auto direct(std::uint8_t address) {
    return [this, address](timing::Deadline deadline, Attempts& counts, typename Backend::Handle& handle) {
      const auto ms = static_cast<std::uint32_t>(deadline.remainingUs(backend_.nowUs()) / 1000);
      return backend_.select(address, ms, counts, handle);
    };
  }
  static Status invalid() { return Status::Error(Err::INVALID_PARAM, "Invalid IDF frame"); }
  static Status exhausted(std::int32_t detail = 0) {
    return Status::Error(Err::I2C_TIMEOUT, "Insufficient IDF callback budget", detail);
  }
  template<class Select>
  Status transfer(const std::uint8_t* tx, std::uint8_t* rx, std::size_t len, std::size_t* received,
                  std::uint32_t budgetMs, std::uint64_t start, Select select) {
    const timing::Deadline deadline{start, std::uint64_t(budgetMs) * 1000};
    // Selector traffic is separate. Only a data write can report the
    // pre-START guarantee, and only before entering the target SDK call.
    const auto refused = [rx](Status cause) {
      if (!rx) cause.code = Err::I2C_NOT_STARTED;
      return cause;
    };
    if (retired_) return refused(Status::Error(Err::I2C_BUS, "IDF bus retired after transfer fault"));
    const auto beforeRouteMs = deadline.remainingUs(backend_.nowUs()) / 1000;
    if (!timing::timeoutFor(beforeRouteMs, chip_, hz_, rx != nullptr)) return refused(exhausted());
    typename Backend::Handle handle{};
    const auto route = select(deadline, counts_, handle);
    const auto afterRouteUs = deadline.remainingUs(backend_.nowUs());
    if (!afterRouteUs) return refused(exhausted(route.detail));
    const bool alert = received && len == 1;
    // Only a NACK from the receive at 0x0C can terminate an alert scan.
    if (alert && route.is(Err::I2C_NACK_ADDR))
      return Status::Error(Err::I2C_ERROR, "Alert route selection failed", route.detail);
    if (!route.ok()) return refused(route);
    const auto ms = timing::timeoutFor(afterRouteUs / 1000, chip_, hz_, rx != nullptr);
    if (!ms) return refused(exhausted());

    Status status;
    if (received) {
      auto* storage = alert ? &alertByte_ : rx_;
      counts_.increment(counts_.reads);
      counts_.increment(alert ? counts_.alertResponses : counts_.retainedReads);
      status = backend_.receive(handle, storage, len, *received, ms);
      std::memcpy(rx, storage, std::min(*received, len));
      if (status.ok() && *received != len)
        status = Status::Error(Err::I2C_SHORT_TRANSFER, "Incomplete IDF receive");
    } else if (rx) {
      tx_[0] = tx[0];
      counts_.increment(counts_.pointerWrites);
      counts_.increment(counts_.reads);
      status = backend_.read(handle, tx_, rx_, ms);
    } else {
      std::memcpy(tx_, tx, len);
      counts_.increment(counts_.dataWrites);
      if (len == 1) counts_.increment(counts_.generalCalls);  // Only reset has a one-byte payload.
      status = backend_.write(handle, tx_, len, ms);
    }
    if (!deadline.remainingUs(backend_.nowUs())) {
      status = Status::Error(Err::I2C_TIMEOUT, "IDF callback deadline reached", status.detail);
    }
    retired_ = tmp11x_example::retireAfterTransfer(alert, status);
    if (status.ok() && rx && !received) std::memcpy(rx, rx_, sizeof(rx_));
    return status;
  }

  Backend& backend_;
  timing::Chip chip_;
  std::uint32_t hz_;
  const tmp11x_example::BusFrames enabled_;
  Attempts counts_{};
  bool retired_{};
  std::uint8_t tx_[3]{}, rx_[2]{}, alertByte_{};
};

}  // namespace tmp11x_idf
