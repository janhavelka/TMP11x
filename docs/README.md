# TMP11x documentation

[Install the library and read a temperature](../README.md) · [C++ examples](usage.md) · [1.1.0 release notes](../CHANGELOG.md#110) · [Release checklist](release-checklist.md)

## Integrate the driver

| Task | Guide |
| --- | --- |
| Select the fitted part, wire the board and check accuracy conditions | [Models and grades](variants.md) · [Board integration](board-integration.md) |
| Supply the I²C callbacks and clock, initialize or adopt a profile | [API contracts](api-contracts.md) · [Architecture](architecture.md) |
| Choose a conversion mode, interpret DATA_READY or configure ALERT | [Device behavior](device-behavior.md) · [Usage examples](usage.md#read-a-new-conversion) |
| Wait for a new sample and handle timeouts | [Caller-paced reads](usage.md#pace-a-continuous-read) · [Cooperative jobs and cancellation](owner-operations.md) |
| Check power-on defaults or plan a separately authorized operation | [EEPROM and reset policy](eeprom-and-reset-policy.md) |
| Investigate a repeated sample, a busy job or a dirty profile | [Troubleshooting](troubleshooting.md) |

## Run examples and check results

- Build the [Arduino](board-integration.md#arduino-observation-example)
  or [native ESP-IDF](board-integration.md#native-esp-idf-observation-example)
  console, or the [ESP32-P4 shared-bus example](board-integration.md#esp32-p4-shared-bus-example).
- Match the [firmware image](firmware-cli-handoff.md) to its
  [CLI protocol](cli-protocol.md) and [observation fields](cli-observations.md).
  Check [accepted images](accepted-images.json) before planning a hardware run.
- Use the [testing guide](testing.md) for native builds, the package consumer,
  version checks, [API reference generation](testing.md#public-api-reference)
  and hardware test procedures.
- Review [feature coverage](feature-coverage.md), [fixture limits](board-integration.md#fixture-evidence)
  and measurements on COM3. The [feature trials](hil/2026-12-22-likal-coils-u2-com3/stress.md),
  [12-hour watch](hil/2026-12-23-likal-coils-u2-com3/README.md) and
  [timing retest](hil/2026-12-23-likal-coils-u2-com3/timing.md) record
  separate results. Keep [COM18](hil/2026-12-10-likal-coils-com18/README.md)
  separate until its exact part is confirmed.

## Development and evidence

- [Host runner corrections](reports/audit-corrections.md#independent-recheck),
  [open evidence questions](reports/audit-corrections.md#open-items)
  and [original audit decisions](reports/audit-triage.md)
- [Development history and archived prompts and reports](development-history.md)
- [Execution guide](prompts/START_HERE.md), [ordered stage index](prompts/README.md)
  and [current progress](prompts/PROGRESS.md) for the remaining stages
- [Open questions and decisions](open-questions.md) and [report index](reports/index.md)
- [Complete register and feature requirements](prompts/FULL_COVERAGE.md) and
  [producer/consumer inventory](prompts/HANDOFFS.md)
- [Library comparison](library-comparison.md), [source adoption](source-adoption.md),
  and [original toolchain and package plan](toolchain-and-package-plan.md)
- [Reference archive](reference/README.md) and [provenance manifest](reference/manifest.json)
