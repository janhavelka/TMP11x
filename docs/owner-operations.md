# Cooperative owner operations

One application owner drives one TMP11x instance per physical sensor. A start
validates a request and returns its token. Only `poll` advances its register
steps. A terminal result occupies the same slot until the owner takes it.
The synchronous APIs use the same apply and acquisition steps. The public
types, callback signatures and device gates are defined in the
[API contract](api-contracts.md) and the [register ownership map](architecture.md).

## Firmware owner decisions

The application owns the controller, pins, routes, clock and arbitration.
One callback can include a separate mux selection. Count that bus work
in the adapter, in addition to the sensor frames below.

| Owner decision | Public input and evidence | Maximum work and follow-up |
| --- | --- | --- |
| Identify a target or leave it alone | `bind(Config)`, `readIdentity(IdentityInfo&)`, `unbind()` | Zero, one combined read, zero. Reject a mismatch and verify the BOM and route. |
| Adopt, install or repair | `startAdopt(SensorSettings, …)`, `startInitialize`, `startConfigure(Config, …)` or `startRecover`. Inspect the terminal status and `getSettingsSnapshot()`. | Start uses zero I²C. Adoption only reads. Apply and recovery can write. Select recovery explicitly when the retained profile and target are still intended. |
| Pace a sample | `startRead(ReadKind, …)` returns an `OperationToken`. Use `getOperationSnapshot().nextPollAtMs` and the bound floor clock. | Only the owner calls `poll(0, 1)`, giving at most one callback per turn. The optional absolute tick wraps and can be absent while runnable. Reaching it cannot schedule I²C or prove freshness. |
| Collect data and handle alarms | `takeResult(token, result)`, `getAlertStatus()`, `takeAlertEvents(events)` | Zero I²C. Check `result.status` separately from successful collection. Use `sample`, `observedFlags`, `readClearMask` and `possibleReadClearMask` even when a read may have cleared an event before failure. The application decides what to store or signal. |
| Stop or defer | `cancel()` then `takeResult`. Inspect `callbackCount`, `targetAttemptCount()`, `writeRefusal` and `writePossible`. | Zero I²C. Cancellation retains effects. Never infer rollback. If a write was possible, inspect trust before deciding whether to verify, recover or leave the target idle. |
| Lose route or device continuity | Drop the board's route cache and call `invalidateRetainedPointer()` on affected aliases. For possible foreign changes use `invalidateDeviceState()` on the affected device with a free slot. | Local only. Re-establish ownership and confirm identity before further writes. Rebind on a clock discontinuity or target change. |
| Commission or address a segment | Supply explicit `ProgramRequest` and history, or a complete participant list for `generalCallReset` or `scanAlertResponses`. | The owner authorizes, budgets and persists the session, reconciles possible writes and invalidates affected aliases. See [EEPROM and reset policy](eeprom-and-reset-policy.md) and [work by API](#clock-and-work-by-api). |

The [work limits](#work-limits) cap a timed job across turns at 256 phase
dispatches. The [two-device client](../test/consumer/shared_owner.cpp)
parks A, finishes B, then services A on the same clock. A later receive
fails. The owner discards route evidence and takes no further bus action,
even after advancing the clock by ten seconds. The choice to retry, report
or stop belongs to firmware.

## Admission

Synchronous `adopt()` requires a free slot and uses `operationTimeoutMs`.
On a warm restart bind first, then compare the expected live settings under
exclusive ownership. A successful comparison establishes a CONFIG boundary
without a known mode-entry time.

All six job kinds use the same register phases as the synchronous methods.
READ keeps its acquisition phase, guard and deadline in the sensor's slot
while the application services other sensors.

The common trailing arguments to each start are `uint32_t nowMs, uint32_t
timeoutMs, OperationToken& token`. Start and poll ignore the supplied
`nowMs` for **all** timing decisions and timestamps. On success start
returns `IN_PROGRESS`, copies the request into the slot and assigns the
token. Borrowed callback contexts must outlive the binding.

| Start, with common arguments omitted | Required local state | Work permitted in subsequent polls |
| --- | --- | --- |
| `startInitialize(…)` | Bound, including a previously failed initialization. | Check ID, establish missing startup proof, guard, apply and verify the bound target. |
| `startRecover(…)` | Bound, including dirty, offline or invalidated. | Check ID, renew missing proof and replay the entire owned target. |
| `startConfigure(const Config& candidate, …)` | Initialized, clean and verified. Identical binding, valid candidate settings and capabilities. | Check ID and guard, then apply and verify the copied candidate. |
| `startAdopt(const SensorSettings& candidate, …)` | Uninitialized, UNKNOWN trust, valid candidate, no unresolved dirty fields and no sticky EEPROM unlock. | Check identity, startup and guard. Compare the copied candidate with zero data writes. |
| `startProgram(const ProgramRequest& request, …)` | Bound, session hook, valid selection and no pending session or sticky unlock. Reserve cycles and exclude other writers. | Check ID, startup, originals and guard. Compare a qualified image. If needed, verify shutdown, unlock and program selected words through idle. |
| `startRead(ReadKind::LATEST, …)` | Initialized in either desired mode. Dirty settings are permitted. | One TEMP read with observed trust and `freshConversion=false`. |
| `startRead(ReadKind::CONTINUOUS_FRESH, …)` | Initialized, verified clean, startup proof, desired continuous. | Guard, obtain eligible current-generation readiness, read TEMP. |
| `startRead(ReadKind::ONE_SHOT, …)` | Initialized, verified clean, startup proof, desired shutdown. | Guard, check stable fields, establish the SD boundary and trigger once. |

First check slot ownership. ACTIVE and RESULT_PENDING return `BUSY` even
for a malformed competing request. On a free slot, require a binding
(`NOT_BOUND`), a connected operation kind (`UNSUPPORTED` for an unavailable
engine), valid arguments and a usable deadline. Unknown read selectors and
invalid explicit budgets return `INVALID_PARAM`. Missing required clock
returns `CLOCK_REQUIRED`. Validate initialization (`NOT_INITIALIZED`),
managed trust (`CONFIG_DIRTY` for a dirty target), desired mode
(`INVALID_CONFIG` for the wrong mode) and the selected model's capabilities
(`UNSUPPORTED`). A known EEPROM-unsafe target refuses guarded work with
`EEPROM_UNSAFE`. Power stability and exclusion of outside access are owner
preconditions for using retained proof.

Compare configure's model, seven-bit address, all I²C callbacks and context,
both timeout fields, clock function/context/resolution, GPIO function/context
and offline threshold **by field**. The owner keeps each context bound to
the same physical target, route policy and clock epoch. A changed binding or invalid profile
returns `INVALID_CONFIG`. A managed offset on TMP116/N, even zero, returns
`UNSUPPORTED`. Initialize and recover have no binding argument. Commit the
slot and token only after all checks pass. Every start, including rejection,
uses zero sensor callbacks. Rejection leaves the output token, serial counter,
binding, desired profile and slot intact.

## Slot and result lifetime

| Method | FREE | ACTIVE | RESULT_PENDING |
| --- | --- | --- | --- |
| `getOperationSnapshot() const` | Report FREE. | Report ACTIVE with token and request kind, including read kind for READ. | Report RESULT_PENDING with the same identity and saved terminal status. |
| `poll(uint32_t nowMs, uint8_t maxTransfers)` | `RESULT_NOT_AVAILABLE` | `IN_PROGRESS` while waiting or more work remains. On completion, retain and return the terminal job status. | Return the saved job status, zero transfers. |
| `cancel()` | `RESULT_NOT_AVAILABLE` | Retain and return `CANCELLED`, zero transfers. | `BUSY`, preserve the result. |
| `takeResult(token, out)` | `RESULT_NOT_AVAILABLE` | `RESULT_NOT_AVAILABLE` | Wrong token gives `TOKEN_MISMATCH`. On a match, copy the result, free the slot and return `OK`. |

Only the owner calls these methods, between callbacks. Cancel acts on an
ACTIVE slot as found, even if the owner stopped polling. It requires no clock
read or bus action. If a poll already observed timeout, the timeout record
owns the slot. A failed take leaves `out` untouched. A matching take copies
the token, kind/read kind, terminal job status, last physical status/validity,
callback count, possible writes and read effects, and any timely successful
sample. `writeRefusal` retains a terminal pre-START refusal even when
timeout wins. `targetAttemptCount()` excludes that callback. The preceding
target attempt supplies `lastPhysicalStatus`. Combined reads have no
pre-START status. Even a failed route counts as a read attempt for job
and health accounting. Use the board counters to check how many target
transactions reached the controller. For ADOPT the result includes
the adoption evidence even after cancellation
or expiry. When the last callback returned a complete read, the result also
copies its pointer, raw word and completion time/validity into `lastRead`.
It stays available on timeout. A write, failed or short read, or zero
callbacks leaves `lastRead` empty. A cancelled job with no callbacks has
count zero and no physical status. Taking a failed job still returns
`OK`. The result's read effects
come from this job's callbacks. Taking alert events from the instance while
the job is active or pending preserves that job's evidence. Taking the
result also leaves the instance's events available to their own consumer.

PROGRAM retains the selected words, original observations and possible
cycle charges in `result.program`. Taking the result releases the slot.
Any possible unlock still requires [session recovery and verification](api-contracts.md#commissioning-job-evidence).
Blocking `programPowerOnDefaults` drives and consumes this same job under
`operationTimeoutMs`. The owner handles reload separately.

The snapshot copies stored state without sampling the clock or servicing the
job. If the deadline has elapsed since the last service, inspection still
reports ACTIVE. A subsequent cancel returns `CANCELLED`. A subsequent poll
instead observes expiry and retains `OPERATION_TIMEOUT`, even at budget zero.

Use `operationActive()` and `resultPending()` to test the slot directly.
Only ACTIVE can have a `nextPollAtMs` hint. An empty optional on ACTIVE
means poll now. An engaged optional gives the earliest useful service tick
in the bound epoch. A snapshot taken after that tick still shows the same
hint until service. In particular, zero is a valid wake tick.

A synchronous `tryReadFresh` has no job slot or `nextPollAtMs`.
The [native example](usage.md#pace-a-continuous-read) waits one nominal
period after a TEMP read, then allows a 5 ms wait after each
`MEASUREMENT_NOT_READY` while the deadline permits. Active jobs already
pace their own register checks. Calling `poll` every 5 ms cannot make
an operation run before its hint.

The [shared-bus consumer](../examples/shared_bus/Consumer.h) schedules
five-second jobs and checks each device within half a wrap. Under that
bound, `uint32_t(now - wake) <= INT32_MAX` means the wake tick is due.
If the scheduling gap could exceed that bound, service the slot directly
while the [deadline arithmetic](#deadline-arithmetic) still applies.
Cancel and take the result if clock continuity is lost.

An `OperationToken` identifies the issuing live instance and a nonzero
32-bit admission serial. Compare both for a retained result. Two sensors
can each issue serial 1. A scheduler keeps the issuing instance and token
together. The device class has a stable address and disallows copy and
move construction and assignment. This keeps one binding, slot and serial
history per issuer. Tokens and results can be copied as values. The
serial starts at 1, advances only on acceptance and survives end, unbind
and rebind. After issuing `UINT32_MAX`, the next otherwise valid start
returns `WORK_LIMIT` (token space exhausted). Never issue zero or recycle a
serial. Destroying the instance ends the token's lifetime. A serialized
serial alone cannot identify a sensor across instances or owner sessions.

While ACTIVE or RESULT_PENDING, all unrelated I²C calls, including ID,
probe, TEMP, CONFIG, EEPROM, dumps and reset, return `BUSY` before I/O.
The same gate covers every start, bind, begin, end, unbind and
`invalidateDeviceState()`. Local snapshots and explicit alert consumption
remain available. GPIO observation uses its separately bound callback.
Serialize these calls too. After loss of power or outside access, stop
using live evidence, cancel if active, take the result, invalidate and
recover explicitly under restored power and exclusive ownership.

## Clock and work by API

| API | Clock requirement | Maximum sensor callbacks or scheduling rule |
| --- | --- | --- |
| Bind, end, unbind, invalidate, capability/codec/timing queries, settings/health/online/last-sample and alert getters, operation snapshot, take alert events, cancel, take result | None | Zero. GPIO level needs its own hook and uses zero I²C. |
| `getLastSampleAgeMs` | Same authoritative epoch and valid TEMP completion timestamp | Zero. Missing sample or unknown age returns `MEASUREMENT_NOT_READY`; missing hook with a cached sample returns `CLOCK_REQUIRED`. Preserve the output on failure. |
| Probe, identity, read one mapped register or one EEPROM shadow | Optional for observation time | One neutral combined read. |
| Register snapshot, EEPROM snapshot | Optional | ID first. At most 10 reads for a full dump, 6 or 5 for lock plus four or three shadows including ID. Stop at first failure. |
| Managed readConfiguration, readLimits, readTemperatureOffset, verifyConfiguration | Optional | Respect initialization and model gates. At most 1, 2, 1 and 3–4 tracked reads respectively. |
| `readLatest`, `readTemperature`, `tryReadFresh` | Optional | One tracked TEMP for either latest-value call. Untimed continuous try uses at most three tracked callbacks and never waits. |
| `readRetainedTemperature` | Optional | One tracked receive without a pointer. Requires a free slot, initialization, receive hook and exclusive TEMP selection. |
| [`readPowerOnImage`](api-contracts.md#power-on-image) | Required | Up to nine tracked reads, including ID and CONFIG. CONFIG may clear flags. No writes. |
| `comparePowerOnDefaults`, `restoreProgrammingSession` | None | Zero. Comparison requires a qualified image. Restoring session evidence invalidates live proof. Missing or contradictory history keeps writes blocked. |
| [`writeEepromScratch`](api-contracts.md#locked-scratch) | Required | Up to seven tracked callbacks on TMP116/N or six on the other models. Includes at most one locked shadow write with a dedicated hook and explicit consent. |
| `verifyGeneralCallIdle`, `verifyProgrammingIdle` | Required on first alias | Wait at least 7 ms and make one tracked EEPROM_UL read within the first alias's `operationTimeoutMs`. |
| `programPowerOnDefaults`, `verifyProgrammingReload` | Required | Separate `operationTimeoutMs` budgets for commissioning and verification. Reload verification reads only. |
| `generalCallReset`, `scanAlertResponses` | Required on transport | One broadcast write or up to the supplied capacity of receives within the transport's `operationTimeoutMs`. Neither operation charges individual health counters. |
| Both begin overloads, adopt, configure/setters, recover, reset and resetUnverified | Required | `operationTimeoutMs` bounds the entire synchronous operation. Check a replacement binding's clock before installation. |
| `triggerOneShot` | Required | One EEPROM_UL read and at most one CONFIG write within `operationTimeoutMs`. BUSY at the sensor ends the call with `MEASUREMENT_NOT_READY`. |
| `readFreshBlocking`, `readOneShotBlocking`, all starts and active poll, including a LATEST job | Required | Explicit whole-operation timeout, including time between owner turns. |

With no hook, clock-optional observations carry invalid timestamps. Managed
initialization itself needs a clock. Tick zero is valid with a valid stamp.
Age is the unsigned elapsed time since the host observed TEMP. The owner
must establish continuous time and an unambiguous difference between
the acquisition and current floor readings as defined below. A clock
restart or change of epoch requires rebind.
An owner needing older ages tracks them in a wider timebase. A cache read
preserves the acquisition time, generation, offset provenance and freshness
of the original sample.

Sample completion and the health fields `lastSuccessMs` and `lastErrorMs`
wrap every 2³² ms (about 49.7 days). Check the corresponding validity
flag. When a new observation arrives, read the owner's 64-bit monotonic
milliseconds rounded down to the same resolution in the same epoch.
If the elapsed floor interval is known to be less than one wrap, extend
the tick once and retain the result with that observation.

```cpp
const auto ageMs = static_cast<std::uint32_t>(now64 - tick32);
const std::uint64_t completedMs = now64 - ageMs;
```

For example, tick `0xFFFFFFFE` at `now64 = 0x100000001` is three
milliseconds old. Subtract the saved completion time from later 64-bit
readings to compute age across wraps. An old cached sample or last error first seen after
an unknown gap has no recoverable absolute time from the low word alone.

### Deadline arithmetic

The hook reports monotonic milliseconds rounded **down** to a tick of
`q = clockResolutionMs` before truncation to 32 bits. A job starts with
the hook reading at admission. For `1 <= timeoutMs <= INT32_MAX` and
`1 <= q <= INT32_MAX`, set the budget to `(timeoutMs / q) * q` using
integer division. Reject zero, excessive or sub-tick budgets before
commitment. Every elapsed interval, including time parked by the owner,
uses unsigned subtraction. One implementation keeps the previous hook
reading and subtracts each unsigned delta from the remaining budget,
saturating at zero. This works across wrap even when a long final service
gap takes the job more than one wrap from admission. Check expiry at equality.

To measure elapsed time by subtraction, the owner must know that the two
**unwrapped floor readings** differ by less than `2^32` ms. A sufficient
bound on the actual interval is `2^32 - q` ms, including callback time.
Rounding the earlier reading down can add almost one tick to the measured
interval. For example, with q=2, physical times 1 and 4294967296 ms both
report zero. Their physical gap is less than a wrap, yet a 10 ms job has
long expired. The two low words cannot detect this case. If service
continuity is lost, cancel the active job and take the result before
resuming timed work. A direct sample-age calculation needs the bound from
acquisition to query, even when intervening polls met it individually.

For example, the following C++17 checks exercise the callback and wait
arithmetic at wrap and at the largest supported tick. The wait helper
accepts whole milliseconds already rounded up from the specified interval.

```cpp
#include <cstdint>

constexpr std::uint32_t remaining(std::uint32_t budget, std::uint32_t previous,
                                  std::uint32_t current) {
    const std::uint32_t elapsed = current - previous;
    return elapsed < budget ? budget - elapsed : 0;
}

constexpr std::uint64_t minimumWait(std::uint32_t ms, std::uint32_t tick) {
    const std::uint64_t q = tick;  // validated, positive resolution
    return q + ((ms + q - 1) / q) * q;
}

static_assert(remaining(12, 0xfffffff8u, 1) == 3);
static_assert(remaining(3, 1, 4) == 0);
static_assert(remaining(3, 1, 5) == 0);
static_assert(remaining(3, 1, 1) == 3);
static_assert(remaining(10, 0xfffffffeu, 0) == 8);
static_assert(minimumWait(3, 10) == 20);
static_assert(minimumWait(1, 2147483647) == 4294967294ULL);
```

Each timed callback, including the last, follows this order.

1. Sample the hook and update remaining time. If expired, finish with
   `OPERATION_TIMEOUT` and zero further transfers. Check the phase's due
   time and work allowances before starting a callback.
2. Pass `min(i2cTimeoutMs, remainingMs)` to exactly one callback. Charge
   the callback even if the adapter refuses a write before START.
3. Resample on return. Account for the terminal physical status, complete
   observed words, possible mutation and destructive reads even on expiry.
   If expired, finish with `OPERATION_TIMEOUT`, including when the physical
   status is an error. The adapter can return after the logical deadline
   despite clipping, for example when the pre-call tick has unknown phase.
   A timely physical error ends the operation with that error. Sample
   time again before a deferred terminal success/publication.
   Expiry suppresses publication and further I²C.

For example, a 12 ms LATEST job starts at tick 100. Its TEMP check sees 102.
If bus authorization next sees 101 after wrap, the elapsed interval since
102 exhausts the remaining 10 ms. The result has zero callbacks, DATA_READY
stays available on the sensor, and the historical sample remains in the cache.

For a minimum wait of `d` ms after a callback with floor reading `t`, the
earliest eligible elapsed interval from `t` is `q + ceil(d/q) * q`. The
extra tick covers the unknown sub-tick completion phase. Some behavior
vectors give an exactly tick-aligned completion as a fixture input. A
public hook reading alone supplies no such alignment. Round fractional
conversion durations up without first truncating to milliseconds. Calculate
in a wider type and compare the interval with the remaining time at that
origin before narrowing. If the next required callback is due at or beyond
expiry, finish with `OPERATION_TIMEOUT` without issuing it. Store a bounded
relative wait and decrease it by elapsed time. For a continuous baseline
predating admission in the same uninterrupted epoch, the unsigned
difference is a lower bound on elapsed floor time even across multiple
wraps. Credit at most that difference toward the minimum wait. An aliased
short difference can delay the poll. A missing valid timestamp earns zero
credit. Allow one due poll and pace again from its actual completion.

### Work limits

These numbers are software policy for the shared step engines. One phase
dispatch performs bounded local work and invokes zero or one sensor
callback. Recording its physical outcome and deciding terminal success or
failure are part of the same dispatch.

| Limit | When the allowance runs out |
| --- | --- |
| Per `poll`, at most 32 phase dispatches and at most `maxTransfers` sensor callbacks. | End the turn with `IN_PROGRESS` if more work remains. At budget zero check state and deadline only. A parked wait returns immediately. |
| Per timed operation, at most 256 phase dispatches across all turns, including each guard reread and each readiness poll. | The last permitted dispatch can finish normally. If a further dispatch is required, finish with `WORK_LIMIT` before issuing it. A new turn cannot renew this allowance. |
| During a wait, at most 1,000,000 unsuccessful positive-budget checks of the same hook tick without phase progress. Applies to blocking loops and cooperative service. | A further such check returns terminal `WORK_LIMIT`. A changed tick or actual phase progress resets this counter. A zero-budget turn never spins or charges a wait check. |

Deadline expiry takes precedence when a work check also finds no time left.
If dispatch 32 of a turn is dispatch 256 of the job, finish on that turn.
Return the step's terminal status, or `WORK_LIMIT` if it needs another step.
Waiting probes spend no dispatch or transfer allowance. Blocking wrappers
drive the same bounded phases without sleeping or calling a yield hook.
Even with a frozen clock, a blocking call terminates. With an advancing
clock the fixed deadline bounds the number of distinct ticks as well.
Repeated equal readings are normal. `WORK_LIMIT` reports resource exhaustion;
it supplies no diagnosis of a broken clock. An owner withholding all transfer
budget on a frozen clock can inspect or cancel its parked job.

## Register steps, observations and publication

**Reset before initialization.** With UNKNOWN trust and no unresolved
dirty fields, call `resetUnverified()` on TMP117/M/N or TMP119. Active
jobs and retained results return `BUSY`. The operation deadline covers
any prior reset wait, ID, startup, the EEPROM guard, CONFIG and command.
A BUSY CONFIG consumes flags and requires another paced guard and CONFIG.
The driver invalidates live state before dispatch. Even a late or ambiguous
write leaves a pending reset interval. `I2C_NOT_STARTED` keeps the
invalidation and skips that interval. After an ACK, choose adoption for
read-only verification or recovery for replay. See the
[v2 reset command](cli-protocol.md#unverified-addressed-reset).

**Adopt.** The slot owns the candidate and optional `ReloadEvidence` passed
after it. Honor any pending reset wait, then verify ID, startup and lock.
Read CONFIG, THIGH, TLOW and supported OFFSET. BUSY in CONFIG consumes flags
and requires a renewed guard before comparing again. Only a timely match
publishes the new generation, using the matching CONFIG tick as its boundary.
Cancellation, expiry and mismatch preserve the old target and generation.
Take the result to inspect `result.adoption`, including completed words from partial scans,
historical flags and the first failed pointer. The
[reload conditions](api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
apply across all owner turns.

**Initialize, configure and recover.** Start from the bound target or copied
candidate. Begin/recover with missing startup proof use the completion of the
current operation's first successful compatible ID read as FIRST_ACK and
wait the 3 ms policy interval.
Discard an unfinished origin when the operation ends. On every mutation or
fresh acquisition, obtain a current-operation `0x04` guard. EUN set stops
guarded work immediately, including with BUSY set. Keep the unsafe latch
until the owner's corrective action, invalidation and renewed proof. With
EUN clear and BUSY set, timed work waits at least 1 ms from that read's
completion (floor-clock rule) before rereading `0x04`. A CONFIG BUSY
observation also cancels the guard. Retain its flags, check drift, then
pace a guard renewal before dependent work. A transfer failure ends the
attempt. Guard and FIRST_ACK have different lifetimes. [Safety and startup policy](eeprom-and-reset-policy.md#startup-and-operation-guard).

On return from configure's first possible write, including guarded SD,
retain the candidate as desired and mark the profile dirty. Cancellation
before dispatch or a proven refusal preserves the previous target and all actual read
effects. Discard prior conversion evidence when mutation begins. Apply and
verify stable CONFIG, both limits and supported managed offset in
SD. A job may adopt crossed alert limits. To enter therm afterward, supply
an ordered pair in `startConfigure()`. The job verifies both words before
enabling therm, even if the first write already restores order. When leaving therm
for inverted alert-mode limits, verify alert mode in SD before writing a
limit that would invert the pair. Observe supported unmanaged offset. An
unexplained change under assumed exclusive access invalidates live state
and stops replay. A timely observation gives `CONFIG_MISMATCH`; expiry
retains `OPERATION_TIMEOUT` and the observed word. TMP116/N uses `0x07`
for EEPROM3. Consume the SD baseline, write the desired mode and
compare all final stable fields. If the final CONFIG shows BUSY, renew the
guard and repeat verification within the remaining budget. Only timely
verification of the entire target establishes a verified generation and
initialization. That final matching CONFIG establishes the generation's
baseline. Retain its alerts and consume its DATA_READY without crediting
it to a later fresh read. A partial or ambiguous write retains the target,
affected fields and dirty evidence. Recovery requires an explicit new operation.
An already initialized instance can retain latest access with dirty trust.
A failed first initialization cannot grant it. [Apply order and identity exceptions](api-contracts.md#startup-apply-and-reset).

**Continuous fresh.** An untimed try stops after one BUSY guard read, or
after safe guard plus CONFIG with BUSY, with `MEASUREMENT_NOT_READY` and
no TEMP. Stable drift in CONFIG returns `CONFIG_MISMATCH` and latches
dirty even with BUSY or DATA_READY. A missing baseline in an otherwise
verified generation consumes the first observation without publication.
Require one unconsumed eligible ready observation for that generation,
then one timely TEMP. If a blocking read or a job claims READY and ends
before TEMP, the next fresh read needs another eligible event. Captured
HIGH/LOW events remain available to the alert consumer. A job also keeps
its observed CONFIG flags in the result.
An ambiguous CONFIG or TEMP read discards any saved
ready evidence. The next fresh attempt needs a new eligible observation.
After a verified continuous entry, the first timed check uses the mode
write's completion tick and the active upper estimate plus 10 ms.
Apply the normal clock rounding and extra tick. If final apply verification
consumed READY, wait a nominal CONV × AVG period from that boundary.
If a later read-only CONFIG observation captures eligible READY, the next
guarded read can go straight to TEMP. Pace the following CONFIG poll from
the CONFIG observation tick, even if a multiword scan finished later.
Adoption supplies only a boundary, so use the nominal period there too.
After a poll, pace the next check from its completion by the nominal period.
A latest read requires no guard and has no fresh-conversion claim.

**Trigger only.** Call `triggerOneShot(result)` only with a free slot.
The bound clock limits the guard and trigger to `operationTimeoutMs`.
EEPROM BUSY ends the call after one guard read. An ACK records issuance
and leaves the slot free. Keep the device under exclusive ownership across
turns. Use an ALERT event to schedule a CONFIG read and inspect
`triggerReady` on that observation. TEMP can clear READY without observing
it. An intervening acquisition, failed destructive read, BUSY or premature
retrigger can lose attribution. A managed shot establishes its own boundary.
[Issuance and attribution](api-contracts.md#stage-57-adoption-trigger-and-reset-contract).

**Managed one-shot.** Under the guard compare every stable CONFIG field
before writing anything. Only an earlier physically successful owned
trigger permits MOD=11 here. Write guarded SD, read matching SD CONFIG
to consume stale readiness, then issue exactly one MOD=11 write. Desired
mode remains SD. From physical trigger completion wait the AVG count
times the model's single-conversion maximum before polling CONFIG. After
a ready-clear poll wait at least 5 ms from its completion. Compare every
stable field at the SD baseline and at every readiness poll, applying the
owned MOD exception only while it is valid. On drift, record the returned
flags, latch dirty and stop before the next transfer. A timely mismatch
returns `CONFIG_MISMATCH`. Require new DATA_READY for this trigger, then
read TEMP. Apply the floor-clock rule to each wait.
Use the [conversion windows and literal vectors](device-behavior.md#polling-and-deadlines)
when sizing a budget. A due tick, GPIO level, MOD field or cached
temperature alone supplies no completion evidence.

A successful trigger, even if late, permits observed MOD=01 or 11 with
matching remaining stable fields, through completion, cancellation and
timeout. Retain that provenance until a successful explicit SD write or
invalidation of device knowledge. A failed ambiguous SD/trigger leaves
the effect uncertain and trust dirty. Neither a failed write nor a later
MOD value establishes a new trigger. A later managed shot requires its own guard,
SD and baseline. Cancel performs zero rollback or retrigger writes.

**Every observation.** All job transfers are tracked. Count one physical
outcome per target attempt independently of operation status. Normalize
nonterminal adapter status to `I2C_ERROR` with its detail. Preserve a
known NACK phase, short transfer, bus error or transport timeout. Local
refusal, cancellation, work exhaustion and deadline expiry add no physical
failure. Complete CONFIG reads, including late ones, retain raw fields
and consumed DATA_READY. OR alert-mode HIGH/LOW into the event record with
source, mode, generation, timestamp validity and uncertainty. Aggregate
mixed origins explicitly. Therm HIGH is a live level. Every completed TEMP
read, including a diagnostic or late read, consumes outstanding readiness.
An ambiguous CONFIG read can also lose alert events. A failed TEMP
can lose readiness alone. Preserve historical events on either failure.
Use timely, eligible evidence once. Late observations and partial results
cannot clear dirty, initialize, publish a successful sample or replace the
last-good cache. [Read effects and output exceptions](api-contracts.md#status-and-retained-evidence).

## Application bus ownership

Charge a combined pointer/repeated-START/two-byte word read as one sensor
callback, and a pointer/MSB/LSB data write as one. The board adapter owns
one critical section per callback. Acquire the bus, select the target route
through STOP, keep the lock through the sensor transaction and release it
on every exit. Either select the route in each callback, or cache a route the
owner verified and invalidate it on failed selection, any target transfer
failure or continuity loss and any foreign selection. Route failure
suppresses downstream sensor traffic. The turn still spent its callback.
Count mux transactions separately in board instrumentation and bus budgets.
Keep the same physical sensor under exclusive ownership across dependent
reads, writes and waits. Release the bus to other sensors between callbacks.

Before using a retained TEMP read, ensure no route switch or foreign
selection has occurred since the last successful acquisition. On a mux
change, call `invalidateRetainedPointer()` on every affected instance
outside the transport callback. This is bus-silent even during a job or
while its result is pending. Restoring a cached route cannot restore a
pointer. Possible foreign sensor access or power loss requires full
device invalidation after releasing the slot.

The adapter enforces the supplied timeout across lock, mux and controller
work, checks complete lengths and returns one terminal status. If its SDK
cannot bound the transfer within the remaining time, refuse before starting
the transaction. No retained buffers, re-entry, hidden retries or bus lock
held over a conversion wait. The board sets electrical timing. Between START
and STOP, if the controller holds SCL low or the sensor holds SDA low
without clocks, TI gives a **20–40 ms** serial-interface timeout (35 ms
typical in prose). This concerns the sensor
interface. The application bounds its callbacks independently, and a job
can span many short transactions. [Exact-part timing rows and prose](device-behavior.md#polling-and-deadlines).

## Owner scheduling and write evidence

The following scheduling and transport rules apply to the
[unreleased API](../CHANGELOG.md#unreleased).
The conversion estimates come from the electrical
and mode tables (SBOS740A pp.5,13–14,27, SNOSD82D pp.6,14–15,28,
SNIS236 pp.7,16–17,35).

| Consumer question | Contract |
| --- | --- |
| When should I service the slot? | The passive snapshot derives `nextPollAtMs` from the last service as `previousMs + waitMs` modulo 2³². A required wait reaching or passing expiry ends the job with `OPERATION_TIMEOUT` immediately. No wake tick is published in that case. |
| Did the target write start? | Reserve adapter status `I2C_NOT_STARTED` for positive knowledge that no target START occurred. Charge the callback/owner turn and any separate mux selection. Charge zero physical target attempts or health failures. On the first apply write preserve the previous target and trust. Leave `writePossible` clear. A later refusal preserves any earlier write and dirty evidence. Reset retains its pre-dispatch invalidation but schedules no wait for this status. After target START a failure is ambiguous. Expiry never licenses another write. |
| What can I inspect while parked? | `getSettingsSnapshot()` reports `eepromUnsafe` across rebind until external correction and explicit invalidation, retained proof in `startupReady`, and unconsumed READY evidence in `readyPending`. A job can hold that evidence for its own TEMP read. Inspection never consumes it or grants access to the sensor. |
| When can a continuous sample first be ready? | After a known continuous-mode entry, use the active-conversion estimate plus scheduling slack for the first CONFIG check. Pace later checks by the configured cycle. Adoption establishes a read boundary without a known mode-entry time. Only observed READY can qualify a sample. |
| Can the board reuse its mux selection? | Use a selection verified by this owner while ownership and route continuity hold. Invalidate the cache on failed selection, target transfer failure or continuity loss, and foreign selection. Suppress target traffic when routing fails. The board owns route state across devices. |

Consumers that need long-lived timestamps extend the 32-bit sample and
health ticks in their own monotonic epoch while wrap is unambiguous. An MCU
restart breaks that continuity. Durable EEPROM session accounting belongs
to the owner. See the [commissioning contract](eeprom-and-reset-policy.md#commissioning-and-power-on-defaults).

## Acceptance traces

Each `R` or `W` below is one terminal sensor callback. Sensor callback counts
exclude clock reads and mux traffic. Except where stated, the fixture supplies a free, appropriately
initialized, verified sensor and a timely clock.

| Case | Stimulus | Expected result |
| --- | --- | --- |
| Passive inspection at expiry | Admit LATEST and let its deadline elapse before its first poll. Inspect twice, cancel, inspect the pending result, take it and inspect again. Separately repeat through the two inspections and poll with budget zero. | Both active snapshots carry the accepted token and READ/LATEST. Cancel retains `CANCELLED` for a matching take. The free snapshot has no job identity. In the second run only the poll retains `OPERATION_TIMEOUT`. Both runs use zero sensor callbacks. All inspections use zero clock calls. |
| Admission and teardown | Change each configure binding field in turn with a saved token in the output. Separately start a valid job and try bind/end/unbind/invalidate, ID/EEPROM reads and another start before and after cancel. | Mismatch gives `INVALID_CONFIG`, preserves the saved issuer and serial, and uses zero callbacks. A valid start reads the bound clock, issues a new token and uses zero sensor callbacks. All competing calls give `BUSY` until take. |
| Retained identity | Sensors A and B each issue serial 1. Cancel A, poll A again, cancel again, try B's token on A, then take A's token twice. After end/rebind, cancel A's next accepted job and try the old A token before taking the new one. | The first sequence returns `CANCELLED`, `CANCELLED`, `BUSY`, `TOKEN_MISMATCH`, `OK` with cancelled record, then `RESULT_NOT_AVAILABLE`. The stale token also gives `TOKEN_MISMATCH` with output and pending result intact. Zero sensor callbacks throughout. The last allocatable serial works once. Even after end/rebind the next valid start gives `WORK_LIMIT` with its output intact. |
| Wrap and equality | Cache raw `0x0D00`. At hook `0xFFFFFFF8`, q=1, start LATEST with 12 ms, passing caller time 100000. At hook 1, poll with caller time 0 and callback cap 50. TEMP returns `0x0C80` and OK at hook 4. Repeat with a short read at 4, then with `poll(any,0)` at 4 before any transfer. | Each matching take returns a timed-out record with no sample. The cache stays `0x0D00`. The first run grants 3 ms, counts one physical success and retains pointer `0x00`, word `0x0C80`, valid tick 4 and readiness consumption. The short read counts one physical failure with possible readiness loss and empty `lastRead`. The zero-budget run has zero sensor callbacks, no physical status and empty `lastRead`. |
| Coarse clock | q=10, FIRST_ACK at floor tick 50. Try the 3 ms wait at 60 and 70. In a separate run admission at 40 with requested 39 ms gives expiry 70. Exercise timeout 0, 9, 10, `INT32_MAX` and one above it. | First eligible tick is 70. If expiry is also 70 the guard never runs. Only 10 and `INT32_MAX` admit, with budgets 10 and 2147483640. |
| Two routes, one turn each | A is a TMP117 in SD, desired stable word `0x0620`, THIGH 20 °C. Start ONE_SHOT. Poll A with budgets 1,1,1,1,1. Between A's turns let B on another route perform its own LATEST. | A emits `R04=0000, R01=2620, W01=0620, R01=0620, W01=0E20`, one per turn. Preflight consumed old ready. The SD baseline reads clear. B emits one TEMP read. Each callback reselects its target. A wait turn spends zero. A later budget 255 can issue `R01=AE20, R00=0C80` on A for a fresh 25 °C and captured HIGH. Seven A callbacks, one trigger. |
| Drift after the trigger | In the two-route trace, A's first ready poll instead returns `R01=AE40` on time. Consume A's alert events before taking its result. | The owned MOD=11 matches, but AVG changed. Six A callbacks, one trigger, zero TEMP reads. Return `CONFIG_MISMATCH`, keep the target dirty and cache intact. Both the alert consumer and the retained job record observe HIGH. The job also records consumed DATA_READY. |
| Missing or unsafe evidence | Preflight against desired `0620` returns `0640` or unowned `0E20`. Separately inject guard `C000`, guard `4000`, or safe guard then matching CONFIG with BUSY/ready. | Preflight drift gives two reads, dirty and zero writes. EUN gives one read and `EEPROM_UNSAFE`. Timed BUSY can only recheck the guard after the paced interval. Untimed fresh with matching desired CC stops on BUSY in one or two reads, zero writes and zero TEMP. |
| Cancellation around a write | Stage a new limits pair. Stop on either side of the first SD write, or make that callback return a data NACK after a possible partial write. | Cancellation before dispatch and a proven pre-START refusal preserve the old target. After a possible write the candidate remains desired and dirty, including on NACK. Count the attempted write once, record its status and possible effect. No compensating transfer. |
| Late verification or trigger | Let the matching final CONFIG of initial replay return HIGH at expiry. Separately let an OS trigger succeed at expiry, or cancel the shot on a later wait turn. | Late read gives one tracked success for that callback and retained HIGH. Initialization stays false, target dirty, no new verified generation. Late trigger gives timeout with physical OK. Both shot exits preserve owned-trigger provenance, with zero extra writes. An ambiguous trigger error gives dirty uncertainty instead. |
| Continuous baseline and destructive reads | In CC, final verified apply CONFIG returns ready. Try fresh with no later ready. On another attempt CONFIG returns HIGH and a new ready, then TEMP fails. Take any pending result and try again with a safe guard and ready clear. Separately fail CONFIG after capturing HIGH. | Both ready-clear tries stop after guard and CONFIG with `MEASUREMENT_NOT_READY`, zero TEMP reads and the cache intact. The failed TEMP discards the saved ready and records possible loss. The failed CONFIG can also lose alert history. Captured HIGH survives later zero flags and both failures until explicit event consumption. |
| Work and transport | Park at a future due tick. Poll with budget 255 on a frozen clock. Separately feed only successful BUSY words with advancing time and a long deadline, or make the first guard fail. | Each parked turn returns promptly. The 1,000,001st unchanged unsuccessful wait check gives `WORK_LIMIT`. No timed operation executes a 257th phase dispatch. A timely guard transport failure ends after one callback. |

These traces are design inputs for the shared apply and acquisition
engines, the operation slot, their integration and fault injection.
[Producer and consumer boundaries](prompts/HANDOFFS.md).
