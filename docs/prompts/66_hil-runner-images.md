# 66 — Generalize the HIL runner image gate and add a read-only polling campaign

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Firmware, CLI and runner integrations**. Type: **software**.
Prerequisites: [39](39_python-hil-runner.md), [40](40_hil-readonly.md), [43](43_ci-checkpoint.md).
Produces: `hil-runner-images`.
Consumes: `hil-runner`, `firmware-cli-handoff`, `readonly-hil-record`, `ci-record`.

## Objective and boundaries

Let the stage 39 runner qualify a real fixture without a hand-written bench
driver, so stage 41 can run as soon as the owner grants it. The 2026-12-05
bench session needed a driver that reused runner modules because the image
gate accepts only the profiles of one fixed source revision at `0x48`/`0x49`,
and because the runner had no repeated-read campaign. This stage changes the
runner and handoff only; it adds no device operation.

## Source audit

Read the stage 40 [physical record](../reports/prompt_40.md#physical-session-2026-12-05),
its bench driver and evidence under `docs/hil/2026-12-05-likal-coils-u2-com3/`,
`tools/hil_tmp11x_serial.py` (`accepted_image`, `check_grant`),
`tools/hil_tmp11x_runner.py`, [testing](../testing.md) and the
[firmware handoff](../firmware-cli-handoff.md).

## Complete implementation work

- Replace the single-source regex gate with a checked accepted-image
  inventory: one record per image with source revision, backend, target,
  profile, address mask, bus rate, route classes, ELF and BIN digests. Seed
  it from the existing handoff tables, the stage 40 native IDF `0x4B` image
  and the hosted CI images, and let CI and local link scripts append records.
  Keep the BIN digest and embedded ELF identity checks.
- Add a read-only polling campaign: CONFIG read-to-clear after more than one
  cycle, TEMP clearing DATA_READY, repeated CONFIG polling with a TEMP read on
  each READY, READY spacing against the configured cycle, and counter
  snapshots proving zero data writes. Passive `latest` in bound-only mode
  returns MEASUREMENT_NOT_READY; treat that as expected.
- Keep automatic grant validation for flat JSON and `key=value` records and
  keep manual interpretation of prose grants as the documented path. Record
  the interpretation and the grant digest in the summary.
- Update [testing](../testing.md), the firmware handoff and the stage 41
  recipe.

## Verification and exit criteria

Runner unit and fixture suites covering inventory parsing, refusal of
unknown or mismatched images, the polling campaign against the compiled host
fixture and the retained stage 40 transcripts where they apply. Full native
suite. No physical port is opened in this stage.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_66.md`. Update `docs/prompts/PROGRESS.md` and the
report index, commit and sync on the existing branch, and verify
synchronization.
