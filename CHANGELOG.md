# Changelog

All notable changes to TMP11x are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).
TMP11x uses [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed

- On Windows, the host runner now starts compiled fixtures given by
  relative paths with forward slashes.
- Comparator and THIGH marker trials block recovery writes when reset
  replies, transfer counts, readback or retained settings disagree.
  The comparator trial checks the session's initial register values.
  It cannot establish stored power-on defaults.
- Direct segment commands require a successful identity read with
  consistent status detail before dispatch.
- READY trace decoding rejects conflicting copies of a poll, impossible
  timing bounds and inconsistent overflow counts. A genuine overflow
  still leaves the capture inconclusive.

See the [audit results](https://github.com/janhavelka/TMP11x/blob/main/docs/reports/audit-corrections.md#independent-recheck)
for the host regressions and outstanding hardware checks.

<a id="110"></a>

## [1.1.0] - 2026-12-24

[Published release](https://github.com/janhavelka/TMP11x/releases/tag/v1.1.0)

**Upgrading from 1.0.0** — Rebuild the library and all consumers together.
Existing C++ calls remain available, but `Config`, the device object and
result structures have grown. Check exhaustive switches for new enum values
and update any exact CMake version pin. New I²C callbacks default to disabled.
Ordinary initialization, recovery, settings and diagnostics still perform
no EEPROM programming or bus-wide operations.

### Added

- `adopt()` and `startAdopt()` verify a powered sensor's live settings
  without data writes. Only a complete match installs the profile.
  Failed or cancelled checks retain partial observations and flag evidence.
- `triggerOneShot()` requests one conversion from verified shutdown.
  Check `ConfigurationObservation::triggerReady` on a later CONFIG read.
- `operationActive()`, `resultPending()` and `OperationSnapshot::nextPollAtMs`
  let the caller schedule cooperative jobs and collect results. Settings
  snapshots expose startup, EEPROM and READY evidence.
- `resetUnverified()` issues an addressed reset on a bound, uninitialized
  TMP117 variant or TMP119 with unknown configuration trust. Success
  confirms acknowledgement only. The `ResetEvidence` overload records
  partial reads and issuance.
- `readPowerOnImage()` captures nine words after a witnessed reload.
  `comparePowerOnDefaults()` checks selected settings without further I²C.
  A qualified image permits skipping matching words.
- `writeEepromScratch()` uses `i2cScratchWrite` to change one locked shadow
  until reload without spending a programming cycle. Scratch and persistent
  data writes require acknowledgement of possible traceability loss.
- `startProgram()` and `programPowerOnDefaults()` use `i2cSessionWrite` to
  program selected defaults or data words. Stored CONFIG requires shutdown.
  Partial THERM updates check merged limits against a qualified image.
  Without one, the owner must check omitted values.
- `verifyProgrammingIdle()` checks whether programming has finished.
  After a witnessed reload, `verifyProgrammingReload()` checks issued words.
  Retain the result after a possible unlock and honor `powerCycleRequired`.
  After a controller restart, `restoreProgrammingSession()` accepts complete history for
  verification only. Interrupted writes never resume. Matching readback
  does not refund a possible programming cycle.
  [Commissioning and recovery](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
- `readRetainedTemperature()` repeats a TEMP read without a pointer write
  under exclusive ownership. Call `invalidateRetainedPointer()` on every
  route change. A failed receive preserves the cached sample and loses
  pointer and readiness evidence.
- `scanAlertResponses()` records raw responses and the reason a bounded
  SMBus scan stopped. Only an identified address NACK at `0x0C` with zero
  bytes completes the scan successfully. `Config::receiveScope` restricts
  the frames accepted by the optional `i2cReceive` callback.
- `generalCallReset()` uses `i2cGeneralCall` and invalidates listed instances
  after an attempted broadcast. An aggregate ACK cannot prove individual
  reload. A foreign unlock requires idle verification across aliases and
  a pending power-cycle requirement blocks reset even after BUSY clears.
- New CLI commands cover identity words, adoption, power-on checks, profile
  diagnostics, events, job wait hints, retained TEMP, trigger-only and
  unverified reset. The runner supports explicit BOM binding on a fresh
  v2 boot and exercises all six models on host fixtures.
- Separate S3 profiles at `0x4B` and 100 kHz enable retained TEMP, scratch,
  general-call reset, SMBus alert response or programming. The PROGRAM
  runner requires enrollment, a per-unit ledger, a verified flash layout
  and independent reload evidence. General-call reload requires the
  `program-reset` profile and a separate grant. The ledger reserves
  programming and restoration before dispatch. Lost replies keep both
  charges.
  [Operator requirements](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#program-operator-commands)

### Changed

- Timed fresh reads use the active conversion estimate after continuous
  mode entry. Fresh samples still require DATA_READY.
- Write callbacks can report `I2C_NOT_STARTED` only with proof that the
  target transaction never began. A refused first settings write preserves
  the previous target and trust.
- The [native example](examples/native_consumer/main.cpp) exercises all
  six models on a simulated bus. Its [`readNextFresh()` helper](examples/native_consumer/read_temperature.h)
  waits one nominal period, then retries only `MEASUREMENT_NOT_READY`
  after 5 ms within a single deadline. This policy lives in the example.
  Separate clients check the public API and shared-bus ownership against
  the extracted package and relocated CMake installation.
- Arduino and native ESP-IDF S2/S3 consoles use protocol 2. The host
  fixture defaults to v1 and accepts `--protocol 2`. On Windows it uses
  anonymous pipes. Older firmware needs its original protocol, library
  version and image receipt.
- The runner checks image identity and routes. The
  [accepted inventory](https://github.com/janhavelka/TMP11x/blob/main/docs/accepted-images.json)
  includes 29 v2 applications and 52 historical v1 builds. Physical tests
  require review, CI and a specific fixture grant. Addressed resets
  require an explicit serial grant.
- The [four S3 timing builds](https://github.com/janhavelka/TMP11x/blob/main/docs/firmware-cli-handoff.md#s3-timing-builds)
  move selected diagnostic and I²C code into internal RAM, start trace
  timing after admission formatting and pace IDF USB replies by capacity.

### Fixed

- On a retained binding, initialization, configuration, recovery, adoption
  and addressed reset verification now stop at DEVICE_ID if a compatible
  revision changes. Confirm the route before further writes.
- A one-shot CONFIG contradicts a witnessed reload and invalidates
  comparison. It cannot release a hold when CONFIG was issued. A busy
  final guard forces another shutdown verification before unlock.
- Reversible trials preserve the physical unit label across fixture moves
  and stop replay on changed EEPROM evidence or unexplained settings
  after reboot. READY soaks check the first indication and handle clock wrap.
- Restore previews list the actual preflight commands. Each host fixture
  reports options for its compiled profile.
- The Arduino example checks bus ownership, clock and pins. S3 consoles
  stop parsing on possible RX overflow. Native IDF rejects zero session
  IDs before opening I²C.

**Hardware evidence from earlier builds on one TMP117AIDRVR**

- Arduino and native ESP-IDF on ESP32-S3 passed [warm adoption, retained
  TEMP and addressed reset trials](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-22-likal-coils-u2-com3/stress.md).
  After an initial cadence failure, a [12-hour Arduino watch](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-23-likal-coils-u2-com3/README.md)
  completed 432,001 stored TEMP reads. These can repeat a conversion.
- In the [timing retest](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-23-likal-coils-u2-com3/timing.md),
  both IDF AVG 1 console cases passed. All 204 traces met their schedule
  limits. Eighteen had no feasible timing fit. All 24 guarded and 12
  passive sweep repetitions at 5 ms resolved, with some inferred missing
  indications. These results apply to the tested images and fixture.

## [1.0.0] - 2026-12-11

First stable C++17 API for TMP116, TMP116N, TMP117, TMP117M, TMP117N and
TMP119. Select the exact model from the BOM. Incompatible public API
changes require a new major version.

### Added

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

**Hardware evidence and limits**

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
