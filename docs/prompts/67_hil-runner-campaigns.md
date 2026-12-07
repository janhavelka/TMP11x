# 67 — Add the stage 41 runner campaigns and close the stage 66 runner gaps

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Firmware, CLI and runner integrations**. Type: **software**.
Prerequisites: [66](66_hil-runner-images.md), [31](31_failure-recovery.md).
Produces: `hil-runner-campaigns`.
Consumes: `hil-runner-images`, `hil-runner`, `cli-complete`, `fault-closure`.

## Objective and boundaries

Give every stage 41 campaign a stock runner entry point with offline
verification, so physical volatile qualification needs no bench driver and
the software work is done before the owner grants fixture time. Today the
serial runner offers only observation, read-only polling and the cycle trial
with cycle-only restoration. This stage adds runner code and tests only; it
opens no physical port.

## Source audit

Read [41](41_hil-volatile-soak.md), the stage 66 [report](../reports/prompt_66.md),
`tools/hil_tmp11x_serial.py`, `tools/hil_tmp11x_runner.py`,
`tools/hil_tmp11x_trial.py`, `tools/hil_tmp11x_polling.py`,
`test/test_hil_trial.py`, `test/test_hil_fixture.py`, the compiled host
fixture under `test/cli/` and the CLI routes `mode`, `oneshot`, `avg`,
`limits`, `alert`, `offset`, `recover`, `invalidate` and `watch`. Note the
2026-12-05 bench finding that one 64-byte USB packet of console output can
be lost in a long run; incomplete records stay failures.

## Complete implementation work

- Serial campaigns, each with its own grant class or action, reviewed-prose
  interpretation fields, image route class and refusal before any write when
  scope is missing:
  - mode and managed one-shot, including MOD readback during a shot;
  - averaging, including averaged timing and abort of a partial block;
  - limits and ALERT: ordered writes, alert-latch acknowledgement and
    re-arm, therm hysteresis and the pin route where ALERT is wired;
  - offset capture and typed restore on TMP117/M/N and TMP119, with
    refusal when no preimage exists and a reported partial restore;
  - recovery: invalidate, power loss and reconnect under a `power-cycle`
    grant, re-establishing identity and continuity;
  - finite soaks with a stated count, interval, byte budget and periodic
    counter snapshots: TEMP watch and managed one-shots at a fixed
    interval. The read-only continuous soak (`--soak-ready`, TEMP after
    each DATA_READY, `tools/hil_tmp11x_soak.py`) landed on 2026-12-07 at
    the owner's request; reuse its windows, criteria and snapshots.
- Each mutating campaign persists its baseline before the first possible
  write, accounts write attempts against the firmware counters, verifies
  the trial and the restoration independently and stops on lost continuity,
  like the existing cycle trial.
- Polling verdicts: report each polling experiment as PASS, INCONCLUSIVE or
  NOT RUN and do not record shutdown or unresolved timing as a device FAIL.
  Require the host wait margin in device ticks before the clear checks, or
  mark read-to-clear as inferred.
- Host fixture: a stimulus-period option and compiled-fixture cases for a
  conversion between two consecutive CONFIG reads and a 15.5 ms cycle.
- Regressions for a live bus-rate mismatch at admission and for a grant
  change between observation and polling.
- Import the current workflow's image receipts into the inventory, including
  the S2 `0x4B` profiles CI now builds, so images from the current source can
  be admitted. A documented local import of a 400 kHz direct `0x4B` S3
  image (source `74fb5da`) exists since 2026-12-07. Add the profile to CI so
  later sources can be admitted.
- The external raw archive (`--archive-raw`) landed on 2026-12-07; extend it
  to the new campaigns.
- Document that an original grant mixing prose and `key=value` lines fails
  closed on both the structured and the reviewed-prose path.
- Update [testing](../testing.md) and the stage 41 recipe.

## Verification and exit criteria

Compiled-fixture tests for each campaign in the style of
`test/test_hil_trial.py`: baseline persistence, failed readback, partial
restoration, continuity loss and refusal before writes; the polling verdict
cases; the new regressions. Run the full native suite. No physical port is
opened in this stage.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_67.md`. Update `docs/prompts/PROGRESS.md` and the
report index, commit and sync on the existing branch, and verify
synchronization.
