# 44 — Perform independent silicon/API/safety/consumer closure

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Package, CI and final review**. Type: **audit**.
Prerequisites: [31](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/31_failure-recovery.md), [32](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/32_variant-model-fixtures.md), [33](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/33_native-suite.md), [38](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/38_cli-device-operations.md), [39](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/39_python-hil-runner.md), [42](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/42_package-docs.md), [55](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/55_audit-42.md), [62](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/62_audit-56-58.md), [63](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/prompts/63_audit-59-61.md), [67](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/67_hil-runner-campaigns.md), [69](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/69_firmware-ready-trace.md), [75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/prompts/75_audit-chip-features.md), [78](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/prompts/78_audit-library-scope.md).
Produces: `final-audit`.
Consumes: `fault-closure`, `variant-fixtures`, `native-qualification`, `cli-complete`, `hil-runner`, `package-qualification`, `feature-ledger`, `audit-42`, `audit-56-58`, `audit-59-61`, `hil-runner-images`, `hil-runner-campaigns`, `ready-trace`, `chip-feature-audit`, `scope-audit`.

## Objective and boundaries

Re-read original prompts 1–43, 56–61, 66, 67, 69 and 71–78 in full using the [ordered index](README.md).
Retired prompts and their reports are read at the permalink commit the index
links; do not restore them to the tree. Perform a fresh, independent audit of the completed work. Close software
scope with precise evidence-based status by exact variant.

## Source audit

Trace original TI PDF register fields and side effects against actual production
source, literal tests and package consumers. Recheck TMP1x2 public naming and
ownership and the accepted TMP11x requirement matrix. Review stage 43 CI, the
exact-commit CI from stages 61 and 63 and any later CI-covered fix; stage 66's
image inventory, receipt import, grant interpretation and polling acceptance;
stage 67's campaigns; stage 69's READY trace and timing verdicts; the
findings of audits 62 and 63; and the stage 40, 41, 64, 70 and 79 physical
evidence with audits 54 and 65 when available. Keep absent
physical results explicit and conditional so software closure stays possible.
Review the [manual COM3 checks](START_HERE.md#manual-com3-hil-before-stage-44)
if performed after 78. Match each result to its tested revision and check
sensor and controller restoration separately. Record missing runs as NOT RUN.
Keep this review offline with respect to the board.
List the stage 34–36 adapter gates (hard callback wall time, post-fault
quiescence, first busy-bus clear waveform) as residual obligations if no
fixture recorded them. Release preparation and repository cleanup follow in
stage 68; tagging stays with the owner. Apply COMMON's separate evidence
gates to final qualification.

## Complete implementation work

Use subagents in parallel to inspect requirements coverage, implementation
correctness, edge cases, tests, scope, and code simplicity. Verify their findings
against the actual code, diff, original sources and tests independently of
earlier summaries. Fix every confirmed gap or bug within the original scope.
Prefer simple, readable corrections and remove unnecessary complexity.

- Reconcile the independent verdicts from 75 and 78 with the current
  [chip boundary](CHIP_SCOPE.md). Check the public consumer, per-model
  evidence and every retained or removed responsibility against real
  exports, tests and CLI routes. Require a regression test for each change.
  Carry forward the separate scope verdict from 78. Confirmed product
  coupling or unresolved safety of a cut prevents a clean scope PASS,
  even if review work is finished. Keep missing feature evidence visible.
  A historical implementation plan cannot override the current boundary.
- Review device ID/revision policy, TMP116 0x07 versus TMP117/TMP119 0x07, EEPROM lock/busy, the opt-in programming session and its endurance and traceability safeguards, general-call and ARA invalidation, adoption with zero writes, DATA_READY/ALERT destructive reads, threshold order, signed temperature arithmetic and 32-bit timing wrap.
- Reconcile the canonical FULL_COVERAGE evidence columns row-by-row for TMP116/TMP116N, TMP117/M/N and TMP119, including stage 36's P4 evidence or recorded limitation. Software/hardware suffix grades are not equivalent to individually measured accuracy qualifications. EEPROM traceability content and a readable ID do not establish calibrated system accuracy.
- Independently test failed/ambiguous I2C writes, late one-shot, staged config cancellation, simultaneous sensor instances, fresh sample claims, unsupported operation early refusal and exported package independence. Review actual API/CLI/Python parity, register-write-free observation startup and masked writable-field restoration; do not require restoration of consumed flags or unknown conversion history.
- Fix confirmed defects in their owner module with tests/docs, not by weakening error checks. Keep unresolved silicon contradictions and missing hardware/SDK/CI evidence explicit.
- If fixes change inputs covered by the completed CI checkpoint, execute stage 43's checkpoint procedure for the resulting SHA within this stage. Record its terminal CI result or precise BLOCKED status before closing the final report; an older green run does not validate changed source.
- Produce the single final report `docs/reports/prompt_44.md`, exact reproducible build/consumer instructions, git SHA/upstream verification and a prioritized finite list of residual obligations. Do not create a fictitious release tag or claim that TMP119 was electrically tested because TMP117 passed.

- Reconcile every R/F/X identifier and stage 5 split row against code, executing tests or its explicit integration/evidence disposition. Check every register bit/reset domain, pointer hole, full-profile replay, all timing/routing combinations, exact-grade conditions and excluded-family negative cases.
- Independently challenge source-unknown behaviors: no fake-derived proof of byte latching, conversion restart, atomic multi-register updates or offset/comparator ordering. Audit both sides of retained vendor conflicts and bound all claims to applicable source/fixture evidence. An intentional exclusion is visible scope, not a missing row or silent successful no-op.

## Verification and exit criteria

Repeat required verification and continue until the implementation satisfies
the original prompts. Run the affected focused and integrated software tests
and docs/package checks. Report the six canonical FULL_COVERAGE evidence columns
separately, with the exact SHA for remote CI. Overall status remains PARTIAL if
required physical or model evidence remains unavailable.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [EVIDENCE.md](EVIDENCE.md),
[VERIFICATION.md](VERIFICATION.md), [DELEGATION.md](DELEGATION.md) and
[SOURCE_MAP.md](SOURCE_MAP.md) for the relevant code and sources. The lead owns
shared API/architecture, integration, progress and Git; delegate only disjoint
read-only audits, feature tests or implementation under frozen interfaces.
Update public Doxygen and affected guides in the same stage as source changes.
Do not run sibling suites. Follow COMMON for remote-CI dispatch/poll/wait policy; preserve automatic triggers.

## Checkpoint and report

For each closed software unit, run appropriate focused local checks; inspect
both working and staged diffs; record actual commands, versions, commit and
PASS/FAIL/NOT RUN/BLOCKED. Finish with a concise report in
`docs/reports/prompt_44.md` covering audit findings, fixes made, and final
verification results. Include sources, owned artifacts, named test cases and
open evidence gates. Update
`docs/prompts/PROGRESS.md`, commit and sync verified meaningful work on the existing checked-out branch
when authenticated upstream is configured, and verify synchronization. Keep
missing physical/SDK evidence explicit; never claim tests not run.
