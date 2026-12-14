# Stage 62 — Audit of the full-feature contract, adoption and owner loop

**COMPLETE.** [Clean-source acceptance](#clean-source-acceptance) passed
at `86770a6`. The runner now blocks restoration after a refusal, a masked
transport fault or an unexplained transfer in a job or one-shot window.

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

## Phase c independent review, 2026-12-14

PARTIAL. Reread prompts 56–58, their reports and the full original range
`b60dd6f..9f66d24`, then reviewed `9f66d24..a037ad599cbde11a31fc181d694888a8c443d389`.
All nine requested phase b paths matched. The wrapper misencoded the dash
in the commit subject's stage range. No deferred edits remained. Receipt
`20261214-015358-native-71164` covers the edited parent `9f66d24` with
whitespace, configure, build and 51/51 native tests passing. The log records
the commit at 01:55:19 and upstream equality at 01:55:23 Prague time.

Two fresh read-only reviewers worked in parallel. The lead checked both
reviews against the implementations, tests and diffs. The pinned pages
and figures above support the same decisions. In particular, 7 ms is
typical, the ARA pin release leaves LOW latched in the figures, and the
TMP119 ID table on SNIS236 p.39 takes precedence over the GUI example.
The sibling revisions and local change boundaries were unchanged.

- **Profile** checked read-only adoption, failed and late comparisons,
  guard renewal, crossed limits, trigger attribution and reset model
  gates. Confirmed no early profile commit, no issuance-based freshness
  claim and the guarded `EDAD` to `05AE` reset word. Clarified in
  [ENGINEERING](../prompts/ENGINEERING.md) that managed shots establish
  shutdown. Trigger-only attribution requires a prior clear boundary
  and exclusive ownership, including exclusion of a pending shot at restart.
- **Owner** checked passive snapshots, wrap and READY pacing, first and
  later refusals, reset, post-START faults, deadlines, route invalidation
  and forbidden frames. The model-specific trace tests exercise the
  permitted reads and injected violations. The reviewer found a remaining
  attribution gap after a failed shot with `write_possible=1`.

The lead stopped a fixture job after `R04 R01 W01` and substituted a
timeout at that boundary. A second job's shutdown write still fit the
two-write ceiling, allowing restoration. A separate injected identity
read after a standalone job also passed unnoticed. Both failed the new
assertions before repair (`build/p62/c-red.log`).

[Campaigns](../../tools/hil_tmp11x_campaigns.py) now compare callbacks
with reads plus data writes on the exclusive direct route for each job
and one-shot window. Refusals and transport faults still take priority.
[Fixture tests](../../test/test_hil_campaigns.py) verify that either extra
transfer blocks restoration, while matching counts after a guard or
shutdown allow it. See [testing](../testing.md) for the counter rule.

### Phase c checks

Reused the phase b UBSan fixture with unchanged C++ sources. Logs are
under `build/p62/c-*.log`. The first five cases passed after repair,
then all 39 campaigns, 45 runner tests and the six-model fixture passed.

```powershell
python -B test/test_hil_campaigns.py build/p58/trap/tmp11x_cli_fixture.exe CampaignTests.test_failed_shot_cannot_account_for_unissued_writes CampaignTests.test_job_stops_on_transfer_outside_callback_count CampaignTests.test_oneshot_soak_stops_after_lost_write_access CampaignTests.test_jobs_fresh_reads_and_stopped_watch CampaignTests.test_finite_watch_and_oneshot_soaks
python -B test/test_hil_campaigns.py build/p58/trap/tmp11x_cli_fixture.exe
python -B test/test_hil_runner.py
python -B test/test_hil_fixture.py build/p58/trap/tmp11x_cli_fixture.exe
python -B -c "from tools.check_package import ROOT,inventory,check_packaged_links; files=inventory(ROOT);check_packaged_links(files);print('Links PASS',len(files))"
```

The five stage 56 commands repeated the phase b results. Package links
passed for 45 files. `git diff --check b60dd6f HEAD` and
`git diff --check HEAD` passed. Managed PlatformIO reported 6.2.0.
Phase c handed the reviewed changes to phase d for clean-source acceptance.

## Clean-source acceptance

On 2026-12-14 the wrapper committed the five reviewed files over
`a037ad5` as `86770a69c024602f9a8189f73a9a6cb21eae8bff`. The subject and
paths matched the request. Receipt `20261214-020645-native-32164` passed
51/51 on the edited parent. The log recorded the commit at 02:08:06
and main equal to origin/main at 02:08:09 Prague time. No deferred edits.

Receipt `20261214-020813-acceptance-35384` reported a clean checkout at
that commit with matching fingerprints. Repeated the [stage 58 host
commands](prompt_58.md#host-and-shared-consumers) and the phase b commands
above with the same tool versions. Local logs are under `build/p62/d-*.log`.

| Check | Result |
|---|---|
| Wrapper whitespace, configure, build and Release CTest | PASS 51/51 in 77.41 s. |
| Release UBSan trap | PASS 51/51 in 77.64 s. The test names matched Release, including `register_transport_cpp`, adoption, trigger, reset, owner-loop, CLI, offline campaigns, packages and Doxygen. All 38 C++ flag files had both sanitizer flags and `-O3 -DNDEBUG`. |
| [Five stage 56 commands](prompt_56.md#phase-b-delivery) with `python -B` | PASS 70 stages, 40 promptset tests, six BOM models, 35 ledger tests and 14 pinned PDF hashes. |
| [Standalone builds](prompt_58.md#focused-checks-on-the-edited-tree) | PASS direct and routed fresh results, paired TMP117 at 25 °C and TMP102 at −1 °C, peer 1/1. Both local peer trees matched all 111 files of archive `0791429f8fce1170e2082f1b011456fc461318b8`. |

Managed PlatformIO 6.2.0 used the [offline SPDX procedure](prompt_58.md#managed-archive)
for packing only. Verified the same v3.28.0 SHA-256 and Git blob.

```powershell
.\scripts\pio.cmd pkg pack . --output build/p62/TMP11x.tar.gz
python -B tools/check_package.py --archive build/p62/TMP11x.tar.gz --generator "MinGW Makefiles"
```

PASS. Archive SHA-256 `a560ec637e2e94bb9feb568b91525bada718727deb52e927b1eceb393d0204bf`.
All 45 files matched byte for byte. Source, extracted and relocated
consumers ran 1.0.0.

### Firmware acceptance

Repeated the [IDF commands](prompt_58.md#esp-idf-links) and
[Arduino profile loop](prompt_58.md#arduino-links) with `$sha = git rev-parse HEAD`
on the reviewed source. All 18 links and image checks passed.

- ESP-IDF 5.5.5 at `b774170f` linked S2 minimal, basic and address,
  S3 minimal, basic, two-address, address and bench, and P4 default,
  direct and paired. The first S2 and P4 attempts stalled in ccache
  compiling `esp_app_desc.c`. Stopped those workers and reran with
  `CCACHE_DIR=$PWD/build/p58/ccache` and
  `IDF_COMPONENT_CACHE_PATH=$PWD/build/p58/component-cache`.
  The S3 address flash-set check rejected a receipt containing both
  `d33d676` and `86770a6`. Archived the generated IDF records in
  `build/p62/prior-idf-records` and reran both S2 and S3 with fresh receipts.
- Arduino 3.3.11 on platform 55.3.311 linked S2 and S3 default, boundary
  and bench, plus S3 address. Used the same local toolchain mapping
  and cache, with separate `build/p62/$t-$variant` outputs. The offline
  dependency refresh warned about shared uv cache access. Installed
  esptool 5.3.0 produced the images.

All 13 CLI receipts matched the review SHA and linked ELF and BIN hashes.
All four S3 address and bench flash sets passed offline revalidation.
No device was accessed or flashed. These builds leave the accepted
fixture inventory and physical evidence gates unchanged.

### Handoff

`audit-56-58` is complete in this report. [Stage 59](../prompts/59_bus-level-commands.md)
can consume the audited contract and owner interface. Stage 64 retains
the silicon evidence gates. COMMON batches deliberate CI for stage 62.
No source fixes were needed during acceptance. The closure records passed
`python -B scripts/check_promptset.py`, `git diff --check b60dd6f HEAD`
and `git diff --check HEAD`. The wrapper owns the documentation commit
and upstream synchronization.
