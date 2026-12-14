# Stage 61 — CLI and HIL runner integration

**PARTIAL, 2026-12-14.** Started on main at
`ea522d7903099e23b000e531f0ea641043c1e4e7`. The stage 60 closure
matched the requested subject and four documentation paths over
`b703673`. Wrapper receipt `20261214-064457-docs-45432` passed. The run
log confirmed equality with origin/main at 06:45:01 Prague time.

## Input evidence

| Consumed artifacts | Sources and boundaries |
| --- | --- |
| `cli-complete`, `firmware-cli-handoff`, `hil-runner`, `audit-37-39` | [Archived CLI](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_38.md), [runner](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_39.md) and [audit](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_53.md). The shared [parser](../../examples/common/Tmp11xCli.cpp) uses Q1/R1, fixed argument domains and bounded replies. [Serial admission](../../tools/hil_tmp11x_serial.py) checks direct routing, grants and the selected image before opening a port. |
| `hil-runner-images` | [Stage 66](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_66.md) supplied reviewed prose, polling and receipt import. The [inventory](../accepted-images.json) now has 48 protocol-1 rows with observe and volatile-cycle plus four [stage 69 images](../firmware-cli-handoff.md#stage-69-trace-images) that also declare trace. Preserve this distinction when extending admission. |
| `adopt-api`, `consumer-integration`, `bus-commands`, `eeprom-programming` | [Public operations](../../include/TMP11x/TMP11x.h) include adoption, trigger, reset, retained reads, segment commands and the [commissioning handoff](prompt_60.md#stage-61-integration-handoff). [Adapter bindings](../../examples/common/BusFrames.h) gate optional transfers independently. This slice enables none of them. |

The clean local TMP1x2 checkout at `0d5b1ab0858db48cb7ce5210097498e2b95461ca`
checks firmware identity in `tools/hil_tmp1x2_runner.py`. TMP11x keeps its
full revision and ELF/BIN checks. No sibling code or silicon rules changed.

## Receipt production

The [Arduino job](../../.github/workflows/ci.yml) and [IDF job](../../scripts/ci_idf.py)
now pass one `--route-class` per supported class. The [checker](../../tools/check_firmware_image.py)
previously listed every known class in every new receipt. It now writes
only declared classes and rejects overrides during import. The current CLI
profiles declare observe, volatile-cycle and trace. No protocol, accepted
inventory or fixture permissions changed.

Python 3.12.10 on the edited tree over `ea522d7`, with output under `build/`.

| Check | Result |
| --- | --- |
| `python -B tools/test_check_firmware_image.py` | 6 passed before edits. The new omission case reproduced a successful undeclared receipt. All 7 passed after the fix, including omitted, unknown, duplicate, missing observe, trace mismatch and import override cases. |
| `python -B build/p61/replay.py` (local replay) | Parsed CI YAML, checked Bash syntax, expanded Arduino commands and captured IDF checker arguments with build subprocesses mocked. Rechecked the actual ELF, BIN and map sets from `b703673` in `build/p60` and `build/ci-idf`. All 7 Arduino and 6 IDF receipts matched byte for byte and imported into `build/p61/inventory.json`. No new links. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 45 and 34 passed offline. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | 14 pinned PDF hashes matched. Managed PlatformIO 6.2.0. |
| `python -B scripts/check_promptset.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `git diff --check HEAD` | 70 stages, six-model ledger, 35 regressions and whitespace passed. |

## Receipt import

The 10 paths and subject of the preceding request matched
`7c32e882e82d36608cabbd6753fa1a605b28b4c4` over `ea522d7`.
Wrapper receipt `20261214-070155-native-57688` passed 57/57 on the edits
before commit. The run log records commit at 07:03:17 and equality with
origin/main at 07:03:20 Prague time.

On that baseline a first import of the retained IDF S3 address build
accepted each of five altered fields. An existing row with the same digest
had masked the problem in the earlier conflict test. The [checker](../../tools/check_firmware_image.py)
now requires the link job's backend and profile alongside its revision and
target. The [import instructions](../firmware-cli-handoff.md#accepted-firmware-builds)
explain how to obtain them independently. Both receipt production and
import check the 13 profile definitions before appending. The checker
requires the two standard v1 classes and verifies trace against BIN markers.

The [earlier workflow](https://github.com/janhavelka/TMP11x/blob/208715c34b7e8e320be593c616f58643beb6ba11/.github/workflows/ci.yml)
left the S2 boundary address at 0x48. The [later workflow](https://github.com/janhavelka/TMP11x/blob/35af3ec392790083417c39d9cd6c12bea9f93874/.github/workflows/ci.yml)
selected 0x4B. Four exact S2 ELFs retain mask 1. One [Arduino S3 address ELF](../firmware-cli-handoff.md#arduino-s3-400-khz-bench-image-at-74fb5da)
retains 400 kHz. The accepted inventory and serial permissions are unchanged.

Python 3.12.10 on the edited tree over `7c32e88`. Replay scripts and
temporary inventories are local to `build/p61`. No firmware was relinked.

| Check | Result |
| --- | --- |
| `python -B tools/test_check_firmware_image.py` | 9 passed, including profile checks on all 52 accepted rows, wrong settings at production, missing job selectors and valid but different profiles on first import. |
| `python -B build/p61/import-tamper.py --backend IDF --profile address` | All five changes to backend, profile, mask, rate or class list failed without creating a destination. Before the fix the same script without the new selectors created all five inventories. |
| `python -B build/p61/checked-replay.py` | Replayed the Arduino and IDF receipt commands with job selectors from the build scripts. All 13 receipts matched the retained stage 60 artifacts and imported into a separate inventory. |
| `python -B build/p61/history.py` | Rechecked seven S3 ELF/BIN/map sets. Five used retained receipts. For `0e3db4c` and `74fb5da` the script extracted individual records from the tracked inventory. All seven imports matched the tracked rows. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 45 and 34 passed offline. |
| `python -B scripts/test_check_promptset.py`, `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | 40 regressions passed, 14 pinned PDF hashes matched and managed PlatformIO reported 6.2.0. |

## Remaining work

Next, extend runner framing with explicit protocol selection while preserving
v1. Extend the profile checks when new image classes and firmware arrive.
Both `hil-runner-v2` and `cli-full-features` remain open, including
dedicated firmware, grant intersections, per-unit reservations, transcripts
and forbidden-transfer tests. Full native, UBSan trap, package, firmware
and exact final commit CI evidence remain outstanding. No hardware access.
