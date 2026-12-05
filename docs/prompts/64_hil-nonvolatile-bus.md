# 64 — Qualify adoption, EEPROM programming and bus-wide commands on hardware

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Physical fixture qualification**. Type: **physical**.
Prerequisites: [41](41_hil-volatile-soak.md), [61](61_cli-runner-full-features.md), [63](63_audit-59-61.md).
Produces: `nonvolatile-hil-record`.
Consumes: `volatile-hil-record`, `cli-full-features`, `hil-runner-v2`, `eeprom-programming`, `bus-commands`, `audit-59-61`.

## Objective and boundaries

Qualify the new operations on an authorized fixture and close the silicon
unknowns that stage 56 left to bench evidence. EEPROM programming consumes
endurance and can overwrite the factory traceability ID; general-call reset
reaches every device on the segment. Run each only under an owner grant that
names it for the exact fixture, bus participants and campaign. Without such a
grant this stage is BLOCKED.

## Source audit

Read the stage 56 unknowns, the stage 40/41 fixture records and the
original grant. Identify every device on the segment and whether it reacts to
general call; behind a mux record the selected channels.

## Complete implementation work

- Adoption with zero writes after a power cycle and after a warm MCU restart.
- Without programming: whether the TMP117/TMP119 addressed reset reloads
  EEPROM (volatile THIGH write, reset, read back) under a volatile grant.
- With a nonvolatile grant, which must state a per-location cycle budget:
  whether writing `0x0000` to `0x04` relocks (it needs an unlock first), then
  back up the unique-ID words, program power-on defaults, reload, verify by
  power-on image and adoption, and restore the original defaults. Keep the
  runner's per-device cycle ledger. Measure the actual busy duration and
  what reads return while EUN=1.
- Writes to the general-purpose words only under a separate
  `traceability-loss` grant, after backing up the original words.
- With a bus-wide grant: general-call reset with every bound instance
  invalidated; ARA with zero, one and several responders where ALERT is
  wired, in alert mode, in therm mode and with DATA_READY routing.
- Pointer-retained TEMP reads against the ordinary read path.
- Keep raw transcripts, JSON and counter snapshots per the HIL conventions.

## Verification and exit criteria

Physical PASS only for the identified parts and conditions with actual
runner transcripts. Record each campaign without a grant as NOT RUN. Any
unexpected device reaction to general call stops bus-wide work. Results that
resolve an unknown go to the ledger; a new library path they enable needs a
follow-up stage.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_64.md` with the fixture, grant scope, cycles
used, results and remaining unknowns. Update `docs/prompts/PROGRESS.md`,
the coverage rows and the ledger unknowns, commit and sync on the existing
branch, and verify synchronization.
