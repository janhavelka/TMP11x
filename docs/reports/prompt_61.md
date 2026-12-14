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

## Runner framing

The eight paths and subject of the receipt validation request matched
`f4212d9582f24119a88690c282885a9cee6ac6ec` over `7c32e88`. Wrapper
receipt `20261214-070953-native-13684` passed 57/57 on the edits before
commit. The run log records commit at 07:11:15 and equality with origin/main
at 07:11:18 Prague time.

The [serial runner](../../tools/hil_tmp11x_serial.py) reads the protocol
from the admitted image into the immutable expected target. Bootstrap,
subsequent requests and the reconnect path use that target. The
[framing code](../../tools/hil_tmp11x_protocol.py) defaults to v1 and
requires explicit selection for v2. Both versions use the same size,
checksum, sequence, session and watermark rules. V2 uses Q2/R2 and
requires protocol 2 on announcements and successful version replies.
The [wire contract](../cli-protocol.md#runner-protocol-selection)
includes the bootstrap vector. No firmware or inventory change.

Python 3.12.10 on the edited tree over `f4212d9`. The original runner
passed 45 unit and 34 serial tests. It rejected the new R2 announcement
at the R1 prefix check.

| Check | Result |
| --- | --- |
| `python -B test/test_hil_runner.py` | 48 passed. Literal v2 records cover split reads, joining mid-boot, version disagreement, foreign sessions and a mixed reply that prevents further requests. The v1 request vectors still match byte for byte. |
| `python -B test/test_hil_serial.py` | 35 passed. A synthetic v2 replay completed observation. Both bootstrap mismatch directions sent only one version request. |
| `python -B test/test_hil_fixture.py build/agent-loop/local-verification/host/tmp11x_cli_fixture.exe` | The existing v1 fixture passed all six model campaigns, short reads, jobs, finite watches, polling and soak. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | 14 pinned PDF hashes matched. Managed PlatformIO 6.2.0. |

## Compiled fixture framing

The runner checkpoint `336bbca8a574005b257723f89e632ed5d18d5152` matched
the 12 requested paths over `f4212d9`. Wrapper receipt
`20261214-071538-native-29048` passed 57 native tests before commit.
The run log confirmed equality with origin/main at 07:17:03 Prague time.

On the edited tree over that checkpoint, the [shared CLI](../../examples/common/Tmp11xCli.cpp)
fixes its protocol before boot. The compiled fixture and Python runner
default to v1. Selecting `--protocol 2` changes framing only. Board
profiles, accepted images and available commands are unchanged.

Focused Release checks used MinGW GCC 15.1.0 and Python 3.12.10.

```powershell
cmake -S . -B build/p61/host -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial)$' --output-on-failure --no-tests=error
```

All seven tests passed. The [literal transcript](../../test/cli/protocol2.golden)
covers boot, session-zero bootstrap, a rejected Q1 `begin`, reuse of its
request number with zero transfer counts and an in-session version reply.
The reverse mismatch also left counters and request ordering intact.
Existing v1 golden files matched byte for byte. The runner read EEPROM
rows for all six models and handled a TMP117 short read in both versions.

`python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --protocol 2`
with each of `xfer`, `observe`, `watch 2 10` and `job init` exited 0.
All four reported a compiled fixture and no physical run.

## Remaining work

Next, expose the model-specific ID words through a v2 observation
command and check the raw words against the existing EEPROM scan.
Keep v1 unchanged and avoid inferring physical continuity from the words.
Extend the profile checks when new image classes and firmware arrive.
Both `hil-runner-v2` and `cli-full-features` remain open, including
dedicated firmware, grant intersections, per-unit reservations, transcripts
and forbidden-transfer tests. Full native, UBSan trap, package, firmware
and exact final commit CI evidence remain outstanding. No hardware access.
