# Audit findings on main

29 December 2026 · [Reviewed tree](https://github.com/janhavelka/TMP11x/tree/892a93e6860fd40fea9ed7df681dae932b791717) · [Corrections](https://github.com/janhavelka/TMP11x/commit/ad244f1)

**No unresolved driver defect was confirmed from the recorded findings.**
The strongest remaining concerns are the COM18 verification hold, adapter
timing after faults, and limits on what the physical trials establish.
The [December 25 functional audit](../functional-audit-2026-12-25.md)
reported no individual defects. Its 47 selected native tests support only
the paths reviewed. The driver, adapters and tests did not change between
its input `2e9861a` and this review's input.

## What to keep open

| Issue | What the evidence supports | What would resolve it |
|---|---|---|
| [COM18 run 093250](../hil/2026-12-10-likal-coils-com18/README.md#reset-command-defect) | The runner stopped after MCU reset and left CYCLE changed. The next run refused the baseline. The helper restored it, and both 093856 and 093959 qualify as archive witnesses. The original hold still exists. | An authorized live readback on a boot with zero writes, matched to the published preimage and witness. No ongoing sensor fault can be inferred. |
| [Arduino](prompt_34.md#clear-and-completion-evidence) and [native IDF](prompt_35.md#target-check) | Both reserve recovery time. S2/S3 skip the generic clear-completion loop. Caller-buffer isolation and an idle sample cannot prove a final STOP or a hard callback bound. | Bound cumulative SDK waits and scheduling, then measure controller and bus behavior after faults. Check P4 first-clear behavior independently. |
| [READY timing](../hil/2026-12-21-likal-coils-u2-com3/README.md#results) | The primary IDF capture reached 799 µs against 500 µs. No repetitions were admitted. A read/set race is plausible. The records lack an independent conversion count. | Preserve the frozen result. The [December 23 schedules](../hil/2026-12-23-likal-coils-u2-com3/timing.md) qualify their own builds. Separate measurement of conversions and read timing is needed for causal claims. |
| [Physical coverage](../feature-coverage.md#ordered-gaps) | One confirmed TMP117 DRV supplies most evidence. COM18 has a compatible ID only. Hardware evidence for the other models, ALERT pin, byte coherence, calibrated accuracy, power transitions, scratch, programming and bus-wide operations remains incomplete. | Use the applicable fixture, instrumentation and authorizations for each unperformed case. Keep host and bench verdicts separate. |
| [Silicon questions](../open-questions.md) | Source conflicts remain for startup, some defaults and behavior at conversion, reset and EEPROM boundaries. | Retain conservative behavior until exact-part evidence settles each question. |

## Individual decisions

| Review | Closed or covered | Narrowed | Dropped | Open |
|---|---:|---:|---:|---:|
| [Design, silicon and follow-ups](audit-design.md) | 149 | 91 | 2 | 10 |
| [Implementation, adapters and fixtures](audit-implementation.md) | 122 | 31 | 5 | 2 |
| **412 decisions** | **271** | **122** | **7** | **12** |

The counts include findings, proposals and checks of earlier conclusions.
A single defect can recur in several reviews. Compound claims are split
when their evidence differs. **Closed** covers correct behavior, fixed
defects and corrected plans. **Narrow** retains the supported part of an
overstatement or a historical claim with limited applicability. **Drop**
rejects an unsupported claim or remedy. **Open** identifies a specific
unresolved result. Narrowed findings can still carry physical limits.
The [run table](audit-implementation.md#failed-and-blocked-physical-runs)
supplies evidence and is excluded from the counts.

The [design review](audit-design.md) covers the 68 original IDs, both
follow-ups, earlier preparation and handoff tables, all four model audits,
the commissioning extension and the later timing and planning reviews.
The [implementation review](audit-implementation.md) covers all 16
completed audit stages and the three active reports. Stage 65 has no
completed audit. The [69/70 summary](audit-design.md#timing-and-chip-planning)
retains grouped conclusions for two passes, without the 21 original
submissions. Those claims were checked at the level preserved in Git.

## Seven claims or recommendations to drop

| Source | Rejected assertion | Reason |
|---|---|---|
| [TOOL-6](audit-design.md#tooling-and-hil) | Reduce P4 to a link-only check and consolidate coexistence testing because the suite is too large. | Routed and paired consumers exercise different paths. The narrower version-check recommendation was sound. |
| [TMP117 reset domain](audit-design.md#per-chip-coverage-reviews) | Addressed reset guarantees every relock and reload effect of power-on reset. | Those reset paths have different evidence. Read back the guard and relevant fields. |
| [35/52](prompt_35.md#target-check) | Each S2/S3 clear polls for up to 51 ticks. | The target loop predicate returns false. The budget reserves that time. |
| [40](prompt_40.md#not-run-and-open-gates) | Querying settings and the latest sample requires writes. | Both are passive. An empty cache can produce a refusal. |
| [40](prompt_40.md#results) | Polls occurred every 125 ms. | 125 ms was the requested sleep. The observed median gap was 150 ms. |
| [40](audit-implementation.md#adapters-and-physical-evidence) | A TMP112 would have returned a different register value. | The fixture measured only the installed chip. The owner and BOM identify the unit. |
| [63/75](../accepted-images.json) | No PROGRAM image is listed. | The reviewed inventory contains four S3 PROGRAM receipts. Physical authorization remains separate. |

## Corrections to the current record

- The [S2/S3 calculation](prompt_35.md#target-check) now identifies the
  51 ticks per clear as an admission reserve. The NACK wait is separate.
- The [December 5 report](prompt_40.md#results) now distinguishes the
  125 ms requested sleep from measured 135–168 ms poll spacing. It also
  identifies which operations write data and how the fitted part was
  confirmed. The flag immediately before TEMP remains unknown.
- The [operator guide](../testing.md#program-operator-commands) and
  [firmware guide](../firmware-cli-handoff.md#reviewed-v2-applications)
  now acknowledge four S3 PROGRAM receipts. They do not authorize a unit,
  replace the flash archive or admit these profiles to ordinary serial runs.
- [Reproduction commands](../feature-coverage.md#coverage-by-model) use
  the current library version, a tested Windows fixture path and a working
  directory change compatible with the project's CMake minimum.

## Verification

Windows Release builds used CMake 4.2.1, Ninja and MinGW GCC 15.2.
Each of the 90 registered tests passed at least once with each interpreter.
Both initial runs required follow-up.

| Python | First run | Follow-up |
|---|---|---|
| 3.13.12 | 85/90 at `-j 3`. Four ledger refusals and one 120 s timeout. | All five passed with `--rerun-failed -j 1`. |
| 3.12.10 | 86/90 at `-j 2`. Four PROGRAM suites failed again serially. | Rebuilt both fixtures from the reviewed sources outside the synced folder. The first exported copy lacked Git revision metadata. With `git rev-parse HEAD` available, all four passed serially. |

A diagnostic run found a second hard link to a simulated ledger in
`.tmp.driveupload`. The [ledger check](../../tools/hil_tmp11x_budget.py)
requires a single link. The isolated rerun preserved that check, the
[owner check](../../tools/hil_tmp11x_owner.py) and the original timeouts.

The following commands reproduce the 3.12.10 checks from a local Git
checkout with that interpreter on PATH. Use a separate build directory
and `-j 3` for the first 3.13.12 run.

```sh
cmake -S . -B build/audit312 -G Ninja -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/audit312 --parallel 4
ctest --test-dir build/audit312 -C Release --output-on-failure --no-tests=error -j 2
ctest --test-dir build/audit312 -C Release --output-on-failure --no-tests=error -j 1 -R '^hil_runner_program(_pair|_restart|_reset_cli)?$'
```

The promptset checker passed for 79 stages and its 47 regressions passed.
The reference checker verified 14 PDFs and its nine regressions passed.
The register checker passed for all six models. The corrected Windows
TMP116N fixture recipe returned 19 reads and zero data writes.
Each ID in the four numbered tables (68, 42, 17 and 24 entries) maps
to one decision row. The archive paths in Git, local links and table
totals were checked separately.

```sh
python -B scripts/check_promptset.py
python -B scripts/test_check_promptset.py
python -B scripts/check_references.py
python -B scripts/test_check_references.py
python -B tools/check_register_ledger.py
git diff --check
```

Recounted the `physical` field for all 210 manifest-backed summaries.
There were 139 PASS, 18 FAIL, 52 INCONCLUSIVE and one BLOCKED. All 744
local digest entries matched. The 641 external entries were unavailable
at the recorded locations. Claims relying on those raw streams remain
limited to the committed summaries and analyses. No hardware operation,
firmware upload, new target build or manual CI dispatch was performed.
