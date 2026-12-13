# Stage 57 — Verify-only adoption

## Phase b, synchronous adoption, 2026-12-13

PARTIAL. Base `3ab09fbe89b9a1bf90ea9bc8d73b982148179747` on main matched
origin/main and the wrapper's 01:06:09 receipt. The four stage 56 closure
paths matched the request against `f56c85a`. No deferred changes were present.
The wrapper owns verification and synchronization of this checkpoint.

### Inputs

The [full-feature-contract](prompt_56.md) and [admission rules](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
govern comparison. Rechecked the pinned register maps, CONFIG and EEPROM_UL
tables in SBOS740A pp.24–29, SNOSD82D pp.25–31 and SNIS236 pp.32–38.
Keep the startup wait because the TMP116 p.17 BUSY description conflicts
with pp.26 and 29. A clear BUSY bit alone cannot prove startup.

At the base, `config-trust` uses `src/DeviceEvidence.cpp` and
`src/Configuration.cpp`. The `sync-api` lives in `include/TMP11x/TMP11x.h`
and `src/TMP11x.cpp`. Checked `device-reset` in `src/Reset.cpp`, managed
shot boundaries in `src/Acquisition.cpp`, and `configuration-jobs` in
`src/Operations.cpp` and `src/Apply.cpp`. The `variant-fixtures` and
`register-fake` in `test/support/FakeTmp11xDevice.{h,cpp}` supply literal
words, flag consumption and scripted transfer outcomes.

Read-only sibling checks found clean TMP1x2 at `0d5b1ab0858db48cb7ce5210097498e2b95461ca`
and FieldCore-node at `2592659c4be4bd76f5192d8d69cfb53843ff8456` on
`sleep-promptset`, changed since stage 56. Retained TMP1x2's explicit
replay convention and the separation of physical outcome and completion
time in FieldCore-node's `I2cOwnerTransport.h`. Routing and scheduling stay
with the application.

### Partial adopt-api

`adopt(candidate)` and `adopt(candidate, evidence, reload)` reuse the
Apply reset wait, ID, startup proof, guard, budget and verified generation.
The read-only phases record CONFIG effects before comparing, renew the guard
on BUSY and stop at the first mismatch. They compare THIGH before TLOW and
read OFFSET only on capable models. An unmanaged word establishes calibration.
The adoption CONFIG tick becomes the baseline only on timely success.
`AdoptionEvidence` distinguishes live match from the conditional claim
about compared defaults. F21 records this slice. F06 trigger work stays open.

### Focused checks on the working tree

MinGW GCC 15.1.0, PowerShell, exit 0. The test registered as `adoption_cpp`
exercised six selections with literal zero-write traces, each failed read,
late final reads, MOD aliases, historical flags, guard renewal, admission
refusals, crossed limits and prior-generation preservation.

```powershell
New-Item -ItemType Directory -Force build/p57 | Out-Null
$sources = (Get-ChildItem src -Filter *.cpp).FullName
g++ -std=c++17 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fsanitize-undefined-trap-on-error -Iinclude test/test_adoption.cpp test/support/FakeTmp11xDevice.cpp $sources -o build/p57/adoption.exe
.\build\p57\adoption.exe
```

Python 3.12.10 passed `python -B scripts/check_references.py` (14 PDFs),
`python -B tools/check_register_ledger.py` (six models) and
`python -B tools/test_check_register_ledger.py` (35 tests).
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.

## Phase b, cooperative adoption, 2026-12-13

PARTIAL. The 18 synchronous adoption paths and subject matched the change
from `3ab09fb` to `b7f0bd2ea7391c3e2943c7e050946f9076a4df51`.
The wrapper passed 49 native tests on the edited tree over `3ab09fb`,
committed at 01:19:47 and verified main equal to origin/main at 01:19:50.
This second slice uses `b7f0bd2` as its base with the same silicon inputs.

`startAdopt(candidate, nowMs, timeoutMs, token)` also accepts explicit
`ReloadEvidence` after the candidate. The owner slot copies both inputs.
`src/Apply.cpp` uses the same reset wait, guard, comparison and terminal
commit as synchronous adoption. `src/Operations.cpp` publishes
`OperationResult::adoption` even for a cancelled scan. A last word received
at expiry retains its physical status without publishing the candidate.
The common CLI formatter recognizes ADOPT. Stage 61 owns the synchronous
adoption command and job start, result and help routes.

The following focused commands passed on this working tree with MinGW
GCC 15.1.0 and UBSan trap. The CLI check compiled one translation unit.

```powershell
$sources = (Get-ChildItem src -Filter *.cpp).FullName
$flags = '-std=c++17','-O2','-DNDEBUG','-Wall','-Wextra','-Wpedantic','-Werror','-fsanitize=undefined','-fsanitize-undefined-trap-on-error','-Iinclude','-Isrc'
foreach ($suite in 'adoption','job_lifecycle','configuration_jobs') {
  g++ @flags "test/test_$suite.cpp" test/support/FakeTmp11xDevice.cpp $sources -o "build/p57/$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  & ".\build\p57\$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  Write-Output "PASS $suite"
}
g++ @flags -c examples/common/CliObservations.cpp -o build/p57/CliObservations.o
```

`adoption_cpp` exercised six-model literal traces, copied settings, BUSY
renewal, failure at each read, cancellation and zero-budget expiry before
each read, and late callback versus late publication. The first reset-wait
test failed because its auto-advancing clock reached the third tick inside
one poll. The revised test holds the clock at tick two and advances to
tick three explicitly on all four reset-capable models. All three suites
passed again. `job_lifecycle_cpp` covers slot ownership and rejected
admissions. `configuration_jobs_cpp` checks the existing replay routes.

Python 3.12.10 passed `python -B scripts/check_references.py`,
`python -B tools/check_register_ledger.py` and
`python -B tools/test_check_register_ledger.py` (35 tests).
The managed PlatformIO wrapper still reports 6.2.0.

## Phase b, trigger-only one-shot, 2026-12-13

PARTIAL. The 19 cooperative adoption paths and subject matched the change
from `b7f0bd2` to `6f81e0d7f7f8e6710af61cf8c23216ebb829395a`.
The wrapper passed 49 native tests on the edited tree over `b7f0bd2`,
committed at 01:28:01 and verified main equal to origin/main at 01:28:04.
This slice uses `6f81e0d` as its base.

Rechecked one-shot, ALERT routing and CONFIG effects in SBOS740A
pp.14–16,26, SNOSD82D pp.15–17,27–28 and SNIS236 pp.17–19,34–35.
MOD readback and retrigger behavior during an active shot remain uncertain.
The three MOD ledger entries now describe the implemented issuance route.

`triggerOneShot(TriggerResult&)` in `src/Acquisition.cpp` uses the verified
shutdown profile, reads EEPROM_UL once and writes MOD=11 once on a safe
guard. The result records physical acknowledgement, completion tick and
generation. The operation has no TEMP transfer or sample publication.
`src/DeviceEvidence.cpp` distinguishes owned MOD readback from permission
to attribute READY. A clear shutdown boundary plus a later matching READY
observation permits `ConfigurationObservation::triggerReady` once. The owner
must exclude any outstanding shot at adoption. A managed acquisition still
writes shutdown and establishes its own CONFIG baseline.

`trigger_cpp` in `test/test_trigger.cpp` checks all six selections, including
literal guard and trigger frames, prelatched READY, late prior completion,
consecutive triggers, shared pin and route/polarity mismatches, destructive
reads, deadline and ambiguous writes, job and lifecycle interlocks, and
transitions between managed and trigger-only operation. Stage 61 owns
the trigger command, issuance fields and CONFIG attribution in the CLI.

### Focused checks on the trigger changes

MinGW GCC 15.1.0, PowerShell in the existing `build/p57` profile. All 14
executables passed under UBSan trap. The second group reused the objects.

```powershell
$flags = '-std=c++17','-O2','-DNDEBUG','-Wall','-Wextra','-Wpedantic','-Werror','-fsanitize=undefined','-fsanitize-undefined-trap-on-error','-Iinclude','-Isrc'
$objects = foreach ($source in (Get-ChildItem src -Filter *.cpp) + (Get-Item test/support/FakeTmp11xDevice.cpp)) {
  $obj = "build/p57/$($source.BaseName).o"
  g++ @flags -c $source.FullName -o $obj
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  $obj
}
foreach ($suite in 'trigger','acquisition','measurement_jobs','job_lifecycle','adoption','reset','configuration_jobs') {
  g++ @flags "test/test_$suite.cpp" $objects -o "build/p57/$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  & ".\build\p57\$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  Write-Output "PASS $suite"
}
foreach ($suite in 'latest','apply','configuration','diagnostics','trust','conversion_settings','averaging_blocks') {
  g++ @flags "test/test_$suite.cpp" $objects -o "build/p57/$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  & ".\build\p57\$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  Write-Output "PASS $suite"
}
```

Python 3.12.10 passed `python -B scripts/check_references.py` (14 PDFs),
`python -B tools/check_register_ledger.py` (six models) and
`python -B tools/test_check_register_ledger.py` (35 tests).
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.
The next checkpoint covers reset before initialization.

## Phase b, unverified addressed reset, 2026-12-13

The trigger checkpoint matched all 21 requested paths and the commit
subject. The wrapper passed 50/50 native tests on the edited tree over
`6f81e0d` (receipt `20261213-013604-native-12892`). The 01:37:43 commit
and 01:37:46 synchronization receipts confirmed the base for this slice,
`b67832dd3adff61739a78a2b7b0425a47bf6c207`.

Rechecked the [stage 56 decision](prompt_56.md), SBOS740A pp.26–27,
SNOSD82D pp.27–28,30 and SNIS236 pp.34–35,37 against the reset, apply,
transport and flag paths. `resetUnverified()` accepts a free, bound,
uninitialized instance with UNKNOWN trust. DIRTY requires recovery.
Verified callers retain `reset()` and its post-command readback. The new
operation ends at command return. ACK establishes issuance only. A possible
write leaves a rounded 2 ms wait and UNKNOWN trust. Stage 61 owns the CLI.

The registered [unverified_reset_cpp](../../test/test_unverified_reset.cpp)
suite checks zero I2C on TMP116/N and literal frames on TMP117/M/N and
TMP119. At address `49`, the trace `R0F=3117 R04=0000 R01=EDAD W01=05AE`
uses live CONFIG. BUSY instead requires a renewed guard and CONFIG. The
tests cover active and retained slots, incompatible ID, startup, sticky
EUN, consumed alerts, failed and late callbacks, ambiguous reset effects
and the retained wait through recovery and rebind.

### Focused checks on the reset changes

MinGW GCC 15.1.0 in PowerShell, `build/p57`. All eight executables passed
under UBSan trap with warnings treated as errors.

```powershell
$flags = '-std=c++17','-O2','-DNDEBUG','-Wall','-Wextra','-Wpedantic','-Werror','-fsanitize=undefined','-fsanitize-undefined-trap-on-error','-Iinclude','-Isrc'
$objects = foreach ($source in (Get-ChildItem src -Filter *.cpp) + (Get-Item test/support/FakeTmp11xDevice.cpp)) {
  $obj = "build/p57/$($source.BaseName).o"
  g++ @flags -c $source.FullName -o $obj
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  $obj
}
foreach ($suite in 'unverified_reset','reset','reset_outcomes','adoption','trigger','job_lifecycle','configuration_jobs','apply') {
  g++ @flags "test/test_$suite.cpp" $objects -o "build/p57/$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  & ".\build\p57\$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  Write-Output "PASS $suite"
}
```

`python -B scripts/check_references.py` verified 14 PDFs.
`python -B tools/check_register_ledger.py` passed all six models,
`python -B tools/test_check_register_ledger.py` passed 35 tests and
`python -B scripts/check_promptset.py` passed 70 stages.
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.
Mode-change limit ordering, ordinary-route denials, full Release and
UBSan trap suites on the final revision, review and acceptance remain
open. COMMON batches CI. No hardware run or fixture claim.

## Phase b, crossed limits, 2026-12-13

The prior reset commit matched the requested subject and 19 paths from
`b67832d`. Receipt `20261213-014459-native-21040` passed 51 native tests on
the edited tree over that base. The wrapper committed at 01:46:30 and
confirmed main equal to origin/main at 01:46:33. This slice starts at
`bbbfa19103adba24d4e8fe082b03ae587795f25b`.

Rechecked SBOS740A pp.15–16,26,28, SNOSD82D pp.16–17,27–29 and SNIS236
pp.18–19,34–36. TI describes hysteresis and separate writable limit words.
The [stage 56 decision](prompt_56.md) keeps TLOW ≤ THIGH mandatory for
therm as library policy. No runtime change was needed. Both admission
paths use `validateSettings` in `src/Configuration.cpp`. The shared
`src/Apply.cpp` verifies alert mode in shutdown before crossing limits
and reads both target words back before enabling therm.

- `adoption_cpp` exercises both APIs on all six models. With THIGH
  `FF00` and TLOW `0180`, a matching alert candidate succeeds. An ordered
  therm candidate against the same pair in therm mode stops at TLOW
  without writes or a new generation. An inverted therm candidate fails
  before I²C.
- `configuration_jobs_cpp` checks mode changes after adoption. An ignored
  TLOW write stops at `W03=FF00 R03` even when the intermediate pair is
  ordered. Recovery from crossed therm limits verifies `W01=05CC R01`
  and both limits before enabling therm. An ignored switch to alert stops
  at `W01=0620 R01` before either limit write. A synchronous mode change
  encountering unexpected THIGH drift preserves the old target.

### Focused checks on crossed limits

MinGW GCC 15.1.0, PowerShell, working tree over `bbbfa19`. Rebuilt the
objects in `build/p57` with the exact `$flags` and `$objects` commands in
[the reset checks](#focused-checks-on-the-reset-changes). All six passed
under UBSan trap.

```powershell
foreach ($suite in 'adoption','configuration_jobs','limits','apply','configuration','alert_comparator') {
  g++ @flags "test/test_$suite.cpp" $objects -o "build/p57/$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  & ".\build\p57\$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  Write-Output "PASS $suite"
}
```

Python 3.12.10 passed `python -B scripts/check_references.py` (14 PDFs),
`python -B tools/check_register_ledger.py` (six models),
`python -B tools/test_check_register_ledger.py` (35 tests) and
`python -B scripts/check_promptset.py` (70 stages).
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.
Ordinary-route denial traces, full Release and UBSan trap suites,
independent review and acceptance remain open. No fixture work.

## Phase b, forbidden frames on ordinary routes, 2026-12-13

The crossed-limit commit matched the requested subject and 12 paths from
`bbbfa19`. Receipt `20261213-020129-native-65424` passed 51 native tests on
the edited tree over that base. The wrapper committed at 02:02:42 and
confirmed main equal to origin/main at 02:02:45. This slice starts at
`d3380bd05d32d145f5be83f4cada2f7941f3e997`.

Rechecked the register maps, unlock bit, EEPROM data words, general call
and SMBus alert response against SBOS740A pp.17,21,23–24,29–30,
SNOSD82D pp.18,22,24–25,30–31 and SNIS236 pp.20,24,26,32,37–38.
The [ordinary-route exclusions](../eeprom-and-reset-policy.md#transcript-vectors-for-implementation)
remain in force. No runtime or fixture policy changed.

Extended the registered [register_transport_cpp](../../test/test_register_transport.cpp)
suite on all six models. `publicRoutesPreserveEeprom` compares exact frames
at address `0x4B` and checks that words `04` through `08` retain their
seeded values, including unmanaged calibration. Initialization and recovery
use the same guarded sequence. The snapshot reads ID, lock and every
mapped shadow. Both adoption paths read `0F 04 01 02 03` and only the four
OFFSET-capable models append `07`. Job admission and take have empty traces.
Unverified reset issues `R0F R04 R01 W01=0222` or refuses with no callbacks
on TMP116/N. Trigger-only issuance produces `R04 W01=0E20`.

`forbiddenFixtureTransfers` requires the fake bus to reject each injected
attempt and record it once. Substituting that frame after the real trigger
guard must also fail the two-frame comparison. Controls include unlock
and relock at `04`, writes of zero and `0E20` to each mapped shadow,
`W(00, 06)` and a pointerless one-byte read at `0C`. The `0E20` cases
change only the pointer. Pointer `07` is EEPROM3 only on TMP116/N.
The existing exhaustive payload sweep still checks transport refusal
before the callback.

### Focused checks on ordinary routes

MinGW GCC 15.1.0, PowerShell, working tree over `d3380bd`. Rebuilt
`build/p57` objects with the `$flags` and `$objects` commands in
[the reset checks](#focused-checks-on-the-reset-changes). All six suites
passed under UBSan trap.

```powershell
g++ @flags test/test_command_table.cpp test/test_register_transport.cpp $objects -o build/p57/register_transport.exe
if ($LASTEXITCODE) {exit $LASTEXITCODE}
.\build\p57\register_transport.exe
if ($LASTEXITCODE) {exit $LASTEXITCODE}
Write-Output 'PASS register_transport'
foreach ($suite in 'adoption','trigger','unverified_reset','eeprom','configuration_jobs') {
  g++ @flags "test/test_$suite.cpp" $objects -o "build/p57/$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  & ".\build\p57\$suite.exe"
  if ($LASTEXITCODE) {exit $LASTEXITCODE}
  Write-Output "PASS $suite"
}
```

Python 3.12.10 passed `python -B scripts/check_references.py` (14 PDFs),
`python -B tools/check_register_ledger.py` (six models),
`python -B tools/test_check_register_ledger.py` (35 tests) and
`python -B scripts/check_promptset.py` (70 stages). Managed PlatformIO
reported 6.2.0 via `scripts/pio.cmd --version`. No physical transfers.
Final documentation, full UBSan trap and wrapper Release evidence,
independent review and acceptance remain open.

## Phase b, documentation and full host checks, 2026-12-13

The forbidden-frame commit matched the requested six paths and subject.
The wrapper's Release receipt `20261213-020723-native-40680` passed 51/51
tests on the edited tree over `d3380bd` (`clean_source=false`). It committed
at 02:08:26 and confirmed main equal to origin/main at 02:08:30. This
documentation checkpoint starts at `f9e511bb93849441ecbe147c80cb71f083f3dccb`.
The receipt predates these documentation and public header comment edits.

Checked the stage diff from `3ab09fbe89b9a1bf90ea9bc8d73b982148179747`
against the [operation contracts](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract).
Corrected the failure-output rules for adoption and trigger evidence, the
binding and initialization comments, the generation comparison after
adoption, and the synchronous clock budgets. The README and troubleshooting
guide distinguish a live match, trigger acknowledgement and attributable
READY. No executable behavior changed in this slice.

The [architecture map](../architecture.md#register-to-interface-map) and
[coverage rows](../feature-coverage.md) identify the public routes.
Stage 61 owns adoption and its job start/result, trigger-only issuance
and CONFIG attribution, unverified addressed reset and corresponding
CLI and runner checks. The current CLI formatter recognizes ADOPT.
Stage 60 owns the separate power-on image.

### Full UBSan trap build

PowerShell with CMake/CTest 4.0.1, MinGW GCC 15.1.0, Python 3.12.10 and
Doxygen 1.13.2. Used a separate Release build with trapping enabled.
All 38 generated C++ flags files under `build/p57/trap/CMakeFiles` include
both sanitizer options. The core and adoption suite also show `-O3 -DNDEBUG`.

```powershell
cmake -S . -B build/p57/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error"
cmake --build build/p57/trap --config Release --parallel 6
cmake -E chdir build/p57/trap ctest -C Release --output-on-failure --no-tests=error
cmake --build build/p57/trap --config Release --parallel 6
cmake -E chdir build/p57/trap ctest -C Release --parallel 3 --output-on-failure --no-tests=error
```

The first build passed 51/51 in 151.81 s. Rebuilt after the public header
comment changes and passed 51/51 again in 59.89 s. Logs under `build/p57`
are `configure.log`, `build.log`, `ctest.log`, `build-docs.log` and
`ctest-docs.log`, respectively. The run includes the stage suites,
register ledger and regressions, public Doxygen checks and package consumers.
`python -B scripts/check_references.py` verified 14 PDFs.
`python -B scripts/check_promptset.py` and `git diff --check HEAD` passed.
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.

Ready for independent review. Verify the wrapper receipt for these edits
before relying on the next commit. Acceptance remains open. COMMON batches
remote CI. No MCU links or physical fixture work in this checkpoint.

## Phase c independent review

2026-12-13. Reviewed the 33 paths from `3ab09fbe89b9a1bf90ea9bc8d73b982148179747`
through `0dea8b97e268736911c0336af796dac0768c1ad8`. The latter matched
the 11 paths and subject requested over `f9e511b`. Wrapper receipt
`20261213-021449-native-73504` passed 51/51 Release tests on that edited
tree (`clean_source=false`). The wrapper committed at 02:16:05 and verified
main equal to origin/main at 02:16:08. That receipt predates the fix below.

Two independent read-only reviews ran in parallel. One traced synchronous
and cooperative adoption, generation changes, calibration, cancellation and
crossed limits. The other checked trigger attribution, reset commands,
destructive reads, EEPROM protection and model gates. The lead checked
the stage diff, public API and Doxygen, ledger, F06/F21, test registration,
literal traces and stage 61 handoff against the stage 56 contract.
Rechecked the CONFIG, guard, reset, limit and one-shot evidence in SBOS740A
pp.14–15,17,24,26,28–29, SNOSD82D pp.15–16,18,25,27–30 and SNIS236
pp.17–18,20,32,34–37. The clean sibling revisions under Inputs were unchanged.

Both reviews found that invalidation or a temporary incompatible ID could
erase the reason a dirty profile needed replay. The lead also found the
same gap in `end()`, which keeps the binding. In
[`unresolvedWrite`](../../test/test_adoption.cpp), the simulated sensor
applies shutdown even though the callback reports a data NACK. The first run failed at
the expected `CONFIG_DIRTY` refusal after invalidation. The live registers
matched, so the old implementation allowed adoption without recovery.

[`clearLiveState()`](../../src/TMP11x.cpp) now retains the first unresolved
reason and affected fields while clearing live trust. Offset drift uses that
same path. End still clears history and restarts generation numbering.
An accepted binding starts a new target history. On all six models the
test checks invalidation, ID mismatch during probe or recovery, and end.
Both adoption routes and supported unverified reset refuse without I²C.
TMP116/N retain their reset refusal. Successful replay clears the fault
and permits adoption after a later invalidation.

### Review checks

Used the [UBSan trap profile](#full-ubsan-trap-build) with CMake/CTest
4.0.1, MinGW GCC 15.1.0, Python 3.12.10 and Doxygen 1.13.2. The focused
test passed after the repair. The final rebuild and full suite passed
51/51 in 60.01 s on the edited tree over `0dea8b9`. Logs are
`build/p57/review-build.log` and `build/p57/review-ctest.log`.

```powershell
cmake --build build/p57/trap --config Release --target tmp11x_adoption_test --parallel 6
cmake -E chdir build/p57/trap ctest -C Release -R '^adoption_cpp$' --output-on-failure --no-tests=error
cmake --build build/p57/trap --config Release --parallel 6
cmake -E chdir build/p57/trap ctest -C Release --parallel 3 --output-on-failure --no-tests=error
```

`python -B scripts/check_references.py` verified 14 PDFs.
`python -B tools/check_register_ledger.py` passed all six models and
`python -B tools/test_check_register_ledger.py` passed 35 regressions.
`python -B scripts/check_promptset.py` and `git diff --check HEAD` passed.
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.
COMMON batches CI. No firmware or hardware runs. Phase d must verify
clean-source acceptance on the revision containing the fix.

## Clean-source acceptance

**COMPLETE, 2026-12-14.** The phase c commit
`9e02d0392fd501d987cf421a489ecff4a9944951` matches the requested subject
and all nine paths over `0dea8b9`. The wrapper committed the fix at
02:33:49 on December 13 and verified `main` equal to `origin/main` at
02:33:51 Prague time. Both refs still pointed to that commit at acceptance.
The earlier native receipt `20261213-023235-native-47752` covered the edits
before commit. The following two runs cover the committed fix.

| Local profile | Result | Evidence |
|---|---|---|
| Release | PASS 51/51 in 60.15 s | Wrapper receipt `local-checks/20261214-001203-acceptance-61468/receipt.json` records clean source, matching fingerprints and exit 0 for whitespace, configure, build and tests. |
| Release with UBSan trap | PASS 51/51 in 60.12 s | Reconfigured and rebuilt `build/p57/trap`. All 38 generated C++ flags files included both sanitizer options and `-O3 -DNDEBUG`. Logs under `build/p57` are `accept-configure.log`, `accept-build.log` and `accept-ctest.log`. |

Both runs passed the same 51 distinct registrations. On TMP116/N,
TMP117/M/N and TMP119, `adoption_cpp` confirmed zero data writes and
refusal after an unresolved write even when the live words match.
`configuration_jobs_cpp` checked crossed limits, `trigger_cpp` distinguished
issuance from attributable READY and `unverified_reset_cpp` checked the
four supported models and both bus-silent refusals. `register_transport_cpp`
accepted guard and shadow reads and rejected the injected EEPROM and
bus-wide frames. Both runs also passed the six-model ledger, 35 ledger
regressions, public Doxygen, CLI and offline runner checks, version checks
and package consumers.

Commands used CMake/CTest 4.0.1, MinGW GCC 15.1.0, Python 3.12.10 and
Doxygen 1.13.2. The wrapper ran the first three commands.

```powershell
cmake -S . -B build/agent-loop/local-verification/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/agent-loop/local-verification/host --config Release --parallel 4
ctest --test-dir build/agent-loop/local-verification/host -C Release -j 4 --output-on-failure --no-tests=error
cmake -S . -B build/p57/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error"
cmake --build build/p57/trap --config Release --parallel 6
cmake -E chdir build/p57/trap ctest -C Release --parallel 3 --output-on-failure --no-tests=error
```

`python -B scripts/check_references.py` verified 14 pinned PDFs.
`python -B scripts/test_check_references.py` passed nine regressions and
`python -B scripts/test_check_promptset.py` passed 40.
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.
TMP1x2 stayed clean at the revision under [Inputs](#inputs).
FieldCore-node advanced to `10e4d6edb2e3014d5e532607ae74ed004002d5f0`
with a clean checkout. Its `include/TunnelMonitor/i2c/I2cOwnerTransport.h`
was unchanged from `2592659c`.

The [coverage table](../feature-coverage.md) now records local results
under host tests for R11, F06 and F21. Hosted results at `208715c` cover
only the earlier suites. COMMON batches remote CI for stage 57.
Firmware links and physical tests were NOT RUN. The closure edits passed
`python -B scripts/check_promptset.py` (70 stages) and `git diff --check HEAD`.

This closes `adopt-api` in [TMP11x.h](../../include/TMP11x/TMP11x.h).
Stage 58 consumes the accepted API. Stage 60 owns the power-on image,
stage 61 the CLI and runner routes, and stage 64 the fixture evidence.
