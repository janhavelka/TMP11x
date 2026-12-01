# Stage 37 — Shared diagnostic CLI

## Phase a — Intake, 2026-12-01

**PARTIAL.** Stage 37 is ready for implementation on `main` at `1ec79267ef49d170a73abe3afceff2317adcba67`. Its two outputs are the shared observation processor (`cli-baseline`) and its wire grammar and golden transcripts (`cli-protocol`). Neither exists at intake. Stage 37 follows audit 52 and precedes stage 38 in the [execution sequence](../prompts/SEQUENCE.json).

The incoming commit is the direct child of `c7fdcae113f1de7db350e34de7f637f0935ea602`. Its subject, “Record exact-revision acceptance for the firmware adapter audit”, and its diff match the previous wrapper request: `docs/feature-coverage.md`, `docs/prompts/PROGRESS.md`, `docs/reports/index.md` and `docs/reports/prompt_52.md`. On December 1, Prague time, the wrapper logged the documentation checks passing at 18:45:29, committed at 18:45:30 and verified upstream equality at 18:45:34. The receipt is `local-checks/20261201-184525-docs-48588/receipt.json`. The 33/33 clean native acceptance and twelve firmware links in [audit 52](prompt_52.md#phase-d-acceptance) belong to the parent. The untracked local Claude settings file was present.

### Verified inputs

| Input and producer's accepted source | Evidence inspected at the intake revision |
| --- | --- |
| `host-test-entrypoint`, `version-tools` · [10](prompt_10.md) · `a3994f4` | Root `CMakeLists.txt` gates C++ fixtures, Python and CTest on `TMP11X_BUILD_TESTS` and gives registered tests a 120-second timeout. `library.json` supplies 0.1.0, `scripts/generate_version.py` generates `include/TMP11x/Version.h`, and `tools/check_version_sync.py` checks the mirrors. The processor can call the linked `TMP11x::version()`. |
| `sync-api` · [27](prompt_27.md) · `f526449` | `include/TMP11x/TMP11x.h`, `src/TMP11x.cpp`, `src/Diagnostics.cpp`, `src/LatestRead.cpp` and `test/test_sync_api.cpp` distinguish raw bound-only reads, managed acquisitions and passive retrieval of the last published sample. `getCapabilities()` takes the BOM model directly. |
| `job-lifecycle` · [28](prompt_28.md) · `7321cac` | `src/Operations.cpp` implements `getOperationSnapshot()` as a const slot copy. Only a poll services expiry. Cancellation retains terminal status until a matching token claims it. `passiveSnapshotAtExpiry` in `test/test_job_lifecycle.cpp` gives the driver-level oracle for the CLI test. |
| `measurement-jobs` · [30](prompt_30.md) · `1ac7f36` | `startRead` in `src/Operations.cpp` dispatches the three read kinds through `src/Acquisition.cpp`. `test/test_measurement_jobs.cpp` exercises late/failed reads, continuous evidence and the guarded one-shot. Preserve the selector, token serial and terminal status. |
| `native-qualification` · [33](prompt_33.md) · `b37db67` | Its 30-test Release and UBSan runs and exported six-model consumer are historical baselines. `test/support/FakeTmp11xDevice.{h,cpp}` supplies scripted outcomes and owned callback traces. The fixture in `test/test_job_lifecycle.cpp` shows how to inject a controlled clock alongside the fake. Add CLI coverage to the root entrypoint documented in `docs/testing.md`. |
| `audit-28-33` · [51](prompt_51.md) · `411a99c` | The audit closed the pre-TEMP deadline and foreign-pointer defects. Inspecting `src/LatestRead.cpp`, `expiryBeforeTempCallback` and the fake shows why CLI output must preserve missing observation evidence and failed attempts. |

### Source decisions

The sibling worktrees were clean and each HEAD matched its local `origin/main`. TMP1x2 at `0791429f8fce1170e2082f1b011456fc461318b8` provides fixed line storage and whole-line rejection in `examples/common/Tmp1x2Cli.{h,cpp}`, operation correlation in `Tmp1x2CliDiagnostics.cpp` and output/help in `Tmp1x2CliOutput.cpp`. Keep the framing and correlation principles. Its marker command, direct bus hooks, resettable statistics and polling or taking a result during inspection conflict with this contract. TCA9548A at `63b356afd6cb90642628e407548cacea3851aa96` demonstrates cached health/settings and discard-through-delimiter recovery in `examples/common/Tca9548aCli.cpp` and `CliLineBuffer.h`. DP8382x at `7740caa6d4f59544b2990c13e66b4c00efe25d27` documents strict token arity, retained output and distinct request/operation completion in `docs/prompts/CLI_CONTRACT.md`. The [TMP11x contract](../prompts/CLI_CONTRACT.md) governs command names and sensor effects. Preserve the original MIT notices for any adapted source.

Both `examples/arduino/Console.h` and `examples/esp_idf/basic/main/Console.h` offer reads and writes of up to 64 bytes. A write can accept zero or a prefix. Both examples already obtain a boot nonce and firmware metadata in `main.cpp`. The native `IdfTransport.h` snapshot has a session and separate pointer, data, read and mux counts. Arduino's `WireTransport.h` has an additional general `otherTransfers` count. The direct example has no mux route. Keep that distinction when projecting a passive `xfer` snapshot. Neither console's return count signals an upstream RX overrun. The shared input boundary needs explicit loss notification and machine framing that detects damaged records. Hardware-level loss visibility still depends on the endpoint.

An independent read-only review checked the diagnostic routes, shadow maps and acquisition provenance. The lead confirmed the following constraints in `src/Diagnostics.cpp`, `src/Acquisition.cpp`, `src/LatestRead.cpp` and `src/DeviceEvidence.cpp` against the six-model ledger. The TI register maps and CONFIG fields are in SBOS740A pp. 24–26, SNOSD82D pp. 25–28 and SNIS236 pp. 32–35. [Pinned sources](../reference/README.md)

- Startup binds through the driver with zero transfers. Before initialization, `read` uses `readRegister(command::temperature, ...)`. This observes TEMP, consumes DATA_READY and leaves the managed cache alone. After initialization `readLatest()` publishes a sample. `latest` uses `getLastSample()`, including absent-cache status, original timestamp, trust, raw counts and acquisition kind. `read --fresh` uses `tryReadFresh()` and reports its actual precondition or readiness result.
- `identity`, `config`, `status`, `dump` and `eeprom` use the bound diagnostic API. Disclose CONFIG/TEMP clear masks, possible loss on failed destructive reads and historical alerts via `getAlertStatus()`. Snapshot APIs verify identity first and preserve partial words and the failing pointer. Label EEPROM data as volatile shadow observations. On TMP116/N, 0x07 is EEPROM3. On TMP117 variants and TMP119 it is OFFSET. Discovery needs a finite application-authorized candidate list within 0x48–0x4B and an owner-slot check before any separate candidate binding. The public `probe()` reads only its bound address.

### Phase-b deliverables and bounds

Implement `examples/common/Tmp11xCli.{h,cpp}`, with byte I/O, clock, firmware identity and adapter counters supplied by the owner. Build the scripted stdin/stdout fixture at `test/cli/fixture.cpp`; put parser cases, transcript comparisons and literal golden files under `test/cli/`. Register the fixture and tests in the root `CMakeLists.txt`. Write `docs/cli-protocol.md`, update `docs/testing.md` and record implemented coverage in `docs/feature-coverage.md`. The [stage prompt](../prompts/37_cli-baseline.md) and [handoff inventory](../prompts/HANDOFFS.md) define the ownership boundary.

- Proposed v1 bounds for the implementation and boundary tests: 256 ASCII bytes per request excluding CR/LF, at most 24 tokens including envelope fields, one active command response, one pending output record of at most 1,024 bytes including LF, and at most 64 bytes in each direction per owner turn. Emit bounded multiword results as indexed records followed by a terminal record declaring the record count. Check maximum-width fields against the limits in compiled tests before freezing the protocol.
- Define a session-qualified request ID, a length/integrity check on machine frames, sequence numbers and restart handling. A malformed, truncated or overlong line, or an RX-loss notification, discards the entire affected line through its delimiter. EOF with an unfinished line cannot dispatch. Retain the unsent suffix across short writes and stalls. Give overflow/loss an observable error or sequence gap. Quiet batches omit echo and prompts. Only complete records from the current session can satisfy a request.
- Document arity, defaults, enum spellings, units, numeric bounds, maximum work and effects for **every** command in the canonical table, including reserved stage-38 routes. Freeze bind defaults, job configuration/profile arguments, finite deadlines and watch count. Keep FIRST_ACK internal. Reject startup seed/options before I/O. Specify argument-free `invalidate`, the exact `shutdown` alias, default automatic polling and explicit `job step`. A valid reserved command gets an unavailable response and stays out of operational help.
- Records carry library version, firmware source/build identity, protocol and boot/session identity, selected model/address, observed ID or null, request ID, operation token when present, observation time, raw words, side effects and symbolic status. Immutable fields may reside in a referenced session header. Keep request acknowledgement, terminal request result, and terminal operation result distinguishable. Use the driver slot as authority and identify the issuer without printing a process address.
- Implement passive `help/version/model/addr/caps/health/settings/jobs/bus/latest/xfer` and the explicit observation routes above. Count all attempted adapter transfers since boot, including failures and health-neutral reads. Keep authorized mux writes separate and expose saturation. Stage 38 owns lifecycle, mutations, live job controls, finite watch/stop, final help and both firmware integrations and fresh links. Stage 39 consumes this same protocol and compiled fixture. Stage 43 owns deliberate remote CI.

### Verification plan

Register `cli_parser_cpp` and `cli_golden` with CTest. The latter must drive the compiled fixture and compare its output with checked-in transcripts. Both must be discoverable with the SDKs absent and the tests-on profile enabled.

| Compiled case | Required evidence |
| --- | --- |
| Framing and output loss | Split requests at every byte. Sweep lengths around the limit and fuzz longer lines. Cover CR/LF/CRLF, EOF without delimiter, NUL, invalid token/model/enum, excess arguments, `--startup`, reported RX loss, corrupted length/integrity, zero and short writes, and a quiet burst exceeding available output. Check zero dispatch for rejected lines, including a valid-looking suffix, recovery on the next line, and no truncated success. |
| Bind-only observations | Check zero boot transfers. Inspect every passive command against unchanged adapter counters and callback trace, including unknown ID. Across six models check signed TEMP counts, absent/historical cache, flag loss, alert retention, authorized-only discovery, identity mismatch and partial ordered dump/EEPROM errors. Confirm reads change only the expected pointer/read attempts and emit no sensor data writes. |
| Slot and correlation | Disable automatic service in the fixture. Admit through the real driver, advance its clock to expiry, send `jobs` twice, cancel through the driver, query `jobs` again, then take the same token once. Expect ACTIVE twice, then RESULT_PENDING/CANCELLED, zero query transfers and an intact result. Check stale/mixed sessions, token association, explicit nulls, record order, counts and terminal kinds against literal transcripts. |

For code checkpoints the PC wrapper owns the MinGW Release build and complete native suite. Its commands, using the existing ignored build directory, are:

```powershell
cmake -S . -B build/agent-loop/local-verification/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/agent-loop/local-verification/host --config Release --parallel 4
ctest --test-dir build/agent-loop/local-verification/host -C Release -j 4 --output-on-failure --no-tests=error
```

After those tests exist and the wrapper has built them, use the focused command below for parser and golden evidence. Inspect any failure log. Phase d requires a clean acceptance receipt for the exact source revision with the full registered inventory, including both new cases. A source fix after that receipt requires fresh acceptance. Use the receipt for checks it already covers.

```powershell
ctest --test-dir build/agent-loop/local-verification/host -C Release -R '^cli_(parser_cpp|golden)$' --output-on-failure --no-tests=error
python -B scripts/check_promptset.py
python -B scripts/check_references.py
python -B tools/check_version_sync.py
git diff --check
```

At intake, Python 3.12.10 verified all 14 pinned PDFs and version sync. The ledger validator and all 31 regressions passed. The 55-stage promptset and whitespace checks passed. The managed Windows PlatformIO launcher and its selected executable are present. The host CLI has no MCU build or fixture prerequisite. Stage 34/35 adapter timing and post-fault quiescence, stage 36 electrical evidence, and physical qualification retain their existing owners. No CLI tests, firmware links, uploads or remote CI ran in phase a.

## Phase b implementation

**PARTIAL, 2026-12-01.** The working base was `253c9bc90d981c1b661924da76c7ef90a5f48295`, direct child of the phase-a base. Its subject and the three documentation paths match `commit_20261201-185704.json`. The diff adds the intake report and updates progress and the report index. The wrapper logged commit at 19:12:19 and upstream equality at 19:12:23 Prague time. It logged no separate phase-a documentation-suite receipt. Phase-a check results are recorded above.

| Output | Implementation and evidence |
| --- | --- |
| `cli-baseline` | [Processor and byte interface](../../examples/common/Tmp11xCli.h), [framing and grammar](../../examples/common/Tmp11xCli.cpp) and [observation dispatch](../../examples/common/CliObservations.cpp). One grammar validates complete requests before any observation and keeps reserved stage-38 operations out of help. The owner supplies a bound driver, boot metadata, discovery policy and adapter counters. |
| `cli-protocol` | [Protocol v1](../cli-protocol.md) specifies the complete command grammar, bootstrapping, field and work bounds, error recovery and request/operation correlation. [Observation fields](../cli-observations.md) specify cache and register provenance, possible destructive effects and partial evidence. The two literal request/response pairs live alongside the [compiled fixture](../../test/cli/fixture.cpp). |
| Host entrypoint | [Root CMake](../../CMakeLists.txt) registers `cli_parser_cpp` and `cli_golden` with the existing tests-on profile. [Testing guide](../testing.md#run-the-compiled-cli-fixture) covers interactive pipes, model selection, reproducible sessions and fault injection. |

The request budget is 256 bytes and 24 tokens. A checked whole line carries the session and increasing request ID. Short writes retain the suffix. A stalled output blocks further input consumption. Failed scans return captured rows before their error terminal. A query of a free, active or result-pending slot reads only the driver's snapshot.

An independent read-only review traced EEPROM access, flag consumption, cache precision, job retention and lost input. It found that formatting each queued row from the device's current identity could relabel an earlier dump after a rebind. The processor now captures response identity at dispatch. The `retainedReplyIdentity` regression unbinds before draining a ten-word dump one byte at a time, verifies the original target on all eleven records, then checks the unbound identity on the next request.

### Focused checks on the edited tree

MinGW GCC 15.1.0 built both examples-only executables against the existing wrapper-built core archive. The core sources and headers match the intake revision. Commands run from the project root:

```powershell
g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -Iinclude -Iexamples/common test/cli/parser.cpp examples/common/Tmp11xCli.cpp examples/common/CliObservations.cpp test/support/FakeTmp11xDevice.cpp build/agent-loop/local-verification/host/libTMP11x.a -o build/p37b/parser.exe
g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -Iinclude -Iexamples/common test/cli/fixture.cpp examples/common/Tmp11xCli.cpp examples/common/CliObservations.cpp test/support/FakeTmp11xDevice.cpp build/agent-loop/local-verification/host/libTMP11x.a -o build/p37b/fixture.exe
./build/p37b/parser.exe
python -B test/cli/test_golden.py build/p37b/fixture.exe
```

Both compiles and both executing checks passed. `fragmentationAndBackpressure`, `framingFailures` and `exactCapacity` covered every split of an ID request, zero/short writes, a 128-request burst, deterministic overlength fuzzing, EOF, explicit RX loss and the 255/256/257-byte boundary. `localRefusalsAndCache` and `shadowMapsAndEffects` covered bind-only TEMP, true and unproven freshness, historical samples, six BOM maps, authorization, failed scans and zero data writes during register observations. `passiveJobsAtExpiry` observed ACTIVE twice, cancelled, observed the retained terminal and took it exactly once. `reservedGrammar` and `sessionBootstrap` exercised accepted reserved shapes, local refusal, watermark limits and reconnect. Both golden captures matched byte for byte and the pipe handshake succeeded while stdin remained open.

The offline verifier passed all 14 pinned PDFs. The six-model register ledger and all 31 ledger regressions passed. Phase c will verify the wrapper's native checkpoint and review the committed diff in a fresh session. Phase d owns exact-source acceptance. Stage 38 owns MCU wiring and target links, stage 39 consumes this fixture, and stage 43 owns deliberate remote CI. Firmware links, physical actions and remote CI were NOT RUN here.

## Phase c review

**PARTIAL, 2026-12-01.** The 21 paths and subject in `commit_20261201-191225.json` match `206de2d08fee89441bfd41d349a435235317a718`, the direct child of `253c9bc90d981c1b661924da76c7ef90a5f48295`. The wrapper checked the phase-b working tree on the parent. Its native receipt records successful whitespace, configure, build and test checks, and its CTest log contains 35 distinct passes. At 19:42:56 Prague time the wrapper logged that receipt and the commit. At 19:43:00 it verified equality with `origin/main`. The receipt is `local-checks/20261201-194246-native-47004/receipt.json`. The local Claude settings file was present at review and stays outside the commit request.

Two fresh independent reviewers examined the phase-b diff in parallel. One traced diagnostics, precision, flag consumption, transfer counts and the six shadow maps through the driver and compiled fixture. The other checked request and response framing against the parser, including maximum session/request values, bootstrap, replay and the 24-token limit. The lead checked the findings against the code, the register maps and CONFIG fields in the pinned datasheet pages cited in phase a, and the actual bytes from the fixture.

| Finding | Checked edit or verification |
| --- | --- |
| A discovery row could report a compatible ID against the template model while the common envelope named the owner's different BOM model. | Each row now includes `candidate_model`. In `discoveryModels`, the owner is a TMP117 at 0x48 and the authorized peer is a TMP116 at 0x4A. The test verifies both labels, raw ID words and exactly two ID reads at those addresses. The new assertion failed against the phase-b CLI archive and passed against the edit. A subsequent short owner ID read reports its earlier ID in the envelope and null raw/time for the failed observation. |
| The parser tests checked the 1,024-byte record limit using short metadata. | `maximumWidthOutput` exercises 96-byte firmware and build values, a 64-byte target, the maximum 64-bit nonce and 32-bit request ID. It verifies the complete fields, length, checksum and sequence. A separate response in the same test returns four distinct, ten-digit adapter counts and the saturation flag with zero transfers. The protocol now gives the metadata limits. |
| A failed managed TEMP read followed by a passive lookup and rebind lacked a wire-level regression. | `localRefusalsAndCache` checks null raw/time and possible DATA_READY consumption on the short transfer. The historical sample keeps its original counts, capture tick, acquisition kind, freshness, trust and generation. Binding a new address clears the ID and sample without another transfer. |

The six-model cases checked EEPROM pointers and TEMP/CONFIG acknowledgements before initialization. The slot test admitted through the driver, advanced the clock to expiry, observed ACTIVE twice without polling, cancelled, observed the retained result and took it once. The existing delayed-drain test checked the owner identity on all ten dump rows and their terminal after unbind. Both firmware console hooks still accept bounded 64-byte chunks and partial writes. The sibling sources remain at the phase-a revisions.

### Phase c checks

- On the wrapper-built phase-b binaries, CTest 4.0.1 passed both focused tests using the phase-a `ctest -R` command.
- On the phase-c edits, the two phase-b direct `g++` commands above with output paths under `build/p37c/` passed using GCC 15.1.0, C++17 and warnings as errors. `./build/p37c/parser.exe` and `python -B test/cli/test_golden.py build/p37c/fixture.exe` passed. Both literal transcripts and the open-stdin handshake ran through the edited processor.
- A separate pipe replay against that executable checked all 19 operational help forms, their statuses and row counts/indices. All three printed protocol examples passed. The 24-token request consumed its ID and returned INVALID_PARAM. The 25-token framing error left its ID available for a bus-silent counter query. The registered parser also exercised reserved forms, split input, overlength, lost bytes, EOF, stalls and short writes.
- Python 3.12.10 passed `scripts/check_promptset.py`, `scripts/check_references.py` (14 PDFs), `tools/check_version_sync.py`, `tools/check_register_ledger.py` and `tools/test_check_register_ledger.py` (31 regressions). The incoming commit and reviewed working diff passed `git diff --check`.

The phase-c edits require a new wrapper native checkpoint and clean-source phase-d acceptance on the resulting revision. Stage 38 owns firmware wiring, links, mutations and live job/watch routes. Physical qualification and stage 43 remote CI remain with their assigned stages.

## Phase d acceptance

**COMPLETE, 2026-12-01.** The accepted source is `4c70432e7abe8ba283a954a97bfac8cf4a801436`, the direct child of `206de2d08fee89441bfd41d349a435235317a718`. The subject and all ten changed paths match `commit_20261201-195714.json`. The wrapper recorded a native PASS on the edited parent tree at 20:19:36 Prague time (`local-checks/20261201-201921-native-90968/receipt.json`), committed at 20:19:37 and verified `main` equaled `origin/main` at 20:19:42.

The wrapper's separate clean-source receipt, `local-checks/20261201-202714-acceptance-35360/receipt.json`, names the accepted SHA and sets `clean_source` to true. At 20:27:36 Prague time it recorded PASS for whitespace, MinGW Release configure and build, and all 35 distinct native tests. It used the configure, build and test commands in the verification plan above. The native suite includes version sync, the register ledger and its 31 regressions, `cli_parser_cpp` and `cli_golden`.

Two independent read-only acceptance reviewers checked the phase-c diff. The diagnostics review traced discovery model attribution, read-only shadow maps, TEMP and CONFIG read-to-clear effects, and historical sample retention through the core. The protocol review checked model spellings, framing and request correlation, retained output and the maximum-width regression. The lead checked the implementation and test assertions. Neither review found a blocker requiring a source change.

| Focused acceptance check | Result |
| --- | --- |
| `ctest --test-dir build/agent-loop/local-verification/host -C Release -R '^cli_(parser_cpp|golden)$' --output-on-failure --no-tests=error` | PASS, 2/2 with CTest 4.0.1. Parser cases cover framing and quiet bursts, six shadow maps, failure provenance and passive slot inspection at expiry. Golden tests matched both literal transcripts and exercised the open-stdin handshake. |
| `python -B scripts/check_references.py` | PASS, 14 pinned PDFs with Python 3.12.10. |
| `python -B scripts/check_promptset.py` | PASS, 55 stages and their dependency, ownership and link checks. |
| `git diff HEAD^ HEAD --check` and `git diff --check` | PASS for the accepted source commit and the closure edits. |

`cli-baseline` is the [shared processor](../../examples/common/Tmp11xCli.h) and [compiled host fixture](../../test/cli/fixture.cpp). `cli-protocol` is the [v1 grammar and record schema](../cli-protocol.md), the [observation field contract](../cli-observations.md) and the [literal transcripts](../../test/cli/). Stage 38 owns firmware wiring, fresh MCU links, mutating routes, live job controls and final help. Stage 39 consumes the protocol and fixture. MCU links and physical testing were NOT RUN in this acceptance. Deliberate remote CI remains with stage 43.
