# 65 — Audit nonvolatile and bus-wide physical evidence (prompt 64)

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Independent review**. Type: **audit**.
Prerequisites: [64](64_hil-nonvolatile-bus.md).
Produces: `audit-64`.
Consumes: `nonvolatile-hil-record`.

## Objective and boundaries

Re-read original prompt 64 in full and perform a fresh, independent audit
of its physical evidence. Requires actual stage 64 results; final closure
can proceed while this audit is blocked.

## Source audit

Check grants against the campaigns run, transcripts and counter snapshots
against the claims, restoration of the original defaults, cycle counts and
the ledger updates for each resolved unknown.

## Complete implementation work

Use subagents in parallel to inspect requirements coverage, evidence
correctness, edge cases, scope and simplicity. Verify their findings
against the actual transcripts and code. Fix every confirmed gap within the
original scope and update affected documentation.

## Verification and exit criteria

Repeat the required verification from prompt 64 where evidence allows.
Record any blocked check with the specific missing evidence.

## Documentation and delegation

Use [DELEGATION.md](DELEGATION.md) for disjoint, read-only reviewer briefs.
The lead reconciles findings, makes scoped fixes, and owns all Git changes.

## Checkpoint and report

Finish with a concise report in `docs/reports/prompt_65.md` covering audit
findings, fixes made, and final verification results. Follow COMMON for the
report index, progress and commit checkpoint.
