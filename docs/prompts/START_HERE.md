# Run a TMP11x stage

Read the [repository rules](../../AGENTS.md), [common execution contract](COMMON.md)
and [progress](PROGRESS.md) before selecting work. The [stage index](README.md)
follows the [manifest](SEQUENCE.json) in execution order.
Use the [AgentCore queue](README.md#running-with-agentcore) for unattended work.

## Choose a promptset

- [A · Chip features](CHIP_FEATURES.md) runs 71–75 and stops at a reviewed
  per-model API, test, CLI and consumer baseline.
- [B · Scope reduction](SCOPE_REDUCTION.md) runs 76–78 against that
  baseline. Stage 76 alone is the read-only inventory of code.
- For both, run A then B and stop after 78. AgentCore's complete queue
  additionally includes 44. Neither choice authorizes HIL or release work.
  [Reversible measurements](deferred/79_hil-reversible.md) are separately deferred.

## Run one stage

```text
Execute stage N from docs/prompts/README.md. Follow AGENTS.md, COMMON.md,
the selected prompt and its named contracts. Check the actual prerequisites,
handoffs and current source revisions. Use the recorded Git permalinks for
retired inputs. Run parallel independent reviews for an audit. Fix confirmed
in-scope issues and verify the changes. Update the report, progress, index
and affected coverage. Commit and push verified work on the existing branch,
check upstream synchronization and stop at this stage's handoff.
```

To resume without a stage number, select the first eligible unfinished
entry in manifest order. Confirm that the inputs in [HANDOFFS](HANDOFFS.md)
exist and meet the requested evidence level. Reuse verified, unchanged
work. Record missing inputs and keep blocked obligations visible.

## Run the remaining sequence

Use this instruction only for an explicit multi-stage request.

```text
Apply the single-stage procedure to each eligible unfinished stage in
manifest order. Continue independent software work when a fixture or SDK
is unavailable. Record exactly what remains blocked. Stop before stage 68.
Report software coverage by model, native and firmware checks, package and
CI results, physical evidence, limitations and the synchronized commit.
```

## Evidence and permissions

- [Development history](../development-history.md) links the retired
  prompts and reports. Read them at their recorded revisions. Leave
  retired files out of the working tree.
- The lead integrates changes and owns Git operations. An audit needs
  [parallel reviewers](DELEGATION.md). Keep it open if review is unavailable.
- Follow [COMMON](COMMON.md#blocked-tasks-and-the-final-verdict) for original
  grants, per-action permissions and CI checkpoints. Never infer authority
  from an earlier report, port enumeration, firmware image or compatible ID.
- [Stage 68](deferred/68_repository-cleanup-release.md) requires an explicit owner
  request and all other stages COMPLETE or CLOSED. Only the owner can close
  unperformed work. Removing the promptset and tagging a release need
  separate approval.
