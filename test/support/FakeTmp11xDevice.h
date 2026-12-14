#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

#include "TMP11x/Config.h"

namespace TMP11x::test {

struct TransferOutcome;

// Tests seed complete register words, including ID and any programmed settings.
// The zero-initialized backing store carries no claim about factory contents.
struct FakeTmp11xDevice {
  explicit FakeTmp11xDevice(Model selected) : model(selected) {}

  using RegisterWords = std::array<std::uint16_t, 16>;
  Model model;
  RegisterWords words{};
  std::optional<std::uint8_t> selectedPointer;  // Shared by all fixture aliases.
  // Persistent cells by pointer. Only seeded participants reload on general call.
  std::optional<RegisterWords> generalCallImage;
  // Engaged only for a scenario's active threshold pin. Direction comes from
  // the scenario because TI leaves priority with both flags set unspecified.
  std::optional<bool> activeAlertHigh;

  // Install a scenario's register image with an empty conversion accumulator.
  void loadResetImage(const RegisterWords& image);
  // Start an external reload. On TMP116/N, the prose and tables conflict
  // about BUSY. The scenario chooses an interpretation; TMP117/119 report BUSY.
  enum class Tmp116LoadBusy { CLEAR, SET };
  void beginStartupLoad(Tmp116LoadBusy tmp116Busy);
  bool startupIgnoresWrite(std::uint8_t pointer) const;
  // Settled POR or external general-call reload, before the first conversion.
  // The source is an independently seeded programmed image in pointer order.
  void loadProgrammedStartup(const RegisterWords& programmed);

  // Arm one commissioning scenario on this physical target. Both gates default
  // off. Select session locations by (1 << pointer), or one scratch pointer.
  void armSession(std::uint16_t locations);
  void armScratch(std::uint8_t pointer);
  std::array<unsigned, 9> cycles{};  // Accepted physical programs, even if power is interrupted.
  std::uint32_t programMs = 7;       // Scenario duration, not a silicon maximum.
  std::uint32_t reloadMs = 0;        // Zero retains the existing settled reset fixture.
  Tmp116LoadBusy loadBusy = Tmp116LoadBusy::SET;
  void advanceMs(std::uint32_t elapsed);
  void powerOn();  // Reload the seeded cells and relock.

  // Simulate an interrupted supply with an explicit observed outcome. UNKNOWN
  // uses the supplied readback and remains marked until the cell is programmed.
  enum class InterruptedWord { OLD, NEW, UNKNOWN };
  void interruptPower(InterruptedWord outcome, bool unlocked, std::uint16_t unknownReadback);
  std::uint16_t unknownCells = 0;

  // Feed one synthetic ADC result in continuous mode. Block means must be
  // exactly representable and THERM limits ordered for a modeled comparison.
  // In both conversion modes a supported offset saturates the completed TEMP.
  // For nonzero offset, seed comparator flags in CONFIG for the scenario.
  bool addContinuousConversion(std::int16_t counts);

  // OS ignores CONV and stops after one complete AVG block. TI leaves MOD
  // readback unspecified; select 01 or 11 independently of physical completion.
  bool reportShutdownForOneShot = false;
  bool addOneShotConversion(std::int16_t counts);

  // The bus supplies the complete post-write word, including scripted failure effects.
  // SD discards a partial block. After another mid-block write, synthetic
  // conversions are unavailable until SD establishes a known accumulator.
  void applyConfigWord(std::uint16_t word);

 private:
  friend class FakeTmp11xBus;
  enum class Gate { OFF, SCRATCH, SHUTDOWN, VERIFY, UNLOCK, PROGRAM, STOPPED };
  Gate _gate = Gate::OFF;
  bool _guard = false;
  std::uint16_t _selected = 0;
  struct PendingWord {
    std::uint8_t pointer;
    std::uint16_t value;
  };
  std::optional<PendingWord> _pending;
  std::uint32_t _remainingMs = 0;  // Programming and reload are mutually exclusive.
  void observeRead(std::uint8_t pointer, Status status);
  bool permitsWrite(std::uint8_t pointer, std::uint16_t value) const;
  Status writeRegister(const std::uint8_t* tx, const TransferOutcome& outcome);
  void finishProgram(InterruptedWord outcome, std::uint16_t unknownReadback);

  bool addConversion(std::int16_t counts);
  std::int32_t _sum = 0;
  unsigned _count = 0;
  bool _blockUncertain = false;
  bool _explicitShutdown = false;
  bool _oneShotActive = false;
  bool _loading = false;
};

struct TransferOutcome {
  Status status{};                           // Raw adapter status, even an incoherent one.
  std::optional<std::size_t> receivedBytes{}; // By default a complete word on OK, zero bytes on error.
  bool consumeOnFailure = false;             // Device may acknowledge flags before failure.
  std::optional<std::uint16_t> failedWriteWord{};  // Explicit post-error word, or preserve old.
  // Script HIGH/LOW (bits 15:14) on a successful change of comparator mode.
  // TI leaves the transition unspecified. Therm mode only exposes HIGH.
  std::uint16_t comparatorFlagsOnModeChange = 0;
  bool ignoreSuccessfulWrite = false;  // A reset-load write may ACK without changing storage.
  // At an addressed reset attempt, optionally replace the words even on a
  // transport error. Unchanged words and a supplied image are model choices.
  std::optional<FakeTmp11xDevice::RegisterWords> addressedResetWords{};
  // Select which existing READY/alert latches disappear at the SD boundary.
  // Therm HIGH obeys hysteresis. Its value cannot be cleared by this mask.
  std::uint16_t clearOnShutdown = 0;
  // Explicit reply for foreign devices, reassertion or unspecified DATA_READY routing.
  std::optional<std::uint8_t> alertByte{};
};

struct TransferTrace {
  bool combinedRead;
  std::uint8_t address;
  std::size_t txLen;
  std::size_t rxLen;
  std::uint32_t timeoutMs;
  std::vector<std::uint8_t> tx;  // Copy of the supplied word frame.
  std::vector<std::uint8_t> rx;  // Only bytes actually delivered.
  Status result;
};

class FakeTmp11xBus {
 public:
  // The test owns each attached device for the duration of its use by this bus.
  bool attach(std::uint8_t address, FakeTmp11xDevice& device);

  static Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                      std::uint32_t timeoutMs, void* user);
  static Status writeRead(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                          std::uint8_t* rx, std::size_t rxLen, std::uint32_t timeoutMs,
                          void* user);
  static Status receive(std::uint8_t address, std::uint8_t* rx, std::size_t rxLen,
                        std::size_t& received, std::uint32_t timeoutMs, void* user);
  bool allowRetainedTemperature = false;
  bool allowAlertResponse = false;
  static Status generalCall(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                            std::uint32_t timeoutMs, void* user);
  bool allowGeneralCall = false;

  std::deque<TransferOutcome> script;  // One outcome per invocation, then normal completion.
  std::vector<TransferTrace> trace;    // One owned entry per callback, including failures.

 private:
  TransferOutcome nextOutcome();
  Status alertResponse(TransferTrace& frame, std::uint8_t& raw, std::size_t& received);
  Status transfer(bool combinedRead, std::uint8_t address, const std::uint8_t* tx,
                  std::size_t txLen, std::uint8_t* rx, std::size_t rxLen,
                  std::uint32_t timeoutMs);

  std::array<FakeTmp11xDevice*, 4> _devices{};
};

}  // namespace TMP11x::test
