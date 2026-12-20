# TMP11x

A framework-neutral C++17 driver for TI TMP116 / TMP116N,
TMP117 / TMP117M / TMP117N, and TMP119. TMP117 is the primary intended sensor.

Version `1.0.0` is the first release. Its public API is stable.
`<TMP11x/TMP11x.h>` provides portable status, binding, settings, model
capability and observation types and the `TMP11x::TMP11x` device class.
`TMP11x::getCapabilities()` reports features of an explicit BOM selection
without accessing hardware. `<TMP11x/CommandTable.h>` exposes the register
pointers, field masks and per-model access classes.

The device class provides:

- bus-silent binding and explicit family checks;
- verified volatile initialization, settings and recovery;
- latest, fresh and one-shot temperature reads;
- limits and alert events, hardware offset and addressed reset where the
  model supports them;
- read-only EEPROM and register diagnostics;
- passive transport health and cooperative owner-driven jobs.

`<TMP11x/Version.h>` exposes `TMP11x::version()` for the linked library.
See [Release status](#release-status) for what was qualified on hardware.
[Value and binding contracts](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md).

Use `<TMP11x/Temperature.h>` to convert a TEMP or limit word without a
device. For example, `temperature::decodeCounts(0xFFFF)` in namespace
`TMP11x` returns −1 count, or −0.0078125 °C. Use
`temperature::celsiusToFahrenheit(sample.celsius)` to display Fahrenheit.
A stored TEMP value alone cannot establish when the sensor completed a conversion.

Use `<TMP11x/Configuration.h>` to validate a desired profile, encode a CONFIG
word, or interpret one already read. For example, `decodeConfiguration(0xB620)`
in namespace `TMP11x` reports shutdown with HIGH, DATA_READY and EEPROM_BUSY
set. The corresponding steady settings encode as `0x0620`.

## Use the native library

Build and install the C++17 core with CMake. The default configuration builds
the static library with its committed headers.

```sh
cmake -S . -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release
cmake --install build/core --config Release --prefix build/package/prefix
```

Set `CMAKE_PREFIX_PATH` to the installed prefix when configuring your application.

```cmake
find_package(TMP11x CONFIG REQUIRED)
target_link_libraries(my_application PRIVATE TMP11x::TMP11x)
```

For a source dependency, call `add_subdirectory(path/to/TMP11x)` and link
the same target. In either case include `<TMP11x/TMP11x.h>`. The application
supplies its I2C callbacks and clock. [Native consumer and qualification commands](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#source-consumer).

## Read the device ID

The ESP32-S2/S3 Arduino example and native ESP-IDF basic app use protocol
v2. The firmware binds the configured sensor at boot. Send
`identity` for the first ID observation or `read` for stored TEMP. Initialization,
volatile settings, one-shot triggers and addressed reset require explicit commands.
The same console supports retained jobs, finite watch and passive transfer counters.
Reserve I²C0 from boot on Arduino. An existing master or a failed clock check
leaves the console unbound and the transfer history unavailable.
The example checks I²C0 before and after each transfer. A busy controller,
enabled transaction interrupt, asserted bus-clear request or low bus line
blocks further transfers for the rest of that boot.
[Wire protocol and framing examples](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md),
[Board wiring and transport limits](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md) and
[Firmware image identities](https://github.com/janhavelka/TMP11x/blob/main/docs/firmware-cli-handoff.md).

All previously admitted board images use v1. The runner checks
[v2 image capabilities](https://github.com/janhavelka/TMP11x/blob/main/docs/firmware-cli-handoff.md#protocol-2-receipts)
before opening a serial port.
The host fixture defaults to v1. Pass `--protocol 2` to match a new board
build. The v2 `unique-id` command
reads the [current EEPROM shadows](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-observations.md#raw-unique-id-words).
Their contents can change and cannot authenticate a unit.
To start managed operation without writing registers, supply a complete
candidate to [`adopt` or `job start adopt`](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#verify-only-adoption).
Only a live match installs the candidate. Reading CONFIG can consume flags.
With the runner's optional [retained TEMP check](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#retained-temp),
a successful adoption is followed by one ordinary TEMP read and one receive
without a pointer write. Both reads can clear DATA_READY.
On Arduino and native ESP-IDF, the separate S3 [`retained` build](https://github.com/janhavelka/TMP11x/blob/main/docs/firmware-cli-handoff.md#protocol-2-receipts)
enables this receive at `0x4B` and 100 kHz. It requires exclusive access.
In verified shutdown, [`trigger-only`](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#trigger-only-one-shot)
issues one volatile command and preserves the sample cache. Use `config`
or `status` to see whether that read observed READY from the owned shot.
Use `oneshot` when you need the driver to wait and return a sample.
To check stored defaults before initialization, use
[`power-on-image` and `compare-defaults`](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#witnessed-power-on-capture)
after a witnessed reload under uninterrupted ownership.

The ESP32-P4 example runs managed initialization and a one-shot measurement
on the application's selected route. It supports a second TMP117 or an
optional TMP102 on the same controller. Supply the board settings before
running it. [P4 build and wiring](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#esp32-p4-shared-bus-example).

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

For the diagnostic campaign plan, run `python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --address 0x48`. The same runner supports the compiled host fixture and an explicitly authorized serial fixture. [Observation and trial instructions](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#serial-acquisition-and-dry-run)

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
itself a valid raw row. [Diagnostic output contract](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#register-diagnostics).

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
or establish nonvolatile cell contents. [TI sources and traceability policy](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#protected-data-and-traceability).

### Use a volatile scratch word

Prefer storage outside the sensor. **Any mapped word may contain the factory
ID.** A scratch write hides that live word until reload. It consumes no
EEPROM program cycle. Preserve the shipment lot and raw words separately.

For an authorized operation, keep stable power and exclusive ownership of
the target and route. Bind a clock and the optional `i2cScratchWrite` hook.
Example adapters leave [scratch disabled by default](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#optional-bus-frames).
Only the dedicated S3 CLI builds include [`scratch-write`](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#locked-scratch-write).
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
See [image eligibility](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#power-on-image).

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
The [offline budget check](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#programming-budget)
compares a proposed visit with the owner's per-unit history. It can
preview power cycles or separately authorized general-call resets.
It opens no port and reserves no cycles. The [PROGRAM rehearsal](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#programming-rehearsal)
checks both reservations, manual steps and partial results on a new fake
device. Its simulated ledger records each possible write before dispatch
and keeps interrupted visits open. Add `--restore-after-reload` to
verify the simulated power cycle, restore the original words and verify
them again. Include `--restart-before-reload` to exercise a new controller
on the same powered fake. A separate [native test](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#direct-program-test)
checks the owner's stored plan and readback across controller restart.
An interrupted dispatch without a complete result blocks bus access on restart.
The [S3 storage example](https://github.com/janhavelka/TMP11x/blob/main/docs/architecture.md#s3-program-storage)
requires explicit first enrollment and an independent generation on every boot.
It reads the exact BOM and unit label from a read-only assignment and
consumes a separate first-use permission before creating the journal.
The [native owner rehearsal](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#direct-owner-rehearsal)
records each possible advance before sending the request and blocks restart
if the reply is lost. It can replace the controller on a powered fake,
reopen the same partition and verify both programming and restoration.
Only the dedicated [S3 PROGRAM profiles](https://github.com/janhavelka/TMP11x/blob/main/docs/firmware-cli-handoff.md#program-flash-layout)
enable programming after owner admission. An [offline serial test](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#serial-program-boot)
checks the unit's protected history, reserves programming and restoration
cycles and takes the manual job result on a port double. The
[reload test](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#serial-program-reload)
requires a separate power-cycle witness after idle and checks the full
power-on image. The [restoration test](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#serial-program-restoration)
checks a fresh image before starting the second job on the original
stream. Both charges stay open until verified restoration.
The [operator commands](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#program-operator-commands)
separate paired dispatch from verification of a saved pending result.
A [native test](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#native-program-general-call-reload)
checks general-call reload on an isolated fake. The [offline owner test](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#protected-program-reset-rehearsal)
keeps both charges through programming and restoration. Each reset
requires an independent witness and locked readback. The separate
[S3 `program-reset` builds](https://github.com/janhavelka/TMP11x/blob/main/docs/firmware-cli-handoff.md#program-flash-layout)
support this reload on one isolated unit. [Reset dispatch](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#independent-reset-evidence)
requires explicit confirmation and a grant naming the sole participant.
Only power-cycle plans can verify a saved pending result after restart.
Ordinary serial campaigns reject PROGRAM profiles. The inventory has
no admitted PROGRAM image and physical programming remains unqualified.

For cooperative service, pass a `TMP11x::ProgramRequest` to
`startProgram(request, nowMs, timeoutMs, token)`, poll and take the result.
Leave the optional data entries empty to protect the factory ID.
**Programming a data word can permanently erase traceability.**

Save `result.program` evidence even on error. Charge every bit in `issued`.
If all selected words were skipped, there is no session to finish.
After a possible unlock, follow the [commissioning states](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
through a witnessed reload and `verifyProgrammingReload`. A successful
write sequence alone cannot establish the stored values. On later boots,
use `adopt` to verify the expected profile without writing.

## Initialize and read a temperature

For managed measurements, provide a monotonic floor clock in `cfg.nowMs` and
set `cfg.clockResolutionMs` to its tick in whole milliseconds. Select the
desired mode, alert settings and limits in `cfg.settings`. Keep power stable
and hold exclusive ownership of the target throughout initialization and
subsequent use of its startup evidence.

Pass this binding to `sensor.begin(cfg)` and check its status before calling
`sensor.readLatest(sample)`. The [native consumer](examples/native_consumer/read_temperature.h)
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
See [adoption evidence](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#stage-57-adoption-trigger-and-reset-contract).

Initialization and recovery verify CONFIG and both limits. On TMP117/M/N and
TMP119 they also read the live calibration in shutdown and preserve it by default. The final CONFIG
read consumes DATA_READY. A subsequent `readLatest` reports the stored word
with `freshConversion == false`, including immediately after initialization.
[Startup, read effects and recovery](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#startup-apply-and-reset).

After initialization, `readTemperatureOffset(counts)` reads the hardware
calibration on TMP117/M/N and TMP119 in units of 1/128 °C. A complete read
updates `getSettingsSnapshot().offset`. If unmanaged calibration changes between
reads, the call returns the new value and invalidates initialization and
pending readiness. Restore exclusive access and stable power before calling
`recover()`. On TMP116/N the call returns `UNSUPPORTED` without a transfer.

Set `config.settings.managedOffsetCounts` before initialization to own the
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
The [example adapters](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#optional-bus-frames)
leave each optional frame disabled by default.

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
See the [segment admission rules](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#stage-59-bus-operations).

Check `result.status` and `result.attempted()`. Even a NACK or fault can
leave live state invalid on every participant. `result.aggregateAck()` cannot
identify which devices reloaded. Re-establish startup, lock and settings on
each device before using it again.

To rehearse a general call or SMBus alert response without hardware, use
the [native segment fixture](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#segment-rehearsal).
It checks separate action grants and counts bus-wide transfers across two
simulated chips and an alias. The [direct S3 profiles](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#direct-s3-segment-commands)
compile one action each for a single sensor at `0x4B`. The
[serial runner](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#direct-serial-segment)
requires the matching v2 image, a separate exclusive grant and a fresh
identity check. No physical segment campaign is qualified.

## Inspect the last sample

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
[Polling, deadlines and precision](https://github.com/janhavelka/TMP11x/blob/main/docs/device-behavior.md#polling-and-deadlines).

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

### Missed DATA_READY indications

DATA_READY is one flag. It is set when a conversion updates TEMP, and every
CONFIG or TEMP read clears it. TI does not specify a read that coincides with
the set. On one TMP117AIDRVR, the time between observed READY flags sometimes
spanned two or three nominal cycles. The gaps were more frequent with
denser CONFIG polling. A fit to the data suggests a read near the end of a
conversion can hide a READY indication. It estimates windows of 24 µs at
400 kHz and 112 µs at 100 kHz. Conversion count and the internal clear edge
were unobserved. The computed row below assumes uniformly distributed poll phase.

| Polling around the end of a conversion | 400 kHz | 100 kHz |
| --- | --- | --- |
| One CONFIG poll per nominal cycle, as continuous fresh reads do (computed) | about 2 in 100,000 conversions | about 1 in 9,000 |
| A poll every 47 ms (measured: 8 h and 1 h soaks) | 0.04% | 0.25% |
| Back-to-back polls about 3 ms apart (measured) | 0.9% | 3.5% |

- A lost indication delays the next observed readiness by about one cycle.
  `tryReadFresh` returns `MEASUREMENT_NOT_READY` until then, and
  `readFreshBlocking` keeps polling. Allow an extra cycle in its deadline, or
  retry after `MEASUREMENT_NOT_READY` or `OPERATION_TIMEOUT`.
- READY counts cannot establish how many conversions occurred during a gap.
- To keep losses rare, poll sparsely. Avoid back-to-back CONFIG polls across
  the expected end of a conversion. Prefer 400 kHz, whose window is about a
  quarter of the 100 kHz one.
- `readOneShotBlocking` polls only after the maximum conversion time, so its
  polls follow the set.
- With DATA_READY routed to ALERT, a TEMP read after the pin asserts follows
  the set as well. This is an inference; the fixture's ALERT pin was not
  wired.

[Fixture measurement and analysis](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-07-likal-coils-u2-com3/README.md#cause-a-config-read-coinciding-with-the-end-of-conversion).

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
[Timing conditions and examples](https://github.com/janhavelka/TMP11x/blob/main/docs/device-behavior.md#conversion-modes-and-intervals).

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
[Comparator and pin behavior](https://github.com/janhavelka/TMP11x/blob/main/docs/device-behavior.md#comparator-and-pin-evidence).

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
rules](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#stage-59-bus-operations).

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
applied and verified again. [Reset and recovery](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#startup-apply-and-reset).

On the same supported parts, use `resetUnverified()` after binding when
trust is UNKNOWN and there is no unresolved dirty profile. It checks ID,
waits for startup, checks EEPROM lock and BUSY, then reads CONFIG to form
the command. That read can clear flags. Check `getAlertStatus()` for events.
Pass a `TMP11x::ResetEvidence` object to retain the observed words, failed
read pointer, attempted command and acknowledgement. A changed compatible
revision stops the operation before the guard. Confirm the target again.
The v2 host [`reset-unverified` command](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#unverified-addressed-reset)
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
[Owner operations](https://github.com/janhavelka/TMP11x/blob/main/docs/owner-operations.md).

## Build and test

Use the `TMP11x` CMake target via `add_subdirectory`. The standalone
[native consumer](examples/native_consumer/CMakeLists.txt) checks the public
interface and linked version. Its initialization and read path also runs in
the host suite with injected I²C and clock callbacks. See the [testing guide](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md)
for host builds, CTest and version synchronization. For symptoms such as a repeated reading, a busy job or a dirty profile, see [troubleshooting](https://github.com/janhavelka/TMP11x/blob/main/docs/troubleshooting.md).

## Release status

Release 1.0.0 was qualified on one owner-confirmed TMP117AIDRVR at `0x4B`
on an ESP32-S3, with Arduino and native ESP-IDF at 400 and 100 kHz. It
passed the read-only and volatile campaigns, 8 h READY, watch and one-shot
soaks, 20-iteration endurance loops and MCU reboot recovery with the sensor
powered. A second TMP117-compatible unit, exact part unverified, passed the
same campaigns. [Hardware evidence](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-10-likal-coils-u2-com3/README.md)

TMP116/N, TMP117M/N and TMP119 have native fixture tests only. The ALERT pin
level, ESP32-P4 hardware, adapter callback wall time and post-fault
quiescence, and the firmware-timed DATA_READY trace on hardware are not
physically qualified. Retained TEMP reads, segment reset, SMBus alert
response and locked scratch writes have host tests only. Example adapters
gate these four operations independently. A fifth permission, `sessionWrite`,
enables commissioning writes and defaults to off. EEPROM programming has
host tests only. The [direct console tests](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#direct-program-test)
cover owner admission and reload through both example adapters.
The [session recovery API](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#commissioning-job-evidence)
can restore a pending record, check idle and verify a witnessed reload.
These operations never unlock the device or resume writes.

## Development guides

- [Engineering documentation index](https://github.com/janhavelka/TMP11x/blob/main/docs/README.md)
- [Development history](https://github.com/janhavelka/TMP11x/blob/main/docs/development-history.md): finished stages, their evidence and where Git keeps them
- [Agent and execution guide](https://github.com/janhavelka/TMP11x/blob/main/docs/prompts/START_HERE.md) and [current progress](https://github.com/janhavelka/TMP11x/blob/main/docs/prompts/PROGRESS.md) for the remaining stages
- [Complete feature requirements](https://github.com/janhavelka/TMP11x/blob/main/docs/prompts/FULL_COVERAGE.md) and [feature qualification](https://github.com/janhavelka/TMP11x/blob/main/docs/feature-coverage.md)
- [Library comparison](https://github.com/janhavelka/TMP11x/blob/main/docs/library-comparison.md) and [source adoption](https://github.com/janhavelka/TMP11x/blob/main/docs/source-adoption.md)
- [TI reference archive and provenance](https://github.com/janhavelka/TMP11x/blob/main/docs/reference/README.md)

## Supported parts and operations

- Repository/package: `TMP11x`; namespace/class: `TMP11x::TMP11x`;
  main header: `<TMP11x/TMP11x.h>`.
- Explicit BOM model selection for TMP116, TMP116N, TMP117, TMP117M, TMP117N,
  and TMP119. Device revision bits do not prove exact model or accuracy grade.
- TMP114, TMP118, TMP102, TMP112 and other similarly named devices are excluded.
- Portable C++17 core with application-owned I2C callbacks; thin Arduino and
  native ESP-IDF examples for ESP32-S2/S3, plus P4 where tooling permits.
- Ordinary settings writes are volatile. EEPROM diagnostics read live shadows.
  Release 1.0.0 does not program EEPROM. [Commissioning policy](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#commissioning-and-power-on-defaults).
- Explicit destructive-read effects, evidence of fresh conversions, bounded
  owner operations, retained results, and visible failure/recovery state.

## Repository checks

```sh
python scripts/check_promptset.py
python scripts/test_check_promptset.py
python scripts/check_references.py
python scripts/test_check_references.py
git diff --check
```

On Windows, `scripts\pio.cmd --version` uses the existing VS Code-managed
PlatformIO installation.

## Sources and licenses

Original TI PDFs are pinned by revision, URL and SHA-256 in
[the reference manifest](https://github.com/janhavelka/TMP11x/blob/main/docs/reference/manifest.json). Use the original PDF
and its page references when interpreting registers; the promptset's seed
notes are not a replacement. See [SOURCE_MAP](https://github.com/janhavelka/TMP11x/blob/main/docs/prompts/SOURCE_MAP.md) for
sibling repositories and [EVIDENCE](https://github.com/janhavelka/TMP11x/blob/main/docs/prompts/EVIDENCE.md) for source rules.

Repository-authored code and adapted MIT support files use [LICENSE](LICENSE).
Vendor documents and external reference code retain their own copyrights
and terms; the root MIT license does not relicense them. Reference artifacts
must be excluded from library package exports.
