# 40 — Qualify read-only TMP11x hardware identity and measurement

Apply [COMMON.md](../COMMON.md) and root [AGENTS.md](../../../AGENTS.md). Phase: **Physical fixture qualification**. Type: **physical**.
Prerequisites: [39](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/39_python-hil-runner.md), [53](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/53_audit-37-39.md).
Produces: `readonly-hil-record`.
Consumes: `hil-runner`, `firmware-cli-handoff`, `audit-37-39`.

Physical execution also requires one identified, fully linked image from a
stage 34 **or** stage 35 backend **after** the stage 38 final CLI/protocol
integration, selected from `docs/firmware-cli-handoff.md`. Its actual image,
protocol and build identity must match the runner, with observation startup
and an authorized fixture. A pre-CLI example build does not satisfy this gate.

## Objective and boundaries

Run register-write-free physical observations only on a known authorized sensor fixture; otherwise deliver a complete executable qualification recipe and preserve BLOCKED/NOT RUN status. Reads are not side-effect-free: CONFIG and TEMP can acknowledge status flags.

Start with the [existing TMP117 observations](../../reports/prompt_40.md#physical-session-2026-12-05)
and [open coverage](../PROGRESS.md#open-work). Keep the second unit separate
until its exact part is confirmed. Neither a compatible ID nor an earlier
observation authorizes access.

## Source audit

Recheck exact actual PCB/BOM chip marking, board power/pullups/ADD0/ALERT/wiring, firmware image identity, TI specifications and the vetted runner. Read recent hardware/bench facts; do not assume that all TMP11x parts are physically available.

## Complete implementation work

- Document physical setup, VDD, I2C lines/pullups, clock, GPIO, address, ambient probe/thermometer (if present), exact model/grade and lot if known, date, run command and firmware SHA. Record unreadable or unavailable markings as unknown; do not infer lot or grade from I2C ID.
- Read and verify the original user instruction or user-named-path record itself under COMMON, covering this board/port/model/address, bus peers, upload and campaign scope. Stage 39's report may point to the source but is not authorization; neither an agent summary/paraphrase nor another fixture's record grants permission. If no qualifying source is directly readable, physical work is BLOCKED. Opening a port does not authorize upload. Reuse a valid grant within scope without repeated confirmation. If a TMP117EVM is used, establish exclusive sensor-bus ownership by the documented snap-off arrangement or verified MSP430 isolation/reset; record prior GUI programming as unknown/non-factory EEPROM provenance (SNOU161 pp.3,22).
- On a user-authorized fixture, run identity, initial temperature/provenance, observations of the existing mode/averaging, safe EEPROM reads and status-flag read-to-clear checks. Use observation firmware that binds without `begin`, reset, configuration or one-shot writes, including after a serial-triggered reboot. A shutdown sensor or absent readiness evidence yields NOT READY/unknown freshness, not a request to trigger conversion. Keep calibrated accuracy testing distinct from room-temperature plausibility.
- Capture raw transcript/JSON and per-part evidence rows; tests of one TMP117 do not qualify TMP116 or TMP119 or specific package/grade. No nonvolatile writes or bus-wide reset, even for troubleshooting.
- On absent hardware, record stage as BLOCKED, store the ready commands/expected observations and resume only after fixture data becomes available.
- Ensure an observation campaign never writes register data, clears factory state or labels stale raw data fresh. Pointer-write/repeated-START/read is allowed. Record that CONFIG/TEMP reads consume flags; those events cannot be restored, and repeated equal readings neither prove nor disprove a new conversion.
- Record the boot/session-tagged `xfer` snapshot at campaign start and end. Require zero sensor data-write attempts since boot and continuous unsaturated counters; otherwise the software-instrumented no-write check fails or is unknown. Counters do not independently prove electrical traffic or exclude a second master; label logic-analyzer evidence separately. Discovery is not part of the default observation campaign.

- Record the electrical/accuracy conditions from F02–F04/F16–F17: exact ADD0 strap/pinout, supply vs grade/temperature, bus rate, pullups, bypass and thermal fixture. Optional logic-analyzer evidence may qualify ACK/NACK/repeated START and timing; a printed clock setting does not.
- Observe arbitrary EEPROM-shadow values without a zero/nonzero serial acceptance rule. State which grade/measurement-condition claims remain untested; read-only room-temperature plausibility does not close full-range accuracy, thermal settling or byte-coherence questions.
- DATA_READY clear-on-read can be observed without writes. Alert-latch clearing requires an already asserted flag in an observation session; otherwise record that case NOT RUN and leave further controlled-limit trials to [79](79_hil-reversible.md). Do not create a threshold event by mutating settings in this stage.

## Verification and exit criteria

Physical PASS only with identified hardware, one current compatible fully linked firmware image containing the completed stage 37/38 protocol/routes, and actual unmodified runner transcripts. Both Arduino and IDF builds are not needed to qualify one fixture run. Review failed/mismatched IDs and unstable readings as evidence; keep host/software claims separate. No absolute accuracy/traceability qualification follows merely from an ID or EEPROM read.

## Documentation and delegation

Follow [COMMON.md](../COMMON.md), [CONVENTIONS.md](../CONVENTIONS.md),
[ENGINEERING.md](../ENGINEERING.md), [EVIDENCE.md](../EVIDENCE.md),
[VERIFICATION.md](../VERIFICATION.md), [DELEGATION.md](../DELEGATION.md) and
[SOURCE_MAP.md](../SOURCE_MAP.md) for the relevant code and sources. The lead owns
shared API/architecture, integration, progress and Git; delegate only disjoint
read-only audits, feature tests or implementation under frozen interfaces.
Update public Doxygen and affected guides in the same stage as source changes.
Do not run sibling suites. Follow COMMON for remote-CI dispatch/poll/wait policy; preserve automatic triggers.

## Checkpoint and report

For each closed software unit, run appropriate focused local checks; inspect
both working and staged diffs; record actual commands, versions, commit and
PASS/FAIL/NOT RUN/BLOCKED. Write `docs/reports/prompt_40.md` with sources,
owned artifacts, named test cases and open evidence gates. Update
`docs/prompts/PROGRESS.md`, commit and sync verified meaningful work on the existing checked-out branch
when authenticated upstream is configured, and verify synchronization. Keep
missing physical/SDK evidence explicit; never claim tests not run.
