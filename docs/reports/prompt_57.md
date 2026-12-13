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

Next integrate cooperative adoption with cancellation and deadline tests.
Remaining work includes trigger-only attribution, unverified addressed
reset, mode-change limit ordering, ordinary-route denials, the full Release
and UBSan trap suites and review. Stage 61 owns CLI routes. COMMON batches
remote CI. No hardware run or fixture claim.
