# Run a TMP11x stage

Read the [repository rules](../../AGENTS.md), [common execution contract](COMMON.md)
and [progress](PROGRESS.md) before selecting work. The [stage index](README.md)
follows the [manifest](SEQUENCE.json) in execution order.
Use the [AgentCore queue](README.md#running-with-agentcore) for unattended work.

## Choose a promptset

- [A · Chip features](CHIP_FEATURES.md) established the reviewed
  per-model API, test, CLI and consumer baseline.
- [B · Scope reduction](SCOPE_REDUCTION.md) ended with the
  [independent parity audit](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/reports/prompt_78.md). All twelve decisions retained
  existing behavior.
- The [final audit](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/reports/prompt_44.md) completed the automated queue.
  Software and scope passed. [Deferred work](deferred/README.md) remains
  gated by measurements, audit evidence and owner decisions.

## Manual COM3 HIL before stage 44

The [December 22 run](../hil/2026-12-22-likal-coils-u2-com3/README.md)
covered these checks in a separately authorized session. Retain the recipe
for future supervised work. AgentCore skips this step.
[Stage 78](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/reports/prompt_78.md#physical-handoff-to-44) verified all twelve ordinary
plans offline with the reviewed S3 images. Neither the plans nor the
receipts authorize access.

1. Give the [original grant](COMMON.md#blocked-tasks-and-the-final-verdict)
   in the session that runs the hardware. Confirm exclusive COM3 access,
   controller backup, qualified uploads, controller-only restarts and
   restoration, flag-consuming reads and reversible settings with restore.
   Check Likal_coils U2, ESP32-S3 MAC `1C:DB:D4:80:DC:2C`, TMP117AIDRVR
   at `0x4B`, direct SDA 8 / SCL 9, ADD0 on SCL, up to 400 kHz.
   Leave peers `0x2A,0x3C,0x50,0x51,0x54` untouched. No scans, sensor
   reset, power cycles, EEPROM unlock or writes, or bus-wide commands.
2. Check [image and runner eligibility](HANDOFFS.md#physical-retests)
   and outstanding restoration holds. Use the reviewed stage 73 routes
   for the code under test. Cover Arduino and native ESP-IDF at 100 and
   400 kHz where admitted. The [previous COM3 run](../hil/2026-12-21-likal-coils-u2-com3/README.md)
   used [protocol 1 images](../firmware-cli-handoff.md#stage-69-trace-images).
   Report a missing current image explicitly. An older image proves only
   its own revision. Verify a fresh controller backup before uploading.
3. Use the [stock runner](../testing.md#serial-acquisition-and-dry-run)
   with the matching receipt, original grant and `--archive-raw`.
   Review each `dry-run` before `serial`. Run
   each row separately on each eligible image. Recheck identity, boot
   counters and the observed baseline after every reconnect. If a prior
   write requires fresh counters, verify restoration first and restart
   only the controller with the sensor powered.

| Check | Runner options | Required evidence |
|---|---|---|
| [Read-only gate](deferred/40_hil-readonly.md) | `--poll-ready` | Identity, CONFIG/TEMP, READY clearing and zero data writes since boot. Require a pass before mutations. |
| Reversible functions | `--trial-cycle 5 --campaign mode,limits,offset,recover,jobs` | Use cycle 5 only if different from baseline. Check cycle, shutdown, one-shot, limit flags, offset, recovery, jobs and restoration. |
| Averaging on trace-capable images | `--campaign avg --avg-timing trace --trace-seed 71` | Keep all timing verdicts, including inconclusive results. Leave the separate [timing study](deferred/70_hil-ready-timing.md) deferred. |

**Skip soaks by default.** Only if needed for a specific finding and
authorized, run one read-only watch on the affected profile, for example
`--soak-watch 601 --soak-interval-ms 1000 --soak-window 60` (about ten
minutes). Enforce a **one-hour wall-clock maximum across all soaking**
with an elapsed-time stop. A sample count alone cannot guarantee duration.
Record any early stop. Do not repeat the historical eight-hour watch.

Preserve the sensor preimage before writes. Verify stable settings and
ownership after each trial. Stop on mismatch, lost continuity or uncertain
restoration and preserve the hold for guarded recovery. Never retry a write
to clear a hold. Restore and verify the original controller image on every
safe exit, including failed tests. Record any unresolved restoration.
Save [evidence](VERIFICATION.md) under `docs/hil/<date>-<fixture>/` and
link the results, missing cases and both restoration outcomes in
[progress](PROGRESS.md) for [44](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/prompts/44_final-independent-audit.md).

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
