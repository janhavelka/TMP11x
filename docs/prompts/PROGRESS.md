# TMP11x implementation progress

**Final review COMPLETE · software and scope PASS · physical PARTIAL.**
The [manifest](SEQUENCE.json) lists 71 retired stages and eight deferred stages.
Stage 68 requires an explicit owner request after every other stage is COMPLETE or CLOSED.

**December 29 maintenance.** The [offline audit and recheck](../reports/audit-corrections.md)
corrected Windows fixture paths, reset and restoration checks, direct segment
admission and READY trace validation. [All eight jobs passed](https://github.com/janhavelka/TMP11x/actions/runs/52517036391)
on `83880bd`. The [twelve open questions](../reports/audit-corrections.md#open-items)
still require vendor or physical evidence. No hardware ran in this audit.

**December 24 release.** [1.1.0](https://github.com/janhavelka/TMP11x/releases/tag/v1.1.0)
followed the December 23 [timing tests](../hil/2026-12-23-likal-coils-u2-com3/timing.md).
The [inventory](../accepted-images.json) holds 29 protocol 2 applications
and 52 protocol 1 records. Use the [changelog](../../CHANGELOG.md) for
later changes and [physical retest rules](HANDOFFS.md#physical-retests)
for any new run.

**Last numbered checkpoint** — [Stage 44](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/reports/prompt_44.md) fixed
one-shot evidence, EEPROM shadow checks during restoration, S3 receive
saturation and IDF session admission. CI passed all eight jobs on
[the fix](https://github.com/janhavelka/TMP11x/actions/runs/51073050637)
and [receipt integration](https://github.com/janhavelka/TMP11x/actions/runs/51074949389).
Both hosted compilers and the local suite passed 90/90.
The [matrix](../feature-coverage.md#stage-44-audit) and [COM3 evidence](../hil/2026-12-22-likal-coils-u2-com3/README.md)
keep model and timing limits explicit.

The [development history](../development-history.md) links the retired
stages. The [report index](../reports/index.md) summarizes the feature
and scope audits and their remaining evidence requirements.

## Open work

| Open stage | Objective | Current state and evidence |
|---|---|---|
| [34](deferred/34_arduino-examples.md) | Arduino adapters and observation example | PARTIAL — [Checks before and after dispatch](../reports/prompt_34.md#checks-before-and-after-dispatch) at `aa1737f`. All 13 Arduino links, eight S3 flash sets, 12 focused tests and 83 host suites passed locally. Hard callback timing and post-fault controller quiescence remain BLOCKED pending finite SDK bounds and [authorized measurements](../testing.md#arduino-callback-qualification). The owner declined a logic analyzer on 2026-12-07. |
| [35](deferred/35_idf-examples.md) | Native ESP-IDF adapter and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_35.md#phase-d-acceptance). All 32 native tests and five S2/S3 links passed at `f0b5cc8`. Hard callback timing and post-fault quiescence remain NOT RUN. The owner declined a logic analyzer on 2026-12-07. Stage 44 closed the zero-session boot issue under [item 12](../feature-coverage.md#ordered-gaps). |
| [40](deferred/40_hil-readonly.md) | Read-only hardware qualification | PARTIAL — One owner-confirmed TMP117 (TMP117AIDRVR, ID `0x0117`) at `0x4B` passed identity, CONFIG, TEMP, DATA_READY read-to-clear and EEPROM-shadow observations with zero data writes. TMP116/N, TMP117M/N, TMP119 and alert latches NOT RUN. [Physical record](../reports/prompt_40.md#physical-session-2026-12-05) |
| [70](deferred/70_hil-ready-timing.md) | Trace-based timing and DATA_READY loss on hardware | PARTIAL — [COM3 captures](../hil/2026-12-21-likal-coils-u2-com3/README.md) include all four profiles. The primary IDF qualification exceeded the read limit. The [new v2 runs](../hil/2026-12-23-likal-coils-u2-com3/timing.md) qualify their own schedules. Preserve the earlier primary and remaining analysis in 70. COM18 remains held. |
| [79](deferred/79_hil-reversible.md) | Outstanding reversible hardware tests | PARTIAL — [COM3 evidence](../hil/2026-12-22-likal-coils-u2-com3/README.md) includes four reversible profiles, repeats and reboot. Pin, coherence, controlled offset tests and additional models need suitable fixtures. |
| [64](deferred/64_hil-nonvolatile-bus.md) | Physical adoption, EEPROM programming and bus-wide qualification | PARTIAL — [COM3](../hil/2026-12-22-likal-coils-u2-com3/stress.md) passed warm adoption, retained TEMP, comparator reset and issuance only. Cold adoption, trigger-only, THIGH marker, scratch, programming and bus-wide cases remain [NOT RUN](../hil/2026-12-22-likal-coils-u2-com3/stress.md#unperformed-cases). |
| [65](deferred/65_audit-64.md) | Audit prompt 64 | NOT_STARTED — awaits the stage 64 record and separate audit. |
| [68](deferred/68_repository-cleanup-release.md) | Repository cleanup and release preparation | NOT_STARTED — Releases 1.0.0 and 1.1.0 left final cleanup open. Start only at the owner's request once every other stage is COMPLETE or CLOSED. Removal and tagging each need separate approval. |

## Fixture evidence

Only an original grant under [COMMON](COMMON.md#blocked-tasks-and-the-final-verdict)
authorizes physical work. These records document previous runs.

- **December 23, COM3 timing** — [Updated S3 images](../hil/2026-12-23-likal-coils-u2-com3/timing.md)
  passed all 16 console cases and 15 of 16 firmware AVG cases.
  IDF 400 kHz passed 20/20 at 1 ms and 20/20 at 2 ms. All 204 traces
  met schedule limits. Eighteen had no feasible fit. Both profiles
  passed at 5 ms on all four images. Sensor and MCU restoration verified.
- **December 22–23, COM3** — [Follow-up trials](../hil/2026-12-22-likal-coils-u2-com3/stress.md)
  covered all eight CONV codes on Arduino, two addressed reset routes
  and 31 verified reversible restorations. Timing on those images remains inconclusive.
  The first long watch failed on a 98 ms window boundary. A separate
  [12-hour watch](../hil/2026-12-23-likal-coils-u2-com3/README.md) passed
  with 432,001 TEMP reads and zero data writes. Both attempts restored and
  verified the original controller image. EEPROM shadows checked read-only.
- **December 22, protocol 2** — [COM3 evidence](../hil/2026-12-22-likal-coils-u2-com3/README.md) on TMP117 DRV.
  Arduino and ESP-IDF at 100 and 400 kHz passed read-only and reversible
  checks. Eight short soaks collected 1,118 samples. The initial post-adoption
  observation failed before polling. Timing remains inconclusive. All 22
  writing runs verified sensor restoration. Original 4 MiB controller
  image restored and verified independently.
- **COM3** — The owner confirmed a TMP117AIDRVR at `0x4B`.
  [Read-only campaigns](../reports/prompt_40.md#stock-runner-rerun-2026-12-07)
  ran on Arduino and ESP-IDF. [READY soaks](../hil/2026-12-07-likal-coils-u2-com3/README.md#read-only-soak-400-khz-main-and-100-khz)
  with median intervals of 47 and 48 ms before READY inferred 11/28,811
  missing indications at 400 kHz and 9/3,609 at 100 kHz.
  The clear edge remains unknown. [Volatile tests](../hil/2026-12-08-likal-coils-u2-com3/README.md)
  included a 3,600-shot soak and verified restoration.
  [ESP-IDF](../hil/2026-12-09-likal-coils-u2-com3/README.md) repeated the campaigns.
- **December 21–22** — [COM3](../hil/2026-12-21-likal-coils-u2-com3/README.md)
  passed functional checks on Arduino and IDF at both rates. Arduino at
  400 kHz passed all averaging cases. The read-only IDF watch recorded
  28,801 successful reads over eight hours. The original controller image
  was restored and verified. These protocol 1 runs give no v2 evidence.
- **COM18** — The [second unit](../hil/2026-12-09-likal-coils-com18/README.md)
  was TMP117-compatible. Its exact part remains unverified. Keep the
  restoration hold for [reboot run 093250](../hil/2026-12-10-likal-coils-com18/093250-bef95f806322/summary.json)
  pending an authorized zero-write boot and live readback. Run `093338` stopped before writing.
- **December 9–10** — [COM3](../hil/2026-12-10-likal-coils-u2-com3/README.md)
  and [COM18](../hil/2026-12-10-likal-coils-com18/README.md) each restored
  the baseline in 20 endurance iterations. COM3 had 20 inconclusive averaging
  results. Only the last retains the detail identifying AVG 1. COM18 had
  one inconclusive averaging result.
  The READY soaks, COM18 watch and COM3 one-shot soak each collected
  28,800 samples. The one-shot run lasted 9 h 11 min. Three MCU reboot
  trials passed with the sensor powered.
