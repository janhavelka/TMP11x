/// @file Config.h
/// @brief Exact model selection, borrowed transport binding and stable sensor settings.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "TMP11x/Status.h"

namespace TMP11x {

/// Exact BOM models. UNSELECTED requires an explicit choice before binding.
enum class Model : std::uint8_t {
  UNSELECTED = 0,     ///< Select the populated part before binding.
  TMP116,             ///< TMP116 grade with four EEPROM shadows.
  TMP116N,            ///< TMP116N accuracy grade, sharing the TMP116 ID.
  TMP117,             ///< TMP117 grade with optional hardware offset.
  TMP117M,            ///< TMP117M accuracy grade selected from the BOM.
  TMP117N,            ///< TMP117N accuracy grade selected from the BOM.
  TMP119,             ///< TMP119 grade, sharing the TMP117-family base ID.
};

/// Groups recognizable from the documented device ID fields.
enum class IdentityGroup : std::uint8_t {
  UNKNOWN,      ///< No compatible ID pattern recognized or no complete word observed.
  TMP116,       ///< Full-word ID shared by TMP116 and TMP116N.
  TMP117_LIKE,  ///< Base ID shared by TMP117, TMP117M, TMP117N and TMP119.
};

/// Hardware capabilities of a selected BOM model, independent of the
/// operations available in this library version.
struct Capabilities {
  bool hasOffset = false;            ///< Model supports a hardware temperature offset.
  bool hasAddressedReset = false;    ///< Model supports an addressed CONFIG reset command.
  std::uint8_t eepromWordCount = 0;  ///< Number of readable 16-bit EEPROM data shadows.
  bool hasEepromProgramming = false;  ///< Silicon supports programming the stored startup words.
  std::uint16_t storedConfigMask{};   ///< CONFIG bits backed by EEPROM, excluding MOD1 and commands.
  std::uint16_t traceabilityMask{};   ///< Bit (1 << pointer) protects each possible factory ID word.
};

/// True only for the six supported exact BOM model selections.
bool isValidModel(Model model) noexcept;

/// Copy the selected model's capabilities without I/O. INVALID_PARAM preserves @p out.
Status getCapabilities(Model model, Capabilities& out) noexcept;

/// True for unshifted seven-bit addresses 0x48 through 0x4B on the supported models.
constexpr bool isValidAddress(std::uint8_t address) noexcept {
  return address >= 0x48 && address <= 0x4B;
}

/// Stable desired operating mode. One-shot is a separate operation.
enum class Mode : std::uint8_t {
  CONTINUOUS = 0,     ///< Convert repeatedly at the configured cadence.
  SHUTDOWN = 1,       ///< Stop continuous conversions and retain TEMP.
};

/// CONV selector in TI table order. The effective period also depends on averaging.
enum class Cycle : std::uint8_t {
  CODE_0 = 0,         ///< 15.5 ms nominal cycle with one conversion per result.
  CODE_1,             ///< 125 ms nominal cycle with one conversion per result.
  CODE_2,             ///< 250 ms nominal cycle with one conversion per result.
  CODE_3,             ///< 500 ms nominal cycle with one conversion per result.
  CODE_4,             ///< 1 s nominal cycle with one conversion per result.
  CODE_5,             ///< 4 s nominal cycle with one conversion per result.
  CODE_6,             ///< 8 s nominal cycle with one conversion per result.
  CODE_7,             ///< 16 s nominal cycle with one conversion per result.
};

/// Number of conversions averaged per result. The enumerators encode the AVG field.
enum class Averaging : std::uint8_t {
  SAMPLES_1 = 0,      ///< Publish each conversion directly.
  SAMPLES_8,          ///< Average eight conversions per published result.
  SAMPLES_32,         ///< Average 32 conversions per published result.
  SAMPLES_64,         ///< Average 64 conversions per published result.
};

/// Threshold alert behavior or therm hysteresis behavior.
enum class AlertMode : std::uint8_t {
  ALERT = 0,          ///< Latch high and low threshold events until acknowledged.
  THERM = 1,          ///< Use the high and low limits as a hysteresis pair.
};
/// Polarity of the physical ALERT pin assertion.
enum class Polarity : std::uint8_t {
  ACTIVE_LOW = 0,     ///< Assert ALERT by pulling the line low.
  ACTIVE_HIGH = 1,    ///< Assert ALERT by releasing the line to its pull-up.
};
/// Source routed to the physical ALERT pin.
enum class PinFunction : std::uint8_t {
  THRESHOLD = 0,      ///< Route the comparator indication to ALERT.
  DATA_READY = 1,     ///< Route conversion readiness to ALERT.
};

/// True for stable settings. Raw continuous alias and one-shot encodings are excluded.
constexpr bool isValidMode(Mode mode) noexcept { return mode <= Mode::SHUTDOWN; }
/// True for the eight documented CONV codes.
constexpr bool isValidCycle(Cycle cycle) noexcept { return cycle <= Cycle::CODE_7; }
/// True for the four documented AVG codes.
constexpr bool isValidAveraging(Averaging averaging) noexcept {
  return averaging <= Averaging::SAMPLES_64;
}
/// True for either documented alert mode.
constexpr bool isValidAlertMode(AlertMode mode) noexcept { return mode <= AlertMode::THERM; }
/// True for either documented assertion polarity.
constexpr bool isValidPolarity(Polarity polarity) noexcept { return polarity <= Polarity::ACTIVE_HIGH; }
/// True for either documented ALERT pin source.
constexpr bool isValidPinFunction(PinFunction function) noexcept {
  return function <= PinFunction::DATA_READY;
}

/// Exact signed limit values in counts of 1/128 degree Celsius.
struct Limits {
  std::int16_t lowCounts = -32768;  ///< Low limit, defaults to -256 degrees Celsius.
  std::int16_t highCounts = 24576;  ///< High limit, defaults to 192 degrees Celsius.
};

/// Copyable desired profile. Defaults are software targets until verified on hardware.
struct SensorSettings {
  Mode mode = Mode::CONTINUOUS;                      ///< Replayable mode.
  Cycle cycle = Cycle::CODE_4;                       ///< CONV field selector.
  Averaging averaging = Averaging::SAMPLES_8;        ///< AVG field selector.
  AlertMode alertMode = AlertMode::ALERT;            ///< Threshold event semantics.
  Polarity polarity = Polarity::ACTIVE_LOW;          ///< Pin assertion polarity.
  PinFunction pinFunction = PinFunction::THRESHOLD;  ///< Pin signal source.
  Limits limits{};                                   ///< Both limit words. THERM requires lowCounts <= highCounts.
  /// Volatile hardware offset in 1/128 degree Celsius counts. Disengaged preserves the live calibration.
  /// An engaged value, including zero, requires TMP117/M/N or TMP119 and is replayed on recovery.
  std::optional<std::int16_t> managedOffsetCounts{};
};

/// Complete one synchronous write to a seven-bit address within the supplied ms budget.
/// Return terminal status. OK confirms all bytes transferred. Borrow the TX buffer only
/// for the call. The budget includes lock acquisition and the adapter must report shorts.
/// A register write supplies three bytes in order: pointer, MSB, LSB.
/// Return I2C_NOT_STARTED only with positive proof that the target transaction
/// never started, even if a separate mux selection ran. Once START is possible
/// report the actual transport error. Every other write outcome counts as attempted.
using I2cWriteFn = Status (*)(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                              std::uint32_t timeoutMs, void* user);

/// Complete one synchronous, combined write/read with a repeated START within the ms budget.
/// OK confirms both lengths. Lend neither buffer beyond return and report a short transfer
/// as an error. The same lock budget applies. Return a terminal read status.
/// I2C_NOT_STARTED is reserved for I2cWriteFn and maps to I2C_ERROR here.
/// A word read sends one pointer, reads the MSB with ACK, then the LSB with NACK and STOP.
using I2cWriteReadFn = Status (*)(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                                  std::uint8_t* rx, std::size_t rxLen, std::uint32_t timeoutMs,
                                  void* user);

/// Receive without sending a pointer. Borrow @p rx only for this synchronous call.
/// Report the actual byte count in @p received even on failure. OK requires
/// exactly @p rxLen bytes, with NACK and STOP after the last byte. The budget
/// includes lock acquisition. Return a terminal read status as for I2cWriteReadFn.
using I2cReceiveFn = Status (*)(std::uint8_t address, std::uint8_t* rx, std::size_t rxLen,
                                std::size_t& received, std::uint32_t timeoutMs, void* user);

/// Restrict an installed receive callback before dispatch. A null hook always disables both frames.
enum class ReceiveScope : std::uint8_t {
  BOTH,                ///< The installed callback handles either frame.
  ALERT_RESPONSE_ONLY, ///< One byte at 0x0C. No pointer-retained reads.
  RETAINED_TEMP_ONLY,  ///< Two bytes at the bound sensor address. No alert scan.
};

/// Report monotonic elapsed milliseconds floored to the clock tick and truncated to 32 bits.
using NowMsFn = std::uint32_t (*)(void* user);
/// Synchronously report the physical GPIO level in @p high on success with terminal status.
using GpioReadFn = Status (*)(bool& high, void* user);

/// Binding and desired profile copied on acceptance. The owner serializes access, keeps
/// resources and contexts alive through the last callback, and prevents callback re-entry.
/// Contexts may be null when the corresponding callbacks support it.
struct Config {
  Model model = Model::UNSELECTED;          ///< Explicit BOM choice required.
  std::uint8_t i2cAddress = 0;              ///< Explicit seven-bit address required.
  I2cWriteFn i2cWrite = nullptr;            ///< Required write callback.
  I2cWriteReadFn i2cWriteRead = nullptr;    ///< Required combined write/read callback.
  void* i2cUser = nullptr;                  ///< Borrowed context shared by the bus callbacks.
  std::uint32_t i2cTimeoutMs = 50;          ///< Per-callback cap in ms, in [1, INT32_MAX].
  /// Whole-call budget in ms for synchronous apply, adoption, image capture, scratch,
  /// blocking programming, reload verification, trigger-only, addressed and segment
  /// resets, timed idle checks and alert scans, in [1, INT32_MAX].
  std::uint32_t operationTimeoutMs = 1000;
  NowMsFn nowMs = nullptr;                  ///< Optional for observations, required for timed work.
  void* timeUser = nullptr;                 ///< Borrowed clock context.
  std::uint32_t clockResolutionMs = 1;      ///< Clock tick in whole ms, in [1, INT32_MAX].
  GpioReadFn readAlertPin = nullptr;        ///< Optional physical ALERT level callback.
  void* gpioUser = nullptr;                 ///< Borrowed GPIO context.
  std::uint8_t offlineThreshold = 5;        ///< Positive consecutive tracked failure threshold.
  SensorSettings settings{};                ///< Stable desired settings and limit counts.
  I2cReceiveFn i2cReceive = nullptr;        ///< Optional retained TEMP (two bytes) or alert response (one at 0x0C).
  I2cWriteFn i2cGeneralCall = nullptr;      ///< Optional segment reset only. Address 0x00, one byte 0x06.
  ReceiveScope receiveScope = ReceiveScope::BOTH;  ///< Supported frames when i2cReceive is present.
  I2cWriteFn i2cScratchWrite = nullptr;    ///< Optional locked scratch write only. One mapped shadow word, never unlock.
  I2cWriteFn i2cSessionWrite = nullptr;    ///< Optional commissioning only. Unlock or one selected stored word.
};

}  // namespace TMP11x
