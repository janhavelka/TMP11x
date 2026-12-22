# 78 — Independently verify the reduced library and feature parity

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Library scope reduction**. Type: **audit**.
Prerequisites: [77](https://github.com/janhavelka/TMP11x/blob/adab89e2d510238b909ab39976a57a203f871179/docs/prompts/77_reduce-library-scope.md).
Produces: `scope-audit`.
Consumes: `scope-inventory`, `scope-reduction`, `chip-feature-audit`, `firmware-consumer-proof`.

## Objective and boundaries

Audit 76–77 against the 75 baseline, including the no-change case. Check
both for excess product behavior and for chip capabilities lost during
reduction. End the reduction-only invocation here.

## Source audit

Read both prompts, inventory, decisions, comparison set and actual diff
from the reviewed baseline. Inspect public and private code, example
owners, help and transcripts, package contents, tests and the owner guide.
Validate any claimed absence using the current source and dependency graph.

## Complete implementation work

Use independent parallel reviewers for runtime and consumer ownership,
for six-model feature and CLI parity, and for destructive-operation safety
and evidence integrity. Challenge retained complexity and rejected cuts as
well as removals. Check for policy moved into examples or scripts, shared
state between instances, background retries, hidden writes, a second bus
path and dependencies visible only to an installed consumer.

Reconcile each decision with its original reason. Compare reachable
operations, statuses, registered tests, independent assertions, negative
traces, command grammar, exported files, dependencies and measured sizes.
Fix confirmed regressions and repeat affected checks. Report specifically
whether upper firmware can still choose settings, scheduling, storage,
routing, recovery and fault reactions through supported primitives.

## Verification and exit criteria

Run full native, compiled CLI and offline runner tests, package and
relocation checks and affected target builds. Apply COMMON for CI. Reject
weaker guards, missing dispositions, unsupported equivalence claims and
hidden test removals. A smaller binary alone cannot pass the audit.
Document missing measurements and any pending incompatible change. A
missing reviewer leaves this stage open.

Report scope conformance separately from audit completion. A no-change
PASS requires positive evidence for each retention. Mark residual product
policy or an unverified migration PARTIAL or BLOCKED with path, consumer,
migration owner and next test. Keep independent work eligible.

## Documentation and delegation

Record independent findings and fixes, retained interface and test
inventory, justified size changes or no-change result, and exact evidence
for stage 44. If any earlier physical result became stale, identify the
affected image and unperformed retest without starting it.
Point the operator to the [manual COM3 checks](START_HERE.md#manual-com3-hil-before-stage-44)
before 44. Identify eligible images and any missing receipts.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_78.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
