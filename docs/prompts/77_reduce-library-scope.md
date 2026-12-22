# 77 — Remove proven policy leakage and keep chip test tools usable

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Library scope reduction**. Type: **software**.
Prerequisites: [76](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/prompts/76_scope-inventory.md).
Produces: `scope-reduction`.
Consumes: `scope-inventory`, `chip-feature-audit`, `chip-test-routes`, `firmware-consumer-proof`.

## Objective and boundaries

Apply only the justified, compatible reductions identified in 76. An empty
list yields a verified no-change report. No new feature work, repository
purge, tag, branch, sibling edits or wholesale rewrite.

## Source audit

Read every candidate and cited caller against the current tree. Check
public contracts, versions, package and install lists, safety gates and
tests before changing an owner. Reproduce the unwanted coupling first.

## Complete implementation work

- Prefer removing an unwanted dependency or duplicate implementation
  at its source. Keep pure device behavior and typed evidence in the
  library. Leave example-only setup and test instrumentation outside the
  installed runtime. Describe product decisions in a consumer handoff
  without implementing them in another folder.
- For each accepted change add a focused regression before the change.
  Keep CLI commands, golden transcripts, host fakes, finite HIL campaigns,
  package examples, firmware profiles and independent tests usable.
  Share the existing device implementation across paths. Preserve public
  APIs, error semantics, wire protocol, permissions and durable evidence.
- Do not silently drop, rename or weaken a public route or serialized
  format. If the only safe change would break compatibility, retain it,
  document a migration and seek a separate owner decision. Never replace
  an operation with a successful stub, make a guard optional or discard
  interrupted-program state. Stop the affected cut if safety cannot be
  shown. Keep pending obligations explicit.
- Avoid speculative layers and permanent metrics infrastructure. A large
  safety test or bench-only tool is not in itself a reduction candidate.

## Verification and exit criteria

Compare each accepted change with 75 under matching toolchains. Rerun
affected native, CLI, serial fixture, adapter, negative safety, package
and consumer checks. Confirm no new runtime dependency or forbidden I/O,
and no lost test or command. For an empty list verify the baseline and
package boundaries and explain why no code changed. Record actual deltas
and any unverified build separately.

## Documentation and delegation

Keep a per-candidate before/after record, tested replacement and rejected
changes. Update affected documentation and the matrix in the same commit
as any code. Preserve historical evidence and explicit hardware barriers.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_77.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
