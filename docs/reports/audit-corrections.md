# Remaining audit corrections

29 December 2026 · [Input 40493232c7801830aeb6c0608d6dec23bf453bc8](https://github.com/janhavelka/TMP11x/tree/40493232c7801830aeb6c0608d6dec23bf453bc8) · [Archived maintenance prompt](https://github.com/janhavelka/TMP11x/blob/83880bd63483acb53add5f6b94b62a5f54b040f1/docs/prompts/AUDIT_CORRECTIONS.md)

The [host runner fixes](https://github.com/janhavelka/TMP11x/commit/c5bb38adfb1f4f4b31ce6d906d681a671a307b97)
let Windows start relative fixture paths written with forward slashes.
The comparator reset trial now blocks restoration on contradictory
counter, terminal or ownership evidence. Valid protocol 1 and 2 fixtures
still pass. The review found no driver defect. All twelve evidence
questions remain open.

The [independent recheck](#independent-recheck) found further gaps in
the host runner's reset, segment and READY evidence checks.

## Decision accounting

After fetch, `main` matched `origin/main` in both directions. The initial
worktree was clean. I checked `git show ad244f1` against the corrected guides.
`git diff --stat 4e18df2..HEAD` at intake contained only the maintenance
prompt and prompt navigation. The [dated triage](audit-triage.md) and its two
decision tables remain unchanged.

Each key combines report, section and row label. D and I below give the
original file and line for lookup. Only exact second-cell verdicts count.
The 19 [supporting runs](audit-implementation.md#failed-and-blocked-physical-runs)
are separate. The grouped 69/70 summary supplies no individual submissions
for the missing 21. Reviewers checked silicon and core (172), adapters and
timing (68), and runner and CLI (88). The lead checked the other 84.
The checklist rejected duplicates and matched all 412 source keys.

| Source | Closed | Narrow | Drop | Open | Rows with corrections | Remaining rows |
|---|---:|---:|---:|---:|---:|---:|
| [D · Design](audit-design.md) | 149 | 91 | 2 | 10 | 9 | 243 |
| [I · Implementation](audit-implementation.md) | 122 | 31 | 5 | 2 | 5 | 155 |

No disposition changed. Corrections touch five Open and four Narrow design
rows, four Narrow and one Drop implementation rows. They clarify evidence
or improve coverage without granting physical qualification. All 271 Closed
rows retain their cited proof. No later contradictory change was found.
Historical sibling revisions in [source adoption](../source-adoption.md)
were absent from the local TMP1x2 and 24Cxx object stores. The read-only
comparison used committed files only. TMP1x2 had unrelated local edits.

## Open items

The [exact-part manifest](../reference/manifest.json) identifies the editions.
Page numbers refer to the printed TI pages. Test names below refer to host
checks, including modeled behavior. See [outstanding silicon questions](../open-questions.md#evidence-still-needed)
and [coverage items 12–16](../feature-coverage.md#ordered-gaps).

| Source key · verdict | Verified behavior and action | Remaining evidence and owner |
|---|---|---|
| D39 · BEH-10 · Open | SBOS740A pp. 11, 14 specifies TEMP publication but omits the comparison qualifier in SNOSD82D p. 15 and SNIS236 p. 17. `averaging_blocks_cpp` passed means 7 and 27 around THIGH 8. Moved the inference comment to the actual case. | TI or [79](../prompts/deferred/79_hil-reversible.md) after [40](../prompts/deferred/40_hil-readonly.md) on TMP116/N. Distinguish single-sample crossings with an in-range mean from a crossing mean. |
| D150 · C11 · Open | SBOS740A pp. 15–16, 26 Table 6, SNOSD82D pp. 16–17, 27 Table 7-6 and SNIS236 pp. 18–19, 34 Table 8-5. `DeviceEvidence.cpp` records READY consumption on CONFIG or TEMP, alert acknowledgement on CONFIG and retained events separately from therm HIGH. `alert_comparator_cpp` passed. Clarified fake and stimulus. | 79 after 40. Time conversions and wired ALERT independently, in alert and therm modes. Track HIGH in the hysteresis band through shutdown and resume before destructive reads. |
| D201 · 116 · Transition and coherence · Open | `Apply.cpp` replays through guarded shutdown even on same-cycle requests. The new TMP117 `conversion_settings_cpp` case passed generation, cache and final READY checks. `apply_cpp` and `acquisition_cpp` passed. `Acquisition.cpp` needs a baseline, trigger and new READY for a managed shot. MOD alone is insufficient. The December 8, 9, 10 and 21 resume intervals are consistent with a full block. | 79 after 40. Measure same-value phase and shutdown behavior. Align a TEMP update between bytes, verify distinct old and new MSBs and LSBs independently, and take controls away from the boundary. One combined read cannot settle coherence. |
| D212 · T117-G4 · Open | SNOSD82D pp. 21–23 describes bus order. `RegisterTransport.cpp` withholds failed data and tracks attempts. `register_transport_cpp`, `configuration_jobs_cpp` and `measurement_jobs_cpp` passed short and late transfers, dirty state after possible writes and possible flag consumption after interrupted reads. No retry added. | TI or controlled fault instrumentation with independent commit, byte and update timing. A bus failure alone cannot identify the committed bytes or latch edge. |
| D312 · 56.1 · Open | SBOS740A pp. 17–18 Fig. 25, SNOSD82D pp. 18–19 Fig. 7-7 and SNIS236 pp. 20–21 Fig. 7-8. `Programming.cpp` and `programming_cpp` passed shutdown verification, final lock/busy guard, timeout after dispatch, retained charges and uncertainty, and locked readback of issued words after witnessed reload. | TI or [64](../prompts/deferred/64_hil-nonvolatile-bus.md). Establish live unlocked CONFIG effects and timing. Keep continuous-start programming refused. The typical 7 ms gives no maximum. |
| D328 · 64.1 · Open | SBOS740A p. 29 Table 10, SNOSD82D p. 30 Table 7-10 and SNIS236 p. 37 Table 8-9. [Reset policy](../eeprom-and-reset-policy.md), `programming_cpp` and `register_transport_cpp` agree on the protected 0x8000 unlock and ordinary refusal. No stock 0x0000 relock or live unlocked-CONFIG experiment. | 64 needs an authorized sacrificial unit, budget, reviewed stock route and cleanup reload. Record the last busy and first clear times and resolution. A clear first poll supplies only an upper bound. Both experiments remain NOT RUN. |
| D329 · 64.2 · Open | `hil_tmp11x_segment.py` admits one direct S3 target at 75, 100 kHz, no peers. `hil_runner_segment` uses 72, 72, 73 for two simulated devices and an alias. `hil_runner_serial_segment` now changes actual option values as well as trying duplicates. Both actions reject invalid selections before port open and inconsistent trust, ID, revision or compatibility before dispatch. Only a zero-byte address NACK proves scan end. Both tests passed. | 64 needs fixture grants, participant and mux channel inventory, admitted hardware routes, wired ALERT, zero/one/many responder order and per-device checks. Physical multi-responder and routed cases stay NOT RUN. [65](../prompts/deferred/65_audit-64.md) needs actual 64 results. |
| D105 · TOOL-5 · Open | `arduino_adapter_cpp`, `idf_adapter_cpp` and `shared_bus_cpp` passed. Recalculated the [admission thresholds](#adapter-admission) below including routing, staging, tick and recovery costs. Retain budgets. | [34](../prompts/deferred/34_arduino-examples.md) and [35](../prompts/deferred/35_idf-examples.md) need finite board, scheduling, first-use, interrupt and cleanup bounds. |
| I120 · 34/35/52 · Terminal hardware state and latency · Open | The same tests cover early refusal, physical selector faults, failed or late reads followed by another request, and private buffers that outlive a call. `BusFrames.h::retireAfterTransfer` retires non-ARA faults and ARA timeout, bus or busy faults. An ambiguous ARA NACK stays indeterminate. No adapter change. | 34/35 need synchronized callback entry/return, SDA, SCL, recovery and final STOP under faults. An idle sample cannot prove quiescence. Measure the [P4](../board-integration.md#esp32-p4-shared-bus-example) first clear before timing setup separately. |
| D357 · General loss rate unknown · Open | `hil_tmp11x_trace.py`, `hil_runner_campaigns` and `hil_runner_trace_sweep` separate observations, count assignments and inconclusive fits. [Recount](#ready-evidence) below. No frozen threshold change. | [70](../prompts/deferred/70_hil-ready-timing.md) needs independent conversion counts and phase-aligned read timing. Overlap cannot establish a cause or general rate. |
| D358 · Per-build timing and memory margins · Open | `cli_trace_cpp` and the schedule tests cover the software gate. Kept December 21 inconclusive. Corrected the [board guide](../board-integration.md) on December 23 empty fits. See image-specific evidence below. | 70 needs the primary read-duration cause, per-image timing bounds and measured RAM margins. Preserve the frozen primary. |
| I143 · COM18 · Release original hold · Open | [Archive](../hil/2026-12-10-likal-coils-com18/README.md#reset-command-defect) recheck found only 093250 outstanding. 093338 is separately BLOCKED. Both 093856 and 093959 passed the restoration helper against the unit, preimage and shadows. They establish historical restoration. | Fixture owner must authorize a live readback on a zero-write boot and match the original preimage and witness. Hold retained. |

## Other corrected or disputed decisions

These are the remaining corrections and all seven rejected claims. No rejected
remedy was implemented. The original source tables retain the full row labels.

| Source key · verdict | Reproduction, disposition and checks | Remaining scope |
|---|---|---|
| D69 · API-10 · Narrow | `immutableBinding` omitted `i2cScratchWrite` and `i2cSessionWrite` from the all-fields assertion. Added each separately. `sync_api_cpp` passed. Typed opt-ins remain separate from ordinary register writes. | Driver owner retains binding checks. |
| D106 · TOOL-6 · Drop | Kept distinct paired and routed P4 examples and consumer coverage. `tools/check_version_sync.py` delegates to `scripts/generate_version.py check`. `shared_bus_cpp` and `version_sync` passed. See package results below. | Existing consumer and P4 owners retain separate build and hardware evidence. |
| D217 · 117 addressed reset guarantees · Drop | SNOSD82D p. 28 Table 7-6 and SNIS236 p. 35 Table 8-5 specify the command. SBOS740A p. 26 Table 6 reserves those bits. `reset_cpp`, `unverified_reset_cpp`, `reset_outcomes_cpp` and `general_call_cpp` passed. Keep POR, general call and addressed reset effects distinct. | 64 needs independent evidence of reload and EUN transitions. Aggregate ACK establishes neither. |
| D265 · API/CLI coverage drift · Narrow | [Operation map](../feature-coverage.md#public-operations-and-dispatch) distinguishes API availability from protected owner actions. Deferred 64 called for adoption between jobs. `hil_tmp11x_program_serial.py::program_and_restore` keeps both jobs on one boot. Aligned 64 with [testing](../testing.md). `hil_runner_program_serial` passed in isolation. | 64 requires two witnessed reloads, locked image checks and restoration. Separate zero-write adoption needs continuity, otherwise NOT RUN. |
| D330 · 65 · Narrow | Clarified the independent review instructions. `hil_runner_marker` passed offline. It cannot provide the missing physical input. | 65 follows actual 64 results. |
| D365 · THIGH evidence · Narrow | Separated issuance, comparator comparison and the marker in 64/65. `MarkerTrial.qualify` requires the fresh witnessed image and zero data writes. Its host test passed. | 64 still owes a distinct physical THIGH marker and guarded restoration. |
| I79 · 55 package, CLI and P4 evidence · Narrow | Windows failed to start `build/host/tmp11x_cli_fixture.exe` with WinError 2. Native separators worked. `_fixture_streams` normalizes the executable alone on Windows. The new `hil_runner_fixture` regression and ten [guide](../testing.md) commands passed. [TMP116N](../feature-coverage.md#coverage-by-model) with `library.json` 1.1.0 returned 19 reads, 19 pointer writes, zero data writes for both spellings. | Historical binary receipts retain their own versions. CTest 3.16 users omit `--no-tests=error` and check discovery. |
| I112 · 35/52 clear waits · Drop | Fixed earlier wording in [34](prompt_34.md#clear-and-completion-evidence) to agree with the later ELF check and [35](prompt_35.md#target-check). The two 51-tick charges are reserves. Both adapter tests passed. | 34/35 and P4 retain waveform work. |
| I126 · 40 managed queries · Drop | `settings` and empty-cache `latest` are passive. The compiled fixture refused unmanaged `read --fresh` at zero transfers. Adoption took six reads, an unready fresh attempt two more, no data writes. `cli_parser_cpp` and `cli_operations_cpp` passed. | Continuous freshness still needs managed state. |
| I127 · 40 exact 125 ms polling · Drop | Recomputed 65 successive integer `at` differences in [154646](../hil/2026-12-05-likal-coils-u2-com3/154646-202106fd601b/summary.json) under `results.poll.polls`. The 125 ms sleep yielded 135–168 ms gaps, median 150 ms. | Fixture-specific host cadence only. |
| I129 · 40 TMP112 prediction · Drop | No surviving response prediction in active guidance. `0x0117` matches TMP117/M/N and TMP119. Use the BOM. In 154646 CONFIG showed READY 1 then 0. No assertion immediately before TEMP was observed. | The fixture owner must supply exact identity. Leave the pre-TEMP state unknown. |
| I135 · 54 addressed reset reload · Narrow | [December 8](../hil/2026-12-08-likal-coils-u2-com3/README.md) 134901/135133 each show one write, routing returned to baseline, `CONFIG_MISMATCH`, DIRTY, initialization cleared and EEPROM_UL zero. Corrected the power-on claim in `reset_campaign`, the dry-run plan, guide, silicon notes and narratives. The [counterexample tests](#comparator-continuity) passed. | 64 must establish stored defaults separately. No prior unlocked state was demonstrated. |
| I137 · 54 averaging · Narrow | The [COM3](../hil/2026-12-10-likal-coils-u2-com3/README.md) summary records 20/140 inconclusive campaigns, all averaging. Only the last retains AVG 1 detail, with 17 of 41 cleared brackets. [COM18](../hil/2026-12-10-likal-coils-com18/README.md) records 1/140, iteration 7. Corrected COM3 narrative, progress and board guidance. | Earlier causes require the original iteration evidence. Preserve the verdicts, including earlier 123540 FAIL and 131409 INCONCLUSIVE. |
| I173 · 63/75 PROGRAM inventory · Drop | Recounted four S3 v2 receipts at `b62529f` in [inventory](../accepted-images.json), Arduino and IDF × `program` and `program-reset` at 100 kHz. `_image` checks route classes, image receipt and flash set against the archive. `hil_runner_program_serial` passed wrong-selection/archive checks. | No receipt grants permission. Dedicated grant and archive admission remain mandatory. Ordinary serial refuses these profiles. |
| I191 · 75 moved unit · Narrow | `restoration.overlaps` checks fixture, port or a matching supplied unit label. `hil_runner_marker` passed the moved-unit check. Clarified unlabeled records and the direct segment restriction in the guide. | The owner must reconcile legacy units if both fixture and port change. |

## Comparator continuity

The [comparator trial](../../tools/hil_tmp11x_campaigns.py) changes CONFIG
routing. A passing result requires one attributed reset write to the same
target, a matching initial live profile, retained changed intent and
`CONFIG_MISMATCH` at CONFIG (detail 1). The reset terminal and settings
must both show DIRTY, and health must show initialization cleared. When
reset retains the changed routing and returns OK, the expected detail
is 0 and trust is UNKNOWN. It fails the comparison but permits guarded restoration while
continuity holds.

Six individual reply substitutions previously yielded PASS/PASS. These
changed the post-reset counter ID, write possibility, clear mask, mismatch
detail, terminal trust or retained desired settings. Six further cases
failed the comparison but still permitted recovery writes. With the new
checks all 13 contradictory cases, including the existing attempt-count
refusal, yield FAIL/BLOCKED with continuity lost and no further mutations.
The ordinary comparator case and the separate marker test retain their
own admission rules. Neither changes the driver or represents a physical
requalification.

The same compiled-fixture replay against the three runner modules at
`4049323` and `c5bb38a` recorded 12 and zero unblocked cases respectively.
The local `replay.py` and `input-red.log` / `input-green.log` retain the
individual substitutions, verdicts and command sequences after reset.

All 14 retained comparator summaries (ten v1 on December 8–10 and four v2
on [December 22](../hil/2026-12-22-likal-coils-u2-com3/stress.md#addressed-resets))
show one write, matching initial values, DIRTY trust and EEPROM_UL zero.
Their original PASS verdicts stand. They lack the complete reset reply and
immediate counter record needed for retrospective verification, including
`write_possible`, `route_may_clear` and detail. Completed comparisons now
retain both records. Any new physical qualification requires its own authorized run.

## Adapter admission

The source check used Arduino 3.3.11 and IDF 5.5.5 `b774170ff46` on
S2/S3, default non-SMP FreeRTOS with 32-bit ticks at 1000 Hz. The
millisecond product overflows above 4,294,967. Wire caps at 65,535.
`WireTransport.h` and `IdfTransport.h` floor remaining microseconds to
milliseconds after routing or staging. They budget one bus lock, three or
six command waits, one event and one NACK wait. Two possible clears cost
2 × 51 reserved ticks, the strict NACK comparison one more. Overhead is
17 ms on Wire and 15 ms on IDF. The resulting write/read envelopes are
`120 + 6t` / `120 + 9t` and `118 + 6t` / `118 + 9t` ms at this tick rate.

For 38/48 periods of `ceil(1250000 / Hz)` µs plus 300 µs, require at
least two ticks and allow one tick of adverse phase. The table gives
the first admitted millisecond. One less refused in the boundary checks.

| Target and SCL | Wire write/read | IDF write/read |
|---|---:|---:|
| S2 and S3 at 100 or 400 kHz | 132 / 138 | 130 / 136 |
| S2 at 39,063 Hz | 138 / 147 | 136 / 145 |
| S3 at 1 kHz | 414 / 678 | 412 / 676 |
| P4 at 100 kHz | n/a | 130 / 136 |

At `i2c_master.c` 91–105 the loop tests the LL predicate while true.
The packaged S2 and S3 predicates at 700 and 824 return false. P4 at
808 reads a bit. The strict NACK busy wait at 598–599 is separate.
A pre-clear can precede one fault clear. The final error reset omits
clearing. No reserve establishes actual wall time.

## READY evidence

[December 21](../hil/2026-12-21-likal-coils-u2-com3/README.md#results)
remains INCONCLUSIVE. On S3 IDF 400 kHz v1 `47de01b`, 214717 observed
49 READY in 789 polls. Peak read time was 799 µs against the frozen
500 µs limit. Zero of 20 repetitions were admitted. No per-image RAM
margin was established for that run.

The [December 23 CSV](../hil/2026-12-23-likal-coils-u2-com3/timing-traces.csv)
was joined to the plans and summaries by run, file and AVG. All 204
unique v2 captures at `4f5cd36` met the schedule checks, comprising 34 qualifications,
154 repetitions and 16 averaging captures. The 534,482 polls observed
8,515 READY indications. Discarding the first per capture left 8,311 usable.
116 passed the derived criterion, 70 supplied cycle cadence only and 18
had empty fits. The latter 88 remain INCONCLUSIVE for conversion time. Sixteen empty fits
exceeded the missing-block cap and two had [incompatible period constraints](../hil/2026-12-23-likal-coils-u2-com3/timing.md).
All met their bracket minimum, 43–74 against 41 or 5 and 8 against 3.

| S3 timing image | Captures | Peak read | Archived `.iram0.trace` bytes |
|---|---:|---:|---:|
| IDF address 100 kHz | 37 | 570 µs | 16,751 |
| IDF bench 400 kHz | 86 | 207 µs | 16,751 |
| Arduino address 100 kHz | 37 | 638 µs | 20,619 |
| Arduino bench 400 kHz | 44 | 269 µs | 20,619 |

The [section sizes](../firmware-cli-handoff.md) give no stack, heap or
remaining RAM guarantee. Each short-gap check requires the maximum gap
plus twice the clock quantum (1 µs here) below the minimum period in the
domain. For the IDF 400 kHz 788 ms repetitions only, the constant-period
fits imply 17/959 at 1 ms and 15/958 at 2 ms. The denominator sums
`usable − 1 + inferred missing` per capture. Both used the same 20 seeded
offsets from 611 to 15,071 µs. True phase was unknown. Do not extrapolate
to empty fits, exhausted searches, unresolved count aliases or other builds.

## Verification record

These are historical reproductions. Use a separate copy of the
[audit snapshot](https://github.com/janhavelka/TMP11x/tree/83880bd63483acb53add5f6b94b62a5f54b040f1)
with the archived inputs and Git history. The saved evidence scripts
read the original prompt and compare the files at that revision. Keep
retired files out of the active checkout.

Windows, MinGW GCC 15.2.0, Ninja 1.13.2, CMake/CTest 4.2.1, Python
3.12.10, Doxygen 1.15.0 and Git 2.52.0.windows.1. From the repository
root with the selected Python first on PATH, the following reproduce the
build, checks and failures. The three filters below are copied verbatim from
the maintenance prompt. The extra suite covers affected negative paths.

```powershell
$py = (Get-Command python).Source
python -B scripts/check_promptset.py
python -B scripts/check_references.py
python -B tools/check_register_ledger.py
python -B scripts/test_check_promptset.py PromptsetCheckerTests.test_actual_promptset PromptsetCheckerTests.test_agentcore_queue PromptsetCheckerTests.test_deferred_paths_and_inventory
cmake -S . -B build/host -G Ninja -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DPython3_EXECUTABLE=$py"
cmake --build build/host --config Release --parallel 4
cmake -E chdir build/host ctest -N -C Release
$filters = @(
    '^(averaging_blocks|alert_comparator|apply|acquisition|register_transport|configuration_jobs|measurement_jobs|programming|reset|unverified_reset|reset_outcomes|general_call|alert_response)_cpp$'
    '^(arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|cli_operations_cpp|cli_trace_cpp|version_sync|package_consumers)$'
    '^(hil_runner_(segment|serial_segment|serial|campaigns|trace_sweep|marker|trial|program_serial|fixture)|firmware_image_regressions)$'
)
foreach ($filter in $filters) {
    cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R $filter
}
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R '^(conversion_settings_cpp|cli_parser_cpp|sync_api_cpp|hil_runner_unit|cli_segment_cpp|trigger_cpp|timing_cpp|hil_runner_serial_segment)$'
cmake -E chdir build/host ctest -C Release --no-tests=error --output-on-failure -R "^(binding_cpp|configuration_cpp|timing_cpp|scratch_cpp|reset_cpp|unverified_reset_cpp)$"
python -B tools/hil_tmp11x_runner.py --fixture .\build\host\tmp11x_cli_fixture.exe --library 1.1.0 --model TMP116N --protocol 2 observe
python -B -c "import sys;sys.path.insert(0,'test');import test_hil_fixture as t;t.relative_fixture_path('build/host/tmp11x_cli_fixture.exe','1.1.0')"
python -B test/test_hil_campaigns.py .\build\host\tmp11x_cli_fixture.exe CampaignTests.test_addressed_reset_compares_the_initial_registers
python -B test/test_hil_serial.py SerialTests.test_comparator_plan_describes_the_live_comparison
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R '^(hil_runner_campaigns|hil_runner_serial)$'
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R '^hil_runner_serial$'
git diff --check
git diff --cached --check
```

For the isolated run, `$source` pointed to the unsynced copy under
`$env:TEMP`. The following environment applied only to the test process
and its build commands.

```powershell
$build = Join-Path $source 'build\host'
$env:GIT_DIR = (Resolve-Path .git).Path
$env:GIT_WORK_TREE = $source
cmake -S $source -B $build -G Ninja -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DPython3_EXECUTABLE=$py"
cmake --build $build --config Release --parallel 4
cmake -E chdir $build ctest -N -C Release
cmake -E chdir $build ctest -C Release --output-on-failure --no-tests=error -j 2
cmake -E chdir $build ctest -C Release --output-on-failure --no-tests=error -R '^hil_runner_program_reset$'
cmake -E chdir $build ctest -C Release --output-on-failure --no-tests=error -R '^(hil_runner_campaigns|hil_runner_serial)$'
```

The archive includes the local scripts. With the evidence folder in
`build/audit-corrections/`, run `python -B build/audit-corrections/replay.py`
and `python -B build/audit-corrections/admission.py` at the repository root.
The latter generates static assertions at
threshold minus one, threshold and `UINT64_MAX`. The three
`g++ -std=c++17 -Iinclude -I. -fsyntax-only` runs with
`CONFIG_IDF_TARGET_ESP32S2`, `CONFIG_IDF_TARGET_ESP32S3` or
`CONFIG_IDF_TARGET_ESP32P4` defined as 1 passed. The archive retains
the exact compile commands and generated inputs.

- **Native.** Discovery was unchanged at 90. The initial filters selected
  13/7/10 with 13/6/9 passing. `package_consumers` raised WinError 5 during
  unpacked consumer cleanup. `hil_runner_program_serial` reported single-file
  and stale checkpoint errors on simulated ledgers, six missing-result
  errors and one empty command stream (14 errors and one failure total).
  File sync was a possible contributor. No individual cause was assumed.
  The focused regressions were installed before the corresponding runner
  edits. They reproduced WinError 2, the power-on and dry-run overclaims,
  false passes and restoration after inconsistent replies. The same cases
  passed after correction. The 13 core, eight additional and six recipe
  checks passed on rebuild.
- **Isolated rerun.** Built a byte-checked copy of tracked working files in
  an unsynced temporary directory, omitting vendor PDFs. Set `GIT_DIR` to
  the checkout metadata and `GIT_WORK_TREE` to the copy for read-only Git
  queries. Used the same configure/build commands with absolute source and
  build paths. Rebuilt and retested `tmp11x_conversion_settings_test` after
  adding the same-cycle case. Both previous failures passed. This first
  full run passed 87/90. The two ledger tests required the omitted PDF
  paths and `hil_runner_program_reset` timed out at 120 seconds. Repeated
  with the verified PDFs and updated source. The repeat passed 89/90,
  including all 13, 7 and 10 tests selected by the three filters. The
  PROGRAM reset test timed out again at 120 seconds. It passed alone
  in 99.17 seconds with the same limit. All 90 passed across runs.
  The two parallel timeouts remain a local reproducibility limitation.
- **Final affected paths.** The full repeat used an earlier revision of
  the two campaign files and the dry-run text. The checkout passed
  `hil_runner_campaigns` and `hil_runner_serial` with the final reset logic.
  Serial passed again after the last dry-run edit. With all 1,775 input
  files verified byte for byte, the isolated copy also passed both final
  suites (30.02 s serial, 89.24 s campaigns). Only this handoff report
  changed afterward.
- **Repository checks.** Prompt structure (79 stages), all 14 PDF sizes
  and hashes and six register maps passed. PowerShell treated unittest
  progress on stderr as a command error on the first invocation. With
  streams captured independently the three prompt regressions passed.
- **Firmware and CI.** No core, public API, adapter, firmware, package,
  workflow or build change. No local MCU build or new image qualification.
  The host runner can now block an unsafe restoration. The
  [implementation workflow](https://github.com/janhavelka/TMP11x/actions/runs/52504728238)
  covers the code commit. The handoff
  records the terminal result of the automatic push workflow for the
  exact final commit. No duplicate manual dispatch.
- **Physical.** NOT RUN. All 744 local entries in 210 acquisition manifests
  matched SHA-256. The 641 external entries were unavailable at the recorded
  locations. Original physical verdicts remain 139 PASS, 52 INCONCLUSIVE,
  18 FAIL and one BLOCKED. No port, grant, ledger, hold, image or capture
  was changed. No deferred stage was started.

For COM18 the read-only reproduction from the root uses the saved summaries.

```python
import json, sys
from pathlib import Path
sys.path.insert(0, "tools")
import hil_tmp11x_restoration as restoration

root = Path("docs/hil")
day = root / "2026-12-10-likal-coils-com18"
def summary(start):
    return next(day.glob(start + "-*/summary.json"))

unit = restoration.selected_unit(json.loads(summary("093250").read_bytes())["fixture"])
holds = restoration.outstanding(root, root, unit, "likal-coils-com18")
assert len(holds) == 1 and holds[0][0].name.startswith("093250-")
assert json.loads(summary("093338").read_bytes())["physical"] == "BLOCKED"
for start in ("093856", "093959"):
    restoration.verify_witness(root, restoration.digest(summary(start).read_bytes()), holds[0][1])
```

## Independent review

The implementation reviewer reproduced the six false passes and a
remaining inconsistency on retained routing. The evidence reviewer found
the contradictory settings and health cases, missing PDF inputs, a
parser test citation and remaining December 9–10 overclaims. The lead
reproduced the conflicts, added an inconsistent success status, checked
the archived summaries, corrected the narratives and reran the tests.
Both reviewers rechecked the changes. No blocking finding remained.
The final dry-run assertion separates the pass criterion from permission
to restore a coherent retained-routing failure.

The local handoff preserves the assignments, per-key
evidence, source digests, reproductions and original and rerun logs in
`%LOCALAPPDATA%\TMP11x\local-checks\20261229-corrections-4049323`.

## Independent recheck

The [recheck input](https://github.com/janhavelka/TMP11x/tree/7d060a3dc9267298bc4bd02f74b5188086898427)
was clean and synchronized on `main`. Three parallel reviewers revisited
the original decisions and [implementation diff](https://github.com/janhavelka/TMP11x/compare/4049323...7d060a3).
The lead reproduced the failures against that input. Re-extraction by
report, section and label matched the 412 assigned keys, their verdicts
and their original evidence. The 19 supporting runs remain separate.
This pass touched four design and four implementation rows. The other
248 and 156 rows respectively retain the earlier evidence. No verdict
changed. All twelve physical or vendor questions above remain open.
The historical sibling commits were still absent locally. The read-only
checks used clean TMP1x2 `04c73cd` and 24Cxx `c5e3f61`. The TMP1x2
license blob matched this repository.

| Source and verdict | Contradiction and correction | Evidence still needed |
|---|---|---|
| I135 · Narrow | After one reset write, 13 additional reply substitutions led to nine false passes and four failed comparisons followed by recovery. A changed desired pin or contradictory identity detail just before recovery also allowed writes. Both reset trials now require 7–255 reads and one write within the 256 dispatches in `OperationBudget`. The guards, ID and profile require at least seven reads in `Reset::run`. All 26 immediate contradictions and both later faults now block restoration. Coherent retained routing still fails comparison and permits restoration. The December 7 and stage 40 records now describe the December 5 profile as observed. | Stage 64 needs fresh replies, counts and independent reload evidence. The 14 historical summaries lack the full evidence for these checks. |
| D365 · Narrow | The THIGH marker trial accepted contradictory health, affected mask, trust and generation replies. Both trials now check two snapshots against the retained target, verification masks and uninitialized health. The final identity guard rechecks startup, trust, generation and detail. `hil_runner_marker` keeps the hold open in all four cases. The final guard rejected recovery with five writes recorded and no recovery command sent. | Stage 64 needs the original THIGH and the distinct marker observed on a witnessed unit. |
| D329 · Open | In `Direct.test_bad_evidence`, both direct actions dispatched after a compatible ID with OK and detail 4375. Both admitted adapters return zero detail on success. `run_direct` now requires it before dispatch. Both fake ports saw zero segment commands after correction. | Stage 64 still owns the physical segment checks above. |
| D348 · Narrow | A 1250 µs maximum spacing with 450 µs reads and 1450 µs maximum separation passed decoding. In a completed OK trace of at least two polls, the largest separation must fall between the largest spacing plus the shortest and longest reads. A 900 µs read also cannot fit 1450 µs separation at fixed 1000 µs spacing unless it came first. `decode_trace` now rejects both contradictions. All 204 archived extrema satisfy these bounds. | Stage 70 still needs independent timing and read-duration bounds. |
| D357 · Open | `trace_trial` exposed conflicting details on an overlapping poll, both clear masks on one read and impossible WORK_LIMIT counts. The decoder now compares full copies and checks every published READY against retained brackets, with the 97th indication recorded as the last read without a bracket. The 690-poll control passed. A real compiled-fixture overflow at 97 indications with 96 brackets stayed inconclusive. | Stage 70 needs independent conversion counts. Missing raw streams prevent full retrospective decoding. |
| I133 · Narrow | [December 7](../hil/2026-12-07-likal-coils-u2-com3/README.md#config-reads-near-the-predicted-end-of-conversion) used one multiplier across two spacings. The fitted fractions give 6.53 at 47–48 ms and 4.01 at 3 ms. Corrected the comparison, removed the eight-hour prediction and documented the runner's 1,000-interval summary limit in [testing](../testing.md#serial-acquisition-and-dry-run). | The fixture owner needs independent counts and timing for causal claims. |
| I79 · Narrow | The Windows recipes assumed local helpers and a 5.5.5 installation under `C:/esp`. Start in an activated ESP-IDF 5.5.5 PowerShell with Xtensa or RISC-V tools for the target. Ten Windows fixture commands and TMP116N protocol 2 passed on 1.1.0, with 19 reads and zero data writes for the latter. | No local MCU build or board test in this pass. |
| I173 · Drop | The board guide denied PROGRAM access for the entire runner. `hil_tmp11x_runner.main` routes `program-dispatch` and `program-finish` separately. Clarified ordinary serial refusal and reconfirmed all four S3 receipts. | A fixture owner must still supply the archive, enrollment and grants. |

### Independent challenges and reruns

Two fresh reviewers challenged the draft against the input and the diff.
The implementation review exposed gaps in the marker checks, the reset
dispatch ceiling and the longest-read check. The evidence review separated
the 13 immediate comparator faults from the two later ones and distinguished
the two snapshots from the final identity guard. The lead reproduced the
faults and corrected the runner, tests and report. On recheck, 255 reads
allowed a valid comparison and restoration. At 256 reads, the runner sent
no further mutation. Both reviewers found no remaining blocker.

The [verification record](#verification-record) gives the tool versions,
three repository checks, Ninja build, discovery, filters and isolated
build commands used again here. The first three scripts below replay
the input failures, the trace checks and the decision accounting. Use
the original checklist in `build/audit-corrections/` and the recheck
archive in its `recheck/` subdirectory. Run the two CTest lines with the
isolated build environment above.

```powershell
$a = 'build/audit-corrections/recheck'
python -B "$a/reproduce.py"
python -B "$a/trace-final.py"
python -B "$a/reconcile.py"
python -B "$a/evidence.py"
python -B "$a/history-recheck.py"
python -B "$a/historical-comparator.py"
python -B "$a/trace.py"
python -B "$a/admission.py"
python -B "$a/recipes.py"
python -B test/test_hil_serial_segment.py Direct.test_bad_evidence
python -B test/test_hil_campaigns.py .\build\host\tmp11x_cli_fixture.exe CampaignTests.test_addressed_reset_compares_the_initial_registers
python -B test/test_hil_marker.py .\build\host\tmp11x_cli_fixture.exe ResetMarkerTests.test_ambiguity_prevents_dependent_writes ResetMarkerTests.test_marker_recovery_rechecks_generation_before_dispatch ResetMarkerTests.test_witnessed_reload_and_guarded_restoration
python -B "$a/verify-report.py"
git diff --check 7d060a3
cmake -E chdir $build ctest -C Release --output-on-failure --no-tests=error -j 1 -R '^(hil_runner_program_serial|hil_runner_program_reset)$'
cmake -E chdir $build ctest -C Release --output-on-failure --no-tests=error -R '^hil_runner_program_reset$'
```

- **Negative cases.** The input failed 15 comparator and four marker
  cases, both direct segment cases and the trace regression. A first
  trace fix still accepted the impossible longest read. All six trace
  probes now reject the contradictions. The initial marker rerun
  blocked the write but failed a new assertion that expected an empty
  step list. The separate generation case now requires the failed
  `recover` entry, zero dispatches after reset and an open hold.
- **Native.** Discovery matched before and after at 90. The first
  requested filters passed 13/13 and 7/7. The third passed 9/10 with
  the new marker cases on the earlier runner, then 10/10 after the fix.
  The isolated parallel run passed 88/90 with all 1,775 tracked inputs
  verified, including the PDFs. It preceded the last reset and trace
  edits covered by the final third filter. `hil_runner_program_serial`
  and `hil_runner_program_reset` timed out at 120 seconds during
  concurrent testing. In sequence the first passed in 55.01 seconds
  and reset timed out again. Reset passed alone in 118.14 seconds
  under the same limit. All 90 passed across runs. The small local
  timing margin remains a reproducibility concern.
- **Repository checks.** All 79 stages, 14 pinned PDF hashes and six
  register maps passed. PowerShell stopped the first prompt regression
  command on unittest progress written to stderr. Capturing the two
  streams separately confirmed all three passed. Report links, row
  keys and the index entry matched.
- **Firmware and CI.** No core, adapter, firmware or build changes.
  No local MCU link or image qualification. All eight jobs passed in
  [CI for the runner changes](https://github.com/janhavelka/TMP11x/actions/runs/52514714836)
  at [c63a74a](https://github.com/janhavelka/TMP11x/commit/c63a74a89369b667371ccb50871685e08e728dd1).
  Both native jobs passed seven individual tests and the remaining 83.
  PROGRAM reset took 14.65 seconds on Clang and 9.71 seconds on GCC.
  The local handoff records the separate push workflow for the final report.
- **Physical.** NOT RUN. All 744 local entries in 210 manifests matched.
  The 641 external entries remain unavailable. The 65 December 5 gaps
  still span 135–168 ms with median 150 ms. The December 21 primary
  remains inconclusive at 799 µs against 500 µs with 0/20 admitted.
  The separate December 23 recount retained 116 passes, 70 cadence-only
  and 18 empty fits. COM18 still has one hold on 093250. Both restoration
  witnesses matched. The separate 093338 run remains BLOCKED.

The local handoff preserves the checklist, scripts, hashes, original
failures, reruns and CI records in
`%LOCALAPPDATA%\TMP11x\local-checks\20261229-reaudit-7d060a3`.
