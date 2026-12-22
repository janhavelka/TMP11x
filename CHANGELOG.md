# Changelog

## Unreleased

These changes are on `main`. The latest tagged release is
[1.0.0](https://github.com/janhavelka/TMP11x/tree/v1.0.0).
Rebuild the library and application together because public structures
have grown. Existing bindings leave the new transport callbacks disabled.
Ordinary initialization, recovery, settings and diagnostics still issue
no EEPROM programming or bus-wide commands.

### Driver and integration

- Initialization, configuration, recovery and adoption on a retained
  binding now stop at DEVICE_ID if a compatible revision changes.
  Addressed reset stops verification at that same check. Inspect
  the new raw ID and confirm the route before further writes.
- The native example now supplies simulated I²C callbacks and checks
  stored and fresh measurements on every model. Separate clients exercise
  public calls and two routed devices against the extracted package and
  the relocated CMake installation. The installed API is unchanged.

- Expanded native tests across all six models for address and identity
  rejection, interrupted configuration and acquisition, reset deadlines,
  GPIO failures and EEPROM snapshots across power loss. Clarified the
  existing timing and evidence contracts. The driver API is unchanged.
- `adopt()` and `startAdopt()` verify a live profile without data writes.
  Only a complete match installs the profile. A failed or cancelled check
  retains partial observations and any evidence of consumed flags.
- `triggerOneShot()` issues a single conversion from verified shutdown.
  Check `ConfigurationObservation::triggerReady` on a later CONFIG read.
  Timed continuous reads now schedule the first poll from the estimated
  conversion time after mode entry. Fresh samples still require DATA_READY.
- `resetUnverified()` can issue an addressed reset from a bound, uninitialized
  TMP117, TMP117M, TMP117N or TMP119 with unknown configuration trust.
  A changed revision stops preflight. Success confirms acknowledgement only.
  Use the `ResetEvidence` overload to inspect partial reads and issuance.
- Cooperative owners can use `operationActive()`, `resultPending()` and
  `OperationSnapshot::nextPollAtMs` to skip jobs waiting on a timer.
  Settings snapshots expose startup, EEPROM and READY evidence.
- Write callbacks can return `I2C_NOT_STARTED` only with proof that the
  target transaction never began. A refused first settings write preserves
  the previous target and trust. Job results distinguish refusal from the
  last physical transfer.

### EEPROM and power-on defaults

- `readPowerOnImage()` captures nine words after a witnessed reload.
  `comparePowerOnDefaults()` checks selected settings without further I²C.
  A qualified image lets programming skip matching words. A one-shot
  CONFIG contradicts an unchanged reload. It invalidates comparison
  and prevents an issued CONFIG from releasing a programming hold.
- `writeEepromScratch()` uses the separate `i2cScratchWrite` callback to
  change one locked shadow until reload. It preserves the original words
  and costs no programming cycle. Both scratch and persistent data writes
  require explicit acknowledgement of possible traceability loss.
- `startProgram()` and `programPowerOnDefaults()` use `i2cSessionWrite` to
  program selected defaults. A `ProgramRequest` can also select
  data words. Stored CONFIG requires shutdown.
  Partial THERM updates check the merged limits against a qualified image.
  Without one, the owner must check omitted values. A busy final guard
  forces another shutdown verification before unlock.
- After a possible unlock, retain the result and verify each issued word
  after a witnessed reload. Use `verifyProgrammingIdle()` when needed and
  honor `powerCycleRequired`. A matching readback cannot erase an ambiguous
  write or refund its cycle. After a controller restart,
  `restoreProgrammingSession()` accepts complete history for verification
  only. Inconsistent history keeps the device blocked.
  [Commissioning and recovery](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)

### Optional bus operations

- `readRetainedTemperature()` repeats a TEMP read without a pointer write
  under exclusive ownership. Call `invalidateRetainedPointer()` on every
  route change. A failed receive preserves the cached sample and loses
  pointer and readiness evidence.
- `scanAlertResponses()` retains raw responses and the reason a bounded
  SMBus scan stopped. Only an identified address NACK at `0x0C` with zero
  bytes completes the scan successfully. Set `Config::receiveScope` to
  restrict which frames the optional `i2cReceive` callback may receive.
- `generalCallReset()` uses `i2cGeneralCall` and invalidates every listed
  instance after any attempted broadcast. An aggregate ACK cannot prove
  an individual reload. A foreign unlock requires timed idle verification
  across aliases before broadcast. A pending power-cycle requirement
  blocks the reset even after BUSY clears.

### Firmware, CLI and hardware test runner

- S3 consoles stop parsing on possible RX overflow. Native IDF rejects
  a zero session draw before opening I²C. Volatile trials block replay
  on changed EEPROM evidence or unexplained settings after reboot.

- The runner retains the physical unit label across restoration checks
  and fixture moves. READY soaks reject late first indications and
  handle a clock wrap between CONFIG and TEMP.
- Added v2 typed profile checks, event consumption, retained pointer
  invalidation and a passive job wait hint. The stock runner exercises
  all six models on compiled pipes, checks dry-run limits and supports
  explicit BOM binding on a fresh v2 boot. The separate witnessed THIGH
  reset trial verifies restoration and retains a hold on uncertainty.
- New Arduino and ESP-IDF S2/S3 CLI builds use protocol 2. The native
  fixture defaults to v1 and accepts `--protocol 2`. New commands include
  `unique-id`, adoption, power-on capture and comparison, `trigger-only`
  and `reset-unverified`. Serial addressed resets require an explicit
  `addressed-reset` grant alongside exclusive observation and volatile access.
- Separate S3 profiles at `0x4B` and 100 kHz enable retained TEMP,
  scratch, general-call reset, SMBus alert response or programming.
  The runner checks each image against its declared build and routes.
  The [accepted inventory](https://github.com/janhavelka/TMP11x/blob/main/docs/accepted-images.json)
  now includes 25 v2 applications alongside the 52 v1 records. Physical
  use still requires review, CI and an appropriate fixture grant.
- Scratch writes require a matching `--physical-unit` and a dedicated
  image without retained TEMP, PROGRAM or bus-wide capabilities. Bus-wide
  actions each need their own confirmation and participant list. The
  runner rejects contradictory idle job records and stale binding evidence.
- `program-budget`, `program-fixture` and `segment-fixture` support offline
  checks. The per-unit ledger reserves programming and restoration before
  dispatch. The runner stops polling if the device reports a premature
  unlock. Lost replies keep both charges. If a complete readback after
  reload shows a mismatch, the runner records the ID and shadows and
  blocks restoration.
- S3 PROGRAM requires enrollment, an exclusive owner, a verified flash
  layout and independent reload evidence. `program-dispatch` runs the
  paired jobs. General-call reload requires the `program-reset` profile
  and a separate grant. `program-finish` can verify a saved power-cycle
  result only. Interrupted writes never resume.
  [Operator requirements](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#program-operator-commands)
- The Arduino example rejects a pre-owned controller or mismatched clock,
  reserves USB and flash pins, and checks bus state before and after each
  transfer. An unsafe sample disables both addresses until reboot. Wire
  accounts for lock and staging time and identifies the boot in snapshots.
  The observation helper reports possible flag loss on failed reads.
- The Windows runner uses anonymous pipes for the compiled CLI fixture.

## 1.0.0 — 2026-12-11

First stable C++17 API for TMP116, TMP116N, TMP117, TMP117M, TMP117N and
TMP119. Select the exact model from the BOM. Incompatible public API
changes require a new major version.

### Library and examples

- Application-owned I²C, bus-silent binding, guarded initialization,
  volatile settings, explicit recovery, passive health reporting and
  cooperative jobs with retained results.
- Latest, fresh and one-shot temperature reads, signed limits, ALERT
  events, register diagnostics and read-only EEPROM shadows. Hardware
  offset and addressed reset are available on TMP117 variants and TMP119.
- Relocatable CMake target `TMP11x::TMP11x`, ESP-IDF component, Arduino
  and native ESP-IDF S2/S3 examples, and a P4 shared-bus example.
- Protocol 1 CLI and Python runner with checked image identities, finite
  watches and soaks, volatile campaigns and restoration checks.

### Hardware evidence and limits

- An owner-confirmed TMP117AIDRVR at `0x4B` on ESP32-S3 ran read-only
  and volatile campaigns with Arduino and ESP-IDF. Testing included
  100 and 400 kHz operation and MCU reboot with the sensor powered.
  The second unit had a compatible ID but an unconfirmed part number.
  The first unit completed 28,800 fresh one-shots. The second completed
  a 28,800-sample watch. Both collected 28,800 samples in READY soaks.
- Both units restored the baseline in each of 20 endurance iterations.
  Some averaging timing checks were inconclusive. The runner still
  requires live verification of an interrupted restoration on the second
  unit. [First unit](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-10-likal-coils-u2-com3/README.md)
  · [Second unit](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-10-likal-coils-com18/README.md)
- Long soaks showed occasional gaps in DATA_READY indications. CONFIG
  or TEMP reads can consume READY. The exact timing of the clear remains
  unverified. The firmware-timed trace was tested on the host only.
- Other BOM variants, the physical ALERT pin, P4 hardware, adapter
  callback timing and controller quiescence after faults remained unqualified.
  EEPROM programming, scratch writes, adoption, retained TEMP reads and
  bus-wide operations were outside this release.

[Full 1.0.0 release notes](https://github.com/janhavelka/TMP11x/blob/v1.0.0/CHANGELOG.md)
