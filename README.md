# TMP11x

A portable C++17 driver for Texas Instruments TMP116, TMP116N, TMP117,
TMP117M, TMP117N and TMP119 temperature sensors. The application owns the
I²C bus, clock and scheduling. The core has no framework dependency,
background tasks or dynamic allocation.

**Version status.** [v1.0.0](https://github.com/janhavelka/TMP11x/tree/v1.0.0)
is the latest tagged release. This README describes `main`, which still
reports `1.0.0` and includes [unreleased changes](CHANGELOG.md#unreleased).
Pin the tag for the released API. Rebuild the library and application
together when moving to `main` because public structures have grown.

## Choose the sensor

Select the exact part from the board's bill of materials. A compatible
device ID and revision cannot identify the part or its accuracy grade.

| Model | Register `0x07` | Addressed reset |
| --- | --- | --- |
| TMP116, TMP116N | EEPROM data | Unsupported |
| TMP117, TMP117M, TMP117N, TMP119 | Temperature offset | Supported |

Use `TMP11x::getCapabilities()` to check a model without bus access.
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
the same target. In either case include `<TMP11x/TMP11x.h>`. The application
supplies its I2C callbacks and clock. [Native consumer and qualification commands](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#source-consumer).

## Read a first temperature

This example assumes a TMP117 at the unshifted address `0x48`. Supply
`i2cWrite`, `i2cWriteRead` and a monotonic millisecond clock in `nowMs`
through `board`. Set `clockResolutionMs` to the clock tick. Keep the
callback contexts alive and serialize access to the sensor. Callbacks
must finish synchronously within their timeout.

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

`begin()` applies and verifies volatile settings. Call it once at startup.
Allow time for a full conversion block and bus transfers in the read budget.
On success, use `sample.celsius`. On failure the previous sample may still
be in the output, so check the returned status before using it.

| Goal | Operation |
| --- | --- |
| Check identity without changing settings | [Bind locally, then read the ID](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#read-the-device-id) |
| Resume after a controller restart with the sensor still powered | [Verify the live profile with `adopt()`](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#initialize-and-read-a-temperature) on `main` |
| Read the stored value without waiting | [`readLatest()`](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#inspect-the-last-sample) reports `freshConversion == false` |
| Require a new conversion | [`tryReadFresh()` or `readFreshBlocking()`](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#read-a-new-conversion) in continuous mode, `readOneShotBlocking()` in verified shutdown |
| Keep other work running | [Start a job, poll with a transfer budget and take the result](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#run-configuration-and-measurement-jobs-across-owner-turns) |

CONFIG and TEMP reads can consume DATA_READY. CONFIG reads can also
acknowledge alert events. Coordinate diagnostics with measurements.
See the [driver examples](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md), [API contracts](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md)
and [troubleshooting guide](https://github.com/janhavelka/TMP11x/blob/main/docs/troubleshooting.md).

Ordinary initialization, recovery and diagnostics never program EEPROM
or send bus-wide commands. On `main`, [commissioning](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
and [segment operations](https://github.com/janhavelka/TMP11x/blob/main/docs/api-contracts.md#stage-59-bus-operations)
require separate callbacks and explicit authorization. Programming a data
word can permanently erase factory traceability. A one-shot CONFIG
contradicts a witnessed reload. Keep the programming record until the
same unit passes a new reload check.

## Examples and verification

- [Runnable native consumer](examples/native_consumer/main.cpp) with a
  simulated bus for all six models. It checks a stored sample, a fresh
  conversion and a HIGH event. See the [measurement helper](examples/native_consumer/read_temperature.h)
  and [host build commands](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#source-consumer).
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

## Release status

Arduino and ESP-IDF campaigns covered read-only and volatile operations
on ESP32-S3 with one confirmed TMP117AIDRVR at `0x4B`. The second unit's
exact part remains unconfirmed. Some timing checks were inconclusive and
a restoration check remains open on the second unit. See the
[fixture results](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md#fixture-evidence) and
[feature coverage](https://github.com/janhavelka/TMP11x/blob/main/docs/feature-coverage.md) for limits on those claims.

The [documentation index](https://github.com/janhavelka/TMP11x/blob/main/docs/README.md) links to the engineering guides,
test evidence, development history and remaining work.

## Sources and licenses

The [reference manifest](https://github.com/janhavelka/TMP11x/blob/main/docs/reference/manifest.json) records the TI PDFs,
revisions and checksums. Repository code and adapted MIT support files use
[LICENSE](LICENSE). Vendor documents and external reference code retain
their own copyrights and terms. Reference artifacts are excluded from
library packages.
