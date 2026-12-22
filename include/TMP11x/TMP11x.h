/// @file TMP11x.h
/// @brief Device binding, verified volatile initialization, transport health and measurement evidence.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "TMP11x/Configuration.h"
#include "TMP11x/detail/OperationBudget.h"

namespace TMP11x {

class TMP11x;

namespace detail {
struct Acquisition;
struct AcquisitionSteps;
struct Apply;
struct ApplySteps;
struct DeviceEvidence;
struct RegisterTransport;
struct Reset;
struct TransferResult;
struct LatestRead;
struct Operations;
struct ProgramSteps;
struct OperationTestAccess;
}

/// Operation that read CONFIG and observed its flags.
enum class ConfigReadSource : std::uint8_t {
  APPLY,         ///< Guarded profile apply or replay.
  OBSERVATION,   ///< A single managed CONFIG query.
  VERIFICATION,  ///< Read-only profile verification.
  ACQUISITION,   ///< Freshness preflight, shutdown baseline or readiness poll.
  RESET,         ///< Profile readback after an addressed reset command.
  DIAGNOSTIC,    ///< A health-neutral scalar read or ordered register dump.
  ADOPTION,      ///< Verify-only comparison before accepting a live profile.
  RESET_PREFLIGHT, ///< Live command input for resetUnverified().
  POWER_ON_IMAGE,  ///< CONFIG flags acknowledged during readPowerOnImage().
  PROGRAM,         ///< CONFIG readback during locked shutdown or after a witnessed programming reload.
};

/// Origin of the first pending alert-mode event. Later observations may add either flag.
struct AlertEventOrigin {
  ConfigReadSource source{};                   ///< Operation that acknowledged the event.
  ObservedMode mode{};                         ///< Operating mode decoded from the same CONFIG word.
  std::uint32_t profileGeneration = 0;         ///< Last verified generation at capture. See AlertStatus::mixedOrUnknown.
  std::optional<std::uint32_t> observedAtMs;   ///< Callback completion tick when available, including zero.
};

/// What a response can establish about the winning pin, independent of CONFIG flags.
enum class AlertPinEffect : std::uint8_t {
  UNSPECIFIED,  ///< Unknown responder, uncertain transfer, unverified route or DATA_READY routing.
  MAY_DEASSERT, ///< Threshold alert mode. The winning pin can release without a CONFIG read.
  THERM_HELD,   ///< Threshold therm mode. A response cannot clear an assertion.
};

/// One reported SMBus alert response byte. This is uncertain alert evidence.
struct AlertResponse {
  std::uint8_t raw = 0;  ///< Unmodified byte, even on a failed receive that reported data.
  bool transferOk = false;  ///< A complete successful receive, possibly late.
  bool listed = false;  ///< Address matches at least one listed instance. Other responders are unknown.
  AlertPinEffect pinEffect = AlertPinEffect::UNSPECIFIED;  ///< No claim about the current GPIO level.
  /// Decode the unshifted address without discarding unexpected values.
  std::uint8_t address() const noexcept { return raw >> 1; }
  /// Direction bit. One indicates above THIGH, zero below TLOW. Never infer the CONFIG flags.
  bool high() const noexcept { return (raw & 1u) != 0; }
};

/// Addressed CONFIG observations and separate bus response evidence. Excursions can coalesce.
struct AlertStatus {
  bool pendingHigh = false;    ///< At least one acknowledged above-high event since the previous take.
  bool pendingLow = false;     ///< At least one acknowledged below-low event since the previous take.
  bool possibleLoss = false;   ///< History may have a gap after a failed CONFIG read, alert response or state loss.
  bool mixedOrUnknown = false; ///< Mixed/unverified captures, or pending events retained across a reset attempt.
  std::optional<AlertEventOrigin> firstEvent; ///< Retained attribution while either event is pending.
  std::optional<bool> thermHigh;              ///< HIGH at the last applicable therm observation. LOW is always zero.
  std::optional<ConfigReadSource> lastConfigSource; ///< Source of the most recent complete CONFIG read.
  std::optional<std::uint32_t> lastConfigAtMs;      ///< Time of that read and of thermHigh when present.
  std::uint16_t readClearMask = 0; ///< Flags acknowledged by that read: 0xE000 in alert or 0x2000 in therm.
  std::optional<AlertResponse> lastResponse; ///< Latest matching response since takeAlertEvents(), separate from flags.
};

/// Per-instance evidence since the last accepted bind, end or unbind.
/// Each tracked target attempt contributes one outcome, even before initialization.
/// A write callback returning I2C_NOT_STARTED leaves all health fields unchanged.
struct HealthSnapshot {
  DriverState state = DriverState::UNINIT;  ///< State derived from tracked callbacks.
  bool initialized = false;                 ///< Managed initialization state at inspection.
  std::uint8_t consecutiveFailures = 0;     ///< Saturating failure streak, cleared by tracked success.
  std::uint32_t totalSuccess = 0;           ///< Saturating count of successful tracked callbacks.
  std::uint32_t totalFailures = 0;          ///< Saturating count of failed tracked callbacks.
  std::uint32_t lastSuccessMs = 0;          ///< Wrapping clock tick at the latest tracked success.
  std::uint32_t lastErrorMs = 0;            ///< Wrapping clock tick at the latest tracked failure.
  bool lastSuccessMsValid = false;         ///< A clock supplied lastSuccessMs, including a valid zero.
  bool lastErrorMsValid = false;           ///< A clock supplied lastErrorMs, including a valid zero.
  Status lastError{};                      ///< Latest tracked fault retained across success, or OK before any fault.
};

/// Selected target and complete ID evidence when available.
/// TMP116/N requires the full word 0x1116 and has no decoded revision.
/// TMP117/M/N and TMP119 require bits 11:0 to equal 0x117. Bits 15:12
/// carry the revision, which is valid even when zero.
/// The group describes the observed word even when it is incompatible with
/// the selection. The exact model and grade come from the BOM.
/// An explicit ID read publishes a complete word even on IDENTITY_MISMATCH.
/// A rejected or failed transfer leaves the previous observation intact.
struct IdentityInfo {
  Model model = Model::UNSELECTED;               ///< Exact model selected from the BOM.
  std::uint8_t i2cAddress = 0;                   ///< Bound unshifted seven-bit address.
  std::uint16_t raw = 0;                         ///< Complete raw ID word when rawValid is true.
  bool rawValid = false;                         ///< A complete ID word was observed.
  IdentityGroup group = IdentityGroup::UNKNOWN;  ///< Group recognized from the raw ID.
  std::uint8_t revision = 0;                     ///< Raw revision nibble when revisionValid is true.
  bool revisionValid = false;                    ///< The recognized group defines a revision field.
  bool compatible = false;                       ///< A complete observed word matches the selected model's ID rule.
};

/// Complete EEPROM_UL observation at pointer 0x04. Lock and BUSY can change between reads.
struct EepromLockObservation {
  std::uint16_t raw{};                       ///< Complete register, including unused bits 13:0.
  std::optional<std::uint32_t> observedAtMs; ///< Callback completion tick if a clock was bound.
  bool unlocked() const noexcept;            ///< EUN (bit 15) was set at this read.
  bool busy() const noexcept;                ///< BUSY (bit 14) was set at this read.
};

/// One addressed read of a volatile EEPROM data shadow.
struct EepromWordObservation {
  std::uint8_t pointer{};                    ///< Physical register selected for this word.
  std::uint16_t raw{};                       ///< First received byte in bits 15:8, second in bits 7:0.
  std::optional<std::uint32_t> observedAtMs; ///< Callback completion tick if a clock was bound.
};

/// Ordered, non-atomic observations. Each field describes only its own transfer.
struct EepromSnapshot {
  IdentityInfo identity{};                     ///< Bound model/address, plus ID evidence on a complete ID read.
  std::optional<std::uint32_t> identityAtMs;   ///< Completion tick of the ID observation, including zero.
  std::optional<EepromLockObservation> lock;   ///< Absent until the complete EEPROM_UL word is received.
  std::array<EepromWordObservation, 4> words{}; ///< Index 1 is words[0]. Only the first wordCount entries are valid.
  std::uint8_t wordCount{};                    ///< Number of complete shadow words in this scan.
  std::optional<std::uint8_t> failedPointer;   ///< First failed pointer, including DEVICE_ID on mismatch.
};

/// Acknowledge the risk of obscuring the factory ID in any general-purpose word.
enum class TraceabilityLoss : std::uint8_t {
  REFUSE,       ///< Preserve all mapped words.
  ACKNOWLEDGE,  ///< The owner accepts loss of traceability for this operation.
};

/// Evidence for one explicit, volatile shadow write. No automatic retry or reload.
struct ScratchResult {
  EepromSnapshot original{};  ///< Completed pre-write reads in map order, with the final lock observation.
  std::optional<Status> transferStatus{};  ///< Write callback result, even if late. Absent before dispatch.
  /// True if the target write might have started, including any ambiguous failure.
  bool attempted() const noexcept {
    return transferStatus && !transferStatus->is(Err::I2C_NOT_STARTED);
  }
};

/// Acquisition method used to obtain a sample.
enum class ReadKind : std::uint8_t {
  LATEST,            ///< Read the stored temperature word.
  CONTINUOUS_FRESH,  ///< Require a new continuous conversion for the current profile.
  ONE_SHOT,          ///< Require completion of an explicitly owned one-shot conversion.
};

/// Live profile evidence recorded at the time of an observation.
enum class ConfigTrust : std::uint8_t {
  UNKNOWN,   ///< No current profile verification evidence.
  DIRTY,     ///< An unresolved change or mismatch requires verified replay.
  VERIFIED,  ///< Owned settings were verified for the current profile generation.
};

/// One complete addressed diagnostic read. TEMP supplies a stored word with unknown
/// conversion freshness. The raw word alone cannot establish startup or sample validity.
struct RegisterObservation {
  IdentityInfo identity{};                   ///< Bound model/address and family evidence available at this read.
  std::uint8_t pointer{};                    ///< Exact register selector sent on the bus.
  std::uint16_t raw{};                       ///< Complete unsigned word, most significant byte first.
  std::optional<std::uint32_t> observedAtMs; ///< Completion tick in the binding's clock epoch, if available.
  std::uint16_t readClearMask{};             ///< Flag positions acknowledged by this read, including clear flags.
  ConfigTrust trust = ConfigTrust::UNKNOWN;  ///< Live profile trust after recording this word.
  bool startupReady = false;                 ///< The driver holds startup timing evidence for the target.
  std::uint32_t profileGeneration{};         ///< Last verified generation, initially zero before replay or adoption.

  /// Static register label for this BOM model, or UNKNOWN for an unmapped selection.
  const char* name() const noexcept;
  /// Signed counts of 1/128 degree Celsius for TEMP, either limit or a supported OFFSET.
  /// Other register types, including all EEPROM data shadows, have no decoded temperature.
  std::optional<std::int16_t> signedCounts() const noexcept;
};

/// Ordered, non-atomic dump. Only words[0..wordCount) contain completed observations.
struct RegisterSnapshot {
  IdentityInfo identity{};                    ///< Target and ID evidence from this scan only.
  std::array<RegisterObservation, 10> words{}; ///< Transfer order, including any complete incompatible ID.
  std::uint8_t wordCount{};                    ///< Number of complete raw words in this scan.
  std::optional<std::uint8_t> failedPointer;   ///< First unsuccessful pointer, including an incompatible ID.
  std::uint16_t possibleReadClearMask{};       ///< Flags the failed transfer might have acknowledged.
};

/// First unresolved cause of lost profile trust.
enum class DirtyReason : std::uint8_t {
  NONE,               ///< No unresolved change.
  READBACK_MISMATCH,  ///< A complete owned register differed from its expected value.
  AMBIGUOUS_WRITE,    ///< The callback failed after a write was attempted.
  INCOMPLETE_APPLY,   ///< Replay started writing and has yet to verify the entire target.
  PROGRAM_SHUTDOWN,   ///< Commissioning interrupted the live profile with a locked shutdown.
};

/// Field bits for profile evidence and power-on default selection.
enum class SettingsField : std::uint8_t {
  CONFIG = 1,      ///< Stable CONFIG fields at 0x01.
  LOW_LIMIT = 2,   ///< Complete TLOW word at 0x03.
  HIGH_LIMIT = 4,  ///< Complete THIGH word at 0x02.
  OFFSET = 8,      ///< Complete hardware offset word at 0x07 on capable models.
};

/// Complete temperature limit or calibration word in units of 1/128 degree Celsius.
struct LimitObservation {
  std::uint16_t raw{};   ///< Two received bytes in register bit order.
  std::int16_t counts{}; ///< Signed two's-complement interpretation of raw.
  std::optional<std::uint32_t> observedAtMs;  ///< Wrapping completion tick when available.
};

/// Hardware calibration uses the same signed word and completion tick as a limit.
using OffsetObservation = LimitObservation;

/// Separate the software target, latest complete observations and whole-profile verification.
struct SettingsSnapshot {
  SensorSettings desired{};                       ///< Owned replay target.
  std::optional<ConfigurationObservation> config; ///< Last complete CONFIG since invalidation or write.
  std::optional<LimitObservation> low;             ///< Last complete TLOW since invalidation or write.
  std::optional<LimitObservation> high;            ///< Last complete THIGH since invalidation or write.
  ConfigTrust trust = ConfigTrust::UNKNOWN;        ///< Current live profile trust.
  DirtyReason dirtyReason = DirtyReason::NONE;     ///< First unresolved cause, retained while the target needs replay.
  std::uint8_t affectedFields = 0;                 ///< Owned registers written or found different while dirty.
  /// Fields completed by the last verification or post-reset scan, including late complete reads.
  /// Explicit invalidation or the first replay write attempt clears this mask.
  std::uint8_t verificationReads = 0;
  std::uint32_t verifiedGeneration = 0;            ///< Generation established by the last full replay or adoption.
  std::optional<std::uint32_t> verifiedAtMs;       ///< Last successful full check, including read-only verification.
  std::optional<OffsetObservation> offset;          ///< Last complete OFFSET, including the word that exposed drift.
  bool eepromUnsafe{};  ///< Possible unlock. Invalidation alone cannot clear a commissioning session.
  bool startupReady{};  ///< The required startup wait has been established for this device.
  bool readyPending{};  ///< Unconsumed DATA_READY evidence for the current generation, possibly held by a job.
};

/// Owner evidence for interpreting a successful comparison of live settings.
enum class ReloadEvidence : std::uint8_t {
  UNKNOWN,                 ///< No claim about nonvolatile contents.
  SAME_TARGET_UNCHANGED,   ///< Known reload of this target, exclusive ownership and no writes since.
};

/// Observations from one adoption attempt. Absent fields had no complete read.
struct AdoptionEvidence {
  std::optional<ConfigurationObservation> config; ///< Last complete CONFIG, possibly BUSY.
  std::optional<LimitObservation> high;            ///< THIGH at comparison.
  std::optional<LimitObservation> low;             ///< TLOW at comparison.
  std::optional<OffsetObservation> offset;         ///< Managed or unmanaged calibration on capable models.
  std::optional<std::uint8_t> failedPointer;       ///< First failed read or comparison, if any.
  std::uint16_t observedFlags{};                   ///< Historical HIGH, LOW and READY across all CONFIG reads.
  bool possibleLoss{};                            ///< A failed CONFIG read may have consumed flags.
  bool liveMatch{};                               ///< Complete, timely match accepted as the new profile.
  bool comparedDefaultsMatch{};                   ///< Compared fields only, conditional on owner reload evidence.
};

/// One unverified addressed reset. Complete reads survive a late return or live-state invalidation.
struct ResetEvidence {
  std::optional<std::uint32_t> identityAtMs;     ///< Complete ID tick. See identityInfo() for the word.
  std::optional<EepromLockObservation> lock;     ///< Last complete EEPROM_UL, including EUN or BUSY.
  std::optional<ConfigurationObservation> config; ///< Last complete CONFIG, possibly BUSY.
  std::uint16_t guardReads{};                    ///< Complete EEPROM_UL reads including paced renewals.
  std::uint16_t configReads{};                   ///< Complete flag-consuming CONFIG reads.
  std::uint16_t observedFlags{};                 ///< Union of HIGH, LOW and READY across those reads.
  std::optional<std::uint8_t> failedRead;        ///< Incomplete read attempt. CONFIG may have cleared flags.
  std::optional<std::uint16_t> commandWord;      ///< Actual CONFIG payload if a write was attempted.
  std::optional<std::uint32_t> completedAtMs;    ///< Attempt completion tick, including failure or timeout.
  bool acknowledged{};                          ///< Physical command acknowledgement, even if late.
};

/// Origin and trust of a sample's hardware-offset evidence.
enum class OffsetState : std::uint8_t {
  UNKNOWN,             ///< No offset evidence recorded.
  UNAVAILABLE,         ///< The selected model lacks a hardware offset.
  OBSERVED_UNMANAGED,  ///< Counts observed without taking ownership of the offset.
  VERIFIED_MANAGED,    ///< Counts verified as part of the owned profile.
};

/// Hardware calibration attributable to the conversion that produced a sample.
struct OffsetProvenance {
  OffsetState state = OffsetState::UNKNOWN;  ///< Origin and trust of the evidence.
  std::int16_t counts = 0;                   ///< Offset in units of 1/128 degree Celsius.
  bool countsValid = false;                  ///< The count field carries offset evidence.
};

/// A temperature word with separate acquisition, time, profile and freshness evidence.
/// A default value supplies no measurement evidence. The numeric value alone cannot
/// establish startup validity or freshness. Raw 0x8000 can be a startup or saturated word.
struct Sample {
  std::uint16_t raw = 0;                           ///< Temperature register word.
  std::int16_t counts = 0;                         ///< Exact signed counts of 1/128 degree Celsius.
  double celsius = 0.0;                            ///< Decoded temperature in degrees Celsius.
  std::uint32_t observedAtMs = 0;                  ///< Floor tick at read completion in the binding's epoch.
  bool timestampValid = false;                     ///< The supplied timestamp is valid, including zero.
  ReadKind acquisitionKind = ReadKind::LATEST;     ///< Acquisition method.
  bool freshConversion = false;                    ///< DATA_READY confirmed a completed conversion block for this acquisition.
  /// Last verified generation at observation. Compare within one instance's history,
  /// between accepted bind/end/unbind boundaries and before the 32-bit number is reused.
  std::uint32_t profileGeneration = 0;
  ConfigTrust configTrust = ConfigTrust::UNKNOWN;  ///< Profile trust at observation.
  OffsetProvenance offset{};                       ///< Hardware-offset evidence at observation.
};

/// Physical issuance evidence for one triggerOneShot() call. No conversion result is implied.
struct TriggerResult {
  bool acknowledged = false;                  ///< The trigger callback returned OK, even if late.
  std::optional<std::uint32_t> completedAtMs;  ///< Trigger callback completion tick, absent if no write was attempted.
  std::uint32_t profileGeneration = 0;         ///< Verified generation at the attempted write.
};

/// Owner request. READ also carries a ReadKind selector.
enum class OperationKind : std::uint8_t {
  INITIALIZE,         ///< Initialize the bound sensor with its desired profile.
  CONFIGURE,          ///< Apply and verify the admitted candidate settings.
  RECOVER,            ///< Replay the owned profile after loss of trust.
  READ,               ///< Acquire a sample using the admitted ReadKind.
  ADOPT,              ///< Verify a copied candidate without writing settings.
  PROGRAM,            ///< EEPROM commissioning, including locked preparation.
};

/// Explicit commissioning selection. Select at least one setting or data word.
/// A persistent data write can permanently destroy the factory traceability ID.
struct ProgramRequest {
  SensorSettings settings{};  ///< Valid target profile. Selected CONFIG requires shutdown, OFFSET a managed value.
  std::uint8_t fields{};      ///< SettingsField bit mask. Zero selects data words only.
  /// Entry i selects readEepromWord(i + 1). Disengaged entries are untouched.
  /// TMP116/N map indices 0..3 to 05..08. Other models map 0..2 to 05, 06, 08 only.
  std::array<std::optional<std::uint16_t>, 4> data{};
  TraceabilityLoss consent = TraceabilityLoss::REFUSE;  ///< ACKNOWLEDGE required for any selected data word.
};

/// Selection and observations for commissioning. Masks use bit (1 << register pointer).
/// One possible program per issued bit counts against endurance, including ambiguous writes.
/// An idle observation cannot establish stored values. Only a documented reload permits verification.
struct ProgramPlan {
  std::uint16_t selected{};               ///< Requested settings and explicitly selected data words.
  std::uint16_t skipped{};                ///< Selected words equal to the qualified image at comparison.
  std::array<std::uint16_t, 9> words{};   ///< Raw targets by pointer. Only selected entries are meaningful.
  EepromSnapshot original{};              ///< ID, original shadows for data requests and pre-shutdown guard.
  std::optional<Status> unlockStatus{};   ///< Unlock callback outcome, including a proven pre-START refusal.
  std::optional<std::uint32_t> lastPossibleWriteMs{};  ///< Unlock or latest program completion in the original epoch, if known.
  std::uint16_t issued{};                 ///< Location writes that may have reached the device.
  std::uint16_t ambiguous{};              ///< Issued locations whose callback failed or whose outcome was lost on restart.
  std::uint16_t completed{};              ///< Acknowledged locations followed by timely unlocked idle proof.
  std::uint16_t failed{};                 ///< Refused or interrupted locations, excluding unvisited selections.
  bool awaitingReload{};                  ///< Timed idle established after the sequence, including interrupted work.
  bool powerCycleRequired{};              ///< BUSY deadline or ambiguous location write forbids broadcast finish.
};

/// Owner evidence recovered after a controller restart. Device ID alone cannot establish continuity.
enum class ProgramHistory : std::uint8_t {
  UNKNOWN,             ///< Keep the bound target blocked until complete history is available.
  SAME_UNIT_COMPLETE,  ///< Original requests and all possible dispatches are accounted for on this unit.
};

/// Owner witnessed this physical unit reload and excluded all intervening writes.
enum class ProgramReload : std::uint8_t {
  UNKNOWN,                 ///< No verification permitted. A broadcast ACK alone is insufficient.
  SAME_UNIT_POWER_CYCLE,   ///< Independent power cycle, required after ambiguous programming or BUSY expiry.
  SAME_UNIT_GENERAL_CALL,  ///< Witnessed general-call reload from an eligible idle session.
};

/// Reload evidence. Masks use one bit per register pointer, as in ProgramPlan.
struct ProgramVerification {
  ProgramPlan session{};                   ///< Retained dispatch history, including charges even on a match.
  IdentityInfo identity{};                 ///< New device ID observation when available.
  std::optional<EepromLockObservation> lock;  ///< Latest complete EEPROM_UL read during verification.
  std::optional<std::uint8_t> failedPointer;  ///< Pending or failed read once verification starts.
  std::array<std::uint16_t, 9> words{};     ///< Raw readback by pointer. Use only entries in checked.
  std::uint16_t checked{};                 ///< Issued locations compared against their targets.
  std::uint16_t mismatched{};              ///< Checked locations differing under the stored masks.
  bool reloadedLocked{};                   ///< Lock and complete readback proven, even on mismatch.
};

/// An active request and its unconsumed terminal result both own the device.
enum class OperationState : std::uint8_t {
  FREE,               ///< The slot can admit a new request.
  ACTIVE,             ///< The owner advances this request by polling.
  RESULT_PENDING,     ///< A matching token can consume the retained terminal result.
};

/// Value identifying one admission during the issuing device's lifetime.
struct OperationToken {
  const TMP11x* issuer = nullptr;  ///< Stable address of the live instance.
  std::uint32_t serial = 0;        ///< Nonzero admission number, preserved across binding changes.

  /// True only when issuer and serial match.
  constexpr bool operator==(const OperationToken& other) const noexcept {
    return issuer == other.issuer && serial == other.serial;
  }
  /// Whether either part of the token differs.
  constexpr bool operator!=(const OperationToken& other) const noexcept { return !(*this == other); }
};

/// Passive copy of the slot. FREE has a default token and empty optional fields.
struct OperationSnapshot {
  OperationState state = OperationState::FREE;    ///< Ownership at the last serviced transition.
  OperationToken token{};                        ///< Identity of the occupying request.
  std::optional<OperationKind> kind;              ///< Active or retained operation kind.
  std::optional<ReadKind> readKind;               ///< Selector for a READ request.
  std::optional<Status> terminalStatus;           ///< Present only while the result is pending.
  bool writePossible{};                          ///< At least one data write may have reached the sensor.
  /// ACTIVE with no tick means poll now. A waiting job reports its earliest
  /// service tick from the last poll, modulo 2^32, including zero. FREE and
  /// RESULT_PENDING never have a wake tick. Only poll checks elapsed time.
  std::optional<std::uint32_t> nextPollAtMs{};
};

/// Terminal job evidence retained until a matching take, including on timeout or cancellation.
struct OperationResult {
  OperationToken token{};                        ///< Issuer and accepted serial.
  OperationKind kind{};                          ///< Request that produced this result.
  std::optional<ReadKind> readKind;               ///< Acquisition selector for READ.
  Status status{};                               ///< Logical terminal status.
  std::optional<Status> lastPhysicalStatus;       ///< Last target attempt, excluding a subsequent pre-START refusal.
  std::uint16_t callbackCount = 0;                ///< Adapter callbacks, including failures and pre-START refusal.
  bool writePossible = false;                    ///< At least one data write may have reached the sensor.
  std::uint16_t readClearMask = 0;                ///< Union of flag positions acknowledged by complete reads.
  std::uint16_t possibleReadClearMask = 0;        ///< Flags that failed reads might have acknowledged.
  std::uint16_t observedFlags = 0;                ///< HIGH, LOW and DATA_READY bits seen in complete CONFIG reads.
  std::optional<RegisterObservation> lastRead;    ///< Complete word only when the last callback was a successful read.
  std::optional<Sample> sample;                   ///< Measurement from a timely successful READ.
  bool readyAtAdmission = false;                 ///< A continuous-fresh job began with same-generation DATA_READY evidence.
  std::optional<AdoptionEvidence> adoption;       ///< Present for ADOPT, including partial scans and cancellation.
  /// Terminal I2C_NOT_STARTED write refusal, including its detail even when the deadline wins.
  std::optional<Status> writeRefusal{};
  std::optional<ProgramPlan> program;             ///< PROGRAM selection and original words, including partial reads.
  /// Excludes the single terminal write refusal and any separate mux transfers.
  /// Every combined read counts as an attempt, even on a routing failure.
  /// Consult board counters for actual controller dispatches.
  std::uint16_t targetAttemptCount() const noexcept {
    return writeRefusal && callbackCount ? callbackCount - 1 : callbackCount;
  }
};

/// Why a synchronous SMBus alert response scan stopped.
enum class AlertScanStop : std::uint8_t {
  REFUSED,          ///< Admission failed without bus traffic.
  ADDRESS_NACK,     ///< Identified address NACK with zero bytes. The only normal terminator.
  REPEATED_ADDRESS, ///< A responder appeared twice, even if its direction changed.
  WORK_LIMIT,       ///< No space for another possible response.
  DEADLINE,         ///< The whole-operation budget expired before or during a receive.
  INDETERMINATE,    ///< A failed or malformed receive could not identify an empty bus.
};

/// Scan outcome. Inspect the response prefix even when the scan did not finish normally.
struct AlertScanResult {
  Status status;  ///< OK only on ADDRESS_NACK. Both repeat and capacity stops report WORK_LIMIT.
  AlertScanStop stop = AlertScanStop::REFUSED; ///< Distinguishes terminal causes.
  std::size_t responseCount = 0;  ///< Bytes recorded, including repeat, late or failed replies with data.
  std::size_t callbackCount = 0;  ///< Receive attempts including a zero-byte terminator.
  std::optional<Status> lastTransferStatus{}; ///< Normalized last callback outcome, independent of expiry.
  std::size_t lastReceived = 0;  ///< Byte count reported by the last callback.
};

/// Receive one byte per callback at seven-bit 0x0C under exclusive segment ownership.
/// Supply a Config with i2cReceive enabled for ARA, bus context, clock and timeouts. List bound, free
/// instances on this route, including aliases. A possibly programming participant vetoes the scan.
/// An empty list leaves every address unknown.
/// The caller lends @p responses for @p capacity entries. Capacity also caps callbacks,
/// so allow room for the empty receive. No retries, per-device health charge or CONFIG reads.
/// Matching instances retain the latest uncertain reply. A failed transfer loses pointer
/// ownership across the list. An indeterminate receive risks alert loss on any participant.
AlertScanResult scanAlertResponses(const Config& transport, TMP11x* const* participants, std::size_t count,
                                   AlertResponse* responses, std::size_t capacity);

/// Segment outcome. No callback result establishes a reload or lock on any one device.
struct GeneralCallResult {
  Status status;  ///< Admission, transfer or operation deadline result.
  std::optional<Status> transferStatus{};  ///< Callback result even on late completion. Empty before dispatch.
  /// True unless admission failed or the adapter positively excluded START.
  bool attempted() const noexcept {
    return transferStatus && !transferStatus->is(Err::I2C_NOT_STARTED);
  }
  /// Aggregate ACK on the segment, including a late ACK.
  bool aggregateAck() const noexcept { return transferStatus && transferStatus->ok(); }
};

/// Issue one general-call reset (00, payload 06) using only the transport's
/// i2cGeneralCall, bus context, clock and timeouts. Missing hook returns UNSUPPORTED.
/// Hold exclusive segment ownership. Supply every reachable bound instance,
/// including aliases, and account for other responders. Omissions cannot be detected.
/// Requires a nonempty list, free slots and no unresolved programming or power-cycle
/// requirement. Any attempt, even a NACK, drops live proof on every participant.
/// No per-device health charge. Re-establish startup and lock on each device.
GeneralCallResult generalCallReset(const Config& transport, TMP11x* const* participants, std::size_t count);

/// After excluding external writes, supply all bound aliases of one physical target.
/// Wait at least 7 ms from entry then read 04 once, using the first alias's clock,
/// budget and tracked transport. A timely complete BUSY=0 qualifies that target
/// for general call only. This never clears an ordinary unlock or session lockout.
/// Repeat after any loss of exclusive ownership. A busy part returns MEASUREMENT_NOT_READY.
Status verifyGeneralCallIdle(TMP11x* const* aliases, std::size_t count);

/// One application-owned sensor and its evidence. Serialize all access, including
/// getters, outside the instance. Each callback must finish before returning.
/// Keep the instance at a stable address and its borrowed resources alive while bound.
/// While an operation or its result owns this instance, unrelated I2C, bind, begin,
/// end, unbind and invalidateDeviceState return BUSY with zero transfers.
/// With a retained binding, a changed compatible revision during initialization,
/// configuration, recovery or adoption stops at DEVICE_ID with INVALID_CONFIG.
/// Check the unit and route before retrying. Matching bits cannot prove continuity.
class TMP11x {
 public:
  TMP11x() = default;  ///< Construct an unbound device without invoking any hooks.
  TMP11x(const TMP11x&) = delete;             ///< The binding and operation slot have a single owner.
  TMP11x& operator=(const TMP11x&) = delete;  ///< Device state cannot be replaced by copying another owner.
  TMP11x(TMP11x&&) = delete;                  ///< Tokens identify their issuer by its stable address.
  TMP11x& operator=(TMP11x&&) = delete;       ///< Outstanding tokens remain associated with their original instance.

  /// Request initialization of the bound target. Starts use zero I2C and set @p token
  /// only on admission (IN_PROGRESS). Poll checks identity, startup and EEPROM
  /// safety before replaying the owned profile. Admission reads the bound clock to start the deadline.
  /// @p nowMs is ignored.
  Status startInitialize(std::uint32_t nowMs, std::uint32_t timeoutMs, OperationToken& token);
  /// Request full-profile replay after failure or invalidation using the current binding.
  /// Poll verifies CONFIG, both limits and any managed offset. Admission, clock
  /// and token rules follow startInitialize().
  Status startRecover(std::uint32_t nowMs, std::uint32_t timeoutMs, OperationToken& token);
  /// Stage candidate settings by value on admission. All binding fields must match.
  /// Requires an initialized, verified profile. The candidate becomes desired at
  /// the first possible target write and stays dirty until verified. See configure().
  Status startConfigure(const Config& candidate, std::uint32_t nowMs, std::uint32_t timeoutMs, OperationToken& token);
  /// Copy a candidate for verify-only adoption. Requires the same uninitialized,
  /// UNKNOWN profile as adopt(). Poll reads the sensor without data writes.
  /// Only timely success changes the target. See OperationResult::adoption.
  Status startAdopt(const SensorSettings& candidate, std::uint32_t nowMs, std::uint32_t timeoutMs,
                    OperationToken& token);
  /// As startAdopt(), with explicit owner evidence about the last reload.
  /// Maintain exclusive ownership through completion. Timing and token rules follow startInitialize().
  Status startAdopt(const SensorSettings& candidate, ReloadEvidence reload, std::uint32_t nowMs,
                    std::uint32_t timeoutMs, OperationToken& token);

  /// Admit explicit EEPROM programming without bus traffic. Requires a free binding,
  /// clock, i2cSessionWrite and no unresolved EEPROM hazard. Hold exclusive ownership
  /// and reserve endurance before dispatch. IN_PROGRESS copies the selection and assigns
  /// @p token. The bound clock measures @p timeoutMs from admission and ignores @p nowMs.
  /// Poll can write shutdown, unlock and program selected words. Take OperationResult::program
  /// even on cancellation or failure. See programPowerOnDefaults() for finish requirements.
  Status startProgram(const ProgramRequest& request, std::uint32_t nowMs, std::uint32_t timeoutMs,
                      OperationToken& token);
  /// Request an initialized sensor's stored TEMP (LATEST), a new continuous result
  /// (CONTINUOUS_FRESH), or one guarded conversion in desired shutdown (ONE_SHOT).
  /// Fresh reads require verified settings. LATEST permits dirty settings and
  /// cannot establish freshness. Start and token rules follow startInitialize().
  /// CONTINUOUS_FRESH uses the same first check and pacing as readFreshBlocking().
  /// DATA_READY signals a complete averaging block. In continuous mode, TEMP
  /// byte latching during a concurrent update is undocumented. A timely sample
  /// carries the TEMP observation time. At expiry the cache retains its prior
  /// sample. A successful last read remains available in the result. Inspect
  /// OperationResult::observedFlags and OperationResult::possibleReadClearMask
  /// even on failure. A CONFIG or TEMP transfer can acknowledge flags before timeout.
  Status startRead(ReadKind kind, std::uint32_t nowMs, std::uint32_t timeoutMs, OperationToken& token);
  /// Service at most 32 phase dispatches and @p maxTransfers I2C callbacks.
  /// With a zero budget, an active job reads the bound clock to check expiry.
  /// The bound clock supplies time on every active poll. @p nowMs is ignored.
  /// A terminal status remains available on later polls until takeResult().
  Status poll(std::uint32_t nowMs, std::uint8_t maxTransfers);
  /// Retain CANCELLED for an active job without clock or I2C. A pending result
  /// returns BUSY. A free slot returns RESULT_NOT_AVAILABLE.
  Status cancel() noexcept;
  /// Copy the retained record to @p out and release the slot on a matching token.
  /// Returns OK even for a failed job. A failed take preserves the slot and output.
  Status takeResult(OperationToken token, OperationResult& out) noexcept;
  /// Copy slot identity, wait hint and terminal status without reading time or advancing the job.
  OperationSnapshot getOperationSnapshot() const noexcept;
  /// True while the slot needs poll service, including during a wait.
  bool operationActive() const noexcept { return _job.state == OperationState::ACTIVE; }
  /// True while a terminal result owns the slot until a matching takeResult().
  bool resultPending() const noexcept { return _job.state == OperationState::RESULT_PENDING; }

  /// Copy the selected target, hooks, transport policy and desired settings without I/O.
  /// INVALID_CONFIG preserves the previous target and evidence. Acceptance starts
  /// a new observation history. A known EEPROM unlock still blocks mutation.
  /// A pending reset at this address restarts its wait on the new clock.
  /// Checks all settings, including ordered THERM limits. Use begin() to apply
  /// the target or adopt() to verify a live profile without data writes.
  Status bind(const Config& config) noexcept;

  /// Validate the candidate profile, clock and operation budget before replacing the binding,
  /// then run begin(). Once accepted, the new target remains desired even after an I2C failure.
  Status begin(const Config& config);

  /// Apply the bound settings under stable power and exclusive ownership of this sensor.
  /// Requires nowMs and at least one clock tick of operationTimeoutMs. Checks identity,
  /// waits for startup, reads EEPROM_UL for locked/idle and verifies CONFIG and both limits
  /// through guarded shutdown and restoration of the desired mode. CONFIG reads consume flags.
  /// In shutdown, verifies an explicitly managed offset or observes existing calibration on capable models.
  /// A successful call admits readLatest().
  Status begin();

  /// Replay and verify the retained target with the same deadline and guards as begin().
  /// A failed write can leave partial changes and a DIRTY target. Recovery performs no reset
  /// or rollback. A known unlocked device requires external correction and invalidation.
  Status recover();

  /// Verify and adopt an already configured sensor under stable power and exclusive ownership.
  /// Requires a free, bound, uninitialized instance with UNKNOWN trust and a clock.
  /// Unresolved dirty fields return CONFIG_DIRTY even after invalidation. Use recover() first.
  /// Reads ID, EEPROM_UL, CONFIG, both limits and supported OFFSET without data writes.
  /// Library policy permits crossed ALERT limits. A THERM candidate with low > high
  /// returns INVALID_CONFIG before I2C. A live mismatch never repairs either limit.
  /// CONFIG can consume flags. Only a timely full match replaces the target and starts a generation.
  Status adopt(const SensorSettings& candidate);

  /// As adopt(candidate), replacing @p out with this attempt's evidence even on error.
  /// Supply SAME_TARGET_UNCHANGED only after a known reload with uninterrupted ownership
  /// and no intervening writes. Unmanaged calibration is observed but never compared.
  Status adopt(const SensorSettings& candidate, AdoptionEvidence& out,
               ReloadEvidence reload = ReloadEvidence::UNKNOWN);

  /// Apply candidate.settings under the existing binding. Requires initialization and verified trust.
  /// Every other Config field must equal the bound value. A mismatch returns INVALID_CONFIG
  /// before any callback. Preflight checks the currently owned profile. The first write attempt
  /// installs the candidate as the target for recover(), even on ambiguous failure.
  /// I2C_NOT_STARTED on that callback preserves the previous target and trust.
  /// Guarded shutdown, readback of the limits and supported offset, and final CONFIG verification
  /// precede success. Disengaging managedOffsetCounts preserves the live calibration.
  /// Both limits must match before enabling THERM. When leaving THERM for crossed
  /// limits, the driver verifies ALERT in shutdown before writing either limit.
  /// TMP116/N rejects any engaged offset, including zero, before I2C.
  Status configure(const Config& candidate);

  /// Issue one addressed Soft_Reset on an initialized, verified TMP117/M/N or TMP119.
  /// TMP116/N returns UNSUPPORTED before I2C. Under stable power and exclusive ownership,
  /// check EEPROM lock/busy, issue the command, wait at least 2 ms, read compatible ID,
  /// wait the separate 3 ms startup interval, then check lock/busy and read the full profile.
  /// A changed compatible revision stops verification at DEVICE_ID with INVALID_CONFIG.
  /// The reset command has already been sent in this case.
  /// Each wait includes one extra clock tick for the unknown completion phase.
  /// One operationTimeoutMs covers the entire call. If the startup wait reaches
  /// the deadline, return OPERATION_TIMEOUT without a post-reset guard read.
  /// CONFIG reads acknowledge flags. Inspect getSettingsSnapshot() for complete observations
  /// even on failure. CONFIG_MISMATCH identifies the first differing owned register.
  /// After any command attempt the device remains uninitialized. Historical alerts, samples
  /// and desired settings survive. Call recover() explicitly to replay the owned profile.
  /// I2C_NOT_STARTED still invalidates live state but leaves no command wait.
  Status reset();

  /// Issue one addressed reset on a bound, uninitialized TMP117/M/N or TMP119
  /// with UNKNOWN trust and no unresolved dirty fields. TMP116/N refuse without I2C.
  /// Requires a free slot and clock. One operationTimeoutMs covers identity, startup,
  /// EEPROM guard, flag-clearing CONFIG read and command using the observed stable bits.
  /// OK reports command acknowledgement only. Any command write attempt leaves trust UNKNOWN and
  /// retains the rounded 2 ms wait for the next initialization, adoption or reset.
  /// I2C_NOT_STARTED leaves trust UNKNOWN without a command wait.
  /// A changed compatible revision stops preflight with INVALID_CONFIG before the guard.
  /// Inspect getAlertStatus() for historical flags. No replay or post-reset readback.
  Status resetUnverified();

  /// Same operation, clearing out on entry and preserving partial evidence on failure.
  /// Acknowledgement establishes issuance only. Reload and relock effects are unknown.
  Status resetUnverified(ResetEvidence& out);

  /// Select continuous conversion or shutdown on an initialized, verified device.
  /// All three conversion setters use the binding's operation deadline and tracked
  /// transfers to check identity, EEPROM lock/busy and the current profile, enter
  /// shutdown, verify settings and restore the requested mode. Shutdown aborts a
  /// partial block. CONFIG reads acknowledge flags and retain alert evidence.
  /// Before the first write, a timely matching preflight can retain readiness
  /// for the current continuous generation.
  /// A timely final read establishes a new generation. After an attempted write,
  /// a failure retains the requested profile for recover(). Invalid selectors and
  /// known dirty profiles are rejected locally.
  Status setMode(Mode mode);

  /// Set the continuous CONV code through the same guarded sequence as setMode().
  /// Retains the desired mode and averaging. CONV has no effect on one-shot duration.
  Status setCycle(Cycle cycle);

  /// Select 1, 8, 32 or 64 conversions per result through the guarded setMode()
  /// sequence. Retains the desired mode and cycle. TEMP updates at block completion.
  Status setAveraging(Averaging averaging);

  /// Apply both signed thresholds in counts of 1/128 degree Celsius. THERM requires low <= high.
  /// The guarded shutdown sequence verifies each separate write and preserves an initially
  /// ordered pair for an ordered target. The pin can change between writes. After a partial
  /// change inspect getSettingsSnapshot() and use recover() to replay the retained target.
  Status setLimits(Limits limits);

  /// Apply a volatile offset on TMP117/M/N or TMP119 through guarded shutdown and readback.
  /// Accepts finite Celsius in [-256, 255.9921875], rounding half counts away from zero.
  /// If a previously managed offset has drifted, returns CONFIG_MISMATCH before any write.
  /// Zero explicitly manages zero. Recovery replays the requested counts after an attempted write.
  /// TMP116/N returns UNSUPPORTED without I2C. EEPROM contents are preserved.
  Status setTemperatureOffset(double celsius);

  /// Set comparator mode, open-drain polarity and pin routing through the guarded setMode()
  /// sequence. Entering THERM requires ordered limits. DATA_READY routes conversion readiness
  /// to the pin. ACTIVE_HIGH asserts by releasing the line to the board pullup.
  Status setAlert(AlertMode mode, Polarity polarity, PinFunction pinFunction);

  /// Report loss of stable power or exclusive access. Drops initialization, startup proof
  /// and live observations without calling any hooks. Keeps unresolved dirty fields,
  /// target, health, last verification and historical samples/events.
  /// Marks possible alert history loss. After external
  /// correction of a foreign unlock, this permits a fresh locked/idle check. Requires a binding.
  /// A commissioning session retains its own lockout across invalidation.
  Status invalidateDeviceState() noexcept;

  /// Read CONFIG once after initialization. Publishes a complete observation even on
  /// drift, latching DIRTY. Reading acknowledges DATA_READY and ALERT-mode latches.
  /// A failed transfer preserves @p out and may already have acknowledged hardware.
  Status readConfiguration(ConfigurationObservation& out);

  /// Read TLOW then THIGH in two tracked transfers after initialization. A complete pair is
  /// published even on drift, which latches DIRTY. A transfer failure preserves @p out and
  /// retains each completed observation in getSettingsSnapshot(). Neither read acknowledges flags.
  Status readLimits(Limits& out);

  /// Read the live hardware calibration in signed counts of 1/128 degree Celsius.
  /// Requires initialization on TMP117/M/N and TMP119. TMP116/N returns UNSUPPORTED
  /// without I2C. A complete read publishes the word. Managed mismatch marks the profile DIRTY.
  /// Unexplained unmanaged drift invalidates initialization and readiness. A failed read preserves @p out.
  Status readTemperatureOffset(std::int16_t& out);

  /// Sample the physical line once through the bound GPIO hook in owner context outside an ISR.
  /// UNSUPPORTED means the hook is absent. A hook returning IN_PROGRESS yields
  /// INVALID_CONFIG. A failed call preserves @p high. Sampling performs
  /// no pin setup or I2C and supplies no comparator, health or fresh-conversion evidence.
  Status readAlertPinLevel(bool& high) const;

  /// Read CONFIG, TLOW, THIGH and, on capable models, OFFSET after initialization.
  /// A transport fault stops the scan. An unmanaged offset change invalidates initialization.
  /// CONFIG_MISMATCH reports observed drift,
  /// CONFIG_DIRTY a matching scan with unresolved changes. Only guarded replay clears DIRTY.
  Status verifyConfiguration();

  /// Clear local observations, initialization and startup proof, keeping the bound
  /// target, desired settings and any unresolved dirty fields. An outstanding addressed-reset
  /// wait still applies before the next managed identity read. Safe to repeat.
  /// The physical power mode is untouched.
  Status end() noexcept;

  /// Clear local evidence and release the binding and its borrowed hooks without I/O.
  /// Safe to repeat on an empty instance.
  Status unbind() noexcept;

  /// Read DEVICE_ID once using the bound callback cap. Works before initialization
  /// and without a clock. A complete word updates @p out and the cached identity,
  /// including on IDENTITY_MISMATCH. A mismatch or a changed compatible revision
  /// invalidates live profile and startup evidence. NOT_BOUND and failed transfers
  /// preserve @p out and the cache.
  Status readIdentity(IdentityInfo& out);

  /// Perform the same health-neutral ID check as readIdentity and cache its evidence.
  /// Neither diagnostic establishes initialization or a power-on time.
  Status probe();

  /// Read one documented pointer at the bound address in one health-neutral transfer.
  /// Works immediately after bind(). Unknown identity is labelled in the result. A known
  /// mismatch blocks non-ID reads. Holes and aliases return INVALID_PARAM before I2C.
  /// Local refusal or transfer failure preserves @p out. A complete incompatible ID is
  /// published with IDENTITY_MISMATCH. TEMP acknowledges DATA_READY. CONFIG also acknowledges
  /// HIGH/LOW in alert mode. A failed attempt can still consume those flags. Complete words
  /// update live evidence, including drift or unsafe EEPROM state, without publishing a Sample.
  Status readRegister(std::uint8_t pointer, RegisterObservation& out);

  /// Read ID first, then 0x00 through 0x08 in order, once each. Every read uses the bound
  /// callback cap. TEMP precedes CONFIG, so its read can explain a clear DATA_READY in CONFIG.
  /// Local rejection preserves @p out. On ID mismatch or transfer failure, stop immediately
  /// and return its status with the completed prefix, failed pointer and possible flag loss.
  Status readRegisterSnapshot(RegisterSnapshot& out);

  /// Read one raw 16-bit volatile shadow (MSB first) in one health-neutral transfer after bind().
  /// One-based indices map to 0x05/06/07/08 on TMP116/N and 0x05/06/08 on TMP117/M/N and TMP119.
  /// NOT_BOUND, INVALID_PARAM (index outside the selected map), and a cached IDENTITY_MISMATCH
  /// reject before I2C. Unknown identity permits the read. All failures preserve @p out.
  Status readEepromWord(std::uint8_t index, std::uint16_t& out);

  /// After bind(), read DEVICE_ID, EEPROM_UL, then each mapped shadow in one-based order.
  /// Takes at most six health-neutral combined reads on TMP116/N or five on TMP117/M/N and TMP119.
  /// Each read uses the bound callback timeout. A clock is optional. No CONFIG or TEMP flags are consumed.
  /// On a transfer failure or incompatible ID, return its status and publish the completed prefix
  /// and failedPointer. Local rejection preserves @p out. EUN and BUSY are reported without polling.
  /// Observed BUSY discards cached DATA_READY evidence for fresh acquisition.
  /// Observed EUN blocks later guarded operations even if a subsequent shadow read fails.
  /// After external correction call invalidateDeviceState() before establishing startup again.
  /// All shadow values, including zero, are valid. Prior volatile writes can obscure factory data.
  /// Matching scans across power loss cannot establish continuity or factory identity.
  Status readEepromSnapshot(EepromSnapshot& out);

  /// Obscure one volatile data shadow until reload. Use the one-based readEepromWord() map.
  /// Require TraceabilityLoss::ACKNOWLEDGE, a clock, i2cScratchWrite and exclusive target
  /// ownership throughout. After compatible ID and startup, read all original shadows,
  /// then require one fresh locked, idle EEPROM_UL immediately before writing.
  /// One operationTimeoutMs covers at most seven tracked transfers. No unlock, persistent
  /// write or automatic verification. Replaces @p out even on failure. A late or failed
  /// attempt can change the live word. Preserve the originals and check before further use.
  Status writeEepromScratch(std::uint8_t index, std::uint16_t value, TraceabilityLoss consent,
                            ScratchResult& out);

  /// Capture startup shadows under stable power and continuous exclusive ownership.
  /// Require SAME_TARGET_UNCHANGED after a witnessed reload and no intervening data writes.
  /// Call on an uninitialized binding with a clock. One operationTimeoutMs covers ID,
  /// startup and separate reads of 0x04, 0x01 through 0x03 and 0x05 through 0x08.
  /// CONFIG can acknowledge alerts and READY. Replaces @p out even on failure,
  /// including late complete words. Only OK qualifies the image for comparison.
  /// A changed compatible revision returns INVALID_CONFIG before reading CONFIG.
  /// A one-shot CONFIG contradicts the witness. A timely idle read returns INVALID_CONFIG
  /// with the CONFIG evidence intact. Later one-shot observations also revoke comparison.
  /// Never writes or initializes.
  Status readPowerOnImage(ReloadEvidence reload, RegisterSnapshot& out);

  /// Compare the last qualified image on this binding without I2C. Keep exclusive
  /// ownership through comparison. Report any outside access via invalidateDeviceState().
  /// Select a nonzero mask of SettingsField bits. OFFSET requires managedOffsetCounts.
  /// On OK, @p matchingFields contains just the selected fields that match. Errors
  /// clear it. RESULT_NOT_AVAILABLE means no current image can justify skipping a word.
  Status comparePowerOnDefaults(const SensorSettings& settings, std::uint8_t fields,
                                std::uint8_t& matchingFields) const noexcept;

  /// Program selected SettingsField bits only. Same requirements and result as the
  /// ProgramRequest overload. Never selects general-purpose data words.
  Status programPowerOnDefaults(const SensorSettings& settings, std::uint8_t fields, OperationResult& out);

  /// Run startProgram() synchronously under operationTimeoutMs and consume its result.
  /// Replaces @p out even on rejection. Hold stable power and exclusive ownership.
  /// A qualified image skips matching selections. Otherwise each selected word costs
  /// a possible cycle. Preserve original shadows and charge every issued bit even on error.
  /// When changing CONFIG or limits, the merged THERM limits must be ordered.
  /// Without a qualified image the owner must check any omitted stored values.
  /// OK means all skipped or idle awaiting reload. After any possible unlock, retain
  /// ownership and use verifyProgrammingIdle() if needed before an eligible segment reset.
  /// Honor powerCycleRequired and call verifyProgrammingReload() after a witnessed reload.
  /// Never initiates reset, retries a write or installs the requested profile.
  Status programPowerOnDefaults(const ProgramRequest& request, OperationResult& out);

  /// Report possible programming on a fresh binding after controller restart, before bus use.
  /// Reconstruct @p history from durable values with static-lifetime status text. Never persist
  /// object bytes. The saved ID group and revision fields must match the raw word.
  /// The recorded unlock must have a possible target attempt and a terminal I2C result.
  /// UNKNOWN with an empty plan or invalid history returns EEPROM_UNSAFE and
  /// blocks the target until a complete record is supplied. Clears live proof and any prior
  /// idle permission. Cannot replace a known session or resume writes. No callbacks.
  Status restoreProgrammingSession(ProgramHistory evidence, const ProgramPlan& history) noexcept;

  /// After result consumption or restoration, hold exclusive ownership and list all bound,
  /// free aliases of this unit including this instance. Use the first alias's clock and
  /// operation budget to wait at least 7 ms from entry and read EEPROM_UL once.
  /// BUSY returns MEASUREMENT_NOT_READY. OK establishes idle for this session, preserving
  /// any power-cycle requirement. Never sends a reset or releases the write lockout.
  Status verifyProgrammingIdle(TMP11x* const* aliases, std::size_t count);

  /// Verify a pending session on the same bound unit after result consumption or restoration.
  /// Hold exclusive ownership from the witnessed reload through readback. One operationTimeoutMs
  /// covers ID, startup, locked idle polling and one read per issued word. CONFIG can consume flags.
  /// With CONFIG issued, a timely idle one-shot observation returns INVALID_CONFIG and
  /// retains the lockout. Its read effects remain visible even though CONFIG is unchecked.
  /// Replaces @p out even on rejection. Complete readback releases the lockout and leaves the
  /// device uninitialized, including CONFIG_MISMATCH. Incomplete verification retains the session.
  /// Never initiates reload, writes settings or refunds a possible cycle.
  Status verifyProgrammingReload(ProgramReload reload, ProgramVerification& out);

  /// Read the stored TEMP word once in either desired mode, including with dirty settings.
  /// Requires binding and managed initialization. A complete TEMP read acknowledges
  /// DATA_READY. It proves no new conversion, including when the word is 0x8000.
  /// Offset attribution is UNKNOWN on offset-capable parts and UNAVAILABLE on TMP116/N.
  /// On success, copy the sample to @p out and the cache with current profile evidence
  /// and an optional callback-completion timestamp. Any failure preserves both
  /// copies. An attempted TEMP read can consume DATA_READY even if it fails.
  Status readLatest(Sample& out);

  /// Receive two MSB-first bytes at the bound address without selecting a pointer.
  /// Requires the same state as readLatest(), i2cReceive enabled for TEMP (otherwise UNSUPPORTED)
  /// and an uninterrupted TEMP selection from a successful acquisition by this instance
  /// (otherwise MEASUREMENT_NOT_READY). Diagnostics never qualify. No fallback or retry.
  /// Success can be repeated and has the same sample, cache and DATA_READY effects as
  /// readLatest(). A failed receive preserves @p out and the cache but loses pointer
  /// and readiness evidence. Report route changes with invalidateRetainedPointer().
  Status readRetainedTemperature(Sample& out);

  /// Forget only the TEMP selection, without callbacks, even while a job owns the slot.
  /// Call on every route or mux change, including a switch away and back. If another
  /// owner may have accessed the device or power was lost, use invalidateDeviceState().
  void invalidateRetainedPointer() noexcept { _live.tempSelected = false; }

  /// Try once for a fresh continuous result under the verified profile.
  /// Check EEPROM lock/busy, consume same-generation ready evidence and read TEMP
  /// in one combined transfer. At most three callbacks, zero writes or waits.
  /// MEASUREMENT_NOT_READY leaves @p out and the last good sample intact.
  /// In alert mode, a CONFIG poll acknowledges HIGH and LOW and can deassert
  /// a comparator-routed ALERT pin. In therm mode, HIGH persists across the read.
  /// The sample records observed unmanaged or verified managed offset counts on capable parts.
  /// Continuous-update byte latching is undocumented.
  Status tryReadFresh(Sample& out);

  /// Wait for observed DATA_READY. After a known continuous entry the first
  /// timed check uses the upper active estimate plus 10 ms and tick rounding.
  /// Adoption and later polls use the nominal block period. Requires verified
  /// continuous mode and a monotonic clock. @p timeoutMs
  /// covers all callbacks and waits and must span at least one clock tick.
  /// WORK_LIMIT reports exhaustion of the finite work allowance. Each callback
  /// releases the bus. All failures preserve @p out and the previous sample.
  Status readFreshBlocking(Sample& out, std::uint32_t timeoutMs);

  /// Issue one trigger from verified shutdown. Read EEPROM_UL once, then write MOD=11
  /// only if locked and idle. EEPROM BUSY returns MEASUREMENT_NOT_READY without waiting.
  /// Requires a free slot and clock. operationTimeoutMs covers both callbacks.
  /// Replace @p out on every call, including an ambiguous write or late acknowledgement.
  /// No sample is produced. Check ConfigurationObservation::triggerReady on a later
  /// CONFIG read under exclusive ownership. After adoption, exclude any outstanding
  /// shot before relying on this evidence. A premature retrigger loses attribution.
  Status triggerOneShot(TriggerResult& out);

  /// Acquire one conversion block in verified shutdown. Guard and compare CONFIG,
  /// write explicit shutdown, consume stale readiness, then trigger exactly once.
  /// Poll after the model's upper active estimate and require new DATA_READY.
  /// Completion returns the sensor to physical shutdown with a stable TEMP word
  /// under exclusive ownership. Desired mode remains shutdown. The clock, budget
  /// and output rules follow readFreshBlocking(). A timeout can leave a shot active.
  Status readOneShotBlocking(Sample& out, std::uint32_t timeoutMs);

  /// Read once through readLatest and return its Celsius value in @p out on success.
  /// Use readLatest to inspect freshness, timestamp validity and profile provenance.
  /// A failed read can consume DATA_READY and leaves @p out untouched.
  Status readTemperature(double& out);

  /// Copy the last successfully acquired sample without calling any hooks. Its fresh flag,
  /// trust, generation and offset describe the original acquisition. Reconfiguration, drift,
  /// invalidation and reset retain this history. Accepted bind, end and unbind clear it.
  /// Returns MEASUREMENT_NOT_READY and preserves @p out when there is no cached sample.
  Status getLastSample(Sample& out) const noexcept;

  /// Return elapsed floor-clock milliseconds since the cached TEMP transfer completed.
  /// Uses one clock call and no I2C when a timestamp is available. The owner must rebind
  /// on clock restart and query within a difference of less than 2^32 ms between unwrapped
  /// floor readings. Empty cache or unknown timestamp returns MEASUREMENT_NOT_READY.
  /// A cached sample without a bound clock returns CLOCK_REQUIRED. Failure preserves @p age.
  Status getLastSampleAgeMs(std::uint32_t& age) const;

  /// Whether this instance holds an accepted target. All inspectors are bus-silent.
  bool isBound() const noexcept { return _config.model != Model::UNSELECTED; }
  /// Whether initialization by replay or adoption remains in effect.
  /// Inspect configTrust() separately after a failed replay.
  bool isInitialized() const noexcept { return _live.initialized; }
  /// Copy the current initialization flag and tracked transport history without calling any hooks.
  HealthSnapshot healthSnapshot() const noexcept;
  /// True when initialized and the last tracked state is READY or DEGRADED.
  /// Reads memory only. Profile trust and conversion freshness have separate evidence.
  bool isOnline() const noexcept;
  /// Copy the selected target and most recent complete ID, including any mismatch.
  IdentityInfo identityInfo() const noexcept { return _identity; }
  /// Copy the software target. An unbound device returns the default settings.
  SensorSettings desiredSettings() const noexcept { return _config.settings; }
  /// Return the current trust in the sensor's live configuration.
  ConfigTrust configTrust() const noexcept { return _live.trust; }
  /// Copy the target, observations and trust evidence without calling the bus or clock.
  SettingsSnapshot getSettingsSnapshot() const noexcept;

  /// Inspect retained alert events, their first source and the most recent therm observation.
  /// Memory only, including before initialization. CONFIG acknowledges alert events and DATA_READY.
  /// TEMP acknowledges DATA_READY alone. Therm HIGH changes at completed threshold comparisons.
  AlertStatus getAlertStatus() const noexcept { return _alerts; }

  /// Copy status to @p out, then clear pending events, their origin, lastResponse and loss indicators.
  /// Succeeds even with no pending event. Keeps the therm level and last read effects. Zero callbacks.
  Status takeAlertEvents(AlertStatus& out) noexcept;

 private:
  friend struct detail::Acquisition;
  friend struct detail::AcquisitionSteps;
  friend struct detail::Apply;
  friend struct detail::ApplySteps;
  friend struct detail::DeviceEvidence;
  friend struct detail::RegisterTransport;
  friend struct detail::Reset;
  friend struct detail::LatestRead;
  friend struct detail::Operations;
  friend struct detail::ProgramSteps;
  friend struct detail::OperationTestAccess;

  using OperationStep = Status (*)(TMP11x&, std::uint32_t remainingMs);
  struct ApplyState {
    enum class Phase {
      RESET_WAIT, IDENTITY, GUARD, CURRENT_CONFIG, CURRENT_LOW, CURRENT_HIGH, CURRENT_OFFSET,
      ADOPT_CONFIG, ADOPT_HIGH, ADOPT_LOW, ADOPT_OFFSET,
      WRITE_SHUTDOWN, VERIFY_SHUTDOWN, WRITE_FIRST_LIMIT, VERIFY_FIRST_LIMIT, WRITE_SECOND_LIMIT,
      VERIFY_SECOND_LIMIT, WRITE_OFFSET, READ_OFFSET, ENABLE_THERM, BASELINE, WRITE_MODE, FINAL_CONFIG
    };
    Phase phase = Phase::IDENTITY;
    Phase afterGuard = Phase::CURRENT_CONFIG;
    ReloadEvidence reload = ReloadEvidence::UNKNOWN;
    SensorSettings shutdown{};
    bool replayingTarget = false;
    bool lockedIdle = false;
    std::uint8_t firstLimit = 0;
    std::uint8_t secondLimit = 0;
  };
  struct AcquisitionState {
    enum class Phase { GUARD, PREFLIGHT, SHUTDOWN, BASELINE, TRIGGER, POLL, TEMP };
    Phase phase = Phase::GUARD;
    Phase afterGuard = Phase::POLL;  // CONFIG comparison to resume after a safe guard.
    std::optional<std::uint32_t> lastPollMs;
    std::uint32_t generation = 0;
    std::uint32_t firstWaitUs = 0;
    std::uint32_t intervalUs = 0;  // Poll interval after the first check.
    std::uint16_t shutdownWord = 0;
    bool lockedIdle = false;
  };
  struct ProgramState {
    enum class Phase { RESET_WAIT, IDENTITY, ORIGINALS, GUARD, SHUTDOWN, VERIFY, RENEW_GUARD, FINAL_GUARD,
                       UNLOCK, CHECK_UNLOCK, PROGRAM, CHECK_PROGRAM };
    std::uint8_t pointer = 0;
    bool awaitingIdle = false;  // A location was issued or BUSY was observed after unlock.
    Phase phase = Phase::IDENTITY;
  };
  struct OperationSlot {
    OperationState state = OperationState::FREE;
    OperationResult result{};
    SensorSettings staged{};
    detail::OperationBudget budget{};
    ApplyState apply{};
    AcquisitionState acquisition{};
    ProgramState program{};
    OperationStep step = nullptr;
    bool transferAvailable = false;  // One physical call per granted phase dispatch.
  };
  OperationSlot _job{};
  std::uint32_t _lastSerial = 0;  // Lifetime of this issuer, independent of the binding.

  static constexpr auto jobBusy = Status::Error(Err::BUSY, "Operation or result owns the device");
  bool jobOccupied() const noexcept { return _job.state != OperationState::FREE; }
  Status validateSameBinding(const Config& candidate) const noexcept;
  Status validateAdoption(ReloadEvidence reload) const noexcept;
  Status finishJob(Status status) noexcept;

  // Separate conversion attribution from permission to accept MOD=11 readback.
  enum class ShotState : std::uint8_t { UNKNOWN, QUIESCENT, MANAGED, TRIGGER_ONLY };

  // Current device knowledge expires on teardown or incompatible identity.
  // A pending FIRST_ACK origin belongs only to the operation that read the ID.
  struct LiveState {
    // Indexed by pointer. A caller's editable snapshot is never evidence for skipping a write.
    std::optional<std::array<std::uint16_t, 16>> powerOnImage;
    bool startupReady = false;
    bool initialized = false;
    bool tempSelected = false;
    ConfigTrust trust = ConfigTrust::UNKNOWN;
    std::uint32_t profileGeneration = 0;
    std::optional<std::uint32_t> verifiedAtMs;
    DirtyReason dirtyReason = DirtyReason::NONE;
    std::uint8_t affectedFields = 0;
    std::uint8_t verificationReads = 0;
    std::optional<ConfigurationObservation> config;
    std::optional<LimitObservation> low;
    std::optional<LimitObservation> high;
    std::optional<OffsetObservation> offset;
    bool offsetContinuityLost = false;  // A drift observation is historical until recovery reads OFFSET again.
    std::optional<std::uint32_t> baselineMs;
    std::optional<std::uint32_t> continuousEntryMs;  // Mode write completion until the first check.
    // Negative observations since the acquisition's guard. A later clear
    // CONFIG cannot undo BUSY or an ambiguous diagnostic transfer.
    std::optional<std::uint32_t> guardBusyMs;
    Status guardInterruption{};
    bool readyPending = false;
    bool readyHistoryUncertain = false;
    OwnedTrigger trigger = OwnedTrigger::NONE;
    ShotState shot = ShotState::UNKNOWN;

    DirtyReason unresolvedDirtyReason() const noexcept {
      if (trust == ConfigTrust::DIRTY && dirtyReason == DirtyReason::NONE) return DirtyReason::INCOMPLETE_APPLY;
      return dirtyReason;
    }
  };

  void clearObservations() noexcept;
  void clearLiveState() noexcept;
  void publishSample(const Sample& sample) noexcept;
  Status requireInitialized() const noexcept;
  Status readObservedRegister(std::uint8_t pointer);
  Status readDiagnosticWord(std::uint8_t pointer, RegisterObservation& out, bool timestamp);
  Status readEepromWords(EepromSnapshot& out, detail::OperationBudget* budget);
  Status applySettings(const SensorSettings& candidate);

  Config _config{};
  IdentityInfo _identity{};
  LiveState _live{};
  // An ambiguous command can outlive its binding. A new clock epoch needs a new wait origin.
  struct PendingReset {
    std::uint8_t address;
    std::optional<std::uint32_t> originMs;
  };
  std::optional<PendingReset> _pendingReset;
  AlertStatus _alerts{};
  // Sticky across ordinary begin/recover, teardown and rebind. The owner must
  // correct a known unlocked part before reporting device-state invalidation.
  bool _eepromUnsafe = false;
  // Remember addresses needing timed idle proof across invalidation and rebind.
  // The owner retains each instance with its physical segment and route.
  std::uint8_t _needsIdle = 0;
  std::uint8_t _confirmedIdle = 0;  // Timed observations under uninterrupted ownership.
  std::uint8_t targetBit() const noexcept {
    return static_cast<std::uint8_t>(1u << (_config.i2cAddress - 0x48));
  }
  // From possible unlock through verified reload. The job slot and binding can both expire first.
  std::optional<ProgramPlan> _session;
  HealthSnapshot _health{};
  std::optional<Sample> _lastSample;
};

}  // namespace TMP11x
