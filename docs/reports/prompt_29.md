# Prompt 29 — Cooperative initialization, configuration and recovery

## Phase a — Requirements and baseline, 2026-11-30

**PARTIAL.** All six declared inputs are available. The public configuration starts currently pass a null step to admission. Stage 29 connects them to the existing Apply phases and tests them through the public slot. Stage 30 owns measurement jobs. [Stage requirements](../prompts/29_cooperative-config.md), [owner contract](../owner-operations.md), [handoffs](../prompts/HANDOFFS.md).

The input is `40afb08a5b82c7d3ffc473cbdabecbaa72d76a3e` on `main`. The prompt 28 closure request `commit_20261130-095704.json` matches the subject `Close cooperative admission and retained results` and the four changed paths in Git: `docs/feature-coverage.md`, `docs/prompts/PROGRESS.md`, `docs/reports/index.md` and `docs/reports/prompt_28.md`. Its parent is `7321cac8e9dc49e0c3634320cb1bbcb228117429`. The wrapper recorded exit 0, upstream equality at 10:01:44 Prague time and prompt 28 completion at 10:01:45. Both local refs still matched at entry. [Prompt 28 acceptance](prompt_28.md#phase-d-acceptance), [progress](../prompts/PROGRESS.md).

### Inputs verified at this revision

| Producer and artifact | Code and evidence used for the brief |
| --- | --- |
| 18 · `safe-apply-engine`, `sync-initialize-recover` | `begin()` and `recover()` replay the bound target. Settings changes run Apply with a candidate and check the existing owned fields on preflight. The engine already steps from ID through guarded shutdown and ordered readback to final CONFIG. [Synchronous entries](../../src/TMP11x.cpp), [Apply](../../src/Apply.cpp), [step and comparator tests](../../test/test_apply.cpp). |
| 19 · `config-trust` | Register observations record partial fields, flag consumption, guard interruption, drift and ambiguous writes. The public snapshot distinguishes desired settings, observations and the last verified generation. [Evidence handling](../../src/DeviceEvidence.cpp), [trust tests](../../test/test_trust.cpp). |
| 23 · `offset-feature` | Apply reads back managed OFFSET and observes supported unmanaged calibration. The six-model fixture checks signed words and preservation of the seeded EEPROM3 word on TMP116/N. [Full-profile recovery test](../../test/test_sync_api.cpp), [offset acceptance](prompt_23.md#phase-d-acceptance). |
| 28 · `job-lifecycle` | The device owns the staged settings, token, budget and retained result. Poll, tracked transport and passive inspection work with the private step interface. The public availability tests currently expect all four starts to refuse. [Device slot](../../include/TMP11x/TMP11x.h), [poll and admission](../../src/Operations.cpp), [lifecycle tests](../../test/test_job_lifecycle.cpp). |
| 12 · `register-fake` | One trace entry records each callback's address, bytes, timeout and physical result. Scripts can ignore an acknowledged write, apply a partial word or consume flags on a failed read. [Fixture](../../test/support/FakeTmp11xDevice.h), [transport tests](../../test/test_register_transport.cpp). |

Prerequisite 25 supplies the pending addressed-reset interval. A replay at that address must service any outstanding wait before identity, then establish missing startup proof. The configuration jobs issue zero reset commands. [Reset](../../src/Reset.cpp), [reset outcome cases](../../test/test_reset_outcomes.cpp).

### Source decisions

TMP1x2's clean local checkout, tracking ref and GitHub `main` resolved to `0791429f8fce1170e2082f1b011456fc461318b8`. Its blocking apply and owner poll call the same step function. Its failure matrix interrupts each physical callback and tests whether a failed write took effect. Reuse those patterns. TMP11x stages sensor settings only, measures callback completion with the bound clock and parks startup/EEPROM waits for the owner. Its comparator order, OFFSET, encodings and timing come from TMP11x sources. [Sibling begin](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/src/TMP1x2.cpp#L72-L76), [shared apply](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/src/TMP1x2Configuration.cpp#L145-L299), [poll](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/src/TMP1x2Operations.cpp#L192-L236), [fault matrix](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/test/jobs/test_jobs.cpp#L508-L545).

On TMP116/N the startup prose describes BUSY clear during load, while the field tables describe it asserted. For all models, retain the driver's 3 ms FIRST_ACK policy from compatible ID completion under stable power, then read the operation-local EEPROM_UL guard. TMP117/M/N and TMP119 describe ignored CONFIG and limit writes during startup. The effect of an OFFSET write during load is unspecified. Read CONFIG for verification with its alert and DATA_READY side effects. Pointer `0x07` is EEPROM3 on TMP116/N and signed OFFSET on the other four models. [SBOS740A pp. 17, 24, 26–30](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=17), [SNOSD82D pp. 18, 25, 27–31](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=18), [SNIS236 pp. 20, 32, 34–38](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=20), [register ledger](../registers/tmp11x.json).

### Phase-b implementation and test brief

Keep resumable Apply state in fixed storage across polls. Share one phase sequence and one active time/work budget per operation. Today Apply owns a stack-local budget started from `binding.operationTimeoutMs`; job admission starts a budget from the explicit job timeout. Nesting `Apply::step()` inside `poll` would run two dispatch and wait checks. Preserve synchronous begin/configure/recover and setters, including their admission, serial and result-slot behavior. [Apply state](../../src/Apply.h), [budget](../../src/OperationBudget.cpp), [operations](../../src/Operations.cpp).

Two boundaries require direct tests. `Apply::writeConfig` currently adopts the candidate before `writeFrame` checks job time and transfer allowance. Commit first-write intent after the last local refusal point, immediately before the physical callback. `Apply::readConfig` currently publishes initialization, generation and verified trust on final readback, before a surrounding poll could observe expiry. Record physical evidence on return and promote the profile only at timely terminal success. Preserve the first unresolved dirty cause and affected fields at every terminal exit, including cancel and zero-budget expiry between steps. [Apply](../../src/Apply.cpp), [frame authorization](../../src/RegisterTransport.cpp), [poll and terminal retention](../../src/Operations.cpp).

Extend the public cases in `test/test_job_lifecycle.cpp`. Register a focused `configuration_jobs_cpp` suite in [CMake](../../CMakeLists.txt) for the following public traces. Use literal expected frames and independent register words alongside synchronous parity.

| Proposed case | Acceptance evidence |
| --- | --- |
| `publicAdmissionAndRetention` | Exercise all three starts. Configure rejects each of the 13 immutable binding changes, invalid profiles, uninitialized/dirty state and unsupported managed offset. Failed starts preserve token, serial, slot and target with zero I²C. Mutating the caller's accepted Config cannot change the staged settings. Repeat competing starts, teardown, invalidation and unrelated I²C in ACTIVE and RESULT_PENDING. Check passive snapshot, cancel, repeat poll and foreign/stale/matching take, including failed jobs and exactly-once release. Retain the stage 28 allocation and READ refusal checks. |
| `startupAndGuardAcrossTurns` | At 10 ms clock resolution, ID completion at 50 permits the 3 ms policy guard at 70. Exercise expiry at 70, cancellation before proof, a new origin after invalidation and reuse of the original Config after verified replay. Check incompatible ID, pending reset and TMP116 BUSY-clear at startup. Guard `0xC000` refuses immediately, `0x4000` parks for a rounded 1 ms from completion, and CONFIG BUSY preserves flags and requires paced guard renewal and re-verification. No write before proof and locked-idle guard. |
| `profileReplayParity` | Compare synchronous and cooperative traces for all six BOM selections. Verify SD and comparator mode before an inverted alert pair, and both ordered limits before enabling therm. A target from the sync fixture ends at CONFIG `05DC`, TLOW `FF00`, THIGH `0180`, and managed OFFSET `FFE0` where supported. Also test explicit zero, nonzero unmanaged calibration and unexplained unmanaged drift. TMP116/N never touches `07` during replay. Assert the address, permitted write pointers, zero reset bits and final baseline with no fresh-sample credit. |
| `interruptEveryApplyPhase` | Sweep each callback in the success traces, including both limit orders, offset branches and comparator transition. Cancel at each nonterminal boundary. Inject timely errors, ignored writes, partial writes and short destructive reads. Before first SD invocation retain the old target, including on deadline refusal inside the frame. After invocation retain the full candidate and dirty evidence even on a NACK. Stop at the injected failure. Match physical counts, affected fields and flags, then take the result and verify that an explicit recovery restores every owned word. |
| `pollDeadlineAndPublication` | Exercise budgets 0, 1 and 255, CPU-only transitions, wrap, frozen-clock waits and a deliberately conflicting caller time. Check exact callback deltas and timeout grants, 32 dispatches per turn, 256 per operation and the 1,000,001st unsuccessful same-tick positive-budget wait. At equality, late success and late error retain timeout and the physical callback outcome. A late final CONFIG with HIGH/ready retains word, timestamp and effects. Also expire after timely readback but before publication. Neither case promotes generation or initialization or replaces the cache. Consume result and alert events in both orders. |

Update the eight public job method descriptions where affected and the availability text in the [README](../../README.md), [changelog](../../CHANGELOG.md), [owner guide](../owner-operations.md), [testing guide](../testing.md) and [feature coverage](../feature-coverage.md). Stage 30 consumes the slot/Apply integration for measurement jobs, 31 and 32 extend fault and variant coverage, 51 audits the range and 38 connects the CLI.

### Verification

The existing `build/host` cache selects MinGW Makefiles, Release and `TMP11X_BUILD_TESTS=ON`. These commands passed at the input SHA using GCC 15.1.0, CMake/CTest 4.0.1 and Python 3.12.10. Logs are in `build/p29a/`.

```powershell
cmake --build build/host --config Release --parallel 4
ctest --test-dir build/host -C Release -R '^(job_lifecycle|apply|trust|binding|sync_api|register_transport|health|identity|eeprom|limits|alert_comparator|conversion_settings|reset|reset_outcomes)_cpp$' --output-on-failure
ctest --test-dir build/host -C Release --output-on-failure
python -B scripts/check_references.py
```

The build passed, all 14 focused suites and all 28 registered suites passed, and the reference verifier confirmed all 14 pinned PDFs. The 55-stage checker (`python -B scripts/check_promptset.py`), 35 local report links and Git whitespace checks including the new report passed. The Windows launcher `scripts/pio.cmd` resolves to the installed `C:\pio\penv\Scripts\pio.exe`.

For phase b and final acceptance, rebuild with the same command and run the following filter followed by the unfiltered CTest command above. Expect 15 focused and 29 total suites with the proposed registration.

```powershell
ctest --test-dir build/host -C Release -R '^(configuration_jobs|job_lifecycle|apply|trust|binding|sync_api|register_transport|health|identity|eeprom|limits|alert_comparator|conversion_settings|reset|reset_outcomes)_cpp$' --output-on-failure
```

At closure, build and run the tests-off consumer with the commands below. Compile each installed header in isolation with `g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -fsyntax-only -x c++ -`. Check public Doxygen with warnings as errors and inspect the changed job descriptions. Repeat reference, promptset, link and whitespace checks on the final tree. Record the tested SHA and logs, reconcile the coverage rows, then update progress and the index. Firmware links belong to stages 34–36, physical fixtures to 40–41 and the first remote CI checkpoint to 43.

```powershell
cmake -S examples/native_consumer -B build/p29d/consumer -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE -DCMAKE_DISABLE_FIND_PACKAGE_Git=TRUE
cmake --build build/p29d/consumer --config Release --parallel 4
build/p29d/consumer/tmp11x_native_consumer.exe
```

## Phase b implementation

**PARTIAL, 2026-11-30.** Tested the working changes on `2a07f5f76b19b36a49925363f342be2ffb6049fa`. Its subject, parent `40afb08a5b82c7d3ffc473cbdabecbaa72d76a3e` and sole report path matched the phase-a request. The 10:19:58 Prague wrapper receipt and the local refs both recorded equality with `origin/main`.

`startInitialize`, `startConfigure` and `startRecover` now run the same Apply phases as the synchronous methods. The slot owns the copied target, current phase and explicit job budget across polls. The blocking caller supplies local storage and the bound synchronous timeout. Each new operation starts with its own guard. If a prior addressed reset still has an outstanding wait, the engine honors it before ID and establishes missing FIRST_ACK proof from that operation's compatible read. [Apply phases](../../src/Apply.cpp), [device slot](../../include/TMP11x/TMP11x.h), [public starts and poll](../../src/Operations.cpp).

The checked write frame commits the target immediately before invoking the first guarded shutdown write. A local deadline refusal there preserves the previous target. A NACK from that callback retains the full candidate and marks the possible effect. The final CONFIG read records its word and flags before the terminal time check. Only timely success commits the verified generation. Cancellation, timeout and failed readback leave a result for a matching take and preserve unresolved dirty fields. [Frame boundary](../../src/RegisterTransport.cpp), [result retention](../../src/Operations.cpp).

| Cases run through public jobs | Observed evidence |
| --- | --- |
| `admissionPreservesBinding`, `occupiedInstanceRejectsLiveCalls`, `resultTakenExactlyOnce`, `allocationFreeLifecycle` | All 13 binding changes were rejected before I²C. Both occupied states rejected competing calls for each configuration job. Foreign and stale tokens preserved the result. A public ID mismatch retained one physical callback and incurred zero heap allocations. [Lifecycle tests](../../test/test_job_lifecycle.cpp). |
| `profileReplayParity`, `interruptEveryApplyPhase` | All six models matched the literal initialization and configuration frames and the corresponding synchronous traces. Both comparator transitions were interrupted at every nonterminal callback boundary, with transport failure injected at every callback in separate runs. Recovery restored both limits and the desired CONFIG. Supported managed OFFSET reached `FFE0`; unmanaged calibration survived replay. TMP116/N preserved EEPROM3. [Configuration job tests](../../test/test_configuration_jobs.cpp). |
| `startupAndGuardAcrossTurns`, `pendingAddressedReset`, `busyFinalVerification`, `waitAndDispatchBounds` | A 10 ms clock deferred the startup guard by 20 ms from compatible ID completion. BUSY at final CONFIG required another guard and matching CONFIG. A frozen wait stopped at the 1,000,001st unsuccessful check. Persistent BUSY stopped at 256 callbacks with zero writes. [Timing and guard cases](../../test/test_configuration_jobs.cpp). |
| `deadlineAtFirstWrite`, `pollDeadlineAndPublication` | Expiry before the first write retained five reads and the old target. Invoked writes retained six physical attempts and the candidate, including on a late NACK. At wrap, final CONFIG received a 3 ms grant. A complete `A220` at expiry retained HIGH, DATA_READY and its timestamp. Expiry between a timely read and publication also kept initialization false and generation zero. [Deadline cases](../../test/test_configuration_jobs.cpp). |

| Local verification | Result |
| --- | --- |
| `cmake --build build/host --config Release --parallel 4`, phase-b CTest filter above, then `ctest --test-dir build/host -C Release --output-on-failure` | PASS, 15 focused and 29 total suites with GCC 15.1.0 and CMake/CTest 4.0.1. Logs in `build/p29b/{build,focused,ctest}.log`. The first build against the old lifecycle fixture exposed its stage-28 expectation that initialization was unavailable. The updated fixture exercises admission and execution. |
| Tests-off consumer configure/build/run as above, using `build/p29b/consumer` | PASS, printed `0.1.0`. Log in `build/p29b/consumer.log`. |
| Standalone header command above and `doxygen -` with warnings as errors and XML for the public headers | PASS, nine headers compiled individually and all eight job methods had descriptions with Doxygen 1.13.2. Logs in `build/p29b/{headers,doxygen,doxygen-methods}.log`. |
| `python -B scripts/check_references.py`, `python -B scripts/check_promptset.py`, changed local links and Git whitespace | PASS, 14 pinned PDFs and the 55-stage promptset with Python 3.12.10. Logs in `build/p29b/`. |

The `configuration-jobs` implementation is ready for fresh phase-c review. Stage 30 owns READ jobs. MCU links (34–36), fixture evidence (40–41) and remote CI (43) remain open.

## Phase c review

Reviewed `f446ad3a6cb468c1b3408546ec8bb5ba0a649478` against parent `2a07f5f76b19b36a49925363f342be2ffb6049fa`. The subject and all 18 paths matched `commit_20261130-102000.json`. The 10:32:54 Prague wrapper receipt and local refs confirmed that revision on both `main` and `origin/main`.

Two independent read-only reviewers inspected the phase-b diff and native tests. The lead traced their findings through the shared engine and the public job entry points.

- **Ownership and deadlines.** Admission copies the settings after validating the immutable binding. Frame authorization precedes the first write and adoption of that target. Poll retains the physical outcome, raw CONFIG and read effects before checking for expiry and publishing trust. The public cases cover exclusion in both occupied states, one-time token consumption, expiry before the first write and expiry between final CONFIG and publication. The review found no defect in these paths. [Operations](../../src/Operations.cpp), [transport](../../src/RegisterTransport.cpp), [lifecycle cases](../../test/test_job_lifecycle.cpp).
- **Guard and profile replay.** Both entry points use the same phases for pending reset, compatible ID, startup wait, EEPROM guard and comparator-safe writes. CONFIG BUSY requires another guard and readback. The source pages listed in the phase-a source decisions distinguish TMP116/N EEPROM3 from OFFSET on the four other models. The interruption sweep exercises both comparator transitions on TMP117, including short destructive reads and ambiguous writes. [Apply](../../src/Apply.cpp), [configuration cases](../../test/test_configuration_jobs.cpp).
- **Confirmed coverage gap and fix.** The six-model recovery case compared callers of the same engine with matching hardware. A shared omission of a limit write could escape that comparison. `profileReplayParity` now changes polarity, both limits and any managed OFFSET in the fake before recovery. It checks each caller against literal frames and checks the repaired device words. The THERM trace restores TLOW before THIGH. The inverted ALERT trace restores THIGH first, reads unmanaged OFFSET only on supported models, and omits pointer `07` on TMP116/N. [Recovery test](../../test/test_configuration_jobs.cpp).

The MinGW Release build and phase-b CTest commands above passed on the reviewed commit and again with the revised test. The final run passed all 15 focused and all 29 registered suites (GCC 15.1.0, CMake/CTest 4.0.1). Logs are in `build/p29c/{build,focused,ctest}.log`. The offline reference check verified 14 pinned PDFs with Python 3.12.10. The promptset, changed local links and Git whitespace checks passed. Phase d owns final acceptance and the completion record.

## Phase d acceptance

**COMPLETE, 2026-12-01.** The `configuration-jobs` artifact connects INITIALIZE, CONFIGURE and RECOVER through the [public job entries](../../src/Operations.cpp) and [shared Apply phases](../../src/Apply.cpp). The [public configuration tests](../../test/test_configuration_jobs.cpp) and [slot lifecycle tests](../../test/test_job_lifecycle.cpp) verify bus-silent admission, bounded polling and retained outcomes. Literal recovery traces verify both limit orders, stable CONFIG, managed OFFSET where supported, and preservation of TMP116/N EEPROM3. [Feature coverage](../feature-coverage.md).

Acceptance used `e225892ceeaa7247113494b60c530a622aec8a0b` on `main`, with parent `f446ad3a6cb468c1b3408546ec8bb5ba0a649478`. The subject and all four paths match `commit_20261130-104204.json`. Both local refs match the 2026-11-30 10:48:18 Prague sync receipt. The 2026-12-01 00:13:18 Prague acceptance receipt (`local-checks/20261201-001212-acceptance-90228/receipt.json` in the wrapper log workspace) records clean source at that exact SHA. Phase d changes only documentation. The wrapper owns the closure commit, staged whitespace check and upstream verification.

| Acceptance command or receipt | Result |
| --- | --- |
| Wrapper `cmake -S . -B build/agent-loop/local-verification/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON`, `cmake --build build/agent-loop/local-verification/host --config Release --parallel 4`, `ctest --test-dir build/agent-loop/local-verification/host -C Release -j 4 --output-on-failure --no-tests=error` | PASS with GCC 15.1.0 and CMake/CTest 4.0.1. All 29 suites passed. Receipt logs 02–04. |
| Phase-a 15-suite CTest filter, using the wrapper host directory above and `--no-tests=error` | PASS. All 15 focused suites passed. Log in `build/p29d/focused.log`. |
| Tests-off consumer commands from phase a, run by the wrapper in `build/agent-loop/local-verification/consumer` with Python and Git discovery disabled | PASS. The consumer printed `0.1.0`. Receipt logs 05–07. |
| Standalone header compile command from phase a | PASS. Eight public headers and the internal budget header compiled independently. Log in `build/p29d/headers.log`. |
| `doxygen build/p29d/Doxyfile` with `WARN_AS_ERROR=FAIL_ON_WARNINGS` and XML enabled for public headers | PASS with Doxygen 1.13.2. The XML describes all eight public job methods. Logs in `build/p29d/{doxygen,doxygen-methods}.log`. |
| `python -B scripts/check_references.py`, `python -B scripts/check_promptset.py`, changed local links and Git whitespace checks | PASS with Python 3.12.10. All 14 pinned PDFs and the 55-stage promptset passed. Logs in `build/p29d/`. |

Stage 30 consumes `configuration-jobs` and connects LATEST, CONTINUOUS_FRESH and ONE_SHOT. The managed Windows launcher `scripts/pio.cmd` resolves to `C:\pio\penv\Scripts\pio.exe`. Full MCU links (34–36), physical fixtures (40–41) and remote CI (43) are NOT RUN for this stage. [Handoffs](../prompts/HANDOFFS.md), [verification layers](../prompts/VERIFICATION.md).
