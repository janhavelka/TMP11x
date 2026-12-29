# TMP11x

A portable C++17 driver for Texas Instruments TMP116, TMP116N, TMP117,
TMP117M, TMP117N and TMP119 temperature sensors. The application owns the
I²C bus, clock and scheduling. The core has no framework dependency,
background tasks or dynamic allocation.

**[Latest release · 1.1.0](https://github.com/janhavelka/TMP11x/releases/tag/v1.1.0)**
adds adoption of a running sensor, retained TEMP reads and optional
commissioning and bus operations. When upgrading from 1.0.0, rebuild the
library and application together because public structures have grown.
The [changelog](CHANGELOG.md#unreleased) lists subsequent host runner
fixes separately. The library version alone does not identify those fixes.

## Try it without hardware

The [native example](examples/native_consumer/main.cpp) simulates all six
models, checks stored and fresh temperatures and captures a HIGH event.
Run it from a checkout or extracted source package with CMake 3.16 or later
and a C++17 compiler.

```sh
cmake -S examples/native_consumer -B build/consumer -DCMAKE_BUILD_TYPE=Release
cmake --build build/consumer --config Release
./build/consumer/tmp11x_native_consumer
```

Success prints the linked version. Multi-config generators put the executable
under `build/consumer/Release/`. On Windows use the `.exe` suffix.

## Choose the sensor

Select the exact part from the board's bill of materials. A compatible
device ID and revision cannot identify the part or its accuracy grade.

| Model | Register `0x07` | Addressed reset |
| --- | --- | --- |
| TMP116, TMP116N | EEPROM data | Unsupported |
| TMP117, TMP117M, TMP117N, TMP119 | Temperature offset | Supported |

Use `TMP11x::getCapabilities(model, capabilities)` to check a model without bus access.
TMP114 and TMP118 are outside this family. See the [model guide](https://github.com/janhavelka/TMP11x/blob/main/docs/variants.md)
and [address straps and board requirements](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md).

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
the same target. The source package also includes [PlatformIO metadata](library.json)
and an [ESP-IDF component manifest](idf_component.yml). Board adapters, the
CLI and hardware tests live in the repository. See the [package and consumer checks](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#source-consumer).

## Read a first temperature

For a TMP117 at the unshifted address `0x48`, initialize the bus and supply
[`Config`](include/TMP11x/Config.h) with `i2cWrite`, a repeated-START
`i2cWriteRead` and a monotonic millisecond clock in `nowMs`. Set
`clockResolutionMs` to the tick size. Keep the callback contexts alive,
serialize access and finish each transfer synchronously within its timeout.

```cpp
#include <TMP11x/TMP11x.h>

TMP11x::Status firstReading(TMP11x::TMP11x& sensor, TMP11x::Config board,
                            TMP11x::Sample& sample, std::uint32_t timeoutMs) {
  board.model = TMP11x::Model::TMP117;
  board.i2cAddress = 0x48;
  board.settings.mode = TMP11x::Mode::CONTINUOUS;
  const auto status = sensor.begin(board);
  if (!status.ok()) return status;
  return sensor.readFreshBlocking(sample, timeoutMs);
}
```

`begin(board)` writes and verifies the volatile profile in `board.settings`.
Review the limits, averaging and alert routing before calling it. Call it
once at startup with stable power and exclusive access. It uses
`board.operationTimeoutMs`. The separate read budget must cover conversion,
clock rounding and transfers. Allow another cycle for a missed indication.
Use `sample.celsius` only on success. A failed read preserves the previous
output. For later measurements, reuse the initialized sensor.

| Goal | Operation |
| --- | --- |
| Check identity without changing settings | [`bind()` then `readIdentity()`](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#read-the-device-id) |
| Resume after a controller restart with the sensor still powered | [`bind()` then `adopt()`](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#initialize-and-read-a-temperature) verifies the expected profile without data writes |
| Read the stored value without waiting | [`readLatest()`](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#inspect-the-last-sample) reports `freshConversion == false` |
| Inspect the last successful acquisition without I²C | `getLastSample()` preserves the evidence from that acquisition |
| Require a new conversion | [`tryReadFresh()` or `readFreshBlocking()`](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#read-a-new-conversion) in continuous mode, `readOneShotBlocking()` in verified shutdown |
| Keep other work running | [Start a job, poll with a transfer budget and take the result](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#run-configuration-and-measurement-jobs-across-owner-turns) |

### Schedule fresh reads

CONFIG and TEMP reads can consume DATA_READY. CONFIG reads can also
acknowledge alert events. Coordinate diagnostics with measurements.
Elapsed time alone cannot establish freshness.

After a successful `readLatest()` in verified continuous mode, the
[`readNextFresh()` example](examples/native_consumer/read_temperature.h)
waits one nominal period from [`getConversionTiming()`](include/TMP11x/Timing.h)
before calling `tryReadFresh()`. It waits 5 ms before each retry and
retries only `MEASUREMENT_NOT_READY`. The caller supplies the wait and a
single deadline. The helper reserves time for up to three I²C callbacks
per check and leaves the bus free while waiting.

Blocking reads manage their own waits. For active jobs, use
`getOperationSnapshot().nextPollAtMs` and call `poll()` to advance the job.

See the [driver examples](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md), [API contracts](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md)
and [troubleshooting guide](https://github.com/janhavelka/TMP11x/blob/main/docs/troubleshooting.md).

### Enable optional operations deliberately

Ordinary initialization, recovery and diagnostics never program EEPROM
or send bus-wide commands. Leave optional callbacks unset unless the
application owns the corresponding operation.

| Operation | Callback and safeguards |
| --- | --- |
| Repeat a retained TEMP read | `i2cReceive` with TEMP access. Keep exclusive ownership of the register pointer and invalidate it on route changes. |
| Change one locked EEPROM shadow | `i2cScratchWrite`. Preserve the original value and acknowledge that the scratch value can hide factory traceability until reload. |
| [Program defaults or data](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#commissioning-and-power-on-defaults) | `i2cSessionWrite`. Budget programming cycles and retain the record through verification after an independently witnessed reload on the same unit. Programming a data word can permanently erase factory traceability. |
| [Reset a segment or scan SMBus alert responses](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#stage-59-bus-operations) | `i2cGeneralCall` for reset or `i2cReceive` with alert response access for a scan. Account for all participants and authorize each operation separately. |

Set `Config::receiveScope` to match the frames your callback supports.
For programming verification, a one-shot CONFIG readback contradicts a
witnessed reload. Keep the programming record until a new check succeeds.

## Examples and verification

- [Arduino](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#arduino-observation-example) and
  [native ESP-IDF](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#native-esp-idf-observation-example)
  observation firmware for ESP32-S2/S3
- [Shared-bus example for ESP32-P4](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#esp32-p4-shared-bus-example)

Current S2/S3 console builds use [protocol 2](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md).
Send `Q2 0 1 version *fb403649` followed by LF to request the version.
The host fixture defaults to v1 and accepts `--protocol 2`. The
[accepted hardware inventory](https://github.com/janhavelka/TMP11x/blob/main/docs/accepted-images.json)
keeps v1 history and identifies each v2 application by its exact build
and route classes. Start with the [offline chip recipes](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#offline-chip-recipes).
Physical use requires independent review, CI and specific fixture authority.

## Hardware results

These measurements used earlier firmware builds. On one confirmed
TMP117AIDRVR at `0x4B` on ESP32-S3, Arduino and native
ESP-IDF passed [warm adoption, retained TEMP and volatile trials](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-22-likal-coils-u2-com3/stress.md).
An [Arduino 12-hour watch](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-23-likal-coils-u2-com3/README.md)
completed 432,001 TEMP reads. Multiple reads can return the same conversion.

On the [four timing builds](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-23-likal-coils-u2-com3/timing.md)
at 100 and 400 kHz, all 204 captures met their scheduling limits.
116 met the derived TMP117 timing criterion, 70 resolved only the cycle
cadence and 18 had no feasible fit. All 5 ms diagnostic sweep repetitions
resolved, with some inferred missing READY indications. The tests do not
establish a loss-free polling interval.

The second unit's exact part remains unconfirmed. Its
[restoration hold](https://github.com/janhavelka/TMP11x/blob/main/docs/hil/2026-12-10-likal-coils-com18/README.md#reset-command-defect)
still requires authorized live verification on a boot with zero data writes.
See [fixture limits](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#fixture-evidence)
and [feature coverage](https://github.com/janhavelka/TMP11x/blob/main/docs/feature-coverage.md) for untested hardware and operations.

The [documentation index](https://github.com/janhavelka/TMP11x/blob/main/docs/README.md) links to the engineering guides,
test evidence, development history and remaining work.

## Sources and licenses

The [reference manifest](https://github.com/janhavelka/TMP11x/blob/main/docs/reference/manifest.json) records the TI PDFs,
revisions and checksums. Repository code and adapted MIT support files use
[LICENSE](LICENSE). Vendor documents and external reference code retain
their own copyrights and terms. Reference artifacts are excluded from
library packages.
