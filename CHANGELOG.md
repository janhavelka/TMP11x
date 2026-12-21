# Changelog

## Unreleased

EEPROM programming now checks partial THERM updates against the captured
defaults and verifies shutdown again after a busy final guard. Restart
records with impossible unlock results or inverted THERM targets keep the
device blocked. After a complete locked mismatch, the runner collects
the ID and data words while keeping both cycle reservations. Firmware
receipt checks reject scratch commands in legacy and ordinary images.
The serial runner stops polling on a premature unlock report. It also
refuses bus-wide commands when a fresh binding reports stale startup
or profile evidence or advertises PROGRAM reset. Protocol 2 rejects
contradictory idle job records. Scratch writes require a dedicated
profile without retained TEMP, PROGRAM or bus-wide capabilities.

The Arduino example refuses an already initialized I²C controller or a
mismatched Wire clock. Failed startup leaves the transfer history
unavailable. The example reserves GPIO19 and GPIO20 for USB and GPIO27–32
for quad SPI flash. A zero boot nonce leaves Wire closed. Wire snapshots
include the boot session ID, and PROGRAM startup rejects a transport from
another session. The adapter now charges fractional milliseconds spent
acquiring Wire and staging bytes before choosing an SDK timeout. The
standalone observation helper reports possible flag loss on failed reads.
Before and after each transfer, the Arduino example checks the I²C
controller, transaction interrupts, bus-clear request and both lines.
An unsafe sample blocks both addresses for the rest of that boot.

The Windows host runner uses anonymous pipes for the compiled CLI
fixture so it can run where named pipes are unavailable.

New Arduino and native ESP-IDF S2/S3 CLI builds use protocol 2. They
embed the selected profile, address mask, rate and route classes.
Ordinary profiles leave all optional bus frames disabled. A separate
S3 `retained` profile on each backend enables only the two-byte TEMP
receive at `0x4B` and 100 kHz. Existing v1 images and the host fixture's
default framing remain supported.

Added `scratch-write` to the dedicated protocol 2 fixture and S3 builds.
The runner captures all data shadows before and after a possible write
and checks the exact authorized index and value. Locked scratch can
obscure a factory ID until reload. It consumes no programming cycles.
Serial scratch now requires the same physical unit label in the grant
and in `--physical-unit`.

Added an offline `program-budget` check and a host ledger for paired
programming and restoration reservations. The ledger keeps charges
across unit moves and lost acknowledgements.

Added a host-only protocol 2 PROGRAM fixture for settings and persistent
data words. Each manual poll requires a matching token and nonvolatile
confirmation. Results retain original words, skipped and issued locations,
failures and reload requirements. Ordinary firmware profiles reject this grammar.

Separated simulated power and restart controls from the common PROGRAM
commands. A native test checks the direct owner's preimage, boot history
and idle evidence. Pending sessions block discovery even after unbind.
The direct console now records possible dispatch before polling. It
restores complete plans from an owner journal and blocks interrupted
jobs on restart. Native storage tests cover missing and stale records.
Added an append-only S3 storage example with explicit first enrollment.
Native tests interrupt each update and check the stored dispatch against
the pending result.
The native direct runner now stores the controller generation in the
per-unit budget ledger. It blocks reboot after a lost transition reply
and checks the original result request on a restored session.
The direct fixture now requires a fresh owner exchange before accepting
commands. The native runner can reopen the S3 partition double after
controller replacement and verify both reloads on the same fake.
Added bounded direct startup tests through Wire and IDF doubles.
A reported port error now retires the CLI stream, including when
a second command is already buffered.
The S3 startup example reads a local unit assignment and consumes
separate enrollment permission before writing generation one.
Its exclusive USB adapter rejects observed resets, disconnects and
overlapping requests. The Arduino and IDF S3 PROGRAM profiles now
require that exchange before opening I2C. Their receipts require a
single-app layout and import checks the complete flash manifest.
Added offline serial boot checks for previously enrolled units. The
owner verifies a separate checkpoint of the unit ledger, records its
open intent and rejects changed archives or unexpected boot replies.
Added offline paired reservations on the same stream. The protected
ledger keeps both charges until verified restoration and rejects
resuming writes after a restart.
Added offline manual PROGRAM dispatch through result retrieval. The
serial owner saves each possible write before polling and checks
counter changes, repeated guard reads and the returned plan.
Added offline verification of a retrieved or restored PROGRAM result.
The serial owner checks a separate power-cycle witness, locked readback
and a full power-on image. A restart cannot resume writes.
Added offline restoration on the same exclusive session. Require a
fresh matching capture, a distinct job and independent verification
before closing the visit or crediting skipped locations.
Ordinary serial campaigns keep these images blocked.
Added `program-dispatch` and `program-finish` for enrolled S3 units.
The runner checks fresh power-cycle evidence from an independent
observer and archives partial results. The tracked inventory still
blocks hardware admission.
Added a native PROGRAM test profile for a separately confirmed
general-call reset. Verify the same unit after a fresh idle check
and an independent reload witness. The offline `program-budget` command
checks the separate reset grant. The protected owner now rehearses
both resets on a port double. It records each intent before sending,
checks the witness against that request and blocks interrupted visits.
Added separate Arduino and IDF S3 `program-reset` builds for this
reload. Check counter capacity before dispatch and verify the reset
grammar, route classes and protected layout on receipt import.
Added `program-dispatch --reload general-call-reset` for the separate
S3 profile. Require sole participation, explicit reset confirmation
and a fresh independent witness per attempt. Retain the reset evidence
through interrupted readback. Reject empty or missing witness paths
before opening the port. Keep `program-finish` power-cycle only.
Added `--program-layout-only` to check the reserved flash regions
offline without creating an image receipt or flash manifest.

Added `program-fixture` to rehearse one PROGRAM job over native pipes.
The runner checks a simulated grant, reserves programming and restoration
before admission and checks each step against the transfer counters.
By default the visit remains open. With `--restore-after-reload` the
runner checks a simulated power cycle and readback after each session
that issued writes. It closes the visit only after verified restoration.
The simulated ledger records each possible write before its poll, keeps
typed terminal results and links issued locations to ID and data images
across reload. Lost replies leave the reservation open.
With `--restart-before-reload` and `--restore-after-reload` the host
fixture restores typed history on a fresh controller before verifying
the same powered fake. Interrupted jobs retain both charges.

Added a native `segment-fixture` rehearsal for general-call reset and
SMBus alert response. Each action requires its own grant and confirmation
with the complete participant list. The v2 fixture reports separate
transfer counts and retains incomplete scans.

Added separate `broadcast` and `ara` profiles for Arduino and IDF on S3.
Each requires a compatible identity check and the sole participant at
`0x4B`. Adapter snapshots count broadcasts and alert receives separately.
The serial runner accepts one confirmed action under an exclusive grant
and the matching receipt. It checks a fresh identity after binding and
preserves incomplete alert responses. Ordinary campaigns still refuse
both profiles.

The firmware checker and serial runner now validate protocol 2 receipts
against the linked board profile and route classes. All 52 accepted v1
images retain their existing classes, including four with trace support.

Added `reset-unverified` to the v2 host CLI and runner.
`resetUnverified(ResetEvidence&)` preserves preflight reads and physical
issuance across errors. A change of compatible revision now stops either
unverified overload before the guard. Both serial reset paths require a
named `addressed-reset` grant alongside exclusive volatile and observation
scope. The verified driver operation keeps its readback behavior.

Added `trigger-only` to the v2 host CLI and runner. The reply preserves
physical acknowledgement even on a late write. A subsequent `config` or
`status` reports READY attribution. All admitted board images still use v1.

Added `read-retained` to the v2 CLI and an opt-in runner check after
adoption. The runner verifies a two-byte receive without a pointer write
and checks that a failed receive leaves the cached sample intact.
Wire and IDF count retained attempts separately. The optional receive
remains disabled in default board builds.

Added witnessed power-on image capture and selected defaults comparison
to the v2 host fixture and runner. A complete capture reads nine words.
Comparison checks the selected bits without further sensor access.

Added synchronous and cooperative verify-only adoption to the v2 host
fixture and runner. A complete live match installs the requested profile
without writing registers. Partial evidence survives a failed comparison
or cancelled job.

Added `unique-id` to protocol v2 in the host CLI fixture and Python
runner. It reads the model's three or four raw EEPROM shadows and reports
unknown provenance. Current board images continue to use v1.

Added `writeEepromScratch()` for a single volatile shadow write. It requires
explicit traceability-loss acknowledgement and a separate, default-off
`Config::i2cScratchWrite` hook. It returns the original shadow words and
checks the lock immediately before writing. A shadow that contradicts a
qualified power-on image stops the write and invalidates startup evidence.

Added `readPowerOnImage()` and `comparePowerOnDefaults()` for checking
selected startup settings before initialization. All six models report
the stored CONFIG mask, hardware programming capability and the pointers
that may contain factory traceability data. Added `startProgram()` and
`programPowerOnDefaults()` for opt-in cooperative and blocking commissioning.
Both verify shutdown, unlock and poll selected writes through idle.
Persistent data words require explicit traceability-loss acknowledgement.
Added `restoreProgrammingSession()`, `verifyProgrammingIdle()` and
`verifyProgrammingReload()` to recover pending sessions and check each
issued word after a witnessed reload. Matching readback preserves the
original write uncertainty and cycle charge. `Config::i2cSessionWrite`
defaults to null.

Added `scanAlertResponses()` for bounded, opt-in SMBus alert response
receives. Callers retain raw replies and the reason the scan stopped.
`AlertStatus::lastResponse` keeps the latest matching byte separately
from events observed in CONFIG.

Added `generalCallReset()` with a separate opt-in `Config::i2cGeneralCall`
hook. An attempted reset invalidates all listed instances on the segment.
`verifyGeneralCallIdle()` checks one target and its aliases after a foreign
unlock under restored exclusive ownership.

Added `readRetainedTemperature()` for repeated TEMP reads under exclusive
pointer ownership. The optional `Config::i2cReceive` callback defaults to
null. Call `invalidateRetainedPointer()` when switching routes.

Write adapters can report `I2C_NOT_STARTED` when no sensor transaction
began. A refused first write preserves the previous settings and trust.
Job results retain the refusal separately from the last physical status.

Timed continuous reads schedule their first CONFIG check from a known
mode entry using the active conversion estimate plus slack. Adoption and
subsequent polls use the nominal cycle. Fresh samples still require READY.

Added `OperationSnapshot::nextPollAtMs`, `operationActive()` and
`resultPending()` for cooperative scheduling. The settings snapshot exposes
EEPROM unlock, startup and READY evidence. The shared-bus example skips
parked jobs and invalidates cached mux routes after faults or lost continuity.

Added `adopt()` and cooperative `startAdopt()` to verify a live profile
without writing data. The evidence overload and the job result report
partial observations and consumed flags.

Added guarded `triggerOneShot()` with issuance evidence and
`ConfigurationObservation::triggerReady` for later completion checks.

Added `resetUnverified()` for bound TMP117/M/N and TMP119 devices with
UNKNOWN trust. It uses guarded live CONFIG and leaves verification to the caller.

## 1.0.0 — 2026-12-11

First release. The public C++17 API under `include/TMP11x/` is stable from
this version; incompatible changes will need a new major version.

**Supported.** Explicit BOM selection of TMP116, TMP116N, TMP117, TMP117M,
TMP117N and TMP119 with model-gated operations: bus-silent binding, identity
checks, guarded volatile initialization, recovery and settings, latest,
fresh and one-shot reads, limits and alert events, hardware offset (TMP117/M/N
and TMP119), read-only EEPROM shadows, addressed reset (TMP117/M/N and
TMP119), register diagnostics, passive transport health and cooperative
owner-driven jobs. Arduino and native ESP-IDF examples for ESP32-S2 and
ESP32-S3, an ESP32-P4 shared-bus consumer, the protocol-v1 CLI, and the
Python HIL runner.

**Physically qualified.** One owner-confirmed TMP117AIDRVR at `0x4B` on an
ESP32-S3, with Arduino and native ESP-IDF at 400 and 100 kHz. It passed:

- the read-only and volatile campaigns;
- 8 h READY, watch and one-shot soaks;
- 20-iteration endurance loops;
- MCU reboot recovery.

A second TMP117-compatible unit passed the same campaigns; its exact part
is unverified.

**Not physically qualified.** TMP116/N, TMP117M/N and TMP119; the ALERT pin
level; ESP32-P4 hardware; adapter callback wall time and post-fault
quiescence; the firmware-timed DATA_READY trace on hardware.

**Not included.** EEPROM programming and power-on defaults, general-purpose
EEPROM word writes, general-call reset, SMBus alert response, verify-only
adoption and pointer-retained reads. Their contracts are documented. This
release refuses them before any I²C transfer.

**Known device behavior.** A CONFIG or TEMP read that coincides with the end
of a conversion can hide one DATA_READY indication. The README gives the
measured rates and polling guidance.

### Changes

- The CLI adds a firmware-timed CONFIG trace (`trace-ready`, `trace-page`,
  `trace-release`), and the HIL runner adds trace capture, fitting and sweep
  campaigns. Timing verdicts now use model-specific conversion limits.
  Host-fixture and CI tested; not yet run on hardware.

- The HIL runner refuses mutating runs while a unit has an unverified
  restoration from an interrupted run. The exit status of an MCU reboot
  command is recorded rather than trusted, and repeat runs record why each
  iteration did not pass.

- Documented the commissioning and bus-level operation contracts for the
  features listed under "Not included".

- The HIL runner adds stage 41 volatile campaigns (mode and one-shot, averaging
  timing and abort, alert latches and therm hysteresis, offset capture and
  restore, invalidate and recover) and finite watch and one-shot soaks, each
  with a persisted baseline, write attribution and verified restoration.
  Polling reports PASS, INCONCLUSIVE or NOT RUN per experiment.

- Documented gaps between DATA_READY indications on a TMP117 fixture and
  their correlation with CONFIG polling near the predicted conversion end.
  The README gives measured loss rates by poll spacing and bus rate, and how
  to keep them rare. The HIL runner adds a read-only READY soak with
  unobserved-indication accounting and an external raw archive.

- The HIL runner admits firmware through a checked image inventory built from
  per-build CI receipts, accepts a reviewed interpretation bound to the digest
  of an original prose grant, and adds a read-only READY polling campaign.

- Added `TMP11X_ADDRESS` to the Arduino and native ESP-IDF observation
  examples for sensors strapped to `0x49`, `0x4A` or `0x4B`. The Arduino CLI
  compiles out HAL logs and keeps SDK and S3 ROM text off its USB console.

- Added the checked public Doxygen reference, model-specific configuration
  documentation and a troubleshooting guide for readings, recovery and jobs.

- Added the relocatable native CMake package and `TMP11x::TMP11x` target.
  Package checks compile and run source, extracted and installed consumers.

- Added the Python HIL runner for the shared CLI. It verifies six-model
  observations, checks finite watches and jobs on the compiled fixture, and
  records serial campaigns and optional guarded cycle restoration.

- Corrected Arduino S2 USB receive backpressure and added command-local write
  counts and continuous-fresh job readiness evidence for the HIL runner.

- Attached protocol v1 to the Arduino and native ESP-IDF S2/S3 consoles.
  Added typed volatile settings, lifecycle, owner-driven jobs and finite watch.
  Job results retain physical outcomes through timeout or cancellation.

- Added the shared observation CLI, versioned byte protocol and compiled host
  fixture. Native tests exercise parser recovery, passive job inspection and
  six-model read-only diagnostics.

- Added a native ESP32-P4 shared-bus example with board-supplied wiring,
  optional TCA9548A routes and an optional pinned TMP102 driver. The portable
  consumer reports each device's one-shot result and observation time. Mux
  selection and the following sensor transfer share one callback deadline.

- Added native ESP-IDF S2/S3 observation and minimal component apps, with
  checked transfer budgets, private SDK buffers and per-boot attempt counts.

- Added ESP32-S2 and ESP32-S3 Arduino observation profiles with
  application-owned Wire callbacks, transfer counters and boot identity.
  A failed or late dispatched transfer retires Wire for both addresses
  for the rest of the boot.

- Added the C++17 library target, ESP-IDF component metadata and native
  compile/link example.
- Added the generated public package version and linked version function.
- Added the host CTest entrypoint with version and register-ledger checks.
- Added portable status, binding, stable settings, model capabilities, and
  identity and sample evidence types with native tests for all six BOM models.
- Added model-specific register metadata and a private single-word I2C
  transport with clipped timeouts, guarded writes and native failure tests.
- Added private family validation for all six BOM models. A complete ID
  mismatch reports the observed word, recognized group and available revision.
- Added bus-silent bind, end and unbind on `TMP11x::TMP11x`. Bound callers
  can read the device ID or probe family compatibility before initialization.
- Added `healthSnapshot()` and `isOnline()` for passive transport inspection.
  Each tracked I2C callback updates saturating counters and records its
  completion time when a clock is available.
- Added signed TEMP and limit conversions and the managed `readLatest` and
  `readTemperature` entry points. A timely complete read updates the sample
  cache. The public calls require verified initialization.
- Added pure CONFIG encoding and decoding, settings validation, and comparison
  of CONFIG and both limit registers. CONFIG observations retain raw MOD, status
  flags and the read-clear mask for the observed comparator mode.
- Added synchronous `begin(config)`, `begin()` and `recover()` with timed startup,
  an operation-local EEPROM lock/busy check and guarded CONFIG and limit
  readback. Rejected bindings preserve the prior target. Failed writes retain
  the desired settings for explicit recovery.
- Added read-only CONFIG observation, whole-profile verification and a
  memory-only settings snapshot with per-register evidence and dirty causes.
  Applications can report external changes through `invalidateDeviceState()`
  and recover the desired profile under restored ownership.
- Added guarded mode, cycle and averaging setters and a bus-silent timing
  query for continuous cadence, standby, active block estimates and
  conversion-window budgets on all six model selections.
- Added continuous try-fresh and blocking reads and an explicit blocking
  one-shot from verified shutdown. Fresh samples require a guarded DATA_READY
  observation for the current profile and a timely combined TEMP read.
- Added guarded limit and alert setters, signed limit readback, and optional
  physical ALERT sampling. Applications can inspect and consume captured
  comparator events with their original source, separately from therm HIGH.
- Added signed hardware-offset readback on TMP117/M/N and TMP119 during
  guarded settings replay, explicit verification and typed reads. An
  unexplained change to unmanaged calibration invalidates initialization and pending readiness.
- Added opt-in volatile offset management through `managedOffsetCounts` and
  `setTemperatureOffset(celsius)`. Guarded replay writes and verifies the
  signed target, including zero. TMP116/N rejects management before I2C.
- Fresh samples carry observed unmanaged or verified managed offset counts.
  Latest reads on offset-capable parts leave attribution unknown. All TMP116/N
  samples report the hardware offset as unavailable.
- Added bound-only reads of individual EEPROM data shadows and an ID-first
  snapshot of lock, BUSY and the model's three or four shadow words.
  A failed scan reports the completed prefix and first unsuccessful pointer.
- Added guarded addressed reset on TMP117/M/N and TMP119 with timed identity,
  EEPROM guard and profile readback. Explicit recovery replays owned settings
  and preserves unmanaged calibration. TMP116/N refuses reset before I²C.
- Added checked single-register reads and an ID-first, ten-word register dump
  after binding. Results carry model-specific names, raw values, optional
  signed counts and read effects. A failed dump retains completed words and
  identifies flags the unsuccessful transfer may have acknowledged.
- Added guarded full-profile `configure` with immutable binding checks and
  public release of offset ownership. Added historical sample and elapsed-age
  queries, Celsius/Fahrenheit helpers and a callback-based native consumer.
- Added a cooperative operation slot with passive inspection, bounded polling,
  cancellation and token-matched result consumption.
- Connected initialization, configuration and recovery jobs to the guarded
  synchronous apply sequence. Polls resume startup and EEPROM waits. An
  interrupted write retains the full desired profile for explicit recovery.
- Added cooperative latest, continuous-fresh and shutdown one-shot reads.
  A TEMP word read at expiry stays in the timed-out result and leaves the
  historical sample intact. CONFIG flags remain available to the alert consumer.
- Fixed a cooperative TEMP read that could acknowledge DATA_READY after its
  deadline when the clock wrapped between the TEMP check and bus authorization.
