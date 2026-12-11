# 61 — Expose the full feature set in the CLI, HIL runner and examples

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [60](60_eeprom-programming.md), [38](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/38_cli-device-operations.md), [39](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/39_python-hil-runner.md), [53](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/53_audit-37-39.md), [66](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/66_hil-runner-images.md).
Produces: `cli-full-features`, `hil-runner-v2`.
Consumes: `eeprom-programming`, `bus-commands`, `adopt-api`, `consumer-integration`, `cli-complete`, `firmware-cli-handoff`, `hil-runner`, `audit-37-39`, `hil-runner-images`.

## Objective and boundaries

Make every stage 57–60 operation reachable from the shared CLI and the
Python HIL runner. Destructive and bus-wide routes require explicit request
arguments and a grant that names each action; observation campaigns stay
register-write-free. An image that contains a route is never authorization.

## Source audit

Read the stage 66 [report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_66.md): `docs/accepted-images.json`,
receipt import through `tools/check_firmware_image.py`, `--grant-interpretation`
for reviewed prose and `--poll-ready`. The runner still admits only
`--route direct`, grant campaigns `observe`, `volatile-cycle`, `upload` and
`power-cycle`, protocol 1 and image route classes `observe` and
`volatile-cycle`, and its import trusts the receipt's backend, profile,
mask, rate and route classes. Read [cli-protocol](../cli-protocol.md),
[CLI_CONTRACT](CLI_CONTRACT.md), [testing](../testing.md),
`examples/common/Tmp11xCli.cpp`, `tools/hil_tmp11x_serial.py` and the stage
57–60 APIs.

## Complete implementation work

- CLI routes for adoption, power-on image readback, power-on default
  programming, locked scratch writes and in-session persistent
  general-purpose writes (each with a traceability acknowledgement), the
  unique-ID words, general-call reset, ARA, retained TEMP reads, the
  trigger-only one-shot and the addressed reset from a bound unverified
  TMP117/M/N or TMP119. Use typed arguments, explicit confirmation fields
  for nonvolatile, traceability-loss and bus-wide routes, and the existing
  job and evidence records. Refuse unsupported routes before bus traffic.
- Protocol: bump the version if the record schema changes; keep v1 parsing
  and v1 operations for admitted old images.
- Counters or trace records that separate general-call, ARA and retained
  TEMP transfers from ordinary reads and writes, with job and command
  transcript cases for each.
- Extend the host fixture and golden transcripts, and keep the forbidden
  transfer tests proving that ordinary routes never write `0x04` or an
  EEPROM data word and never address `0x00` or `0x0C`.
- Build the nonvolatile, traceability-loss and bus-wide routes only into a
  dedicated image profile. Default observation images keep none of them.
- Image inventory v2: each link job declares its profile's route classes in
  its receipt instead of the hard-coded classes, and import verifies the
  receipt's backend, profile, mask and rate against the build definitions.
  Extend the schema to the new protocol and route classes, keep the existing
  v1 rows admissible for `observe` and `volatile-cycle` only, and refuse any
  route outside the admitted image's classes before bus traffic.
- Runner authorization is the intersection of every permission an action
  needs, rechecked before each mutation. Adoption: `observe`. Addressed
  reset: `volatile`, a named `addressed-reset` action and `exclusive`.
  Locked scratch write: `volatile`, `exclusive`, `traceability-loss` and a
  captured preimage, with no NVM debit. Power-on default programming:
  `exclusive`, `nonvolatile`, a reserved budget and an authorized reload
  (`power-cycle` or `general-call-reset`). Persistent general-purpose write:
  all of those plus `traceability-loss` and the preimage.
  `general-call-reset` and `alert-response` are separately named bus-wide
  actions with listed participants; neither implies the other. Before
  unlocking, confirm that the grant covers the reload and restoration path.
  Add each class to `check_grant`, to the reviewed-prose interpretation
  schema with its parameters (budget, words, participants) and to the image
  route classes.
- Programming ledger: persistent, keyed by an owner-assigned physical unit
  identifier named in the grant, not the fixture name or the EEPROM ID
  words, which a campaign or scratch write can change. Record the ID and
  general-purpose words before and after each write as evidence. Durably
  reserve each possibly issued location write before dispatch (lock, flush,
  atomic replace, as `append_record` in `tools/hil_tmp11x_images.py` does).
  Count an ambiguous, timed-out or interrupted attempt as spent. Refuse
  before unlock when program plus restoration writes would exceed the
  grant's per-location budget. TI states 1,000 writes minimum without
  per-location scope (SBOS740A p.6, SNOSD82D p.7, SNIS236 p.8); per-location
  accounting is owner policy.
- Firmware handoff and CI: link the dedicated profile and import its receipt.
  Release preparation belongs to stage 68, after testing, soaks and cleanup.

## Verification and exit criteria

Native CLI and runner suites: golden transcripts for every new route;
refusal without confirmation; grant parsing for each class in JSON,
key=value and reviewed prose, a changed original and a narrower
interpretation; per-action refusal when any intersected permission is
missing, including ARA and general call under each other's grant; ledger
restart, mutated ID words, a moved unit, concurrent runners, a timeout
counted as spent and refusal before unlock; v1 images admitted only for
their classes. Full native suite, UBSan trap build, all firmware links and
the package checks. Major change: verify the exact final commit in CI.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CLI_CONTRACT.md](CLI_CONTRACT.md),
[VERIFICATION.md](VERIFICATION.md) and [DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_61.md`. Update `docs/prompts/PROGRESS.md`, the
report index, [testing](../testing.md) and the firmware handoff, commit and
sync on the existing branch, and verify synchronization.
