#pragma once

#include "../common/BusFrames.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#if defined(ARDUINO_ARCH_ESP32)
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <freertos/FreeRTOS.h>
#include <soc/soc_caps.h>
static_assert(ESP_ARDUINO_VERSION == ESP_ARDUINO_VERSION_VAL(3, 3, 11) &&
              ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(5, 5, 5), "Reaudit the Wire and I2C backend");
static_assert(configTICK_RATE_HZ == 1000 && sizeof(TickType_t) == 4, "Reaudit the tick bounds");
static_assert(SOC_I2C_SUPPORT_HW_CLR_BUS && SOC_I2C_FIFO_LEN == 32, "Reaudit Wire clear and FIFO paths");
#if CONFIG_FREERTOS_SMP || !(CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3)
#error "Wire timing policy requires the audited S2/S3 default kernel"
#endif
#endif

namespace tmp11x_arduino {

struct TransferCounts {
  std::uint64_t session{};  ///< Compare totals only within the same nonzero boot session.
  std::uint32_t pointerWrites = 0;
  std::uint32_t dataWrites = 0;
  std::uint32_t reads = 0;
  std::uint32_t otherTransfers = 0;  // Direct addresses on this example's exclusively owned bus.
  bool saturated = false;
  std::uint32_t retainedReads = 0;  // Subset of all read attempts.
  std::uint32_t generalCalls{}, alertResponses{};  // Subsets of dataWrites and reads.

  void increment(std::uint32_t& count) {
    if (count < UINT32_MAX) ++count;
    if (count == UINT32_MAX) saturated = true;
  }
};

namespace wireTiming {
// Fixed allowances for this example, to be qualified on the owner's board and task.
// S2 Wire selects the 80 MHz APB clock without a divider. IDF writes
// floor(80 MHz / SCL / 2) into the 10-bit repeated-START and STOP setup fields.
#if defined(CONFIG_IDF_TARGET_ESP32S2) && CONFIG_IDF_TARGET_ESP32S2
inline constexpr std::uint32_t minimumSclHz = 80000000U / (2 * 1024) + 1;
#else
inline constexpr std::uint32_t minimumSclHz = 1000;  // S3 uses a clock divider.
#endif
inline constexpr std::uint32_t controllerUs = 100;
inline constexpr std::uint32_t interruptServiceUs = 200;
inline constexpr std::uint32_t setupMs = 4;     // Includes first-use device allocation and registration.
inline constexpr std::uint32_t recoveryMs = 3;  // FSM reset and clear setup beyond the polling waits.
inline constexpr std::uint32_t scheduleMs = 8;  // Cumulative scheduling, lock overhead and backend logging.
inline constexpr std::uint32_t cleanupMs = 2;   // Buffer handling, clock quantization and return.
inline constexpr std::uint32_t tickHz = 1000;
inline constexpr std::uint32_t tickMs = 1000 / tickHz;
inline constexpr std::uint32_t productLimitMs = UINT32_MAX / tickHz;

constexpr std::uint32_t sdkTicks(std::uint32_t ms) {
#if defined(ARDUINO_ARCH_ESP32)
  return pdMS_TO_TICKS(ms);
#else
  return ms * tickHz / 1000U;  // Same unsigned product as the pinned default kernel.
#endif
}

// Check the selected kernel's product width. Wire's narrower cap always binds first.
static_assert(sdkTicks(productLimitMs) == productLimitMs && sdkTicks(productLimitMs + 1) == 0,
              "Reaudit pdMS_TO_TICKS before changing the timeout cap");

constexpr bool clockSupported(std::uint32_t hz) {
  return hz >= minimumSclHz && hz <= 400000;
}

// IDF i2c_master.c:1012,543,589,599: at most one bus lock, one command
// semaphore per operation, one event and one NACK wait (strict >). The longest
// path includes the pre-clear at 687 and the NACK clear at 602. A hardware
// timeout at 554 returns early. The error reset at 1036 performs no clear.
// Reserve the full 50 ms plus one tick for each clear. The S2/S3 LL completion
// predicates actually return false unconditionally, so the SDK does not
// wait for the recovery pulses to finish. This reserve cannot prove idle.
inline constexpr std::uint32_t clearReserveMs = (sdkTicks(50) + 1) * tickMs;
inline constexpr std::uint32_t fixedMs = setupMs + recoveryMs + scheduleMs + cleanupMs +
    2 * clearReserveMs + tickMs;

constexpr std::uint16_t timeoutFor(std::uint64_t remainingMs, std::uint32_t sclHz, bool read) {
  if (!clockSupported(sclHz) || remainingMs <= fixedMs) return 0;
  // S/W/P for a write; S/W/S/R(ACK)/R(NACK)/P for a read. Both short
  // frames fit in the 32-byte FIFO and consume each SDK operation at most once.
  const std::uint32_t commands = read ? 6U : 3U;
  const std::uint32_t waits = 1U + commands + 1U + 1U;
  const auto sdkMs = static_cast<std::uint32_t>(std::min<std::uint64_t>(
      {(remainingMs - fixedMs) / waits, UINT16_MAX, productLimitMs}));
  const auto ticks = sdkTicks(sdkMs);
  const auto waitMs = std::uint64_t{ticks} * tickMs;
  if (ticks < 2 || fixedMs + waits * waitMs > remainingMs) return 0;
  // Allow 1.25x nominal period for divider tolerance and rise time, and
  // a full period of setup/hold for each START, repeated START and STOP.
  const auto maxClockPeriodUs = (1250000U + sclHz - 1U) / sclHz;
  const auto clockPeriods = read ? 45U + 3U : 36U + 2U;
  const auto transferUs = clockPeriods * maxClockPeriodUs + controllerUs + interruptServiceUs;
  if ((waitMs - tickMs) * 1000 < transferUs) return 0;
  return static_cast<std::uint16_t>(sdkMs);
}
}  // namespace wireTiming

/// Open an unused controller once under exclusive ownership. Wire.begin() alone
/// also succeeds on an existing master without applying the pins or clock.
template<class Wire>
bool beginOwnedWire(Wire& wire, bool alreadyStarted, int sda, int scl, std::uint32_t hz) {
  return !alreadyStarted && wireTiming::clockSupported(hz) &&
         wire.begin(sda, scl, hz) && wire.getClock() == hz;
}

/// One task exclusively owns the Wire master and its HAL/IDF controller.
/// Both addresses share this object for the boot. Board::nowUs() supplies
/// monotonic 64-bit microseconds, including lock, staging and cleanup time.
/// Board::busIdle() samples the controller and both lines without waiting,
/// before dispatch and again when the backend returns.
/// No route transfer, callback reentry or competing Wire users are permitted.
template<class Wire, class Board>
class WireTransport {
 public:
  using Receive = TMP11x::Status (*)(Wire&, std::uint8_t, std::uint8_t*, std::size_t,
                                     std::size_t&, std::uint16_t);
  WireTransport(Wire& wire, Board& board, std::uint32_t sclHz, std::uint64_t session,
                tmp11x_example::BusFrames enabled = {}, Receive read = nullptr)
      : wire_(wire), board_(board), sclHz_(sclHz), enabled_(enabled), read_(read), counts_{session} {}
  WireTransport(const WireTransport&) = delete;
  WireTransport& operator=(const WireTransport&) = delete;

  /// Passive attempt totals since boot. Saturation invalidates subsequent deltas.
  TransferCounts snapshot() const { return counts_; }

  /// Require the commissioning owner's session and zero attempts since boot.
  bool freshSession(std::uint32_t hz, std::uint64_t session, bool reset = false) const {
    return session && counts_.session == session && enabled_.matchesProgram(reset) && sclHz_ == hz && !retired_ &&
           !counts_.dataWrites && !counts_.pointerWrites && !counts_.reads && !counts_.otherTransfers;
  }

  static void configure(TMP11x::Config& binding) {
    auto* bus = static_cast<WireTransport*>(binding.i2cUser);
    tmp11x_example::bindFrames<WireTransport>(binding, bus ? bus->enabled_ : tmp11x_example::BusFrames{});
    if (!bus || !bus->read_) binding.i2cReceive = nullptr;
  }

  static TMP11x::Status generalCall(std::uint8_t address, const std::uint8_t* tx, std::size_t len,
                                    std::uint32_t ms, void* user) {
    auto* bus = static_cast<WireTransport*>(user);
    if (!bus || !bus->enabled_.generalCallReset || address != 0 || !tx || len != 1 || tx[0] != 6)
      return Status::Error(Err::I2C_NOT_STARTED, "Refused Wire general call");
    return bus->transfer(address, tx, len, nullptr, bus->board_.nowUs(), ms);
  }

  static TMP11x::Status receive(std::uint8_t address, std::uint8_t* rx, std::size_t len,
                               std::size_t& received, std::uint32_t ms, void* user) {
    received = 0;
    auto* bus = static_cast<WireTransport*>(user);
    if (!bus || !bus->read_ || !rx || !bus->enabled_.allowsReceive(address, len)) return invalidFrame();
    return bus->receiveOnly(address, rx, len, received, ms);
  }

  template<TMP11x::Model model, tmp11x_example::WriteClass kind = tmp11x_example::WriteClass::ORDINARY>
  static TMP11x::Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                              std::uint32_t timeoutMs, void* user) {
    if (!user) return invalidFrame();
    auto& bus = *static_cast<WireTransport*>(user);
    const auto start = bus.board_.nowUs();
    if (!tx || txLen != 3 || !TMP11x::isValidAddress(address)) return invalidFrame();
    if (!bus.enabled_.allowsWrite(kind)) return Status::Error(Err::I2C_NOT_STARTED, "Write class disabled");
    if (!tmp11x_example::writable<model, kind>(tx)) return invalidFrame();
    return bus.transfer(address, tx, txLen, nullptr, start, timeoutMs);
  }

  template<TMP11x::Model model>
  static TMP11x::Status writeRead(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                                  std::uint8_t* rx, std::size_t rxLen, std::uint32_t timeoutMs, void* user) {
    if (!user) return invalidFrame();
    auto& bus = *static_cast<WireTransport*>(user);
    const auto start = bus.board_.nowUs();
    if (!tx || txLen != 1 || !rx || rxLen != 2 || !TMP11x::isValidAddress(address) ||
        !tmp11x_example::readable<model>(tx[0])) {
      return invalidFrame();
    }
    return bus.transfer(address, tx, txLen, rx, start, timeoutMs);
  }

 private:
  using Status = TMP11x::Status;
  using Err = TMP11x::Err;
  Wire& wire_;
  Board& board_;
  const std::uint32_t sclHz_;
  const tmp11x_example::BusFrames enabled_;
  const Receive read_;
  std::uint8_t alertByte_{}, tempBytes_[2]{};
  TransferCounts counts_;
  bool retired_ = false;

  static Status invalidFrame() { return Status::Error(Err::INVALID_PARAM, "Invalid TMP11x Wire frame"); }
  static Status insufficient() { return Status::Error(Err::I2C_TIMEOUT, "Insufficient Wire callback budget"); }
  static Status wireResult(std::uint8_t code) {
    if (code == 0) return Status::Ok();
    if (code == 5) return Status::Error(Err::I2C_TIMEOUT, "Wire timeout", code);
    // Code 2 aliases ESP_FAIL and ESP_ERR_NOT_FOUND. IDF can also return
    // ESP_ERR_INVALID_STATE (Wire 4) after NACK. Neither identifies a NACK phase.
    return Status::Error(Err::I2C_ERROR, "Wire transfer failed", code);
  }

  void discard(std::uint8_t address) {
    // Wire 3.3.11 has no cancelTransmission. Mark the staged bytes non-stop.
    // Its mismatched-address branch releases the TX lock BEFORE calling HAL
    // (as does the null-buffer branch). No address is transmitted. The next
    // beginTransmission resets nonStop; flush alone would leave the lock held.
    (void)wire_.endTransmission(false);
    (void)wire_.requestFrom(static_cast<std::uint8_t>(address ^ 1U), std::size_t{0}, true);
    wire_.flush();
  }

  // Subtract before rounding. Even a fraction of a millisecond spent staging
  // can take the last complete millisecond needed by the backend.
  std::uint64_t remainingUs(std::uint64_t startUs, std::uint32_t budgetMs) {
    const auto budgetUs = std::uint64_t{budgetMs} * 1000;
    const auto elapsedUs = board_.nowUs() - startUs;
    return elapsedUs < budgetUs ? budgetUs - elapsedUs : 0;
  }

  // A prior idle sample cannot authorize the next transfer. Check again
  // before handing any bytes to the SDK and charge the sample to the grant.
  Status admitDispatch(std::uint64_t start, std::uint32_t ms, bool read, std::uint16_t& timeout) {
    if (!board_.busIdle()) retired_ = true;
    timeout = wireTiming::timeoutFor(remainingUs(start, ms) / 1000, sclHz_, read);
    if (!timeout) return insufficient();
    if (retired_) return Status::Error(Err::I2C_BUS, "Wire bus unsafe before transfer");
    return Status::Ok();
  }

  // Include the final sample in the deadline check.
  // Busy is positive evidence against completion, even after an apparent
  // success or an ambiguous alert NACK. An idle sample cannot rule out late edges.
  Status finish(Status status, std::uint64_t start, std::uint32_t ms, bool alert) {
    if (!board_.busIdle() && !tmp11x_example::retireAfterTransfer(alert, status))
      status = Status::Error(Err::I2C_BUS, "Wire bus unsafe after transfer", status.detail);
    if (!remainingUs(start, ms))
      status = Status::Error(Err::I2C_TIMEOUT, "Wire callback deadline reached", status.detail);
    retired_ = tmp11x_example::retireAfterTransfer(alert, status);
    return status;
  }

  Status receiveOnly(std::uint8_t address, std::uint8_t* rx, std::size_t len, std::size_t& received,
                     std::uint32_t ms) {
    const auto start = board_.nowUs();
    if (retired_) return Status::Error(Err::I2C_BUS, "Wire bus retired after transfer fault");
    // The full repeated-START read allowance covers either shorter receive.
    if (!wireTiming::timeoutFor(remainingUs(start, ms) / 1000, sclHz_, true)) return insufficient();
    std::uint16_t timeout{};
    const auto admission = admitDispatch(start, ms, true, timeout);
    if (!admission.ok()) return admission;
    const bool alert = address == 0x0C;
    auto* storage = alert ? &alertByte_ : tempBytes_;
    counts_.increment(counts_.reads);
    counts_.increment(alert ? counts_.alertResponses : counts_.retainedReads);
    auto status = read_(wire_, address, storage, len, received, timeout);
    std::copy_n(storage, std::min(received, len), rx);
    if (status.ok() && received != len)
      status = Status::Error(Err::I2C_SHORT_TRANSFER, "Incomplete Wire receive");
    return finish(status, start, ms, alert);
  }

  Status readWord(std::uint8_t address, std::uint8_t* word) {
    counts_.increment(counts_.pointerWrites);
    counts_.increment(counts_.reads);
    const auto received = wire_.requestFrom(address, std::size_t{2}, true);
    if (received != 2) {
      wire_.flush();
      return Status::Error(Err::I2C_SHORT_TRANSFER, "Incomplete Wire read", static_cast<std::int32_t>(received));
    }
    const int high = wire_.read();
    const int low = wire_.read();
    wire_.flush();
    if (high < 0 || low < 0) {
      return Status::Error(Err::I2C_SHORT_TRANSFER, "Wire RX buffer short", high < 0 ? 0 : 1);
    }
    word[0] = static_cast<std::uint8_t>(high);
    word[1] = static_cast<std::uint8_t>(low);
    return Status::Ok();
  }

  Status prepare(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen, bool read,
                 std::uint64_t start, std::uint32_t budgetMs) {
    // beginTransmission acquires the exclusive Wire lock but sends no bytes.
    wire_.beginTransmission(address);
    const auto accepted = wire_.write(tx, txLen);
    if (accepted != txLen) {
      discard(address);
      return Status::Error(Err::I2C_SHORT_TRANSFER, "Wire TX staging short", static_cast<std::int32_t>(accepted));
    }
    if (read) {
      const auto staged = wireResult(wire_.endTransmission(false));
      if (!staged.ok()) {
        discard(address);
        return staged;
      }
    }
    // Nothing reached the sensor during lock acquisition or TX staging.
    std::uint16_t timeout{};
    const auto admission = admitDispatch(start, budgetMs, read, timeout);
    if (!admission.ok()) {
      discard(address);
      return admission;
    }
    wire_.setTimeOut(timeout);
    return Status::Ok();
  }

  Status transfer(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                  std::uint8_t* rx, std::uint64_t start, std::uint32_t budgetMs) {
    if (retired_) return Status::Error(rx ? Err::I2C_BUS : Err::I2C_NOT_STARTED, "Wire bus retired after transfer fault");
    if (!wireTiming::timeoutFor(remainingUs(start, budgetMs) / 1000, sclHz_, rx != nullptr)) {
      return rx ? insufficient() : Status::Error(Err::I2C_NOT_STARTED, "Insufficient Wire callback budget");
    }
    std::uint8_t word[2]{};
    auto result = prepare(address, tx, txLen, rx != nullptr, start, budgetMs);
    if (!result.ok()) {
      if (!remainingUs(start, budgetMs))
        result = Status::Error(Err::I2C_TIMEOUT, "Wire staging deadline reached", result.detail);
      if (!rx) result.code = Err::I2C_NOT_STARTED;
      return result;
    }
    if (rx) result = readWord(address, word);
    else {
      counts_.increment(counts_.dataWrites);
      if (address == 0) counts_.increment(counts_.generalCalls);
      result = wireResult(wire_.endTransmission(true));
    }
    // Both addresses share Wire's SDK buffers. A fault after dispatch leaves
    // controller quiescence uncertain, so neither address can reuse them.
    result = finish(result, start, budgetMs, false);
    if (result.ok() && rx) {
      rx[0] = word[0];
      rx[1] = word[1];
    }
    return result;
  }
};

}  // namespace tmp11x_arduino
