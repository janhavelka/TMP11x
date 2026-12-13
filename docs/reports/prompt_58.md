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

### Remaining work

- `writeFrame` still calls `ApplySteps::commitTarget` before dispatch.
  `callbackResult` charges tracked failures, `recordWrite` sets
  `writePossible`, `observeWrite` marks attempted errors ambiguous and
  `Reset::issueCommand` retains a wait. Stage 58 must distinguish proven
  pre-START refusal from a possible write, including earlier writes and
  expiry, while preserving reset invalidation.
- `src/Acquisition.cpp` still schedules continuous checks by nominal period.
  Record known entry separately from adoption and later poll boundaries.
  Exercise short first checks, cycle pacing and observed READY.
- Independent review and acceptance remain open. Obtain the wrapper's
  clean Release receipt, full UBSan trap run, package checks and affected
  Arduino S2/S3 and native IDF S2/S3/P4 links on the reviewed source.
  `scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.
  COMMON batches remote CI. No hardware runs. Stage 62 audits 56–58.
