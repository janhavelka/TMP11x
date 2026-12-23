# Using the TMP11x driver

Start with the [installation and first sample](../README.md). These examples
use the API on `main`. See the [changelog](../CHANGELOG.md) for availability
in tagged releases.

| Task | Where to start |
| --- | --- |
| Check the part family without changing settings | [Read the device ID](#read-the-device-id) |
| Start measurements or take over a powered device | [Initialize or adopt](#initialize-and-read-a-temperature) |
| Choose between a stored value and a new conversion | [Last sample](#inspect-the-last-sample) · [Fresh and one-shot reads](#read-a-new-conversion) |
| Configure the sensor | [Conversion timing](#set-conversion-timing) · [Limits and ALERT](#set-limits-and-observe-alert) |
| Share time with other work | [Cooperative jobs](#run-configuration-and-measurement-jobs-across-owner-turns) |
| Diagnose a failure | [Trust](#inspect-configuration-trust) · [Transport health](#inspect-transport-health) · [Register dump](#inspect-registers-after-binding) |
| Inspect or change EEPROM shadows | [Traceability](#read-eeprom-traceability-metadata) · [Scratch](#use-a-volatile-scratch-word) · [Startup comparison](#compare-startup-settings-before-initialization) · [Programming](#commission-power-on-defaults-once) |
| Use optional bus transactions | [Retained TEMP](#repeat-a-temp-read-without-sending-the-pointer) · [Alert response](#scan-for-smbus-alert-responders) · [General call](#reset-a-physical-segment) |

## Firmware integration

The [runnable example](../examples/native_consumer/main.cpp) supplies the bus and
clock for each of the six BOM choices. Replace its simulated register words
with your callbacks. The driver never owns the controller or starts a task.

1. Choose `Config::model` from the BOM and set the route, address and callbacks.
   Keep the borrowed state alive until `unbind()`. Use `bind(cfg)` and
   `readIdentity(id)` for observation. Compatible ID bits cannot select a grade.
2. With a stable powered target, use `adopt(cfg.settings, evidence)` to check
   the live profile without writes. To install a profile explicitly, call
   `begin(cfg)`. Check each status before proceeding. To change it later,
   copy the binding, replace its settings with `sensor.desiredSettings()`,
   edit the desired fields and call `configure(candidate)`.
3. In verified continuous mode, `tryReadFresh(sample)` returns
   `MEASUREMENT_NOT_READY` while waiting. The [example](#pace-a-continuous-read)
   waits one nominal period, then retries every 5 ms within a 2.5 s
   budget. On success check `sample.freshConversion`, `sample.configTrust`
   and `sample.timestampValid` before using the value or its time.
   The example checks a stored −1 °C followed by a fresh 25 °C above a
   24 °C limit. `takeAlertEvents(events)` recovers the HIGH event consumed
   by the CONFIG read. Treat `possibleLoss` as a gap in history.
4. After a fault, check [write and read effects](owner-operations.md#firmware-owner-decisions).
   The application can leave the bus idle. Cancel any active job and collect
   its result before detaching. `unbind()` releases the callbacks without
   changing the device's operating mode.

See the [external clients](testing.md#protected-consumers) for adoption,
shared routes, bounded polling and protected command refusals.

## Read the device ID

Supply the board's synchronous write and combined write/read callbacks and
the address for the selected route. This example assumes a TMP117 at `0x48`.

```cpp
#include <TMP11x/TMP11x.h>

TMP11x::Status identifyTmp117(TMP11x::TMP11x& sensor, TMP11x::I2cWriteFn write,
                              TMP11x::I2cWriteReadFn writeRead, void* route,
                              TMP11x::IdentityInfo& id) {
  TMP11x::Config cfg{};
  cfg.model = TMP11x::Model::TMP117;
  cfg.i2cAddress = 0x48;
  cfg.i2cWrite = write;
  cfg.i2cWriteRead = writeRead;
  cfg.i2cUser = route;
  const auto bound = sensor.bind(cfg);
  if (!bound.ok()) return bound;
  return sensor.readIdentity(id);
}
```

`bind` copies the configuration locally. The owner keeps the borrowed route
and bus alive and serializes access. `readIdentity` needs no clock and makes
one combined read of register `0x0F`. On `IDENTITY_MISMATCH`, inspect
`id.raw` for the complete word. A transfer error preserves the caller's
previous output. Use `probe()` for the same family check when only the status
is needed. `end()` clears observations and retains the binding for another
read. `unbind()` also releases the binding. Both use zero bus callbacks.

## Initialize and read a temperature

For managed measurements, provide a monotonic floor clock in `cfg.nowMs` and
set `cfg.clockResolutionMs` to its tick in whole milliseconds. Select the
desired mode, alert settings and limits in `cfg.settings`. Keep power stable
and hold exclusive ownership of the target throughout initialization and
subsequent use of its startup evidence.

Pass this binding to `sensor.begin(cfg)` and check its status before calling
`sensor.readLatest(sample)`. The [native consumer](../examples/native_consumer/read_temperature.h)
shows both calls and propagates failures to the application.

`begin(cfg)` checks the candidate before replacing the binding. On an
existing binding, `begin()` and `recover()` replay its retained settings.
Each call checks the ID and EEPROM lock/busy state, enters shutdown, verifies
the limit words and reads back the desired CONFIG. Separate writes can
transiently change the ALERT pin. A failed write can leave the target dirty
and partially applied. Use the returned status to decide when to recover.
An observed EEPROM unlock requires external correction.

For a sensor that stayed powered through an MCU restart, call `bind(cfg)`
and then `sensor.adopt(cfg.settings, evidence)` with a `TMP11x::AdoptionEvidence`
object. This checks the live profile without writing data or interrupting
conversion. CONFIG reads can clear flags. Only a complete, timely match enables
managed measurements. A mismatch leaves the previous target intact. A match
alone says nothing about stored defaults. Use `recover()` to repair a dirty
profile after restoring stable power and exclusive access.
See [adoption evidence](api-contracts.md#stage-57-adoption-trigger-and-reset-contract).

Initialization and recovery verify CONFIG and both limits. On TMP117/M/N and
TMP119 they also read the live calibration in shutdown and preserve it by default. The final CONFIG
read consumes DATA_READY. A subsequent `readLatest` reports the stored word
with `freshConversion == false`, including immediately after initialization.
[Startup, read effects and recovery](api-contracts.md#startup-apply-and-reset).

After initialization, `readTemperatureOffset(counts)` reads the hardware
calibration on TMP117/M/N and TMP119 in units of 1/128 °C. A complete read
updates `getSettingsSnapshot().offset`. If unmanaged calibration changes between
reads, the call returns the new value and invalidates initialization and
pending readiness. Restore exclusive access and stable power before calling
`recover()`. On TMP116/N the call returns `UNSUPPORTED` without a transfer.

Set `cfg.settings.managedOffsetCounts` before initialization to own the
volatile calibration, or call `setTemperatureOffset(celsius)` on a verified
device. The setter rounds to the nearest 1/128 °C, with ties away from zero.
An explicit zero clears the live offset and makes zero the recovery target.
Guarded replay writes and checks the selected value in shutdown. If readback
differs, the snapshot retains the observed word and marks the profile dirty.
The write leaves EEPROM intact. Accuracy qualification requires an independent
temperature reference.

To change several settings together, copy the original binding, take the
current target from `desiredSettings()`, and submit the new profile in one
guarded operation. For example, this releases offset ownership on a TMP117
and preserves its live calibration, including on later recovery.

```cpp
auto candidate = cfg;
candidate.settings = sensor.desiredSettings();
candidate.settings.limits = {-640, 3200};  // −5 °C and 25 °C
candidate.settings.managedOffsetCounts.reset();
const auto applied = sensor.configure(candidate);
if (!applied.ok()) return applied;
```

## Inspect the last sample

`readLatest(sample)` reads TEMP over I²C. It can clear DATA_READY and
reports `freshConversion == false`. To inspect the cache instead,
`getLastSample(sample)` copies the last successful acquisition without any
callbacks. `getLastSampleAgeMs(age)` measures elapsed time since the host
finished the TEMP read. On success it uses the bound clock once. Failure
preserves `age`. A sample read at tick `0xFFFFFFFE` has age 3 ms at tick 1.
The owner must rebind when the clock restarts and query while the unwrapped
millisecond readings differ by less than 2³².

Health ticks wrap on the same schedule. If the owner keeps 64-bit time,
extend each new valid sample or health timestamp while its age is known to
be less than one wrap. Read `now64` in the same floor-clock epoch. Compute
`age = uint32_t(now64 - tick32)` and store `now64 - age` alongside the
sample or event. Keep that stamp when reusing the cached value.

After reconfiguration, drift, invalidation or reset, the cached sample keeps
its original acquisition kind, generation, trust and offset. Each accepted
bind, `end()` or `unbind()` clears the cache and restarts generation numbering.
An empty cache returns `MEASUREMENT_NOT_READY` and leaves the output untouched.

To attribute a cached conversion to the current profile, first require a
successful `getLastSample(sample)` on the same instance. Check
`sample.freshConversion`, verified trust both at acquisition and now,
current initialization, and equality between `sample.profileGeneration` and
`getSettingsSnapshot().verifiedGeneration`. The comparison assumes fewer
than 2³² successful profile replays and adoptions combined since acquisition.
If the application saves its own copies, it must also track which instance
and binding history produced each one.

On a confirmed fresh conversion, `sample.offset` records the calibration in
effect and whether the driver manages it. TMP116/N reports `UNAVAILABLE`.
On offset-capable parts, `readLatest` reports `UNKNOWN` because a stored
TEMP word can predate the current calibration. Use `sample.celsius` directly.
The sensor has already applied its offset and saturated the result at the
register limits.

## Read a new conversion

In verified continuous mode, `tryReadFresh(sample)` checks once and returns
`MEASUREMENT_NOT_READY` if a full new block is unavailable. Two successive
blocks may have the same temperature. `readFreshBlocking(sample, timeoutMs)`
first checks CONFIG after the upper active estimate plus 10 ms and clock
rounding from a known continuous-mode write. After adoption or a previous
poll it waits the configured block period. Only observed READY qualifies
the result. In alert mode, reading
CONFIG acknowledges HIGH and LOW and can deassert a comparator-routed ALERT
pin. In therm mode, HIGH retains its level across the read.

In verified shutdown, `readOneShotBlocking(sample, timeoutMs)` establishes
a shutdown boundary, triggers one block and waits for new DATA_READY. On a
TMP117 averaging eight conversions, allow 150 ms for the conversion window,
plus time for setup, clock quantization and bus transfers. Both blocking calls
use one whole-operation deadline. Each successful fresh read records the
verified settings generation. Failed reads preserve the previous sample.
[Polling, deadlines and precision](device-behavior.md#polling-and-deadlines).

To issue a shot without waiting, call `sensor.triggerOneShot(result)` with a
`TMP11x::TriggerResult` in verified shutdown. The call checks EEPROM_UL and
writes one trigger when safe. It leaves the cached sample unchanged.
`result.acknowledged` records physical issuance, even on a late return.
Check the returned status before proceeding.

Under exclusive ownership, use `readConfiguration(observation)` to check
`observation.triggerReady`. This requires a clear shutdown boundary before
issuance and a later matching CONFIG read with DATA_READY set. A shared
ALERT level alone cannot identify a completed shot. After a warm restart,
shutdown readback alone cannot rule out a previous shot. If one might
still be running, use the managed one-shot path above.

### Pace a continuous read

The [native caller](../examples/native_consumer/read_temperature.h)
uses `readNextFresh` after a TEMP read has acknowledged READY. With a
verified continuous profile and exclusive access, it asks
`getConversionTiming` for the current cycle and averaging period.
It rounds `nominalPeriodUs` up to milliseconds before the first
`tryReadFresh`. With the default profile that wait is 1,000 ms.

- Wait **5 ms after each `MEASUREMENT_NOT_READY`**. Release the bus while
  waiting. A slow callback or scheduler adds to the observed interval.
  Stop on success or any other status. No settings are replayed.
- Use one deadline for all attempts. The example allows 2,500 ms and
  reserves three `i2cTimeoutMs` grants for each try (EEPROM_UL, CONFIG
  and TEMP). Select a budget that fits your period, clock and transport.
  A 4 s or slower profile needs more time. The owner supplies a bounded
  wait in the same clock domain. The [simulation](../examples/native_consumer/main.cpp)
  advances that clock and injects a conversion after the first check.
- Only a timely success replaces the example's output. A late transfer
  can still consume flags and update the driver's cache. For a driver
  deadline that limits each callback to the remaining time, use
  `readFreshBlocking` or a [cooperative read](#run-configuration-and-measurement-jobs-across-owner-turns).
  Those paths keep their own pacing. Honor `nextPollAtMs` on an active
  job and collect its result before using synchronous calls.

### Missed DATA_READY indications

DATA_READY is a single flag. CONFIG and TEMP reads acknowledge it.
One observed READY can follow several conversions. A read close to a
conversion boundary may miss an indication. TI leaves coincident
read and set behavior unspecified.

On [one TMP117 on COM3](hil/2026-12-23-likal-coils-u2-com3/timing.md),
5 ms CONFIG polling gave usable timing in all 24 fast repetitions
(CONV 0, AVG 1) and all 12 one-second repetitions (CONV 4, AVG 8).
Both Arduino and ESP-IDF were tested at 100 and 400 kHz. Even at 5 ms,
some fits imply missed indications. Of 204 traces at all selected
intervals, 18 had no feasible timing fit. The 5 ms choice is an
application example. It cannot guarantee a conversion count.

The [earlier soaks](hil/2026-12-07-likal-coils-u2-com3/README.md)
waited before polling and also read TEMP. Their estimated loss windows
depend on assumptions about phase. The later CONFIG traces cannot
identify a physical loss window. Budget extra time if a missed indication
is tolerable. For a cooperative owner, service the next due step without
adding diagnostic CONFIG reads. The DATA_READY pin route requires wiring
ALERT and checking polarity. That pin was unwired on COM3.

## Set conversion timing

After successful initialization, use `setMode`, `setCycle` and `setAveraging`
to change one selector. Each call verifies the full profile under the bound
operation deadline. For example, `sensor.setAveraging(TMP11x::Averaging::SAMPLES_8)`
retains the requested cycle and mode. Check the returned status. If a write
was attempted and verification failed, inspect the snapshot and call `recover()`
under stable power and exclusive ownership.

Use `<TMP11x/Timing.h>` to estimate timing before accessing a sensor. On
TMP117, cycle code 4 with eight conversions gives one result per second
nominally, 875 ms nominal standby and 124 ms estimated typical active time.
The helper reports durations in microseconds and continuous update rate in Hz.
[Timing conditions and examples](device-behavior.md#conversion-modes-and-intervals).

## Set limits and observe ALERT

After initialization, `sensor.setLimits({-1344, -832})` sets TLOW to −10.5 °C
and THIGH to −6.5 °C. Each count is 1/128 °C. Use `setAlert(mode, polarity,
pinFunction)` to select the comparator and pin routing. Both setters enter
guarded shutdown and verify the separate register writes before resuming the
desired mode. Conversions can be interrupted and the pin can change between
writes. On a partial change, inspect the desired profile and call `recover()`
under stable power and exclusive access.
`readLimits(pair)` returns both observed counts. If the second transfer fails,
the settings snapshot still contains the completed TLOW observation.

The library permits TLOW > THIGH in alert mode, including during adoption.
Therm mode requires TLOW ≤ THIGH because TI leaves hysteresis with crossed
limits unspecified. To switch from crossed alert limits to therm, pass an
ordered pair and the new mode together to `configure()`. The driver verifies
both limits before enabling therm. In the reverse direction it verifies
alert mode in shutdown before writing crossed limits.

In alert mode, a CONFIG read acknowledges latched HIGH and LOW, even after
temperature has returned inside the window. `getAlertStatus()` inspects the
captured events. `takeAlertEvents(out)` delivers and clears the pending bits
and loss indication in memory. Repeated excursions of the same kind coalesce.
In therm mode, HIGH sets above THIGH and clears below TLOW at a completed
comparison. Equality retains its previous level. LOW stays zero. A CONFIG
read leaves therm HIGH intact. Both CONFIG and TEMP reads acknowledge
DATA_READY. TEMP leaves the comparator flags intact.

`readAlertPinLevel(high)` samples the board's optional GPIO hook in owner
context. Under threshold routing the pin signals the comparator. Under
DATA_READY routing it signals a completed conversion. Active-low assertion
sinks the open-drain line and active-high assertion releases it to the pullup.
[Comparator and pin behavior](device-behavior.md#comparator-and-pin-evidence).

## Run configuration and measurement jobs across owner turns

`startInitialize` and `startRecover` replay the bound profile.
`startConfigure` copies validated settings for an initialized, verified device
with the same binding. A successful start returns `IN_PROGRESS` and a token
without bus traffic. On each owner turn, call `poll(nowMs, maxTransfers)` and
return to other work while it reports `IN_PROGRESS`. The bound clock measures
the deadline. A parked startup or EEPROM wait can spend zero transfers.

An adapter that can prove the sensor write never started may return
`I2C_NOT_STARTED`. This costs one callback and leaves transport health
unchanged. A separate mux selection may have occurred. Compare the job's
`callbackCount` and `targetAttemptCount()` and check `writeRefusal` even
on timeout. A refused first write preserves the old settings and trust.

The first possible settings write makes the new profile desired. Cancellation
after that point retains the target for explicit recovery. Take the terminal
result with the matching token before starting another operation. While the
slot is occupied, `getOperationSnapshot()` inspects it without calling the bus or
clock.

Check `operationActive()` before scheduling service. For an active job,
an empty `nextPollAtMs` in the snapshot means poll now. Otherwise the value
is the earliest useful tick in the bound clock, including zero at wrap.
The hint reflects the last service. Only a poll advances the job or
observes expiry. A free slot and a job awaiting `takeResult` both have an
empty hint. Use `resultPending()` to distinguish them.

`startAdopt(candidate, nowMs, timeoutMs, token)` copies the expected
settings for a bound, uninitialized sensor with UNKNOWN trust. Polling
compares the live registers without data writes. Only timely success
installs the candidate. After `takeResult`, inspect `result.adoption` for
completed reads and flag evidence even on cancellation or timeout.

`startRead(kind, nowMs, timeoutMs, token)` uses the same polling loop. Choose
`LATEST` for one stored TEMP word, including when an initialized device has
dirty settings. Choose `CONTINUOUS_FRESH` for the next eligible result from
a verified continuous profile, or `ONE_SHOT` for one guarded conversion in
verified shutdown. Other sensors can use the bus between polling turns.
After a matching `takeResult`, inspect `result.status` before using
`result.sample`. A TEMP read that reaches the deadline is still visible in
`result.lastRead` and leaves the previous cached sample intact.
[Owner operations](owner-operations.md).

## Inspect configuration trust

After initialization, `readConfiguration(out)` reads CONFIG once and returns
the observed fields. `out.raw & out.readClearMask` gives the asserted flags
acknowledged by that read.
A complete read returns success even when a changed stable field latches
`DIRTY`. To check the entire owned profile, call `verifyConfiguration()`.
It reads CONFIG, TLOW and THIGH in order, then OFFSET on capable models.
Drift returns `CONFIG_MISMATCH`. A transfer error stops the scan.

`getSettingsSnapshot()` uses no bus or clock callbacks. It shows the desired
profile, the last complete observation of each register, and the generation
and time of the last full verification. It also exposes a detected EEPROM
unlock (`eepromUnsafe`), retained startup proof (`startupReady`) and
unconsumed READY evidence (`readyPending`). After a failed scan, `verificationReads`
identifies the registers read before the failure. While dirty, a latest
temperature read carries that trust in its sample. Call `recover()` to
replay and verify the retained target.

The owner must report a power interruption, external reset or loss of exclusive
access with `invalidateDeviceState()`. Cached words cannot detect every such
change. This call costs zero callbacks. Restore stable power and exclusive
access before calling `recover()`. Recovery checks identity, waits from the
new compatible read, and checks EEPROM lock and busy before its first write.

On an initialized TMP117, TMP117M, TMP117N or TMP119, call `reset()` to
issue one command to the bound address. It waits for the 2 ms reset interval,
checks identity, waits the separate 3 ms startup interval, then checks the
EEPROM guard and reads CONFIG, both limits and OFFSET. TMP116/N returns
`UNSUPPORTED` before I²C. After a command attempt, inspect the returned
status and `getSettingsSnapshot()`. Even a matching readback leaves the
device uninitialized. Call `recover()` when you want the desired settings
applied and verified again. [Reset and recovery](api-contracts.md#startup-apply-and-reset).

On the same supported parts, use `resetUnverified()` after binding when
trust is UNKNOWN and there is no unresolved dirty profile. It checks ID,
waits for startup, checks EEPROM lock and BUSY, then reads CONFIG to form
the command. That read can clear flags. Check `getAlertStatus()` for events.
Pass a `TMP11x::ResetEvidence` object to retain the observed words, failed
read pointer, attempted command and acknowledgement. A changed compatible
revision stops the operation before the guard. Confirm the target again.
The v2 host [`reset-unverified` command](cli-protocol.md#unverified-addressed-reset)
uses this overload. Both serial reset paths require `observe`, `volatile`,
`addressed-reset` and exclusive access.
Success means the command was acknowledged. Trust stays UNKNOWN. The next
`adopt()` or `recover()` honors the reset interval, even after an uncertain
write. Use adoption to check the live profile without writing.

## Inspect transport health

`healthSnapshot()` copies the instance's tracked I2C history without calling
the bus or the clock. To report the most recent tracked fault, including one
followed by a successful transfer, inspect its saved status.

```cpp
#include <cstdio>
#include <TMP11x/TMP11x.h>

void printLastTransportFault(const TMP11x::TMP11x& sensor) {
  const auto health = sensor.healthSnapshot();
  if (health.totalFailures != 0) {
    std::puts(TMP11x::errorName(health.lastError.code));
  }
}
```

An accepted bind, `end()` or `unbind()` starts a new history at `UNINIT`.
Each tracked target attempt counts once, even during initialization. A success
sets `READY` and clears the failure streak. Failures set `DEGRADED` until
the streak reaches `Config::offlineThreshold` (default 5), then `OFFLINE`.
The owner can still issue an authorized transfer and controls any backoff.
The totals and streak saturate. Check `lastSuccessMsValid` or
`lastErrorMsValid` before using the corresponding completion time. Zero is a
valid clock tick.

`probe()` and `readIdentity()` return their own status and leave tracked
transport history intact. A diagnostic-only session therefore stays at
`UNINIT`. The memory-only `isOnline()` requires initialization and a
`READY` or `DEGRADED` state. Configuration trust and conversion freshness
require their own evidence.

## Inspect registers after binding

Use `readRegister(pointer, observation)` for one mapped word or
`readRegisterSnapshot(dump)` for the whole map. The dump checks the ID on
every call and stops immediately if the transfer fails or the family differs.
It reads up to ten words separately at the bound address. Both operations
work without a clock or initialization and leave tracked bus health alone.

An application can render a clockless, freshly bound TMP117 dump as follows.
The rows are in callback order. TEMP acknowledges DATA_READY, so the zero
ready bit in the subsequent CONFIG row cannot establish its earlier value.

```text
model=TMP117 address=0x48 id=0x2117 family=compatible revision=2 status=OK
startup=unknown profile=UNKNOWN sample_freshness=unknown time_ms=unavailable
ptr   register   raw     decoded                                 read clears
0x0F  DEVICE_ID  0x2117  DID=0x117 REV=2                         -
0x00  TEMP       0xFF80  -128 counts (-1 °C)                     DATA_READY
0x01  CONFIG     0x8220  ALERT HIGH=1 LOW=0 READY=0 BUSY=0       HIGH,LOW,DATA_READY
0x02  THIGH      0x0C80  +3200 counts (+25 °C)                   -
0x03  TLOW       0xFD80  -640 counts (-5 °C)                     -
0x04  EEPROM_UL  0x0000  EUN=0 BUSY=0                            -
0x05  EEPROM1    0xCAFE  raw shadow                              -
0x06  EEPROM2    0x0000  raw shadow                              -
0x07  OFFSET     0x0040  +64 counts (+0.5 °C)                    -
0x08  EEPROM3    0x1234  raw shadow                              -
```

On TMP116/N the ID must be `0x1116`, revision is unavailable, and `0x07`
and `0x08` are EEPROM3 and EEPROM4. A shadow's raw word has no temperature
units or guaranteed factory provenance. On any model, CONFIG in THERM mode
acknowledges DATA_READY alone. HIGH is the therm level and LOW reads zero.
In this example `0x8220` also encodes continuous MOD=00, CONV=4, AVG=1
(eight conversions), active-low threshold routing and clear bits 1:0.

On an admitted failure, display the returned status and only the first
`dump.wordCount` rows. For example, a short CONFIG read in the scan above
would leave DEVICE_ID and TEMP available. Report `failedPointer=0x01`,
`status=I2C_SHORT_TRANSFER`, CONFIG and later words unavailable, and
possible loss of HIGH, LOW and DATA_READY. A complete incompatible ID is
itself a valid raw row. [Diagnostic output contract](api-contracts.md#register-diagnostics).

## Interpret raw words

Use `<TMP11x/Temperature.h>` to convert a TEMP or limit word without a
device. For example, `temperature::decodeCounts(0xFFFF)` in namespace
`TMP11x` returns −1 count, or −0.0078125 °C. Use
`temperature::celsiusToFahrenheit(sample.celsius)` to display Fahrenheit.
A stored TEMP value alone cannot establish when the sensor completed a conversion.

Use `<TMP11x/Configuration.h>` to validate a desired profile, encode a CONFIG
word, or interpret one already read. For example, `decodeConfiguration(0xB620)`
in namespace `TMP11x` reports shutdown with HIGH, DATA_READY and EEPROM_BUSY
set. The corresponding steady settings encode as `0x0620`.

## Read EEPROM traceability metadata

Bind the sensor on its known route and call `readEepromSnapshot(snapshot)`.
This works before initialization and with no clock. The driver checks DEVICE_ID,
reads EEPROM_UL once, then reads each data shadow in a separate combined
transfer. No data writes, resets, CONFIG reads or TEMP reads occur.

| BOM model | One-based shadow indices, in read order |
| --- | --- |
| TMP116, TMP116N | 1 → `0x05`, 2 → `0x06`, 3 → `0x07`, 4 → `0x08` |
| TMP117, TMP117M, TMP117N, TMP119 | 1 → `0x05`, 2 → `0x06`, 3 → `0x08` |

Check the returned status. `NOT_BOUND` leaves the previous snapshot intact.
Once a scan starts, the first `snapshot.wordCount` entries of `snapshot.words`
hold the completed shadow reads. Each entry records its pointer, raw 16-bit
word (high byte first on the wire) and optional completion time. If the scan
stops early, `failedPointer` identifies the first failed read or ID check. A complete incompatible ID
remains in `snapshot.identity`. An absent `snapshot.lock` means lock and BUSY
are unknown. A present lock describes only that read. An observed unlock
blocks guarded operations until the owner corrects the device and calls
`invalidateDeviceState()`.

For one word, `readEepromWord(index, out)` uses the BOM selection even before
an ID read. An unbound device, out-of-range index or cached identity mismatch
returns an error before I²C. An admitted read takes one transfer.
All failures preserve `out`. Keep the shipment-label lot code with
the model, address, route and ordered readings. Every shadow value, including
zero, is valid. An external writer can change a shadow even with EEPROM
locked, so the non-atomic snapshot alone cannot authenticate a factory ID
or establish nonvolatile cell contents. [TI sources and traceability policy](eeprom-and-reset-policy.md#protected-data-and-traceability).

### Use a volatile scratch word

Prefer storage outside the sensor. **Any mapped word may contain the factory
ID.** A scratch write hides that live word until reload. It consumes no
EEPROM program cycle. Preserve the shipment lot and raw words separately.

For an authorized operation, keep stable power and exclusive ownership of
the target and route. Bind a clock and the optional `i2cScratchWrite` hook.
Example adapters leave [scratch disabled by default](board-integration.md#optional-bus-frames).
Only the dedicated S3 CLI builds include [`scratch-write`](cli-protocol.md#locked-scratch-write).
The serial runner requires explicit traceability-loss consent, an exact
unit, word and value in the grant, exclusive access and a saved preimage.

Call `writeEepromScratch(index, value, TMP11x::TraceabilityLoss::ACKNOWLEDGE, result)`
with the same one-based index as `readEepromWord`. The driver checks ID
and startup, saves all live data words in `TMP11x::ScratchResult::original`,
then checks for locked, idle EEPROM before a single write. Keep the result
even on failure. If a shadow differs from a qualified power-on image,
the driver stops before writing. Check the target and route before continuing.
If `result.attempted()` is true, the live word may have
changed. Read it explicitly before deciding what to do next.

### Compare startup settings before initialization

After witnessing a power cycle or documented general-call reload on the
selected unit, keep exclusive ownership and stable power. Bind with a clock
before any data write. If the binding survived the power loss, call
`invalidateDeviceState()` first. A controller restart or a broadcast ACK
alone cannot establish that the sensor reloaded.

```cpp
TMP11x::RegisterSnapshot image;
auto status = sensor.readPowerOnImage(TMP11x::ReloadEvidence::SAME_TARGET_UNCHANGED, image);
if (status.ok()) {
  const auto high = static_cast<std::uint8_t>(TMP11x::SettingsField::HIGH_LIMIT);
  std::uint8_t matches = 0;
  status = sensor.comparePowerOnDefaults(cfg.settings, high, matches);
  // Only status.ok() && matches == high establishes the requested THIGH match.
}
```

Capture uses nine addressed reads and can acknowledge CONFIG flags. It leaves
the driver uninitialized. Comparison uses the driver's private image with no
bus traffic. Report any interruption of ownership with `invalidateDeviceState()`.
See [image eligibility](api-contracts.md#power-on-image).

### Commission power-on defaults once

Keep programming out of the boot path. For a separately authorized visit,
reserve each program and restoration cycle, hold exclusive access and stable
power, and bind a clock and the optional `i2cSessionWrite` callback.
Use `programPowerOnDefaults(settings, fields, result)` with a
`TMP11x::SettingsField` mask and a `TMP11x::OperationResult`. Select CONFIG
only for shutdown startup. A qualified image lets the driver skip matches.
When changing CONFIG or limits, the driver checks the resulting THERM
limits against that image. Without it, verify omitted stored values yourself
and budget a write for every selected word.

Use the [offline budget check](testing.md#programming-budget) and
[programming rehearsal](testing.md#programming-rehearsal) before considering
a physical operation. The [operator procedure](testing.md#program-operator-commands)
requires a dedicated S3 image, an enrolled unit and explicit authorization.
The [reviewed v2 applications](firmware-cli-handoff.md#reviewed-v2-applications)
include PROGRAM and PROGRAM_RESET. A linked image grants no permission
to program a device. Physical programming remains unqualified.

For cooperative service, pass a `TMP11x::ProgramRequest` to
`startProgram(request, nowMs, timeoutMs, token)`, poll and take the result.
Leave the optional data entries empty to protect the factory ID.
**Programming a data word can permanently erase traceability.**

Save `result.program` evidence even on error. Charge every bit in `issued`.
If all selected words were skipped, there is no session to finish.
After a possible unlock, follow the [commissioning states](eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
through a witnessed reload and `verifyProgrammingReload`. A successful
write sequence alone cannot establish the stored values. On later boots,
use `adopt` to verify the expected profile without writing.

## Repeat a TEMP read without sending the pointer

For a direct route under continuous ownership, set `cfg.i2cReceive` before
binding. This optional callback receives two bytes MSB first, reports the
received count even on error and uses the same context and timeout as the
combined read. After initialization, select TEMP with a normal acquisition.

```cpp
TMP11x::Sample sample;
auto status = sensor.readLatest(sample);
if (status.ok()) status = sensor.readRetainedTemperature(sample);
```

The second call reads the device again. It acknowledges DATA_READY and
returns a latest sample with `freshConversion == false`. It never retries.
A missing hook returns `UNSUPPORTED`. After a diagnostic, another register
access, a write or a failed receive, select TEMP again with `readLatest`.
If the pointer is unknown, the retained call returns `MEASUREMENT_NOT_READY`
without bus traffic.

On a routed bus call `invalidateRetainedPointer()` on every affected instance
when the route changes, even if you switch back. For possible power loss or
foreign access, use `invalidateDeviceState()` and re-establish initialization.
The [example adapters](board-integration.md#optional-bus-frames)
leave each optional frame disabled by default.

## Scan for SMBus alert responders

Use `scanAlertResponses` only with authorization and exclusive ownership of
the current segment. Supply a `Config` with `i2cReceive`, the bus context,
clock and timeouts. List the bound instances on that route, including aliases.
Their operation slots must be free. Each callback reads one byte at seven-bit
address `0x0C`. A winning sensor can release its ALERT pin.

```cpp
TMP11x::TMP11x* participants[] = {&sensor};
TMP11x::AlertResponse replies[5]{};
const auto scan = TMP11x::scanAlertResponses(cfg, participants, 1, replies, 5);
```

Inspect `replies[0]` through `replies[scan.responseCount - 1]` when the count
is positive, even on failure. Each entry keeps the raw byte, decoded address
and direction, list match, transfer success and possible pin effect. The
array capacity limits the number of receives. Allow one extra slot for the
terminating receive. Only an identified address NACK with zero bytes ends
the scan normally. A repeated address, full buffer, deadline or ambiguous
failure leaves the scan incomplete. Check `scan.stop` to distinguish them.

`getAlertStatus().lastResponse` holds the latest matching reply until
`takeAlertEvents`. The direction bit cannot establish which CONFIG flags
remain set. For deterministic per-sensor evidence use `readConfiguration`
and account for the flags it acknowledges. See the [response and routing
rules](api-contracts.md#stage-59-bus-operations).

## Reset a physical segment

`TMP11x::generalCallReset(transport, participants, count)` can reset **every
responding device** on the current route. Use it only with exclusive ownership
and authorization for the whole segment. Supply a `Config` with the optional
`i2cGeneralCall` write hook, bus context, clock and timeouts. Pass an array of
bound device pointers including every alias. The library cannot detect an
omitted device or another general-call responder.

Resolve occupied slots and programming hazards first. After observing EUN or BUSY,
exclude other writers and call `TMP11x::verifyGeneralCallIdle(aliases, count)`
for the affected physical target. Repeat that check after losing ownership,
even if the previous check found the device locked.
See the [segment admission rules](api-contracts.md#stage-59-bus-operations).

Check `result.status` and `result.attempted()`. Even a NACK or fault can
leave live state invalid on every participant. `result.aggregateAck()` cannot
identify which devices reloaded. Re-establish startup, lock and settings on
each device before using it again.

To rehearse a general call or SMBus alert response without hardware, use
the [native segment fixture](testing.md#segment-rehearsal).
It checks separate action grants and counts bus-wide transfers across two
simulated chips and an alias. The [direct S3 profiles](cli-protocol.md#direct-s3-segment-commands)
compile one action each for a single sensor at `0x4B`. The
[serial runner](testing.md#direct-serial-segment)
requires the matching v2 image, a separate exclusive grant and a fresh
identity check. No physical segment campaign is qualified.
