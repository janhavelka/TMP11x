# Prompt 30 — Cooperative measurement jobs

## Phase a — Requirements and baseline, 2026-12-01

**PARTIAL.** All six inputs for `measurement-jobs` are present. On a free, bound device, all three valid `startRead` requests currently return `UNSUPPORTED`. Stage 30 will connect them to the acquisition engine that already serves synchronous callers. [Stage requirements](../prompts/30_cooperative-measurement.md), [artifact sequence](../prompts/SEQUENCE.json), [owner contract and wire traces](../owner-operations.md).

The baseline is `662460d9fade779d7982e307fa86ca07ff92f926`. The stage 29 closure commit has parent `e225892ceeaa7247113494b60c530a622aec8a0b`, subject “Close cooperative configuration jobs” and exactly the four documentation paths in `commit_20261201-001211.json`. The wrapper recorded the commit at 00:19:04 and upstream equality at 00:19:14 Prague time. Local HEAD, main and origin/main matched that SHA at entry. The tracked tree was clean. The sandbox also showed the owner's untracked `.claude/settings.local.json`.

### Inputs verified at the baseline

| Producer and input | Source and existing evidence |
|---|---|
| [20](prompt_20.md#phase-d-acceptance) · `conversion-settings` | [Timing](../../src/Timing.cpp) supplies the AVG-scaled active estimate and nominal continuous period. [Apply](../../src/Apply.cpp) establishes the verified generation and consumes final CONFIG readiness. [Settings tests](../../test/test_conversion_settings.cpp) and [block tests](../../test/test_averaging_blocks.cpp) cover generation changes and interrupted averaging. |
| [21](prompt_21.md#phase-d-acceptance) · `sync-acquisition` | [Acquisition](../../src/Acquisition.cpp) implements LATEST, continuous freshness and guarded shutdown one-shot. [Acquisition tests](../../test/test_acquisition.cpp) cover guard renewal, both MOD outcomes, residual shots, lost events and the CONFIG-to-TEMP race. |
| [22](prompt_22.md#phase-d-acceptance) · `limits-alert` | [DeviceEvidence](../../src/DeviceEvidence.cpp) captures CONFIG flags, source, timestamp and possible loss. The [public alert consumer](../../src/TMP11x.cpp) drains retained events explicitly. The acquisition suite checks HIGH after a failed TEMP, and the [comparator suite](../../test/test_alert_comparator.cpp) distinguishes sticky events from therm level. |
| [28](prompt_28.md#phase-d-acceptance) · `job-lifecycle` | [Operations](../../src/Operations.cpp) owns the slot, token, bound clock, callback count, read-clear masks and last complete read. The [lifecycle suite](../../test/test_job_lifecycle.cpp) checks occupied slots and deadlines, but still expects valid public READ kinds to refuse. |
| [29](prompt_29.md#phase-d-acceptance) · `configuration-jobs` | `ApplySteps::admitJob` and `dispatchJob` use the slot's phase state and budget. [Configuration-job tests](../../test/test_configuration_jobs.cpp) exercise real starts, safe waits, cancellation, recovery and expiry after a timely callback. |
| [12](prompt_12.md) · `register-fake` | The [shared fake](../../test/support/FakeTmp11xDevice.h) can attach two addresses to one bus, trace each frame, script partial/destructive transfers and feed single conversions into an averaging block. [Transport tests](../../test/test_register_transport.cpp) check pointer bytes and physical outcomes. |

### Sources and integration decisions

Rechecked the pinned TEMP, CONFIG, 0x04 and timing pages for all six BOM selections. An averaging block publishes at completion. Shutdown aborts a partial block. OS uses AVG for active time and has no CONV standby. CONFIG and TEMP reads can acknowledge DATA_READY. Continuous TEMP byte latching across a simultaneous update and MOD readback during or after OS remain unspecified. Preserve those limits in tests and Doxygen. The TMP117 single-conversion electrical limit is specified for OS. TMP119 recommends avoiding bus activity during conversion for precision. [TMP116/N SBOS740A pp. 5, 12–14, 25–27, 29](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=14), [TMP117/M/N SNOSD82D pp. 6, 12, 14–15, 26–28, 30](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=15), [TMP119 SNIS236 pp. 7, 14, 16–17, 23, 33–35, 37](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=17), [behavior vectors](../registers/behavior-vectors.json).

TMP1x2's clean local checkout, tracking ref and GitHub main resolved to `0791429f8fce1170e2082f1b011456fc461318b8`. Its owner-driven read phases release the bus between turns and stage the sample until terminal success. TMP11x needs its own bound clock, full signed TEMP format, AVG timing, guard and DATA_READY evidence. The sibling's OS-bit completion test, EM format and fixed conversion wait do not apply. [TMP1x2 start, step and poll](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/src/TMP1x2Operations.cpp#L71-L236).

Phase b should keep the existing public signatures and reuse the phase dispatch in `src/Acquisition.{h,cpp}` with slot-owned state, following Apply. Today `Acquisition::step` drives a private budget, while `TMP11x::poll` drives the job budget. Give each invocation one budget and one dispatch counter. A parked wait returns to the owner. Each physical read supplies its pointer and address in a single combined transfer. [Public types and slot](../../include/TMP11x/TMP11x.h), [budget](../../src/OperationBudget.cpp), [transport](../../src/RegisterTransport.cpp).

The publication boundary needs a specific change. [LatestRead](../../src/LatestRead.cpp) records the TEMP effect and writes directly to the historical cache after checking callback completion. A job can still expire between that check and the final clock observation in `poll`. Stage the decoded sample in the job and let `finishJob` publish only timely success. Preserve synchronous publication. Keep the physical outcome, word, timestamp and read effects even at expiry.

### Phase-b acceptance cases

Register `measurement_jobs_cpp` in [CMake](../../CMakeLists.txt), drive the public entry points across the six selections and replace the obsolete READ-refusal assertions in the lifecycle suite. Use the existing synchronous tests as regression coverage.

| Case | Expected observations |
|---|---|
| LATEST after an ambiguous settings write | Seed a historical sample, then leave an initialized desired-shutdown target dirty by failing a real settings write. One timely TEMP callback yields dirty trust, observation time, current generation and `freshConversion=false`. At exact callback expiry, and separately at expiry between callback and publication, retain raw TEMP in `lastRead`, physical OK and read effects. Both timeouts preserve the previous cache and have no result sample. Repeat ordinary LATEST in both modes. |
| Continuous baseline and loss | Require clean verified continuous settings, startup proof and a fresh 0x04 guard. Final apply CONFIG or the first observation without a baseline consumes any stale READY. Use subsequent evidence for that generation once. Pace CONFIG from baseline/previous observation at the nominal period. Exercise equal values, missed READY, changed limits/settings/offset and a short CONFIG or TEMP that consumed flags. Assert no reused evidence or relabelled sample. |
| Two sensors sharing a bus | Interleave B's LATEST on another address between A's budget-one polls. With A in desired SD `0620`, expect `R04=0000 R01=2620 W01=0620 R01=0620 W01=0E20`, a zero-transfer wait, then `R01=AE20 R00=0C80`. Check seven A callbacks, one trigger, 25 °C and retained HIGH. Repeat with ready MOD=01 (`A620`) and two successive equal-valued shots. Test a new full averaged block after SD aborts a partial one. |
| Guards, drift and ownership | Refuse desired continuous for OS before admission. Missing startup, latched EUN, initial `C000`, BUSY through deadline and BUSY-to-safe transitions must preserve the correct token/slot state and avoid premature writes or fresh results. Renew the guard on CONFIG BUSY. Preflight `0640` or unowned `0E20` gives dirty with zero writes. Post-trigger `AE40` retains HIGH and stops before TEMP. |
| Cancellation, timeout and alerts | Cancel after trigger and expire on physical trigger success. Check MOD=01/11 under acknowledged-trigger provenance and residual activity on the next request. Desired SD persists. A new shot must establish SD and baseline again. Successful explicit SD or invalidation ends the exception. An ambiguous SD or trigger leaves trust dirty. Cancel and timeout add zero writes. Late CONFIG and a failed subsequent TEMP must retain sticky alert evidence. Taking result and taking events in either order delivers the event once. |
| Public lifecycle, timing and work | Exercise ACTIVE and RESULT_PENDING rebind, end, unbind, invalidate, competing starts and live diagnostics. Check passive snapshot, wrong/stale token and exactly-once take. With known outside access or reset, cancel/take, invalidate and recover before managed freshness. No clock or invalid interval rejects bus-silently with unchanged token. Exercise wrap, frozen clock, conflicting caller time, budgets 0/1/255, one callback per dispatch, at most 32 dispatches per turn and 256 per job. Check timeout grants. Pace the first OS poll from trigger completion at the AVG-scaled estimate, subsequent ready-clear polls at 5 ms, and BUSY guard reads at 1 ms, with the budget's clock-resolution rounding. GPIO and elapsed time alone cannot establish completion. |

Update public READ Doxygen, README, changelog, owner/testing guides and affected feature coverage with the implementation. Preserve the F08 continuous coherence gate and distinguish timestamped host observations from conversion times. Stages 31/32 extend fault and variant tests, 51 audits them, 34/35 and 37/38 consume the jobs for adapter and CLI work. [Handoffs](../prompts/HANDOFFS.md), [coverage owners](../prompts/FULL_COVERAGE.md).

### Verification

Phase a verified the commit and producer sources, the 14 pinned PDF sizes and hashes (`python -B scripts/check_references.py`), promptset structure (`python -B scripts/check_promptset.py`), local report links and whitespace. The wrapper's previous acceptance receipt, `local-checks/20261201-001212-acceptance-90228/receipt.json`, records 29 passing suites and the tests-off consumer at the stage 29 parent. This run made no runtime changes. Stage 30 implementation and native acceptance remain open.

Use the wrapper's MinGW Makefiles Release build with tests enabled. Its repeatable commands and the additional focused filter are below. The proposed registration gives 16 focused and 30 total suites. Check the focused count explicitly because CTest can succeed with a partial regex match. Use the wrapper receipt for the unfiltered suite and tests-off consumer (expected version `0.1.0`).

```powershell
$hostBuild = 'build/agent-loop/local-verification/host'
cmake -S . -B $hostBuild -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build $hostBuild --config Release --parallel 4
ctest --test-dir $hostBuild -C Release -R '^(measurement_jobs|acquisition|latest|averaging_blocks|timing|conversion_settings|job_lifecycle|configuration_jobs|binding|trust|diagnostics|limits|alert_comparator|register_transport|health|sync_api)_cpp$' --no-tests=error --output-on-failure
ctest --test-dir $hostBuild -C Release -j 4 --no-tests=error --output-on-failure
```

In phase c, review the actual diff against the wire traces and publication boundary. In phase d, verify the wrapper receipt for the final source revision, compile each public header in isolation and check Doxygen with warnings as errors. Repeat the focused filter, reference, promptset, local link and whitespace checks, then reconcile coverage, progress and the report index. The managed Windows launcher resolves to `C:\pio\penv\Scripts\pio.exe`. Full MCU links belong to 34–36, physical fixture evidence to 40–41 and the first remote CI checkpoint to 43. [Verification policy](../prompts/VERIFICATION.md).

## Phase b implementation

The implementation starts from `a597b9ff66d8db8f343c967fb123d81fe9cd99a4`. Its subject, two paths and parent match the phase-a commit request. Both local refs match the wrapper's 00:33:03 Prague sync receipt on December 1.

All three public READ kinds now drive the [shared acquisition phases](../../src/Acquisition.cpp) using the [slot's deadline and dispatch limits](../../src/Operations.cpp). Each poll can release the bus between register accesses. LATEST uses one TEMP callback even on an initialized dirty shutdown target. The fresh paths establish their own EEPROM guard and retain generation, pacing and trigger evidence across turns. If cancellation or expiry interrupts a job between claiming READY and reading TEMP, the next request must observe another eligible event. The abandoned result still reports its CONFIG flags.

The [TEMP reader](../../src/LatestRead.cpp) records physical read effects immediately. A cooperative read stages the sample until poll's final clock observation. Expiry at callback completion or just before publication leaves the previous cache intact. The timed-out result retains the physical success, complete word, trust, timestamp and read-clear mask. [Public API](../../include/TMP11x/TMP11x.h), [owner guide](../owner-operations.md).

| Public tests | Observations on the phase-b tree |
|---|---|
| `dirtyLatestDeadlines`, `sharedBusShots`, `continuousEvidence` | On all six model selections, the dirty LATEST tests retained the historic sample across both expiry boundaries, including wrap. Interleaved sensors at 0x48 and 0x49 returned their own words. Consecutive one-shots each took seven callbacks and delivered the same 25 °C with both compatible MOD readbacks. Continuous acquisition suppressed stale READY and preserved sample provenance across limit and supported offset changes. |
| `interruptedTrigger`, `guardAndPreflight`, `busyWorkLimit` | Cancellation and physical trigger success at expiry retained owned MOD provenance. The next guarded SD aborted the old partial block. Unowned OS or stable-field drift stopped before writes. EUN, persistent BUSY, a renewed guard and an ambiguous SD write gave distinct outcomes. The paced BUSY case stopped at 256 callback dispatches. |
| `missedOneShot`, `lateOrFailedObservation` | An outside CONFIG reader consumed the only READY, so the shot expired. A late CONFIG and a short TEMP preserved sticky HIGH for one explicit take. Drift after the trigger retained flags and stopped before TEMP. |
| `occupiedInstanceRejectsLiveCalls`, `passiveSnapshotAtExpiry`, `abandonedReadiness` | Real public READ jobs enforced both occupied states, passive inspection and bus-silent cancellation/expiry. A new job could not reuse READY from a cancelled or timed-out predecessor. |

[Measurement tests](../../test/test_measurement_jobs.cpp), [lifecycle tests](../../test/test_job_lifecycle.cpp), [CTest registration](../../CMakeLists.txt).

**Focused verification passed** on the working tree above. MinGW GCC 15.1.0 and CMake/CTest 4.0.1 used the existing `build/host` Release configuration. The commands below rebuild only the targets in the phase-a filter. The dedicated measurement suite was also compiled and run directly against the core with GCC warnings as errors.

```powershell
$cases = 'measurement_jobs','acquisition','latest','averaging_blocks','timing','conversion_settings','job_lifecycle','configuration_jobs','binding','trust','diagnostics','limits','alert_comparator','register_transport','health','sync_api'
$targets = $cases | ForEach-Object { "tmp11x_${_}_test" }
$filter = '^(' + ($cases -join '|') + ')_cpp$'
cmake -S . -B build/host -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/host --config Release --parallel 4 --target $targets
ctest --test-dir build/host -C Release -R $filter --output-on-failure --no-tests=error
```

All 16 focused suites passed. Logs are in `build/p30b/{configure-focused,build-focused,focused}.log`. Nine installed headers compiled independently with `g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -fsyntax-only -x c++ -`. Doxygen 1.13.2 passed with warnings as errors. Its XML describes all three selectors and expiry for `startRead`. Python 3.12.10 verified the 14 pinned PDFs, the register ledger and its 31 regressions. Promptset, changed link and whitespace checks passed. The wrapper owns the full native build/test and final consumer receipt. Independent phase-c review and phase-d acceptance remain open. MCU links, fixtures and remote CI retain their phase-a owners.

## Phase c review

Reviewed `f4dff4aeebc51f39a2e0accde8ed6be8d04f9061` against its phase-a parent `a597b9ff66d8db8f343c967fb123d81fe9cd99a4`. Its subject and all 16 paths match `commit_20261201-003305.json`. The wrapper recorded the commit at 00:46:17 Prague time on December 1 and upstream equality at 00:46:22. Both local refs matched. The pre-commit receipt `local-checks/20261201-004544-native-69188/receipt.json` records 30 passing suites on the edited phase-b source, with the phase-a commit still at HEAD.

Two independent read-only reviews ran in parallel. The lead checked both against the public entries, shared acquisition and evidence code, registered tests, and phase-a wire traces.

| Review area | Finding and verification |
|---|---|
| Guard, trigger ownership and destructive reads | The guarded trace issues one SD write, consumes the CONFIG baseline and issues one OS write. Physical OS success at expiry retains ownership for MOD=01/11. Later stable-field drift stops before TEMP, and explicit SD ends the exception. The new `ambiguousTrigger` case makes the fake accept OS while the adapter reports a data NACK. The job retains the failed write, desired shutdown and dirty trust. The next shot refuses without I²C. |
| READY reuse across entry points | A blocking continuous read could acknowledge READY and expire before TEMP. Its successor could then pass the guard and publish TEMP using the abandoned event. `blockingTimeoutBeforeJob` failed on the phase-b implementation. Both entry points now discard a claimed event on terminal failure in the TEMP phase. The test expires the blocking read at dispatch and separately at the pre-transfer clock check. The next job reads guard and clear CONFIG, times out and preserves the historical sample. HIGH remains available for one explicit take. |
| Timing, publication and lifecycle | Poll stages TEMP until its final clock check. The dirty LATEST tests preserve the cached sample and physical read evidence at both expiry boundaries. `recoverAfterOutsideAccess` adds a same-address observer between READY and TEMP, then exercises cancel, take, invalidation, refused admission and recovery. The new generation sees clear READY first. A later completed block with the same temperature supplies the first publishable sample. |
| Public sample contract | The READ documentation now explains that READY belongs to a completed averaging block. TI leaves continuous TEMP byte latching during a concurrent update unspecified. The host fixtures exercise separate callbacks and completed words. Physical coherence remains open under F08. |

[Acquisition](../../src/Acquisition.cpp), [operation result publication](../../src/Operations.cpp), [shared evidence](../../src/DeviceEvidence.cpp), [public API](../../include/TMP11x/TMP11x.h), [measurement regressions](../../test/test_measurement_jobs.cpp), [lifecycle tests](../../test/test_job_lifecycle.cpp).

The guard and timing review used the pinned TMP116, TMP117 and TMP119 CONFIG, EEPROM and mode pages cited in phase a. The clean local TMP1x2 checkout and tracking ref still matched `0791429f8fce1170e2082f1b011456fc461318b8`. Its staged publication and owner turns apply here. TMP11x uses the selected model's timing and DATA_READY evidence.

On the revised working tree, the phase-b targeted build and CTest filter passed all 16 suites in `build/host` with GCC 15.1.0 and CMake/CTest 4.0.1. Logs are in `build/p30c/build-focused.log` and `build/p30c/focused.log`. All nine headers passed the phase-b standalone compile command. Doxygen 1.13.2 passed with warnings as errors and its XML includes the new `startRead` qualifications. The offline references (14 PDFs), register ledger and 31 ledger regressions passed with Python 3.12.10. Promptset, changed local links and Git whitespace checks passed. Phase d owns the exact-revision acceptance receipt, tests-off consumer and closure. MCU links, fixtures and remote CI retain their phase-a owners.

## Phase d acceptance

**COMPLETE, 2026-12-01.** The `measurement-jobs` artifact connects LATEST, CONTINUOUS_FRESH and ONE_SHOT through the [public job entries](../../src/Operations.cpp) and [shared acquisition phases](../../src/Acquisition.cpp). The [public measurement suite](../../test/test_measurement_jobs.cpp) and [slot lifecycle suite](../../test/test_job_lifecycle.cpp) verify the six model selections, guarded shutdown and one-shot, bounded interleaving, current-generation readiness and retention of physical evidence on failure. [Feature coverage](../feature-coverage.md).

Acceptance used `1ac7f36a10ff4c030732cdd99a57eac59b312b47` on `main`. Its parent `f4dff4aeebc51f39a2e0accde8ed6be8d04f9061`, subject and all nine paths match `commit_20261201-005703.json`. Both local refs match the 01:08:45 Prague sync record. The pre-commit receipt `local-checks/20261201-010827-native-67048/receipt.json` records 30 passing suites on the edited tree at the parent. The 01:12:07 clean-source receipt `local-checks/20261201-011203-acceptance-90212/receipt.json` verifies the resulting SHA. Phase d changes only documentation. The wrapper owns the closure commit, staged diff check and upstream verification.

| Acceptance check | Result |
| --- | --- |
| Wrapper MinGW Makefiles Release host configure, build and unfiltered CTest using the phase-a directory and commands | PASS. All 30 suites with GCC 15.1.0 and CMake/CTest 4.0.1. Receipt logs 02–04. |
| Phase-a 16-suite filter on the wrapper host build | PASS. All 16 suites. Log in `build/p30d/focused.log`. |
| `cmake -S examples/native_consumer -B build/p30d/consumer -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=OFF -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE -DCMAKE_DISABLE_FIND_PACKAGE_Git=TRUE`, `cmake --build build/p30d/consumer --config Release --parallel 4`, `build/p30d/consumer/tmp11x_native_consumer.exe` | PASS. The clean-source receipt contains only native checks. The separate consumer run printed `0.1.0`. Logs in `build/p30d/consumer-*.log`. |
| Phase-b standalone C++17 header compile command | PASS. Eight public headers and the installed budget header. Log in `build/p30d/headers.log`. |
| `doxygen build/p30d/Doxyfile` with `WARN_AS_ERROR=FAIL_ON_WARNINGS` and XML enabled for public headers | PASS with Doxygen 1.13.2. The XML documents all three selectors, expiry and the continuous TEMP byte-latching qualification. Logs in `build/p30d/{doxygen,doxygen-methods}.log`. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B scripts/check_promptset.py`, changed local links and Git whitespace | PASS with Python 3.12.10. Verified 14 pinned PDFs, the ledger and 31 regressions, and the 55-stage promptset. Logs in `build/p30d/`. |

Stage 31 consumes the measurement jobs for fault and recovery coverage. The managed Windows launcher resolves to `C:\pio\penv\Scripts\pio.exe`. Full MCU links (34–36), physical fixtures (40–41) and remote CI (43) were not run for this stage. F08 retains the open continuous TEMP byte-coherence gate. [Handoffs](../prompts/HANDOFFS.md), [verification layers](../prompts/VERIFICATION.md).
