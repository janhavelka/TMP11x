# 73 — Make chip features exercisable from the shared CLI and bench tools

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Chip feature qualification**. Type: **software**.
Prerequisites: [72](https://github.com/janhavelka/TMP11x/blob/b883632071db564214ac59a13de13f16d13b831c/docs/prompts/72_chip-operations.md).
Produces: `chip-test-routes`.
Consumes: `chip-operation-tests`, `cli-full-features`, `hil-runner-v2`, `hil-runner-images`, `hil-runner-campaigns`, `ready-trace`, `firmware-cli-handoff`, `chip-test-map`.

## Objective and boundaries

Make each supported device action reproducible inside this repository.
Use one bounded shared CLI, the compiled fixture and the stock Python runner.
Keep test utilities optional. This stage never opens a port or operates a board.

## Source audit

Trace [protocol](../cli-protocol.md), [testing](../testing.md) and
[firmware handoff](../firmware-cli-handoff.md) to examples/common,
the two backend entry points, test/cli, `tools/hil_tmp11x_*.py`, CI profiles,
[accepted images](../accepted-images.json) and the device matrix. Distinguish
built v2 receipts from actual admitted artifacts. Inspect the December
[COM3 results](../hil/2026-12-21-likal-coils-u2-com3/README.md).

## Complete implementation work

1. For each row supply an exact finite command sequence, initial binding,
   required profile, effects, expected result and recovery or restoration.
   Prefer existing commands. Close missing exercisable routes through the
   typed API. For pure helpers or physical-only observations cite the
   appropriate native test or instrument and justify any CLI exception.
2. Reconcile the [physical cases](deferred/64_hil-nonvolatile-bus.md) individually.
   Keep the existing comparator-routing reset test. A THIGH-marker reload
   needs a distinct guarded stock trial with offline tests and verified
   restoration. Implement that trial if its safety conditions can be met,
   otherwise document the exact blocker and leave the measurement NOT RUN.
   Exercise `--reset-unverified` (issuance only), `--trigger-only quiescent`
   (shutdown adoption and one CONFIG check after timely acknowledgement),
   locked scratch and NVM PROGRAM as separate v2 recipes and verdicts.
   Do not infer completion, durable reload or restoration from issuance.
3. Cover ordinary observation, volatile changes, jobs, diagnostics, waits,
   reset, adoption, retained TEMP, EEPROM and segment commands in their
   distinct permission classes. Include failure, interrupted command,
   unsupported model, stale token, wrong image and missing grant tests.
   Golden replies must match real counters, effects and terminal status.
4. Exercise the stock runner offline through compiled CLI pipes. Rehearse
   timing sweeps, watches, soak termination, baseline restore, ambiguous
   programming and bus-wide failures. For absent routed or multi-responder
   fixtures test chip semantics with host fakes. Add only a bounded fixture
   path when the missing chip test requires it. Do not build a mux manager,
   provisioning service, campaign scheduler or automatic bus recovery.
5. Reconcile v2 admission for the required profiles. Use the existing
   checker and reviewed import path with clean build revision, backend,
   protocol, route classes, hash, mask, rate and matching flash set.
   Obtain or rebuild missing artifacts where possible. Preserve historical
   v1 evidence and isolate destructive profiles. Never promote a synthetic
   receipt or admit an image solely by matching a version. Record exact
   missing images and their rebuild procedure when access is blocked.

## Verification and exit criteria

Run registered CLI parser, operations, golden, trace, runner fixture,
serial and affected PROGRAM and segment suites including negative cases.
Verify dry runs, finite bounds and offline refusal without hardware.
Build and inspect affected Arduino and native IDF images independently.
An unavailable required build or receipt stays open. Use the conditional
handoff for independent consumer work. No physical verdict follows from
these checks. Keep measurement thresholds and all write gates intact.

## Documentation and delegation

Update help, [CLI contract](CLI_CONTRACT.md), testing guide, firmware
handoff and row evidence. Hand off a safe offline recipe first and separate
opt-in prerequisites to 40/64/70/79.
Keep v2 timing separate from the stage 69 image qualification in 70.
No example should run hazardous commands by default or depend on an
upper-level firmware repository.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_73.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
