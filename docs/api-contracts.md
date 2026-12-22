# TMP11x public API contract

This is the contract for the C++17 class `TMP11x::TMP11x`, included through
`<TMP11x/TMP11x.h>`. A bus owner can bind a sensor and inspect its registers
without changing its configuration. An application taking measurements
explicitly initializes a profile and chooses how to acquire each sample.
This guide covers `main`. See the [changelog](../CHANGELOG.md) for the
operations available in each release.
[Implementation owners and coverage](architecture.md).

## Available lifecycle and identity operations

Construct one `TMP11x::TMP11x` at a stable address per sensor. The owner
serializes every call, including local inspection. `bind(const Config&)`
validates the binding fields, every settings selector and the THERM limit
ordering before copying the target. An invalid candidate returns `INVALID_CONFIG` and preserves the
previous binding and observations. Every accepted bind, even to the same
route, starts a new observation history with unknown profile trust.

Use `isBound()` to check whether a binding exists and `identityInfo()` to
inspect the bound model, address and last complete ID locally. A new binding
has `rawValid == false`. `readIdentity(out)` and `probe()` each perform one
combined read using `i2cTimeoutMs` and cache a complete ID even on
`IDENTITY_MISMATCH`. Before binding, both return `NOT_BOUND` locally.
A transfer failure preserves the cached evidence and any caller output.
These operations need no clock.

`desiredSettings()` and `configTrust()` return the local target and current
trust. After an accepted bind, `isInitialized()` is false and trust is
`UNKNOWN`. A compatible ID or a failed transfer preserves initialization,
startup evidence and profile trust. A complete incompatible ID clears that
evidence and retains the desired settings. `begin(config)` requires a clock
and an operation budget of at least one tick before replacing the binding.
`begin()` and `recover()` establish startup timing from their own compatible
ID read when proof is missing. They verify CONFIG and both limits. In shutdown
on capable models they write and verify managed OFFSET, or read the existing
calibration when unmanaged. To initialize without writing, use
[`adopt()` or `startAdopt()`](#stage-57-adoption-trigger-and-reset-contract)
with a matching live profile. `end()` clears observations while retaining
the binding and desired settings. `unbind()` also drops the binding.
Both operations succeed on an empty instance and invoke zero callbacks.
The operation table describes the active-job and pending-result guards.

## Binding and sensor settings

`Config` is a value copied on acceptance. Its binding fields identify the
device, the borrowed resources and the transport policy for the lifetime of
that binding. Its `settings` member is a `SensorSettings` value. The driver
keeps its own desired copy. Only explicit `bind(config)` or `begin(config)`
can install a different binding.

| Binding field | Meaning and validation |
| --- | --- |
| `model`, `i2cAddress` | Select one of `Model::{TMP116,TMP116N,TMP117,TMP117M,TMP117N,TMP119}` from the BOM. Supply the unshifted seven-bit address `0x48–0x4B` of the known target. |
| `i2cWrite`, `i2cWriteRead`, `i2cUser` | Both synchronous callbacks are required. One opaque context serves both. A stateless function may use `nullptr`. |
| `i2cReceive` | Optional receive-only callback using `i2cUser`. Report the received byte count even on failure. The default null hook disables retained TEMP and SMBus alert response. Changing the hook in a device binding requires rebinding. |
| `receiveScope` | An installed hook handles `ReceiveScope::BOTH` by default. Choose `ALERT_RESPONSE_ONLY` or `RETAINED_TEMP_ONLY` for one frame class. A disabled operation returns `UNSUPPORTED` before dispatch, without losing evidence. The scope belongs to the binding. |
| `i2cGeneralCall` | Optional segment write callback using `i2cUser`. Only seven-bit address `00`, payload `06`. Defaults to null. The ordinary write callback never carries this command. |
| `i2cSessionWrite` | Optional `I2cWriteFn` for commissioning unlock and selected program writes. Defaults to null. The callback uses `i2cUser`. Rebind to change it. Locked shutdown uses the ordinary write hook. |
| `i2cScratchWrite` | Optional `I2cWriteFn` using `i2cUser`. Only a guarded data shadow at the bound address. Defaults to null. Changing the hook requires rebinding. |
| `i2cTimeoutMs`, `operationTimeoutMs` | Positive bounded millisecond intervals, each at most `INT32_MAX`. The former caps one callback. The latter bounds synchronous apply, adoption, image capture, scratch, trigger-only issuance, addressed and segment resets, general-call idle checks and alert scans, including waits. Explicit blocking-read and job budgets cover their entire call or job. |
| `nowMs`, `timeUser`, `clockResolutionMs` | Optional `uint32_t (*)(void*)` reporting monotonic elapsed milliseconds rounded down to its tick in one epoch. Its value at callback completion timestamps observations. Supply the clock's tick in whole milliseconds (default 1, valid 1–`INT32_MAX`) when installing the hook. Changing the hook, epoch or resolution requires rebind. |
| `readAlertPin`, `gpioUser` | Optional `Status (*)(bool& high, void*)` reading the physical GPIO level. The context identifies the pin. A missing hook makes this observation unavailable. No pin setup or interrupt handling occurs. |
| `offlineThreshold` | Positive consecutive tracked failure count at which health becomes OFFLINE. |

Callback signatures in namespace `TMP11x` use `Status` from `Status.h`.

```cpp
using I2cWriteFn = Status (*)(uint8_t address, const uint8_t* tx, size_t txLen,
                              uint32_t timeoutMs, void* user);
using I2cWriteReadFn = Status (*)(uint8_t address, const uint8_t* tx, size_t txLen,
                                  uint8_t* rx, size_t rxLen, uint32_t timeoutMs,
                                  void* user);
using I2cReceiveFn = Status (*)(uint8_t address, uint8_t* rx, size_t rxLen,
                                size_t& received, uint32_t timeoutMs, void* user);
```

All non-owning contexts may be null if their functions support it. The owner
keeps resources alive through return from the last callback and serializes
access to the instance, including getters. Each callback must return a
terminal result, complete within its budget including lock acquisition, and
release all borrowed buffers before returning. Callback re-entry and ISR use
are unsupported. A successful combined read completes one pointer byte and both
MSB-first data bytes in a single repeated-START transfer. A register write
sends pointer, MSB and LSB. The separate general-call write sends only
`06`. A receive-only transfer sends no pointer and reports the number of
bytes delivered, including on error. The adapter checks lengths and reports
a short transfer as an error even if the controller returned success.

Only write callbacks (`i2cWrite`, `i2cScratchWrite`, `i2cSessionWrite` and `i2cGeneralCall`) may return
`I2C_NOT_STARTED`. It guarantees the adapter
never started the target transaction, for example when route selection
failed or used up the grant. Count separate mux traffic at board level.
After a possible target START report the transport outcome, including
an address NACK, short write or timeout. All such errors leave the write
ambiguous. A combined or receive-only read returning the write-only code becomes
`I2C_ERROR` with the usual possible read effects.

| `SensorSettings` field | Replay contract |
| --- | --- |
| `mode`, `cycle`, `averaging` | `Mode::{CONTINUOUS,SHUTDOWN}`, `Cycle` codes 0–7 in TI table order, `Averaging` for 1/8/32/64 conversions. Encode continuous as 00 and accept alias 10. One-shot and addressed reset each have a separate operation. |
| `alertMode`, `polarity`, `pinFunction` | `AlertMode::{ALERT,THERM}`, `Polarity::{ACTIVE_LOW,ACTIVE_HIGH}`, `PinFunction::{THRESHOLD,DATA_READY}`. All eight combinations are supported. Observe the raw pin independently. |
| `limits` | `Limits{lowCounts, highCounts}` in exact signed 16-bit counts. Both words belong to the target. Validate therm mode with `lowCounts <= highCounts`, including when entering therm. |
| `managedOffsetCounts` | `std::optional<int16_t>` in the same units. Disengaged by default. Engaged zero is a request to apply, verify and later replay zero. Reject any engaged value on TMP116/N before I2C. Releasing ownership preserves the live value. |

For `Config{}` the desired target is continuous, cycle code 4, eight-sample
averaging, alert mode, active-low threshold output, low −32768 and high
24576 counts. These are software defaults. Only a verified readback
describes the device. Callback pointers start null. Defaults of 50 ms per
callback, 1000 ms per synchronous apply/reset and five consecutive failures
are transport policy. `Model::UNSELECTED` and address zero require the owner
to select a model and address before binding. `isValidModel` and
`isValidAddress` check those choices. `getCapabilities(model, out)` fills
`hasOffset`, `hasAddressedReset` and `eepromWordCount` without I/O. An invalid
model returns `INVALID_PARAM` and preserves `out`. Use `Cycle::CODE_0` through
`CODE_7` and `Averaging::SAMPLES_1`, `SAMPLES_8`, `SAMPLES_32` or `SAMPLES_64`
for the stable selectors. CONV codes 0–3 have AVG-dependent periods.
[Continuous timing table](device-behavior.md#conversion-modes-and-intervals).

`setMode`, `setCycle` and `setAveraging` each copy the desired profile and
replace one selector. They require initialized, verified settings. Invalid
selectors on a verified instance return `INVALID_CONFIG` before a callback.
Known drift returns `CONFIG_DIRTY`. Before the first write, a settings change
checks CONFIG, both limits and any previously managed OFFSET against the
current target, including when the candidate changes or releases that offset.
Drift discovered here returns `CONFIG_MISMATCH` and retains the previous target. If preflight
reads matching CONFIG in a verified continuous generation with an established
baseline and BUSY clear, a timely READY observation stays eligible even if
a later limit read fails before the first write. A late CONFIG read still
records its flags and grants no new readiness. At the first
attempted write, the candidate becomes the recovery target and the previous
readiness baseline expires. Even a request for the current selector goes
through guarded shutdown, field verification and restoration of the desired
mode. The timely final CONFIG read starts a new verified generation, consumes
any READY seen there and retains the returned alerts. A cached sample keeps
its original generation.

`configure(candidate)` applies all of `candidate.settings` through this same
sequence. Copy the original binding and replace its settings. The model,
address, callback functions and contexts, timeouts, clock resolution and
offline threshold must match the binding field by field. A mismatch returns
`INVALID_CONFIG` before any callback.

`getConversionTiming(model, cycle, averaging, out)` in `<TMP11x/Timing.h>`
is independent of the binding. It returns durations in microseconds, the
number of conversions per result and the nominal continuous update rate in
hertz. The active estimate also describes a single one-shot block. Shutdown
has no periodic result stream. Invalid model or selector values return
`INVALID_PARAM` and preserve the output.

The optional offset member, its setter and readback, observation of unmanaged
calibration on supporting devices and recovery use the same apply engine as
CONFIG and limits. TMP116/N apply never accesses `0x07`. Validate every available enum, field
and capability before accepting a target. The signed codec uses
`counts / 128.0` °C. For Celsius inputs, reject nonfinite or outside
[−256, +255.9921875] before conversion, round to nearest count with ties
away from zero, and check the rounded range before narrowing. For decoding
use representable signed arithmetic. These bounds describe register values.
The exact-part operating and accuracy limits are given in the [board guide](board-integration.md).

`<TMP11x/Temperature.h>` exposes these bus-silent functions in
`TMP11x::temperature`. Pass the register word to `decodeCounts(raw)`
and its signed result to `toCelsius(counts)`. For a TEMP or limit word
in the opposite direction, `encodeCelsius(celsius, raw)` returns a
`Status`. On `INVALID_PARAM`, the caller keeps the original word.
Use `celsiusToFahrenheit(celsius)` and `fahrenheitToCelsius(fahrenheit)` for
display-unit conversion. Both take and return `double`.

### CONFIG word conversion

`<TMP11x/Configuration.h>` provides four bus-silent functions in `TMP11x`.
`validateSettings(model, settings)` checks the exact model, all six selectors
and the signed limit pair. In THERM the low limit must be at most the high
limit. In ALERT the limits are independent. `encodeConfiguration(model,
settings, word)` validates the same profile and preserves `word` on
`INVALID_CONFIG`. It builds a canonical volatile write value from the desired
fields, with continuous encoded as MOD=00 and shutdown as MOD=01.

`decodeConfiguration(word)` returns a `ConfigurationObservation`. Inspect
`rawMode()` for the original two MOD bits and `mode` for their interpretation.
`readClearMask` is `0xE000` in ALERT and `0x2000` in THERM. Intersect it with
`raw` to identify asserted flags acknowledged by that read. The original four
status bits remain available, including therm HIGH as a level. The decoder
has no clock. The read owner may attach its completion tick and validity.
An EEPROM lock check needs a separate EEPROM_UL observation at `0x04`.

`compareExpectedRegister(model, settings, pointer, word)` reports
`CONFIG_MISMATCH` for drift in CONFIG, either limit word or an explicitly managed OFFSET. It
accepts MOD=10 for continuous. For shutdown, observed MOD=11 requires the
explicit fifth argument `OwnedTrigger::CONFIRMED`. Supply it only for a
physically successful trigger with retained ownership. Successful explicit
shutdown or invalidation ends that exception. A match compares one register
at the instant of observation. Profile trust and fresh-conversion evidence
require their own operations.

Power-on and general-call reset load MOD0 and bits 9:2 from EEPROM. MOD1
has no stored value. EEPROM reload after an addressed Soft_Reset remains
undocumented on the models that support it. Read live CONFIG to observe
the device's settings. The word `0x0220` describes the factory field values.
[Register ledger](registers/tmp11x.json), [reset policy](eeprom-and-reset-policy.md#addressed-reset-and-recovery).

## Status and retained evidence

`Status{Err code, int32_t detail, const char* msg}` has static-lifetime
message text, `ok()`, `is(Err)`, `inProgress()`, `Status::Ok()`,
`Status::Error(...)` and `errorName(Err)`. `OK` denotes successful completion
of the requested action. `IN_PROGRESS` belongs to the operation engine.
Normalize a nonterminal or incoherent adapter status to `I2C_ERROR` and
retain its diagnostic detail. Use `I2C_NACK_ADDR` or `I2C_NACK_DATA` only
when the adapter knows the phase. Use `I2C_NACK`, `I2C_BUS`,
`I2C_SHORT_TRANSFER` and `I2C_TIMEOUT` for other identified adapter causes.
`errorName` returns `"UNKNOWN"` for an unrecognized code. The API distinguishes
`INVALID_PARAM`, `INVALID_CONFIG`, `NOT_BOUND`, `NOT_INITIALIZED`,
`UNSUPPORTED`, `CLOCK_REQUIRED`, `BUSY`, `IDENTITY_MISMATCH`,
`EEPROM_UNSAFE`, `CONFIG_DIRTY`, `CONFIG_MISMATCH`,
`MEASUREMENT_NOT_READY`, `OPERATION_TIMEOUT`, `WORK_LIMIT`, `CANCELLED`,
`RESULT_NOT_AVAILABLE` and `TOKEN_MISMATCH`. Driver-side refusals add
zero physical outcomes.

| Public value | Evidence carried |
| --- | --- |
| `IdentityInfo` | Selected BOM model and bound address, complete raw ID when available, recognized group, revision and its validity, compatibility with the selection. The group describes the complete observed word even on a mismatch with the selection. TMP116/N requires exactly `0x1116` and has no decoded revision. TMP117/M/N and TMP119 require low 12 bits `0x117` and expose the high nibble, including zero or an unfamiliar revision. Compatible family, exact ordering code and physical authentication are distinct claims. |
| `HealthSnapshot` | `DriverState`, initialized flag, saturating total successes/failures and consecutive failures, last physical fault/status, observation time and validity. Start at `UNINIT` on accepted bind or teardown. Each tracked terminal success sets `READY` and clears the streak. Each tracked failure increments it and sets `DEGRADED` below the threshold or `OFFLINE` at/above it. Preserve the last fault across success. |
| `SettingsSnapshot` | Desired settings, observed raw/decoded fields with per-field validity and times, last verified generation/time, current trust (`UNKNOWN`, `DIRTY` or `VERIFIED`), first unresolved dirty reason and affected fields. Also reports sticky `eepromUnsafe`, retained `startupReady` and current-generation `readyPending`. Partial observations stay partial. A detected stable mismatch leaves the target intact. |
| `ConfigurationObservation` | One complete CONFIG word with decoded stable fields, observed MOD, BUSY, DATA_READY and mode-specific HIGH/LOW, observation time/validity and read effects. Preserve the raw MOD even when accepting a continuous alias or an owned one-shot. `triggerReady` distinguishes attribution to a trigger-only request from raw DATA_READY. |
| `AdoptionEvidence` | Complete settings words, first failed pointer when known, observed flags, possible loss and separate live and stored-default match claims. An ADOPT job returns this record in `OperationResult::adoption` even on cancellation. |
| `TriggerResult` | Acknowledgement, optional write completion tick and profile generation at dispatch. Issuance alone supplies no sample. |
| `Sample` | `uint16_t raw`, `int16_t counts`, `double celsius`, `uint32_t observedAtMs`, `bool timestampValid`, `ReadKind acquisitionKind`, `bool freshConversion`, `uint32_t profileGeneration`, `ConfigTrust configTrust` and `OffsetProvenance offset`. TMP116/N reports `UNAVAILABLE`. On offset-capable parts, latest reads report `UNKNOWN` and confirmed fresh conversions carry `OBSERVED_UNMANAGED` or `VERIFIED_MANAGED` with valid signed counts. |
| `AlertStatus` | Pending alert-mode HIGH/LOW events, separately observed therm HIGH level and validity, source of CONFIG read, generation/mode, observation time/validity and possible history loss. A mixed/unknown marker bounds the record when events span profiles, modes or uncertain observations. `lastResponse` keeps the latest matching SMBus reply separately. |
| `RegisterObservation`, `RegisterSnapshot`, `EepromSnapshot` | Selected model, identity evidence, ordered pointers and complete raw words, time validity, read effects and uncertainty per observation. Preserve completed prefix and first unsuccessful pointer in a failed composite. Report only available fields. EEPROM snapshot records lock/busy and one-based indexed shadows. |
| `OperationResult` | Token, kind/read kind, terminal status, last physical status/validity, callback count, read effects and possible writes. If the last callback completed a word read, `lastRead` holds its `RegisterObservation` (pointer, raw word and completion timestamp/validity), even at expiry. A write, a failed/short read or zero callbacks leaves this field empty. Only a timely successful READ supplies a `Sample`. Result copies preserve the instance's alert events. |
| `OperationSnapshot` | Slot state (`FREE`, `ACTIVE`, `RESULT_PENDING`). An occupied slot supplies its token and operation kind, plus the read kind for READ. Only a waiting ACTIVE slot has a `nextPollAtMs` tick. An ACTIVE slot without a tick can run immediately. Only a pending result supplies a terminal status. A free snapshot carries no previous operation. |

`OperationResult::callbackCount` includes a refused write. A terminal
`I2C_NOT_STARTED` sets `writeRefusal` and leaves `lastPhysicalStatus`,
`writePossible` and health unchanged. `targetAttemptCount()` excludes
this callback. A late refusal still records its detail when the logical
result is `OPERATION_TIMEOUT`. Earlier writes and dirty evidence survive.
Combined reads always count as attempts, including route errors before
sensor dispatch. The board records actual controller calls separately.

`isOnline()` is a bus-silent `initialized && (state == READY || state ==
DEGRADED)`. Tracked target attempts drive health even before initialization. A
successful managed ID transfer followed by a family mismatch counts one
success. The mismatch ends the operation. Public probe and diagnostics are
health-neutral on both success and failure. OFFLINE leaves admission open.
Invalidating device trust preserves transport history. This differs from the
initialization-gated transitions in [TMP1x2](library-comparison.md).

`totalSuccess` and `totalFailures` saturate at the 32-bit unsigned maximum.
`consecutiveFailures` saturates at 255. `lastError` retains the normalized
fault code, signed detail and static message across subsequent successes.
`lastSuccessMs` and `lastErrorMs` record the optional wrapping millisecond
clock at the respective callback returns. Each has its own validity flag
(`lastSuccessMsValid` or `lastErrorMsValid`) so a tick of zero is usable.

Output references normally stay unchanged on failure, including a rejected
start token, failed sample, scalar read and unmatched result token.
Several operations return evidence even on failure.

- An explicit ID read (`readIdentity` or `readRegister(0x0F, …)`) returns
  the complete incompatible word alongside `IDENTITY_MISMATCH`.
- An admitted diagnostic snapshot returns a labelled partial snapshot on
  transfer failure or mismatch, including an incompatible ID when received.
  Precondition rejection preserves its output.
- `readPowerOnImage(reload, out)`, `verifyProgrammingReload(reload, out)`,
  `adopt(candidate, evidence)` and `triggerOneShot(out)` replace their
  evidence on every call, even on local refusal.

Private observations, physical health, potential write effects and
flag bookkeeping survive a composite failure. A `takeResult` of a
matching terminal token succeeds at retrieval even when the job's own
status in the returned record is failure.

A complete incompatible ID on any path also invalidates live device state.
Clear initialization, startup proof, profile trust, live alert level and
ready/trigger evidence. Retain the mismatch, desired settings, transport
history and historical samples/events. While the selected target is known
incompatible, refuse I2C to every other pointer. An explicit ID check,
including the ID step of replay, adoption or a dump, can establish compatibility
again. Restore managed operation by verified replay or by adopting a matching
profile when eligible. A failed transfer supplies no complete ID for a comparison.

## Operation gates

### Stage 57 adoption, trigger and reset contract

Synchronous `adopt(const SensorSettings&)` and the cooperative
`startAdopt()` job are available after v1.0.0, along with synchronous
`triggerOneShot()` and `resetUnverified()`.
Use `adopt(candidate, evidence)` to replace an `AdoptionEvidence` record
on each attempt. Optional fields distinguish completed reads from missing
ones, including when a complete read arrived late. `failedPointer` identifies
a failed transfer or comparison. A refusal or expiry between steps can
leave it empty. `observedFlags` includes earlier BUSY words. The CONFIG
time establishes the boundary for subsequent READY observations.

The cooperative result retains the same evidence in `OperationResult::adoption`.
By default a match establishes only `liveMatch`. Passing
`ReloadEvidence::SAME_TARGET_UNCHANGED` as the third argument of `adopt`
or the second argument of `startAdopt` asserts the
reload and ownership conditions below. Only then can a successful comparison
set `comparedDefaultsMatch`. This excludes unmanaged calibration and all
general-purpose words.

Apply the same admission and evidence rules
to synchronous adoption and its cooperative job. A free bound instance,
valid candidate, clock, UNKNOWN trust, clear initialized flag and no sticky
EEPROM-unsafe observation are required. Refuse occupied slots with `BUSY`,
DIRTY with `CONFIG_DIRTY` (including initialized DIRTY), and an otherwise
initialized instance with `INVALID_CONFIG`. All three refusals are bus-silent.
A fresh binding or explicit invalidation can establish UNKNOWN. Invalidation,
an incompatible ID, unmanaged offset drift and `end()` retain the first
unresolved dirty reason and affected fields on the existing binding.
While that reason remains, both adoption routes and supported
`resetUnverified()` return `CONFIG_DIRTY` without I²C. Only successful
guarded replay clears the fault on that target.

1. Honor any pending reset wait, then verify compatible identity. If startup
   proof is absent, use completion of that ID read as FIRST_ACK
   and observe the clock-rounded 3 ms wait under stable power. Then obtain
   an operation-local locked/idle `0x04` guard. Read CONFIG, THIGH, TLOW
   and, on OFFSET-capable models, OFFSET. Manage it only if explicitly
   requested. Otherwise read it once as calibration provenance. TMP116/N
   skips this pointer because it addresses EEPROM3. Adoption emits zero
   data writes and never interrupts conversion.
2. Compare the candidate using `compareExpectedRegister` without modifying
   the bound target or its affected-field mask. Check MOD=11 before masking
   CONFIG with `0x07FC`. It mismatches, while MOD=10 compares as continuous.
   A BUSY CONFIG still consumes flags. Renew the `04` guard within budget,
   then obtain a BUSY-clear CONFIG before comparing. Record observed fields
   and validity, historical flags with mixed/unknown provenance, possible
   loss on a failed destructive read and the first failed pointer.
3. Only a complete, timely match commits the candidate, initialized=true,
   VERIFIED trust, a new generation and the CONFIG observation time as the
   acquisition boundary. Mismatch, cancellation, failure, expiry or a late
   callback leaves the previous target, initialization, trust and generation
   intact. Physical effects and health observations survive the failure.
   An unmanaged OFFSET read failure also prevents adoption. A live match
   may describe the compared stored fields only when the owner
   establishes a reload of this target and no writes since under continuous
   ownership. The separate power-on image covers the other stored words.

`triggerOneShot(TriggerResult& out)` requires a free instance, verified desired
shutdown, startup proof and a new `04` guard on every trigger. Write the
verified stable word with MOD=11 once. Record ACKed issuance, completion
time and generation. Issuance produces no sample. For an attributable
completion, first establish a quiescent clear boundary (prior owned shot's
READY observed in CONFIG, or the adoption/apply CONFIG read in confirmed
shutdown with no shot outstanding). Require uninterrupted ownership and
READY in this device's CONFIG after the trigger. A shared, inverted or
DATA_READY-routed pin can only schedule the check. Retriggering before
observing prior completion or an ambiguous write loses attribution until
a new quiescent boundary. No timer, MOD readback or prior READY proves a
new shot. Managed one-shot keeps its guarded shutdown and baseline read.

The call replaces `out` even on failure. An absent `completedAtMs` means
no write was attempted. Otherwise the tick and `profileGeneration` describe
the attempted write. A late ACK sets `acknowledged` and returns
`OPERATION_TIMEOUT`. An ambiguous write leaves the profile DIRTY.
`I2C_NOT_STARTED` leaves the profile verified and returns no issuance tick.
`ConfigurationObservation::triggerReady` marks the first timely matching,
BUSY-clear CONFIG read that acknowledged attributable READY. Inspect the
returned observation or the latest CONFIG in `getSettingsSnapshot()`.
A subsequent CONFIG read replaces that observation. The raw `dataReady`
field can be true without attribution. `readLatest()` retains its existing
freshness rules. After a warm restart the owner must exclude an outstanding
shot before relying on an adopted shutdown boundary.

Admission and trigger dispatch share the owner's serialization. An active
job or pending result refuses an independent trigger, rebind, recovery,
invalidation or teardown. After trigger-only issuance, it is the evidence
that persists: another operation consuming READY records that consumption,
and starting a conflicting acquisition drops prior attribution. Accepted
rebind, recover, invalidate, end, reset or foreign access discards prior
shot evidence before a new target or generation can use it.

`resetUnverified()` requires a free slot, a clock and a bound,
uninitialized instance with UNKNOWN trust. An unresolved dirty profile
returns `CONFIG_DIRTY`. An initialized, verified profile returns
`INVALID_CONFIG` and can use `reset()`. The operation is synchronous. TMP116/N
returns `UNSUPPORTED` before I²C. On the other models require compatible
ID, startup proof, a fresh locked/idle `04`, then BUSY-clear CONFIG.
Preserve CONFIG read effects. BUSY voids the guard. Use the complete
observed word to form `(raw & 0x07FC) | 0x0002`. This clears MOD1,
status and reserved bits. Invalidate before command dispatch, retain the
2 ms wait after a possible write and leave trust UNKNOWN. No reset with
EUN set. An ACK ends the call without post-command observation. Check
`getAlertStatus()` for events captured by `RESET_PREFLIGHT`. Ordinary
settings and replay never set the reset bit.

Both overloads stop with `INVALID_CONFIG` before the guard if a timely
ID differs from a previous compatible revision. Recheck the target before
any further mutation. Matching bits cannot establish physical continuity.
`resetUnverified(ResetEvidence&)` clears the output on entry. It preserves
the complete ID tick, last complete guard and CONFIG, counts of complete
guard and CONFIG reads, and the union of HIGH, LOW and READY. An incomplete
read records its pointer in `failedRead`. A late complete word still counts.
Only a possible write records `commandWord` and `completedAtMs`.
`acknowledged` reflects the physical callback even when the deadline
wins. The [v2 CLI](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#unverified-addressed-reset)
reports this evidence without another sensor read.

Therm-mode low ≤ high and safe ordering of the two limit writes are
mandatory library policy. Reject an inverted therm target before I²C.
Alert mode imposes no ordering constraint. Both adoption routes accept a
matching crossed alert pair. With an ordered therm candidate and crossed
live therm limits, comparison stops at the first differing word (THIGH,
then TLOW) with `CONFIG_MISMATCH`. The bound target and trust remain unchanged.
TI specifies hysteresis behavior without a write-rejection rule.
Silicon sources for this section
are SBOS740A pp.13–17,24–29, SNOSD82D pp.14–18,25–31 and SNIS236
pp.16–20,32–38. The [identity rules](variants.md#identity-decision)
use SBOS740A p.31, SNOSD82D p.32 and SNIS236 pp.32,39. The two TMP119
defaults differ in the revision nibble. A compatible ID cannot distinguish
TMP119 from the TMP117 family. See the [startup and programming policy](eeprom-and-reset-policy.md).

### Stage 59 bus operations

The core implements retained TEMP, general call and SMBus alert response
(ARA). [Example adapters](board-integration.md#optional-bus-frames) enable
the three frames independently, all off by default. Locked scratch and
session writes each have a separate default-off enable. Write allowlists use the bound model
and address, including the model's `07` meaning. General call and ARA
capabilities belong to the bus transport.

- **General call.** `generalCallReset(transport, participants, count)`
  uses the `Config` bus hook, context, clock and timeouts and the owner's
  complete list of instances reachable on this physical segment and route,
  including aliases. The owner accounts for other responders and omissions.
  Refuse without effect unless every listed slot is free and every participant
  is eligible under the [commissioning states](eeprom-and-reset-policy.md#commissioning-and-power-on-defaults).
  A foreign EUN observation also leaves programming possible, even when
  no local session exists. Before admitting the broadcast, the owner must
  have excluded further external writes and obtained a complete BUSY=0
  `04` read at least 7 ms after the last possible write to that target.
  If its time is unknown, start the wait when exclusive ownership resumes.
  Apply that evidence to the physical target and all its aliases. Keep
  refusing a session that requires an application power cycle after a BUSY
  timeout or ambiguous program write.
  For each target with observed EUN or BUSY, call
  `verifyGeneralCallIdle(aliases, count)` under restored exclusive ownership.
  Supply a nonempty array of bound pointers for the same address, BOM model
  and physical target. The first alias supplies the clock and tracked
  transport. The helper waits the full interval plus clock rounding from
  entry and reads `04` once. It revokes retained pointers across the array.
  Only a complete, timely BUSY=0 qualifies. EUN=1 still blocks ordinary
  guarded work. A short read, expiry or another EUN or BUSY observation
  cannot supply permission. Keep instances associated with their physical
  segment. A read at a different address cannot resolve the hazard.
  Report lost ownership with `invalidateDeviceState()` on affected aliases.
  After invalidation, reset or teardown, repeat the timed check for each
  affected address with a prior hazard, even if the earlier idle word
  showed EUN=0. The helper cannot release a session veto. A programming
  session retains its original model, address and raw ID. A changed
  binding or conflicting alias ID blocks qualification and broadcast.
  Restoring the binding requires renewed timed idle proof.

  Send the one-byte payload `06` to seven-bit
  address `00`. ACK is aggregate. After every attempted transfer, even a
  NACK or fault, invalidate startup, guard, profile trust, freshness, live
  alerts and pointer for every participant. Preserve the session lockout.
  Re-establish startup independently of BUSY and read a complete `04` on
  each target. Only devices that actually reset reload EEPROM, clear EUN,
  reset pointer and flags to zero and hold TEMP at `8000` until conversion.
  Only reloaded continuous-mode devices can start synchronized conversions.
  The roughly 1.5 ms load has no stated maximum. TMP116 describes ignored
  writes to all registers, TMP117/119 only to CONFIG and limits.
  `GeneralCallResult.status` reports the operation outcome. Its optional
  `transferStatus` retains the normalized callback result even at expiry.
  `aggregateAck()` reports a successful callback. `attempted()` is false
  on preflight refusal or proven `I2C_NOT_STARTED`. Neither changes any
  participant. Segment traffic adds no per-device health events. Historical
  samples, pending alert events, dirty causes, addressed-reset waits and
  desired settings survive. After correcting an observed unlock, report
  invalidation and obtain new startup and locked-idle proof per target.
- **ARA.** `scanAlertResponses(transport, participants, count, responses, capacity)`
  uses the `Config` receive hook, context, clock and timeouts. Hold exclusive
  segment ownership. List bound, free instances on the route, including
  aliases. An empty list leaves all responders unknown. The caller supplies
  a nonempty array of `AlertResponse`. Each callback receives one byte at
  `0C` without transmitting a pointer. The lowest active address wins.
  The operation never changes participant health counters.

  Inspect the first `responseCount` entries on every outcome. The raw byte
  includes the seven-bit address and direction (1 high, 0 low). Unlisted and
  out-of-range addresses have `listed == false`. An error with data still
  contributes its byte with `transferOk == false`. A late success retains
  the byte and transfer success. The deadline takes precedence over any
  other termination cause. `lastTransferStatus` and `lastReceived` describe
  the final callback, even when the next dispatch expires.

  | `AlertScanStop` | Meaning |
  | --- | --- |
  | `REFUSED` | Invalid arguments, missing callback or clock, or an unavailable participant. Zero receives. |
  | `ADDRESS_NACK` | Only `I2C_NACK_ADDR` from the receive at `0C` with zero bytes completes a scan successfully. A selector NACK is indeterminate. Keep earlier replies. |
  | `INDETERMINATE` | Other receive failure, including address NACK with data, malformed count or unclassified failure. |
  | `REPEATED_ADDRESS` | Stop with `WORK_LIMIT` and retain the repeat even when direction changed. |
  | `WORK_LIMIT` | Capacity caps callbacks, including the terminating receive. A full buffer leaves the scan incomplete. |
  | `DEADLINE` | `OPERATION_TIMEOUT` before dispatch or at callback return. |

  A matching byte sets `lastResponse` and `possibleLoss` on every listed
  alias. An indeterminate receive marks possible loss across the whole list.
  A failed transfer, including an address NACK, drops retained TEMP selection.
  Preserve CONFIG history and the therm observation. Only a complete reply
  with verified, consistent threshold routing supports `MAY_DEASSERT` in
  alert mode or `THERM_HELD` in therm mode. Otherwise report `UNSPECIFIED`.
  Discard pending readiness when the affected route could signal DATA_READY.
  No response supplies a new conversion, GPIO level or CONFIG flags.

  The Wire 3.3.11 and IDF 5.5.5 adapters leave the bus available after
  an undifferentiated ARA receive failure. An identified timeout, busy
  bus or bus fault still retires it. A later addressed
  transfer may expose a fault. Use
  per-device CONFIG reads for deterministic identification, retaining their
  read-clear effects. Admission is independent of one sensor's mode.
  Report possible pin release separately from flags. With threshold routing,
  ARA cannot clear a therm assertion. The direction when both flags are set
  and the effect of ARA under DATA_READY routing are unknown.
- **Retained TEMP.** A two-byte receive at the unicast address requires a
  successful acquisition by this instance under continuous route and target
  ownership. Only publication of a timely sample establishes or renews that
  selection. The observation in a timed-out job does not qualify. Discard
  pointer knowledge on any failed or partial transfer,
  write, other-pointer access, diagnostic or snapshot read, addressed,
  general-call or power reset, route change, rebind or foreign access.
  A broadcast cannot establish pointer zero. Retention across STOP has no
  physical fixture evidence. TMP117 and TMP119 also describe an interface
  state-machine reset on STOP.

Bus facts and timing figures: SBOS740A pp.15–23,25–26,35, SNOSD82D
pp.16–24,26–28,34 and SNIS236 pp.18–26,29,33–35. The [ledger](registers/tmp11x.json)
keeps the pin-versus-status conflicts and model-specific startup record.

### Locked scratch

`writeEepromScratch(index, value, TraceabilityLoss::ACKNOWLEDGE, result)`
works on a free binding before or after initialization. Keep stable power
and exclusive ownership through return. An invalid one-based index or
missing acknowledgement returns `INVALID_PARAM`. A missing scratch hook
returns `UNSUPPORTED`. The driver never falls back to `i2cWrite`.

The call honors a pending addressed-reset wait, checks ID and establishes
missing startup proof. Any observed change between compatible ID revisions
discards live evidence, including startup proof, even on a diagnostic or late
read. If scratch itself observes that change it stops with `INVALID_CONFIG`.
Recheck the unit and route. A matching ID alone cannot establish continuity.
Next it reads every mapped shadow in order. A word that contradicts a
qualified power-on image also clears live evidence and stops the scan.
The result includes that word and its pointer. A timely contradiction
returns `INVALID_CONFIG`. Late completion returns `OPERATION_TIMEOUT`.
After a complete scan the driver reads `04` once.
EUN latches `EEPROM_UNSAFE`. BUSY alone returns `MEASUREMENT_NOT_READY`.
Only a timely safe guard and remaining budget allow a single shadow write.

Every call replaces `ScratchResult`. Its `original` snapshot retains complete
words, including late arrivals, and the failed or blocked read pointer.
The lock observation follows the shadow words. `transferStatus` reports
the write callback outcome independently of deadline expiry. If the callback
was never invoked or ruled out START, `attempted()` is false. Every possible
dispatch invalidates image comparison, even if the value was unchanged.
Scratch leaves the managed profile and calibration alone. There is no
readback, retry, reload or endurance charge.

### Power-on image

Use `readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, snapshot)`
after a witnessed reload of this unit. The owner asserts stable power,
continuous exclusive access and no data write since that reload. Report a
power cycle or outside access with `invalidateDeviceState()` before using a
retained binding. An addressed reset alone supplies no reload evidence.

The driver honors any pending addressed-reset wait and checks identity.
A changed compatible revision contradicts the same-unit assertion. The
driver returns `INVALID_CONFIG` with the new ID and stops before reading
CONFIG. Verify the unit and route before requesting another capture.
Otherwise the driver establishes missing startup proof. The remaining reads follow the
[commissioning order](eeprom-and-reset-policy.md#commissioning-and-power-on-defaults).
Any EUN or BUSY indication ends the scan without polling. A late or incomplete
scan cannot qualify. `RegisterSnapshot` keeps the completed prefix, including
a late word, and identifies the failed or blocked pointer. CONFIG reads
record flags and possible loss even when the scan fails.
A complete, timely, idle CONFIG with `MOD=11` contradicts the reload
witness. Capture stops there with `INVALID_CONFIG` and preserves the
flag evidence. Seeing the same mode later revokes an existing image,
even if its stored bits match shutdown. `MOD=10` remains a continuous alias.

`comparePowerOnDefaults(settings, fields, matchingFields)` validates the
profile and requires a nonzero mask of `SettingsField` bits. It compares CONFIG
under `0x07FC` and every bit of either limit or an explicitly managed OFFSET.
On success, `matchingFields == fields` means every requested field matches.
On error the output mask is zero. `RESULT_NOT_AVAILABLE` means there is no
qualified image. Comparing a continuous mode is permitted independently of
the shutdown-only programming policy.

The instance keeps its own raw words. A new admitted scan supersedes the
previous image even on failure. Ordinary pointer reads and verify-only adoption
can preserve it. Any possible data write, reset invalidation, EUN, BUSY,
contradictory stored word or changed ID including revision discards it.
Teardown, rebind and explicit device invalidation also discard it. Matching
ID bits cannot detect a same-revision replacement. Keep ownership through
comparison and report any possible interference, including access by an alias.

### Commissioning job evidence

Use `startProgram(request, nowMs, timeoutMs, token)` for a cooperative
PROGRAM job or `programPowerOnDefaults(request, out)` for blocking service.
Both require exclusive ownership of the same physical unit, stable power,
a clock, a free binding and `i2cSessionWrite`. Reserve endurance for every
selection before dispatch. The driver has no durable store. The
[operator procedure](testing.md#program-operator-commands) describes the
runner's ledger and verification steps.

`ProgramRequest::fields` is a mask of `SettingsField` values. Supply valid
settings when selecting any field. CONFIG requires shutdown and OFFSET
requires an engaged managed value on a capable model. For data only,
leave fields zero. Engaging `data[i]`, including a value of zero, selects
the one-based shadow index `i + 1`. Every such request requires
`TraceabilityLoss::ACKNOWLEDGE`. Only TMP116/N allow `data[3]`.
Select at least one field or word. The settings-only overload
`programPowerOnDefaults(settings, fields, out)` leaves all data unselected.

For CONFIG or limit selections, admission combines the requested words
with omitted words from a qualified image. A THERM result with signed
TLOW above THIGH returns `INVALID_CONFIG` before I²C. Without an image,
the owner must verify the omitted stored values. ALERT permits crossed limits.

Start copies the encoded targets and returns a token without I2C. Poll
and take the result even on failure. Blocking service drives the same
job under `operationTimeoutMs`, takes its own result and returns the
terminal status. On admission failure it replaces `out` with the refusal,
kind PROGRAM, no token and no plan. It leaves any competing slot intact.
Save `OperationResult::program` before reusing the output. On success
either all selections were skipped or the session awaits reload. Neither
entry point reloads the device or replaces the bound target profile.

A possible unlock blocks ordinary mutations even after cancellation, result
consumption, invalidation or rebinding. Until idle is proven, the owner
can only perform timed lock checks or arrange an external power cycle.
A listed participant in this state also vetoes an alert scan.

`ProgramPlan` masks use one bit per register pointer. Every bit in
`issued` costs one possible program cycle. `ambiguous` is the subset with
a failed callback or an outcome lost on restart. `completed` records
ACK and timely unlocked idle.
`failed` includes a refused location and issued locations without that
completion evidence. Unvisited selections have none of those bits.
`lastPossibleWriteMs` belongs to the original clock epoch and includes
unlock when it was the last possible write. `awaitingReload` records
idle, even if `powerCycleRequired` independently forbids general call.
No mask proves the stored result before individual readback after reload.

On reported power loss, cancel an active job before polling again, take
the terminal result and invalidate live evidence. In that result,
`issued & failed` identifies writes with an unknown outcome, including
an acknowledged write interrupted before idle. A matching readback after
a witnessed reload establishes the resulting value. It leaves that mask
and the cycle charge intact.

After an MCU restart, the owner binds a fresh instance, invalidates live
evidence and reports possible programming before any other bus activity.
`restoreProgrammingSession(ProgramHistory::SAME_UNIT_COMPLETE, history)`
requires the complete `ProgramPlan` for that unit and issues no callbacks.
The saved identity group, revision validity and revision must agree with
the raw ID. TMP116/N have no revision field and record zero with validity false.
The unlock must report OK or a terminal transport failure from a possible
attempt. A pre-START refusal creates no session. A record selecting CONFIG
and both limits must satisfy the same THERM ordering as admission.
If any word was skipped, the selected data words must agree with the
skip decisions implied by their original shadows. Without a qualified
image even a matching word can have been programmed.
Use `ProgramHistory::UNKNOWN` and an empty plan to report missing history.
Unknown ownership, missing words or an inconsistent record leave a veto
on the bound target. The owner can supply the complete record later.
An existing session cannot be replaced. Keep the durable record with
the application and reconstruct typed values, including static-lifetime
status text. Raw object bytes contain pointers.

Restoration returns the session to state 1. It preserves any original
write tick for reporting. A fresh timed idle check waits the full interval
from entry. An interrupted write with a lost callback outcome counts as
issued, failed and ambiguous and requires a power cycle. No restored
record can resume writes.

`verifyProgrammingIdle(aliases, count)` requires every bound alias of this
unit, including the session owner. Keep exclusive ownership. A timely
idle read advances the session to state 2. A separate `generalCallReset`
still requires the full segment list and no power-cycle veto.

`verifyProgrammingReload(reload, out)` accepts
`ProgramReload::SAME_UNIT_POWER_CYCLE` or, for an eligible idle session,
`ProgramReload::SAME_UNIT_GENERAL_CALL`. Witness the reload on this unit
and exclude intervening writes. The verifier establishes identity and
startup again, checks for locked idle and reads only issued words. If CONFIG
was issued, a timely idle `MOD=11` contradicts the witness. The verifier
returns `INVALID_CONFIG` before counting CONFIG as checked, preserves
read-clear evidence and retains the session and possible cycle charges. A full
scan reports every mismatch and releases the session lockout. It leaves
the profile uninitialized and preserves unresolved dirty fields. An
incomplete scan retains the lockout. In `ProgramVerification`, use
`checked` to select valid readback words. Inspect `mismatched` even on
partial failure. A complete scan sets `reloadedLocked` and returns
`CONFIG_MISMATCH` if any checked value differed. While the session exists, diagnostics
on this instance require idle and the original model and address.

### Implemented operation gates

The following are member signatures in abbreviated C++ notation. Actions
return `Status` unless a value/predicate is indicated. “Free” means no active
job and no unconsumed terminal result. Local rejection uses zero sensor
callbacks. “Tracked” means one health outcome per target attempt,
including attempts inside an otherwise failed operation. Reads of several
words always use individual checked transfers.

| Entry point | Required state | Work on acceptance |
| --- | --- | --- |
| `bind(const Config&)`, `end()`, `unbind()` | Free. Validate the complete new binding/profile before changing the instance. | Zero callbacks. Accepted bind installs target directly, discards old observations and starts uninitialized with unknown trust. End clears observations, health, startup and initialization, retaining binding and desired settings. Unbind also drops the binding. Teardown may be called on an empty instance. |
| `begin(const Config&)`, `begin()`, `recover()` | Free and clock. The first overload checks the candidate's required clock and validates its binding/profile before replacing the instance. The other two need an existing binding. Dirty, invalidated and previously failed instances may recover. | Tracked identity, startup, operation guard and full replay. Accepted replacement persists even if subsequent initialization fails. Teardown sends no shutdown command. |
| `adopt(candidate[, evidence[, reload]])` | Bound, free, uninitialized, UNKNOWN trust, valid settings, stable power, clock and no sticky EEPROM unlock. | Tracked identity, startup, guard and read-only comparison. Only a complete timely match installs the candidate. |
| `readPowerOnImage(reload, snapshot)` | Bound, free, uninitialized, UNKNOWN trust, clock, no sticky unlock and same-target reload evidence. | Up to nine tracked reads. Leaves initialization and desired settings unchanged. |
| `comparePowerOnDefaults(settings, fields, matchingFields)` | Free binding with a qualified image and uninterrupted ownership. | No callbacks. Returns the subset of matching requested fields. |
| `startProgram(request, nowMs, timeoutMs, token)`, `programPowerOnDefaults(request, out)`, `programPowerOnDefaults(settings, fields, out)` | Free, bound, clock, session hook, valid selection, no pending session or sticky unlock. | Start admits without I2C. Poll or blocking service performs preflight, comparison and any required shutdown, unlock, writes and idle checks. |
| `restoreProgrammingSession(evidence, history)` | Fresh, free binding after controller restart or a pending gap on that target. | No callbacks. Invalidates live proof. Missing or contradictory history keeps writes blocked. |
| `verifyProgrammingIdle(aliases, count)` | Known pending session and all aliases bound and free. | First alias waits at least 7 ms and reads EEPROM_UL once under its operation budget. |
| `verifyProgrammingReload(reload, out)` | Free, original binding with pending session, clock and same-unit reload evidence. | Tracked ID, startup, lock polling and individual issued words under one operation budget. No writes. |
| `invalidateDeviceState()` | Bound and free. | Zero callbacks. Clear startup origin/proof, initialized, live trust, current ready baseline, outstanding shot provenance and live alert level. Retain binding, target, health and historical samples/events under their original provenance. |
| `readIdentity(IdentityInfo&)`, `probe()` | Bound, free, known authorized target. | One neutral ID read at `0x0F`. Probe returns compatibility status. No initialization/guard or clock required. |
| `readRegister(uint8_t pointer, RegisterObservation&)`, `readEepromWord(uint8_t index, uint16_t&)` | Bound, free, mapped pointer or valid one-based shadow index. | One neutral word read. A lone observation can have unknown identity/startup/profile/freshness. Label pointer `0x07` by selected model. EEPROM words accept every bit pattern. Unsupported requests reject locally. |
| `readRegisterSnapshot(RegisterSnapshot&)`, `readEepromSnapshot(EepromSnapshot&)` | Bound and free. | Neutral bounded dump. Read ID first, stop on error/mismatch. Full dump then reads permitted pointers `0x00` through `0x08` in ascending order, for ten callbacks including ID. EEPROM snapshot then reads `0x04` and exactly four or three mapped shadows, for six or five callbacks. No data writes. |
| `readConfiguration(ConfigurationObservation&)`, `readLimits(Limits&)`, `readTemperatureOffset(int16_t&)`, `verifyConfiguration()` | Initialized, bound, free. Offset requires capability. | Tracked reads. CONFIG alone consumes flags. Read both limits, or one offset, as requested. Verify reads CONFIG and both limits, adding supported offset. Compare owned fields and record actual unmanaged calibration. Partial reads update observed validity. Verification reports drift and can confirm an already clean profile. Repair of dirty state requires full verified replay. |
| `configure(const Config&)`, `setMode(Mode)`, `setCycle(Cycle)`, `setAveraging(Averaging)`, `setLimits(Limits)`, `setAlert(AlertMode, Polarity, PinFunction)`, `setTemperatureOffset(double celsius)` | Initialized, verified, free, stable power, clock, valid candidate and capability. Configure compares every binding field, including callback/context identities and transport policy. `setMode(SHUTDOWN)` is the explicit shutdown operation. | Tracked guarded apply, including for limit-only or pin-only changes. The offset setter validates/quantizes the Celsius request and opts into management. Use configure with disengaged offset to release it. On known drift use recover. |
| `readLatest(Sample&)`, `readTemperature(double& celsius)` | Initialized and free, including dirty. Either desired mode. | One tracked TEMP. Both forms cache the complete sample with freshness false and an optional completion timestamp. The scalar form copies Celsius on success. |
| `readRetainedTemperature(Sample&)` | Same as latest, plus `i2cReceive` enabled for TEMP (else `UNSUPPORTED`) and owned TEMP selection (else `MEASUREMENT_NOT_READY`). | One tracked two-byte receive at the bound address with `i2cTimeoutMs`. Same output, cache, health and DATA_READY effects as latest. An OK callback reporting an incorrect length becomes `I2C_SHORT_TRANSFER`. No fallback. |
| `invalidateRetainedPointer()` | Any slot state. Owner-serialized. | Forget the selection only, without callbacks. Required on route changes. Use full device invalidation on possible interference. |
| `tryReadFresh(Sample&)` | Initialized, verified clean, retained startup proof, desired continuous and free. | Untimed, at most three tracked callbacks (guard, CONFIG if needed, TEMP if eligible). One attempt. A wait condition returns immediately. |
| `triggerOneShot(TriggerResult&)` | Free, verified shutdown, startup proof, clock, exclusive ownership. | One tracked EEPROM_UL read and at most one CONFIG write within `operationTimeoutMs`. EEPROM BUSY gives `MEASUREMENT_NOT_READY`. |
| [`writeEepromScratch`](#locked-scratch) | Bound, free, clock, scratch hook, traceability acknowledgement and exclusive ownership. | Up to seven tracked transfers on TMP116/N or six on other models. No CONFIG or TEMP reads. |
| `readFreshBlocking(Sample&, uint32_t timeoutMs)`, `readOneShotBlocking(Sample&, uint32_t timeoutMs)` | Same trust/ownership as try-fresh, clock and positive bounded deadline. Continuous for the former, shutdown for the latter. | Tracked, paced continuous observation or one guarded trigger followed by polling. Each step uses at most one callback. |
| `reset()` | Initialized, free, supported model, verified stable CONFIG, valid startup proof, clock and guard. | One addressed command plus bounded observations described below. No replay on return. Later explicit recover can reapply the retained target. |
| `resetUnverified()` | Bound, free, supported model, uninitialized, UNKNOWN, no unresolved dirty fields, clock. | ID, startup wait, guard and CONFIG before one addressed command. Retains the reset wait. No replay or readback. |
| `getSettingsSnapshot()`, `healthSnapshot()`, `isOnline()`, `getLastSample(Sample&)`, `getAlertStatus()`, `takeAlertEvents(AlertStatus&)` | Memory-only, available even while a job/result owns the slot. Missing sample yields not-ready. | Zero sensor callbacks. Only take drains the captured alert events/loss indication. It leaves therm observation and hardware alone. A sample-age query needs a valid timestamp and the same clock epoch. |
| `readAlertPinLevel(bool& high)` | Bound with GPIO hook. Owner-serialized. | One optional GPIO observation, zero I2C. Exposes the physical level, independent of pending events and fresh evidence. |
| `getOperationSnapshot()`, `operationActive()`, `resultPending()` | Any slot state, including unbound. Owner-serialized. | Return slot metadata by value or test for ACTIVE or RESULT_PENDING respectively. Inspection reads no clock, performs no I2C and preserves the job and its result. |
| `startInitialize`, `startConfigure`, `startRecover`, `startRead`, `startAdopt`, `startProgram` | Free, bound, clock and the corresponding operation gates above. Configure validates binding equality. Configure, adopt and program copy their inputs. | Admission has zero I2C. Only a subsequent poll executes the shared engine. |
| `poll(nowMs, maxTransfers)`, `cancel()`, `takeResult(token, out)` | Active job for work/cancel, matching terminal token for take. | Poll spends at most the caller's callback budget. Cancel and take use zero. Terminal ownership persists until matching take, even on timeout or cancellation. |

`getSettingsSnapshot()`, `healthSnapshot()` and `getAlertStatus()` return
value copies. `getLastSampleAgeMs(uint32_t& age)` returns a status and uses
the authoritative clock only when the cached time is valid in that epoch.
A new clock epoch requires an accepted rebind, which clears the cache.
With an empty cache or unknown timestamp the age query returns
`MEASUREMENT_NOT_READY`. With a cached sample and no clock hook it returns
`CLOCK_REQUIRED`. Failure leaves the caller's age untouched. Zero is a
valid age. Unsigned subtraction measures age across wrap when the two
unwrapped floor readings differ by less than 2³² ms.
A clockless binding supports identity and bounded diagnostics. The
latest-value read engine itself requires no clock for decoding or
publication, while public managed initialization requires one.

### Register diagnostics

`readRegister(pointer, out)` accepts the full pointer byte on a bound
instance. Pointers `0x00–0x08` and `0x0F` map to single MSB-first word
reads. An unmapped pointer returns `INVALID_PARAM` before I²C. An explicit
read before an ID check labels the word with the selected model and address
and leaves `identity.rawValid` false. A cached incompatible ID blocks
every non-ID read. A complete ID read updates both the result and the
cached identity, including on `IDENTITY_MISMATCH`.

`RegisterObservation` carries `pointer`, `raw`, `identity`, an optional
completion tick `observedAtMs`, `startupReady`, `trust` and
`profileGeneration`. Tick zero is valid when present. `name()` labels the
pointer for the selected model. `signedCounts()` returns signed 1/128 °C
units for TEMP, THIGH, TLOW and a supported OFFSET. To inspect CONFIG use
`decodeConfiguration(raw)` for MOD, cycle, averaging, comparator mode,
polarity, pin selection and the four observed status bits. The
[register ledger](registers/tmp11x.json) identifies the reserved and reset-command
bits for each model. [Register and field coverage](feature-coverage.md#registers).

`readClearMask` describes which flags a complete read acknowledges.
It is `0x2000` for TEMP, `0xE000` for CONFIG in ALERT mode, `0x2000`
for CONFIG in THERM mode and zero for the remaining pointers. A dump reads
TEMP before CONFIG, so even a clear CONFIG ready bit can follow a pending
conversion. CONFIG reads enter the same sticky-event and generation-specific
readiness history as managed observations. Diagnostics alone supply no
sample or startup proof. A fresh binding keeps unknown trust even when
the observed fields differ from the software defaults.

`readRegisterSnapshot(out)` reads `0F 00 01 02 03 04 05 06 07 08` (hex)
using one combined transfer per pointer. Each call checks the ID again.
Read `words[0..wordCount)` in order. An admitted failure sets
`failedPointer` and returns the terminal status. An incompatible ID is a
complete row even though the check stops the scan there. A transfer error
leaves the failed word unavailable. Its `possibleReadClearMask` is
`0xE000` for CONFIG, `0x2000` for TEMP and zero otherwise. Earlier
observations and their effects survive. Local refusal preserves the caller's
snapshot. [Example dump](usage.md#inspect-registers-after-binding).

### Retained configuration and alert observations

`readLimits(pair)` reads TLOW then THIGH. It publishes the signed pair on a
complete read, including a pair that reveals drift. A transfer failure keeps
the caller's pair intact. Each complete word updates the settings snapshot.

`AlertStatus::firstEvent` identifies the CONFIG read that first contributed a
pending HIGH or LOW. It carries the source operation, observed MOD, generation
and optional completion tick. `mixedOrUnknown` qualifies that attribution when
later events differ in source, mode or generation, or a capture lacked verified
settings. An addressed reset attempt also sets this marker for pending events,
preserving their first origin across the loss of live state.
`lastConfigSource`, `lastConfigAtMs` and `readClearMask` describe the
latest complete CONFIG read, including a late success. Its clear mask is
`0xE000` for alert and `0x2000` for therm. An engaged `thermHigh` gives the
level at that read. An attempted CONFIG write, ambiguous CONFIG read or loss
of live device state invalidates the level. A failed CONFIG read, reported
outside access or an incompatible ID after startup can leave a gap in event
history (`possibleLoss`). Events captured before that gap retain their origin.

`takeAlertEvents(out)` succeeds even with an empty record. It copies the
status and clears the pending bits, first-event origin, mixed marker, loss
indication and `lastResponse`. The latest CONFIG metadata and therm level remain available.
`readAlertPinLevel(high)` returns `NOT_BOUND` before binding and `UNSUPPORTED`
when the binding omits the hook. A failed GPIO sample preserves the caller's
level and transport health. A hook returning `IN_PROGRESS` violates its
synchronous contract and yields `INVALID_CONFIG`.

Every complete live read of CONFIG, either limit or a supported offset
updates the corresponding observation, including a diagnostic word in a
partly failed dump. Compare owned fields against their verified values or,
during apply/readback, the values expected at that step. A mismatch against
an owned field latches dirty, preserves the target and invalidates current
ready evidence. Adoption compares an uncommitted candidate separately.
A candidate mismatch leaves the bound profile's trust unchanged. A live
observation API returns its observed data on a complete read.
`verifyConfiguration()` reports `CONFIG_MISMATCH` on drift. Apply
verification or acquisition stops on drift. A later matching diagnostic
cannot clear dirty.

`getSettingsSnapshot()` uses optional observations for CONFIG, TLOW, THIGH
and supported OFFSET. An attempted write discards the previous observation for its register.
A failed read supplies no replacement. During an explicit verification,
`verificationReads` records each complete register using the `SettingsField`
bits. If TLOW differs and THIGH then times out, the call returns the transport
timeout, with TLOW drift and the completed CONFIG/TLOW prefix in the snapshot.
Replay preflight preserves this mask. The first replay write attempt clears it.
A matching scan of an already dirty profile returns `CONFIG_DIRTY`. A clean
scan updates `verifiedAtMs` while keeping the generation established by
replay or adoption. Explicit invalidation preserves both as historical evidence.

During begin/recover, initial reads establish the starting values for
replay. Verification compares values at the step where they must already
have taken effect. Unmanaged offset records calibration provenance without
joining the target.

On an offset-capable model, compare successive complete unmanaged OFFSET
observations while relying on the same uninterrupted device state. A change
from `0x0000` to `0x0040` without an intervening owned offset change breaks
the exclusive-access assumption. Keep the observed word. Invalidate live
device state, including startup proof, initialization and all saved readiness,
as for outside interference of unknown scope. Live trust becomes `UNKNOWN`.
If an owned write or mismatch had already made the profile dirty, the settings
snapshot retains its first dirty reason and affected fields for recovery.
Earlier dump rows retain the trust recorded when each word was read.
An observation query returns the word. A timely change detected in managed
verification or replay gives `CONFIG_MISMATCH`. Historical samples retain
their original calibration.
Once the owner restores stable power and exclusive access, explicit recovery
observes the calibration and verifies the owned profile. The first observation
after bind, invalidation or reset establishes a new comparison baseline.
Adoption takes its own live calibration baseline even if a diagnostic or
failed adoption previously observed a different unmanaged offset.
In all cases an unmanaged offset stays outside the replay target.

The device instance has a stable identity and cannot be copied, moved or
assigned. Tokens and retained result values can be copied. Jobs use
`OperationKind::{INITIALIZE,CONFIGURE,RECOVER,READ,ADOPT,PROGRAM}`. READ also takes
`ReadKind::{LATEST,CONTINUOUS_FRESH,ONE_SHOT}`. Start signatures take
`(uint32_t nowMs, uint32_t timeoutMs, OperationToken& token)`, prepended
by `const Config&` for configure, `ReadKind` for read, `const SensorSettings&`
and optional `ReloadEvidence` for adopt, or `const ProgramRequest&` for program. `poll(uint32_t
nowMs, uint8_t maxTransfers)` returns pending while work remains. Start and
poll retain the peer's `nowMs` argument for source familiarity. The hook
alone governs deadlines, timestamps and due times. During active or retained
ownership, unrelated I2C, a new start, bind, end, unbind and invalidation
return BUSY without changing state. After power loss stop using the old
proof, cancel if active, take the terminal result, invalidate, restore
stable power and explicitly recover. The owner can inspect the terminal
status repeatedly. One matching take transfers the result and frees the slot.

Every timed path samples the clock before and after the callback, clips
its timeout to the remaining whole-operation budget, and expires at equality.
Use unsigned elapsed differences with finite positive relative durations
at most `INT32_MAX`. The owner guarantees continuity and less than one
wrap between the unwrapped floor readings used to measure a deadline
interval or a sample age. Round the whole-operation budget down to
complete ticks at admission. Reject a budget shorter than one tick before
work or token commitment. This makes expiry observable on the timebase
used by the post-callback check. A zero-transfer poll can expire the job
and never calls the bus.
Blocking wrappers bound CPU steps as well as time, including a stuck clock.
Cooperative waits return pending without a sleep/yield or a held bus lock.
For a minimum wait after callback completion, the hook supplies only a
floor reading `t`. With clock tick `q = clockResolutionMs` and interval
`d`, allow the next transfer after elapsed time `q + ceil(d/q) × q` from
`t`. The extra tick covers the unknown completion phase. For example, on
a 10 ms clock a FIRST_ACK reported at 50 ms can occur just before 60 ms.
The first eligible tick for the 3 ms startup wait is 70 ms. Compute the
rounded interval in a wider type and compare with the remaining deadline
before scheduling. A due time at or beyond expiry permits zero transfers.
The owner guide specifies scheduling, work limits and token lifetime in
detail. [Cooperative owner operations](owner-operations.md).

## Startup, apply and reset

On a retained binding, a new compatible ID with a different revision
contradicts continuity. Initialization, recovery, configuration and adoption
(including jobs) return `INVALID_CONFIG` immediately after a timely ID read.
The new raw ID remains available, live proof is lost and the desired profile
is retained. Adoption reports failed pointer 0x0F and cannot attest to
defaults. During `reset()` the identity check comes **after** the command.
A changed revision stops further verification. Late reads still report the
deadline failure. Check the physical target and route before proceeding.
An explicit new binding starts a new identity history. Equal revisions
cannot establish that the same device is present.

1. Validate locally. Begin/recover and configuration replay read compatible ID
   before dependent access. If startup proof is missing in begin/recover,
   timestamp that operation's first successful compatible read at completion
   (`FIRST_ACK`). Under the owner's continuous stable-power/no-external-reset
   guarantee, wait at least 3 ms from that origin, rounded conservatively for
   clock resolution. A read can succeed during load. TMP116's BUSY descriptions
   conflict, and the approximate 1.5 ms POR time lacks a specified maximum.
   Never use a failed operation's pending origin, a binding time or a caller
   seed. Retain established proof while the guarantee holds.
2. Obtain a new `0x04` word for each mutation or fresh acquisition. EUN bit
   15 set latches `EEPROM_UNSAFE` immediately, including on diagnostics or
   with BUSY also set. A diagnostic returns the observed word and records
   the unsafe condition. A guarded operation stops with `EEPROM_UNSAFE`.
   Ordinary recovery, shutdown, addressed reset and a
   later diagnostic zero cannot clear it. The owner must establish a documented
   reload through a power cycle or an eligible segment reset, which v1.0.0
   does not provide, invalidate live
   state and renew per-target startup, ownership and lock evidence.
   With EUN clear and BUSY bit 14 set, only a timed path may pace successful
   `0x04` rereads within remaining work/deadline. An untimed try returns
   `MEASUREMENT_NOT_READY` after that one callback.
   No retry follows a failed transfer. A later observed BUSY (including
   CONFIG bit 12) cancels the guard without itself implying drift. If
   untimed try-fresh reads CONFIG with BUSY set, retain the returned flags
   and issue no second guard or TEMP read. Return `MEASUREMENT_NOT_READY`
   for BUSY with matching fields. Stable-field drift still latches dirty
   and returns `CONFIG_MISMATCH`.
   A timed path may renew the guard before dependent work. A known unlocked
   target still requires external correction across teardown or rebind.
   Interference, reset, rebind or ambiguity also ends the guard. Never
   carry it to the next operation.
3. Read current stable fields/limits as needed for safe ordering. Establish
   explicit shutdown. A settings candidate becomes the retained desired
   target when the first possible write returns, including this SD write,
   even after an ambiguous error or expiry. A refusal before START or
   cancellation before the first attempt preserves the
   previous desired settings. Mark the profile dirty and discard current
   conversion evidence when mutation begins. Accepted bind installs its
   target earlier. Use canonical CONFIG words (stable bits 11:2, continuous
   00 or shutdown 01, zero status, command and reserved bits).
4. In guarded SD apply and read back the target stable fields and both limits.
   Read and preserve supported unmanaged offset, or apply and read back an
   explicitly managed target. Choose limit order using the known current
   pair. For [0,10] → [15,20] write high first. When lowering high below old
   low, write low first. For an unknown or inverted initial pair, require
   full apply/recovery, establish a valid verified pair before entering
   therm, and keep intermediate observations untrusted. On a transition to
   therm, verify the requested ordered pair before setting T/nA. When
   leaving therm for an inverted alert-mode pair, first write and verify
   alert mode in guarded SD while the old limits still hold. Only a timely
   matching readback under a valid guard permits a limit write that would
   invert the pair.
   Separate writes can transiently change comparator/pin behavior. Stop
   after failure and retain the candidate and partial observations for
   explicit recovery.
5. Consume old readiness with a CONFIG read in the expected SD profile.
   Write the desired mode. Read CONFIG again, check **every** stable field,
   feed alert bookkeeping and consume its readiness as the new generation
   baseline. Only timely verification of the entire owned target commits a
   new verified generation, clears dirty and admits initialized acquisition.
   Failure at the last read leaves dirty even when every write ACKed.
   If that CONFIG reports BUSY, keep its read effects, renew the guard at
   `0x04` within the remaining budget and repeat final verification before
   committing the generation.
   Reconfiguration of an already initialized target can therefore leave
   latest reads available with untrusted provenance. No rollback is implicit.

`reset()` uses the last verified stable settings with canonical MOD=00/01,
zero status/reserved bits and bit 1 set on TMP117/M/N or TMP119 only. Discard
startup/guard, initialization, live profile/alert trust and shot/ready
evidence immediately before the single command attempt. Preserve desired
settings and historical events/samples. `I2C_NOT_STARTED` leaves live
state invalidated with no reset interval. A failed attempt leaves uncertain
effects. Retain the clock-rounded 2 ms from completion of any possibly
issued command before reset-dependent observation. On success establish a
new postwait compatible ID/FIRST_ACK, wait the separately rounded 3 ms,
then read `0x04`, CONFIG, TLOW, THIGH and OFFSET. A BUSY CONFIG acknowledges
flags and requires a paced guard renewal and another CONFIG read. The scan records complete
words in `verificationReads`, including a complete late callback. It returns
`CONFIG_MISMATCH` with the first differing owned pointer after a complete
scan. An unsafe guard, transfer fault or exhausted budget stops dependent
reads and returns that failure. Matching fields leave trust UNKNOWN, and
owned drift latches DIRTY. Both outcomes preserve the historical verification
time and generation. Keep initialization clear until verified replay or
successful adoption from UNKNOWN with no unresolved dirty fields.
After `resetUnverified()`, a failed command or an incomplete reset wait,
the next begin, recovery, adoption or unverified reset waits out the remaining
command interval before its ID read, including after `end()`. If the same
instance rebinds to that address while the wait is outstanding, the first
managed operation starts a full reset wait in the new clock epoch. Managed
identity reads at a different address can proceed immediately. Bound-only diagnostics keep their
ordinary read semantics and supply no startup proof. No observed reset bit, factory image,
EEPROM reload, EUN state or bus availability is assumed. [Safety policy
and per-model evidence](eeprom-and-reset-policy.md).

## Acquisition and read effects

- **Latest.** A timely complete TEMP read publishes the word, including
  possible startup sentinel `0x8000` or an old value after a settings
  change. In a verified continuous profile that lost its readiness baseline,
  a complete TEMP read establishes a new boundary at its completion. A later
  DATA_READY indication can then count toward freshness. Record the generation
  and trust *at observation*. Latest alone does not attribute the stored word
  to a conversion under those settings.
  `0x8000` decodes to −256 °C and can be a confirmed saturated result.
- **Continuous fresh.** Obtain this operation's safe `0x04`. If the current
  generation lacks a baseline, the first destructive baseline read consumes
  old readiness without publishing it. Otherwise use one unconsumed ready
  observation of the same verified generation, or compare CONFIG and require
  DATA_READY set. Then read TEMP once. A not-ready try preserves caller
  output and cache. For the first blocking or cooperative check after
  entering continuous mode, allow the upper active estimate plus 10 ms
  from mode-write completion, rounded up with one extra clock tick.
  If final verification consumed READY or adoption established the baseline,
  use the nominal CONV × AVG period from that CONFIG observation. A later
  read-only CONFIG check that captures eligible READY supplies immediate
  credit for one guarded TEMP read and starts the next period at that
  CONFIG tick. Pace later checks by the nominal period from poll completion
  within the same deadline.
  Time, a changed temperature or a GPIO transition supplies no fresh proof.
- **Managed one-shot.** Require desired shutdown, initialization and verified
  clean settings locally. Read `0x04`, then CONFIG and compare all owned
  stable CONFIG fields **before any CONFIG write**. Mismatch or unowned
  MOD=11 latches dirty with zero CONFIG writes. Write guarded SD to abort
  residual work, read and compare CONFIG in SD to consume stale readiness,
  then write MOD=11 **once**. Keep desired shutdown. From physical trigger
  completion, schedule the first readiness poll at AVG count × the applicable
  single-conversion maximum, rounded up for the authoritative clock. Later
  polls follow the bounded pacing policy. Require new DATA_READY for this
  trigger, then read TEMP. MOD is never proof of completion or quiescence.
- **Trigger ownership.** A terminally successful trigger permits MOD=01 or
  11 as compatible with desired shutdown during the shot and after
  completion, timeout or cancellation, until a successful explicit SD write
  or invalidation/rebind. All other fields must still match. A late trigger
  retains physical ownership and returns timeout. An ambiguous SD/trigger
  invalidates trust and cannot establish verified shutdown or a new owned
  trigger. Cancel/timeout performs no restore or retrigger. A later managed
  shot must pass its own preflight and SD/baseline boundary.
- **Every CONFIG/TEMP reader.** Compare observed CONFIG against the expected
  stable fields for the current step when known. On drift, retain its flags,
  mark dirty and stop dependent acquisition even if ready was set. CONFIG
  consumes DATA_READY and acknowledges alert-mode HIGH/LOW. OR captured
  alert events into the bounded historical record before any later step.
  A later zero cannot erase them. Therm HIGH is a live hysteresis level
  and LOW is zero. TEMP consumes DATA_READY only. Diagnostic CONFIG may
  retain eligible same-generation readiness. TEMP, ambiguous destructive
  reads, reset or outside access consume or invalidate that evidence.
  A failed CONFIG read can lose readiness and alert-mode events. A failed
  TEMP read can lose readiness alone. Both preserve previously captured alerts.
- **Publication.** A late successful read updates physical health (when
  tracked), observed words and read effects, even in a failed composite.
  It cannot publish a sample, replace the last good cache, mark initialized
  or clear dirty. Late writes retain their physical effects. Cached samples
  are immutable acquisition records. After reconfiguration, invalidation or
  reset, expose them as historical. Sample-age validity requires the same
  clock epoch and a known observation time, including a valid zero. Record
  offset observations independently of conversion attribution. Only a new
  confirmed conversion under the verified generation may be attributed to
  its changed offset. Never add the chip's offset to TEMP again.

For example, a cached fresh generation-7 sample at raw `0x0C80` remains
25 °C with its generation-7 offset and observation time after a verified
offset change creates generation 8. A latest read of the same bits under
generation 8 reports `freshConversion=false` and unknown offset. A later
generation-8 ready observation plus a timely TEMP read can publish a fresh
25 °C with the new calibration.

A ready bit can coalesce conversions. An MSB-first combined read is required,
but TEMP byte latching during a simultaneous continuous update is unspecified.
Under exclusive ownership a completed one-shot in shutdown has a stable TEMP.
Missed events return not-ready or timeout. The polling intervals, timing
conditions and unresolved TMP117 DATA_READY observation are recorded in
[conversion behavior and vectors](device-behavior.md).
