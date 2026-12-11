# 41 — Qualify volatile settings, recovery and finite hardware soak

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Physical fixture qualification**. Type: **physical**.
Prerequisites: [31](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/31_failure-recovery.md), [39](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/39_python-hil-runner.md), [40](40_hil-readonly.md), [66](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/66_hil-runner-images.md), [67](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/67_hil-runner-campaigns.md).
Produces: `volatile-hil-record`.
Consumes: `readonly-hil-record`, `hil-runner`, `fault-closure`, `hil-runner-images`, `hil-runner-campaigns`.

## Objective and boundaries

Exercise configuration, recovery and sustained read behavior on a known fixture with verified writable-setting preimage/restoration and fail-closed EEPROM guards. Do not promise exact restoration of transient status or conversion history.

## Source audit

Revisit TMP11x EEPROM protection and TI power-up busy behavior, TMP1x2 full HIL and soak flow, current runner safety hooks and identified stage 40 fixture evidence.

## Complete implementation work

- Start with `python -B tools/hil_tmp11x_runner.py dry-run --model <BOM-model> --address <address> --poll-ready`.
  Match the application BIN and boot identity to its [inventory record](../accepted-images.json).
  For a directly authorized session, use the [serial acquisition arguments](../testing.md#serial-acquisition-and-dry-run)
  with `--poll-ready`. Retain the CONFIG/TEMP read order, READY spacings, final zero-write counter snapshot and grant digest.
  The existing `--trial-cycle <0-7>` route requires separate exclusive volatile and restoration scope.
  Stage 67's entry points are `--campaign mode,avg,limits,offset,recover,reset`, `--soak-watch <N>` and
  `--soak-oneshot <N>` with `--soak-interval-ms` and `--soak-window`, each under the grant classes in
  [testing](../testing.md#stage-41-volatile-campaigns-and-finite-soaks). MOD during a shot, the ALERT pin
  route and power loss have no entry point and stay NOT RUN; do not use a bench driver.
- The stage 40 candidate fixture is an owner-confirmed TMP117AIDRVR at 0x4B (ID `0x0117`; marking, lot and grade not
  verified on the device). Its bus also carries 0x2A, 0x3C, 0x50, 0x51 and 0x54, so volatile trials need explicit
  `exclusive` scope over that bus.
- The owner declined a logic analyzer on 2026-12-07. The stage 34–36 adapter gates (hard callback wall time,
  post-fault controller quiescence and the first busy-bus clear waveform) stay NOT RUN as residual obligations
  and do not block this stage.
- Confirm the cited authorization covers the actual fixture and intended actions, then capture raw CONFIG/THIGH/TLOW plus OFFSET only on supporting models, EEPROM_UL locked/not-busy evidence, temperature/ID and exact firmware identity. Derive the restoration profile from the per-model writable-field mask; TMP116 address 0x07 is EEPROM3, not OFFSET. Quiesce a pre-existing one-shot or decline the mutating trial rather than pretending its in-progress conversion can be restored.
- Verify the original grant per COMMON for each volatile or power-cycle class. A message-only grant applies while the user message is visible. To persist it, the user writes it into the authorization record at a path they name. Agents never create or modify that record. Agent reports, summaries and prior-session paraphrases never authorize action. If neither qualifying source is directly readable, physical work is BLOCKED. Do not treat observe permission as upload/mutation permission or expire a valid scoped record because a stage/session resumed. Before campaign writes verify target/route/address and compatible ID; re-establish identity after power/reset/reconnect/rebind or continuity loss, and preserve target continuity before each write. Declared mux routing may change under the owner's contract; no other undeclared device may be probed or mutated. On an EVM, retain exclusive bus ownership and prior-programming provenance.
- Run finite mode/cycle/averaging and limits/ALERT/offset volatile trials only when model supports them; verify write-readback, measurement fresh evidence and each restoration step. Never unlock or program EEPROM.
- Test disconnect/reconnect/power-cycle recovery only with an explicitly suitable fixture and quiesced or isolated bus. TMP117 SNOSD82D section 7.5.3.1 (PDF p.20) forbids connecting the device during active communication; do not hot-plug it into a running shared bus. Record acquisition counts, observed readiness and timing; these chips have no conversion sequence counter, so equal temperatures or a DATA_READY bit cannot establish how many conversions were missed or duplicated.
- After reported power loss stop using old trust, cancel/take any result and call argument-free `invalidateDeviceState()`. Restore stable power, then explicitly recover. FIRST_ACK establishes a new internal origin at a successful compatible read in this operation; no caller timestamp, old bind time or pre-cycle origin is accepted. Require stable power/no outside reset through dependent operations. A complete firmware reboot instead starts with a new binding/clock epoch and missing proof.
- Every failed/aborted trial attempts bounded restoration only while the same target/route, transport and locked/not-busy EEPROM state remain established. Refuse unsafe restoration after identity loss or uncertain lock state, retain the baseline for an operator, and report separate primary/restoration failures with observed state (or unknown when unreadable). Never send a reset or raw preimage write as unconditional cleanup.
- For a trial that temporarily changes an unmanaged offset, capture a valid original raw offset before changing it. Restore that exact value through the typed guarded offset path, verify readback, then restore unmanaged status. Clearing the management flag alone does not restore the sensor register. Test this sequence, partial restore failure and no-safe-preimage refusal; no raw-write bypass is permitted.
- A sensor unavailable at stage 40 leaves this stage BLOCKED; prepare runner commands and guard tests without producing a false hardware PASS.

- Where the authorized fixture permits, add latch acknowledgement/re-arm, all alert routing/polarity modes, averaged-conversion timing/partial abort and full-profile recovery trials. Qualify physical pin behavior separately from decoded flags and keep the startup/EEPROM guard/restoration policy in every trial.
- Track source-unknown questions (write-phase behavior, continuous TEMP byte coherence, offset versus limit comparator) with exact fixture/revision/method and observed limits. A few successful observations cannot prove universal atomicity. Leave unavailable evidence NOT RUN; do not replace it with simulator assumptions or an unrequested destructive campaign.
- Where the authorized fixture permits, record MOD before, during and after an owned one-shot, and soft-reset register/lock observations after the selected policy wait. These observations do not turn an undocumented readback/reload/relock assumption into a universal silicon guarantee. Such research is optional evidence, not permission for EEPROM writes or a requirement to manipulate EUN.
- Optional exact-part observations include TMP116 AVG=64 comparator-flag changes relative to observed DATA_READY, and DATA_READY/alert-mode flags after SD entry. Record the read order and its destructive effects; a missed ready indication or sampled timing correlation cannot prove the absence of intervening events. Mark these observations NOT RUN when the authorized fixture cannot establish suitable conditions. They must not bypass guards, create unapproved thermal conditions or become mandatory silicon-proof exit criteria.
- Keep exact threshold-equality cases mandatory in deterministic native tests; physical equality is optional when the fixture can establish it. Offset saturation trials must be physically achievable: a room-temperature fixture can exercise positive saturation, while negative saturation needs a sufficiently subzero input even with the minimum offset. Record unsuitable-fixture cases NOT RUN. Apply the source-backed conversion wait policy before polling; any mid-conversion research traffic is explicit and cannot inherit an unverified precision claim.

### Recommended defaults (proposed 2026-12-07)

The owner's grant overrides these. A grant may adopt them by reference, but
the runner still needs its structured scope fields.

- **Scope.** The stage 40 head on COM3 (TMP117AIDRVR at 0x4B, direct route)
  with `observe`, the volatile campaign classes and `exclusive=yes`: no other
  bus master and no other session on the port for the whole run. Never
  address the peers. `power-cycle` only when the grant names the power
  method; otherwise run recovery as invalidate and reconnect without power
  loss and keep the power-loss row NOT RUN.
- **Order.** Dry run, then read-only observation and polling, then one
  volatile campaign at a time: mode and one-shot, averaging, limits and
  alert latches, offset. Each campaign ends with verified restoration before
  the next starts. Recovery follows, and the soak runs last.
- **Bus rates.** The owner's main rate is 400 kHz, the head's design rate
  (2026-12-07): run every campaign and the long soak at 400 kHz. Repeat the
  observation, each volatile campaign and a 1 h soak segment at 100 kHz to
  complete the rate list. Never above 400 kHz. The 400 kHz direct `0x4B` S3
  image from source `74fb5da` is in the inventory.
- **Soak.** A 10 min smoke run, then 8 h continuous at the power-on 1 s cycle
  with AVG 8, reading TEMP after each DATA_READY (about 28,800 samples), and
  1 h of managed one-shots at 1 s intervals, through stage 67's soak entry
  points. The read-only READY soak (`--soak-ready`) already exists; on
  2026-12-07 it passed 8 h at 400 kHz and 1 h at 100 kHz on this head under
  the stage 40 read-only grant (see PROGRESS). Rerun it here only when that
  evidence is superseded. The December 7 fixture showed more long READY
  intervals with denser CONFIG polling. Keep the default poll spacing and
  apply the 1% limit to inferred missing indications. Take a counter snapshot
  every 10 min. PASS needs every record complete, no unexpected NACK or timeout,
  consecutive samples within 1 °C, every value between 0 and 60 °C, READY
  spacing within the runner window and no writes beyond the campaign's own.
  A lost record fails the run. The report states whether the host link or
  the sensor transfer lost it.
- **Stops.** Identity or route change, EEPROM_UL not locked and idle, a
  write readback mismatch, failed restoration, continuity loss, or a sensor
  transport error during a mutating step. Attempt the bounded restoration
  once where this stage allows it, then stop, keep the baseline and report.
  Never retry a failed write.
- **End state.** The captured baseline verified by masked compare (on this
  head the power-on profile: CONFIG `0x0220`, THIGH `0x6000`, TLOW `0x8000`,
  OFFSET 0), unmanaged calibration untouched, and the firmware left as found
  or as the grant states.
- **Evidence.** Commit each run's summary, manifest and the grant digest
  under `docs/hil/`. Keep multi-hour raw transcripts outside the tree with
  stage 67's external archive option, and commit their hashes, location and
  per-10-minute aggregates.

## Verification and exit criteria

Verify actual physical transcripts, no EEPROM write/protection violations, restored writable fields/limits and supported offset, finite acquisition counters and failure handling. Compare CONFIG through the approved mask and canonical mode encoding; read-to-clear flags, busy status, self-clearing reset and one-shot transitions cannot equal an arbitrary raw preimage. See TMP117 Tables 7-6/7-10 (PDF pp.27-30), corresponding TMP116 Table 6 and TMP119 Table 8-5. Qualify per exact tested part and fixture only.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [EVIDENCE.md](EVIDENCE.md),
[VERIFICATION.md](VERIFICATION.md), [DELEGATION.md](DELEGATION.md) and
[SOURCE_MAP.md](SOURCE_MAP.md) for the relevant code and sources. The lead owns
shared API/architecture, integration, progress and Git; delegate only disjoint
read-only audits, feature tests or implementation under frozen interfaces.
Update public Doxygen and affected guides in the same stage as source changes.
Do not run sibling suites. Follow COMMON for remote-CI dispatch/poll/wait policy; preserve automatic triggers.

## Checkpoint and report

For each closed software unit, run appropriate focused local checks; inspect
both working and staged diffs; record actual commands, versions, commit and
PASS/FAIL/NOT RUN/BLOCKED. Write `docs/reports/prompt_41.md` with sources,
owned artifacts, named test cases and open evidence gates. Update
`docs/prompts/PROGRESS.md`, commit and sync verified meaningful work on the existing checked-out branch
when authenticated upstream is configured, and verify synchronization. Keep
missing physical/SDK evidence explicit; never claim tests not run.
