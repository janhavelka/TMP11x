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
The next slice is trigger-only attribution (F06). Unverified addressed
reset, mode-change limit ordering, ordinary-route denials, the full Release
and UBSan trap suites, review and acceptance remain open. COMMON batches
remote CI. No hardware run or fixture claim.
