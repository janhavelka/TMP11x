# 75 — Audit chip feature completeness and test fidelity

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Chip feature qualification**. Type: **audit**.
Prerequisites: [74](https://github.com/janhavelka/TMP11x/blob/d53594fab672f879976bb0db12a18c3f7fbe2a37/docs/prompts/74_firmware-consumer.md).
Produces: `chip-feature-audit`.
Consumes: `chip-test-map`, `chip-operation-tests`, `chip-test-routes`, `firmware-consumer-proof`.

## Objective and boundaries

Independently audit stages 71–74. Establish a reproducible baseline for
scope reduction. Do not let a missing fixture erase software obligations.

## Source audit

Read the four prompts and their reports, exact TI pages and all R/F/X
and split rows. Inspect final source, exported headers, CLI, firmware
receipts, tests and raw evidence behind selected claims. Verify actual CI
coverage and any SDK or fixture limitation independently.

## Complete implementation work

Run independent reviewers in parallel. Assign one silicon and denial
coverage, one CLI, fault traces and opt-in safety, and one installed
consumer and scope. Check every model and field against tests, then work
backwards from the public API, commands and runner routes. Challenge any
unexplained omission, unreachable command, invented guarantee, vacuous
assertion, unbounded loop or dependency on a product.

Reproduce findings. Fix confirmed in-scope defects with tests at the owner
and repeat affected checks. Preserve each unverified physical statement.
Freeze the reviewed SHA, executable and denied cases, consumer builds,
CLI transcripts, package contents, safety properties and remaining gaps
as the comparison set for 76. Include later checks that must be repeated
if a change invalidates this evidence.

## Verification and exit criteria

Repeat the host suite and package and integration checks affected by
findings. Apply the CI policy in COMMON. Software cannot pass with an
unowned or untested supported action. Separate review completion, actual
software verdicts and model-specific physical gaps. Missing reviewers
leave the gate open.

## Documentation and delegation

Record each independent finding, disposition, fixing revision and
rerun. Update the matrix and hand off the protected comparison set. End
the feature-only invocation here.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_75.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
