# 65 — Audit nonvolatile and bus-wide physical evidence (prompt 64)

Apply [COMMON.md](../COMMON.md) and root [AGENTS.md](../../../AGENTS.md). Phase: **Independent review**. Type: **audit**.
Prerequisites: [64](64_hil-nonvolatile-bus.md).
Produces: `audit-64`.
Consumes: `nonvolatile-hil-record`.

## Objective and boundaries

Re-read original prompt 64 in full and perform a fresh, independent audit
of its physical evidence. Requires actual stage 64 results; final closure
can proceed while this audit is blocked. The audit does not spend another
programming cycle by default.

## Source audit

Check grants against the campaigns run, transcripts and counter snapshots
against the claims, ledger reservations against observed writes,
restoration of the original stored defaults after the second reload, and
the ledger fixture observations for each investigated unknown.

## Complete implementation work

Use subagents in parallel to inspect requirements coverage, evidence
correctness, edge cases, scope and simplicity. Reanalyze offline from raw
transcripts, digests, identities, preimages, ledger reservations, observed
writes and post-reload comparisons. Mark each assertion supported,
contradicted or unmeasured. A physical rerun is never the default; it needs
its own grant and a new reservation. Check that fixture observations are not
recorded as resolved TI conflicts. Fix every confirmed documentation gap
within the original scope.

Check each protocol 2 case against its own admitted image, permissions
and stock route. Distinguish managed conversion from trigger-only issuance,
and reset issuance from comparator readback against the initial profile
and the separate THIGH-marker trial.
Check the witnessed power-on image separately from adoption. Do not infer
a fresh conversion, reload or verified restoration from command success.
Verify the locked scratch selection, stable unit, preimage and shadow
effects separately from persistent programming and cycle reservations.
Reject claims based on an unreviewed route or unqualified firmware build.

## Verification and exit criteria

Repeat the offline verification from prompt 64. Record any blocked check
with the specific missing evidence.

## Documentation and delegation

Use [DELEGATION.md](../DELEGATION.md) for disjoint, read-only reviewer briefs.
The lead reconciles findings, makes scoped fixes, and owns all Git changes.

## Checkpoint and report

Finish with a concise report in `docs/reports/prompt_65.md` covering audit
findings, fixes made, and final verification results. Follow COMMON for the
report index, progress and commit checkpoint.
