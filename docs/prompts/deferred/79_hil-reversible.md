# 79 — Qualify remaining reversible chip tests on authorized fixtures

Apply [COMMON.md](../COMMON.md) and root [AGENTS.md](../../../AGENTS.md). Phase: **Physical fixture qualification**. Type: **physical**.
Prerequisites: [40](40_hil-readonly.md), [41](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/41_hil-volatile-soak.md), [73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/prompts/73_chip-test-routes.md).
Produces: `reversible-chip-evidence`.
Consumes: `readonly-hil-record`, `volatile-hil-record`, `chip-test-map`, `chip-test-routes`.

## Objective and boundaries

Own the remaining reversible measurements from the [chip map](../../feature-coverage.md#ordered-gaps).
Keep 41 retired. Run only explicitly requested, authorized cases. This stage
stays outside both software promptsets. It requires the [read-only gate](40_hil-readonly.md)
on the actual fixture and cannot authorize itself through an earlier result.

## Source audit

Check the exact part, TI pages, [prior measurements](../../hil/2026-12-21-likal-coils-u2-com3/README.md),
stage 73 recipe, current image and runner, independent instrument needs and
open restoration records. Apply the [physical handoff](../HANDOFFS.md#physical-retests)
and [COMMON](../COMMON.md#blocked-tasks-and-the-final-verdict) before touching
a port. Keep permissions specific to unit, model, route, peers, flags,
uploads, exclusive volatile actions, restoration and any external stimulus.

## Complete implementation work

- Select outstanding cases by exact model, backend, rate and profile.
  Record approved image and controller recovery plan before upload. Recheck
  identity, route, session, counters and baseline before each mutation.
  Use only a reviewed stock route with offline tests and original grant.
  Preserve the preimage before changing any setting. Use the existing
  restoration hold check before each writing run. Require a reviewed
  restoration plan and the authority to carry it out.
- Exercise relevant conversion, averaging, shutdown, managed one-shot,
  settings and job cases. For [COM3](../START_HERE.md#manual-com3-hil-before-stage-44)
  skip soaks unless needed and cap total soaking at one hour.
  For R09/R10 and F09 capture ALERT
  polarity, routing, latch, clear, re-arm and therm hysteresis with a wired
  pin and timestamped independent observations. A CONFIG flag alone cannot
  prove pin behavior. Record read order and acknowledged flags.
  On TMP116/N, drive individual samples across a limit while the block mean
  stays inside, then move the mean across it. Time the pin against conversion
  and block boundaries. Test alert latches and therm HIGH separately through
  shutdown and resume in the hysteresis band. Account for CONFIG and TEMP
  reads that could consume evidence.
- For F08 require controlled update alignment and an independent way to
  distinguish coherent words. Align a TEMP update between the two data bytes
  with independently known old and new words differing in both bytes.
  Record conversion and bus timing. Leave coherence unresolved if the
  alignment or either complete word is unknown.
  For R16 and F10 check allowed offset changes,
  saturation and comparator ordering only with a suitable controlled input.
  Never write offset on TMP116/N. Report ambiguous observations explicitly.
- Keep addressed reset, scratch, programming, segment commands and the
  dedicated v2 trials with 64. No EEPROM data writes, unlock, bus-wide or
  peer traffic here. Keep 70's frozen primary separate from later images.
- After each reversible trial restore and verify the masked stable
  settings and prior ownership through the guarded route while authority
  and continuity hold. Consumed flags cannot be restored.
- Stop on uncertain identity, loss of continuity, unattributed writes or
  failed restoration. Preserve the preimage and hold further writes until
  a separately authorized guarded recovery verifies state. Never retry
  a write or replay raw words to clear a hold.

## Verification and exit criteria

Keep primary results and restoration separate. Require bounded stimulus,
counter and transcript evidence and independent pin or instrument evidence
where relevant. A missing grant blocks access. Report each case lacking
a fixture, command or instrument as NOT RUN with the exact prerequisite.
Do not promote other units, grades, timings or simulated results.

## Documentation and delegation

Follow [VERIFICATION](../VERIFICATION.md) and [DELEGATION](../DELEGATION.md).
A single lead controls hardware. Reviewers check evidence offline.
Update the matrix and fixture records with hashes and retrieval paths.

## Checkpoint and report

Write `docs/reports/prompt_79.md` under COMMON. Record each model, outcome,
remaining gates and final state. Update progress and the report index,
commit and sync. Hand actual evidence to 44 for conditional review.
