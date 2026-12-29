# 70 — Qualify conversion timing and DATA_READY loss with the firmware trace

Apply [COMMON.md](../COMMON.md) and root [AGENTS.md](../../../AGENTS.md). Phase: **Physical fixture qualification**. Type: **physical**.
Prerequisites: [69](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/69_firmware-ready-trace.md), [41](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/41_hil-volatile-soak.md).
Produces: `ready-timing-hil-record`.
Consumes: `ready-trace`, `volatile-hil-record`, `hil-runner-campaigns`, `hil-runner-images`.

## Objective and boundaries

First reconcile the [December 21 COM3 run](../../hil/2026-12-21-likal-coils-u2-com3/README.md)
with this stage, including the failed boot-counter precheck, the unqualified
primary schedule and remaining analysis. Retain the frozen limits. Compare
the [December 23 follow-up](../../hil/2026-12-23-likal-coils-u2-com3/timing.md)
separately. All 204 schedules met their limits on four later images.
Of those, 116 met the derived timing criterion, 70 resolved only cadence
and 18 had no feasible fit. The changes were measured together and cannot
isolate the cause of the earlier read duration. Identify that cause before
planning another primary acquisition. Do not reuse a past grant or count a
watch sample as proof of freshness.

Use the stage 69 trace on the fixtures stage 41 qualified to answer two
questions. First, the block cadence at AVG 1 that stage 41 left INCONCLUSIVE
on the native IDF console. Second, how DATA_READY polling loses indications.
Results are per exact part, image, backend, bus rate, profile and poll
schedule. TI does not specify a read that coincides with the set, so loss
rates and windows are fixture observations, not silicon guarantees. A new
trace image qualifies that image on that fixture. It does not change the
historical runs; keep their INCONCLUSIVE beside the new result.

## Source audit

Read stage 69's report and tests, then the stage 41
[report](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_41.md) and its unattended records for
[COM3](../../hil/2026-12-10-likal-coils-u2-com3/README.md) and
[COM18](../../hil/2026-12-10-likal-coils-com18/README.md). Also read the stage
40 [soak record](../../hil/2026-12-07-likal-coils-u2-com3/README.md), including
its loss-window estimate and assumptions, and the DATA_READY notes in
[SILICON](../SILICON.md). The COM18 unit reports a compatible ID, but its exact
part and grade are unverified; keep its results separate.

## Complete implementation work

- Authority before opening a port or flashing:
  - Each unit needs a directly readable original grant covering the port,
    address, peers, image upload, flag-consuming observation, and exclusive
    volatile change with restoration where used.
  - Historical reports, digests and a free port are not authority.
  - Keep the fixture restrictions: 400 kHz or below, only the TMP11x
    address, no peer access, no general call and no EEPROM write.
  - Confirm with any concurrent session sharing the boards that the ports
    are free, and hold exclusivity for each run.
  - Missing authority is always BLOCKED. The item record then holds the
    reason and the available evidence only, with no manifest, interpretation
    or receipt.
- Controller state:
  - Before an authorized flash, record the as-found image and partition
    arrangement, what will be overwritten, and the authorized final image.
  - Flash only the durable stage 69 artifacts with their matching bootloader
    and partition table. Verify the live boot identity and route afterwards.
  - Never flash only to collect evidence for a blocked item.
- Run the stage 69 runner's outstanding-restoration check before any
  mutating run.
- Primary closure: on the COM3 owner-confirmed TMP117AIDRVR, the native S3
  IDF backend at 0x4B, 400 kHz, CONV 000 and AVG 1, with an identified stage
  69 trace image.
  - Before acquisition, freeze a closure table: the poll interval, the number
    of independent repetitions (stage 41 ran 20 iterations), at least 41
    usable brackets per repetition, and the schedule-quality and
    clock-quality limits.
  - First qualify the achieved schedule on the image.
  - A repetition is complete with full publication, consistent counters and
    verified restoration.
  - The item is PASS only if every complete repetition passes and their
    number meets the table. It is FAIL if any complete repetition fails on
    timing. Otherwise it is INCONCLUSIVE, with each incomplete repetition and
    its reason reported.
  - A failed transfer, a deadline, malformed evidence or an unsupported
    method never counts as a timing FAIL, and a selected passing repetition
    never closes the item.
- Other averaging timing: run trace-based timing at AVG 1, 8, 32 and 64 on
  each available stack and rate, through the stock guarded `avg` campaign.
  - Record the TI entry and its conditions, the derived CONV 000 criterion
    and the observed cadence separately.
  - Record supply and temperature evidence, or mark it unknown.
  - Show the console-polled stage 41 bounds beside the new ones.
- DATA_READY loss characterization through the stock trace sweep:
  - Profiles: AVG 1 with CONV 000 through the guarded path, and the power-on
    1 s profile read-only after verifying it unchanged. At 1 s, measure
    cycle spacing only.
  - Intervals: those each backend reaches at each rate, chosen from 1, 2, 5
    and 10 ms at 400 and 100 kHz, plus 0.5 ms where achieved.
  - Prioritize a few well-exposed cells over a full matrix of underpowered
    ones.
  - Before running, declare per cell:
    - the rate denominator;
    - a precision target and the exposure in blocks or time that meets it;
    - independent repetitions with randomized start offsets;
    - elapsed-time window selection independent of READY outcomes;
    - the stopping rule.
  - Report achieved poll times and inferred phase coverage with its
    uncertainty, not true conversion phase. Keep zero-event, censored and
    timed-out runs.
  - Report completed polls, observed READYs, candidate long intervals and
    model-dependent missing counts. Give rates as intervals that separate
    count-identification bounds from sampling uncertainty.
  - Bound a loss window only from contiguous all-poll windows around the
    candidate gap; otherwise leave it unidentified. A read overlapping a
    predicted block end does not by itself prove that the read caused a
    loss.
  - Compare like profiles with the stage 40 soaks and the TI E2E excerpts.
    The old soak also read TEMP and used a wait-then-poll schedule. Keep
    disagreements visible.
- Polling guidance for the documentation: poll interval, wait-then-poll and
  ALERT data-ready mode. ALERT stays NOT RUN while the pin is not wired. Do
  not promote dense diagnostic polling to general guidance. Record input for
  stage 58's wait hint without changing stage 58's contract.
- Update [SILICON](../SILICON.md) and the device-behavior documentation with
  the measured bounds, their conditions and the remaining unknowns.

## Verification and exit criteria

Each item is PASS, FAIL, INCONCLUSIVE, BLOCKED or NOT RUN.

- Every run that opened a port has its manifest, interpretation and image
  receipt under `docs/hil/`. Raw transcripts go to the external archive with
  hashes.
- A writing run is clean only after verified, masked restoration of its
  baseline.
- If restoration fails, stop and keep the preimage. Report the primary and
  restoration outcomes separately with the remaining or unknown state. Hold
  further mutations on that unit until a guarded restoration verifies it.
- Never reset, replay raw words or retry a write to satisfy this criterion.
- Record unavailable stacks, rates or models as NOT RUN with the reason.
- Record the final controller image and the final sensor state of each unit.

## Documentation and delegation

Follow [COMMON.md](../COMMON.md), [VERIFICATION.md](../VERIFICATION.md) and
[DELEGATION.md](../DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_70.md`. Update `docs/prompts/PROGRESS.md` and the
report index, commit and sync on the existing branch, and verify
synchronization.
