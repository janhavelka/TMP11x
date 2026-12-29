# Apply the remaining audit corrections in one pass

Execute this prompt as lead engineer in the TMP11x repository. Spawn
subagents, implement verified corrections, test the integrated result,
audit your own work and obtain an independent review before finishing.
Stop at the handoff below. This is a standalone maintenance task outside
the numbered queue.

The review confirmed no outstanding driver defect at its baseline.
Fix every reproducible software, test or documentation issue within the
reviewed scope. Where only physical evidence is missing, keep the question
open and name the evidence needed. A fully verified pass can leave the
driver unchanged.

## Establish the baseline

1. Follow [AGENTS.md](../../AGENTS.md), [START_HERE](START_HERE.md),
   [COMMON](COMMON.md), [DELEGATION](DELEGATION.md), [CHIP_SCOPE](CHIP_SCOPE.md)
   and [VERIFICATION](VERIFICATION.md). Read [progress](PROGRESS.md),
   [handoffs](HANDOFFS.md#physical-retests) and the [CI workflow](../../.github/workflows/ci.yml).
   Inspect status, branch, HEAD, remotes and upstream. Fetch and check both
   directions before editing. Fast-forward only when safe. Keep the existing
   branch, preserve concurrent work and leave sibling repositories read-only.
   Record the starting SHA after synchronization and the initial dirty paths.
2. Read the [triage](../reports/audit-triage.md), [design decisions](../reports/audit-design.md)
   and [implementation decisions](../reports/audit-implementation.md).
   Inspect `git show ad244f1` for corrections already made and compare
   `git diff --stat 4e18df2..HEAD` for later changes. Use [history](../development-history.md)
   and the recorded permalinks for retired sources. Never restore retired files.
3. This task is offline with respect to devices. Do not open a port, upload,
   scan, reset, change a device, edit a grant or clear a hold. Use host fixtures
   and saved evidence only. Do not start a deferred stage, change the queue,
   mark stages complete, bump versions, tag or release.

## Divide the work

Spawn three parallel reviewers with the same input SHA and this prompt.
Give each the indicated rows, files, contracts and acceptance checks below.
Tell each agent to perform only its brief, skip the lead instructions and
spawn no further agents. Use read-only review by default. If delegating
implementation, assign exclusive file lists and separate ignored build
directories. Only the lead edits shared contracts, integrates changes and
performs Git mutations.
Reviewers return findings to the lead for `docs/reports/audit-corrections.md`.
Require the source row, exact file and symbol or line, expected and actual
result, reproduction, proposed correction and residual uncertainty.

| Reviewer | Work | Additional contracts |
|---|---|---|
| A | Silicon, core, reset and EEPROM behavior | [SILICON](SILICON.md), [ENGINEERING](ENGINEERING.md), [FULL_COVERAGE](FULL_COVERAGE.md), [reference manifest](../reference/manifest.json) |
| B | Adapters, SDK waits, firmware evidence and READY timing | [CONVENTIONS](CONVENTIONS.md), [board guide](../board-integration.md), [firmware handoff](../firmware-cli-handoff.md) |
| C | Runner, restoration, grants, receipts, CLI and reproduction commands | [CLI contract](CLI_CONTRACT.md), [testing](../testing.md), [image inventory](../accepted-images.json) |

The lead owns cross-cutting and planning rows. Reconcile every decision
using report, section and row label as the key. The baseline has 252 design
and 160 implementation decisions. Exclude the 19 supporting run rows.
Extract table rows whose second cell is exactly `Closed`, `Narrow`, `Drop`
or `Open`. Assign each key to one reviewer or the lead. Keep the checklist
under `build/audit-corrections/` with the owner, disposition and evidence
for each row. Reject missing or duplicate keys before handoff. Recount
if the reports changed and explain discrepancies. Do not reconstruct the
21 missing submissions behind the grouped 69/70 summary.

- **12 Open** — Give each named row below its own outcome, even when two
  rows share a test. Separate what software can establish from evidence
  still owed by a fixture or vendor.
- **122 Narrow** — Check the retained claim against its current owner and
  tests. Correct any remaining overstatement in active guidance or behavior.
- **7 Drop** — Check the rejected assertions below for recurrence. Do not
  implement a rejected remedy.
- **271 Closed** — Check for later changes to the cited evidence or affected
  paths. Reopen only on concrete contradictory evidence. Reuse unchanged
  proof and report exceptions. Preserve the dated review as a baseline.

## Check each of the twelve open rows

Use the [chip test map](../feature-coverage.md#ordered-gaps), especially
items 12–16. Verify claims against actual source, registered tests and
exact-part tables. Cite PDF revision, page and table where relevant.
Preserve contradictions in [open questions](../open-questions.md).

| Reviewer and source row | Offline acceptance and remaining evidence |
|---|---|
| A · BEH-10 | Recheck SBOS740A p. 14 against the TMP117 and TMP119 comparison wording. Check `averaging_blocks_cpp`. Keep TMP116 block-end comparison labeled as inference without exact-part evidence. |
| A · C11 | Check `DeviceEvidence.cpp` and `alert_comparator_cpp` for CONFIG versus TEMP clears, retained events and therm HIGH. Separate shutdown retention, conversion correlation and pin behavior. Record the TMP116 stimulus and independent observation needed in [79](deferred/79_hil-reversible.md) after [40](deferred/40_hil-readonly.md). |
| A · 116 · Transition and coherence | Trace `Apply.cpp` and `Acquisition.cpp` through same-value settings, shutdown, baseline, trigger and READY. Reject MOD-only freshness. One combined read cannot prove byte coherence. Specify the aligned update and distinguishable words needed in 79. |
| A · T117-G4 | Check short and late transfers in `RegisterTransport.cpp`, `configuration_jobs_cpp` and `measurement_jobs_cpp`. Preserve dirty state after possible writes and flag uncertainty after interrupted reads. Keep partial hardware commit and byte latching unresolved without independent evidence. |
| A · 56.1 | Check `Programming.cpp` and `programming_cpp` for shutdown, lock/busy guards, timeout after dispatch, retained uncertainty and verified reload. Keep continuous-start programming refused while live unlocked CONFIG effects remain unknown. No guaranteed maximum follows from a typical wait. |
| A · 64.1 | Check [reset policy](../eeprom-and-reset-policy.md), BUSY bracketing and refused routes. A clear first poll supplies only an upper bound. Leave the 0x0000 relock and unlocked-CONFIG experiments to [64](deferred/64_hil-nonvolatile-bus.md). Do not add a raw escape or bench script. |
| C · 64.2 | Check `hil_tmp11x_segment.py`, `hil_runner_serial_segment` and `hil_runner_segment`. Separate direct S3 admission from synthetic multi-device cases. Test invalid selection before port open, contradictory identity evidence before segment dispatch and indeterminate ARA results. Record missing mux, responder, wiring and grant evidence for 64. [65](deferred/65_audit-64.md) needs actual 64 evidence. |
| B · TOOL-5 | Recalculate tick truncation, overflow caps, remaining budget after routing and staging, cumulative waits and fault recovery in `WireTransport.h` and `IdfTransport.h`. Test just below and at admission. Record the actual SDK, kernel, target and tick rate. Keep a reserve distinct from a measured deadline. |
| B · 34/35/52 · Terminal hardware state and latency | Check `BusFrames.h`, private buffer lifetime, early refusal, post-dispatch retirement and the ARA exception. Cover selector faults and failed or late reads followed by another request. Hard latency and final STOP need finite bounds and synchronized captures under [34](deferred/34_arduino-examples.md) and [35](deferred/35_idf-examples.md). Track the [P4](../board-integration.md#esp32-p4-shared-bus-example) first-clear waveform separately. |
| B · General loss rate unknown | Recheck `hil_tmp11x_trace.py`, `hil_runner_campaigns` and `hil_runner_trace_sweep`. Separate observed READY events, inferred counts, aliasing and exhausted fits. Report the denominator, gap assumptions, phase coverage and censored cases where available. Do not infer universal loss rates or causation from overlapping reads. |
| B · Per-build timing and memory margins | Preserve [December 21](../hil/2026-12-21-likal-coils-u2-com3/README.md#results) at 799 µs versus 500 µs, zero of 20 admitted, timing inconclusive. Compare the [December 23 traces](../hil/2026-12-23-likal-coils-u2-com3/timing-traces.csv) separately. Check all 204 schedules, 116 passes, 70 cadence-only and 18 empty fits. Record RAM evidence by image or mark it unavailable. Leave missing bounds with [70](deferred/70_hil-ready-timing.md). |
| C · COM18 · Release original hold | Check the [archive](../hil/2026-12-10-likal-coils-com18/README.md#reset-command-defect) as described below. Witnesses establish earlier restoration. Preserve the hold pending authorized live verification on a zero-write boot. |

For COM18 use [the restoration helpers](../../tools/hil_tmp11x_restoration.py)
read-only. Let `root` be `Path("docs/hil")`. Pass the 093250 summary's
`fixture` to `selected_unit`. Check `outstanding(root, root, unit, "likal-coils-com18")`
for the single baseline hold on 093250. Check the separate 093338 summary
for `physical=BLOCKED`. For 093856 and 093959, call
`verify_witness(root, digest(path.read_bytes()), record)` with each
summary path and the 093250 hold record. Check the unit, preimage and
shadows. Investigate later evidence if the result differs.

## Check the seven rejected claims and related corrections

1. Retain the P4 routed and paired paths and distinct consumer tests.
   Check that the version wrapper delegates to the generator.
2. Keep POR, general call and addressed reset effects distinct. Do not
   infer relock or complete reload from command success. Keep issuance,
   comparator reset and the THIGH marker separate.
3. Verify the [S2/S3 source analysis](../reports/prompt_35.md#target-check).
   The 51 ticks per clear are an admission reserve. Check the NACK wait and
   P4 implementation separately before changing any budget.
4. Verify passive `settings` and `latest`, including an empty cache.
   Continuous `read --fresh` requires managed state and no data writes.
5. Recompute the 65 gaps from the [December 5 run](../hil/2026-12-05-likal-coils-u2-com3/154646-202106fd601b/summary.json).
   Convert `at` in `results.poll.polls` to integers and subtract each
   timestamp from the next.
   Expect 135–168 ms, median 150 ms, for requested 125 ms sleeps.
6. Remove unsupported predictions about TMP112 responses from active guidance.
   ID `0x0117` is compatible with TMP117/M/N and TMP119. Use the BOM for
   exact selection. Keep the pre-TEMP READY state unobserved on that run.
7. Recount the four baseline S3 receipts for `program` and `program-reset`
   across Arduino and IDF at 100 kHz. Check profile isolation
   and archive requirements in `hil_tmp11x_program_serial.py`. A receipt
   supplies no grant. Keep ordinary serial admission separate.

Also verify the [TMP116N fixture recipe](../feature-coverage.md#coverage-by-model)
against `library.json` and the built CLI. Expect 19 reads and zero data
writes for the baseline. Check Windows paths and CMake 3.16 compatibility
in user instructions. Recheck affected manifest digests without editing
captures. Distinguish unavailable raw streams from checked summaries.
Preserve every original verdict.

## Implement and verify

Reproduce each reported problem yourself. For a behavior defect, show a failing
focused regression on the input, fix the smallest existing owner, then show
the same test passing. Add a missing assertion only for a concrete uncovered
contract. Register new tests in CMake. For a documentation defect, cite the
contradiction and verify the corrected command or statement. Update affected
public Doxygen, examples, contracts, coverage and guides together. If existing
behavior and evidence already agree, record that and leave the code alone.

Preserve the C++17 core, bus-silent lifecycle, bounded owner-driven I/O,
model gates, explicit opt-in operations, offset ownership, health accounting,
grant checks, ledgers and restoration holds. On TMP116/N, `0x07` is EEPROM
and addressed reset is unavailable. Keep ordinary operations free of
EEPROM writes, unlocks and bus-wide commands. Never loosen a test, change a
frozen threshold, synthesize a hardware result or retry an uncertain write.

Run from the root with a matching toolchain. Use the [host guide](../testing.md#host-suite)
for generator selection and CTest 3.16 options. Check discovery against
the affected suites before relying on a filtered run.

```sh
python -B scripts/check_promptset.py
python -B scripts/check_references.py
python -B tools/check_register_ledger.py
cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel 4
cmake -E chdir build/host ctest -N -C Release
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R '^(averaging_blocks|alert_comparator|apply|acquisition|register_transport|configuration_jobs|measurement_jobs|programming|reset|unverified_reset|reset_outcomes|general_call|alert_response)_cpp$'
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R '^(arduino_adapter_cpp|idf_adapter_cpp|shared_bus_cpp|cli_operations_cpp|cli_trace_cpp|version_sync|package_consumers)$'
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R '^(hil_runner_(segment|serial_segment|serial|campaigns|trace_sweep|marker|trial|program_serial|fixture)|firmware_image_regressions)$'
git diff --check
```

With the reviewed baseline these filters select 13, 7 and 10 tests.
If sync software adds a hard link to a simulated ledger, use the
[host guide](../testing.md#host-suite) and preserve both test outcomes.
Run affected negative tests and the full host suite for behavior changes.
Run the matching checker regressions when changing validation or ledger
facts. For firmware changes, repeat affected full links and image checks
from CI. On Windows use `scripts/pio.cmd`. Report unavailable inputs and
continue independent work. Apply the repository's impact-based CI rule
to this unnumbered task. For major changes verify terminal results for
the exact final SHA. Preserve automatic triggers.

## Audit the result and hand off

1. Draft the report before review. Inspect the complete diff against the
   input SHA, including new files. Trace each fix through callers and
   failure paths. Recount the checklist, check references and compare
   discovered tests before and after. Confirm no safety guard, historical
   verdict or model coverage was lost.
2. Spawn fresh parallel read-only reviewers independent of the authors.
   Have one challenge implementation, safety and negative cases and another
   check evidence, claims, commands and scope against the actual diff.
   Give them the input SHA, final diff and logs. Verify findings directly,
   fix confirmed issues, rerun affected checks and have changed paths
   reviewed again. If parallel review is unavailable, report it as BLOCKED.
3. Finalize `docs/reports/audit-corrections.md` and link it from
   [the report index](../reports/index.md). Give one row per open item
   and per changed or disputed decision. Record source key, verdict, proof,
   fix or reason for no change, test result, remaining evidence and owner.
   Summarize unchanged counts by report. Preserve the checklist and unique
   logs outside the checkout and give their location in the local handoff.
   Include the input SHA, independent findings and dispositions, exact
   commands, tool versions, failures and reruns.
   Separate native, firmware, CI and physical results. Identify stale
   downstream evidence. Update existing guidance only where facts changed.
4. Run `git diff --cached --check` after staging only your own verified
   changes. Commit and push meaningful chunks on the existing branch per
   AGENTS. Confirm upstream equality or report any unsynced commit and
   cause. Give the resulting SHA, report link and exact evidence still
   needed. Stop here even if hardware remains unqualified.
