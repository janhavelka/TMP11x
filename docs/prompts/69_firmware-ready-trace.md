# 69 — Add a firmware-timed DATA_READY trace and model-specific timing verdicts

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Firmware, CLI and runner integrations**. Type: **software**.
Prerequisites: [67](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/67_hil-runner-campaigns.md), [38](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/38_cli-device-operations.md).
Produces: `ready-trace`.
Consumes: `hil-runner-campaigns`, `hil-runner-images`, `hil-runner`, `cli-complete`, `firmware-cli-handoff`, `ci-record`.

## Objective and boundaries

Make conversion cadence measurable independently of console latency. On
2026-12-10 the stage 41 averaging campaign was INCONCLUSIVE at AVG 1 in all 20
endurance iterations on the native ESP-IDF image. Each runner CONFIG poll is
one console round trip: about 10 ms on IDF and 3 ms on Arduino. Against
16 ms blocks, only 17 of 41 READY indications followed a cleared poll, below
the verdict's one-half rule
([record](../hil/2026-12-10-likal-coils-u2-com3/README.md#results)). Add a
shared CLI route that polls CONFIG on the MCU on a declared schedule and
retains timed reads. Add a trace estimator and stock runner entry points for
stage 70's experiments. This stage writes code and offline tests only; it
opens no physical port. DATA_READY stays a read-to-clear flag, not a
conversion counter. The trace narrows brackets; it cannot prove that every
block was observed or how many conversions occurred in a gap.

## Source audit

Read the stage 41 [report](../reports/prompt_41.md) and the
[COM3](../hil/2026-12-10-likal-coils-u2-com3/README.md) and
[COM18](../hil/2026-12-10-likal-coils-com18/README.md) unattended records as
historical context, then [SILICON](SILICON.md) on DATA_READY. Also read:

- `examples/common/Tmp11xCli.*`, both backend owner loops, the `watch` route,
  and the reply and record limits in [cli-protocol](../cli-protocol.md).
- The host fixture under `test/cli/`.
- `tools/hil_tmp11x_campaigns.py`: `period_bounds`, `_ready_period`, the
  AVG 64 abort substep, `CONVERSION_MS` and `LATENCY_MS`.
- `tools/hil_tmp11x_images.py`, the receipt generator and the image
  inventory.

Recheck the datasheet conditions:

- TMP117 SNOSD82D gives 13/15.5/17.5 ms for the one-shot conversion time.
- TMP119 SNIS236 gives the same values without internal averages.
- TMP116 SBOS740A gives 13.5/15.5/17 ms of active conversion time for one
  conversion.
- TMP116 and TMP117 plot active conversion time against temperature at
  several supplies.
- In continuous mode with CONV 000 there is no standby. A block-cadence
  criterion of AVG times those limits is therefore a derivation, not a
  datasheet line and not a TI conformance test.
- At the 1 s profile, READY spacing includes standby and measures cycle
  cadence only.

Both CONFIG and TEMP reads clear DATA_READY, and TI does not specify a read
that coincides with the set. Public TI E2E threads (for example 1019457 and
822036) report missed indications with dense polling. Their pages refuse
automated fetches and only search excerpts were readable, so treat them as
unverified context. The ALERT data-ready routing itself is a register fact.

## Complete implementation work

- Shared CLI trace, read-only and available on all six models. The CLI
  stops parsing input while a reply drains, so use one pull lifecycle:
  - `trace-ready` admission is bus-silent. It refuses invalid bounds, an
    unbound instance, an active or pending watch, job or trace, and a board
    without a microsecond clock. It returns a trace identity bound to the
    boot and request.
  - The owner services capture independently of TX.
  - The result is immutable. `trace-page` returns one bounded page, and
    `trace-release` frees the result.
  - `stop` takes effect when parsed. During capture it cancels without I/O
    and keeps completed reads; afterwards it discards the remaining pages.
  - Keep capture status separate from request status. Define exactly one
    completion outcome when stop races normal completion.
  - A new boot invalidates the trace; a same-boot reconnect can continue
    paging.
  - While capture runs or a result is held, register, lifecycle, job and
    watch commands return BUSY. Passive observations stay available.
  - Pages must fit the existing reply buffers, with 320-byte rows, without
    enlarging every reply.
- Scheduler in integer microseconds from the serialized owner. Use one due
  transfer per owner turn: no catch-up bursts, no ISR polling and no second
  bus owner.
  - Define the first due time, start-to-start slots and the missed-slot rule:
    skip and count.
  - Late slots are counted and reported, not terminal.
  - Apply a dispatch cutoff before the deadline and a post-read deadline
    check. A late or short read keeps its physical result and possible flag
    consumption.
  - A failed read ends capture with its status.
  - Report requested and achieved spacing, read durations, clock resolution
    and the largest previous-read-start to next-read-completion separation
    over all adjacent successful polls.
  - Use session-relative time that tolerates counter wrap.
  - An unattainable schedule is a measurement limitation, not a device
    result. At 100 kHz one read takes about 0.45 ms of wire time, so 0.5 ms
    spacing may be unattainable.
- Each poll is one checked CONFIG read through the existing diagnostic path.
  No write, no TEMP read and no retry. Declare the effects: every poll clears
  DATA_READY and, in alert mode, HIGH/LOW.
- Two evidence products in fixed storage without allocation:
  - Cadence: per READY indication, the READY read and the last preceding
    read, each with start and completion times. An initial READY without a
    timed predecessor is an observation, not a bounded onset.
  - Loss investigation: contiguous all-poll windows with index, start and
    completion times, raw CONFIG and status. Select them by elapsed time,
    independently of READY outcomes, and record the selection. Mark the time
    between windows as censored.
  - Overflow and truncation are explicit statuses. Nothing is dropped
    silently.
- An optional microsecond clock hook on the example `Platform`: Arduino
  `micros()`, ESP-IDF `esp_timer_get_time()` and a deterministic host clock.
  The core library and its millisecond clock stay unchanged.
- Runner trace estimator with a fixed decision order:
  1. Validate the complete trace: publication, counters, schedule quality and
     the minimum usable brackets.
  2. Discard the possibly stale first READY after a setter. Build brackets
     from the previous read start to the READY read completion, with clock
     uncertainty.
  3. Find feasible periods and count assignments exactly, using interval
     arithmetic rather than grid sampling. Use a stated period domain, skip
     allowance and variation model, and state whether the estimand is a
     constant period or a mean.
  4. A short-gap check bounds coalescence only under a stated minimum block
     period. A set that coincides with a read can still be lost.
  5. An empty feasible set, an unsupported assumption, an unresolved alias or
     an exhausted search is INCONCLUSIVE with a distinct reason.
  6. Only then: PASS if every feasible period meets the model criterion,
     FAIL if every feasible period violates it, otherwise INCONCLUSIVE.

  Report observed READY counts separately from inferred missing-count
  ranges, and block cadence separately from block duration divided by AVG.
- One model-to-criterion function for the trace and console estimators:
  TMP116/N 13.5–17 ms, TMP117/M/N and TMP119 13–17.5 ms per conversion at
  CONV 000. Keep search bounds and timeouts separate from acceptance limits.
  Keep the console estimator's brackets and its cleared-bracket rule for
  console polling, and label each verdict with its method. Earlier records
  stay as written.
- AVG 64 abort substep after a trace: release the trace and establish a
  fresh bounded READY bracket as the phase anchor. Never use a latched first
  READY or publication time. Widen the shutdown phase by the anchor
  uncertainty and check that it is resolved before any device FAIL. Report
  the abort separately from cadence.
- Stock runner entry points with dry-run plans, reviewed-prose interpretation
  fields and grant classes:
  - Trace-based averaging timing inside the guarded `avg` campaign.
  - A trace sweep with a stated profile, interval list, exposure in blocks
    or time, repetitions and start-phase plan, in two forms. The guarded
    form changes to AVG 1 / CONV 000 and restores through `Trial`; the
    mutating-selection gate must classify it as mutating. The bind-only form
    verifies an unchanged 1 s profile and is read-only.
  - Bind count, interval, deadline, bus rate and byte and poll budgets to the
    plan and the interpretation. Check target, scope and image before
    dispatch.
  - Scope transfer counters around each capture: zero data writes during
    capture, with trial writes attributed separately. Archive raw evidence
    with hashes.
  - Run an end-to-end rehearsal of stage 70's primary closure on the
    deterministic fixture.
- Outstanding restoration hold: before any mutating selection, check the
  unit for a persisted baseline without a verified close, including one left
  by an interrupted run. While one exists, refuse mutations until a guarded
  restoration under an explicit interpretation verifies it. Keep the hold if
  identity, route, attribution or restoration authority is uncertain. Record
  a small durable disposition beside the existing baseline and manifest; do
  not build a general ledger.
- Image admission: add a `trace` route class to new receipt rows, and update
  receipt generation, import, validation and binary checks together. Old
  receipts stay immutable and give NOT RUN for trace items. Using a trace
  requires the receipt class, the live capability and the clock. The guarded
  form also requires the volatile class. A disagreement between receipt and
  live capability is refused, and a failed trace is never retried as console
  evidence.
- Build the native IDF and Arduino S3 profiles at the TMP11x address for 100
  and 400 kHz from clean source in CI, and import their receipts. Distinguish
  the built SHA from the import commit. CI artifacts expire, so keep the exact
  application builds with their bootloader and partition arrangement in a
  durable, hash-verified location named in the firmware CLI handoff.
- Update [CLI_CONTRACT](CLI_CONTRACT.md), [cli-protocol](../cli-protocol.md),
  [testing](../testing.md) and the firmware CLI handoff.

## Verification and exit criteria

Deterministic host-fixture tests on all six models:

- Brackets around a known stimulus period and phase, including 41 usable
  brackets with worst-case field widths.
- A set that coincides with a read and is lost despite short gaps, and an
  inferred loss deep inside a run of zero polls.
- An overlong read, equality at the gap limit and clock wrap.
- Late slots with a stalled writer and an independently advancing clock,
  and deadline expiry during a read.
- Overflow, short writes on admission and on the last page, duplicate and
  missing pages, stop during capture and during paging, and stop racing
  completion.
- BUSY in both directions, and new-boot invalidation.

Python tests:

- Empty, singleton-at-limit, disjoint, aliased and drift-incompatible fits,
  and a limit-straddling result.
- A 13.2 ms period that fails on TMP116 and passes on TMP117, with both
  estimators.
- Abort with a publication delay longer than a block, and an immediately set
  first CONFIG.
- Dry-run plans and refusal before dispatch, including a trace-capable image
  without the volatile class that must refuse the guarded sweep before any
  write.
- Partial capture, restoration, the outstanding-restoration hold after an
  interrupted run, and old, new and inconsistent image and capability
  combinations.

Run the full native suite and the exact-commit CI builds for the new images.
No physical port is opened in this stage.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_69.md`. Update `docs/prompts/PROGRESS.md` and the
report index, commit and sync on the existing branch, and verify
synchronization.
