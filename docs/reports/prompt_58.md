# Stage 58 — Shared-bus owner integration

## Phase b, passive scheduling and routes, 2026-12-14

PARTIAL. Base `8f2c0a9372aeddbd57b91c6ffa1c5cb7e4d0166c` on main
matched origin/main. The stage 57 closure matched the subject and four
documentation paths requested over `9e02d0392fd501d987cf421a489ecff4a9944951`.
The wrapper recorded commit at 00:18:23 and synchronization at 00:18:26.
No deferred changes. The wrapper owns the new commit and sync.

### Inputs and scope

Checked the [stage 56 consumer review](prompt_56.md#fieldcore-node-compatibility-review)
and [owner contract](../owner-operations.md#planned-stage-58-owner-interface)
against the following inputs.

| Artifact | Evidence used |
| --- | --- |
| `adopt-api` | [Stage 57 acceptance](prompt_57.md#clean-source-acceptance), `src/Apply.cpp` and `test/test_adoption.cpp`. A successful comparison establishes a CONFIG boundary. |
| `job-lifecycle` | `include/TMP11x/TMP11x.h`, `src/Operations.cpp` and `test/test_job_lifecycle.cpp` own the slot, service, cancellation and result lifetime. |
| `fault-closure` | `src/RegisterTransport.cpp`, `src/DeviceEvidence.cpp`, `src/Reset.cpp` and the configuration and measurement job interruption tests distinguish expiry, physical faults and retained effects. |
| `package-qualification` | `CMakeLists.txt`, `tools/check_package.py` and `examples/shared_bus/{CMakeLists.txt,Peer.cmake}` provide existing host, archive, installed consumer and optional peer paths. |
| `register-fake` | `test/support/FakeTmp11xDevice.{h,cpp}` supplies scripted outcomes, read-clear flags, conversions and per-route frame traces. |

Rechecked the electrical, mode, CONFIG and EEPROM_UL pages in the pinned
PDFs. SBOS740A pp.5,13–14,26–27,29 gives 17 ms for the upper single
conversion time. SNOSD82D pp.6,14–15,27–28,30 and SNIS236 pp.7,16–17,34–35,37
give 17.5 ms under their respective conditions. For eight conversions the
existing one-shot policy estimates 136 or 140 ms before tick rounding.
READY still requires CONFIG evidence. The TMP116 startup BUSY conflict
remains open. This change only reports existing waits.

Read-only sibling HEADs matched local tracking refs. Network Git belongs
to the wrapper. TMP1x2 `0d5b1ab0858db48cb7ce5210097498e2b95461ca`
was clean. Its `src/TMP1x2Operations.cpp` distinguishes waiting jobs but
calls the clock in `nextJobPollMs()`. Clean 24Cxx
`104dd7e3cd680a298f1118130307446060bab8ff` copies `writeCyclePending`
and `writeReadyAtMs` in `src/EEPROM24Cxx.cpp`. TMP11x uses the latter
stored-time approach with one optional tick. FieldCore-node
`10e4d6edb2e3014d5e532607ae74ed004002d5f0` had unrelated local changes
in guidelines, runtime and tests. Its unchanged
`include/TunnelMonitor/i2c/I2cOwnerTransport.h` separates write effect
and 64-bit completion. Product routing and timestamp extension stay
with the owner.

### Partial consumer-integration

- `OperationBudget::nextPollAtMs()` adds the stored outstanding wait to
  the last service tick. `src/OperationBudget.cpp` already rejects waits
  at or beyond the remaining deadline. The slot reports no tick while
  free, runnable or terminal. The CLI uses `operationActive()` without
  changing wire records. `resultPending()` tests the same slot.
- `getSettingsSnapshot()` in `src/TMP11x.cpp` copies sticky unlock,
  startup proof and pending READY. The [owner guide](../owner-operations.md#clock-and-work-by-api)
  explains how to preserve valid sample and health timestamps across wraps.
- `examples/shared_bus/Consumer.h` gives a parked TMP117's turn to a
  runnable peer. `SharedBus.h` invalidates the previous selection before
  switching. `invalidateRoute()` handles owner-reported foreign selection
  and lost continuity. A retired IDF transport makes every cached route
  invalid. A completed selector remains usable if the target grant runs
  out before dispatch.

### Focused checks on the edited tree

CMake/CTest 4.0.1, MinGW GCC 15.1.0, Python 3.12.10. Release with UBSan
trap passed 9/9. An initial `measurement_jobs_cpp` failure placed the
17 ms expectation in a trace with a valid baseline. Moved it to
`continuousEvidence` after baseline loss and verified immediate TEMP
eligibility and cancellation in `recoverAfterOutsideAccess`.

| Tests | Evidence |
| --- | --- |
| `job_lifecycle_cpp` | `passiveSnapshotAtExpiry`, `parkedSnapshot` and `passiveSettings` exercise all six models, no clock or bus during inspection, zero wake at wrap, zero-budget service, earlier expiry, consumption and rebind. |
| `configuration_jobs_cpp`, `adoption_cpp` | `startupAndGuardAcrossTurns`, `busyFinalVerification` and `guards` check a 10 ms tick, equality at expiry, startup, guard and CONFIG BUSY waits across models. `pendingAddressedReset` and `pendingReset` cover the four supported models. |
| `measurement_jobs_cpp` | `guardAndPreflight`, `sharedBusShots`, `missedOneShot` and `continuousEvidence` check renewal, trigger, retry and continuous waits on six models. |
| `shared_bus_cpp`, `idf_adapter_cpp` | `parkUntilWake`, `routeContinuity`, `failedTargetWrite`, `failedRouteOrTransfer` and `successfulRouteConsumesGrant` cover scheduling, selector budget, both target directions and retirement. |
| `cli_parser_cpp`, `cli_operations_cpp`, `cli_golden` | Passive job inspection, automatic and manual service, watch and cancellation transcripts passed. |

```powershell
New-Item -ItemType Directory -Force build/p58 | Out-Null
cmake -S . -B build/p58/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p58/configure.log
cmake --build build/p58/trap --config Release --parallel 6 --target tmp11x_job_lifecycle_test tmp11x_configuration_jobs_test tmp11x_adoption_test tmp11x_measurement_jobs_test tmp11x_shared_bus_test tmp11x_idf_adapter_test tmp11x_cli_operations_test tmp11x_cli_fixture tmp11x_cli_parser_test *> build/p58/build.log
ctest --test-dir build/p58/trap -C Release -R '^(job_lifecycle|configuration_jobs|adoption|measurement_jobs|shared_bus|idf_adapter|cli_parser|cli_operations)_cpp$|^cli_golden$' --output-on-failure --no-tests=error
```

Standalone Release consumers exited zero for direct and routed TMP117s
and for a TMP117 paired with the pinned TMP102 driver. Both paired
readings were fresh (25 °C and −1 °C). `shared_bus_peer_cpp` passed 1/1.

```powershell
cmake -S examples/shared_bus -B build/p58/single -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release *> build/p58/single-configure.log
cmake --build build/p58/single --config Release --parallel 6 *> build/p58/single-build.log
.\build\p58\single\tmp11x_shared_bus_consumer.exe
New-Item -ItemType Directory -Force build/p58/peer | Out-Null
git -c safe.directory=C:/Users/Honza/Documents/Projects/TMP1x2 -C ../TMP1x2 archive --output="$PWD/build/p58/peer.tar" 0791429f8fce1170e2082f1b011456fc461318b8
tar -xf build/p58/peer.tar -C build/p58/peer
cmake -S examples/shared_bus -B build/p58/paired -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_WITH_TMP1X2=ON -DBUILD_TESTING=ON "-DFETCHCONTENT_SOURCE_DIR_TMP1X2=$PWD/build/p58/peer" *> build/p58/paired-configure.log
cmake --build build/p58/paired --config Release --parallel 6 *> build/p58/paired-build.log
ctest --test-dir build/p58/paired -C Release --output-on-failure --no-tests=error
.\build\p58\paired\tmp11x_shared_bus_consumer.exe
```

`python -B scripts/check_references.py` verified 14 PDFs.
`python -B tools/check_register_ledger.py` and
`python -B tools/test_check_register_ledger.py` passed for six models
and 35 regressions. `python -B tools/check_doxygen.py` passed with
Doxygen 1.13.2 (105 HTML pages). The package link check passed for 45 files.
`python -B scripts/check_promptset.py` passed all 70 stages and
`git diff --check HEAD` passed for tracked edits.

```powershell
python -B -c "from tools.check_package import ROOT,inventory,check_packaged_links; files=inventory(ROOT);check_packaged_links(files);print('Links PASS',len(files))"
```

## Phase b, write refusal and first continuous check, 2026-12-14

PARTIAL. The 24 paths and subject in the prior request matched
`64732770fbe68b4ffdc8d0a5dffc434335b28007` over the stage baseline
`8f2c0a9372aeddbd57b91c6ffa1c5cb7e4d0166c`. The wrapper recorded
51/51 native tests on the edited parent tree and the commit at 00:39:02,
then main equal to origin/main at 00:39:06. No deferred changes. This
checkpoint tests edits over `64732770`. Its commit and sync are pending.

### Consumer-integration changes

- `include/TMP11x/{Status,Config,TMP11x}.h` and
  `src/RegisterTransport.cpp` reserve `I2C_NOT_STARTED` for a write
  callback that can prove the sensor transaction never began. On reads
  the code normalizes to `I2C_ERROR` and retains possible read effects.
  `src/Operations.cpp` charges a refused callback and its elapsed time,
  retains `writeRefusal` even on deadline expiry and preserves the last
  target status. `targetAttemptCount()` excludes the terminal refusal.
  Neither tracked health nor any previous write evidence changes.
- `src/Apply.cpp` installs a candidate on return from the first possible
  write, including a late return or data NACK. `DeviceEvidence::observeWrite`
  and trigger issuance already require an attempt. A first refusal keeps
  the preflight observations and previous target. A later one leaves the
  partial application dirty. Both addressed reset paths in `src/Reset.cpp`
  invalidate live state before dispatch and skip the command wait only
  when no attempt took place. Model, lock and busy gates still apply.
- The Wire and IDF example transports distinguish staging, route and
  budget refusals from faults after dispatch. A completed mux selection
  can cost one board write with zero sensor writes. The CLI and offline
  runner keep the refusal detail separate from physical status. Trials
  stop on lost write access. The pinned TMP102 peer has no matching
  status and retains its generic error mapping.
- `src/Apply.cpp` saves the successful continuous-mode write tick.
  `src/Acquisition.cpp` uses the existing upper active estimate plus
  10 ms policy in `src/Timing.cpp` (`oneShotWindowUs`), then rounds up
  and adds one tick. At AVG 8 and 1 ms resolution this gives 147 ms for
  TMP116/N and 151 ms for the other four selections. The electrical
  sources above support the active estimates. Extrapolation to continuous
  mode is scheduling policy. Only observed CONFIG DATA_READY qualifies.
  `src/DeviceEvidence.cpp` retires the entry time after a poll, observed
  READY or lost readiness history. Adoption gives only a CONFIG boundary.
  Later checks use the nominal period. One-shot trigger pacing is unchanged.

### Focused checks on the combined edits

Reused the Release UBSan trap build and both Release shared-bus builds
above with CMake/CTest 4.0.1, MinGW GCC 15.1.0 and Python 3.12.10.
The combined run passed 30/30 including all CLI and offline runner tests.
Both standalone consumers exited zero with fresh results. The pinned
peer passed `shared_bus_peer_cpp` 1/1.

```powershell
cmake --build build/p58/trap --config Release --parallel 6 --target tmp11x_value_types_test tmp11x_register_transport_test tmp11x_configuration_jobs_test tmp11x_measurement_jobs_test tmp11x_trigger_test tmp11x_reset_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_health_test tmp11x_apply_test tmp11x_shared_bus_test tmp11x_idf_adapter_test tmp11x_arduino_adapter_test tmp11x_acquisition_test tmp11x_conversion_settings_test tmp11x_adoption_test tmp11x_job_lifecycle_test tmp11x_sync_api_test tmp11x_timing_test tmp11x_averaging_blocks_test tmp11x_cli_operations_test tmp11x_cli_fixture tmp11x_cli_parser_test tmp11x_cli_trace_test *> build/p58/owner-build.log
ctest --test-dir build/p58/trap -C Release -j 3 -R '^(value_types|register_transport|configuration_jobs|measurement_jobs|trigger|reset|unverified_reset|reset_outcomes|health|apply|shared_bus|idf_adapter|arduino_adapter|acquisition|conversion_settings|adoption|job_lifecycle|sync_api|timing|averaging_blocks)_cpp$|^cli_.*|^hil_runner_.*' --output-on-failure --no-tests=error *> build/p58/owner-tests.log
cmake --build build/p58/single --config Release --parallel 6 *> build/p58/owner-single.log
.\build\p58\single\tmp11x_shared_bus_consumer.exe
cmake --build build/p58/paired --config Release --parallel 6 *> build/p58/owner-paired-build.log
ctest --test-dir build/p58/paired -C Release --output-on-failure --no-tests=error
.\build\p58\paired\tmp11x_shared_bus_consumer.exe
```

| Tests | Evidence |
| --- | --- |
| `configuration_jobs_cpp` | `refusedApplyWrite` covers first and later callbacks on six models, on time and at expiry, plus synchronous parity. `refusedReset` covers verified and unverified commands on four models. `deadlineAtFirstWrite` retains ambiguous NACK and late ACK evidence. |
| `register_transport_cpp`, `trigger_cpp`, `measurement_jobs_cpp` | `terminalStatusesAndReadPublication`, `failures` and `guardAndPreflight` check invalid read status, no issuance tick on refusal and an earlier shutdown write before trigger refusal. |
| `measurement_jobs_cpp`, `acquisition_cpp` | `firstContinuousCheck` compares mode entry, expiry, READY clear, cancellation, re-admission, verification that consumed READY and adoption on six models. `continuousPollingAcrossWrap` checks overdue service, two-ms ticks and subsequent cycle pacing. |
| `shared_bus_cpp`, `arduino_adapter_cpp`, `idf_adapter_cpp` | `refusedTargetWrite` and `failedTargetWrite` separate mux selection, route retention, insufficient target time and target NACK. Wire short staging and retirement on both transports preserve sensor counters. |
| `cli_operations_cpp`, `hil_runner_unit` | `writeRefusal` and `test_pre_start_refusal_keeps_previous_physical_status` check callback counts, numeric detail, late refusal and contradictory records. |

Two independent read-only checks examined the diff over `64732770` in
parallel. The refusal review found no blocking fault in the guard, reset,
accounting or adapter paths. The precision review identified missing
coverage when final verification itself consumes READY. Confirmed the
branch in `captureConfig`, added the six-model regression to
`firstContinuousCheck` and included it in the combined pass. Updated the
owner and engineering pacing rules. These checks supplement phase c.

Repeated the reference, ledger, ledger regression, Doxygen, package-link,
promptset and whitespace commands above. All passed with the same counts.
`python -B tools/check_version_sync.py` also exited zero. The artifact
`consumer-integration` retains its existing manifest and handoff ownership.

### Remaining work

- Phase c independently reviews the entire stage from `8f2c0a9`.
  Phase d needs the wrapper's clean Release receipt, full UBSan trap run,
  package checks and affected Arduino S2/S3 and native IDF S2/S3/P4 links
  on the reviewed source. `scripts/pio.cmd --version` reported managed
  PlatformIO 6.2.0. COMMON batches remote CI. No hardware runs.
- Stage 62 audits 56–58 after acceptance. Stages 59 and 61 consume the
  owner integration contract.

## Phase c independent review

PARTIAL, 2026-12-14. Reviewed all 48 changed paths from
`8f2c0a9372aeddbd57b91c6ffa1c5cb7e4d0166c` through
`8c6579d8fb67f72949e4bc4f6b419c6409dc7577`. The latter matched the
requested subject and all 42 paths over `64732770`. Wrapper receipt
`20261214-005733-native-26068` passed 51/51 on the edited parent tree
(`clean_source=false`). The wrapper recorded the commit at 00:59:09 and
verified main equal to origin/main at 00:59:12 Prague time. No deferred edits.

Rechecked the five input artifacts above, their CTest registrations, the
stage 56 owner contract and the same pinned electrical, mode, CONFIG and
EEPROM_UL pages. The sibling revisions and local tracking refs still
matched the phase b record. The selected FieldCore-node transport header
matched HEAD despite unrelated changes elsewhere. No sibling writes or
network Git operations.

Two fresh read-only reviews ran in parallel. One traced precision, waits,
deadlines and destructive reads. The other checked refusals through the
EEPROM guard, apply, reset, health, adapters and route selection. The lead
verified both against the diff, tests and public contracts, then checked
the CLI, offline runner and fake. Slot inspection stays passive through
wrap and expiry. A refusal costs a callback, preserves earlier effects and
cannot start a reset wait. The owner still invalidates live state before
reset dispatch. No change to those paths was needed.

### Findings and fixes

- The timing review found that `verifyConfiguration()` could capture
  READY long after apply while the next timed poll still used the older
  baseline. Reproduced in `retainedContinuousReady` in
  [measurement jobs](../../test/test_measurement_jobs.cpp).
  [DeviceEvidence](../../src/DeviceEvidence.cpp) now paces from the CONFIG
  tick that acknowledged READY during a read-only check. On all six models
  the retained event still allows guard then TEMP once. The next check
  waits 1001 ms from CONFIG for a 1 s period and a 1 ms clock. The scan's
  later limit and offset reads cannot move that tick. Apply preflight
  keeps the previous baseline, as tested by `readinessAfterPreflightFailure`.
- The refusal review identified a documentation ambiguity. Combined reads
  lack a pre-START status. Clarified the owner guide and public
  `targetAttemptCount()` contract. `failedReadRouteAccounting` in
  [shared bus](../../test/test_shared_bus.cpp) confirms one failed read
  attempt in job and health accounting, one selector write and zero
  sensor calls at the board.
- A scripted partial word or reset image could change the
  [fake](../../test/support/FakeTmp11xDevice.cpp) after a proven refusal.
  The fake now returns after forbidden-frame checks and before device
  access. `terminalStatusesAndReadPublication` checks both effects.
- The [runner](../../tools/hil_tmp11x_runner.py) and
  [trace decoder](../../tools/hil_tmp11x_trace_pages.py) accepted the
  write-only status in TEMP watch and CONFIG trace evidence. Restricted
  read outcomes and rejected refusal records carrying stray last-read
  fields or possible read-clear masks. A failed read would have ended the
  operation before the write. Covered by the watch and job unit tests
  and `trace_trial` against the compiled fixture.

### Review checks

Reused the phase b Release UBSan trap profile with CMake/CTest 4.0.1,
MinGW GCC 15.1.0 and Python 3.12.10. All 38 generated C++ flags files
included both trap options and `-O3 -DNDEBUG`. The first four suites
reproduced the issues above on `8c6579d` with the new tests
(`build/p58/review-red.log`). They passed 4/4 after correction
(`review-focused.log`). The complete rebuild on the review edits passed
51/51 in 77.09 s (`review-all-build.log`, `review-all-tests.log`).

```powershell
cmake --build build/p58/trap --config Release --parallel 6 --target tmp11x_measurement_jobs_test tmp11x_register_transport_test tmp11x_cli_fixture
ctest --test-dir build/p58/trap -C Release -j 3 -R '^(measurement_jobs_cpp|register_transport_cpp|hil_runner_unit|hil_runner_fixture)$' --output-on-failure --no-tests=error
cmake --build build/p58/trap --config Release --parallel 6
ctest --test-dir build/p58/trap -C Release -j 3 --output-on-failure --no-tests=error
```

The full run included the six-model ledger, 35 ledger regressions,
Doxygen 1.13.2 (105 HTML pages), nine package regressions and 45
byte-matched files with source, extracted and relocated consumers.
Repeated the phase b standalone build, execution and paired CTest
commands. Both executables returned fresh samples and `shared_bus_peer_cpp`
passed 1/1. All 111 extracted peer files matched the archive identifying
`0791429f`. The managed `scripts/pio.cmd --version` reported 6.2.0.
`python -B scripts/check_references.py` verified 14 PDFs.
`python -B scripts/check_promptset.py` passed 70 stages and
`git diff --check 8f2c0a9` and `git diff --check HEAD` passed.

The wrapper owns the review commit and sync. Phase d needs clean-source
acceptance on that revision, including Release, UBSan, packaging and
Arduino S2/S3 and native IDF S2/S3/P4 links. Firmware and physical tests
were NOT RUN in phase c. COMMON batches remote CI for stage 58.
