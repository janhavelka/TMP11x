# Development history

TMP11x was built from a staged promptset in `docs/prompts/` between
November and December 2026. Each stage had a prompt stating its scope and
exit criteria. Each also had a report in `docs/reports/` recording the
sources checked, tests run, independent reviews and acceptance. Audit stages
reviewed groups of implementation stages before later work depended on them.
[Release 1.0.0](../CHANGELOG.md) shipped on 2026-12-11.

| Phase | Stages | Result |
| --- | --- | --- |
| Research | 1–7, audit 45 | Sibling-library audit, toolchain plan, pinned TI datasheets, model identity, [register ledger](registers/tmp11x.json), [timing](device-behavior.md) and [EEPROM and reset policy](eeprom-and-reset-policy.md) |
| Contracts | 8–9, audit 46 | [Public API](api-contracts.md), [architecture](architecture.md) and the [cooperative owner contract](owner-operations.md) |
| Core library | 10–33, audits 47–51 | Package foundation through the native qualification suite |
| Integration | 34–39, audits 52–53 | Arduino and ESP-IDF adapters, ESP32-P4 consumer, shared CLI, firmware CLI and Python HIL runner |
| Packaging and CI | 42–43, audit 55 | CMake package, Doxygen, consumer checks and the hosted CI checkpoint |
| Hardware | 40–41, 66–67, audit 54 | Image inventory, runner campaigns and the [fixture evidence](hil/2026-12-10-likal-coils-u2-com3/README.md) |
| Extension | 56–65, 69–70 | Commissioning and bus-operation contract, EEPROM programming, bus commands and the firmware-timed DATA_READY trace. Still open; see [progress](prompts/PROGRESS.md). |

## Residual obligations

These items stay open after the retired stages. Each is recorded in the
document named.

- **Adapter timing.** Hard callback wall time and controller quiescence
  after a fault, for Arduino and native ESP-IDF, need a logic analyzer.
  The owner declined one on 2026-12-07. Stages 34 and 35 stay PARTIAL.
- **ESP32-P4 hardware.** The P4 consumer links in CI. Its hardware run and
  the first busy-bus clear waveform are NOT RUN.
  [Board guide](board-integration.md#esp32-p4-shared-bus-example)
- **Other models.** TMP116/N, TMP117M/N and TMP119 have native fixture tests
  only. [Feature qualification](feature-coverage.md)
- **ALERT pin.** The fixture's ALERT pin is not wired. Pin level and
  electrical routing are NOT RUN. [Testing](testing.md)
- **MOD during a one-shot.** No CLI route reads MOD while a shot is
  running. [Testing](testing.md)
- **Power loss and reconnect.** The fixture has no power control. MCU
  reboot recovery with the sensor powered did pass.
- **AddressSanitizer.** Not run. MinGW lacks the runtime. CI runs GCC with
  fatal UBSan and Clang.
- **Silicon unknowns.** The DATA_READY clear edge, TEMP byte latching,
  offset and comparator ordering, and the TMP116 power-up BUSY conflict.
  [Device behavior](device-behavior.md) · [Open questions](open-questions.md)
- **Dated intake notes.** The coverage audits in `docs/reference/extracted/`
  record the 2026-11 intake. Their "read-only first release" statements
  predate the [commissioning contract](eeprom-and-reset-policy.md#commissioning-and-power-on-defaults).
