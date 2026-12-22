# 76 — Classify responsibilities and identify justified reductions

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Library scope reduction**. Type: **software**.
Prerequisites: [75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/prompts/75_audit-chip-features.md).
Produces: `scope-inventory`.
Consumes: `chip-feature-audit`, `chip-test-map`, `firmware-consumer-proof`.

## Objective and boundaries

Start the [reduction promptset](SCOPE_REDUCTION.md) with an evidence-only
inventory. Test whether any product policy has entered the library or
its tooling. There is no deletion target. Do not refactor in this stage.

## Source audit

Read [CHIP_SCOPE](CHIP_SCOPE.md), the 75 baseline and actual installed
headers, sources, command table, examples, adapters, Python runner,
fixtures, tests, docs, CI and package lists. Trace real dependencies and
callers. Read peer code at pinned revisions and record any local changes.
Use the motor libraries only to illustrate where product procedures begin.

## Complete implementation work

1. Classify each component and every disputed symbol as chip behavior,
   required owner interface, optional adapter or test support, or application
   policy. Trace each capability to the matrix, consumer, CLI and tests.
   For generated or packaged content identify the source and shipping path.
2. Examine the distinction between programming state and durable storage,
   transfer budgets and scheduling, passive health and retry policy, ALERT
   state and alarm reactions, chip offset and calibration workflows. Inspect
   ProgramJournal, the per-unit HIL budget, restoration holds and boot
   witnesses for actual safety dependencies before proposing simplification.
3. For each candidate give path, symbol, caller, specific non-chip decision
   or duplication, risk, proposed keep, isolate, simplify or remove action,
   retained primitive, replacement test and migration impact. Retain needed
   guards even when complex. List absent product features as out of scope
   without adding stubs, interfaces or new hypothetical clients.
4. Quantify existing exports, package contents and dependencies using the
   74/75 baseline. Document what would become smaller or simpler and how
   to detect a regression. Record a justified empty change list when clean.

## Verification and exit criteria

Verify callers through source search plus compiled consumer or link
evidence. Compare the current SHA with 75 and refresh stale evidence before
using it. Unknown ownership, a possible downstream break or unresolved
safety dependency means retain and report. Every proposed cut needs an
explicit retained test and a falsifiable reason.

## Documentation and delegation

Write the inventory and ordered decisions in the report. Keep this
analysis out of the runtime package. Give 77 a bounded list and any
owner decisions still required. No edits to sibling repositories.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_76.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
