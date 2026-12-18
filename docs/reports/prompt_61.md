# Stage 61 — CLI and HIL runner integration

**COMPLETE, 2026-12-18.** [Software acceptance](#phase-d-acceptance) covers the CLI, firmware and host runner. Physical qualification remains separate.
Started on main at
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

## Raw unique-ID words

The compiled framing checkpoint `4f101ea3c1dd14e732239e6b71d4a435e783fb5a`
matched the requested subject and 15 paths over `336bbca`. Wrapper receipt
`20261214-072304-native-50280` passed 57/57 on those edits before commit.
The run log records commit at 07:24:27 and equality with origin/main at
07:24:30 Prague time on December 14. This slice uses that base.

Rechecked the [pinned maps and conflicting ID descriptions](../variants.md#eeprom-shadow-and-traceability)
in SBOS740A pp.17,24,29–31, SNOSD82D pp.18,25,30–32 and SNIS236
pp.20,32,37–39. TMP116/N have data shadows at 05–08 hex. TMP117/M/N
and TMP119 have 05, 06 and 08 despite references to four words.
Their 07 is OFFSET. SBAT024 pp.2–4 requires the shipment lot code
for tier 1B. No bit layout or read authenticates the current contents.
The local TMP1x2 checkout still matched `0d5b1ab` with no reported
changes. Its firmware identity check supplies no EEPROM decoding rule.

The [shared CLI](../../examples/common/Tmp11xCli.cpp) lists v2 additions
in a help row. V1 already uses 596 bytes of a 600-byte terminal buffer.
[`unique-id`](../cli-observations.md#raw-unique-id-words) reuses the
stage 60 handoff's `readEepromSnapshot` path. It reads DEVICE_ID,
EEPROM_UL and the raw one-based shadows, marking provenance unknown.
The [runner](../../tools/hil_tmp11x_runner.py) uses one scan per campaign,
`eeprom` on v1 and `unique-id` on v2. The summary keeps the EEPROM slot.
It never uses these words as a physical unit identifier.

During implementation the runner accepted a change from null to 279
after a failed first read without an ID row. It now checks the
[preceding reported ID](../../test/test_hil_runner.py) when no word
arrived. A malformed standalone reply ends the connection. A correlated
scan failure retains the campaign counter snapshot and stops dependent work.

Reused the MinGW Release directory and repeated the exact build and
seven-test CTest commands under [compiled fixture framing](#compiled-fixture-framing)
with CMake 4.0.1, GCC 15.1.0 and Python 3.12.10. All four targets built
and all seven tests passed, including 52 runner and 36 serial unit tests.

| Focus | Result on edits over `4f101ea` |
| --- | --- |
| [CLI traces](../../test/cli/parser.cpp) and [fixture](../../test/test_hil_fixture.py) | All six models matched `eeprom`. Six combined reads on TMP116/N and five on the other models. No data writes, CONFIG, TEMP, OFFSET or segment traffic. Extra arguments, watch, active and retained jobs and traces refused without traffic. A mismatched ID stopped after one read. |
| [TMP116N](../../test/cli/unique-id-TMP116N.golden) and [TMP117](../../test/cli/unique-id-TMP117.golden) | Literal replies matched, including a short last word. Campaign faults at every scan position kept only completed rows. V1 golden files stayed identical. Boot, help, unknown-command and counter checksums matched the pre-edit v1 fixture. |
| [Serial replay](../../test/test_hil_serial.py) | V2 requests matched the plan. Forged provenance, inconsistent counters and a data write each stopped after `xfer`, before `dump` or a trial. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --protocol 2 --model MODEL COMMAND` | `unique-id` and `observe` exited 0 for each model. Campaigns used 19 or 18 combined reads. Default and explicit v1 refused `unique-id` at argument parsing with exit 2. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | 14 pinned PDF hashes matched. Managed PlatformIO 6.2.0. |
| `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py` | Six-model ledger and 35 regressions passed. |
| `python -B scripts/check_promptset.py`, `git diff --check HEAD` | 70 stages and whitespace passed. |

## Verify-only adoption

The wrapper deferred the 27 paths in `commit_20261214-235704.json` over
`4f101ea3c1dd14e732239e6b71d4a435e783fb5a`. Receipt
`20261215-000732-native-19968` passed configure and build and 56 of 57
tests. In `04.log`, Doxygen treated the local link in
[CLI observations](../cli-observations.md#raw-unique-id-words) as a
reference to a heading outside the public inputs. The guide now uses the
repository URL for that heading. The combined checkpoint retains the
raw ID changes. No intermediate commit or new upstream claim.

Rechecked the register maps and CONFIG, limit, EEPROM_UL and OFFSET
tables in SBOS740A pp.17,24–31, SNOSD82D pp.18,25–32 and SNIS236
pp.20,32–39 against the [adoption contract](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract),
[apply steps](../../src/Apply.cpp) and [comparison](../../src/Configuration.cpp).
The startup wait and the separate EEPROM guard remain in the driver.
The clean local TMP1x2 checkout still matched `0d5b1ab`. Its runner
correlates admitted jobs. TMP11x uses the token, operation and retrieval
records of its own protocol.

The [CLI](../../examples/common/CliOperations.cpp) accepts the same nine
profile arguments as configure for v2 `adopt` and `job start adopt`.
Both use the driver with unknown reload provenance. The synchronous
terminal and the job retrieval terminal report the completed words,
ticks, failed pointer, observed flags, possible loss and match flags.
The job record retains its separate outcome and transfer evidence.
Neither route changes the binding or emits sensor data writes.

The [runner](../../tools/hil_tmp11x_runner.py) checks counters on both
sides, [validates the evidence](../../tools/hil_tmp11x_adoption.py) and
checks the installed profile and CONFIG timestamp on success. The
[serial option](../../tools/hil_tmp11x_serial.py) selects synchronous
adoption after a successful observation campaign. It requires the v2
observation class and observation grant. It rechecks scope immediately
before dispatch. Prose review binds the exact candidate. All accepted
images remain v1. Serial v2 evidence below is synthetic.

After an injected THIGH failure the next campaign rejected a retained
alert from source 6. The observation validators now admit ADOPTION only
on v2. The expanded run first failed in the soak and offset test doubles
because they lacked the target or protocol argument. Updated those doubles
and repeated the affected checks. Damaged transcripts also exposed missing
checks for a refusal with traffic, a changed terminal poll ID and lost
CONFIG acknowledgement. Each now fails the runner's evidence check.

Focused Release checks used CMake 4.0.1, MinGW GCC 15.1.0 and Python
3.12.10 on the combined edits over `4f101ea`, in the existing build tree.

```powershell
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep)$' --output-on-failure --no-tests=error
```

| Check | Result |
| --- | --- |
| Build and CTest above | Four targets built. All 10 tests passed, including trial, campaign and trace consumers. Logs in `build/p61/build.log` and `build/p61/cli-final.log`. |
| [CLI traces](../../test/cli/operations.cpp), [literal transcript](../../test/cli/adopt.golden) and [compiled fixture](../../test/test_hil_fixture.py) | Both forms passed on six models. Idle traces read 15, 4, 1, 2, 3 and only on capable models 7. Zero data writes or segment traffic. Short reads at each position, cancellation, model gates, MOD aliases, offset mismatch and retained alerts checked. V1 transcripts unchanged. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 56 and 38 passed. Covered changed words, ticks, counters, identity and provenance, serial replay, narrowed prose, grant changes before dispatch and refusal of v1 before port open. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --protocol 2 --model MODEL COMMAND` | `unique-id`, `adopt continuous 0 1 0 0 alert low threshold unmanaged` and `job adopt continuous 0 1 0 0 alert low threshold unmanaged` passed for all six models. Default and explicit v1 refused each with exit 2. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | Doxygen 1.13.2 passed all 138 pages, anchors and local links. All 14 pinned PDF hashes matched. Managed PlatformIO 6.2.0. |
| `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B scripts/check_promptset.py`, `git diff --check HEAD` | Six-model ledger, 35 regressions, 70 stages and whitespace passed. |

## Witnessed power-on capture

The previous 37 paths and subject matched
`161d75a389c41abca0571da0669d21fcf8d69932` over `4f101ea`.
Wrapper receipt `20261215-002701-native-44208` passed 57/57 on those
edits before commit. The run log recorded commit at 00:28:14 and
main equal to origin/main at 00:28:18 Prague time on 2026-12-15.
The checks below cover the next edits over `161d75a`.

Rechecked SBOS740A pp.17–18,24–31, SNOSD82D pp.18–19,25–32 and
SNIS236 pp.20–21,32–39 against the [stage 60 handoff](prompt_60.md#stage-61-integration-handoff),
[image reader](../../src/PowerOnImage.cpp) and [stored masks](../../src/Programming.cpp).
Only CONFIG bits 10–2 and the full limit and supported OFFSET words
participate. The owner witnesses reload, stable power, continuous
exclusive ownership of the same unit and absence of intervening writes.
TMP1x2 at `0d5b1ab` also treats a session break as lost continuity.
Its restart handling provides no TMP11x reload evidence.

The [v2 CLI](../cli-protocol.md#witnessed-power-on-capture) takes all
five assertions literally. It uses the driver's startup and lock checks,
returns timed rows including any completed failure prefix and leaves
trust UNKNOWN on successful capture. It ties comparison to the capture
request in the same boot. A new driver capture replaces that association
even on failure. The driver owns validity across invalidation or other
access. The [runner](../../tools/hil_tmp11x_power_on.py) checks guard
order, clock wrap, CONFIG acknowledgements, row counts and comparison
masks independently. Serial capture runs alone, with exclusive observation
scope and v2 image admission. It skips the ordinary observation baseline.
No board image is admitted for this yet. The replay uses synthetic records.

Repeated the four-target build and ten-test CTest commands under
[Verify-only adoption](#verify-only-adoption) in `build/p61/host`
with the same Release toolchain. All four targets built and 10/10 passed
after adding the startup timestamp and wrap cases. Logs are
`build/p61/power-build.log` and `build/p61/power-ctest.log`.

| Focused check | Result |
| --- | --- |
| [Operations](../../test/cli/operations.cpp), [literal transcript](../../test/cli/power-on-image.golden) and [fixture](../../test/test_hil_fixture.py) | Six models read only 15, 4, 1, 2, 3, 5, 6, 7, 8 at the selected address. No data writes or comparison traffic. Checked each short read, source 8 and flag loss, EUN/BUSY, changed ID, both pointer 7 meanings, stale requests, busy owners and v1 refusal. |
| [Runner](../../test/test_hil_runner.py) and [serial](../../test/test_hil_serial.py) | Damaged rows, guard, clock, masks and counters rejected. Covered late words, interruption before comparison, JSON, key=value and reviewed grants, changed original, narrower scope and pre-open v1 refusal. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --protocol 2 --model MODEL power-on-image witnessed-reload same-target stable-power exclusive no-writes` | All six models passed capture alone and with `--compare-defaults 7 continuous 0 1 0 0 alert low threshold unmanaged`. Changing TLOW to -2 returned mask 5 and exit 1 on all six. Default and explicit v1, omitted no-writes and mask 15 with unmanaged offset refused with exit 2. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | Doxygen 1.13.2 passed 138 pages, anchors and local links. All 14 pinned hashes matched. Managed PlatformIO 6.2.0. |
| `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B scripts/check_promptset.py`, `git diff --check HEAD` | Six-model ledger, 35 regressions, promptset and whitespace passed. |

## Retained TEMP

The previous 29 paths and subject matched
`61cf4096586b6465a3a9104590d014912da8f9b7` over `161d75a`.
Receipt `20261215-004422-native-38948` passed 57/57 on those edits
before commit. The run log recorded commit at 00:45:36 and main equal
to origin/main at 00:45:39 Prague time on 2026-12-15. The checks below
cover the next edits over `61cf409`.

Rechecked SBOS740A pp.19–22,26, SNOSD82D pp.20–23,27 and SNIS236
pp.22–25,34. The selected register supplies the MSB then LSB. A TEMP
read clears DATA_READY. TMP117 and TMP119 also describe interface reset
on STOP. Confirm pointer retention across STOP physically in stage 64.
The clean TMP1x2 checkout at `0d5b1ab` also caches successful samples.
Its format and pointer assumptions do not establish TMP11x continuity.

The [v2 route](../cli-protocol.md#retained-temp) calls the [stage 59
operation](prompt_59.md#retained-temp-implementation) directly. The CLI
requires verified settings even though the library also permits dirty
LATEST. The driver owns pointer state. A discovery probe of another target
now drops that selection too. The [Wire](../../examples/arduino/WireTransport.h)
and [IDF](../../examples/esp_idf/basic/main/IdfTransport.h) adapters keep
their aggregate read totals and count retained receives at dispatch.
V2 `xfer` separates this subset from combined reads. Board enables stay
off. The host fixture needs the explicit receive option as well as v2.

The [runner](../../tools/hil_tmp11x_runner.py) checks a new ordinary read
and its counter delta before one receive on the same connection. It checks
target, signed counts, generation, timestamp order, read effects and cached
sample. Conversions can change the word between reads. Short receives keep
the ordinary sample. No retry or fallback. [Serial admission](../../tools/hil_tmp11x_serial.py)
requires explicit adoption, exclusive observation scope and both
`observe` and `retained-temp` on a v2 image. It checks live capability
before sensor I/O and scope before each TEMP operation. No current
inventory entry qualifies. Serial evidence is synthetic.

Focused Release checks used CMake 4.0.1, MinGW GCC 15.1.0 and Python
3.12.10. Logs are in `build/p61/retained-build.log` and
`build/p61/retained-ctest.log`.

```powershell
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp)$' --output-on-failure --no-tests=error
```

| Check | Result |
| --- | --- |
| Commands above | Nine targets built. All 15 tests passed after adding peer-only discovery, aggregate saturation and cached sample checks. |
| [Operations](../../test/cli/operations.cpp), [transcript](../../test/cli/retained-temp.golden), [compiled fixture](../../test/test_hil_fixture.py) | Six models, two-byte receive with no TX, READY consumption, short reads on either path, cache, job publication and pending result, watch and trace ownership, disabled hook, dirty settings and route loss passed. Existing v1 transcripts unchanged. Compared every prior golden line to HEAD. Only 14 v2 counter replies added `retained_reads=0` and updated checksums. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 65 and 42 passed. Fixed an unterminated byte string in the new replay helper before rerunning. Covered corrupt samples and counters, scope withdrawal, JSON, key=value and digest-bound prose, narrower grants, missing image class and live capability. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --protocol 2 --model MODEL --retained-temp adopt continuous 0 1 0 0 alert low threshold unmanaged` | Passed on all six models with `adopt` and `job adopt`. Four invalid runner selections refused before launch. A profile mismatch suppressed the receive. Nine fixture flag cases accepted only explicit v2 with `--retained-temp 1`. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | Doxygen 1.13.2 passed 138 pages, anchors and local links. All 14 pinned hashes matched. Managed PlatformIO 6.2.0. |
| `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_firmware_image.py`, `python -B scripts/check_promptset.py`, `git diff --check HEAD` | Six-model ledger, 35 ledger regressions, nine image checks, promptset and whitespace passed. |

## Trigger-only one-shot

The retained TEMP checkpoint matched the requested subject and all 41
paths over `61cf409`. Wrapper receipt `20261215-010116-native-60208`
passed 57/57 on those edits. The wrapper recorded the commit at 01:02:33
and confirmed main equalled origin/main at 01:02:36 Prague time. The
following work uses base `4a2aff06ff7b94920491e5375408f67da64b31f2`.

Rechecked SBOS740A pp.14–16,26, SNOSD82D pp.15–17,27–28 and SNIS236
pp.17–19,34–35 against the [driver tests](../../test/test_trigger.cpp)
and [stage 57 evidence](prompt_57.md#phase-b-trigger-only-one-shot-2026-12-13).
The clean TMP1x2 checkout at `0d5b1ab` also requires shutdown in
`src/TMP1x2Measurement.cpp`. Its manual pending flag and polling rules
do not establish TMP11x READY attribution. MOD readback and active
retrigger behavior still require physical qualification.

The [v2 route](../cli-protocol.md#trigger-only-one-shot) uses
`triggerOneShot` on all six models. One EEPROM_UL read guards one
possible CONFIG write. An acknowledged callback can miss its deadline.
The [formatter](../../examples/common/CliOperations.cpp) keeps the
physical result separate and publishes no sample. The existing diagnostic
`readRegister` captures the same driver attribution as `readConfiguration`.
Reading the resulting settings snapshot keeps source 5, bound-only
diagnostics and one CONFIG read for `config` or `status`.

The [runner](../../tools/hil_tmp11x_trigger.py) requires a synchronous
shutdown adoption and the owner's explicit quiescence assertion. It
checks the same boot, profile, bus, identity and counters before issuance.
After timely acknowledgement it reads CONFIG once. An early observation
can legitimately report neither READY nor attribution. A successful
trial establishes no conversion result. [Serial admission](../../tools/hil_tmp11x_serial.py)
checks exclusive observation and volatile authority, pending restorations
and a v2 image with both `observe` and `trigger-only`. No admitted
image qualifies. The serial replay is synthetic. Board permissions,
managed one-shot commands and v1 transcripts remain unchanged.

Focused Release checks used CMake 4.0.1, MinGW GCC 15.1.0 and Python
3.12.10. The fixture initially set only the shutdown bits, leaving its
simulated conversion engine without a shutdown boundary. It now applies
the shutdown transition. The first runner unit pass found an old alert
source vector without the new v2 field. Updated the vector and retained
the v1 and missing-field refusals. Logs are in `build/p61/trigger-build.log`,
`build/p61/trigger-early.log` and `build/p61/trigger-ctest.log`.

```powershell
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_trigger_test
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|trigger_cpp)$' --output-on-failure --no-tests=error
```

| Check | Result |
| --- | --- |
| Commands above | Ten targets built. All 16 focused tests passed. [CLI cases](../../test/cli/operations.cpp) cover exact transfers, forbidden writes and addresses, shutdown, guard failures, late and ambiguous writes, retrigger, cache, job, watch and trace ownership. The [golden transcript](../../test/cli/trigger-only.golden) includes a single attributed READY and no sample. |
| `python -B test/test_hil_runner.py` and `python -B test/test_hil_serial.py` | 68 and 44 tests passed. Scope withdrawal, missing image classes, JSON, key=value, narrowed prose, changed authorization, identity, generation, timestamp and counter inconsistencies are covered. [Compiled trials](../../test/test_hil_fixture.py) also inject short guard and CONFIG reads for every model. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --model MODEL --protocol 2 --trigger-only quiescent adopt shutdown 0 1 0 0 alert low threshold unmanaged` | Passed on all six models. Eight combined reads on TMP116/N and nine on the others, including adoption, identity, guard and CONFIG. One write each. Default and explicit v1, job adoption, retained TEMP, continuous mode and observation-only selections exited 2. A mismatched TMP117 offset exited 1 without a trigger. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_firmware_image.py`, `.\scripts\pio.cmd --version` | All 14 hashes, six-model ledger, 35 ledger regressions and nine image checks passed. Managed PlatformIO 6.2.0. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 138 pages, anchors and local links. All 70 prompt stages and whitespace passed. |

## Unverified addressed reset

The trigger-only checkpoint matched all 30 paths and the requested subject
over `4a2aff0`. Wrapper receipt `20261215-011640-native-44952` passed 57/57
on the preceding edits. The wrapper logged commit at 01:17:54 and main
equal to origin/main at 01:17:58 Prague time. The following checks cover
edits over `f1b6806fe472064425006c8ca0e19a4477d42fb9`.

Rechecked SBOS740A p.26, SNOSD82D pp.18,27–28,30,32 and SNIS236
pp.20,34–35,37,39 against the [stage 57 evidence](prompt_57.md#phase-b-unverified-addressed-reset-2026-12-13).
TMP116/N reserves both low CONFIG bits. For the other models the field
tables describe a 2 ms Soft_Reset despite read-only labels in the register
diagrams. Reload, relock and availability during reset remain open.
The clean local TMP1x2 checkout still matched `0d5b1ab`. Its runner
stops after lost continuity. No sibling reset encoding was used.

The [driver](../../src/Reset.cpp) invalidates live settings before
dispatch. A new [result overload](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
preserves the last complete preflight words, flags across BUSY renewals,
failed read pointer and physical write evidence without rereading CONFIG.
Both unverified overloads now stop on a changed compatible revision before
the guard. This closes the gap between the runner's ID check and the
driver's own check. Matching ID bits cannot establish continuity.
Verified `reset()` retains its existing readback and wait policy.

The [v2 command](../cli-protocol.md#unverified-addressed-reset) emits a
preflight row and terminal. The [runner](../../tools/hil_tmp11x_reset.py)
checks the selected target, unknown trust, owner, observed command word,
ticks, alert history and counters. Only passive queries follow issuance.
The [serial gate](../../tools/hil_tmp11x_serial.py) requires `observe`,
`volatile`, `addressed-reset` and exclusive access for this action and
the existing verified campaign. The latter remains available on admitted
v1 volatile-cycle images. No admitted image supports the new command.
Optional board permissions remain off. Serial evidence is synthetic.

The first CLI timeout case returned on time. Corrected its simulated
deadline to the eleventh elapsed tick. The first 23-test run failed
`power_on_image_cpp` because its changed-revision case expected a second
read. The [regression](../../test/test_power_on_image.cpp) now requires
one ID read, lost startup and image evidence, and no guard or write.
An unchanged ID still exercises the failed guard. Both focused reruns
and the final combined run passed.

Release checks used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10.
Logs include `build/p61/reset-early.log`, `reset-ctest.log`,
`reset-build-final.log`, `reset-headers.log` and `reset-ctest-final.log`.

```powershell
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_trigger_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_reset_test tmp11x_configuration_jobs_test tmp11x_adoption_test tmp11x_programming_test tmp11x_power_on_image_test
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_header_checks
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|trigger_cpp|unverified_reset_cpp|reset_outcomes_cpp|reset_cpp|configuration_jobs_cpp|adoption_cpp|programming_cpp|power_on_image_cpp)$' --output-on-failure --no-tests=error
```

| Focused check | Result |
| --- | --- |
| Commands above | 17 executable targets and independent public headers built. 23/23 tests passed. [CLI traces](../../test/cli/operations.cpp) and [golden replies](../../test/cli/reset-unverified.golden) cover the model gates, owner interlocks, source 7, loss, late ACK and ambiguous failure. [Driver traces](../../test/test_unverified_reset.cpp) cover guard renewal, partial evidence and retained waits. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 70 and 47 passed. Checked damaged evidence, wrap, interrupted responses, no retry, outstanding restoration, JSON, key=value and reviewed grants, narrower interpretations and withdrawal just before dispatch. [Compiled trials](../../test/test_hil_fixture.py) injected short transfers at both IDs, the guard and CONFIG. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --protocol 2 --model MODEL reset-unverified` | TMP117/M/N and TMP119 passed with four combined reads, one CONFIG write and UNKNOWN trust. TMP116/N, default and explicit v1, retained TEMP and trigger-only combinations exited 2. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version`, `python -B tools/check_doxygen.py` | 14 pinned hashes matched. Managed PlatformIO 6.2.0. Doxygen 1.13.2 passed 140 pages, anchors and local links. |
| `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_firmware_image.py`, `python -B tools/test_check_package.py` | Six-model ledger, 35 ledger regressions, nine image checks and nine package regressions passed. |
| `python -B scripts/check_promptset.py`, `git diff --check HEAD` | 70 stages and whitespace passed. |

## Protocol 2 image admission

The previous request matched all 40 paths and the subject of
`46eedfaa639a3d82530f965cef45528784f0cd4a` over `f1b6806`.
Wrapper receipt `20261215-014222-native-39268` passed 57/57 on those
edits. The run log records commit at 01:43:59 and main equal to
origin/main at 01:44:02 Prague time. The checks below cover edits over
`46eedfa`. No deferred changes. The unrelated local settings file stayed
outside the work.

The [shared parser](../../examples/common/Tmp11xCli.cpp) contains v2
commands even when [Arduino](../../examples/arduino/main.cpp) and
[native IDF](../../examples/esp_idf/basic/main/main.cpp) select the v1
default. Both still use an empty `BusFrames` policy. A string search
alone could falsely qualify the retained receive path. The clean local
TMP1x2 checkout remained at `0d5b1ab`. Its firmware identity check
does not establish these TMP11x capabilities. This slice changes no
register actions or silicon assumptions.

For `hil-runner-v2`, the [checker](../../tools/check_firmware_image.py)
uses the [shared image definitions](../../tools/hil_tmp11x_images.py)
for the 13 jobs and five v1 ELF exceptions. Protocol 2 requires independent
job and class selection at creation and first import. The
[linked declaration](../firmware-cli-handoff.md#protocol-2-receipts)
binds both files to the same job, mask, rate and classes. The
[flash checker](../../tools/check_fixture_flash.py) validates the same
bytes it hashed. The [serial runner](../../tools/hil_tmp11x_serial.py)
checks the BIN and enforces image classes before port open, then checks
the classes again before bootstrap. V1 verified reset retains its
volatile-cycle route and the named reset grant. No image grants an action.
The [inventory](../accepted-images.json) remains unchanged.

Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0. Repeated the two
[Release build commands](#unverified-addressed-reset) above, including the
header checks. Added the image suite to the focused test selection.

```powershell
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|trigger_cpp|unverified_reset_cpp|reset_outcomes_cpp|reset_cpp|configuration_jobs_cpp|adoption_cpp|programming_cpp|power_on_image_cpp|firmware_image_regressions)$' --output-on-failure --no-tests=error
```

| Focused check | Result |
| --- | --- |
| Release commands above | 17 executable targets and header checks built. 24/24 passed. Logs under `build/p61/inventory-{build,headers,ctest}.log`. |
| `python -B tools/test_check_firmware_image.py` | 12 passed. All 52 v1 rows checked, four with trace. Synthetic v2 tests cover missing and conflicting declarations, protocol substitution, mismatched job settings or classes, first import, a mixed inventory and flash manifest refusal. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 70 and 48 passed. Narrow v2 classes block disallowed actions even with a matching grant. The reset replay now uses a synthetic BIN and inventory through the real image selector. |
| `python -B build/p61/inventory-v2/checked-replay.py`, `python -B build/p61/inventory-v2/history.py` | Replayed the [earlier checks](#receipt-import) in a separate directory. All 13 stage 60 receipts matched byte for byte. Seven historical S3 imports matched, including two records extracted from the inventory. No new firmware links. |
| `python -B tools/check_fixture_flash.py <dir> <backend> <profile> 47de01bbf27e56115a9bc16c66d6ec6cc711f695` | Four archived Arduino and IDF address and bench sets under `build/p69/ci-47de01b` passed. Digests in `build/p61/inventory-v2/flash.log`. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version`, `python -B tools/check_doxygen.py` | 14 pinned PDF hashes matched. Managed PlatformIO 6.2.0. Doxygen 1.13.2 passed 140 pages, anchors and local links. |
| `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | Six-model ledger, 35 ledger regressions and nine package regressions passed. |
| `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | 70 stages, 40 regressions and whitespace passed. |

## Ordinary board profiles

The previous request matched all 17 paths and the subject of
`a69aa6602c9c619a3bddec1852f43fb0d217f687` over `46eedfa`. Wrapper
receipt `20261215-015730-native-54108` passed 57/57 on those edits.
The run log records commit at 01:58:52 and main equal to origin/main at
01:58:55 Prague time. No deferred changes. This checkpoint covers edits
over `a69aa66`. The clean TMP1x2 checkout remained at `0d5b1ab`. Its
runner's firmware identity check has no equivalent of the TMP11x route
declaration. No register encodings, timing assumptions or TI facts changed.

The new [ordinary profile](../../examples/common/ObservationProfile.h)
provides protocol 2, the target string, mask, bus rate and five disabled
adapter permissions. The target passed to the CLI keeps the declaration
in the linked application. [Wire](../../examples/arduino/main.cpp) and
[native IDF](../../examples/esp_idf/basic/main/main.cpp) publish the
address mask only after a successful bus-silent bind. Trace still requires
a working live clock. The [Arduino workflow](../../.github/workflows/ci.yml)
and [IDF jobs](../../scripts/ci_idf.py) select the job name and declare
the [five classes](../firmware-cli-handoff.md#protocol-2-receipts).
Neither enables retained TEMP, NVM, scratch or segment operations.

The first [CLI test](../../test/cli/operations.cpp) stopped adoption with
`WORK_LIMIT` because its fake clock was fixed. Enabled the same clock
advance as the existing v2 adoption tests. The single-test rerun and
combined run passed. The local link comparison script initially shadowed
Python's `inspect` module. Renaming it to `check_links.py` resolved the
import. All local scripts and logs below are under `build/p61/boards`.

### Edited-source links

Used the [stage 58 build commands](prompt_58.md#esp-idf-links) with the
[stage 59 caches](prompt_59.md#firmware-evidence), adding
`TMP11X_CLI_PROFILE` and using separate output directories. Older receipts
remained untouched. The logs record both toolchains using GCC 14.2.0.

| Command from checkout root | Evidence |
| --- | --- |
| `.\build\p61\boards\arduino.ps1` | `.\scripts\pio.cmd run -e $e -j 6 -c build/p58/local.ini` with `PLATFORMIO_BUILD_DIR=$PWD/build/p61/boards/arduino-$t-$variant` and `PLATFORMIO_BUILD_SRC_FLAGS="-DTMP11X_CLI_PROFILE=$variant -DTMP11X_SCL_HZ=$hz -DTMP11X_ADDRESS=$address -DTMP11X_SECOND_SENSOR=$second"`. Seven links passed. Managed PlatformIO 6.2.0 and Arduino 3.3.11. The offline dependency refresh could not open the shared uv cache. Installed esptool 5.3.0 produced the images. |
| `.\build\p61\boards\idf.ps1` | Activated ESP-IDF 5.5.5 at `b774170ff46c393eeb5e495ea37936038d3f4f4f`. Used `idf.py -C examples/esp_idf/basic -B build/p61/boards/idf-$t-$variant -D IDF_TARGET=$t -D TMP11X_ADDRESS=$address -D TMP11X_SECOND_SENSOR=$second -D TMP11X_SCL_HZ=$hz -D TMP11X_CLI_PROFILE=$variant build`, adding the job's fixture defaults for S3 address and bench. All six CLI links passed. |
| `python -B build/p61/boards/check_links.py` | Parsed YAML, checked Bash syntax, expanded Arduino commands and captured IDF checker arguments. Matched all 13 real ELF, map and BIN sets against job settings and linked declarations using the actual dirty stamp. Wrong profile, protocol 1 and added retained TEMP failed on each. Digests in `inspect.log`. |

The production checker rejected all 13 builds with the clean revision
selector. **No receipts published.** The next clean build must produce
and reimport the receipts, with separate flash verification for S3.

### Host verification

Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0.

| Command | Result |
| --- | --- |
| [Both Release builds](#unverified-addressed-reset) and [24-test command](#protocol-2-image-admission) | 17 executable targets and header checks built. 24/24 passed. Logs `release.log`, `headers.log`, `ctest.log` and `operations-first.log`. Checked linked field order, v1 envelope refusal, v2 bootstrap, bus settings and zero extra transfers for disabled routes. |
| `python -B tools/test_check_firmware_image.py`, `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 13, 70 and 48 passed. Synthetic ordinary receipt creation and first import checked wrong backend and profile selectors, trigger, both reset paths, guarded trace and retained TEMP refusal. All 52 accepted v1 rows remain unchanged. |
| `python -B tools/check_fixture_flash.py <dir> <backend> <profile> 47de01bbf27e56115a9bc16c66d6ec6cc711f695` | All four archived S3 address and bench flash sets under `build/p69/ci-47de01b` passed. |
| `python -B test/test_hil_trace_sweep.py build/p61/host/tmp11x_cli_fixture.exe --closure-bin <archived-IDF-S3-bench-BIN> TraceSweep.test_primary_closure` | Stage 69 v1 runner admission and trace rehearsal passed over host pipes. No ESP32 execution or hardware access. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned hashes, managed Core, six models, 35 ledger regressions and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2, 70 stages and whitespace passed. |

## Retained TEMP board profiles

The previous subject and 21 paths matched
`44ce630e3bc74fde48b672267b62369e8c009020` over `a69aa66`. Wrapper
receipt `20261215-021321-native-36364` passed 57/57 on those edits.
The run log records commit at 02:14:46 and main equal to origin/main
at 02:14:49 Prague time. No deferred changes.

### Clean ordinary receipts

Before editing the board inputs, archived the earlier logs under
`build/p61/boards/dirty-a69aa66` and reran the [two link scripts](#edited-source-links)
at `44ce630`. Seven Arduino and six native IDF builds passed.
`python -B build/p61/boards/clean_links.py` expanded the link jobs and
ran the [production and import commands](../firmware-cli-handoff.md#protocol-2-receipts)
with independent selectors. Each application passed checks of its clean
stamp, ELF, BIN, map and classes. The 13 records in
`build/p61/boards/clean-44ce630.json` have combined file SHA-256
`0f4fb09c6ca693831928bb92e78b94ba6b84584640ac574d7f4330217fef2568`.
The helper copied the pinned Arduino OTA boot data and ran
`python -B tools/check_fixture_flash.py <dir> <backend> <profile> <sha>`
with `--record` then without it for S3 address and bench on both backends.
All four passed. See `build/p61/boards/clean-links.log`. These local
receipts did not change the [accepted inventory](../accepted-images.json).

### Direct receive opt-in

Edits over `44ce630` add two [S3 builds](../firmware-cli-handoff.md#protocol-2-receipts)
for the existing direct `0x4B`, 100 kHz setup. Rechecked the selected
pointer, MSB-first order and DATA_READY clearing in SBOS740A pp.19–22,26,
SNOSD82D pp.20–23,27 and SNIS236 pp.22–25,34. Pointer continuity across
STOP still needs stage 64 physical evidence. The clean TMP1x2 checkout
at `0d5b1ab` checks firmware identity. That cannot establish physical
unit or pointer continuity.

The [profile](../../examples/common/ObservationProfile.h) derives the
linked class and adapter permission together. The [Wire](../../examples/arduino/main.cpp)
HAL and [IDF](../../examples/esp_idf/basic/main/main.cpp) master use the
existing receive path. Both set `RETAINED_TEMP_ONLY` at binding.
The ordinary jobs still disable all five optional permissions. The
[inventory](../../tools/hil_tmp11x_images.py) rejects either swapping the
two 100 kHz profiles or adding the class to an ordinary job, even if a
synthetic declaration agrees. Neither successful admission nor a live
capability replaces the exclusive observation grant.

The following checks use `build/p61/retained` for logs and firmware,
Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0.

| Command | Result |
| --- | --- |
| `.\build\p61\retained\arduino.ps1`, `.\build\p61\retained\idf.ps1` | Repeated the [link commands](#edited-source-links) in this directory for S3 `address` and `retained` with address 0x4B, second 0 and 100000 Hz. Four links passed using Arduino 3.3.11 and IDF 5.5.5. Managed PlatformIO 6.2.0 again used installed esptool 5.3.0 after the offline refresh lacked access to the shared uv cache. |
| `python -B build/p61/retained/check_links.py` | Checked Bash syntax and selectors for 15 CLI jobs. The four linked BINs and ELFs matched the expected declarations and dirty stamp. Wrong profile, protocol or retained class failed. Production refused all four dirty images. Digests in `links.log`. |
| [Both Release builds](#unverified-addressed-reset) and [24 focused tests](#protocol-2-image-admission) | 17 targets, header checks and 24/24 passed. The [CLI](../../test/cli/operations.cpp) checked live caps on the host, a two-byte receive and forbidden routes. [Wire](../../test/test_arduino_wire.cpp) and [IDF](../../test/test_idf_adapter.cpp) installed the profile callbacks over test doubles. Wrong address, length, ARA and protected writes made no transfer. Short receives and timeouts counted once per attempt and retired the transport. |
| `python -B tools/test_check_firmware_image.py`, `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 14, 70 and 48 passed. Includes v1 refusal, independent job selectors, synthetic IDF flash sets and rejection before port open. Rechecked all 52 v1 records, 13 clean v2 records and the four S3 sets at each of `44ce630` and `47de01b`. All eight refused the retained selector. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned hashes, managed Core, six models, 35 ledger regressions and nine package regressions passed. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_fixture.exe --library 1.0.0 --protocol 2 --retained-temp adopt continuous 0 1 0 0 alert low threshold unmanaged` | Host TMP117 at 0x48 passed. After the ordinary read, combined reads and pointer writes stayed at seven, data writes stayed at zero and retained attempts rose from zero to one. See `fixture.log`. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages, anchors and local links. All 70 stages, 40 regressions and whitespace passed. |

## Dedicated locked scratch

The previous subject and 28 paths matched
`3954ae74058521e538f6918a778db9f3fd40d629` over `44ce630`. Wrapper
receipt `20261215-023211-native-53020` passed 57/57 on those edits.
The run log records commit at 02:33:37 and main equal to origin/main
at 02:33:40 Prague time. No deferred changes.

### Clean retained receipts

Archived logs in `build/p61/retained/dirty-44ce630`. At clean `3954ae7`,
reran `.\build\p61\retained\arduino.ps1` and `.\build\p61\retained\idf.ps1`
as above. Both S3 address and retained profiles linked on each backend.
`python -B build/p61/retained/clean_links.py` checked all 15 job selectors,
produced the four [v2 receipts](../firmware-cli-handoff.md#protocol-2-receipts)
and imported each using independent selectors. It ran
`python -B tools/check_fixture_flash.py <dir> <backend> <profile> <sha>`
with `--record`, then without it. All four flash sets passed.
The separate `build/p61/retained/clean-3954ae7.json` has SHA-256
`2f5f75d6b07656d1ecae4a30fb4c37686e4f2b00dd76853da402b75f75c9664b`.
See `clean-links.log` beside it. The [accepted inventory](../accepted-images.json)
still holds 52 v1 records including four with trace.

### Source and behavior

Rechecked SBOS740A pp.17,24,29–31, SNOSD82D pp.18,25,30–32 and
SNIS236 pp.20,32,37–39. Locked writes affect volatile shadows. The
TMP117 and TMP119 maps reserve 07 hex for OFFSET despite the overview's
four-word claim. The [one-based map](../variants.md#eeprom-shadow-and-traceability)
and unknown provenance still apply. The clean local TMP1x2 checkout at
`0d5b1ab` rejects firmware restarts. Firmware identity cannot prove
physical unit continuity or authorize a write.

On edits over `3954ae7`, [dedicated firmware](../../examples/common/ObservationProfile.h)
and a separate host target compile the [grammar](../../examples/common/Tmp11xCli.cpp)
and [dispatch](../../examples/common/CliOperations.cpp). Only
`i2cScratchWrite` is enabled among optional transfers. Ordinary and
retained builds exclude the command. The CLI reports the
[driver's original words](../../src/Scratch.cpp), final guard, operation
status and callback status separately. No programming session, unlock,
reload, restore, retry or NVM debit.

The [serial gate](../../tools/hil_tmp11x_serial.py) binds one exact
index and value in addition to observation, volatile, exclusive and
traceability-loss authority. The [runner](../../tools/hil_tmp11x_scratch.py)
requires the dedicated image classes and live capability on serial.
It saves all words before dispatch, rechecks holds, image and grant,
and compares the driver's original rows and a separate readback.
Keep an ambiguous write failed even if the requested word appears.
See the [protocol](../cli-protocol.md#locked-scratch-write) and
[campaign](../testing.md#locked-scratch-campaign).

### Focused checks

Reused the [Release configuration](#compiled-fixture-framing) with
CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Logs and new board
outputs are in `build/p61/scratch`. The initial serial fault test
selected a data row instead of EEPROM_UL. Corrected its injection
position and repeated the replay and combined tests.

```powershell
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_trigger_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_reset_test tmp11x_configuration_jobs_test tmp11x_adoption_test tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_cli_dedicated_fixture tmp11x_cli_scratch_test
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_header_checks
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|trigger_cpp|unverified_reset_cpp|reset_outcomes_cpp|reset_cpp|configuration_jobs_cpp|adoption_cpp|programming_cpp|power_on_image_cpp|firmware_image_regressions|scratch_cpp|cli_scratch_cpp|hil_runner_scratch)$' --output-on-failure --no-tests=error
```

| Check | Result |
| --- | --- |
| Release commands above | 20 targets, headers and 27/27 tests passed. [CLI traces](../../test/cli/scratch.cpp) cover every mapped word, absent consent, conflicting owners, changed ID, guard order, a refused START, a late ACK and a timeout with effect. [Pipe tests](../../test/cli/test_scratch.py) check both golden exchanges, all 20 model/index combinations and every short-read position on TMP117. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B tools/test_check_firmware_image.py` | 70, 50 and 15 passed. JSON, key-value and reviewed prose checked. Withdrawn originals, changed interpretations, image changes, counter saturation, a busy preimage and absent live capability stopped dispatch. Replays rejected inconsistent originals, a bad guard, a hidden write, changed neighbors and false callback evidence. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p61/host/tmp11x_cli_dedicated_fixture.exe --library 1.0.0 --protocol 2 scratch-write 3 42330 acknowledge-traceability-loss` | TMP117 word 3 at 08 hex changed from 17476 to 42330. Fifteen combined reads and one data write. The documented dry-run also passed. |
| `.\build\p61\scratch\arduino.ps1`, `.\build\p61\scratch\idf.ps1` | Repeated the [board commands](#edited-source-links) in this directory for S3 `address`, `retained` and `dedicated`, address 0x4B, second 0 and 100000 Hz. Arduino flags add `-DTMP11X_CLI_DEDICATED=1` for dedicated and 0 otherwise. IDF selects the definition in CMake. Six links passed on Arduino 3.3.11 and IDF 5.5.5. Managed PlatformIO 6.2.0 used installed esptool 5.3.0 after offline refresh lacked access to the shared uv cache. |
| `python -B build/p61/scratch/check_links.py` | Verified Bash syntax and selectors for 17 CLI jobs. All six linked declarations, ELF/BIN checks and scratch grammar checks passed. Wrong profile, protocol and retained class failed. Production refused all six dirty images. Digests in `links.log`. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned hashes, six-model ledger, 35 ledger regressions and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 verified 140 pages and local links. All 70 stages, 40 promptset regressions and whitespace passed. |

## Per-unit programming budget

The previous subject and 43 paths matched
`f7137385bd421d12b0719f4907a57b5edf202b6a` over `3954ae7`. Wrapper
receipt `20261215-030531-native-64224` passed 59/59 on those edits.
The run log records commit at 03:07:00 and main equal to origin/main
at 03:07:03 Prague time. No deferred changes.

### Clean dedicated receipts

Saved 24 logs in `build/p61/scratch/dirty-3954ae7`. Before editing,
repeated `.\build\p61\scratch\arduino.ps1` and
`.\build\p61\scratch\idf.ps1` at clean `f713738`. The first shell treated
the managed executable banner on stderr as a terminating error. Running
the script with normal PowerShell error handling passed all three
Arduino links. All three native IDF links passed too.

`python -B build/p61/scratch/clean_links.py` checked 17 CLI job selectors
and produced the six direct S3 receipts for `address`, `retained` and
`dedicated`. Each passed [independent import](../firmware-cli-handoff.md#protocol-2-receipts)
and `python -B tools/check_fixture_flash.py <dir> <backend> <profile> <sha>`
with `--record`, then without it. See `build/p61/scratch/clean-links.log`.
The separate `clean-f713738.json` in that directory has SHA-256
`bba21a9b2d88530e8aa8c5bfcb42f91cc348d5bac45f57d4dc54a5866fce30aa`.
The [accepted inventory](../accepted-images.json) retains all 52 v1
records including four with trace. No flash or serial access.

### Ledger and scope

Rechecked the [pinned tables](../reference/manifest.json) in SBOS740A
pp.6,17,24,29, SNOSD82D pp.7,18,25,30 and SNIS236 pp.8,20,32,37.
All give 1,000 writes minimum and 50,000 typical without defining the
scope. The [owner policy](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
tracks the device total and uses per-location ceilings. All mapped data
words remain protected despite the sparse TMP117/TMP119 map. The clean
local TMP1x2 checkout at `0d5b1ab` treats firmware restart as lost
session state. Its firmware identity cannot identify a physical unit.

On edits over `f713738`, [grant checks](../../tools/hil_tmp11x_serial.py)
bind the owner's label to scratch and the [offline programming estimate](../testing.md#programming-budget).
The estimate checks both exact word lists, ceilings, exclusive access,
observation, nonvolatile and power-cycle authority, plus traceability
loss for any data pointer. Scratch consumes no cycles.

The [ledger](../../tools/hil_tmp11x_budget.py) stores a complete preimage
and both charges under an exclusive lock before returning a visit ID.
Publication uses the existing flushed and synced temporary file and atomic
replacement. POSIX also syncs the directory. Host power-loss durability
on Windows remains unmeasured. Both sessions retain their ID, shadow and
setting words around the reload, plus issued, skipped, failed and ambiguous
masks. A matching image cannot refund a possible write. Missing evidence
keeps the unit on hold. The ledger contains no driver pointers or authority
to resume writes. The owner must protect one authoritative copy.

### Budget checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Logs are in
`build/p61/budget`. The first direct test found a name collision with the
serial byte budget in `execute`. Renamed the module import and repeated
the CLI subprocess and registered tests.

```powershell
cmake -S . -B build/p61/host -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_trigger_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_reset_test tmp11x_configuration_jobs_test tmp11x_adoption_test tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_cli_dedicated_fixture tmp11x_cli_scratch_test
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_header_checks
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|trigger_cpp|unverified_reset_cpp|reset_outcomes_cpp|reset_cpp|configuration_jobs_cpp|adoption_cpp|programming_cpp|power_on_image_cpp|firmware_image_regressions|scratch_cpp|cli_scratch_cpp|hil_runner_scratch|hil_runner_budget)$' --output-on-failure --no-tests=error
```

| Check | Result |
| --- | --- |
| Release commands above | 20 targets and header checks passed. Both runs passed 28/28, including the new `hil_runner_budget` suite. Final run 75.83 s in `ctest-final.log`. |
| `python -B test/test_hil_budget.py -v` | [14 tests](../../test/test_hil_budget.py) passed. Two spawned processes competed for one unit. One reserved and exited abruptly. The other was refused. Restart, fixture moves, changed ID words, early exhaustion, a lost ACK, verified skips, failed sync or replace, stale lock, mismatched reload and understated history all retained the required charges or hold. |
| [Budget example](../testing.md#programming-budget) | With a synthetic host scope on stdin, the command reported seven historical charges and two requested cycles each at pointers 2 and 3. `reserved=false`, ledger bytes unchanged. See `example.log`. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B tools/test_check_firmware_image.py` | 70, 50 and 15 passed. Scratch requires the named unit in JSON, key-value and reviewed prose. Replayed serial evidence retains the unit with the preimage. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned hashes, managed PlatformIO 6.2.0, six models, 35 ledger regressions and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 verified 140 pages and local links. All 70 stages, 40 regressions and whitespace passed. |

## Host PROGRAM jobs

Continued from `2c07633834cd8958670efafd39d90a8b21f7b458` over
`f713738`. The subject and all 18 paths matched the prior budget request.
Wrapper receipt `20261215-032213-native-14440` passed 60/60 before commit.
The run log recorded the commit at 03:23:33 and main equal to origin/main
at 03:23:37 Prague time on 2026-12-15.

Rechecked SBOS740A pp. 17–18, 24, 29, SNOSD82D pp. 18–19, 25, 30 and
SNIS236 pp. 20–21, 32, 37 against the pinned PDFs. The [driver](../../src/Programming.cpp)
owns shutdown verification, EUN, the initial wait and BUSY polling.
Seven milliseconds is typical. An idle observation cannot verify the
stored value. Retained the [model maps](../feature-coverage.md) for
pointer 7 and unknown factory contents. The read-only TMP1x2 checkout
at `0d5b1ab` also loses live state across restart. Neither raw ID nor
a saved status pointer establishes continuity.

Only `tmp11x_cli_program_fixture` exposes the [host PROGRAM commands](../cli-protocol.md#host-program-job)
on v2. The CLI passes a typed request to `startProgram`. Admission requires
manual mode and nonvolatile consent. Mapped data also requires explicit
traceability-loss consent. Each confirmed step checks the active token
from this CLI and polls at most one transfer. Automatic service and generic
steps cannot advance PROGRAM. Cancellation and result retrieval remain
bus-silent.

The result includes the operation row, the observed prefix of original
ID, data and guard words, all selected targets, the six location masks,
unlock outcome and idle and reload evidence. The [successful exchange](../../test/cli/program.golden)
and [short idle read](../../test/cli/program-fault.golden) both issued
pointers 2 and 8. The latter completed only pointer 2. Neither establishes
stored contents. The host arming mask constrains fake callbacks only.

### PROGRAM checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Logs are under
`build/p61/program`. Corrected an optional fake image access in the first
test build. The data-only TMP116 offset case then exposed an incorrect
test expectation. The existing model gate returns UNSUPPORTED. Checked
the source, corrected the assertion and repeated the focused suite.

```powershell
cmake -S . -B build/p61/host -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_trigger_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_reset_test tmp11x_configuration_jobs_test tmp11x_adoption_test tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_cli_dedicated_fixture tmp11x_cli_scratch_test tmp11x_cli_program_fixture tmp11x_cli_program_test
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_header_checks
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|trigger_cpp|unverified_reset_cpp|reset_outcomes_cpp|reset_cpp|configuration_jobs_cpp|adoption_cpp|programming_cpp|power_on_image_cpp|firmware_image_regressions|scratch_cpp|cli_scratch_cpp|hil_runner_scratch|hil_runner_budget|cli_program_cpp|cli_program_golden)$' --output-on-failure --no-tests=error
```

| Check | Result |
| --- | --- |
| Release commands above | 22 targets and header checks passed. 30/30 tests passed in 77.43 s in `ctest-final.log`. |
| [Six-model CLI tests](../../test/cli/program.cpp) and [fixture replay](../../test/cli/test_program.py) | Both registered tests passed. Checked confirmation, mask and offset refusals, external jobs, full plans, qualified skips, short originals, failed shutdown verification, refusal before START, lost ACK, cancellation and timeout. Ordinary, retained and scratch-only fixtures refused PROGRAM with zero transfers. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | 70, 50, 14 and 16 tests passed. The image checker rejects PROGRAM grammar even with a dedicated scratch declaration. |
| `.\build\p61\program\arduino.ps1`, `.\build\p61\program\idf.ps1` | Repeated the [board commands](#edited-source-links) in this directory for S3 `address`, `retained` and `dedicated`, address 0x4B, second 0 and 100000 Hz. Arduino sets `TMP11X_CLI_DEDICATED` to 1 only for dedicated. IDF selects it in CMake. Six links passed on Arduino 3.3.11 and IDF 5.5.5. Managed PlatformIO 6.2.0 used installed esptool 5.3.0 after offline refresh lacked access to the shared uv cache. |
| `python -B build/p61/program/check_links.py` | Checked Bash syntax and selectors for 17 CLI jobs. All six S3 ELF/BIN pairs matched the declared classes and lacked PROGRAM step and confirmation strings. Wrong profile, protocol and retained class failed. Production refused all six dirty images. Digests in `links.log`. No new receipts or changes to the 52 accepted v1 rows. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned hashes, six model maps, 35 ledger regressions and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 verified 140 pages and local links. All 70 stages and 40 regressions passed. Checked whitespace on tracked edits and the five new test files. |

## PROGRAM runner rehearsal

Continued from `79ef7fda562c915d29ff661d3db89dba44489ee4` over
`2c07633`. The previous subject and 29 paths matched the request.
Wrapper receipt `20261215-034100-native-40600` passed 62/62 before commit.
The run log recorded the commit at 03:42:29 and main equal to origin/main
at 03:42:32 Prague time on 2026-12-15.

### Clean S3 links

Saved 26 logs under `build/p61/program/dirty-2c07633`. Repeated
`.\build\p61\program\arduino.ps1` and `.\build\p61\program\idf.ps1`
in separate shells at clean `79ef7fd` with the [same settings](#program-checks).
All six builds linked. The managed PlatformIO 6.2.0 offline refresh lacked
access to the shared uv cache. Installed esptool 5.3.0 produced the images.

`python -B build/p61/program/clean_links.py` checked 17 CLI job selectors
and six linked declarations. Each S3 `address`, `retained` and `dedicated`
ELF/BIN pair excluded PROGRAM. Both backends passed [independent receipt
import](../firmware-cli-handoff.md#protocol-2-receipts) and
`python -B tools/check_fixture_flash.py <dir> <backend> <profile> <sha>`
with `--record`, then without it. See `build/p61/program/clean-links.log`.
The separate `clean-79ef7fd.json` there has SHA-256
`012a1a21aaea3d55093a112440f9d111f11af04151ae5d0c95f6e9a5df1e876a`.
The [accepted inventory](../accepted-images.json) retains 52 v1 records
including four with trace. No fixture access.

### Host dispatch and review

Rechecked SBOS740A pp. 6, 17–18, 24, 29, SNOSD82D pp. 7, 18–19, 25, 30
and SNIS236 pp. 8, 20–21, 32, 37. The 7 ms programming time is typical,
BUSY must clear, and only TMP116/N maps data at pointer 7. The 1,000-write
minimum gives no per-location scope. The owner's grant supplies ceilings.
The clean TMP1x2 checkout at `0d5b1ab` still treats a restart as lost
session state. The runner retains the hold on transport loss.

The [native rehearsal](../testing.md#programming-rehearsal) uses a new
fake in shutdown so the captured CONFIG can be restored. It checks the
selected unit, route, model, protocol, callbacks and original words.
The [runner](../../tools/hil_tmp11x_program.py) translates both raw word
lists to typed selections and reserves both sessions before admission.
Each confirmed poll checks the grant and reservation again. Counter
deltas must match the prefix of the fixed-clock fake's transfer sequence.
The original scan, operation status, location masks and idle evidence
are checked separately. Neither simulated success nor a late reply
closes the visit. There is no serial dispatch or ledger resumption.

Two parallel read-only reviews examined the edits over `79ef7fd`.
I reproduced the safety review's inverted THERM pair at pointers 2
and 3. It had passed the grant check and reached reservation before
driver rejection. Both profiles now pass through `candidate_settings`
before enrollment. I checked the evidence review's three findings
against [PROGRAM dispatch](../../src/Programming.cpp), [operation tracking](../../src/Operations.cpp)
and the compiled fixture. The checker now verifies the idle interval
even after partial completion, verifies CONFIG flag loss on a short
shutdown read and rejects a refusal at the next location without prior
idle proof. The [regressions](../../test/test_hil_program.py) cover all
four cases. These reviews cover this slice only.

### Dispatch checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Logs are under
`build/p61/dispatch`.

```powershell
cmake -S . -B build/p61/host -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_trigger_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_reset_test tmp11x_configuration_jobs_test tmp11x_adoption_test tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_cli_dedicated_fixture tmp11x_cli_scratch_test tmp11x_cli_program_fixture tmp11x_cli_program_test
cmake --build build/p61/host --config Release --parallel 6 --target tmp11x_header_checks
ctest --test-dir build/p61/host -C Release -j 3 -R '^(cli_parser_cpp|cli_operations_cpp|cli_trace_cpp|cli_golden|hil_runner_fixture|hil_runner_unit|hil_runner_serial|hil_runner_trial|hil_runner_campaigns|hil_runner_trace_sweep|sync_api_cpp|register_transport_cpp|arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|trigger_cpp|unverified_reset_cpp|reset_outcomes_cpp|reset_cpp|configuration_jobs_cpp|adoption_cpp|programming_cpp|power_on_image_cpp|firmware_image_regressions|scratch_cpp|cli_scratch_cpp|hil_runner_scratch|hil_runner_budget|cli_program_cpp|cli_program_golden|hil_runner_program)$' --output-on-failure --no-tests=error
```

| Check | Result |
| --- | --- |
| Release commands above | 22 targets and header checks passed. 31/31 passed in 105.44 s in `ctest-final.log`. The registered `hil_runner_program` suite ran 12 tests including all six models, three grant formats, changed scope, lost reply, counter and result corruption. |
| [Documented rehearsal](../testing.md#programming-rehearsal) | Used the synthetic scope on stdin with `build/p61/host/tmp11x_cli_program_fixture.exe`. The run under `example-complete` had 19 reads, four writes and mask 260 completed. At `--cancel-after-steps 11`, `example-cancel` retained issued and failed mask 4 with no completion. Both visits remain open. |
| `python -B build/p61/dispatch/matrix.py` | Exercised 75 deadlines (1–75 ms), cancellation after 0–26 steps and short reads 10–19. The first run exposed six false rejections. An expiry can name the next original before a callback, and expiry during publication can preserve timely idle. After correction all 112 histories validated in `matrix-final.log`, including 68 timeouts, 26 cancellations and ten short transfers. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | 70, 50, 14 and 16 passed. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned hashes, six model maps, 35 ledger regressions and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 verified 140 pages and local links. All 70 stages and 40 regressions passed. Checked Python 3.10 syntax with `ast.parse` and whitespace on tracked edits and both new files. |

## Host reload and restoration

Continued on main from `f71feff4da826c45f2a43eb05ea79a97441abb51`
over `79ef7fd`. The previous subject and 20 paths matched the request.
Wrapper receipt `20261215-040137-native-49048` passed 63/63 on the
edits before commit. The run log recorded the commit at 04:03:21 and
main equal to origin/main at 04:03:24 Prague time on 2026-12-15.

Rechecked [SBOS740A](../reference/manifest.json) pp. 17–18, 24, 29,
SNOSD82D pp. 18–19, 25, 30 and SNIS236 pp. 20–21, 32, 37. The programming
sequence waits and checks BUSY. Reload verification still requires
independent startup timing, including on TMP116/N with conflicting BUSY
descriptions. Only those two models use pointer 7 for data. The clean
TMP1x2 checkout at `0d5b1ab` also stops on lost session state. The
rehearsal has no reconnect or resume path.

The [host commands](../cli-protocol.md#host-program-verification) require
the original token and exclusive ownership of the sole bound alias.
Only the fixture can simulate power cycling. It returns a request ID
for a separate call to `verifyProgrammingReload`. The driver supplies
the retained plan and checked, mismatched and partial readback evidence.
Neither verification nor the [fixture](../../test/cli/Fixture.h)
sends a reset. A match never rewrites the original operation outcome.

With [explicit restoration](../testing.md#programming-rehearsal), the
[runner](../../tools/hil_tmp11x_program.py) verifies the issued words
and complete startup image, reconciles the first result and takes a
fresh capture before consuming the reserved restoration. It checks the
second job, simulated reload and original stored words before closing.
The [ledger](../../tools/hil_tmp11x_budget.py) keeps each issued charge.
Jobs that skipped every word retain the boot witness and need no cycle.
The default command still stops after one job. All timing and counter
expectations here apply to the fixed-clock fake.

### Scoped review

Two independent read-only reviews ran in parallel on the edits over
`f71feff`. I checked five findings against the diff and driver behavior.

- A changed compatible ID between idle and cycle reached the power hook.
  The new [CLI regression](../../test/cli/program.cpp) failed before the
  fix. The hook now rejects conflicting identity evidence.
- A short read stopped the fake's commissioning gate but left its
  shutdown callback armed. After a later explicit verification, a second
  shutdown could reach the fake's forbidden-frame exception. The fixture
  now disarms that callback on read failure. The regression checks
  I2C_NOT_STARTED with no further writes.
- A republished prior charge passed the previous reservation check.
  Recomputing historical cost under lock now rejects changed spending
  and ceilings insufficient for both sessions.
- The runner accepted guard tick 250 before the last idle read at 260.
  It now checks the wrap-safe idle and startup intervals.
- A null CONFIG tick or asserted THERM HIGH for raw 2044 also passed.
  Reload validation checks the timestamp, source and THERM state. Only
  PROGRAM checks allow CONFIG source 9. The original observation
  campaigns keep their existing source ranges and zero-write checks.

### Restoration checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Logs and
disposable evidence are under `build/p61/finish`.

| Check | Result |
| --- | --- |
| [Dispatch commands](#dispatch-checks) with the same Release directory, targets, headers and CTest filter | 22 targets and header checks passed. 31/31 passed before and after the fixes. Final run 95.84 s in `ctest-final.log`. Includes [17 runner tests](../../test/test_hil_program.py), six-model CLI tests and three golden exchanges. |
| [Example](../testing.md#programming-rehearsal) with `--restore-after-reload`, `build/p61/host/tmp11x_cli_program_fixture.exe` and the synthetic scope on stdin | 66 reads and eight writes, with both reloads verified, two charges each for pointers 2 and 8 and a closed visit. Saved the final result and ledger under `example`. |
| `python -B build/p61/finish/reads.py`, `python -B build/p61/dispatch/matrix.py` | Injected a short read at each index 10–66 of the paired example. All 57 stopped with both debits held. Repeated the 112 single-job deadline, cancellation and short-read cases. See `reads-final.log` and `dispatch-final.log`. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | 70, 50, 15 and 16 passed. Changed grants, damaged reservations, a lost cycle reply, inconsistent masks, readback and guard evidence stopped dependent work. |
| `.\build\p61\finish\arduino.ps1`, `.\build\p61\finish\idf.ps1`, `python -B build/p61/finish/check_links.py` | Repeated [the S3 profiles and flags](#program-checks) in the new directory. Managed PlatformIO 6.2.0 used installed esptool 5.3.0 after offline refresh lacked access to the shared uv cache. Arduino 3.3.11 and IDF 5.5.5 linked all six profiles. Checked 17 job selectors and six sets of linked declarations and grammar exclusions. Dirty receipts rejected. Digests in `check_links.log`. |
| `python -B tools/check_fixture_flash.py <dir> <backend> <profile> <sha>` | The [six clean S3 sets](#clean-s3-links) at `79ef7fd` still passed with the extended grammar exclusions. All 52 accepted v1 rows remain unchanged, including four with trace. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned hashes, six model maps, 35 ledger regressions and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 verified 140 pages and local links. All 70 stages and 40 regressions passed. Checked Python 3.10 syntax, tracked whitespace and the new partial-read golden file. |

## Host write journal

Continued on main from `56b43209c8511e7ecc30f8307fb7c00fc5bbbcc7`.
The subject and 36 paths matched the request over `f71feff`. Wrapper
receipt `20261215-043254-native-28108` passed 63/63 before commit.
The run log recorded the commit at 04:34:30 and main equal to
origin/main at 04:34:34 Prague time on 2026-12-15.

### Clean firmware evidence

Repeated the [S3 builds](#program-checks) from clean `56b4320` with
`.\build\p61\journal\arduino.ps1` and `.\build\p61\journal\idf.ps1`.
Managed PlatformIO 6.2.0 used installed esptool 5.3.0 after the offline
refresh lacked access to the shared uv cache. Arduino 3.3.11 and IDF
5.5.5 linked the address, retained and dedicated profiles.

`python -B build/p61/journal/clean_links.py` checked 17 workflow selectors,
verified all six ELF/BIN declarations and excluded the PROGRAM step,
confirmation and three finish commands. Independent receipt import and
`python -B tools/check_fixture_flash.py <dir> <backend> <profile> <sha>`
with `--record`, then without it, passed for each set. See
`build/p61/journal/clean-links.log` and the separate `clean-56b4320.json`
with SHA-256 `990a0a3cf1f1bf1bffb131436dd0908437eb27d2624ce57a8644c92b25f049ac`.
All 52 [accepted v1 records](../accepted-images.json) remain unchanged,
including the four with trace. No fixture access.

### Evidence across interruption

Rechecked the [TI pages and sibling restart behavior](#host-dispatch-and-review)
and the [commissioning contract](../api-contracts.md#commissioning-job-evidence).
The [runner](../../tools/hil_tmp11x_program.py) uses the known transfer
order only on the manual fixed-clock fake. It publishes the possible
write under the [ledger lock](../../tools/hil_tmp11x_budget.py) before
sending the confirmed poll. The phase, session, token, request, step,
pointer, target and starting counters identify a possible location write.
Shutdown and unlock have separate entries. The runner records a reply
only after checking the counter delta.

The [example](../testing.md#programming-rehearsal) used requests 31 and
47 for pointers 2 and 8, then 97 and 113 to restore them. Both locations
reference the same qualified ID and shadow captures within each session.
Word 8 went from 17476 to 42330 and back. The two jobs and their checks
still used 66 reads and eight writes. No intermediate shadow reads were
added. The postimage stays unknown until a complete capture after reload.

The terminal record keeps typed targets, original observations and ticks,
identity group and revision validity, guard, unlock status, write tick,
operation outcome and all masks. A checked reload prefix survives loss
of the following full capture. A missing terminal cannot establish
complete history. The runner cannot import a prior visit or resume writes.
Digests detect inconsistencies and confer no authority or unit continuity.

### Journal review

Two independent read-only reviewers examined the accounting and dispatch
diffs in parallel. I reproduced all three findings before fixing them.

- A changed charge between the last check and reconciliation could close
  an understated visit. The [budget regression](../../test/test_hil_budget.py)
  failed before the fix. Every pending transition now checks the current
  charges under the same lock as publication.
- Applying selected targets could hide a changed preimage. Both altered
  THIGH cases failed the initial tests in `ctest-before-fixes.log`.
  The ledger now compares restoration targets with the original and the
  fresh restoration capture with the first verified postimage.
- Stale counters at steps 10 and 18 allowed the next location poll
  without its intent. At steps 11 and 19 they hid a write until the
  following poll. See `stale.log`. The runner now accepts a zero-transfer
  poll in progress only during the same established programming wait.

### Journal checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Logs below
are in `build/p61/journal`. The two [PROGRAM suites](../../test/test_hil_program.py)
share the fixture and retain the standard 120 s timeout per CTest.

| Check | Result |
| --- | --- |
| [Dispatch commands](#dispatch-checks) with `hil_runner_program_pair` added to the CTest filter | Release configuration, 22 targets and headers passed. Final run passed 32/32 in 111.22 s. See `ctest-final.log`. |
| `python -B test/test_hil_program.py build/p61/host/tmp11x_cli_program_fixture.exe` with `Program` and `ProgramPair` separately through CTest | 13 single-job and nine paired tests passed. Eight child exits immediately before send or after reply at both locations in both phases left the intent unresolved and both charges held. Swapping journals between two sessions with identical ID and shadows failed validation. All six models passed. |
| `python -B build/p61/journal/example.py` | Ran the documented example with `--restore-after-reload` and the synthetic grant on stdin. Checked the ledger, both phase images and counters, the inventory and Python 3.10 syntax. See `example.log` and `example/`. |
| `python -B build/p61/finish/reads.py` and `python -B build/p61/dispatch/matrix.py` | All 57 paired short reads retained both charges. The 112 single jobs returned 68 deadline expiries, 26 cancellations, ten short reads and eight successes. See `reads.log` and `matrix.log`. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | 70, 50, 16 and 16 tests passed. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned PDFs, six register maps, 35 ledger and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 verified 140 pages and local links. All 70 stages, 40 regressions and whitespace passed. |

## Host controller restart

Continued on main from `f4a55fdea7a99f570ffc87ec8e7e009ef721fa2f`.
The 15 paths and subject matched the previous request over `56b4320`.
Wrapper receipt `20261215-045100-native-65504` passed 64/64 before commit.
The run log recorded the commit at 04:53:16 and main equal to origin/main
at 04:53:19 Prague time on 2026-12-15.

Rechecked the [stage 60 contract](prompt_60.md#stage-61-integration-handoff),
[restart and idle rules](../api-contracts.md#commissioning-job-evidence),
SBOS740A pp. 17–18, 24, 29, SNOSD82D pp. 18–19, 25, 30 and SNIS236
pp. 20–21, 32, 37. The controller clock change supplies no wait or
reload evidence. Keep the programming interval and check BUSY on the
same chip. The clean TMP1x2 checkout at `0d5b1ab` treats an unexpected
restart as lost continuity. The runner retains that boundary.

### Controller and runner

The [fixed-clock fixture](../../test/cli/fixture.cpp) accepts one
[explicit controller replacement](../cli-protocol.md#host-controller-restart)
after result retrieval. Its supervisor keeps the bus, powered fake,
BUSY interval and gates. It unbinds the old owner, constructs a new
driver and starts the clock and counters at zero. The [new CLI](../../examples/common/Tmp11xCli.cpp)
reconstructs the unlock status with static text and calls
`restoreProgrammingSession` before any I2C. Unknown history leaves the
target blocked. Only the restart request ID correlates the new finish
commands. The old operation issuer, idle permission and live observations
expire with the old boot.

The [runner](../../tools/hil_tmp11x_program.py) rechecks the grant and
durable journal, saves the intended restart and matches the reply before
opening a fresh decoder on the same pipes. It requires the successor
session, matching result and restart requests, successful history
restoration, an active lockout and zero initial transfers. The native
supervisor retains the typed plan across controller replacement. There
is no cross-process import, serial reconnect or continuity claim from
ID words. A checked interrupted job can undergo witnessed verification
under both explicit options. It cannot start restoration or release a
charge. Lost results still leave the original hold.

### Restart review

Two independent read-only reviewers checked the C++ owner transition and
Python runner and accounting in parallel. I reproduced four findings.

- Changing the model to TMP117M on a TMP117 fixture with the same raw
  ID reached a reboot into the wrong binding. The CLI now rejects it
  before replacing the owner. The [regression](../../test/cli/program.cpp)
  finishes the original session.
- Cancellation after THIGH left the per-write postimage empty despite a
  verified capture. The runner now saves that capture and the issued
  location's ID and data words while keeping both charges held.
- A new owner without a CONFIG observation accepted pending HIGH from
  the old boot. The runner now rejects pending or mixed flags in that case.
- Changing the restart request and both references to 1 after result
  request 63 passed a recomputed journal digest. The ledger now checks
  request order. The [runner tests](../../test/test_hil_program.py)
  include all three evidence regressions.

### Restart checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10 over `f4a55fd`.
Logs and disposable transcripts are under `build/p61/restart`.

| Check | Result |
| --- | --- |
| [Dispatch commands](#dispatch-checks) with `hil_runner_program_pair` and `hil_runner_program_restart` added to the CTest filter | Release configuration, 22 targets and headers passed. Final run passed 33/33 in 119.39 s. See `ctest-final.log`. Includes 28 PROGRAM runner cases, the C++ owner and fault tests and [four golden exchanges](../../test/cli/test_program.py). |
| `python -B build/p61/restart/example-final.py` | Ran the [documented example](../testing.md#programming-rehearsal) with both options, the Release fixture and the synthetic grant on stdin. The original boot made 19 reads and four writes. The next boot made 47 reads and four writes including restoration. The closed ledger charged two cycles each at 2 and 8. See `example-final/`. |
| `python -B build/p61/restart/reads.py` and `python -B build/p61/restart/limits.py` | All 57 short reads at indices 10–66 held both charges. Timeouts 1–75 ms and cancellation steps 0–26 gave 68 deadline expiries, 26 cancellations and eight successes. The 41 interrupted cases with issued words verified the checked mask without further writes or closure. |
| `python -B build/p61/restart/epoch.py` | Both history modes wrapped the maximum session number to 1, rejected a stale request and refused another restart. Unknown history gave EEPROM_UNSAFE at boot and RESULT_NOT_AVAILABLE on finish with zero transfers. Checked transcript prefixes, whitespace and Python 3.10 syntax. |
| `.\build\p61\restart\arduino.ps1`, `.\build\p61\restart\idf.ps1`, `python -B build/p61/restart/check_links.py` | Repeated the [S3 settings](#program-checks) for the edited source. Managed PlatformIO 6.2.0 used installed esptool 5.3.0 after offline refresh lacked access to the shared uv cache. Arduino 3.3.11 and IDF 5.5.5 linked all six profiles. Verified 17 job selectors, six ELF/BIN declarations and grammar exclusions including restart. Dirty receipts rejected. Digests in `check-links.log`. |
| `python -B tools/check_fixture_flash.py <dir> <backend> <profile> <sha>` | The [six clean S3 sets](#clean-firmware-evidence) at `56b4320` still passed. All 52 accepted v1 rows remain unchanged, four with trace. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | 70, 50, 16 and 16 tests passed. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | 14 pinned PDFs, six register maps, 35 ledger and nine package regressions passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 verified 140 pages and local links. All 70 stages, 40 regressions and whitespace passed. |

## Host segment actions

Input `88403e18305f9db0d897636f44c96c450bb24236` matched all 30 paths
and the requested restart subject over `f4a55fd`. The wrapper recorded
65/65 native tests before commit in `20261215-050942-native-34940`.
The run log confirmed commit at 05:11:52 and equality of main and
origin/main at 05:11:55 Prague time on 2026-12-15.

Rechecked the [stage 59 sources](prompt_59.md#pinned-ti-evidence),
including SBOS740A p. 21, SNOSD82D pp. 21–22 and SNIS236 p. 24.
General call sends `06` to `00`. ARA receives one byte at `0C`. Keep
the low bit and the lowest address arbitration result separate from
CONFIG flag history. The [stage 59 contract](../api-contracts.md#stage-59-bus-operations)
governs alias effects, refusal and ambiguous completion. Clean TMP1x2
`0d5b1ab` separates bus operations in `src/BusOperations.cpp`. Retain
that separation and preserve even an unlisted response byte here.
No sibling code or direction decoding copied.

### Isolated callbacks and grants

The [new v2 fixture](../../test/cli/Fixture.h) arms one action on a
fresh two-chip fake. Both instances at 72 and the peer at 73 must
match the selected model. The [shared CLI](../../examples/common/CliOperations.cpp)
passes all three to the existing driver. An occupied slot or unresolved
programming hazard vetoes dispatch. The [commands](../cli-protocol.md#host-segment-commands)
retain late and failed observations and separate transfer and operation
status. Both [reset](../../test/cli/general-call-reset.golden) and
[alert response](../../test/cli/alert-response.golden) include a missing
confirmation, the unarmed action, a live job, a cancelled result and
the counters around the confirmed operation.

The [runner](../../tools/hil_tmp11x_segment.py) checks a fresh boot,
the one enabled callback and zero initial counts. It rechecks the
[grant](../../tools/hil_tmp11x_serial.py) just before dispatch. Both
actions need exclusive observation, the exact list and their own name
and confirmation. ARA also binds the callback limit. The fake supplies
two known directions and a terminating address NACK. WORK_LIMIT retains
the responses and returns an incomplete verdict. This fixture has no
PROGRAM session or reload authority. No hardware grant was used.

### Segment review

Two independent read-only reviewers checked the C++ segment and Python
permissions in parallel. I reproduced and corrected three findings.

- Splitting the original help row on commas broke both forms into three
  entries. The grammar now uses a PARTICIPANTS domain with the same exact
  wire token. The [C++ tests](../../test/cli/segment.cpp) check both forms
  and that a CONFIG read leaves only the peer responding in this scenario.
- A digest-matched interpretation could override a conflicting
  `segment_action=` line in prose in either direction. That key now
  marks structured input. The [runner tests](../../test/test_hil_segment.py)
  reject both cases.
- Injecting ID 4374 in the TMP117 boot record allowed the following
  version reply to hide it. The runner now rejects a non-null boot ID
  before sending a request. A regression checks zero requests.

During implementation a test expected a diagnostic CONFIG read to add
a health success. Diagnostics are health-neutral. The corrected test checks
zero successes and failures before and after the broadcast.

### Segment checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10 over `88403e1`.
Logs are under `build/p61/segment` and `build/p61/segment-edit`.

| Check | Result |
| --- | --- |
| [Dispatch commands](#dispatch-checks) with targets `tmp11x_general_call_test tmp11x_alert_response_test tmp11x_cli_segment_fixture tmp11x_cli_segment_test` appended to the build and `hil_runner_program_pair`, `hil_runner_program_restart`, `general_call_cpp`, `alert_response_cpp`, `cli_segment_cpp`, `cli_segment_golden`, `hil_runner_segment` added to the CTest filter | Release configuration, 26 targets and headers passed. Final post-review run passed 38/38 in 117.29 s. See `ctest-final.log`. |
| `python -B build/p61/segment/examples.py` | Ran the [documented fixture](../testing.md#segment-rehearsal) over pipes with both synthetic scopes. One general call or three alert receives and zero register traffic. Rechecked six clean flash sets, 52 unchanged v1 records including four with trace, Python 3.10 syntax and whitespace including new files. |
| `.\build\p61\segment\arduino.ps1`, `.\build\p61\segment\idf.ps1`, `python -B build/p61/segment/clean_links.py` | Clean source at `88403e1`. Repeated [S3 settings](#program-checks) for address, retained and dedicated. All 17 job selectors checked. Six receipts imported independently and six flash sets verified. See `clean-links.log` and `clean-88403e1.json` with SHA-256 `294a72c77939955c918e6fd57f7c7c62702a12c34c660e1b06e43665879e5677`. |
| `.\build\p61\segment-edit\arduino.ps1`, `.\build\p61\segment-edit\idf.ps1`, `python -B build/p61/segment-edit/check_links.py` | Repeated after the help fix. All six ELF/BIN checks passed with PROGRAM and segment grammar absent. Dirty receipts rejected. See `check-links.log`. Managed PlatformIO 6.2.0 used installed esptool 5.3.0 after offline refresh lacked access to the shared uv cache. Arduino 3.3.11 and IDF 5.5.5 linked successfully. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | Passed 70, 50, 16 and 16 tests. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | Passed 14 pinned PDFs, six register maps, 35 ledger and nine package regressions. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed Doxygen and local links, all 70 stages, 40 promptset regressions and whitespace. |

## Direct S3 segment profiles

Input `973c8931bc859bd324549360c36bccf21b30fb78` matched all 33 paths
and the requested host segment subject over `88403e1`. The wrapper
recorded 68/68 native tests on the edited parent tree in
`20261215-052958-native-27296`. The run log confirmed commit at 05:31:45
and equality with origin/main at 05:31:49 Prague time on 2026-12-15.

Rechecked the [TI pages](#host-segment-actions) for broadcast addressing,
payload and arbitration, the [stage 59 SDK evidence](prompt_59.md#sdk-evidence)
and [bus contract](../api-contracts.md#stage-59-bus-operations). Clean
TMP1x2 `0d5b1ab` still separates general call and receive. Keep that
separation and use TMP11x participant and uncertainty rules. No copied
code or new silicon assumptions.

### Single direct participant

The [Arduino workflow](../../.github/workflows/ci.yml) and
[native IDF jobs](../../scripts/ci_idf.py) add two S3 builds each.
The [board declaration](../../examples/common/ObservationProfile.h)
and [receipt checker](../../tools/hil_tmp11x_images.py) require the
matching action, mask 8 and 100 kHz. The [commands](../cli-protocol.md#direct-s3-segment-commands)
use the sole bound instance at address 75. The native three-entry list,
scratch and PROGRAM grammar stay out of both builds. ARA needs a bounded
capacity and retains the actual responder prefix on an ambiguous stop.
Neither adapter identifies a terminating address NACK on hardware.

[Wire](../../examples/arduino/WireTransport.h) and
[IDF](../../examples/esp_idf/basic/main/IdfTransport.h) keep inclusive
totals for shared consumers. The CLI separates broadcasts and ARA at
SDK dispatch. Staging, selection and budget refusal contribute zero
target attempts. A failed SDK call counts once.

### Direct profile review

Two independent read-only reviewers checked the C++ and image paths in
parallel. I reproduced both findings before fixing them.

- A cached compatible ID survived `invalidate` and could admit the next
  segment operation. Both [direct tests](../../test/cli/direct_segment.cpp)
  failed that sequence in `review-ctest.log`. Each direct operation now
  requires its own successful explicit identity read. Tests cover a
  repeated command, rebind, mismatch, new bootstrap and framing loss.
- Ordinary serial campaigns accepted a segment image despite ignoring
  the two extra counters. Both profiles reproduced this in
  `review-images.log`. [Image admission](../../tools/hil_tmp11x_images.py)
  now refuses both before port open, even without an action selector.

Corrected three test expectations during integration. Bound-only retained
TEMP returns NOT_INITIALIZED before checking receive support. The
nonvolatile confirmation remains host-only. A foreign EUN blocks reset
until idle proof, while ARA checks for a possibly programming session.
The [direct tests](../../test/cli/direct_segment.cpp) exercise both
vetoes with separate histories. No driver change.

### Direct profile checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10 over `973c893`.
Logs are in `build/p61/direct` and `build/p61/direct-edit`.

| Check | Result |
| --- | --- |
| `.\build\p61\direct\arduino.ps1`, `.\build\p61\direct\idf.ps1`, `python -B build/p61/direct/clean_links.py` | Before edits, checked 17 CLI job selectors. Repeated the six clean address, retained and dedicated S3 links, imported receipts and checked complete flash sets. See `clean-links.log` and `clean-973c893.json` with SHA-256 `106c23a69ed20290f8292277b98a73fd1b52e7d8dd310a076e88320c683ccd06`. |
| [Segment checks](#segment-checks) with `tmp11x_cli_broadcast_test tmp11x_cli_ara_test` added to the build and `cli_broadcast_cpp`, `cli_ara_cpp` added to CTest | `python -B build/p61/direct-edit/focused.py` reproduces the Release commands logged in `configure.log`, `build.log`, `headers.log` and `ctest.log`. Passed 28 targets, headers and 40/40 tests in 129.28 s. |
| `.\build\p61\direct-edit\arduino.ps1`, `.\build\p61\direct-edit\idf.ps1`, `python -B build/p61/direct-edit/check_links.py` | Repeated after review with [these settings](../firmware-cli-handoff.md#protocol-2-receipts). Checked 21 job selectors. All ten S3 ELF/BIN checks passed and all dirty receipts were rejected. See `check-links.log`. Managed PlatformIO 6.2.0 used installed esptool 5.3.0 after offline refresh lacked access to the shared uv cache. Arduino 3.3.11 and IDF 5.5.5 linked. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | Passed 70, 50, 16 and 17 tests. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | Passed 14 pinned PDFs, six register maps, 35 ledger and nine package regressions. |
| `python -B build/p61/direct/examples.py` | Rechecked the documented host campaigns, six clean flash sets, 52 unchanged v1 records including four with trace, Python 3.10 syntax and whitespace including the new test. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed documentation and link checks, 70 stages, 40 promptset regressions and whitespace. |

## Direct serial segment

Verified `c0ef83d3afd7452e66f2ff2cb8c36a6c0da9fe01` against all 34
requested paths and the subject over `973c893`. Wrapper receipt
`20261215-060154-native-35600` passed 70/70 on the edits before commit.
The run log records the commit at 06:04:01 and main equal to origin/main
at 06:04:05 Prague time. The checks below use this base.

The [serial entry point](../../tools/hil_tmp11x_serial.py) now intersects
the [accepted image](../../tools/hil_tmp11x_images.py) with the
[direct selection](../testing.md#direct-serial-segment). Require one
confirmed action, `observe`, exclusive ownership, sole participant 75,
no peers and the selected ARA capacity where applicable. A reviewed
interpretation must match the original digest and exact parameters.
Recheck holds, image and grant before opening the port, bootstrap, bind,
identity and dispatch. Ordinary selections still reject both profiles.
No PROGRAM authority or implicit reload follows from either selection.

[Direct evidence](../../tools/hil_tmp11x_segment.py) uses the board
contract from [the previous checkpoint](#direct-s3-segment-profiles)
and the same silicon evidence, SBOS740A p. 21, SNOSD82D pp. 21–22 and
SNIS236 p. 24. TMP1x2 at `0d5b1ab` still leaves ARA arbitration and
general call outside its runner evidence. Keep the TMP11x wire fields,
explicit model binding and independent attempt checks. Only the native
fixture assumes two simulated chips and an alias.

The runner checks a fresh compatible identity and requires exactly one
register read before dispatch. It checks aggregate adapter headroom,
separate segment totals, zero retained reads, register writes and mux
traffic, and the final difference including failed attempts. It preserves
late ACK and callback detail independently of the terminal. It retains
failed bytes, unlisted and repeated responders and incomplete scans.
A foreign responder fails the run. A scan stopped by an opaque SDK
error stays INCONCLUSIVE. Neither adapter proves address NACK on hardware.

### Direct serial review

Two independent read-only reviewers checked admission and evidence in
parallel. Both identified a second-run failure on a non-TMP117 binding.
One also found that using the last request ID for dispatch prevented
the required final counter query. Reproduced both in `review.log` and
`review-ctest.log` before the fixes. [Bootstrap](../../tools/hil_tmp11x_runner.py)
now accepts the boot default or selected BOM only on this path and pins
the first report until bind. A different cached ID after bind blocks
dispatch. The runner reserves room for nine requests and every possible
reply including the final counters. [Replay](../../test/test_hil_serial_segment.py)
covers both boundaries and a failed callback that delivered a byte.

### Direct serial checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10.
Scripts, logs and local receipts are under `build/p61/serial`.

| Check | Result |
| --- | --- |
| `.\build\p61\serial\arduino.ps1`, `.\build\p61\serial\idf.ps1`, `python -B build/p61/serial/clean_links.py` | On clean `c0ef83d` checked 21 CLI job selectors. Linked address, retained, dedicated, broadcast and ara on S3 for both backends using the [profile settings](../firmware-cli-handoff.md#protocol-2-receipts). Imported ten receipts locally and checked ten complete 4 MiB flash sets. See `clean-links.log` and `clean-c0ef83d.json` with SHA-256 `c579e144c11f1c2d6d882f3b1eca61f3e8e29a501ca8885afc87e032fa904be3`. |
| `python -B build/p61/serial/focused.py` | Repeated [Direct profile checks](#direct-profile-checks) with `hil_runner_serial_segment` added to CTest. Release in `build/p61/host` passed 28 targets, headers and 41/41 tests in 128.28 s after review. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| `python -B test/test_hil_serial_segment.py`, `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | Passed 8, 70, 50, 16 and 17 tests. Includes all six BOM selections, three grant formats, a narrower review, changed authorization, image and inventory, restoration holds, counter limits and separate action grants. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | Passed 14 pinned PDFs, six register maps, 35 ledger and nine package regressions. |
| `python -B build/p61/serial/examples.py` | Rechecked host commands, direct dry runs and all ten flash sets. All four clean segment BINs matched only their selected serial action. Verified 52 unchanged v1 records including four with trace, Python 3.10 syntax and whitespace. |
| `python -B build/p61/serial/wire.py` | Ran the direct Python session over pipes with the compiled Release CLI libraries and [fake IDF backend](../../test/cli/direct_segment.cpp). Two visits on one simulated boot for each action and each model. All 12 resets reported one attempt. Each first scan counted two attempts and each second scan counted one. All 12 preserved the indeterminate stop. See `wire.log`. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages, links and 70 stages, 40 promptset regressions and whitespace. |

## Native direct PROGRAM

Verified `22079de8320c8658942de913e0db8ed3d1ec60f8` against all 21
requested paths and the subject over `c0ef83d`. Wrapper receipt
`20261215-062137-native-36576` passed 71/71 on the edits before commit.
The run log records the commit at 06:23:34 and main equal to origin/main
at 06:23:37 Prague time. The following checks use that base.

Rechecked the seven millisecond programming interval, BUSY, EUN and
reload evidence against SBOS740A pp. 17-18, 24, 29, SNOSD82D pp. 18-19,
25, 30 and SNIS236 pp. 20-21, 32, 37. Retained the TMP116 BUSY conflict,
model-specific pointer 7 gate and [driver verification](../../src/Programming.cpp).
The clean TMP1x2 reference at `0d5b1ab` has no corresponding programming
handoff. Kept the [stage 60 history contract](prompt_60.md#stage-61-integration-handoff).

The [two native profiles](../../CMakeLists.txt) share confirmed manual
admission, token-bound single-transfer steps, retrieval, timed idle
and verification. Only the simulator compiles power and restart hooks.
Both exclude scratch and segment commands. The simulator preserves its
existing `scratch_write=0` capability for the runner.

The [direct profile](../cli-protocol.md#direct-program-verification)
requires a single owner at 75, 100 kHz and an explicit boot disposition.
Unknown history, inconsistent correlations and rejected plans block live
commands. Complete same-unit history restores the driver without I2C
and uses the old result request as the finish token. No timer or live
proof crosses the restart. A new PROGRAM job needs a fresh qualified
image. Verification consumes the idle correlation and relies on an
external witness. [Wire replay](../../test/cli/program-direct.golden)
demonstrates that the witness alone cannot clear EUN. The C++ test owns
power changes and the simulated previous controller. This adds no board
storage, authorization, programming image or serial dispatch.

### Native direct review

Two independent read-only reviews covered history and reload handling,
profile isolation, grammar, wire records and build selection. Reproduced
a discovery bypass after unbind. A temporary reader could probe the
pending target without its programming history. Both PROGRAM profiles
now block discovery until verification releases the session. The
[direct restart](../../test/cli/direct_program.cpp) and
[host cancellation](../../test/cli/program.cpp) regressions check
zero transfers across unbind and discovery. Made the binary marker
assertions independent of loop order. Corrected the initial lost-ACK
injection to include the three shadow reads before the first data write.

### Native direct checks

Used the [Direct serial checks](#direct-serial-checks) toolchain.
Scripts and logs are under `build/p61/owner`. The first parallel CTest
run lost a fixture launch to Windows sharing error 32 during a relink
(`ctest-sharing.log`, `relink.log`). Finished all native linking before
repeating the unchanged test selection.

| Check | Result |
| --- | --- |
| `python -B build/p61/owner/focused.py` | Repeated [Direct serial checks](#direct-serial-checks) adding `tmp11x_cli_direct_program_fixture`, `tmp11x_cli_direct_program_test` and `cli_direct_program_cpp`. Release in `build/p61/host` passed 30 targets, headers and 42/42 tests in 129.28 s. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| `.\build\p61\owner\arduino.ps1`, `.\build\p61\owner\idf.ps1`, `python -B build/p61/owner/check_links.py` | Repeated after review using managed PlatformIO, Arduino 3.3.11 and IDF 5.5.5. Checked 21 selectors and ten S3 links for address, retained, dedicated, broadcast and ara. PROGRAM and simulated controls absent from BIN and ELF. All ten dirty receipts rejected (`check-links.log`). |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_serial_segment.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | Passed 70, 50, eight, 16 and 17 tests. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | Passed 14 pinned PDFs, six register maps, 35 ledger and nine package regressions. |
| `python -B build/p61/serial/examples.py` | Replayed the host segment examples and dry runs, rechecked all ten clean flash sets at `c0ef83d` and both direct actions on both backends. Verified 52 unchanged v1 records including four with trace, Python 3.10 syntax and whitespace. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages, local links, 70 stages, 40 promptset regressions and whitespace. |

## Direct PROGRAM journal

Verified `7ce7551da4d5672f78b92de9eaefe510577fa4f6` over `22079de`.
All 27 paths and the subject matched the request. Wrapper receipt
`20261215-064417-native-69808` passed 72/72 on those edits before commit.
The run log records the commit at 06:46:25 and main equal to origin/main
at 06:46:28 Prague time. The checks below use this base.

Rechecked the [stage 60 handoff](prompt_60.md#stage-61-integration-handoff),
driver validation and the TI programming sequences and unlock registers
in SBOS740A pp. 17-18, 29, SNOSD82D pp. 18-19, 30 and SNIS236 pp. 20-21, 37.
Keep the timed idle check and witnessed reload. No timing, mask or TMP116
BUSY conflict resolution changed. The clean TMP1x2 checkout at `0d5b1ab`
has no matching programming history API.

The [journal](../architecture.md#direct-program-journal) replaces the
native direct console's borrowed boot plan with an owner-supplied
[storage interface](../../examples/common/ProgramJournal.h).
The [first confirmed poll](../../examples/common/CliOperations.cpp)
commits and reads back DISPATCH before driver service. No storage update
occurs on job admission or an unconfirmed poll. Only the same live job
can continue, with the current record checked before each poll. A reset
before retrieval blocks the next boot even if the last poll returned OK.
A possible unlock requires a complete PENDING record before retrieval
can report success. The [new owner](../../examples/common/Tmp11xCli.cpp)
checks the physical label, model, route, generation and record, then
restores the plan through the driver. Fresh idle and an external power
witness precede [readback](../../examples/common/CliObservations.cpp).

A storage failure blocks further bus traffic. A failed poll check
cancels the job and still allows its result to be taken once. A failed
release preserves the verification outcome and the owner's hold. A
complete locked scan can report a mismatch. Neither verification nor
a clean console record refunds host ledger charges.

Only [native storage doubles](../../test/cli/Fixture.h) have been used.
The board must still implement durable replacement and an independent
generation check. A checksum cannot detect rollback of the complete
store. An owner must establish initial enrollment and unit continuity.
No new board image, accepted record, serial access or hardware grant.

### Journal review

Two independent read-only reviews ran in parallel. One covered the codec
and storage contract. The other covered dispatch, cancellation, reboot
and release. Reproduced
both codec findings with failing [tests](../../test/cli/direct_program.cpp).
A rejected decode could expose part of the untrusted plan. It now clears
the output, including the result request. A first poll could consume
a generation needed for retrieval or release. The journal now requires
three available generations before dispatch. The final usable triplet
completes without wrap. Added the second review's missing cases for
an all-skipped plan and a pre-START refusal at unlock. Both recover
cleanly with no location writes.

### Journal checks

Used CMake 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Local scripts and
logs are under `build/p61/record`.

| Check | Result |
| --- | --- |
| `python -B build/p61/record/focused.py` | Repeated [Native direct checks](#native-direct-checks) in `build/p61/host`. Release passed 30 targets, headers and 42/42 tests in 130.49 s after review. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| [Direct regression](../../test/cli/direct_program.cpp) | Reboot after every poll, torn or refused update, lost commit ACK, stale generation, changed unit and model, wrong length, corruption at all 208 byte positions for both clean and pending records, missing history, signed unlock detail, ambiguous first location, power-cycle veto and incomplete verification. |
| `python -B build/p61/record/probe.py` | Linked an independent harness against the Release libraries and saved DISPATCH and PENDING samples on disk for each model. Python checked format, checksum, unit, masks and targets. Twelve fresh processes opened the bytes with the expected generation. Six blocked and six restored the original result request without I2C. See `probe.log`. |
| `.\build\p61\record\arduino.ps1`, `.\build\p61\record\idf.ps1`, `python -B build/p61/record/check_links.py` | Checked 21 selectors and ten S3 links as in [Native direct checks](#native-direct-checks). Repeated Arduino after journal review. Managed PlatformIO 6.2.0 reported a uv cache refresh failure but linked with installed esptool 5.3.0 and Arduino 3.3.11. IDF 5.5.5 excludes the journal source. No PROGRAM grammar in BIN or ELF. All ten dirty receipts rejected. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_serial_segment.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | Passed 70, 50, eight, 16 and 17 tests. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | Passed 14 pinned PDFs, six register maps, 35 ledger and nine package regressions. |
| `python -B build/p61/serial/examples.py` | Replayed segment examples and dry runs. Rechecked ten clean flash sets from `c0ef83d`, the four direct action selections and all 52 accepted v1 rows including four with trace. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages, local links, 70 stages, 40 promptset regressions and whitespace. |

Focused UBSan trap passed all three PROGRAM tests. Logs are
`trap-configure.log`, `trap-build.log` and `trap-tests.log`.

```powershell
cmake -S . -B build/p61/record/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p61/record/trap-configure.log
cmake --build build/p61/record/trap --config Release --parallel 6 --target tmp11x_cli_direct_program_test tmp11x_cli_direct_program_fixture tmp11x_cli_program_test tmp11x_cli_program_fixture tmp11x_cli_dedicated_fixture tmp11x_cli_fixture *> build/p61/record/trap-build.log
ctest --test-dir build/p61/record/trap -C Release -R '^cli_(direct_program_cpp|program_cpp|program_golden)$' --output-on-failure --no-tests=error *> build/p61/record/trap-tests.log
```

## S3 PROGRAM storage

Base `547d8ef175306b4afc3148e27612a6fe71bdb1a2` matched all 23 paths
and the subject of `commit_20261215-064630.json` over `7ce7551`.
Wrapper receipt `20261215-070328-native-30840` passed 72/72 on those
edits. The run log records commit at 07:05:35 and equality with
origin/main at 07:05:38 Prague time. No deferred changes. Preserved
unrelated local settings.

Reused the [entry evidence](#input-evidence) and [commissioning handoff](prompt_60.md#stage-61-integration-handoff).
Rechecked the programming and unlock sections in SBOS740A pp. 17–18, 29,
SNOSD82D pp. 18–19, 30 and SNIS236 pp. 20–21, 37. The controller log
does not establish sensor identity, EEPROM idle or a witnessed reload.
No silicon policy changed. The clean TMP1x2 checkout at `0d5b1ab` has
no comparable programming store.

For `cli-full-features`, the [S3 owner](../../examples/esp32/S3ProgramStorage.cpp)
implements [PROGRAM storage](../architecture.md#s3-program-storage)
with explicit first enrollment, an exclusive claim, a complete scan at
boot and readback after writing both body and seal. It never erases.
The [journal codec](../../examples/common/ProgramJournal.cpp) supplies
the envelope of each valid record. The original CLI and driver still
own terminal plans, idle checks, power-cycle witnesses and verification.
There is no enrollment command or automatic startup write.

The owner must establish unit continuity and supply an independent latest
generation on every boot. This backend alone cannot detect rollback of
both the log and the supplied generation. The durable external transition
record, handoff after interruption and binding to the authorized unit
remain open for `hil-runner-v2`. Both firmware entry points still bind
TMP117. Neither selects PROGRAM. No serial access, flash operation,
physical enrollment, fixture grant or accepted image change.

### Partition and startup checks

Inspected Arduino 3.3.11 `cores/esp32/esp32-hal-misc.c` lines 316–345
and `tools/partitions/default.csv` and `no_ota.csv` in the managed cache.
The S3 libraries identify IDF 5.5.5 at `b774170ff46`, matching the local
IDF checkout at `b774170ff46c393eeb5e495ea37936038d3f4f4f`.
Checked IDF `components/esp_partition/partition.c` lines 148–214, 287–366,
`partition_target.c` lines 26–145, the partition header,
`partition_table/partitions_singleapp.csv` and
`bootloader_support/src/bootloader_utility.c` lines 174–215, 579–628.
The bootloader can try another listed app if loading fails. Removed
OTA1 from the new Arduino table. Each layout lists one app at 0x10000.
Both SDK configurations disable factory reset and flash encryption.

The [flash handoff](../firmware-cli-handoff.md#program-flash-layout)
records the default NVS erase path and the overlap with Arduino's ordinary
SPIFFS region. The [IDF source stamp](../../examples/esp_idf/FirmwareRevision.cmake)
now covers `examples/esp32`. The [table regression](../../tools/test_check_firmware_image.py)
pins the SDK output for both CSVs. Neither digest is admitted by
[the current flash checker](../../tools/check_fixture_flash.py).

### Storage review

Two independent read-only reviews ran in parallel. The SDK reviewer
confirmed the partition checks and flagged filesystem migration and
firmware rollback hazards. Checked the overlap and documented the
restrictions. The durability reviewer found that a valid PENDING page
from a different dispatch could pass a state-only check. Reproduced
the failure in `review-tests.log`. Both append and boot scan now require
matching original session, token and first poll. Tested each independently.
Also replaced an invalid candidate in the stale-generation test with a
valid next DISPATCH and extended byte-cut tests to all four updates.

### Storage checks

Used CMake 4.0.1, MinGW GCC 15.1.0, Python 3.12.10, managed PlatformIO
6.2.0 through `scripts/pio.cmd` and Xtensa GCC 14.2.0. Scripts and logs
are in `build/p61/flash`. PlatformIO reported the uv cache refresh
failure again and linked with the installed esptool 5.3.0.

| Check | Result |
| --- | --- |
| `python -B build/p61/flash/focused.py` | Repeated [Journal checks](#journal-checks) in `build/p61/host`. Release passed 30 targets, headers and 42/42 tests in 129.94 s. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| `.\build\p61\flash\trap.ps1` | Same three [UBSan trap commands](#journal-checks) with `build/p61/flash/trap` in place of `build/p61/record/trap`. Passed 3/3 after review. |
| `ctest --test-dir build/p61/host -C Release -R '^(cli_direct_program_cpp|firmware_image_regressions)$' --output-on-failure --no-tests=error` | Repeated after removing the fallback slot and adding the table test. Passed 2/2. [Native flash tests](../../test/cli/s3_storage.cpp) cover 257 byte prefixes for each of enrollment, dispatch, pending and release, write corruption, failed readback, concurrent claims, gaps, full capacity and lost ACK. [Direct reboot tests](../../test/cli/direct_program.cpp) checked all six models. |
| `python -B build/p61/flash/probe.py` | Twelve fresh native processes checked encoded DISPATCH and PENDING records as in [Journal checks](#journal-checks). |
| `.\build\p61\flash\final-arduino.ps1`, `.\build\p61\flash\target-idf.ps1`, `python -B build/p61/flash/layout.py` | Linked isolated S3 probes with the actual backend and both new tables. Checked both ELFs for open, provision, scan, append and replace. Checked the full merged Arduino file, IDF flash arguments, sector extents, one app per table and both table MD5s. Last sectors end at 0x5A000 and 0x3A000 respectively, before 0x290000. No CLI, upload or programming in either probe. |
| `.\build\p61\flash\arduino.ps1`, `.\build\p61\flash\idf.ps1`, `python -B build/p61/flash/check_links.py` | All 21 workflow selections and ten existing S3 CLI links passed. Repeated Arduino after review. No PROGRAM grammar in BIN or ELF. All ten dirty receipts rejected. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B test/test_hil_serial_segment.py`, `python -B test/test_hil_budget.py`, `python -B tools/test_check_firmware_image.py` | Passed 70, 50, eight, 16 and 18 tests respectively. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B tools/test_check_package.py` | Passed 14 pinned PDFs, six register maps, 35 ledger and nine package regressions. |
| `python -B build/p61/serial/examples.py` | Replayed segment examples and dry runs, ten clean flash sets from `c0ef83d`, four direct action selections and 52 accepted v1 rows including four with trace. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages, local links, 70 stages, 40 promptset regressions and whitespace. |

Both standalone generators matched the final linked partition bytes.

```powershell
python -B build/p34-cache/packages/framework-arduinoespressif32/tools/gen_esp32part.py --flash-size 4MB examples/esp32/program-arduino.csv build/p61/flash/expected-arduino.bin
python -B C:/esp/v5.5.5/esp-idf/components/partition_table/gen_esp32part.py --flash-size 4MB examples/esp32/program-idf.csv build/p61/flash/expected-idf.bin
```

The first probe discarded an unused member pointer. Changed the local
probe to call `open` with generation zero and verified the linked methods
with `xtensa-esp32s3-elf-nm -C`. After removing OTA1, the incremental
Arduino build updated the separate table but left the earlier table
in the merged image. The full comparison rejected it (`stale-factory.log`).
Rebuilt in the fresh `final-arduino` directory and repeated the same
comparison successfully (`layout.log`). Disregard `target-arduino`.
These link checks do not qualify power interruption on real hardware.

## External PROGRAM owner

Phase b continues from `cbea199f3395f4625cd30a90dba8eb16cf07f265`.
Checked the preceding 25 paths against the request over `547d8ef`.
The wrapper passed 72 native tests on those edits before commit and
confirmed upstream equality on 2026-12-15 at 07:34:57 Prague time.
Reused the entry audit, storage evidence and silicon policy. No changes
to the driver, timing, masks or physical permissions.

The [owner](../../tools/hil_tmp11x_owner.py) records possible advances
in the [per-unit ledger](../../tools/hil_tmp11x_budget.py) independently
of device storage. The new [direct rehearsal](../testing.md#direct-owner-rehearsal)
requires `--provision-log`, the named permission and the exact native
unit at address 75. It publishes the enrollment intent before launching
the compiled fixture. A fresh owner-selected session binds the boot
acknowledgement to the expected label, model and generation. Only a
fresh simulated budget is created by this command.

| Boundary | Durable outcome |
| --- | --- |
| Enrollment | Generation 1 CLEAN after the matching boot. A lost reply leaves a hold. |
| First confirmed poll | Generation 2 DISPATCH. Require room for both jobs. Check the same record before later polls. An interrupted dispatch cannot reopen. |
| Result retrieval | Generation 3 PENDING after a possible unlock, otherwise CLEAN. Pre-poll cancellation leaves generation 1 unchanged. Save the checked terminal history and its digest. |
| Witnessed release | Generation 4 CLEAN after a matching idle request and full locked readback. A mismatch retains both charges. A fresh boot uses the original result request as the finish token. |

These are first-job generations. Each new job starts at the last
confirmed generation. After process loss a new issuer cannot consume
a delayed reply for an outstanding transition. The owner must protect
the ledger against loss or rollback. The device ID cannot establish
freshness or identify the physical unit.

Two independent read-only reviews covered ledger durability and the
runner/protocol diff. Verified the stale-record window between polls,
missing dispatch history, incomplete release validation and use of
the simulator's restart correlation during direct reconciliation.
The runner now compares the controller under the reservation lock,
checks history against the journal, validates every issued readback
and saves the direct boot correlation. Added regressions for these
findings, failed flush, competing boots and lost replies. A rejected
acknowledgement retires its live issuer.

### External owner checks

Used the [storage toolchains](#storage-checks) and `build/p61/generation`
for local scripts and logs. The direct executable stops at retrieval.
The [Python tests](../../test/test_hil_owner.py) use offline replies
for release and reconciliation. The [C++ harness](../../test/cli/direct_program.cpp)
independently checks the actual CLI replies after cycling the fake.

| Check | Result |
| --- | --- |
| `python -B build/p61/generation/focused.py configure build headers`, then `python -B build/p61/generation/focused.py ctest` | Repeated the storage Release selection in `build/p61/host` with `hil_runner_owner` added. Passed 30 targets, headers and 43/43 tests in 138.81 s. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| `ctest --test-dir build/p61/host -C Release -R '^(hil_runner_budget\|hil_runner_owner\|cli_program_golden\|cli_direct_program_cpp)$' --output-on-failure --no-tests=error` | Passed 4/4 after adding the failed flush, restoration intent and invalid acknowledgement checks. |
| `.\build\p61\generation\trap.ps1` | Repeated the storage UBSan trap build in `build/p61/generation/trap` with `hil_runner_owner` added. Passed 4/4. |
| `python -B build/p61/generation/example.py`, `python -B build/p61/generation/golden.py`, `python -B build/p61/generation/probe.py` | Ran the documented command with a stdin grant. Both selected words issued and completed, generation 3 PENDING. All 56 direct golden records differ only by the expected fields and checksums. Twelve fresh native processes blocked or restored as expected. |
| `.\build\p61\generation\arduino.ps1`, `.\build\p61\generation\idf.ps1`, `python -B build/p61/generation/check_links.py`, `python -B build/p61/flash/layout.py` | Passed all 21 selections and ten existing S3 CLI links. No PROGRAM grammar or accepted dirty receipt. Managed PlatformIO reported the uv cache access warning again and linked with installed esptool 5.3.0. Rechecked both retained storage probe layouts. |
| Runner, serial, serial segment, budget and firmware image commands in [Storage checks](#storage-checks) | Passed 70, 50, eight, 16 and 18 tests. Replayed `python -B build/p61/serial/examples.py` against ten clean flash sets and 52 accepted v1 rows including four with trace. |
| Reference, register, ledger and package commands in [Storage checks](#storage-checks) | Passed 14 pinned PDFs, six maps, 35 ledger tests and nine package regressions. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages, local links, 70 stages, 40 promptset tests and whitespace. |

The first direct run expected the simulator's `scratch_write=0` field.
The direct profile omits that capability. The runner now accepts absence
only on this profile and rejects an enabled scratch route on both.

## Direct PROGRAM boot

Phase b continues from `2211c9681f4fda75ad8a029146de2173b3ae4cd9`.
Checked the preceding 27 paths and subject over `cbea199`. The wrapper
passed 73 native tests on those edits before commit. Its log confirmed
upstream equality on 2026-12-15 at 07:56:28 Prague time.

Reused the [entry evidence](#input-evidence) for both open outputs,
`cli-full-features` and `hil-runner-v2`. Rechecked the clean TMP1x2
runner at `0d5b1ab0858db48cb7ce5210097498e2b95461ca`. Its firmware
identity check cannot establish a unit's programming history. Rechecked
the pinned unlock sequences and EUN tables in SBOS740A pp. 17–18 and
29, SNOSD82D pp. 18–19 and 30, and SNIS236 pp. 20–21 and 37. The
driver's timing, unlock, idle and verification rules are unchanged.

The [direct fixture](../../test/cli/fixture.cpp) now requires an
[owner exchange](../cli-protocol.md#direct-program-boot) before the
console starts. The [boot gate](../../examples/esp32/S3ProgramBoot.cpp)
checks the independent label and model, nonce, session, action and
generation. The [S3 storage backend](../../examples/esp32/S3ProgramStorage.cpp)
uses the same [partition double](../../test/cli/esp/PartitionDouble.cpp)
as the fault tests. Opening PENDING compares the original session,
token, first poll and result request with the stored envelope. The
driver must restore the plan before any transfer. The direct process
never substitutes the fixture's initial in-memory record.

The [owner](../../tools/hil_tmp11x_owner.py) records the challenge,
session and outstanding claim under the unit lock before replying.
A lost boot reply leaves the claim unresolved. The [runner](../../tools/hil_tmp11x_program.py)
still requires the exact simulated grant and both endurance reservations.
With both bench flags, controller replacement retains the powered fake
and partition but retires the CLI, clock and binding. The fresh session
starts with zero transfers. The native harness alone drives power
events after idle proof. No new CLI command can do so.

| Direct rehearsal | Evidence |
| --- | --- |
| First dispatch only | Generation 3 PENDING after retrieval. The default leaves the visit open. |
| Controller replacement and both jobs | On all six models the first verified reload released generation 4. Restoration used a new preimage and ended at generation 7 CLEAN with both charges retained for each issued location. |
| No unlock | Both fully skipped jobs ended at generation 5 CLEAN without a power cycle. |
| Cancellation after unlock | Checked zero issued words and a single issued THIGH. Fresh idle and locked verification released the controller. No restoration job or refund followed the cancellation. |
| Truncated or stale authority, grant change, missing power witness, interrupted readback or lost release reply | Rejected before dependent actions. A possible advance retains a hold. Missing power evidence preserves PENDING. |

Two independent read-only reviews examined the C++ gate and Python
owner. Confirmed and corrected a mutable label reference, contradictory
CLEAN acknowledgements, unhandled EOF at the power witness and challenge
reuse across nonconsecutive boots. Tests also cover a competing issuer
during open and every truncated enrollment frame. The [golden boot
exchange](../../test/cli/program-boot.golden) records both sessions.

### Boot checks

Used CMake 4.0.1, MinGW GCC 15.1.0, Python 3.12.10, managed PlatformIO
6.2.0, Arduino 3.3.11 and IDF 5.5.5. Local commands and logs are under
`build/p61/boot`. These checks supply no bench grant or physical evidence.

The first isolated IDF probe retained PROGRAM grammar in both BIN and
ELF. Symbol inspection showed the boot gate pulled in the CLI object
for model spelling. Moved the shared lookup into the header. The fresh
probes in `final` link the gate, storage and journal without the command
processor. Ignore the earlier probe images outside `final`.
Managed PlatformIO reported the uv cache access warning again and used
the installed esptool 5.3.0.

| Check | Result |
| --- | --- |
| `python -B build/p61/boot/focused.py configure build headers`, then `python -B build/p61/boot/focused.py ctest` | Repeated the external owner Release selection in `build/p61/host` with `hil_runner_boot` added. Passed 30 targets, headers and 44/44 tests in 151.83 s on the final source. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| `.\build\p61\boot\trap.ps1` | Same UBSan trap flags as the storage checks, with both owner and boot tests. Repeated the build and CTest commands after separating model names. Passed 5/5 in 45.20 s. See `trap-final-build.log` and `trap-final-tests.log`. |
| `.\build\p61\boot\arduino.ps1`, `.\build\p61\boot\idf.ps1`, `python -B build/p61/boot/check_links.py` | Repeated all 21 link selections and ten existing S3 CLI links after the model lookup change. Both BIN and ELF checks passed and all ten dirty receipts were rejected. |
| `.\build\p61\boot\final\final-arduino.ps1`, `.\build\p61\boot\final\target-idf.ps1`, `python -B build/p61/boot/final/layout.py` | Both S3 probes linked. Checked boot and storage symbols, absence of PROGRAM commands, table MD5s, one application, complete Arduino merged bytes and IDF flash arguments. Sector extents end at 0x5B000 and 0x40000 respectively, before 0x290000. |
| `python -B build/p61/boot/example.py`, `python -B build/p61/boot/bench.py 2`, `python -B build/p61/boot/cancel.py` | Checked the documented command, both flags with stdin scope and eight cancellation boundaries. The two full examples produced PENDING 3 and CLEAN 7. |
| `python -B build/p61/boot/probe.py` | Twelve fresh native processes checked DISPATCH refusal and PENDING restoration from journal bytes on all six models. |
| Runner, serial, serial segment, budget and firmware image commands in [Storage checks](#storage-checks) | Passed 70, 50, eight, 16 and 18 tests. Replayed `python -B build/p61/serial/examples.py` against ten clean flash sets and all 52 accepted v1 rows including four with trace. |
| Reference, register, ledger and package commands in [Storage checks](#storage-checks) | Passed 14 pinned PDFs, six maps, 35 ledger tests and nine package regressions. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages, local links, 70 stages, 40 promptset regressions and whitespace. |

## S3 PROGRAM startup

Phase b continues from `c7621654cf49ce510f96ff24fcf25ccb42a26f48`.
Checked all 34 paths, parent `2211c96` and subject of the preceding
request. The wrapper passed 74 native tests on those edits before
commit. Its log confirmed commit at 08:24:56 and main equality with
origin/main at 08:25:00 Prague time on 2026-12-15.

Reused the [entry evidence](#input-evidence) for `cli-full-features`
and `hil-runner-v2`. Rechecked the clean local TMP1x2 runner at
`0d5b1ab0858db48cb7ce5210097498e2b95461ca`. Its firmware check gives
no authority to open a programming session. Rechecked the EEPROM
unlock sequences and EUN tables in SBOS740A pp. 17-18 and 29,
SNOSD82D pp. 18-19 and 30 and SNIS236 pp. 20-21 and 37. The existing
[register rules](../../examples/common/RegisterPolicy.h) still separate
ordinary writes, locked scratch and commissioning. No driver change.

The [pipe fixture](../../test/cli/fixture.cpp) now uses the same
[pre-console exchange](../../examples/esp32/S3ProgramExchange.h)
as the [S3 startup code](../../examples/esp32/S3ProgramConsole.h).
The five-second deadline covers partial transmission, a single reply
and storage validation. The owner must wait for the unblocked session
before Q2. Corrected the [golden client](../../test/cli/test_golden.py)
which previously sent requests with A2. A [runner regression](../../test/test_hil_boot.py)
checks that a queued bootstrap leaves provisioning unresolved.

Only a matching owner exchange can call the controller opener. The
binding uses the copied unit label, exact BOM, one address at 100 kHz,
a fresh transport and only the session option. The [direct CLI](../../examples/common/Tmp11xCli.cpp)
blocks a missing session callback or conflicting optional callbacks.
The observation startup rejects the reserved `program` name.
[Native tests](../../test/cli/s3_console.cpp) exercise both real adapter
templates on SDK doubles, the partition double and the fake device.
On all six models, two issued words survive controller replacement
and verify after fresh idle proof and a witnessed power cycle. A lost
unlock ACK retires each adapter and still requires verification even
with no issued location.

Two independent read-only reviews identified the same failure.
[`CliConsole`](../../examples/common/CliConsole.h) trusted a read count
of `SIZE_MAX` after admission. The next turn could parse stale bytes
and advance beyond the receive buffer. Verified the path and changed
the console to retire on an invalid read or write count. Both port
helpers preserve negative errors. Regression tests repeat turns after
failure with another request queued and check zero sensor traffic.

The pinned Arduino 3.3.11 `cores/esp32/HWCDC.cpp` lines 226-239,
415-418 and 528-623 and IDF 5.5.5
`components/esp_driver_usb_serial_jtag/src/usb_serial_jtag.c` lines
146-151 and 242-290 show why USB remains a separate gate. RX queue
exhaustion can silently lose data. HWCDC can replace output on
disconnect. See the [capacity and continuity requirements](../firmware-cli-handoff.md#protocol-2-receipts).
No firmware entry point, serial permission or accepted image changed.

### Startup checks

Used CMake 4.0.1, MinGW GCC 15.1.0, Python 3.12.10 and managed
PlatformIO 6.2.0. Artifacts are under `build/p61/gate`. The first
test needed a seeded fake cell image and the actual first confirmed
poll ID for reopening. The cross-builds caught an Arduino `cli()`
macro collision and a possibly uninitialized packet in the silent
IDF probe. Renamed the accessor to `processor()`, initialized the
buffer and repeated both builds. Managed PlatformIO reported the uv
cache access warning and used installed esptool 5.3.0.

| Check | Result |
| --- | --- |
| `python -B build/p61/gate/focused.py configure build headers`, then `python -B build/p61/gate/focused.py ctest` | Same Release selection as [Boot checks](#boot-checks) in `build/p61/host`. Built 30 targets and header checks. Passed 44/44 tests in 152.68 s after review. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| `python -B test/test_hil_boot.py build/p61/host/tmp11x_cli_direct_program_fixture.exe`, `.\build\p61\gate\trap.ps1` | 11 boot tests passed. Release with `-fsanitize=undefined -fsanitize-undefined-trap-on-error` in `build/p61/gate/trap` passed both adapters, PROGRAM, direct PROGRAM, PROGRAM golden, owner and boot, 7/7 in 44.30 s. |
| `.\build\p61\gate\arduino.ps1`, `.\build\p61\gate\idf.ps1`, `python -B build/p61/gate/check_links.py` | Repeated after the console fix. All 21 workflow selections and ten existing S3 CLI links passed. No PROGRAM grammar in BIN or ELF. All ten dirty receipts rejected. |
| `.\build\p61\gate\final\final-arduino.ps1`, `.\build\p61\gate\final\target-idf.ps1`, `python -B build/p61/gate/final/layout.py` | Both compilers instantiated startup against the actual transport types. `xtensa-esp32s3-elf-nm -C` showed `checkStartup` in both link objects. The isolated probes discarded that function and the command processor. Boot and storage symbols, one app, table MD5, full Arduino merged image and IDF flash list passed. Last sectors end at 0x61000 and 0x40000, both below 0x290000. |
| `python -B build/p61/gate/probe.py`, `python -B build/p61/gate/example.py`, `python -B build/p61/gate/bench.py 2`, `python -B build/p61/gate/cancel.py` | Twelve fresh opens across six models, PENDING 3, CLEAN 7 and eight cancellation boundaries passed. |
| Runner, serial, serial segment, budget and firmware image checks in [Storage checks](#storage-checks) | Passed 70, 50, eight, 16 and 18 tests. Replayed `python -B build/p61/serial/examples.py` against ten clean flash sets and all 52 accepted v1 rows including four with trace. |
| Reference, register, ledger and package commands in [Storage checks](#storage-checks) | Passed 14 pinned PDFs, six maps, 35 ledger tests and nine package regressions. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. |

## S3 unit and USB

Phase b continues from `286f19dbb730357dddcea329df0f0f8fbb015538`.
The 33 paths and subject matched the previous request over `c762165`.
The wrapper passed 74 native tests on the edits before commit
(`20261215-085028-native-19084`). Its log confirmed commit at 08:52:48
and main equality with origin/main at 08:52:52 Prague time on 2026-12-15.

Reused the [entry evidence](#input-evidence) for `cli-full-features`
and `hil-runner-v2`. Rechecked the clean local TMP1x2 runner at
`0d5b1ab0858db48cb7ce5210097498e2b95461ca`. Its restart handling
cannot establish the physical unit. Rechecked the unlock sequences
and EUN tables in SBOS740A pp. 17–18 and 29, SNOSD82D pp. 18–19
and 30 and SNIS236 pp. 20–21 and 37. No sensor register rule changed.

The [console](../../examples/esp32/S3ProgramConsole.h) now reads the
exact BOM and physical label from an independent read-only sector.
I chose a second sector for the owner's individual first-use permission
so the firmware can spend it without changing the assignment.
The [storage owner](../../examples/esp32/S3ProgramStorage.cpp) checks
both records before B2 and on claim. A matching explicit request must
consume and verify the permission before creating generation one.
An erased log after that point cannot restore first use. A zero-byte
interruption still needs the unresolved external intent to prevent
retry. The [layout](../firmware-cli-handoff.md#program-flash-layout)
reserves these sectors outside both application flash sets.
Read-only flags and checksums do not protect against external replacement.

The [S3 USB adapter](../../examples/esp32/S3ProgramUsb.h) uses one
IDF driver on both frameworks. Arduino HWCDC can discard RX and replace
TX on disconnect (3.3.11 `cores/esp32/HWCDC.cpp` lines 226–253,
268–291, 407–424 and 528–623). IDF also ignores the RX ring insertion
result. Require a single LF-terminated frame, 512-byte rings, at most
257 bytes including queued input and no outstanding TX before reading.
Retire the stream on a reported disconnect, latched reset, substituted
port, visible suffix or failed console turn. The owner must exclude
competing host processes and abandon interrupted sessions. No physical
continuity or authentication claim.

Checked IDF 5.5.5 at `b774170ff46c393eeb5e495ea37936038d3f4f4f`.
Under `components/esp_driver_usb_serial_jtag/src`, see
`usb_serial_jtag.c` lines 67–151, 160–290, 292–315 and 357–385,
and `usb_serial_jtag_connection_monitor.c` lines 32–90. Rechecked
`components/esp_partition/partition.c` line 189 and
`partition_target.c` lines 67–127. The IDF configure step warned
about Git ownership. A command-scoped safe directory check confirmed
HEAD. Git flagged the USB driver header, source and S3 LL header
for line endings. All three files matched their Git blobs byte for
byte. The SOF monitor matched after CRLF normalization.

### Unit and stream review

Two independent read-only reviews examined the working changes.
Verified and fixed three findings.

- The new action check masked stale-generation and PENDING mismatch
  cases in the [boot tests](../../test/cli/s3_storage.cpp). Open
  those with the ordinary permission and check first-use rejection
  separately on an otherwise valid open.
- Queue acceptance could admit input before delivery of the preceding
  reply. Check `usb_serial_jtag_wait_tx_done(0)` before reading.
  The [SDK double](../../test/cli/s3_usb.cpp) tests backpressure and
  rejects queued input during a delayed transmission.
- Another port could finish an earlier stream's partial request.
  Pin the first port through teardown. [Console tests](../../test/cli/s3_console.cpp)
  substitute ports during A2 and Q2 and check zero sensor traffic.

### Unit and stream checks

Used CMake 4.0.1, MinGW GCC 15.1.0, Python 3.12.10, managed PlatformIO
6.2.0 and Xtensa GCC 14.2.0. Logs and scripts are under `build/p61/unit`.
The first native build caught a signed subtype comparison against the
SDK double. Changed the expected subtype to an eight-bit field.
Running the trap build in the IDF shell then failed six tests.
The native programs exited with Windows loader error `0xc0000139`,
leaving the pipe tests without a challenge. Reproduced on the same
executable after IDF activation. The Xtensa and RISC-V runtime DLLs
preceded MinGW's. Putting MinGW first restored exit zero. Repeated the
suite in a fresh native shell. See `activated-trap-tests.log` and
`trap-tests.log`. Managed PlatformIO reported the uv cache access
warning and linked with the installed esptool 5.3.0.

| Check | Result |
| --- | --- |
| `python -B build/p61/unit/focused.py configure build headers`, then `python -B build/p61/unit/focused.py ctest` | Repeated the [startup selection](#startup-checks) in `build/p61/host`. Built 30 targets and header checks. Passed 44/44 Release tests in 146.58 s. Exact commands start `configure.log`, `build.log`, `headers.log` and `ctest.log`. |
| `.\build\p61\unit\trap.ps1`, `python -B test/test_hil_boot.py build/p61/host/tmp11x_cli_direct_program_fixture.exe` | Release with `-fsanitize=undefined -fsanitize-undefined-trap-on-error` in `build/p61/unit/trap` passed the same seven focused tests in 43.72 s. All 11 boot tests passed. |
| `.\build\p61\unit\arduino.ps1`, `.\build\p61\unit\idf.ps1`, `python -B build/p61/unit/check_links.py` | All 21 workflow selections and ten existing S3 links passed. No PROGRAM grammar in BIN or ELF. All ten dirty receipts rejected. Later review fixes affect only the separate PROGRAM adapter and native tests. |
| Both generator commands from [Storage checks](#storage-checks) with output in `build/p61/unit`, `.\build\p61\unit\final\target-idf.ps1`, `.\build\p61\unit\final\final-arduino.ps1`, `python -B build/p61/unit/final/layout.py` | Fresh probe directories for the changed CSVs. Repeated both links after review. One app each, exact table bytes, MD5, full Arduino merged image and IDF flash list passed. Last sectors end at 0x5B000 and 0x43000. `xtensa-esp32s3-elf-nm -C` found `checkStartup` in both objects and assignment, RX count and TX completion in both ELFs. The probes discard the command processor. |
| `python -B build/p61/unit/probe.py`, `python -B build/p61/unit/example.py`, `python -B build/p61/unit/bench.py 2`, `python -B build/p61/unit/cancel.py` | Twelve fresh opens on six models, PENDING 3, CLEAN 7 and eight cancellation boundaries passed. |
| Runner, serial, serial segment, budget and firmware image commands in [Storage checks](#storage-checks) | Passed 70, 50, eight, 16 and 18 tests. `python -B build/p61/serial/examples.py` checked ten clean flash sets from `c0ef83d` and 52 accepted v1 rows including four with trace. |
| Reference, register, ledger and package commands in [Storage checks](#storage-checks) | Passed 14 pinned PDFs, six maps, 35 ledger tests and nine package regressions. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. |

## PROGRAM layout and USB transmission

Phase b continues on `286f19dbb730357dddcea329df0f0f8fbb015538`.
The 33 paths from the [unit and USB work](#s3-unit-and-usb) matched the
deferred request. The wrapper stopped before commit at 09:24:57 Prague
time on 2026-12-15. Its `20261215-092217-native-31752/04.log` records
72/74 passing. In `hil_runner_program` and `hil_runner_program_pair`,
four sessions expired before sending a confirmed poll and two child
processes exceeded 20 seconds. Both use the simulated fixture, outside
the new USB and enrollment path. The exact source of the host delay
was not measured.

The failing run overlapped two PROGRAM suites using synchronous
ledger checks and disk flushes. [CTest](../../CMakeLists.txt) now keeps
the five Windows PROGRAM suites that exercise these paths from competing
for disk time. The [fixture](../../test/test_hil_program.py) uses a
fresh directory under `build/` like the owner and boot tests. No timeout,
concurrency assertion, grant check or durability step changed.

Two fresh independent reviews inspected the deferred code, SDK sources
and test logs. The storage review confirmed enrollment order and
partition isolation. The USB review found a race between writes.
Verified in IDF 5.5.5 `usb_serial_jtag.c` lines 116–138, 225–230
and 277–315. The previous packet's completion interrupt could signal
idle between taking the semaphore and enqueueing a new packet. The
[new regression](../../test/cli/s3_usb.cpp) failed on the second
write before the fix. The adapter now waits for idle before each
write as well as each read. A busy port returns zero progress.
The [startup test](../../test/cli/s3_console.cpp) stalls a two-packet
challenge and checks the exact bytes before enrollment.

The [offline checker](../../tools/check_fixture_flash.py) now verifies
both [PROGRAM layouts](../firmware-cli-handoff.md#program-flash-layout)
without accepting a profile. It checks the generated table digests,
sector bounds, S3 headers, appended hashes, Arduino OTA data and entire
merged image, or IDF's complete three-file selection. Reused the same
payload bytes when recording ordinary flash manifests. The layout check
cannot produce a receipt, install the owner records or authorize upload.

### Deferred checkpoint checks

Same native and MCU tool versions as [unit and stream checks](#unit-and-stream-checks).
Logs and replay scripts under `build/p61/resume`. The IDF configure step
reported SDK ownership again. Verified HEAD `b774170` with a command-local
safe directory. Managed PlatformIO reported the uv cache warning and
linked with installed esptool 5.3.0. Rechecked the clean TMP1x2 runner
at `0d5b1ab` and reused the same silicon evidence. No sensor rules changed.

| Check on the edits | Result |
| --- | --- |
| `ctest --test-dir build/p61/host -C Release -j 4 -R '^hil_runner_(program\|program_pair\|program_restart\|campaigns\|trace_sweep\|boot)$' --output-on-failure --no-tests=error` | First scheduling replay passed 6/6 in 172.37 s. |
| `python -B build/p61/resume/focused.py configure build headers`, then `python -B build/p61/resume/focused.py ctest` | Built 30 targets and header checks. Passed 44/44 Release tests at `-j 4` in 193.17 s including both previously failing suites. Commands start each named log. Repeated the affected image suite below after checker edits. |
| `.\build\p61\resume\trap.ps1` | Seven focused UBSan trap tests passed in 45.36 s in `build/p61/unit/trap`. |
| `.\build\p61\resume\final-arduino.ps1`, `.\build\p61\resume\target-idf.ps1`, both generators from [storage checks](#storage-checks) into `build/p61/resume`, `python -B build/p61/resume/layout.py` | Two fresh S3 probe links. Tables match generated bytes. Last sectors end at 0x5B000 and 0x43000. The probes discard the command processor. |
| `python -B tools/test_check_firmware_image.py`, `ctest --test-dir build/p61/host -C Release -R '^firmware_image_regressions$' --output-on-failure --no-tests=error` | Passed 19 image tests and the registered suite. Rejected ordinary and mixed tables, extra or overlapping writes, erase options, duplicate keys, stale padding and full-chip images. |
| `python -B build/p61/resume/archives.py`, `python -B build/p61/serial/examples.py`, `python -B build/p61/unit/check_links.py` | Both new probes passed layout only. All ten archived `c0ef83d` flash manifests matched byte for byte and failed PROGRAM selection. Rechecked 52 v1 rows including four with trace, 21 job selections and ten existing dirty links with no import. |
| `python -B build/p61/resume/probe.py`, `example.py`, `bench.py 1`, `cancel.py` in the same folder | Verified twelve fresh opens on six models, PENDING 3, CLEAN 7 and eight interrupted visits with both charges held. |
| Runner, serial, serial segment, budget, reference, register, ledger and package commands from [storage checks](#storage-checks) | Passed 70, 50, eight and 16 offline tests, 14 pinned PDF hashes, six register maps, 35 ledger tests and nine package regressions. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. The wrapper owns the new full native run and commit. |

## S3 PROGRAM firmware

Phase b continues on `7b51221a5620430f24b20ab536e25b5e4b8e2124`.
History confirms all 35 paths over `286f19d`, including the deferred
edits. The wrapper's `20261215-094553-native-56208` receipt covers
74 passing tests on those edits before commit. The 2026-12-15 Prague
log records the commit at 09:49:15 and main equal to origin/main at
09:49:18. This evidence predates the following changes.

The [Arduino](../../examples/arduino/main.cpp) and
[IDF](../../examples/esp_idf/basic/main/main.cpp) S3 PROGRAM builds
share [one boot path](../../examples/esp32/S3ProgramFirmware.h).
They allow two seconds for USB enumeration and require a nonzero
challenge, local unit, exact model, separate enrollment state and
the owner's session and independent generation. Only a successful
exchange opens I2C at 100 kHz for the single direct target at `0x4B`.
The board starts no ordinary parser on failure. Port loss retires
this boot. An external owner must witness power changes. The builds
have no power, restart, scratch, general call or alert response command.
An application image supplies neither authentication nor a fixture grant.

The two [new link jobs](../firmware-cli-handoff.md#program-flash-layout)
use fresh directories and the dedicated single-app tables. Creation
requires the exact seven classes and checks the physical layout and
linked grammar. Import checks the archived application, ELF, map,
singleton receipt and all flash payloads against the complete manifest.
The serial runner rejects the profile before port open.

Two independent read-only reviews found gaps. Both were reproduced.

- Arduino's prebuilt SDK mirrors the primary VFS console to USB
  even with HWCDC disabled. IDF 5.5.5 `vfs_console.c` writes to
  both descriptors and `usb_serial_jtag_vfs.c` registers the secondary
  output before setup. Redirect only that registration to nullfs in
  the PROGRAM link. Refuse startup if the redirect failed. In the
  reviewed ELF, `xtensa-esp32s3-elf-objdump -d --disassemble=__esp_system_init_fn_init_vfs_usj_sec`
  shows a call to `__wrap_esp_vfs_register_fs`. The matching `nm -C`
  shows nullfs and the USB driver with no HWCDC methods. Native IDF
  selects UART and no secondary console.
- Explicit settings could write straight to an inventory without
  verifying an archive. The new regression first failed for both
  backends. Receipt creation now requires a fresh adjacent
  `image-receipt.json` under the writer lock. Other destinations
  require a verified import. The temporary receipt tests also reject
  altered manifests and a missing Arduino redirect.

### S3 firmware checks

Logs and local command scripts are in `build/p61/mcu`. The managed
PlatformIO wrapper used the local `build/p34-cache` packages and a
copy of `platformio.ini` with the installed Xtensa toolchain selected
by symlink. The offline package refresh failed on uv cache access.
The links used installed esptool 5.3.0.
The first IDF build failed on `esp_partition.h`. IDF collects dependencies
before the profile setting is available, so the app always declares its
private storage dependencies. Fresh builds passed with Arduino 3.3.11
and native IDF 5.5.5. Both use Xtensa GCC 14.2.0.
IDF again reported SDK directory ownership during configuration.
Verified SDK HEAD `b774170` with a command-local safe directory.
The [source audit](#input-evidence) and previous silicon evidence still
apply. No register mask, timing or EEPROM rule changed.

The initial focused Release run passed 43/44 in 221.26 s. In
`ctest-overlap.log`, `hil_runner_program_pair` overlapped the campaign,
trace sweep and fixture tests. Two restoration dispatches expired in
`_send` before a confirmed poll and a CLI child reached its 20-second
timeout. The existing ledger lock excluded other PROGRAM suites,
but allowed unrelated campaigns to run concurrently. The elapsed time
cannot identify the exact source of the host delay. Windows CTest now
runs the paired sweep alone. It passed in 88.14 s. Transport deadlines,
process limits, ledger durability and in-test concurrency are unchanged.

| Commands | Evidence |
| --- | --- |
| `python -B build/p61/mcu/focused.py configure build headers`, then `python -B build/p61/mcu/focused.py ctest` | Repeated [deferred checkpoint checks](#deferred-checkpoint-checks) with the Windows scheduling change. Passed all 30 Release targets, headers and 44/44 tests in `build/p61/host` with CTest `-j 4` in 204.40 s. Exact commands start the four corresponding logs. |
| `.\build\p61\mcu\trap.ps1` | Seven focused UBSan trap tests passed in 45.56 s in `build/p61/unit/trap`, including both adapters, direct PROGRAM, PROGRAM transcripts, owner and boot. |
| `.\build\p61\mcu\arduino.ps1 review` and `.\build\p61\mcu\idf.ps1 review` in separate shells | Both PROGRAM applications linked. The inputs match the [build instructions](../firmware-cli-handoff.md#program-flash-layout). Both passed `python -B tools/check_fixture_flash.py <directory> <backend> --program-layout-only` in `review-arduino/esp32s3program` and `review-idf`. |
| `.\build\p61\mcu\other-arduino.ps1`, `.\build\p61\mcu\other-idf.ps1`, `python -B build/p61/mcu/check_links.py` | Matched all 23 workflow CLI selections and checked twelve S3 application BIN, ELF and map sets including address, retained, dedicated, broadcast and ARA. Only the two PROGRAM applications contain the direct commands. All twelve dirty receipt attempts failed as required. Digests in `check_links.log`. |
| `python -B tools/test_check_firmware_image.py` and runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 offline tests respectively. Inventory creation and import tests use temporary artifacts. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Passed 14 pinned PDF hashes, six model maps, 35 ledger tests and nine package regressions. |
| `python -B build/p61/mcu/receipts.py review dirty`, `python -B build/p61/resume/archives.py`, `python -B build/p61/serial/examples.py` | Both documented creation commands rejected the dirty source stamp. Ten archived `c0ef83d` flash manifests matched byte for byte. All 52 accepted v1 rows including four with trace still parse. Both segment examples passed offline. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. The wrapper owns the new full native run and commit. |

## Serial PROGRAM boot

Phase b continues on `a1f6f869f02a9c51bccf0d8ba20b9f99ed8719e6`.
History confirms all 32 requested paths over `7b51221`. The wrapper
receipt `20261215-101535-native-54324` passed 74/74 on those edits
before commit. The 2026-12-15 Prague log records the commit at 10:19:05
and main equal to origin/main at 10:19:08. This receipt predates the
serial verifier.

### Clean PROGRAM imports

Before editing, ran `.\build\p61\mcu\arduino.ps1 clean1` and
`.\build\p61\mcu\idf.ps1 clean1` in separate shells. Both linked in
fresh directories with the [S3 firmware toolchains](#s3-firmware-checks).
The managed wrapper reported the uv cache access warning and used
installed esptool 5.3.0. IDF reported SDK directory ownership. Verified
SDK HEAD `b774170` with a command-local safe directory.

`python -B build/p61/mcu/receipts.py clean1 clean` ran the
[documented commands](../firmware-cli-handoff.md#program-flash-layout)
for each job, created the singleton receipt and full flash manifest,
imported into `build/p61/mcu/clean1-a1f6f86.json` and checked both sets
again. See `clean1-receipts.log` in the same directory for commands,
source and ELF/BIN digests. Both are protocol 2, profile `program`,
direct address 75 at 100 kHz. Keep the two sets separate from the
tracked inventory.

| Build directory under `build/p61/mcu` | SHA-256 of `flash-set.json` |
| --- | --- |
| `clean1-arduino/esp32s3program` | `a65947ef88a14adc464e4fc66404863d330a0a6989b7bb90880c49da9a9ad2c4` |
| `clean1-idf` | `0b8fc985abaabbedf33ba27a21cc90b0396f7d3433c135f601ea53db5ee200c2` |

### Serial admission and review

The [owner verifier](../../tools/hil_tmp11x_program_serial.py) checks
the selected inventory row, complete flash archive, manifest digest,
original grant and any reviewed interpretation. Both selections must
pass the existing model, budget and consent rules. The controller must
already be enrolled. The [checkpoint](../architecture.md#serial-boot-checkpoint)
binds the entire unit record independently of the ledger's own checksum.
The owner supplies and protects it. Replacing both records together
is outside this check. There is no automatic creation or repair.

The verifier claims the boot under both locks before A2, rereads
authority before every partial write and checks the first R2 on the
same exclusive port. It closes the port without Q2. A lost reply leaves
the intent outstanding. An interrupted pair of file replacements
leaves a mismatch. A PENDING reply must restore the original result
request and unsafe state. No test issued a physical command. No
serial programming mode or grant was added.

Two independent read-only reviews found gaps. Reproduced both in
[the serial suite](../../test/test_hil_program_serial.py) before fixing them.

- A matching digest could cover a malformed pending correlation.
  Six cases reached port open, including a token containing LF.
  Require canonical session text from a recorded boot, positive
  32-bit tokens and ordered, bounded request IDs before opening.
  See `correlation-red.log`.
- A disconnect during the last nonblocking read could clear the
  intent. Check connection state after that read and again before
  accepting R2. The regression now retains the intent. See
  `disconnect-red.log`.

The clean read-only TMP1x2 checkout remains at `0d5b1ab`. Its runner
rejects an interrupted session. TMP11x also checks the independent
owner history and archive. Reused the stage 60 and 61 EUN evidence
in SBOS740A pp. 17–18 and 29, SNOSD82D pp. 18–19 and 30 and SNIS236
pp. 20–21 and 37. The boot exchange performs no sensor transfers and
changes no silicon interpretation.

### Serial boot checks

Local commands and logs are under `build/p61/admit`. Used Python
3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0.

| Commands | Evidence |
| --- | --- |
| `python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe` | Passed 11 tests after review. The first pending test reused the fixture's session and correctly saw no A2. Separated the two test sessions and kept explicit replay refusals. |
| `python -B build/p61/admit/clean.py` | Both clean imports passed through the verifier on a serial double. Each sent exactly one A2. Ordinary serial admission rejected both. |
| `python -B build/p61/admit/focused.py configure build headers`, then `python -B build/p61/admit/focused.py ctest` | Repeated [S3 firmware checks](#s3-firmware-checks) with `hil_runner_program_serial` registered. Passed 30 Release targets and headers in `build/p61/host`, then 45/45 focused tests at `-j 4` in 198.23 s. Exact commands start the four corresponding logs. |
| `.\build\p61\admit\trap.ps1` | Passed 8/8 focused Release tests with `-fsanitize=undefined -fsanitize-undefined-trap-on-error` in `build/p61/unit/trap` in 48.50 s. |
| `python -B tools/test_check_firmware_image.py`, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 offline tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 PDF hashes and six model maps. Passed 35 register ledger and nine package regression tests. |
| `python -B build/p61/resume/archives.py`, `python -B build/p61/serial/examples.py` | Ten earlier clean S3 flash sets, both segment examples and all 52 accepted v1 rows including four with trace passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. The wrapper owns the new full native run and commit. |

## Protected paired reservations

Stage 61 b continues from `b875c77367f43bead0a13898964e7d2232597412`.
Verified the 22 requested paths over `a1f6f86` and the wrapper's
`20261215-103427-native-67380` receipt for 75/75 tests on the edits
before commit. The run log records the commit at 10:38:01 and main
equal to origin/main at 10:38:05 Prague on 2026-12-15. Reused the
[entry audit](#input-evidence) and the [serial boot](#serial-program-boot)
source evidence. The read-only TMP1x2 checkout remained clean at
`0d5b1ab`. Kept its interrupted-session refusal. TMP11x also checks
a live unit digest and both durable records.

### Scope and evidence

This advances `hil-runner-v2` using the existing `cli-full-features`
boot, capture and job evidence. No wire schema, firmware, register
interpretation or inventory changed. The [serial helper](../../tools/hil_tmp11x_program_serial.py)
keeps one exclusive port from B2 through the [five requests](../cli-protocol.md#direct-program-boot).
The original grant, reviewed selections, inventory, image and full
archive must still match on each fragment and protected publication.
The external witness covers a fresh reload, the same target, stable
power, exclusive ownership and no intervening writes. The helper
does not control power or establish those conditions.

The [budget](../../tools/hil_tmp11x_budget.py) and [owner](../../tools/hil_tmp11x_owner.py)
now share both locks for reservation, journal changes, restoration
admission and reconciliation. The protected unit marker belongs to
external enrollment. An older unmarked record cannot substitute for
this checkpoint. Keep the original history and both files. Never
infer a replacement from the device. Both charges survive an open
visit, including verified first-job skips. Publish the ledger first
for a hold and last for a verified closure. Split publication blocks
further use. A live issuer rejects even a matching older pair.
Protection across process loss still depends on independent owner
storage. There is no authentication claim.

The [serial tests](../../test/test_hil_program_serial.py) replay
the compiled golden capture with a port double. They exercise further
journal transitions with compiled fixture results separately. An
uncertain location attempt keeps the paired debit. A pending restart
can verify release and record the missing trace words but cannot
start another job. The fixture's simulator controls never enter the
serial transcript.

### Paired reservation review

Two fresh read-only reviews covered ledger integrity and destructive
observations independently. Checked their findings against the diff
and sources and added regressions. See `build/p61/paired/review-red.log`.

- Pending history could disagree with the granted targets, masks,
  preimage or issued locations. Recheck the ordered intent and
  observation history against the selected phase. Reject unexpected
  writes even before publishing an intent.
- The journal could grow after retrieval, yet a new boot could not
  add required post-release trace words. Freeze the terminal and
  issued list. Allow only missing postimages after a matching successful
  release. The first fix checked the fresh session on the original
  journal entry. The restart test exposed that error. Check the visit
  session on the entry and the fresh session on release.
- The witness was separate from the selection checked in reviewed
  prose. Bind the exact `power_on_image` array before opening.
- Generic counter parsing ignored extra segment fields. Reject them
  on either direct snapshot. Require zero attempts before the read
  that can clear CONFIG flags. A fresh binding has no startup proof
  on its ID row. Check this and the existing startup interval against
  [bind](../../src/TMP11x.cpp) and [capture](../../src/PowerOnImage.cpp).

### Paired reservation checks

Logs and local command drivers are under `build/p61/paired`. Used
Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0. Managed PlatformIO
6.2.0 was available through `scripts/pio.cmd`.

The first focused run passed 44/45 tests. The paired sweep hit two
dispatch deadlines and a 20-second CLI child timeout. See
`ctest-overlap.log`. Although CTest isolated that suite, separate
archive and Python checks ran alongside it. Keep those commands
outside the paired sweep. No deadline or assertion was changed.

| Commands | Evidence |
| --- | --- |
| `python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe` | Passed 23 tests including two-file interruption, competing locks, rollback, fragmented requests, failed acknowledgements, stale or mixed frames and verified skip accounting. |
| `python -B build/p61/admit/clean.py`, `python -B build/p61/paired/real_sets.py` | Reused both clean PROGRAM flash sets from `build/p61/mcu/clean1-a1f6f86.json`. Both passed boot and separate reservation on a double. Each reservation sent exactly five Q2 requests. Ordinary serial admission refused both. |
| `python -B build/p61/paired/focused.py configure build headers` | All 30 Release targets and isolated headers passed in `build/p61/host`. The first line of each log records the expanded command. |
| `python -B build/p61/paired/focused.py ctest` | With no other check batch running, all 45 focused Release tests passed at `-j 4` in 214.65 s. The paired sweep passed in 78.03 s. |
| `.\build\p61\paired\trap.ps1` | Passed 8/8 focused Release tests with `-fsanitize=undefined -fsanitize-undefined-trap-on-error` in `build/p61/unit/trap` in 58.11 s. |
| `python -B tools/test_check_firmware_image.py`, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 PDF hashes and six model maps. Passed 35 register ledger and nine package regression tests. |
| `python -B build/p61/resume/archives.py`, `python -B build/p61/serial/examples.py` | Ten earlier S3 flash sets, both segment examples and all 52 accepted v1 rows including four with trace passed. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. The wrapper owns the new full native run and commit. |

## Serial PROGRAM dispatch

Stage 61 b continues on main from
`82db38798e602923f417bac68ff2c0153e6f58ce`. Verified the 19 requested
paths over `b875c77`. The wrapper receipt `20261215-110149-native-72892`
passed 75/75 native tests on those edits before commit. The run log
records the commit at 11:05:34 and equality with origin/main at
11:05:37 Prague on 2026-12-15. Reused the [entry audit](#input-evidence).
The clean read-only TMP1x2 checkout remained at `0d5b1ab`. Kept its
inconclusive outcome on interruption and the TMP11x holds on each unit.

### Polling and retrieval

This advances `hil-runner-v2` against the existing `cli-full-features`
[direct protocol](../cli-protocol.md#direct-program-boot). No change
to firmware, CLI grammar, accepted inventory or silicon policy.
Rechecked the programming flow, BUSY flag and pointer map in SBOS740A
pp. 6, 17–18, 24, 29, SNOSD82D pp. 7, 18–19, 25, 30 and SNIS236
pp. 8, 20–21, 32, 37. The seven-millisecond programming time is typical.
The [driver](../../src/Programming.cpp) checks idle after its minimum
wait. The [budget](../../src/OperationBudget.cpp) adds a clock tick.
A pending wait can expire during the final clock check inside a poll.

The [serial owner](../../tools/hil_tmp11x_program_serial.py) starts the
first manual job on the original exclusive stream after both debits.
It checks the token, generation, request and passive counters for
admission, each confirmed poll and retrieval. It checks the original
authority, flash set and protected history on each fragment. The
[journal](../../tools/hil_tmp11x_budget.py) covers each write from the
earliest poll that could issue it. A later observation names the poll
that reported a transfer or ended that intent. Extra CONFIG, guard
or BUSY reads never advance the location. Counter deltas alone cannot
prove which physical address or word was written.

The [shared verifier](../../tools/hil_tmp11x_program.py) checks original
words, masks, callback outcomes and final idle evidence. Only the
native fixture requires a fixed read sequence. The serial check also
allows new CONFIG flags. Both charges remain held on every exit.
Retrieval may leave PENDING even with no issued locations. A clean
skip supplies no release for the paired visit.

### Dispatch evidence review

Two independent read-only reviewers checked EEPROM safety and result
evidence. Reproduced the following issues against the working diff.
The eight-test subset initially reported seven assertion failures and
one error, then passed. See `build/p61/polls/review-red.log` and
`review.log`.

- A stale wake tick could suppress an intent before a lost reply.
  Publish at the minimum read count even when the reported tick
  still calls for a read. Reject a contradictory write observation.
  Require each observation request ID to be at least its intent ID
  and less than the next intent or retrieval ID.
- Expiry can win over a pre-START refusal and leave no last word.
  Preserve the refusal without treating a null value as a BUSY read.
  A failed second unlock check at expiry implies a preceding BUSY
  observation and requires the power-cycle veto.
- The second read after shutdown is a guard. Reject possible CONFIG
  flag loss there. Match the last successful original word and its
  timestamp to the corresponding observation, including a complete skip.

The [serial suite](../../test/test_hil_program_serial.py) now checks
pointer 7 as data on TMP116/N and signed offset on TMP117/M/N and
TMP119. All six model cases initially received a duplicate banner because
the new double lacked its response callback. Installed the existing
per-request callback. Each model now replays the compiled responses
and matches the actual Q2 bytes. The disposable fixture's enrollment
stays on its private pipes. No fixture control enters the serial stream.

### Serial dispatch checks

Used Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0.
`.\scripts\pio.cmd --version` confirmed managed Core 6.2.0.
Tested the edits over `82db387`. Logs are in `build/p61/polls`
and `build/p61/paired`. The latter contains the expanded CMake
and CTest commands. The wrapper owns the new native run and commit.

| Commands | Evidence |
| --- | --- |
| `python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe` | Passed 35 tests. Coverage includes repeated and elapsed waits, a zero wake tick, interrupted fragments, changed grant, archive and ledger, missing or mixed replies, wrong token, generation, targets and idle timing. |
| `python -B build/p61/paired/focused.py configure build headers`, then `python -B build/p61/paired/focused.py ctest` | Passed 30 Release targets and isolated headers in `build/p61/host`, then 45/45 tests at `-j 4` in 222.45 s. The paired sweep passed in 74.67 s. No overlapping check batch. |
| `.\build\p61\paired\trap.ps1` | Passed 8/8 focused Release tests with `-fsanitize=undefined -fsanitize-undefined-trap-on-error` in `build/p61/unit/trap` in 76.22 s. |
| `python -B build/p61/admit/clean.py`, `python -B build/p61/paired/real_sets.py`, `python -B build/p61/polls/real_sets.py` | Both clean PROGRAM archives from `build/p61/mcu/clean1-a1f6f86.json` passed separate boot, reservation and manual dispatch tests on the double. Each dispatch used 37 Q2 requests and reached generation 3 PENDING. Ordinary serial admission refused both. |
| Firmware image, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 pinned PDF hashes and six model maps. Passed 35 ledger and nine package regression tests. |
| `python -B build/p61/resume/archives.py`, `python -B build/p61/serial/examples.py` | Passed ten earlier clean S3 flash sets, both direct segment examples and all 52 accepted v1 rows including four with trace. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. |

## Serial PROGRAM reload

Stage 61 b continues on main from
`87793f89b85ed14d9bc13d3abfbe7dd948026536`. The previous commit
matched the 17 requested paths over `82db387`. Wrapper receipt
`20261215-125138-native-58656` passed 75/75 native tests on the edits
before commit. The run log records the commit at 12:55:33 and equality
with origin/main at 12:55:37 Prague time on 2026-12-15. Reused the
[entry audit](#input-evidence) and stage 60 commissioning contract.
The clean read-only TMP1x2 checkout remained at `0d5b1ab`. Kept its
inconclusive interruption outcome. Recovery here also requires the
unit ledger and independent controller checkpoint.

### Direct verification and accounting

The [serial path](../../tools/hil_tmp11x_program_serial.py) advances
`hil-runner-v2` against the existing `cli-full-features`
[direct verification](../cli-protocol.md#direct-program-verification).
Rechecked programming, BUSY, CONFIG persistence and read effects in
SBOS740A pp. 6, 17–18, 26, 29, SNOSD82D pp. 7, 18–19, 27, 30 and
SNIS236 pp. 8, 20–21, 34, 37. The minimum programming wait is driver
policy. A typical time cannot prove completion. No changes to silicon
policy, firmware, grammar or inventory.

- Use the retrieved token on the original port. A fresh PENDING boot
  must have zero transfers and uses the saved result request as token.
  Never reissue a poll or start a new job on that boot.
- Check the single timed idle read. Only then call the separate
  [witness](../testing.md#serial-program-reload) under both file locks.
  Recheck authority and counters. The [owner](../../tools/hil_tmp11x_owner.py)
  saves the witness with the next generation intent before reload.
  No simulator event or power control enters the serial stream.
- Compare the returned plan with the saved targets, original ID, masks,
  unlock outcome and write timestamp. Count the ID, guard and every
  issued read. Allow additional BUSY checks within the dispatch and
  timing limits. Counts alone cannot identify the physical transfers.
  The raw transcript retains an incomplete prefix. A partial, lost or
  contradictory response leaves the release intent outstanding.
- Complete locked readback advances the controller even on mismatch.
  Only a match or a full skip permits the new nine-word capture. Record
  ID and all model-specific data words for each issued location.
  Compare the entire stored image, including unselected fields. A lost
  write ACK stays ambiguous even on matching readback. The first
  verified session leaves both holds in place for restoration.

### Serial reload review

Two independent read-only reviewers checked protected history, restart
authority, timestamps and destructive reads. Reproduced the gaps with
the working diff. The new three-test subset reported eight failed
assertions before the fixes. The expanded eight-test subset passed
afterward. See `build/p61/reload/review-red.log` and `review.log`.

- A pending open replaced a conflicting capture selection. Check the
  selection before grant validation and port open on both paths.
- Removing the archive digest could suppress witness validation during
  reconstruction. Require a SHA-256 on every protected visit and check
  the witness based on protected ownership.
- Time the fresh S3 guard from its own clock origin. On the original
  boot bound the shutdown CONFIG timestamp between the last original
  guard and the last possible write. Allow same-tick reads and wrap.
- Preserve pending flags and first-event attribution within a boot.
  Check newly reported flags against the single CONFIG observation
  after a restart or at the full image boundary.

### Serial reload checks

Tested the edits over `87793f8` with Python 3.12.10, CMake 4.0.1 and
MinGW GCC 15.1.0. `.\scripts\pio.cmd --version` confirmed managed Core
6.2.0. Logs are in `build/p61/reload` and `build/p61/paired`. The latter
contains the expanded CMake and CTest commands. The wrapper owns the
standard native run and commit.

| Commands | Evidence |
| --- | --- |
| `python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe` | Passed 49 tests. Replayed compiled Q2/R2 traffic for pointer 7 on six models and CONFIG on TMP117. Checked extra BUSY reads, missing or altered witnesses, stale history, lost authority during power and fragmented reload, wrap, partial readback and mismatch. A failed job with no issued locations still required verification after unlock. |
| `python -B build/p61/paired/focused.py configure build headers`, then `python -B build/p61/paired/focused.py ctest` | Passed 30 Release targets and isolated headers in `build/p61/host`, then 45/45 focused tests at `-j 4` in 256.74 s. Paired sweep passed in 75.56 s. No overlapping check batch. |
| `.\build\p61\paired\trap.ps1` | Passed 8/8 focused Release tests with `-fsanitize=undefined -fsanitize-undefined-trap-on-error` in `build/p61/unit/trap` in 107.58 s. |
| `python -B build/p61/admit/clean.py`, `python -B build/p61/paired/real_sets.py`, `python -B build/p61/polls/real_sets.py`, `python -B build/p61/reload/real_sets.py` | Both clean PROGRAM archives from `build/p61/mcu/clean1-a1f6f86.json` passed boot, reservation, dispatch and reload tests on a double. Each full test used 44 Q2 requests and reached generation 4 CLEAN with both charges held. Ordinary serial admission refused both. |
| Firmware image, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 pinned PDF hashes and six model maps. Passed 35 ledger and nine package regression tests. |
| `python -B build/p61/resume/archives.py`, `python -B build/p61/serial/examples.py` | Passed ten earlier clean S3 flash sets, both direct segment examples and all 52 accepted v1 rows including four with trace. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. |

### Deferred reload checkpoint

The wrapper deferred the 16 paths in `commit_20261215-125703.json`
over `87793f8`. Receipt `20261215-132104-native-48688` passed whitespace,
configure and build. Native CTest failed 1 of 75 tests. In `04.log`,
`hil_runner_program_serial` caught a timeout before the reservation
existed in `test_lost_program_replies`. The log does not identify which
earlier request expired. No commit followed. Rechecked the previous
commit, upstream receipt, manifest order, prerequisites, source pages
and entire deferred diff. The managed Core and host versions above
are unchanged.

The four lost-reply tests had shortened every request to 0.5 seconds,
including boot and durable publication. In `build/p61/reload`,
`python -B build/p61/reload/slow_setup.py` delayed the initial challenge
read by 0.6 seconds. It reproduced the empty visit list and three other
failures in `slow-red.log`. Keep the five-second host budget and move
only the test loop clock past the deadline on the missing response.
The normal asynchronous cancellation path still runs. Check the last
frame or remaining responses and retain the original debit assertions.
The delayed tests passed 4/4 in `slow-green.log`.

Two fresh independent read-only reviews covered protected ownership
and destructive reads. Reproduced all findings on the working diff.
The four regression tests in `retry-red.log` reported ten failures.
The expanded subset passed 9/9 in `retry-green.log`.

- Reject release, reload or restored-boot fields before the release
  step, including an entry with premature trace words. Compare the
  two release records by canonical bytes. An integer cannot substitute
  for a boolean on either side.
- Check the minimum interval from the original guard and any reported
  shutdown CONFIG read to the last possible write. Each earlier
  location needs the [driver wait](../../src/Programming.cpp) plus
  the [clock phase allowance](../../src/OperationBudget.cpp). For two
  words a last write at 151 after CONFIG at 150 fails. Tick 158 passes.
- Check first-event attribution before reservation. A matching error
  across all later replies cannot repair a false initial timestamp.

Additional negative tests in `alert-red.log` exposed unsupported scan
fields, a changed profile generation and a retained LOW with no
supporting CONFIG observation. Use the job's flag union to bound
possible new alerts on the original boot. Recheck the same scan
schema before reservation and after verification. An initial assumption
of zero alert loss failed all seven compiled replay cases in
`alert-green.log`. The [S3](../../examples/esp32/S3ProgramConsole.h)
and [replacement fixture controller](../../test/cli/Fixture.h)
invalidate live state after binding. Require possible loss from the
first scan onward. The scripted replies now mirror that boot. The
six-test subset including all compiled cases passed in `alert-fixed.log`.

### Reload retry checks

Repeated the [serial reload checks](#serial-reload-checks) on the
revised edits over `87793f8`. The expanded Release commands and trap
logs are in `build/p61/paired`. The serial log is
`build/p61/reload/serial-retry.log`. Other repeat logs are in
`build/p61/reload/retry`. The wrapper owns the new native receipt,
commit and upstream verification.

| Commands | Evidence |
| --- | --- |
| `python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe`, `python -B build/p61/reload/slow_setup.py` | Passed 53 tests and all four delayed cases on the revised runner. |
| `python -B build/p61/paired/focused.py configure build headers`, then `python -B build/p61/paired/focused.py ctest` | Passed 30 Release targets and isolated headers in `build/p61/host`, then 45/45 focused tests in 255.94 s. The serial suite passed in 58.22 s. No overlapping checks. |
| `.\build\p61\paired\trap.ps1` | Passed 8/8 focused Release tests under UBSan trap in `build/p61/unit/trap` in 105.49 s, including the serial suite in 60.10 s. |
| Boot, reservation, dispatch and reload archive commands above | Both clean S3 archives passed on the double through generation 4 CLEAN, 44 Q2 requests and both charges held. Ordinary admission refused both. |
| Earlier archive and example replays above | Ten earlier sets rejected as PROGRAM. Both direct segment examples and all 52 v1 rows including four with trace passed. |
| Image, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 pinned hashes and six model maps. Passed 35 ledger and nine package regression tests. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed Doxygen and links, 70 stages, 40 promptset tests and whitespace. |

### Windows checkpoint contention

The wrapper deferred all 16 paths in `commit_20261215-132703.json`.
Receipt `20261215-134600-native-31392` over `87793f8` passed whitespace,
configure and build. Native CTest passed 74/75. In `04.log`,
`test_lost_witness_authority` failed in `owner.boot` before reaching
the witness. Windows denied replacement of `protected/unit.json` with
error 5 after the ledger had advanced. The log does not identify the
process holding the file. The previous timeout fix remains in the diff.
No commit followed either failed receipt.

Rechecked the deferred diff, manifest, current upstream receipt,
stage 60 handoff and the same pinned pages listed under
[direct verification](#direct-verification-and-accounting). The
read-only TMP1x2 checkout remained clean at `0d5b1ab`. Kept interruption
inconclusive. No changes to the protocol, accepted images or firmware.

An open reader reproduced error 5 on a local temporary checkpoint.
The [JSON writer](../../tools/hil_tmp11x_restoration.py) retries only
the atomic replacement on Windows errors 5 and 32. It reuses the same
closed, synced file under the caller's existing locks. Four waits
total 150 ms of requested delay. Persistent denial raises the error.
The live issuer stops and a split publication blocks the next open.
No transaction, serial request or I2C transfer is replayed.

### Review of the deferred reload

Two fresh parallel read-only reviews covered protected publication,
restart, timing and destructive reads. Verified their findings
on the working diff over `87793f8`. The new cases in `review-red.log`
reported ten failed assertions and one error. In the latter case the
invalid mixed flag was detected only after acknowledging release.

- A failed job with no issued locations could claim an unlock with an
  empty journal. The [ledger](../../tools/hil_tmp11x_budget.py) now
  requires the ordered shutdown and unlock transfers before reopening
  PENDING. Tested absent, truncated and untransferred unlock records
  with matching checkpoints. Kept the valid zero-location finish.
- A HIGH during shutdown could admit an unrelated LOW on THERM
  readback. Check the possible sources of each flag separately. Require
  [first-event attribution](../../src/DeviceEvidence.cpp) and a valid
  timestamp on the same controller. Check generation zero on the last
  job read as well as the scans.
- A preimage ending at the 1000 ms deadline reached reservation. Apply
  the [operation budget](../../src/PowerOnImage.cpp) to both images.

### Publication checks

Tested the 16 deferred paths plus the ledger and JSON writer over
`87793f8` with Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0.
`.\scripts\pio.cmd --version` confirmed managed Core 6.2.0. Logs are
in `build/p61/reload/publication` and `build/p61/paired`. The latter
contains the expanded build and CTest commands. The wrapper owns the
new full native run, commit and upstream verification.

| Commands | Evidence |
| --- | --- |
| `python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe -v` | All 56 passed. The four contention and interruption cases reproduced the denial before the fix and passed afterward. The combined review subset passed 11/11. |
| `python -B build/p61/reload/publication/reader.py`, `python -B build/p61/reload/slow_setup.py` | A real Windows reader denied the PENDING checkpoint rename. The old bytes were intact. The second attempt succeeded after close with one A2, eight Q2, one release and both charges held. All four delayed setup cases passed. |
| `python -B build/p61/paired/focused.py configure build headers`, then `python -B build/p61/paired/focused.py ctest` | Passed 30 Release targets and isolated headers in `build/p61/host`, then 45/45 in 260.52 s including the serial suite in 68.38 s. No overlapping checks. |
| `.\build\p61\paired\trap.ps1` | Passed 8/8 focused Release tests under UBSan trap in `build/p61/unit/trap` in 113.07 s, including the serial suite in 67.85 s. |
| Archive and example commands from [serial reload checks](#serial-reload-checks) | Both clean S3 PROGRAM archives reached generation 4 CLEAN on the double with 44 Q2 and both charges held. Ordinary admission refused both. Ten earlier sets rejected as PROGRAM. Both direct segment examples and all 52 v1 rows including four with trace passed. |
| Image, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 pinned hashes and six model maps. Passed 35 ledger and nine package regression tests. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed Doxygen and links, 70 stages, 40 promptset tests and whitespace. |

## Serial PROGRAM restoration

The wrapper accepted the 18 reload paths over `87793f8` in
`20261215-141545-native-39276` with 75/75 native tests. History and
`runs.log` confirm `fabb0209be381346bf2dccb1e62cbfe7ada80327` and
`main` equal to `origin/main` at 14:19:58 Prague on 2026-12-15.
Reused the entry audit and stage 60 handoff. Rechecked the pinned
pages under [direct verification](#direct-verification-and-accounting),
the [program sequence](../../src/Programming.cpp), CLI observations
and the fixed-clock host rehearsal. The clean TMP1x2 reference at
`0d5b1ab` also leaves interrupted restoration inconclusive.

The [serial owner](../../tools/hil_tmp11x_program_serial.py) now runs
both jobs on one exclusive stream in offline tests. Require an external
cycle callback before opening if any selected target differs from the
restoration plan. Reservation requires the original image to match the
restoration targets. Compare a fresh full capture with the verified
programming image before the [ledger](../../tools/hil_tmp11x_budget.py)
accepts a restoration preimage. Check each image's time, transfer counts
and retained flags. Reload verification alone cannot start restoration.

Both jobs use the same manual dispatch and verification checks. Start
the second write sequence at shutdown with the restoration targets.
Preserve cumulative counters, the first journal, both debits and the
original session. Continue checking the live grant, firmware archive,
unit ledger and independent checkpoint through each fragment. Require
a separate idle request and owner witness after each possible unlock.
Two full skips need four image captures and no power cycle. A complete
mismatch can leave the controller CLEAN with the visit still open.
Only verified restoration closes the visit and credits skipped words.
After a restart, a saved PENDING restoration can finish verification
without sending any job command. Never resume writes.

### Restoration review

Two fresh parallel read-only reviews covered protected history and
wire evidence. Reproduced the following findings against the working
diff over `fabb020` and checked the fixes.

- A copied first job could serve as a skipped restoration with rebuilt
  digests. A saved PENDING restoration also accepted a repeated token
  or admission request. The [owner](../../tools/hil_tmp11x_owner.py)
  now requires the original verified first job, a distinct second token
  and admission after the first job's final CLEAN transition. Check
  this when saving and reopening. The regression logs are
  `duplicate-red.log`, `restart-red.log` and `admission-red.log`.
  The three cases passed in `restart-green.log` and `admission-green.log`.
- Reject original observations older than the preimage and impossible
  configuration trust on the last job read. Shift the entire timeline
  in the wrap test. A single shutdown CONFIG followed by the final
  guard proves which HIGH and LOW flags must persist. Check the first
  event's mode and time without inferring the same certainty across
  extra BUSY reads. Five assertions failed in `evidence-red.log`.
  The expanded seven-test subset passed in `evidence-green.log`.

### Restoration checks

Tested the changes to `hil-runner-v2` against the existing
`cli-full-features` protocol with Python 3.12.10, CMake 4.0.1 and
MinGW GCC 15.1.0. Managed `.\scripts\pio.cmd --version` reported
Core 6.2.0. Logs and expanded command files are in `build/p61/restore`.
The wrapper owns the standard native run, commit and upstream verification.

| Commands | Evidence |
| --- | --- |
| `python -B build/p61/restore/focused.py configure build headers`, then `python -B build/p61/restore/focused.py ctest` | Passed 30 Release targets and isolated headers in `build/p61/host`, then 46/46 in 311.00 s. Serial dispatch and restoration passed in 72.20 s and 50.52 s. No overlapping checks. |
| `.\build\p61\restore\trap.ps1` | Passed 9/9 focused Release tests under UBSan trap in `build/p61/unit/trap` in 169.95 s. |
| `python -B build/p61/reload/publication/reader.py`, `python -B build/p61/reload/slow_setup.py` | Reproduced Windows error 5. The second rename succeeded with one boot claim, eight Q2, one release and both holds. Four delayed setup cases passed. |
| Archive and example commands from [serial reload checks](#serial-reload-checks) and `python -B build/p61/restore/real_sets.py` for the pair | Both clean Arduino and IDF S3 archives passed on the port double. Each pair matched 133 Q2 with 66 reads and eight writes. The ledger and checkpoint agreed at generation 7 CLEAN with two charges each for pointers 2 and 8. Ordinary admission refused both archives. Ten other sets refused PROGRAM. Both direct segment examples and all 52 v1 rows including four with trace passed. |
| Image, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 pinned hashes and six model maps. Passed 35 ledger and nine package regression tests. |
| `python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe -v`, `python -B test/test_hil_program_restore.py build/p61/host/tmp11x_cli_direct_program_fixture.exe -v` | Passed 58 and 12 tests. Replayed both jobs at pointer 7 across six models and CONFIG on TMP117. Checked mixed skips, full skips, clock wrap, altered images, stale witnesses, interruption, grant revocation during a fragment, checkpoint reconstruction and closure after a PENDING restart. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. |

## PROGRAM operator commands

The wrapper tested all 18 restoration paths over `fabb020` in
`20261215-144525-native-69784`. All 76 native tests passed. History
and `runs.log` confirm `912858fd6a58a4eefc6a773f548296a0c48fbe56`
and equality with `origin/main` at 14:50:34 Prague on 2026-12-15.
Reused the [entry evidence](#input-evidence), stage 60 handoff and
the [restoration checks](#restoration-checks). Rechecked the pinned
TI pages listed under [direct verification](#direct-verification-and-accounting).
The command layer leaves the silicon timings and model gates unchanged.
The clean TMP1x2 reference at `0d5b1ab` also saves an inconclusive
initial result in `tools/hil_tmp1x2_runner.py`. Kept that convention
and required the TMP11x protected journal before boot.

The [runner](../../tools/hil_tmp11x_runner.py) now routes
`program-dispatch` and `program-finish` to an isolated
[operator interface](../../tools/hil_tmp11x_program_cli.py) for
`hil-runner-v2`. Both require an enrolled unit and accepted S3
PROGRAM archive. The existing `cli-full-features`
[wire contract](../cli-protocol.md#direct-program-verification)
is unchanged. There are no provisioning, simulation, power control
or bus-wide commands on this path. Ordinary serial admission still
refuses PROGRAM images.

- Dispatch requires the explicit initial capture witness, exact
  paired selection and manual job deadline. Finish accepts only a
  saved PENDING result under its original scope. A verified first job
  on a fresh boot leaves restoration open and returns INCONCLUSIVE.
- The [external observation](../testing.md#independent-power-cycle-evidence)
  uses a fresh nonce and idle correlation on local disk. The observer
  must independently witness stable power on the same unit. The owner
  retains both locks and checks the exact response within the existing
  bounded exchange. A matching file cannot authenticate the observer
  or demonstrate that power changed.
- The [serial implementation](../../tools/hil_tmp11x_program_serial.py)
  saves the checked boot, preimages, job results and releases during
  acquisition. Keep the raw stream and inspect the protected intent
  if a reply is lost. The summary describes the last confirmed state.
  Only verified restoration can close the visit.

### Operator review

Two fresh parallel read-only reviews covered admission and interrupted
evidence over `912858f`. Verified the findings in the diff and on the
port double. Four regression tests exposed five problems in
`build/p61/operator/review-red.log`. They passed after correction in
`review-green.log`.

- A volatile baseline published during exclusive open escaped the
  first hold check. Repeat the check on the acquired port before A2.
  The new case stops with no transmitted bytes or ledger change.
- A second retrieval could leave the summary at generation 4 CLEAN
  instead of 6 PENDING. A lost postimage could leave it at 3 PENDING
  after a checked release to 4 CLEAN. Save each acknowledged transition
  and preserve the release separately from final reconciliation.
- A lost reload reply left the external exchange outside the archive.
  Save the request and supplied bytes before attempting release.
  An archive write failure now records FAIL in the local summary when
  writable and returns a failure even after verified closure.

### Operator checks

Tested the working changes over `912858f` with Python 3.12.10, CMake
4.0.1 and MinGW GCC 15.1.0. Managed `.\scripts\pio.cmd --version`
reported Core 6.2.0. The expanded commands and logs are in
`build/p61/operator`. The wrapper owns standard native verification
and the commit and upstream receipts.

| Commands | Evidence |
| --- | --- |
| `python -B test/test_hil_program_cli.py build/p61/host/tmp11x_cli_direct_program_fixture.exe -v` | Passed 12 operator tests including disjoint options, preflight refusal, reviewed prose, complete skips, missing and stale witnesses, interruption, both pending phases and publication failure. |
| `python -B build/p61/operator/focused.py configure build headers`, then `python -B build/p61/operator/focused.py ctest` | Passed 30 Release targets and isolated headers in `build/p61/host`, then 47/47 in 331.94 s. The new operator test passed in 20.39 s. No overlapping checks. |
| `.\build\p61\operator\trap.ps1` | Passed 10/10 focused Release tests under UBSan trap in `build/p61/unit/trap` in 177.62 s. |
| `python -B build/p61/operator/example.py`, `python -B build/p61/operator/real_sets.py` | Parsed both documented selections and checked stock help. Ran the paired command on the port double with each clean S3 archive from `build/p61/mcu/clean1-a1f6f86.json`. Both matched 133 Q2, 66 reads and eight writes with two witnesses, generation 7 CLEAN and two charges each for pointers 2 and 8. |
| Standalone serial and restoration, contention, setup, archive and example commands from [restoration checks](#restoration-checks) | Passed 58 serial, 12 restoration and four delayed setup tests. Windows error 5 recovered on the second rename without replay. Both clean archives passed. Ten other sets refused PROGRAM. Verified both direct segment examples and all 52 v1 rows including four with trace. |
| Image, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 pinned hashes and six model maps. Passed 35 ledger and nine package regression tests. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. |

## Native PROGRAM general-call reload

Verified the operator checkpoint at `adac1dc` against its 20 paths
over `912858f`. The wrapper passed 77/77 on those edits in
`20261215-151342-native-51556` before commit and confirmed upstream
equality at 15:19:14 Prague on 2026-12-15. Reused the entry audit
and checked the [stage 56 contract](../prompts/56_full-feature-contract.md),
[driver](../../src/GeneralCall.cpp), [verification](../../src/Programming.cpp)
and current [API contract](../api-contracts.md#commissioning-job-evidence).

Rechecked SBOS740A pp. 17–18, 21, 29, 35, SNOSD82D pp. 18–19, 22,
30, 34 and SNIS236 pp. 20–21, 24, 29, 37. Address 0 with byte 6 can
reset multiple devices. Reload time is typical, with no specified
maximum. Preserve the driver's timed idle proof, startup checks,
locked guard and CONFIG flag accounting. The clean TMP1x2 reference
at `0d5b1ab` uses a bounded callback in `src/BusOperations.cpp` and
invalidates state in `examples/common/Tmp1x2Cli.cpp`. Its reset command
does not supply the participant list or programming journal required here.

The [new native target](../testing.md#native-program-general-call-reload)
requires the direct PROGRAM journal plus separate general-call selection,
exclusive ownership and the sole participant at 75. It excludes ARA,
scratch, simulation controls and the power-cycle grammar. The
[command exchange](../cli-protocol.md#native-program-general-call-reload)
separates three decisions.

- A retrieved result with a possible unlock can arm one reset on the
  original boot. Require a fresh idle request for this token and sole
  alias. The driver still vetoes a session requiring a power cycle.
- Consume permission before entering the driver. Compare passive
  counters around the call. The [transcript](../../test/cli/program-reset.golden)
  records one physical attempt with no change to the register counters.
  The aggregate ACK leaves generation 3 PENDING.
- Require a separate same-unit witness for that reset request. Check
  identity, locked idle and each issued word. A complete locked mismatch
  releases the controller with an error. It cannot close a reservation.
  An incomplete check leaves PENDING and a new boot cannot resend.

The launch options constrain a fake segment. They supply no owner
grant, hardware witness or image receipt. The existing serial and
board profiles still exclude this combination. No inventory change.

### Native reset review

Two fresh parallel read-only reviews covered admission, EEPROM
safety, counter precision, destructive reads and verification
evidence on the changes over `adac1dc`. Verified both boundary findings
in the [CLI](../../examples/common/CliObservations.cpp) and reproduced
them with [native tests](../../test/cli/program_reset.cpp).

- A reset at the last request ID left no same-boot verification ID.
  The regression failed in `build/p61/reset/review-red.log`.
- An attempt starting at `UINT32_MAX - 1` general calls saturated the
  adapter count. The CLI returned WORK_LIMIT only after dispatch.
  The trace length assertion failed in `review-counter-red.log`.

Both now refuse before transfer with PENDING unchanged. The reboot
test now reads identity and repeats idle to isolate the same-boot
gate. The CONFIG test checks the actual read pointer and the reported
source. The combined test passed in `review-green.log`. The initial
active-job assertion was corrected to expect the existing BUSY guard
and check zero additional transfers.

### Native reset checks

Used Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0.
Managed `.\scripts\pio.cmd --version` reported Core 6.2.0.
Logs and expanded commands are in `build/p61/reset`.

| Commands | Evidence |
| --- | --- |
| `python -B build/p61/reset/focused.py configure build headers`, then `python -B build/p61/reset/focused.py ctest` | Built 32 Release targets and isolated headers in `build/p61/host`. Passed 49/49 in 392.58 s. Added `tmp11x_cli_program_reset_fixture` and `tmp11x_cli_program_reset_test` to the [operator checks](#operator-checks) with `cli_program_reset_cpp` and `cli_program_reset_golden`. |
| `.\build\p61\reset\trap.ps1` | Passed 12/12 focused UBSan trap tests in `build/p61/unit/trap` in 218.95 s. Both CTest runs had exclusive use of the build and test environment. |
| Standalone commands from [restoration checks](#restoration-checks) and [operator checks](#operator-checks) | Passed 58 serial, 12 restoration and 12 operator tests. Reproduced Windows error 5 and recovered on the second rename without replay. Four delayed setup tests passed. |
| Archive and example commands from [operator checks](#operator-checks) | Both earlier clean S3 archives on the port double matched 133 Q2, 66 reads, eight writes and generation 7 CLEAN with both charges per location. Ten other sets refused PROGRAM. Replayed both direct segment selections and checked the v1 inventory. |
| Image, runner, serial, serial segment and budget commands from [storage checks](#storage-checks) | Passed 20, 70, 50, eight and 16 tests respectively. |
| Reference, register, ledger and package commands from [storage checks](#storage-checks) | Verified all 14 pinned hashes and six model maps. Passed 35 ledger and nine package regression tests. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. |

### Deferred Windows checkpoint

The wrapper deferred all 26 paths of the native reset change over
`adac1dc`. Receipt `20261215-155012-native-72196` passed whitespace,
configure and build. Native tests passed 78/79. In `04.log` the
six-model pair test timed out awaiting a confirmed PROGRAM poll.
CTest had already isolated the suite. The trace cannot identify
the exact delay on that run. Rechecked the entire deferred diff,
the earlier commit and the wrapper's upstream receipt.

The Windows [pipe fixture](../../test/cli/fixture.cpp) slept between
empty input polls. Each sleep could cost a host timer tick before
the next command, including every counter snapshot. During an active
fixed-clock PROGRAM job only a host request can advance the job.
Wait directly on that pipe for the original or replacement controller.
Keep the timed turns for boot, watches, trace and automatic jobs.
No deadline, durable publication, grant check or poll was removed.

Under Python `cProfile`, `ProgramPair.test_pair_on_all_models_and_verified_skips`
passed in 32.039 s before and 14.551 s after. Time in
`GetQueuedCompletionStatus` fell from 19.159 s to 2.891 s. The profiles
are `build/p61/retry/all.prof` and `after.prof`. The unprofiled case
passed in 7.725 s. The first 49-test focused run passed in 180.52 s,
including the whole paired suite in 24.80 s.

Two fresh parallel read-only reviews checked the Windows change
and native reset. The fixture review confirmed the passive snapshot,
manual-only polls, EOF and cancellation behavior. The reset review
found that a reset with only one or two request IDs left could prevent
completion of the documented counter checks. Reproduced the transfer
in `build/p61/retry/capacity-red.log`. The [boundary test](../../test/cli/program_reset.cpp)
now verifies refusal with zero, one or two IDs left and successful
readback and counters through UINT32_MAX with exactly three left.

### Reset budget preview

The [offline estimate](../testing.md#programming-budget) checks a
general-call plan for both sessions on the sole direct participant
at 75. It requires separate observation, programming, exclusive and
general-call permissions and any applicable traceability consent.
The [grant parser](../../tools/hil_tmp11x_serial.py) binds the
participant to the requested reload and checks the 100000 Hz selection.
The [ledger](../../tools/hil_tmp11x_budget.py) uses the same prior
charges and pending holds. At this checkpoint only the read-only
preview admitted this combination. The [protected rehearsal](#protected-program-reset-rehearsal)
below extends the host reservation and journal.

The [budget regressions](../../test/test_hil_budget.py) initially
failed on the unsupported reload in `build/p61/retry/grant-red.log`.
Covered JSON, key-value and digest-bound prose, narrower reviews,
changed originals, omitted permissions, ARA substitution, conflicting
reloads, aliases, open visits and pointer 7 on all models. A separate
fresh read-only review found that a duplicate option masked the
wrong-rate check. The test now changes the sole rate, rejects duplicate
options separately and rejects participant selection on a power-cycle
plan. The successful preview leaves the ledger byte-identical.

### Reset preview checks

Tested the deferred files and preview over `adac1dc` with CMake
4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Managed
`.\scripts\pio.cmd --version` reported Core 6.2.0. Expanded build
commands, profiles and logs are under `build/p61/retry`. The wrapper
owns the new native receipt, commit and upstream verification.

| Commands | Evidence |
| --- | --- |
| `python -B build/p61/retry/focused.py configure build headers`, then `python -B build/p61/retry/focused.py ctest` | Same 32 Release targets and isolated headers in `build/p61/host` as [native reset checks](#native-reset-checks). Passed 49/49 in 176.76 s after review, including the pair in 26.22 s. |
| `.\build\p61\retry\trap.ps1` | Passed 15/15 focused Release UBSan trap tests in `build/p61/unit/trap` in 210.30 s. Added `hil_runner_program`, `hil_runner_program_pair` and `hil_runner_program_restart` to the earlier 12 tests. The pair took 24.53 s. No overlapping checks during CTest. |
| `python -B test/test_hil_budget.py -v`, `python -B build/p61/retry/example.py` | Passed 18 tests. The local example driver initially lost Windows path separators during argument splitting. With forward slashes the documented preview passed in all three formats against 14 prior charges. Changed prose blocked. The ledger stayed unchanged in all four cases. |
| Standalone [operator](#operator-checks) and [restoration](#restoration-checks) commands | Passed 58 serial, 12 restoration, 12 operator and four delayed setup tests. Windows error 5 recovered on the second rename without replay. |
| [Operator archive and example commands](#operator-checks) | Replayed both earlier clean S3 archives on a port double. Each pair matched 133 Q2, 66 reads, eight writes, two charges per location and generation 7 CLEAN. Ten other sets refused PROGRAM. Both direct segment examples passed. The inventory still has 52 v1 rows, four with trace. |
| Image, runner, serial, serial segment, reference, register, ledger and package commands from [storage checks](#storage-checks) | Passed 20 image, 70 runner, 50 serial, eight serial segment, 35 ledger and nine package regression tests. Verified 14 pinned hashes and six model maps. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. Checked all 29 requested files including untracked transcripts. |

## Protected PROGRAM reset rehearsal

Verified all 29 requested paths at
`85b1f84021a1ac2f8f4de7e8caa85770a64aedc3` over `adac1dc`.
The wrapper passed 79/79 native tests on those edits before commit
in `20261215-162025-native-16648`. Its log confirms main equalled
origin/main at 16:23:47 Prague on 2026-12-15. Reused the entry audit,
[native reset source pages](#native-program-general-call-reload) and
the clean TMP1x2 comparison at `0d5b1ab`. Kept the bounded callback
and explicit invalidation. The other driver's reset route cannot
supply this unit's protected history or an independent witness.

The [paired test](../../test/test_hil_program_reset.py) connects
`hil-runner-v2` to the [native reset commands](../cli-protocol.md#native-program-general-call-reload)
in `cli-full-features`. It replays the compiled exchange through a port
double with a temporary ledger, checkpoint, grant and external observer.
The test substitutes the archive verifier with an in-memory descriptor.
The actual [image verifier](../../tools/hil_tmp11x_images.py) still
admits no combined profile. The existing PROGRAM receipt fails before
port open. No new inventory record, enrollment or hardware operation.

1. The [runner](../../tools/hil_tmp11x_program_serial.py) requires a
   separate confirmation, the exact PROGRAM classes plus general-call
   reset, a sole participant at 75, matching unit, original exclusive
   boot and the [reset grant](#reset-budget-preview). Budget preview
   remains read-only. Only the protected owner can reserve this plan.
   The runner rechecks authority and archive before each fragment.
2. After retrieval, reject a power-cycle veto. Verify fresh idle and
   save an intent under both locks before sending one reset. The
   [owner](../../tools/hil_tmp11x_owner.py) checks one attempt, ACK,
   unchanged PENDING generation and the exact counter delta. It saves
   the ACK with the unresolved intent. No reset appends to flash.
3. Require a separate same-unit witness for that session, token, idle
   and reset request. Publish it with the release intent before reading
   back every issued word under a locked guard. Compare the full image
   and require a new matching preimage before restoring. Recheck the
   second result and its own witness before closure. A lost reply on
   either job keeps both charges. A fresh owner refuses the open reset
   visit. Never change reload methods or resend automatically.

Two fresh parallel read-only reviews covered the working diff over
`85b1f84`. Reproduced seven failing cases in
`build/p61/reset-owner/review-red.log` and reran the fixes in
`review-green.log`. The EEPROM reviewer found that mutually consistent
snapshots could contradict the write journal, and a flash digest alone
could select reset history during charge reconstruction. Check typed
totals against both jobs' intent counters and observed transfers.
Require a protected record, controller, session and direct journal
and log. The wire reviewer found nonzero successful counter details
accepted around the first destructive capture. Reject them before
CONFIG or before job admission respectively. The initial veto assertion
also matched ordinary `program-step` requests. It now checks the three
forbidden commands explicitly.

### Protected reset checks

Tested the working changes over `85b1f84` with CMake 4.0.1, MinGW
GCC 15.1.0 and Python 3.12.10. Managed `.\scripts\pio.cmd --version`
reported Core 6.2.0. Logs and expanded commands are in
`build/p61/reset-owner`. The wrapper owns the new standard native
receipt, commit and upstream verification.

| Commands | Evidence |
| --- | --- |
| `python -B build/p61/reset-owner/focused.py configure build headers`, then `python -B build/p61/reset-owner/focused.py ctest` | Built the same 32 Release targets and isolated headers in `build/p61/host` as [reset preview checks](#reset-preview-checks). Added `hil_runner_program_reset` to the selection. Passed 50/50 in 266.76 s including the reset suite in 46.48 s. |
| `.\build\p61\reset-owner\trap.ps1` | Added the reset suite to the previous 15 Release UBSan trap tests in `build/p61/unit/trap`. Passed 16/16 in 247.85 s, including reset in 46.74 s. No overlapping check batches during either CTest run. |
| `python -B test/test_hil_program_reset.py build/p61/host/tmp11x_cli_program_reset_fixture.exe -v` | Passed 12 tests in 48.32 s. The full pair used two general calls, 66 reads and eight data writes. Generations 3 and 6 stayed PENDING through the respective ACKs. Generation 7 was CLEAN with two charges each for pointers 2 and 8. Interrupted idle, reset, counters, release and postimage on both jobs. Also checked veto, full and partial skips, altered authority, witnesses and rebuilt history. |
| Standalone serial, restoration, operator, contention and delayed setup commands from [operator checks](#operator-checks) | Passed 58 serial, 12 restoration, 12 operator and four delayed setup tests. Windows error 5 recovered on the second rename without replay. |
| Budget, example and archive commands from [reset preview checks](#reset-preview-checks) | Passed 18 budget tests. Three grant formats left the ledger unchanged and altered prose was blocked. Both clean S3 power-cycle archive pairs matched 133 Q2, 66 reads, eight writes and generation 7 CLEAN on the port double. Ten other sets refused PROGRAM. Both direct segment examples passed. The inventory retained all 52 v1 rows including four with trace. |
| Image, runner, serial, serial segment, reference, register, ledger and package commands from [storage checks](#storage-checks) | Passed 20 image, 70 runner, 50 serial, eight serial segment, 35 ledger and nine package regression tests. Verified 14 pinned hashes and six model maps. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Doxygen 1.13.2 passed 140 pages and local links. Passed 70 stages, 40 promptset tests and whitespace. Checked the new Python test separately. |

### Deferred protected reset checkpoint

The wrapper deferred all 25 paths over `85b1f84` in
`20261215-165028-native-60752`. Whitespace, configure and build passed.
In `04.log`, 79/80 tests passed. The new reset suite passed in 75.16 s.
`hil_runner_program_serial` timed out at 120.01 s alongside other
campaigns. The log does not identify a stalled case. Rechecked the
entire deferred diff and the preceding commit and sync receipts.

Timed the [serial suite](../../test/test_hil_program_serial.py) with
`python -B test/test_hil_program_serial.py build/p61/host/tmp11x_cli_direct_program_fixture.exe --durations 58 -v`.
All 58 cases passed together in 80.23 s. The longest case took 17.95 s.
Split the [CTest registrations](../../CMakeLists.txt) by operation so
the six-model boot and pairing checks, manual dispatch faults and
witnessed reload checks each run within the existing limit. Preserve
the Windows ledger lock across the three groups, each transport deadline,
all durable writes and the concurrency exercised within each case.

Two fresh parallel read-only reviews checked the protected owner
and serial path. Reproduced both findings in
`build/p61/reset-check/review-red.log` and verified the fixes in
`review-green.log`.

- A reconstructed completed location could omit its final idle read.
  The [owner](../../tools/hil_tmp11x_owner.py) now checks the minimum
  read count at each intent and at retrieval. Include the original
  scan, CONFIG and guard before unlock, idle before each location and
  the last completed location's idle proof. Carry the first retrieval,
  reload and two full captures into restoration. The [regression](../../test/test_hil_program_reset.py)
  also removes one read at each restoration intent and recomputes
  the journal digest.
- The [grant checker](../../tools/hil_tmp11x_serial.py) rejected ARA
  capacity in the grant but accepted it in the Python request. It now
  rejects either source before opening the port double.

### Protected reset retry checks

Tested the deferred changes and fixes over `85b1f84` with CMake
4.0.1, MinGW GCC 15.1.0 and Python 3.12.10. Managed
`.\scripts\pio.cmd --version` reported Core 6.2.0. Rechecked the
clean TMP1x2 source at `0d5b1ab` and reused the [native reset evidence](#native-program-general-call-reload).
No silicon rule changed. Logs and command files are under
`build/p61/reset-check`. Both CTest runs had exclusive use of the
test environment. The wrapper owns the new native receipt and Git
checkpoint.

| Commands | Evidence |
| --- | --- |
| `python -B build/p61/reset-check/focused.py configure build headers`, then `python -B build/p61/reset-check/focused.py ctest` | Same Release targets and isolated headers in `build/p61/host` as [protected reset checks](#protected-reset-checks). Passed 52/52 in 234.89 s. Boot, dispatch and reload took 21.81, 18.90 and 27.44 s. Reset took 42.20 s. |
| `python -B build/p61/reset-check/coverage.py` | Compared the three generated CTest selections with HEAD by Python syntax tree. All 58 original test bodies matched exactly once across groups of 26, 11 and 21. Each kept the 120 s timeout and the Windows ledger lock. |
| `.\build\p61\reset-check\trap.ps1` | Passed 18/18 focused Release UBSan trap tests in `build/p61/unit/trap` in 261.57 s. Boot, dispatch and reload took 38.08, 21.78 and 28.07 s. Reset took 46.54 s. |
| `python -B build/p61/reset-check/replays.py` | Repeated the standalone and archive commands from [protected reset checks](#protected-reset-checks) with the four delayed setup cases selected from the new groups. Passed 58 serial, 12 restoration, 12 operator and 12 reset tests. Windows error 5 recovered on the second rename without replay. Both clean S3 power-cycle archive pairs matched 133 Q2, 66 reads, eight writes and generation 7 CLEAN. Ten other sets refused PROGRAM. Both segment examples and all three budget formats passed. Altered prose was blocked. The inventory kept 52 v1 rows including four with trace. |
| Image, runner, serial, serial segment, budget, reference, register, ledger and package commands from [storage checks](#storage-checks) | Passed 20 image, 70 runner, 50 serial, eight serial segment, 18 budget, 35 ledger and nine package regression tests. Verified 14 pinned hashes and six model maps. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed Doxygen and local links, 70 stages, 40 promptset tests and whitespace. Checked the untracked reset test separately. |

## S3 PROGRAM reset profile

Phase b continues on `aea911a30f2bc360309594665f5bfdbb9940d6e8`.
Verified the subject and all 25 requested paths over `85b1f84`.
Wrapper receipt `20261215-173324-native-68432` passed 82/82 on those
edits after the [serial test split](#deferred-protected-reset-checkpoint).
The Prague log records the commit at 17:37:26 on 2026-12-15 and main
equal to origin/main at 17:37:29. The wrapper owns the new checkpoint.

Reused the entry audit, [reset source pages](#native-program-general-call-reload)
and [SDK evidence](prompt_59.md#sdk-evidence). No silicon rule changed.
Rechecked clean TMP1x2 `0d5b1ab`, `src/BusOperations.cpp` and
`examples/common/Tmp1x2Cli.cpp`. Retained separate callbacks, bounded
dispatch and invalidation. A standalone bus reset cannot establish
PROGRAM ownership, a reload witness or lasting verification.

The [profile declaration](../../examples/common/ObservationProfile.h)
and [boot owner](../../examples/esp32/S3ProgramConsole.h) now select
session writes plus general call for `program-reset` on S3 only.
The [Wire](../../examples/arduino/WireTransport.h) and
[IDF](../../examples/esp_idf/basic/main/IdfTransport.h) adapters check
the exact optional permissions on the unused bus after admission.
Only one direct sensor at address 75 and 100000 Hz is eligible.
The power-cycle profile keeps session writes alone. Neither PROGRAM
profile exposes a standalone segment command, retained TEMP or scratch.
The [console test](../../test/cli/s3_console.cpp) runs both adapter
paths and all six models. One byte `06` to address zero increments
the inclusive write total and the general-call counter. The reported
data-write count and the PENDING generation stay unchanged.

The [Arduino workflow](../../.github/workflows/ci.yml) and
[IDF jobs](../../scripts/ci_idf.py) select distinct build directories
and retain the [protected flash set](../firmware-cli-handoff.md#program-flash-layout).
The [image verifier](../../tools/hil_tmp11x_images.py) requires all
eight route classes, matching ELF and BIN declarations, the confirmed
reset command and its witnessed reload. The [flash checker](../../tools/check_fixture_flash.py)
binds the manifest to that exact profile. Ordinary serial admission
refuses both PROGRAM profiles. The [paired reset test](../../test/test_hil_program_reset.py)
now verifies a complete temporary archive through both jobs on a
port double. Fault cases still isolate the owner with archive doubles.

Three fresh read-only reviews covered the adapters, build profiles
and receipt path. Verified the findings against the diff and source.

- The adapter review found insufficient capacity for verification near
  counter saturation. Reproduced the dispatch in `counter-red.log`.
  [Dispatch](../../examples/common/CliObservations.cpp) now reserves
  one inclusive write and 256 pointer and read attempts without
  saturation. The [boundary cases](../../test/cli/program_reset.cpp)
  pass in `counter-green.log`. Repeated identity and idle on restart
  so that missing identity cannot explain the reset refusal.
- The parallel build and receipt reviews found stale handoff instructions
  and missing checks for `idle_req`, `attempted`, `transfer_status` and
  `transfer_detail`. The [serial owner](../../tools/hil_tmp11x_program_serial.py)
  needs those fields after dispatch. Reproduced receipt creation without
  `idle_req` in `missing-red.log`. Added independent ELF and BIN omission
  cases for both backends and updated the build and import instructions.

### S3 reset checks

Commands and logs are under `build/p61/combined`. Used managed
`.\scripts\pio.cmd` Core 6.2.0 with platform 55.03.311, Arduino
3.3.11 and Xtensa 14.2.0+20260121. The local ini points at the installed
toolchain via `symlink://C:/pio/packages/toolchain-xtensa-esp-elf`.
PlatformIO could not refresh the restricted uv cache. Both Arduino
builds and the other profiles used the installed esptool 5.3.0.
Native IDF used 5.5.5 and the existing component and compiler caches.
The first profile assertions and receipt checks failed before integration
in `board-red.log` and `receipt-red.log`. The fake also rejected a general
call until the reset test explicitly allowed that transfer.

| Commands | Evidence |
| --- | --- |
| `.\build\p61\combined\arduino.ps1 final`, `.\build\p61\combined\idf.ps1 final` | Fresh `final-arduino/esp32s3programreset` and `final-idf` links after the counter change. Arduino used 381973 bytes of flash and 37120 bytes of RAM. IDF app size was `0x55ad0`. Both reserved layouts passed offline. |
| `.\build\p61\combined\power-arduino.ps1 power`, `.\build\p61\combined\power-idf.ps1 power`, `.\build\p61\combined\other-arduino.ps1`, `.\build\p61\combined\other-idf.ps1` | Linked both power-cycle builds under `power-arduino` and `power-idf` and ten S3 address, retained, dedicated, broadcast and ARA builds under `build/p61/unit`. |
| `python -B build/p61/combined/check_links.py` | Checked the Arduino job shell and captured IDF commands against all 25 CLI job definitions. Verified ELF, BIN, maps, class declarations and negative cases for all 14 local links. Checked the four PROGRAM layouts. Receipt creation refused all 14 dirty stamps. Hashes in `links.log`. |
| `python -B build/p61/combined/receipts.py final dirty` | Applied the documented reset profile and extra class to the handoff commands. Both refused dirty source without writing a receipt or manifest. |
| `python -B build/p61/combined/focused.py configure build headers`, then `python -B build/p61/combined/focused.py ctest` | CMake 4.0.1, MinGW GCC 15.1.0, Python 3.12.10. Built 32 Release targets and isolated headers in `build/p61/host`. Passed 52/52 in 234.98 s including both S3 console tests, the reset transcript and 21 image regressions. Boot, dispatch, reload and reset groups took 26.19, 14.95, 23.99 and 49.44 s. Exact commands start each log. |
| `.\build\p61\combined\trap.ps1` | Passed 18/18 Release UBSan trap tests in `build/p61/unit/trap` in 241.65 s. Reset took 44.57 s. Neither CTest run overlapped other check batches or linking. |
| `python -B build/p61/combined/repeat.py tools/test_check_firmware_image.py test/test_hil_runner.py test/test_hil_serial.py test/test_hil_serial_segment.py test/test_hil_budget.py scripts/check_references.py tools/check_register_ledger.py tools/test_check_register_ledger.py tools/test_check_package.py` | Passed 21 image, 70 runner, 50 serial, eight serial segment, 18 budget, 35 ledger and nine package regression tests. Verified 14 pinned hashes and six model maps. |
| `python -B build/p61/combined/replays.py` | Passed 58 serial, 12 restoration, 12 operator, 12 reset and four delayed setup tests. Windows error 5 recovered on the second rename without replay. Both clean power-cycle archives reached generation 7 CLEAN with 133 Q2, 66 reads and eight writes on the port double. Ten other sets refused PROGRAM. Checked the operator, segment and budget examples. Three grant formats left the ledger unchanged and altered prose was blocked. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages and local links, 70 stages, 40 promptset tests and whitespace. The inventory matched the base byte for byte with 52 v1 rows including four with trace. |

After the wrapper checkpoint, use the same local build scripts with
a fresh tag `clean1` before editing tracked files. Run
`python -B build/p61/combined/receipts.py clean1 clean` and
`python -B build/p61/combined/real_sets.py clean1`. Expect one verified
archive per backend in a separate review inventory, two independent
witnesses per pair and generation 7 CLEAN on the port double. These
clean checks require the next revision.

## PROGRAM reset operator

Verified `76b77b0f4087786d5a480207763121b032370310` against all 36
paths and the requested subject over `aea911a`. The wrapper passed
82/82 native tests on those edits in `20261215-180423-native-35344`.
The Prague log records the commit at 18:08:32 and main equal to
origin/main at 18:08:35 on 2026-12-15. No deferred edits remained.
The wrapper owns the new native receipt, commit and sync.

Reused the [entry audit](#input-evidence) and rechecked the pinned
[TI reset pages](#native-program-general-call-reload) on programming,
general call, EEPROM unlock and synchronization for all three families.
No register policy, delay or model gate changed. Rechecked clean
TMP1x2 `0d5b1ab` at `tools/hil_tmp1x2_runner.py:140`,
`src/BusOperations.cpp:17` and `examples/common/Tmp1x2Cli.cpp:359`.
Kept the inconclusive initial result, bounded transfer and invalidation.
The sibling's reset command supplies neither the protected programming
history nor the independent observation needed here.

### Clean S3 reset receipts

Before tracked edits ran `.\build\p61\combined\arduino.ps1 clean1`
and `.\build\p61\combined\idf.ps1 clean1` in separate shells.
Fresh outputs used the [same toolchains and caches](#s3-reset-checks).
The managed PlatformIO 6.2.0 build again reported a restricted uv
cache and used installed esptool 5.3.0. Arduino used 381957 flash
bytes and 37120 RAM bytes. The IDF 5.5.5 application size was `0x55ac0`.
Both linked the [reset profile](../firmware-cli-handoff.md#protocol-2-receipts)
at mask 8 and 100000 Hz.

`python -B build/p61/combined/receipts.py clean1 clean` ran the
[receipt commands](../firmware-cli-handoff.md#program-flash-layout)
with the reset class and profile. Verified the full source revision,
ELF and BIN, protected flash layout and complete manifest on each
backend. Imported both into `build/p61/combined/clean1-76b77b0.json`
for local review only. The commands and digests are retained in
`clean1-receipts.log` beside `clean1-arduino` and `clean1-idf`.

| Backend | Application BIN SHA-256 | Flash manifest SHA-256 |
| --- | --- | --- |
| Arduino | `eb3200c38c62efa8f371b8d8cddb0773d628e388b73fa90e55603d65d1881f0d` | `c710880723601b415e99b1d8f58250f9ced9aab065fcb6c8afc3eb98986c9a6d` |
| IDF | `1b9d071d69066cc79a3e53d8a91d38a0dd1d31c05c1ab4da0f9ed7f534648d39` | `2f1ede961d826dcfd41d004134c74bd529224e242af9d13d7c86a96e6df5b397` |

`python -B build/p61/combined/real_sets.py clean1` replayed both
archives against the protected owner. Each port double matched 135
Q2 requests, two independent witnesses, 66 reads and eight writes.
Requests 64 and 130 were resets. Both visits ended at generation 7
CLEAN with two charges each for pointers 2 and 8. The native process
supplied the transcript. No upload, port access or enrollment.

### Operator integration

The [operator](../../tools/hil_tmp11x_program_cli.py) now connects
`hil-runner-v2` to the [confirmed reset exchange](../cli-protocol.md#native-program-general-call-reload)
in `cli-full-features`. Require `program-dispatch`, the exact reset
profile and grant, sole participant 75 and separate nonvolatile and
general-call confirmations. Selected data words also require explicit
traceability consent. The [serial owner](../../tools/hil_tmp11x_program_serial.py)
rechecks the grant, archive and unit before transmission. Identical
program and restoration selections can omit the observer directory.
The original capture must match every restoration target, so both jobs
must then skip. The power-cycle veto and restart refusal remain in force.

Use the [independent reset evidence procedure](../testing.md#independent-reset-evidence).
Observe the same unit from before dispatch. The host publishes the
nonce and both request IDs after a confirmed attempt. It keeps
`evidence.resets` separate from power-cycle evidence. A valid reply
must match the outstanding nonce and exact typed owner request.
Only locked readback followed by a full image can verify the job.
Missing or unrelated evidence leaves the confirmed reset in the
partial summary and both holds in the protected history.

Two fresh parallel read-only reviews examined admission, grant
intersection, EEPROM safety, request correlation, release and
interruption. Verified the admission defect and the coverage gap
against the implementation.

- An empty witness argument became the current directory and creating
  the output tree could supply a missing observer directory. Reproduced
  both in `build/p61/reset-cli/preflight-red.log`. Check the raw string
  before converting to a path and require an existing directory before
  creating output. The [operator tests](../../test/test_hil_program_reset_cli.py)
  verify zero opens and unchanged history.
- Added the suggested lost second readback after a valid second
  witness. The first job stays verified, the release intent retains
  the reset and witness at generation 6 PENDING and a new dispatch
  cannot open the port. Both regressions and the power-cycle veto
  passed in `preflight-green.log`.

### Reset operator checks

Used Python 3.12.10, CMake 4.0.1 and MinGW GCC 15.1.0. Commands
and logs are in `build/p61/reset-cli`. The first pair failed on
the unsupported reload option in `red.log`. The [registered test](../../CMakeLists.txt)
uses the reset fixture and the same Windows ledger lock as the
other protected suites.

| Commands | Evidence |
| --- | --- |
| `python -B build/p61/reset-cli/focused.py configure build headers`, then `python -B build/p61/reset-cli/focused.py ctest` | Built 32 targets and isolated headers in `build/p61/host`. Release passed 53/53 in 244.98 s. The power-cycle operator suite passed in 17.78 s and the reset operator suite in 22.40 s. Exact commands start each log. |
| `.\build\p61\reset-cli\trap.ps1` | Release UBSan trap passed 19/19 in 259.51 s under `build/p61/unit/trap`. The two operator suites passed in 18.19 s and 23.98 s. No overlapping build or check batch during either CTest run. |
| `python -B build/p61/reset-cli/example.py` | Parsed the documented dispatch template with the reset substitution. Verified the stock help for both commands. Only dispatch offers reset options. |
| `python -B build/p61/reset-cli/repeat.py tools/test_check_firmware_image.py test/test_hil_runner.py test/test_hil_serial.py test/test_hil_serial_segment.py test/test_hil_budget.py scripts/check_references.py tools/check_register_ledger.py tools/test_check_register_ledger.py tools/test_check_package.py` | Passed 21 image, 70 runner, 50 serial, eight serial segment, 18 budget, 35 ledger and nine package regression tests. Verified 14 pinned hashes and six model maps. |
| `python -B build/p61/reset-cli/replays.py` | Passed 58 serial, 12 restoration, 12 power-cycle operator, 12 protected reset, nine reset operator and four delayed setup tests. Windows contention, operator examples, three grant formats and segment replays passed. The two clean power-cycle archives each matched 133 Q2 through verified closure. Ten other sets refused PROGRAM. |
| `python -B build/p61/reset-cli/real_sets.py clean1` | Replayed the [clean reset archives](#clean-s3-reset-receipts) through the operator after the preflight fix. Both matched all 135 Q2, requests 64 and 130, 66 reads, eight writes, both witness files and generation 7 CLEAN. Rechecked the digests against the files. The tracked inventory matched HEAD byte for byte with 52 v1 entries including four with trace. |
| `python -B tools/check_doxygen.py`, `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py`, `git diff --check HEAD` | Passed 140 Doxygen pages and local links, 70 stages, 40 promptset tests and whitespace. Checked the new test separately for whitespace and Python 3.10 syntax. |

## Phase c independent review

Reviewed the 164-file change from `ea522d7903099e23b000e531f0ea641043c1e4e7`
through `922cc94d9bb517f137aa8f408d4b7b57686f5c08` against the
[input evidence](#input-evidence). The last commit matched all 20 requested
paths and the subject over `76b77b0`. The wrapper recorded whitespace,
configure, build and 83/83 native tests on those edits in
`20261215-183128-native-64852`. It confirmed main equal to origin/main
at 18:35:51 Prague time on December 15. No prior edits were deferred.
This receipt predates the review fixes.

Two fresh read-only reviews ran in parallel. One covered the shared CLI,
adapters, model exclusions, read effects and observation and segment
transcripts. The other covered PROGRAM, owner records, paired charges,
uncertain writes, restart and release. The lead checked the findings on
the diff, reproduced failures and integrated the fixes. Cross-checks
included the [job definitions](../../.github/workflows/ci.yml), 13 Arduino
and 12 IDF CLI profiles, receipt import, linked route restrictions and
the [PROGRAM flash layout](../firmware-cli-handoff.md#program-flash-layout).
The 52 accepted v1 rows still include four trace rows. No v2 review
inventory was promoted.

Rechecked SBOS740A pp. 6, 13–14, 17–18, 20–21, 24 and 29–30,
SNOSD82D pp. 7, 18–19, 21–22, 25 and 30–32 and SNIS236 pp. 8,
20–21, 23–24, 32 and 37–39 against the [register ledger](../registers/tmp11x.json).
The 7 ms programming interval and 1,000-write minimum are unchanged.
Per-location ceilings remain owner policy. Clean TMP1x2 `0d5b1ab`
supports bounded transport and inconclusive outcomes in
`src/BusOperations.cpp:17` and `tools/hil_tmp1x2_runner.py:140`.
No sibling history or device qualification transfers to this unit.

### Findings and fixes

| Reproduced failure | Correction and regression |
| --- | --- |
| The runner rejected idle EEPROM_UL words with nonzero unused bits, including a completed write with raw 49151. | [PROGRAM](../../tools/hil_tmp11x_program.py) and [owner release](../../tools/hil_tmp11x_owner.py) validate a canonical 16-bit word and mask EUN and BUSY. Preserve raw originals and reload values. The [paired reset replay](../../test/test_hil_program_reset.py) accepts changed unused bits and rejects BUSY, wrong lock state and overflow. |
| A partial THERM selection could cross an untouched limit or reject a valid pair against a fabricated zero. | [Reservation](../../tools/hil_tmp11x_budget.py) checks signed limits in both effective images before publishing either debit. Fixture and serial commands use captured unselected settings with the original field mask. [Tests](../../test/test_hil_budget.py) include a negative high, a crossed restoration and ALERT mode. |
| Scratch, trigger and unverified reset could consume the last request ID before readback. | After the last preflight counter snapshot the [runner](../../tools/hil_tmp11x_runner.py) checks four requests, all reply rows, one write and aggregate reads including retained TEMP. [Nine boundary cases](../../test/test_hil_runner.py) stop before dispatch when one count short. |
| Trigger and direct segment helpers continued on explicit denial. An interpretation could also change after admission or during a fragmented serial frame. | Reject explicit False. [Serial admission](../../tools/hil_tmp11x_serial.py) rechecks reviewed bytes, image and inventory hashes, and includes trigger in the standalone restoration check. [Port doubles](../../test/test_hil_serial.py) stop before LF on withdrawal. PROGRAM keeps its separate protected owner check. |

### Review checks

Python 3.12.10 with `-B` on the working tree over `922cc94`. Used
the existing `build/p61/host/tmp11x_cli_*_fixture.exe` doubles and logs
under `build/p61/review/`. The managed `scripts/pio.cmd --version`
reported PlatformIO Core 6.2.0. No native build or serial port was opened
by the review.

| Command | Result |
| --- | --- |
| `python -B build/p61/review/replays.py` | Passed 20 budget, 10 owner, 28 fixture PROGRAM, 58 PROGRAM serial, 12 restoration, 12 operator, 13 paired reset, nine reset operator and four delayed setup tests. Windows contention, grant examples and archive exclusions passed. |
| `python -B build/p61/review/routes.py` and `python -B build/p61/review/final/routes.py` | Six-model fixture and 39 campaign tests passed. Intermediate serial and boot failures are detailed below. The second run passed all 28 PROGRAM tests. |
| `python -B build/p61/review/repeat.py test/test_hil_serial_segment.py test/test_hil_serial.py test/test_hil_runner.py test/test_hil_budget.py tools/test_check_firmware_image.py scripts/check_references.py tools/check_register_ledger.py tools/test_check_register_ledger.py tools/test_check_package.py` | Passed nine serial segment, 51 serial, 71 runner, 20 budget, 21 image, 35 ledger and nine package regression tests. Verified 14 pinned hashes and six model maps. |
| `python -B build/p61/review/boundaries.py` | Passed 11 boot and six segment tests and repeated the reserved-bit pair. Replayed both clean Arduino and IDF archives for each reload method. Each power-cycle run matched 133 Q2 and each reset run 135 Q2. All reached generation 7 CLEAN with 66 reads and eight writes on doubles. |
| `python -B build/p61/review/repeat.py scripts/check_promptset.py scripts/test_check_promptset.py tools/check_doxygen.py` and `git diff --check HEAD` | Passed 70 stages, 40 promptset tests, 140 Doxygen pages and whitespace. All 18 edited Python files parsed with the Python 3.10 grammar. The accepted inventory matched the stage baseline byte for byte. |

The first routes pass lost scratch readback in a lost-ACK case. The
case passed alone. An intermediate send signature broke three boot test
interceptors. Routing every fragment through full authorization also
changed the trigger callback count and a segment replay expired. Removed
the signature change. The serial transport now rechecks only the admitted
files between fragments. Restoration scans stay at authorization
boundaries. The final focused runs above passed with the original
deadlines and callback counts.

## Clang repair

The recovered phase c request matched all 24 paths and the subject of
`ea6af9b` over `922cc94`. Wrapper receipt `20261216-124712-native-62732`
passed 83/83 on those edits. The wrapper confirmed main equal to
origin/main at 12:51:42 Prague time. The follow-up `c34476c` scoped the
serial doubles' root, handoff and inventory to temporary paths even on
early failure. The first acceptance launcher stopped during CTest without
a verdict. The replacement clean-source receipt
`20261216-131205-acceptance-76208` passed whitespace, Release configure,
build and 83/83 tests in 269.82 s in `build/agent-loop/local-verification/host`.
HEAD and origin/main both resolved to
`c34476c35cea26ea13027cfcaaef3bdaedc6ace0`.

[Push CI](https://github.com/janhavelka/TMP11x/actions/runs/49790224453)
**failed** on that revision. Checked the terminal jobs, steps and logs.

| Job | Result before repair |
| --- | --- |
| [Clang 18.1.3](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395599985) | Failed building both direct PROGRAM libraries. Eight references in each compile could name either the namespace or its same-named class. Tests did not run. |
| [GCC 13.3.0](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395600149) | Passed seven individual tests and 76 remaining tests with fatal UBSan, Python 3.12.10 and CMake 4.0.2. |
| [PlatformIO package](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395599501) | Core 6.2.0 packed and checked the archive and relocated installation. The pinned standalone S3 sketch linked. |
| Arduino [S2](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395600040) and [S3](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395600384) | Passed 3 and 10 image checks with eight S3 flash manifests. |
| ESP-IDF 5.5.5 [S2](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395599956), [S3](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395600116) and [P4](https://github.com/janhavelka/TMP11x/actions/runs/49790224453/job/153395599852) | Passed 3, 11 and 3 image checks with eight S3 flash manifests. The two minimal builds and three P4 builds have no CLI receipt. |

Replaced the namespace directive in the [journal](../../examples/common/ProgramJournal.cpp)
with four explicit declarations. This keeps the driver class out of
unqualified lookup. The codec, state transitions and public signatures
are unchanged. Existing CMake targets compile the file twice in CI.

### Repair checks

Local logs and diagnostic scripts are under `build/p61/d-c34476c`.

- LLVM 23.1.1 `clang-tidy` compiler diagnostics reproduced all eight
  ambiguities for each profile before the change and passed both after it.
  Used C++17, the MinGW sysroot, `TMP11X_CLI_DEDICATED=1`,
  `TMP11X_CLI_PROGRAM=1` and both values of `TMP11X_CLI_PROGRAM_RESET`.
  The wider `cli-clang.py` diagnostic pass used the CMake defines and
  includes plus `-idirafter` with `g++ -print-file-name=include`.
  It passed 63 of 69 combinations. Six compilations of
  `test/cli/fixture.cpp` were inconclusive because the bundled tool
  lacks matching Windows intrinsic headers. Older Clang headers were
  incompatible and a clangd 14 probe was stopped after 149 CPU seconds.
- CMake 4.0.1 and MinGW GCC 15.1.0 rebuilt both direct PROGRAM test and
  fixture pairs and the golden transcript dependencies. No concurrent
  build during CTest. The nine selected tests passed in 121.56 s.

```powershell
cmake -S . -B build/p61/unit/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/p61/unit/trap --config Release --parallel 4 --target tmp11x_cli_direct_program_test tmp11x_cli_direct_program_fixture tmp11x_cli_program_reset_test tmp11x_cli_program_reset_fixture tmp11x_cli_program_fixture tmp11x_cli_segment_fixture tmp11x_cli_dedicated_fixture tmp11x_cli_fixture
ctest --test-dir build/p61/unit/trap -C Release -R '^cli_(direct_program_cpp|program_reset_cpp|program_golden|program_reset_golden)$|^hil_runner_(owner|boot|program_reset_cli|program_cli|program_reset)$' --output-on-failure --no-tests=error
```

Python 3.12.10 `python -B build/p61/d-c34476c/matrix.py` checked the
expanded Arduino commands and captured IDF arguments for all 25 CLI
profiles against their masks, rates and classes. The tracked inventory
still matches the stage base with 52 v1 rows including four with trace.
`python -B scripts/check_references.py` verified 14 pinned PDFs.
Local `scripts/pio.cmd --version` reported Core 6.2.0.

## Phase d acceptance

The five-file repair `6f5cddad5dcb0b9edf5423994984bf36ff9ac1cc`
matches the interrupted turn's request on `c34476c`. Both main and
origin/main resolved to the repair after push. Only the name lookup in
the PROGRAM journal changed in compiled code. The local TMP1x2 checkout
was clean at `0d5b1ab` and matched its remote HEAD.

### Host and package checks

On December 18, native receipt `20261218-102738-native-29152` passed
83/83 in 232.67 s before commit. Clean-source acceptance receipt
`20261218-103204-acceptance-7784` passed the same 83 tests in 223.30 s
at the repair SHA. The full UBSan trap run passed 83/83 in 223.58 s.
All 63 C++ flag files in the trap build contained
`-fsanitize=undefined -fsanitize-undefined-trap-on-error -O3 -DNDEBUG`.
Both suites covered the compiled CLI, golden transcripts, offline operator and
serial fixtures, permission failures, interrupted programming, ledger,
version, package and public documentation. The hosted Clang build below
also covers the six inconclusive Windows diagnostic probes.

Used MinGW GCC 15.1.0, CMake 4.0.1, Python 3.12.10 and the managed
PlatformIO Core 6.2.0. Reused the [trap configuration](#repair-checks).
Ran each suite with no concurrent build. Logs are under `build/p61/close/`.

```powershell
cmake -S . -B build/agent-loop/local-verification/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/agent-loop/local-verification/host --config Release --parallel 4
ctest --test-dir build/agent-loop/local-verification/host -C Release -j 4 --output-on-failure --no-tests=error
cmake --build build/p61/unit/trap --config Release --parallel 4
ctest --test-dir build/p61/unit/trap -C Release -j 4 --output-on-failure --no-tests=error
.\scripts\pio.cmd pkg pack . --output build/package/TMP11x-61-6f5cdda.tar.gz
python -B tools/check_package.py --archive build/package/TMP11x-61-6f5cdda.tar.gz
python -B scripts/check_references.py
python -B scripts/check_promptset.py
git diff --check ea522d7..HEAD
```

The package matched all 51 files. Source, extracted and relocated
consumers ran version 1.0.0. All 14 reference
PDFs matched the manifest. The 70-stage promptset and whitespace checks passed.

### Hosted jobs and receipt review

All eight [push jobs](https://github.com/janhavelka/TMP11x/actions/runs/50267059420)
passed at `6f5cdda`. Checked the run SHA, job steps and logs. GCC ran the
promptset and reference checks. Each PlatformIO job ran its matching steps.
Both host jobs used Python 3.12.10, CMake 4.0.2 and Doxygen 1.13.2.

| Job | Verified result |
| --- | --- |
| [Clang 18.1.3](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039631366) | Both PROGRAM profiles compiled. All 83 tests passed. |
| [GCC 13.3.0](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039631508) | All 83 tests passed with fatal UBSan. |
| [PlatformIO package](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039631263) | Core 6.2.0 checked the packed archive and linked the standalone S3 sketch from its pinned GitHub dependency. |
| Arduino [S2](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039630914) and [S3](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039631247) | 3 and 10 CLI images, eight S3 flash sets. |
| ESP-IDF 5.5.5 [S2](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039631613), [S3](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039631457) and [P4](https://github.com/janhavelka/TMP11x/actions/runs/50267059420/job/155039631404) | 2 and 10 CLI images, eight S3 flash sets, two minimal applications and three P4 applications. |

Downloaded the five firmware artifacts with `gh run download 50267059420`.
Checked all 30 BIN, ELF and map sets with
[`check_firmware_image.py`](../../tools/check_firmware_image.py).
Selected the backend, target, profile and expected route classes from
the [job definitions](../firmware-cli-handoff.md#protocol-2-receipts)
independently of each receipt. Imported all 25 CLI receipts using
`--from-receipt` into separate fresh v2 inventories. Rechecked the
16 S3 manifests with [`check_fixture_flash.py`](../../tools/check_fixture_flash.py)
without `--record`. All 30 ELF/BIN digest pairs and 16 manifest digests matched
the hosted logs. The 52 tracked v1 rows, including four trace rows,
match the stage input.

### Handoff

Stage [63](../prompts/63_audit-59-61.md) can review `cli-full-features`
in the [shared CLI](../../examples/common/Tmp11xCli.cpp) and
`hil-runner-v2` in the [runner](../../tools/hil_tmp11x_runner.py),
[serial admission](../../tools/hil_tmp11x_serial.py) and
[programming budget](../../tools/hil_tmp11x_budget.py).
The evidence commit changes documentation only. Its exact CI and sync
result belong in the final handoff.

No hardware was accessed. The accepted inventory still blocks v2-only
serial actions before port open. PROGRAM also requires owner installation,
unit enrollment, appropriate grants and a verified restoration path.
Preserve both holds on interruption. A new boot may verify a saved
power-cycle result but must never resume a reset visit.
Stage 64 owns physical qualification.
