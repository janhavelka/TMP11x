#pragma once

#include <TMP11x/TMP11x.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#ifndef TMP11X_CLI_DEDICATED
#define TMP11X_CLI_DEDICATED 0
#endif
#ifndef TMP11X_CLI_PROGRAM
#define TMP11X_CLI_PROGRAM 0
#endif
#ifndef TMP11X_CLI_PROGRAM_FIXTURE
#define TMP11X_CLI_PROGRAM_FIXTURE 0
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE && !TMP11X_CLI_PROGRAM
#error "Simulated power and restart require the PROGRAM fixture"
#endif
#define TMP11X_CLI_DIRECT_PROGRAM (TMP11X_CLI_PROGRAM && !TMP11X_CLI_PROGRAM_FIXTURE)
#ifndef TMP11X_CLI_PROGRAM_RESET
#define TMP11X_CLI_PROGRAM_RESET 0
#endif
#if TMP11X_CLI_PROGRAM_RESET && !TMP11X_CLI_DIRECT_PROGRAM
#error "PROGRAM reset requires the direct PROGRAM journal"
#endif
#ifndef TMP11X_CLI_SEGMENT
#define TMP11X_CLI_SEGMENT 0
#endif
#ifndef TMP11X_CLI_BROADCAST
#define TMP11X_CLI_BROADCAST 0
#endif
#ifndef TMP11X_CLI_ARA
#define TMP11X_CLI_ARA 0
#endif
// SEGMENT is the native multi-instance rehearsal. Each direct board has one action.
#if TMP11X_CLI_SEGMENT + TMP11X_CLI_BROADCAST + TMP11X_CLI_ARA > 1
#error "Choose one segment profile"
#endif
#define TMP11X_CLI_HAS_SEGMENT (TMP11X_CLI_SEGMENT || TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA)
#if TMP11X_CLI_HAS_SEGMENT && (!TMP11X_CLI_DEDICATED || TMP11X_CLI_PROGRAM)
#error "Segment commands require a separate dedicated CLI"
#endif
#define TMP11X_CLI_SCRATCH (TMP11X_CLI_DEDICATED && !TMP11X_CLI_HAS_SEGMENT && !TMP11X_CLI_PROGRAM)
#if TMP11X_CLI_PROGRAM && !TMP11X_CLI_DEDICATED
#error "PROGRAM requires the dedicated CLI"
#endif
#if TMP11X_CLI_DIRECT_PROGRAM
#include "ProgramJournal.h"
#endif

namespace tmp11x_cli {

/// Adapter attempts since boot, including failures and health-neutral reads.
struct Counters {
  std::uint32_t pointerWrites{}, dataWrites{}, reads{}, muxWrites{};
  bool saturated{};
  std::uint32_t retainedReads{};  ///< Two-byte TEMP receives included in reads.
#if TMP11X_CLI_HAS_SEGMENT || TMP11X_CLI_PROGRAM_RESET
  std::uint32_t generalCalls{}, alertResponses{};  ///< Separate from register traffic.
#endif
};

/// Wire format fixed before boot. Selecting a format grants no device permissions.
enum class Protocol : std::uint8_t { V1 = 1, V2 = 2 };

#if TMP11X_CLI_SEGMENT || TMP11X_CLI_ARA
inline constexpr std::size_t alertCapacity = 5;  ///< Includes the terminating receive.
#endif
#if TMP11X_CLI_SEGMENT
inline constexpr char participants[] = "72,72,73";
/// Isolated native segment. The owner supplies a second binding of the primary
/// at 0x48 and a distinct peer at 0x49, all of the same selected BOM model.
struct FixtureSegment {
  TMP11x::Config transport{};
  TMP11x::TMP11x* alias{};
  TMP11x::TMP11x* peer{};
};
#elif TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA || TMP11X_CLI_PROGRAM_RESET
inline constexpr char participants[] = "75";  ///< Sole direct 0x4B instance.
#endif

#if TMP11X_CLI_PROGRAM_FIXTURE
/// Native supervisor's single-use handoff between owners of the same powered fake.
/// The saved plan leaves unlockStatus empty. Rebuild its static text on the new boot.
struct FixtureRestart {
  TMP11x::ProgramPlan plan{};
  TMP11x::Err unlockCode{};
  std::int32_t unlockDetail{};
  std::uint32_t resultRequest{}, request{};
  TMP11x::ProgramHistory history{TMP11x::ProgramHistory::UNKNOWN};
};
#endif

/// Borrowed board metadata and passive hooks. The owner keeps these valid
/// for the session. A discovery bit authorizes an ID read at 0x48 + bit index.
struct Platform {
  /// Nonzero boot nonce. Zero is reserved for the version bootstrap request.
  std::uint64_t session{};
  const char* firmware{};
  const char* build{};
  const char* target{};
  std::uint32_t busHz{};
  const TMP11x::Config* discoveryBinding{};
  std::uint8_t discoverMask{};
  void* user{};
  Counters (*counters)(void*){};
  /// Configured routes available to an explicit bind (bit zero selects 0x48).
  std::uint8_t bindMask{};
  /// Optional free-running microsecond counter, modulo 2^32, and its resolution.
  std::uint32_t (*nowUs)(void*){};
  std::uint32_t resolutionUs{};
  /// Select callbacks for a local model and address without changing the live controller.
  void (*configureTransport)(TMP11x::Config&){};
  /// Framing for the session, including bootstrap and unsolicited records.
  Protocol protocol{Protocol::V1};
#if TMP11X_CLI_SEGMENT
  const FixtureSegment* segment{};  ///< Borrowed complete list and separate bus hook.
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE
  /// Native fixture only. Reload the isolated fake without a bus command.
  TMP11x::Status (*cycleFixture)(void*){};
  /// Present only on the fixed-clock host fixture. The supervisor replaces the
  /// owner after draining the restart reply, before processing another request.
  FixtureRestart* restart{};
#elif TMP11X_CLI_DIRECT_PROGRAM
  ProgramStorage programStorage{};  ///< Required before any direct PROGRAM console bus access.
#endif
};

/// Space-separated machine fields. Invalid text or overflow poisons the reply.
class Fields {
 public:
  void add(const char* key, const char* value);
  void number(const char* key, std::int64_t value);
  void flag(const char* key, bool value) { add(key, value ? "1" : "0"); }
 private:
  friend class Reply;
  friend class Cli;
  void reset(char* buffer, std::size_t capacity);
  char* data_{};
  std::size_t used_{}, capacity_{};
  bool valid_{};
};

/// Capture one driver call's evidence before any console backpressure.
class Reply {
 public:
  TMP11x::Status status{};
  Fields terminal;
  Fields& addRow();
  /// Emit a retained driver result as an operation record before the retrieval terminal.
  Fields& addOperation();
 private:
  friend class Cli;
  void reset();
  bool valid() const;
  static constexpr std::size_t maxRows = 10;
  char terminalData_[600]{};
  char firstRow_[700]{};
  char rowData_[maxRows - 1][320]{};
  Fields rows_[maxRows]{};
  std::size_t count_{};
  bool overflow_{};
  bool operation_{};
};

// The pre-console exchange needs the same spelling without linking the route table.
inline constexpr std::array<const char*, 7> modelNames{
    "null", "TMP116", "TMP116N", "TMP117", "TMP117M", "TMP117N", "TMP119"};

/// Protocol spelling of the selected model, or "null" for an unknown selection.
inline const char* modelName(TMP11x::Model model) {
  const auto index = static_cast<unsigned>(model);
  return index < modelNames.size() ? modelNames[index] : "null";
}
const char* trustName(TMP11x::ConfigTrust trust);
const char* jobName(TMP11x::OperationKind kind);
const char* readName(TMP11x::ReadKind kind);
void sampleFields(Fields& fields, const TMP11x::Sample& sample);

void observe(TMP11x::TMP11x& device, const Platform& platform, const char* command,
             bool fresh, Reply& out);

/// One owner, one bound device. Constructor emits a bus-silent session header.
/// Keep longer-lived processors in application storage on small task stacks.
class Cli {
 public:
  Cli(TMP11x::TMP11x& device, Platform platform);
  Cli(const Cli&) = delete;
  Cli& operator=(const Cli&) = delete;
  /// Consume up to one 64-byte chunk. Caller retains every unconsumed byte.
  std::size_t feed(const std::uint8_t* bytes, std::size_t size);
  /// Mark a gap immediately before the next byte supplied to feed().
  void inputLost();
  /// Report an unterminated request at true stream EOF.
  void endInput();
  bool pending() const { return sent_ < size_; }
  /// Service the owner once per turn after feeding available input, even during
  /// output backpressure. A manual step and auto service share one poll budget.
  void service();
  /// Time until the next trace owner turn. Empty when capture is inactive.
  std::optional<std::uint32_t> traceWaitUs() const;
  /// Send at most 64 bytes. Writer returns the exact length accepted, including zero.
  std::size_t drain(void* user, std::size_t (*write)(void*, const std::uint8_t*, std::size_t));
 private:
  void completeLine();
  void frameError(const char* reason);
  void prepareRecord(const char* type, const Fields& fields);
  void nextRecord();
  void metadata();
  TMP11x::Status operate(std::string_view command, const std::string_view* args, std::size_t count);
#if TMP11X_CLI_HAS_SEGMENT
  TMP11x::Status runSegment(bool reset, const std::string_view* args);
#endif
  TMP11x::Status capturePowerOnImage();
#if TMP11X_CLI_SCRATCH
  TMP11x::Status scratchWrite(std::uint8_t index, std::uint16_t value);
#endif
#if TMP11X_CLI_PROGRAM
  void programFields(const TMP11x::ProgramPlan& plan);
  TMP11x::Status finishProgram(std::string_view command, std::uint32_t token, std::uint32_t witness);
#endif
  TMP11x::Status resetUnverified();
  TMP11x::Status job(const std::string_view* args, std::size_t count);
  TMP11x::Status startWatch(const std::string_view* args, std::size_t count);
  TMP11x::Status stopWatch();
  void serviceWatch();
  TMP11x::Status startTrace(std::uint32_t polls, std::uint32_t interval, std::uint32_t deadline);
  TMP11x::Status tracePage(std::uint32_t token, std::uint32_t page);
  TMP11x::Status releaseTrace(std::uint32_t token);
  void serviceTrace();
  void finishTrace(TMP11x::Err outcome);
  TMP11x::Config currentBinding() const;
  TMP11x::TMP11x& device_;
  const Platform platform_;
  TMP11x::IdentityInfo responseIdentity_{};
  Reply reply_{};
  char line_[257]{};
  std::size_t length_{};
  const char* discard_{};
  const char* command_{"null"};
  std::uint32_t request_{}, lastRequest_{};
  std::uint32_t imageRequest_{};  // Correlation only. The driver owns the image and its validity.
#if TMP11X_CLI_BROADCAST || TMP11X_CLI_ARA
  bool segmentIdentity_{};  // One explicit ID check per direct operation, independent of the cached raw ID.
#endif
#if TMP11X_CLI_PROGRAM
  TMP11x::OperationToken programToken_{};
  std::uint32_t finishToken_{};  // Wire correlation only. Never reconstruct an operation issuer.
  TMP11x::IdentityInfo programTarget_{};
#if TMP11X_CLI_PROGRAM_FIXTURE
  bool idleVerified_{};
  std::uint32_t cycleRequest_{};
#else
  ProgramJournal journal_{};
  void programLogFields();
  TMP11x::Status blockProgram();
  bool programBlocked_{};
  bool programPreimage_{};
  std::uint32_t idleRequest_{};  // Correlates an owner witness. Never initiates a power cycle.
#if TMP11X_CLI_PROGRAM_RESET
  bool resetAvailable_{};  // Only a retrieval on this boot arms one reset.
  std::uint32_t resetRequest_{};  // A timely aggregate ACK still needs a separate witness.
#endif
#endif
#endif
  std::uint64_t sequence_{};
  std::size_t nextRow_{};
  bool moreRecords_{};
  bool automatic_{true};
  bool stepped_{};
  struct Watch {
    std::uint32_t request{}, remaining{}, index{}, interval{}, timeout{}, lastTick{};
    TMP11x::OperationToken token{};
    bool writePossible{};
  } watch_;
  struct Poll {
    std::uint32_t index{}, start{}, end{};
    std::int32_t detail{};
    std::uint16_t raw{}, clearMask{};
    TMP11x::Err status{};
  };
  struct Bracket { Poll previous, ready; };
  // Reset only the scalar capture state on admission. Retained lengths delimit
  // these arrays, which stay in the CLI owner's storage, off the task stack.
  Bracket brackets_[96]{};
  Poll windowPolls_[32]{};
  struct Trace {
    std::uint32_t token{}, origin{}, target{}, interval{}, deadline{}, wireUs{}, due{};
    std::uint32_t windowStride{}, polls{}, ready{}, brackets{}, windowPolls{}, missed{}, late{};
    std::uint32_t minSpacing{}, maxSpacing{}, minDuration{}, maxDuration{}, maxSeparation{};
    TMP11x::Err outcome{};
    Poll last{};
    Counters before{}, after{};
  } trace_;
  char output_[1025]{};
  std::size_t size_{}, sent_{};
};

}  // namespace tmp11x_cli
