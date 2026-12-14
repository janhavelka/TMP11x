# Stage 62 — Audit of the full-feature contract, adoption and owner loop

## Phase b, 2026-12-14

PARTIAL. Reviewed the change from `b60dd6f8437ec3cd84fcce6e20c7312d81709b37`
through `9f66d24a981e28326a075b3cee26afbb4a86fbf0` on main. The closure
commits for [56](prompt_56.md), [57](prompt_57.md) and [58](prompt_58.md)
were `3ab09fb`, `8f2c0a9` and `9f66d24`. The last matched the four
requested paths and subject over `d33d676`. The wrapper verified upstream
equality at 01:37:10 Prague time. Its earlier clean Release receipt covers
`d33d676`. This report records the working tree over `9f66d24`.

### Source checks

Checked the [ledger](../registers/tmp11x.json), [commissioning states](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
and [API gates](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
for `full-feature-contract` against the [pinned PDFs](../reference/manifest.json).
Page columns follow the selected family, including its BOM grades.

| Evidence and decision | TMP116 SBOS740A | TMP117 SNOSD82D | TMP119 SNIS236 |
|---|---|---|---|
| Single-conversion upper values of 17/17.5/17.5 ms support scheduling. Shutdown aborts conversion. CONFIG or TEMP consumes READY. Only alert mode also clears HIGH/LOW on CONFIG reads. Therm ordering is library policy. | 5,13–16,26–28 | 6,14–17,27–29 | 7,16–19,34–36 |
| Programming flows poll EEPROM_UL. The tables give 7 ms typical, 1,000 minimum and 50,000 typical writes without endurance scope. Locked shutdown, a 7 ms first wait and device-wide accounting are conservative policy. TMP116 startup BUSY conflicts with the field tables. | 6,17–18,26,29 | 7,18–19,27,30 | 8,20–21,34,37 |
| CONFIG stores bits 10:2. Protect all mapped data words despite inconsistent ID warnings. Pointer 07 is EEPROM3 only on TMP116/N. Map and field tables control OFFSET and ID compatibility. Addressed reset takes 2 ms where supported. Its reload and relock effects remain unknown. | 24–31 | 25–32 | 32–39 |
| Retained pointer, one-byte ARA and general call 00/06. Figures 23, 7-5 and 7-6 show LOW surviving pin release despite arbitration wording. An aggregate ACK cannot prove per-device reload. The roughly 1.5 ms load has no stated maximum. | 15–23,25–26,35 | 16–24,26–28,34 | 18–26,29,33–35 |

SNOU199 pp.8–9 gives no basis to add a 44h command or require revision
zero. SBAT024 p.4 and SNOU161 pp.20,22 support the TMP117 map. SNOU145A
p.18 cannot establish a relock write. The validator retains 12/11/11
planned operation records and zero fixture observations. Stage 64 owns
the unresolved silicon experiments listed in [56](prompt_56.md#phase-b-delivery).

### Independent findings and corrections

Two read-only reviews ran in parallel. The lead checked each against the
original prompts, diff, source and registered tests.

- **Profile** reviewed `adopt-api`. In `src/Apply.cpp` the two adoption
  paths stop on mismatch and commit only at timely success. The six-model
  adoption tests cover each failed read, MOD aliases, guard renewal,
  offsets, unresolved writes, cancellation, expiry and late completion.
  `trigger_cpp` separates issuance from READY across prelatched flags, late
  shots, retriggers, route/polarity drift and ambiguous writes.
  `src/Reset.cpp` checks ID, startup, lock and CONFIG before invalidating
  and dispatching. `unverified_reset_cpp` checks EDAD → 05AE and zero
  transfers on TMP116/N. Crossed-limit tests verify admission and ordering.
  Added missing ID page references and distinguished implemented read-only
  adoption from planned image capture in the startup guides and conventions.
  A mode change after adoption uses the full volatile apply sequence.
- **Owner** reviewed `consumer-integration`. Checked the passive slot and
  settings snapshots, wake at zero, coarse ticks, deadline equality,
  first continuous check and later READY pacing. Configuration jobs
  distinguish first and later refusals, reset invalidation, post-START
  errors and expiry. Shared-bus tests cover failed selection, target
  failure, lost continuity and foreign selection. `register_transport_cpp`
  accepts guard and shadow reads and rejects injected unlocks, data writes
  and both bus-wide addresses. Only managed OFFSET may write 07 on capable parts.
- The owner review found that a failed one-shot soak could still restore
  after a refused write. The lead reproduced restoration **PASS** on a
  direct refusal, a timeout hiding that refusal and a timeout hiding a bus
  fault. [Campaigns](../../tools/hil_tmp11x_campaigns.py) now check the same
  evidence for jobs and watch windows before accepting counters. Unissued
  shots cannot account for writes. [Regressions](../../test/test_hil_campaigns.py)
  substitute the watch window while the compiled fixture handles baseline,
  counters and restoration. All three faults block further mutations.
  A late guard allows restoration only with matching counters.

Read-only sibling HEADs matched local tracking refs. Clean TMP1x2
`0d5b1ab` reads time in `nextJobPollMs()`. Clean 24Cxx `104dd7e`
copies a stored wake time, as TMP11x does. FieldCore-node `10e4d6e`
separates write effect and completion time in `I2cOwnerTransport.h`.
Used the committed header only. Unrelated guideline, runtime and test
changes were present. Routing and 64-bit time remain owner responsibilities.

### Focused verification

MinGW GCC 15.1.0, CMake/CTest 4.0.1, Python 3.12.10, Doxygen 1.13.2.
Reused the stage 58 Release directories. Logs are under `build/p62`.

```powershell
python -B test/test_hil_campaigns.py build/p58/trap/tmp11x_cli_fixture.exe CampaignTests.test_oneshot_soak_stops_after_lost_write_access CampaignTests.test_failed_shot_cannot_account_for_unissued_writes
cmake -S . -B build/p58/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error"
cmake --build build/p58/trap --config Release --parallel 6
ctest --test-dir build/p58/trap -C Release -j 3 --output-on-failure --no-tests=error
foreach ($profile in 'single','paired') {
    cmake --build "build/p58/$profile" --config Release --parallel 6
    & ".\build\p58\$profile\tmp11x_shared_bus_consumer.exe"
}
ctest --test-dir build/p58/paired -C Release --output-on-failure --no-tests=error
```

PASS 2/2 focused cases and 51/51 UBSan trap tests including package
consumers and Doxygen. All 38 flags files carried both sanitizer options.
Both standalone applications returned fresh samples. The peer test passed
1/1 with all 111 files matching the TMP1x2 archive at `0791429f`.

The [five stage 56 commands](prompt_56.md#phase-b-delivery) passed with
`python -B` for 70 stages, 40 promptset tests, six model selections,
35 ledger tests and 14 PDF hashes. Package links passed for 45 files.
`git diff --check b60dd6f HEAD` and working-tree whitespace checks passed.
`scripts/pio.cmd --version` reported managed PlatformIO 6.2.0.

Pending for `audit-56-58` are fresh phase c review and phase d acceptance
on the reviewed revision, including wrapper Release, UBSan, managed archive
and affected MCU links per [stage 58](prompt_58.md#clean-source-acceptance).
COMMON batches CI. No hardware run. Stage 59 awaits audit closure.
