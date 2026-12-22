# 71 — Map every chip function to a public operation and a test

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Chip feature qualification**. Type: **software**.
Prerequisites: [33](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/33_native-suite.md), [42](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/42_package-docs.md), [63](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/prompts/63_audit-59-61.md), [69](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/69_firmware-ready-trace.md).
Produces: `chip-test-map`.
Consumes: `register-ledger`, `feature-ledger`, `native-qualification`, `full-feature-contract`, `consumer-integration`, `audit-59-61`, `ready-trace`.

## Objective and boundaries

Establish the baseline for both promptsets before changing behavior. Include
TMP116, TMP116N, TMP117, TMP117M, TMP117N and TMP119. Use the existing
ledger and coverage tables. Do not start a parallel requirements database.

## Source audit

Compare [FULL_COVERAGE](FULL_COVERAGE.md), the pinned TI pages, both
[register files](../registers/), [variants](../variants.md) and
[coverage](../feature-coverage.md) with public headers, implementation,
registered CTest cases, CLI dispatch, runner selections and image classes.
Follow a real call in each family. Recheck the latest physical records and
the differences between shipped and current code.

## Complete implementation work

1. Reconcile R01–R18, F01–F21 and X01–X08 and every finer ledger row
   in both directions. Inspect every documented field, transition, side
   effect, interface transaction and restriction for missing requirements.
   Map every public operation and command back to a requirement or flag it
   for 76. Split rows for model, grade, reset or access differences.
2. For each model record applicability, source page, operation and path,
   executable test and command, failure/refusal case, CLI spelling and
   runner route with image prerequisites. Identify integration-only
   conditions, genuine exclusions and unresolved facts with reasons.
   Shared evidence must name all covered models and actually exercise them.
3. Classify gaps by owner. Assign device behavior and native tests to 72,
   CLI, runner and firmware to 73, package consumers to 74, measurements
   to 34/35/40/64/70/79 as applicable and policy candidates to 76. Record
   the smallest failing example and observable acceptance for each gap.
   Preserve the six evidence columns even when only a bench test can decide.

## Verification and exit criteria

Run both register ledger checks and the promptset checks. Compare test
names with CTest discovery and inspect assertions behind representative
positive, negative and interrupted paths. A help entry alone cannot close
a row. Finish when every gap has an owner and no field, refusal, public
operation or model is unclassified. Missing software remains visible for 72–74.

## Documentation and delegation

Update the existing matrix and report with coverage counts by model and
an ordered gap list. Have a second reader check the TMP116 0x07 split and
the boundary between X01–X04 and the exclusions.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_71.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
