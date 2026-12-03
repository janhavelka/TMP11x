# Stage 53 — CLI and HIL runner audit

**COMPLETE.** Clean source `cab6b38` passed 40 native tests and seven firmware links. The runner verified every accepted application BIN. Physical qualification remains with stages 40 and 41. [Final acceptance](#phase-d-acceptance)

## Phase a intake

**PARTIAL, 2026-12-02.** The audit covers the changes from the start of stage 37 at `1ec79267ef49d170a73abe3afceff2317adcba67` through the clean intake baseline `53918f5707b4f161699358dc3539e89be71c60ab`. The latter is the direct child of `7bab3399467c4a0d133f6dc9ac8744e44ca0ec03`. Its subject, `Record stage 39 HIL runner acceptance`, and its diff match all four paths in `commit_20261202-074204.json`: the stage 39 report, report index, feature coverage and progress. The wrapper logged documentation checks passing at 07:51:41 and equality of `main` and `origin/main` at 07:51:56 Prague time.

The deliverable is `audit-37-39`. Stage 40 consumes it. The five input artifacts are available for the source audit. The original requirements are in [37](../prompts/37_cli-baseline.md), [38](../prompts/38_cli-device-operations.md) and [39](../prompts/39_python-hil-runner.md).

| Input and accepted source | Direct intake checks |
|---|---|
| `cli-baseline`, `cli-protocol` · stage 37 · `4c70432` | Read the v1 envelope, observation fields, route table and input/output path. The current [compiled fixture](../../test/cli/fixture.cpp) constructs the shared processor and services it between pipe reads. The literal observation, fault, operation and campaign records are under [test/cli](../../test/cli/). |
| `cli-complete`, `firmware-cli-handoff` · stage 38 · `13cc373` | Both [Arduino setup](../../examples/arduino/main.cpp) and [IDF app_main](../../examples/esp_idf/basic/main/main.cpp) create a boot identity, install adapter counters and bind a TMP117. Their owner loops call the same [console pump](../../examples/common/CliConsole.h). Recomputed all seven ELF/BIN hash pairs under `build/p38d/` against the [firmware handoff](../firmware-cli-handoff.md). Checked each BIN's chip ID, embedded ELF digest and NUL-terminated source SHA. Four Arduino profiles and three native IDF profiles matched. Firmware inputs under `examples/`, `include/`, `src/` and `platformio.ini` are unchanged since the links. |
| `hil-runner` · stage 39 · `7bab339` | The [host entrypoint](../../CMakeLists.txt) registers three CLI and four runner suites. Golden, HIL fixture and trial tests receive the built C++ fixture executable. Ran the default TMP117 observation campaign through its pipes. Request 14 ended at sequence 30 with 18 pointer attempts, 18 reads, zero data or mux writes and unsaturated counters. The runner reported physical NOT RUN. The archived host summary and directional transcript both matched the manifest in `local-checks/20261202-065704-phase-c-host-archive/` in the external run directory. |

The wrapper's clean acceptance receipts in `local-checks/` are `20261201-202714-acceptance-35360` (35/35 at `4c70432`), `20261201-221203-acceptance-24948` (36/36 at `13cc373`) and `20261202-074204-acceptance-82312` (40/40 at `7bab339`). Each applies to its producer revision. At intake, `python -B scripts/check_references.py` verified 14 pinned PDFs and `scripts/pio.cmd --version` reported managed Core 6.2.0. The sibling checkouts matched their local tracking refs: TMP1x2 `0791429`, TCA9548A `63b356a`, OPT4001 `f17d494`, LDC1614 `4a98817` and DP8382x `0c26687`. Use their framing, token, dependency and journaling precedents within the [TMP11x CLI contract](../prompts/CLI_CONTRACT.md). Model-specific access and read effects come from the [register ledger and its TI page references](../registers/tmp11x.json).

### Review scopes

Phase b traces the original requirements to commands, driver calls, response fields and negative cases, starting with help/dispatch parity and the runner's baseline and restore checks. Record any reproducible gap with its input, expected effect and observed reply or transfer trace.

In phase c, start two fresh read-only reviewers together. Give both the three original prompts, COMMON, DELEGATION, the baseline above and the actual diff through the phase-b revision. Each returns one handoff of at most 200 words to the lead with paths, line numbers, checks and findings. The lead verifies findings on the code and diff, owns corrections and records the disposition and affected reruns here.

1. **Firmware and compiled CLI.** Trace `examples/common/Tmp11xCli.cpp` (route table from line 76, framing and dispatch from 193), `CliObservations.cpp`, `CliOperations.cpp` (binding and typed operations from 81, jobs from 159, watch from 210) and `CliConsole.h`. Follow Arduino `examples/arduino/main.cpp` from 70 and IDF `examples/esp_idf/basic/main/main.cpp` from 147 through each adapter and the public driver. Use `test/cli/{parser.cpp,operations.cpp,test_golden.py}`, literal transcripts and the seven target records. Check every advertised route, bounded input and output loss, boot counters, job expiry/cancellation, finite watches, destructive-read disclosure and model gates, particularly TMP116 register 0x07 and reset. Verify forbidden addresses and writes against callback traces.
2. **Python runner and evidence.** Trace `tools/hil_tmp11x_protocol.py` from line 54, `hil_tmp11x_runner.py` from 139 (watch evidence), 278 (session) and 546 (fixture), `hil_tmp11x_observations.py`, `hil_tmp11x_serial.py` from 43 (grant), 108 (image) and 308 (execution), and `hil_tmp11x_trial.py` from 49. Use `test/test_hil_{runner,fixture,serial,trial}.py`, the compiled fixture and [protocol](../cli-protocol.md). Challenge wrong boot/request/token, partial or duplicate records, false success, finite deadlines, since-boot counters, authorization before opening the port, baseline persistence, per-write continuity and stable-field restoration after failures. Verify raw evidence retrieval and distinct primary, restore and physical verdicts.

### Verification plan

Run the following focused checks on the reviewed source. The first command must execute all seven named suites. The fixture campaign must exit zero with the TMP117 counts above. The dry-run must report a finite plan, a null port and physical NOT RUN.

```powershell
ctest --test-dir build/agent-loop/local-verification/host -C Release -R '^(hil_runner_(unit|fixture|serial|trial)|cli_(parser_cpp|operations_cpp|golden))$' --output-on-failure --no-tests=error
python -B tools/hil_tmp11x_runner.py --fixture build/agent-loop/local-verification/host/tmp11x_cli_fixture.exe --library 0.1.0 --model TMP117
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --address 0x48 --trial-cycle 3
```

Both Python commands passed at intake. For phase d, require the wrapper's clean acceptance receipt on the final source revision for the MinGW Release configure, build and full registered CTest inventory (40 at intake). Inspect the failed log if any check fails. Also verify the promptset, reference hashes, register ledger and regressions, version sync, whitespace and archived digests. Repeat the seven stage 38 links for audit verification, using the [accepted build commands](prompt_38.md#phase-d-acceptance) and cache settings with fresh outputs under `build/p53/`. Run `scripts/pio.cmd run -j 4 -c build/p53/<profile>.ini -e esp32s2dev -e esp32s3dev` for default and edges. Under IDF 5.5.5 run `idf.py --ccache -C examples/esp_idf/basic -B build/p53/basic-<chip>-<second> -D IDF_TARGET=<chip> -D TMP11X_SECOND_SENSOR=<second> build` for S2/0, S3/0 and S3/1. Check target, source stamp, shared CLI symbols and both image digests for every profile. Refresh affected handoff identities if audit fixes change firmware.

**Open gates.** Phase-c independent review and phase-d acceptance remain open. No original fixture grant was supplied for this run. Physical activity is NOT RUN. Stage 40 requires a matching image, runner and directly verified observation scope. Stage 41 requires stage 40 physical evidence and separate volatile scope. Prior adapter timing, post-fault quiescence and electrical gates remain with their owners. Stage 43 owns deliberate remote CI.

## Phase b findings

**PARTIAL, 2026-12-02.** The intake landed at `2f908e43fd3bd4e842134cc1e5d6286c69f0aa06`, a direct child of `53918f5`. Its subject and three documentation paths match `commit_20261202-075704.json`. The wrapper verified equality with `origin/main` at 08:13:40 Prague time. Phase b examined the producer diff from `1ec7926` and corrected the runner on this base.

| Requirement | Source, test and result |
|---|---|
| Shared grammar, boot and device effects (37–38) | Arduino `setup` and native IDF `app_main` supply binding, counters and identity to the same processor. Its route table drives help, argument validation and dispatch. Queried the compiled fixture for each of the six BOM models and compared the full help reply to the contract: all 44 forms and six job kinds matched, with zero pointer, read, data-write and mux attempts after help. The default campaign then made 19 reads for TMP116/N or 18 for each other model, with zero data writes. [CLI contract](../prompts/CLI_CONTRACT.md) · [dispatch](../../examples/common/Tmp11xCli.cpp) |
| Framing, jobs and model gates (37–38) | Parser and golden tests cover split or lost input, EOF, backpressure and passive inspection at expiry. The typed routes use the public driver for lifecycle, settings and one-shot. The tests trace forbidden frames, TMP116/N offset/reset refusals, read-clear effects and explicit shutdown before one-shot. Watch and job tests distinguish admission, cancellation and retained results under finite transfer budgets. [Parser](../../test/cli/parser.cpp) · [operations](../../test/cli/operations.cpp) · [pipe tests](../../test/cli/test_golden.py) |
| Response correlation and restoration (39) | The decoder checks boot and sequence. The session checks request, command, row count and target. Jobs and watch samples also carry operation or campaign identity. The compiled tests exercise all six EEPROM maps, short reads and interrupted operations. The cycle trial compares decoded stable CONFIG fields, signed limits, offset, desired ownership and initialization state against its persisted baseline. Only typed begin/cycle/end routes participate. Read-clear flags stay outside the restore comparison. [Runner](../../tools/hil_tmp11x_runner.py) · [trial](../../tools/hil_tmp11x_trial.py) |

### Corrections

- **Unexplained writes.** The old runner sampled counters around its own mutations but accepted intervening writes. Injecting an extra guarded `cycle 5` into the compiled TMP117 fixture before the primary command, before restoration or after the restoration readback produced primary PASS and restoration PASS in all three cases. The trial now carries the write count across commands, checks it at every profile snapshot, and requires one new combined read across each identity guard. The regression also injects a write during primary readback. The trial stops before any further mutation and marks only the verified portion successful. These counters observe the instrumented adapter. [Compiled trial regressions](../../test/test_hil_trial.py)
- **Identity on failed mutation.** A correlated `CONFIG_MISMATCH` with a different cached ID previously allowed restoration on the next apparent match. The trial now checks target identity even on refusal and blocks replay when it changes. A same-target logical failure can still account for a dispatched write and restore after fresh qualification. [Trial checks](../../tools/hil_tmp11x_trial.py)
- **Expired request dispatch.** A 25 ms synchronous delay inside a 10 ms host budget let the runner send a new request after expiry. A second reproducer used a serial port double that accepted all but the final LF and returned after 50 ms. The runner sent the LF before reporting timeout. The session now checks the deadline before handing off a frame, and the serial transport checks that same deadline before every port write. The regressions verify zero new frames after expiry and an exact journal of the accepted prefix when a partial frame expires. [Session test](../../test/test_hil_runner.py) · [Serial test](../../test/test_hil_serial.py)
- **Interrupted evidence and suite counts.** A simulated operator interrupt escaped the serial acquisition before the summary and archive were written. A successful primary change also counted as a passing volatile suite when restoration failed or was blocked. The runner now retains partial RX/TX evidence on interrupt, records an unresolved restoration after baseline persistence, and requires both verdicts for suite PASS. Serial tests reopen the archive manifest and exercise each restoration verdict. [Serial acquisition](../../tools/hil_tmp11x_serial.py) · [host tests](../../test/test_hil_serial.py)

### Verification

The wrapper deferred the first phase-b request on the edited tree at `2f908e4`. Receipt `20261202-084637-native-29200` records successful whitespace, configure and build checks and 39/40 CTest suites passing. In `04.log`, seven assertions failed during manual initialization in the trial setup. One other case reported unread fixture output at teardown. Delaying the first manual step by 3.1 seconds reproduced `OPERATION_TIMEOUT` with zero callbacks on a 3-second job. The trial setup now uses the compiled CLI's synchronous `begin`, checks for OK and VERIFIED, and runs its scenarios with the same asyncio loop settings as the fixture runner. The dedicated job suite still checks manual stepping, timeout, cancellation and result retrieval.

On the repaired working tree, the seven-suite CTest selection above passed with `-j 4` in 7.79 seconds (CTest 4.0.1, Python 3.12.10, wrapper-built MinGW Release fixture). The trial suite also passed three consecutive runs with `-R '^hil_runner_trial$' --repeat until-fail:3`. The no-port dry-run included the additional counter snapshots. The archived stage 39 summary and transcript matched their SHA-256 manifest. The reference verifier checked all 14 PDFs, the ledger checked six model maps and 31 regressions passed. Version sync, the promptset check and whitespace checks passed. Managed PlatformIO reported Core 6.2.0.

The stage 39 clean acceptance receipt covers `7bab339`. The corrected runner requires fresh wrapper acceptance in phase d. The seven firmware image identities remain tied to `13cc373`; phase b changed Python, tests and documentation only. Phase c owns the two independent reviews on the resulting commit. Physical activity remains NOT RUN without a directly verified fixture grant. Stage 43 owns deliberate remote CI.

## Phase c independent review

**PARTIAL, 2026-12-03.** Two fresh read-only reviewers examined the producer diff from `1ec79267ef49d170a73abe3afceff2317adcba67` through `4ba0137db5da532431f78dbfe82ce0805e490af1` in parallel against prompts 37–39. The reviewed tip is the direct child of `2f908e4`. Its subject and all 12 paths match `commit_20261202-085715.json`. The wrapper's `20261202-092457-native-53860` receipt records 40/40 native tests on the edited parent tree. Its log records the commit at 09:25:15 and upstream equality at 09:25:19 Prague time on December 2.

| Independent finding | Reproduction and correction |
| --- | --- |
| The S2 Arduino receive queue could erase part of a command. | Pinned Arduino 3.3.11 `USBCDC::_onRX` drops the unqueued suffix of a received block. The old owner read the queue without the overflow event. A correct `begin` frame with an extra `!` before LF produced an envelope error and zero writes. Removing that byte to model the drop produced OK and four writes. S2 now registers the CDC descriptor and reads the TinyUSB OUT FIFO directly. The host pump regression places this exact suffix beyond a full 256-byte buffer during a TX stall, then verifies rejection, a subsequent `xfer` and zero sensor callbacks. The linked S2 entry object uses `tud_cdc_n_read` and bounded TX with no `USBCDC::begin` or queue reader. [Arduino entry point](../../examples/arduino/main.cpp) · [pump regression](../../test/cli/parser.cpp) |
| A successful continuous-fresh job could claim a conversion from a lone TEMP read. | Four checksummed inconsistent histories passed the old runner. The driver requires a fresh EEPROM guard and either a retained same-generation READY or a new CONFIG observation of READY before TEMP. The job result now records READY at admission. The runner validates both paths, the verified generation's trust and startup proof. Compiled jobs exercise the two- and three-read paths. The Python regressions reject missing or contradictory evidence. [Driver admission](../../src/Operations.cpp) · [operation checks](../../tools/hil_tmp11x_runner.py) |
| The trial could attribute another owner's writes to its own cycle change. | Inserting a successful `cycle 5` between the final guard and either cycle dispatch produced primary PASS and restoration PASS on the reviewed fixture. The CLI now reports the adapter write-count delta around the actual synchronous call. The runner compares it with the full interval even on a logical refusal. Any surplus ends continuity. Tests cover extra writes during primary change, refusal and restoration, and verify that no later mutation is sent. [CLI evidence](../../examples/common/CliOperations.cpp) · [compiled trial cases](../../test/test_hil_trial.py) |

Both reviewers returned final handoffs. The firmware reviewer also exercised all six models, checked the 44 help forms, boot counters, forbidden routes and the model-specific meaning of pointer 0x07, and verified all seven stored stage 38 ELF/BIN pairs. The runner reviewer traced the grant gate, framing, deadlines, interrupted archives and stable-field restoration. The lead reproduced all three findings and checked the corrections against the driver, pinned SDK, diff and tests.

### Phase c verification

The focused MinGW Release build used GCC 15.1.0, CTest 4.0.1 and Python 3.12.10 on the edited tree based on `4ba0137`.

```powershell
cmake -S . -B build/p53c/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/p53c/host --config Release --parallel 4 --target tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_measurement_jobs_test
ctest --test-dir build/p53c/host -C Release -j 4 -R '^(measurement_jobs_cpp|cli_(parser_cpp|operations_cpp|golden)|hil_runner_(unit|fixture|serial|trial))$' --output-on-failure --no-tests=error
python -B tools/hil_tmp11x_runner.py --fixture build/p53c/host/tmp11x_cli_fixture.exe --library 0.1.0 --model TMP117
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --address 0x48 --trial-cycle 3
scripts/pio.cmd run -j 4 -c build/p53c/default.ini -e esp32s2dev
```

The first focused run identified one changed golden shutdown refusal. The literal now includes zero command-local writes and its updated checksum. All eight suites passed on rerun in 8.98 seconds. The observation campaign ended at request 14, sequence 30, with 18 pointer/read attempts each and zero sensor data or mux writes. The dry-run had a null port. The archived stage 39 transcript and summary both matched their manifest. Reference verification passed for 14 PDFs, register verification passed for six models and 31 ledger regressions, and version sync passed.

The edited default Arduino S2 profile linked with managed PlatformIO 6.2.0 and the stage 38 cache under `build/p34-cache`. The BIN contained the edited-tree source stamp and the matching ELF digest at 0xB0. The build log is `build/p53c/arduino-s2-final.log`. The stage 38 binaries are archived and the physical runner rejects their source revision. Phase d owns the clean acceptance receipt, all seven final CLI links under `build/p53/`, and publication of their identities in the firmware handoff. Generate both Arduino configs from the current `platformio.ini` so they preserve the S2 and S3 CDC selections. The separate minimal/P4 compatibility links still describe the earlier core. Physical activity is NOT RUN without a fixture grant. Stage 43 owns deliberate remote CI.

## Phase d acceptance

**COMPLETE, 2026-12-03.** The accepted source is `cab6b38db9a05fada412c651a8921442f0e2c1c0`, the direct child of `4ba0137db5da532431f78dbfe82ce0805e490af1`. Its subject and 21 paths match `commit_20261203-082704.json`. The wrapper committed the phase-c fixes at 09:43:10 Prague time and recorded equality with `origin/main` at 09:43:14. Both independent reviews and the disposition of their findings are recorded above. Phase d updated evidence and the accepted image table.

| Layer | Result on the accepted source |
| --- | --- |
| Native Release | **PASS, 40/40.** Clean wrapper receipt `local-checks/20261203-094316-acceptance-49420/receipt.json` covers whitespace, configure, build and the complete CTest inventory. Its `04.log` records all seven CLI/HIL suites and `measurement_jobs_cpp` passing. The separate pre-commit receipt `20261203-094234-native-52240` covers the edited parent tree. |
| Compiled observation and dry-run | **PASS.** The two Python commands in the verification plan ran against the wrapper-built fixture and current runner. The TMP117 campaign ended at request 14, sequence 30, with 18 pointer attempts, 18 reads, zero data or mux writes and unsaturated counters. The cycle-3 dry-run reported a null port. The archived stage 39 transcript and summary both matched their manifest. |
| Arduino and native IDF | **PASS, seven full links.** The two managed PlatformIO profiles each built S2 and S3. ESP-IDF 5.5.5 built S2/0, S3/0 and S3/1. All seven maps, shared CLI sources and linked entry points were checked. Each BIN contains the expected chip ID, the clean source SHA, the matching ELF digest at 0xB0 and both phase-c evidence fields. Both S2 Arduino entry objects import the TinyUSB RX and bounded TX FIFO calls. |
| Runner image selection | **PASS.** Called `hil_tmp11x_serial.accepted_image` on all seven real application BINs. The runner accepted nine allowed address/image combinations and rejected the 19 out-of-mask combinations. It also rejected the archived source, archived ELF digest, another profile's BIN and wrong target for every candidate (28 further rejections). [Firmware identities and artifact paths](../firmware-cli-handoff.md#accepted-firmware-builds) |
| Repository evidence | **PASS.** The offline reference check verified 14 PDFs. The register ledger covered all six models and its 31 regressions passed. Version sync, the 55-stage promptset check and the documentation diff whitespace check passed. |

The firmware scripts below use the stage 38 package, component and compiler caches. The two new Arduino configs derive from the accepted `platformio.ini` and preserve S2 CDC-on-boot 0 and S3 CDC-on-boot 1. The edge profiles use 39,063 Hz on S2 and 1 kHz with the second address on S3.

```powershell
build/p53/arduino.ps1
build/p53/idf.ps1 esp32s2 0
build/p53/idf.ps1 esp32s3 0
build/p53/idf.ps1 esp32s3 1
python -B build/p53/verify.py
```

`build/p53/images.json` records all 14 SHA-256 values. A reopened copy of each ELF and BIN matched the inventory in `local-checks/20261203-094316-stage53-firmware/cab6b38-firmware.zip` in the external run directory. Archive SHA-256 is `06cfe5cd5875d27540fdd76d9390df3a8fc2576f1c93c82fd80c63b261a3854a`.

This report delivers `audit-37-39` to stages 40 and 42. Stage 40 requires a directly verified observation grant before opening a port. Stage 41 also requires actual stage 40 evidence and separate volatile scope. Physical work was **NOT RUN**. Adapter timing, post-fault quiescence and electrical claims retain their original fixture gates. Stage 43 owns deliberate remote CI.
