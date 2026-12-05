# 61 — Expose the full feature set in the CLI, HIL runner and examples

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [60](60_eeprom-programming.md), [38](38_cli-device-operations.md), [39](39_python-hil-runner.md), [53](53_audit-37-39.md), [66](66_hil-runner-images.md).
Produces: `cli-full-features`, `hil-runner-v2`.
Consumes: `eeprom-programming`, `bus-commands`, `adopt-api`, `consumer-integration`, `cli-complete`, `firmware-cli-handoff`, `hil-runner`, `audit-37-39`, `hil-runner-images`.

## Objective and boundaries

Make every new operation reachable from the shared CLI and the Python HIL
runner. Destructive and bus-wide routes require explicit request arguments
and a grant that names them; observation campaigns stay register-write-free.
Stage 66 already provides the image inventory and polling campaign.

## Source audit

Read the stage 40 [physical record](../reports/prompt_40.md#physical-session-2026-12-05)
and its bench driver under `docs/hil/2026-12-05-likal-coils-u2-com3/bench/`,
which had to reuse runner modules because the runner accepts only key=value
grants and only images from one fixed source revision. Read
[cli-protocol](../cli-protocol.md), [CLI_CONTRACT](CLI_CONTRACT.md),
[testing](../testing.md) and the stage 57–60 APIs.

## Complete implementation work

- CLI routes for adoption, power-on image readback, power-on default
  programming, general-purpose word writes with a traceability
  acknowledgement, the unique-ID words, general-call reset, ARA,
  pointer-retained reads and the trigger-only one-shot. Use typed
  arguments, explicit confirmation fields for nonvolatile and bus-wide
  routes, and the existing job and evidence records. Bump the protocol
  version if the record schema changes and keep v1 parsing where feasible.
- Extend the host fixture and golden transcripts, and update the forbidden
  transfer tests so ordinary routes still prove zero EEPROM and bus-wide
  traffic.
- Build the nonvolatile, traceability-loss and bus-wide routes only into a
  dedicated image profile. Default observation images keep none of them,
  and the stage 66 inventory records each image's route classes.
- Runner: an adoption campaign under an ordinary observe grant (it writes
  nothing). Campaigns for power-on default programming, general-purpose word
  writes, general-call reset and ARA each require their own grant class
  (`nonvolatile`, `traceability-loss`, `bus-wide`) plus `exclusive`.
- Runner: a persistent per-device programming-cycle ledger keyed by fixture
  and unique-ID words. Refuse any programming that would exceed the
  per-location budget stated in the grant. Back up the unique-ID words
  before any write that can lose them.
- Firmware handoff and CI: link the dedicated profile and add its inventory
  record.
- Prepare the first tagged release: changelog, version check, package checks
  and a release checklist. Creating and pushing the tag needs the owner's
  explicit OK.

## Verification and exit criteria

Native CLI and runner suites including golden transcripts for every new
route, refusal without confirmation, and grant parsing for each campaign.
Full native suite, UBSan trap build, all firmware links and the package
checks. Major change: verify the exact final commit in CI.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CLI_CONTRACT.md](CLI_CONTRACT.md),
[VERIFICATION.md](VERIFICATION.md) and [DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_61.md`. Update `docs/prompts/PROGRESS.md`, the
report index, [testing](../testing.md) and the firmware handoff, commit and
sync on the existing branch, and verify synchronization.
