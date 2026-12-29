# TMP11x implementation progress

**Final review COMPLETE · software and scope PASS · physical PARTIAL.**
The [manifest](SEQUENCE.json) lists 71 retired stages and eight deferred stages.
Stage 68 requires an explicit owner request after every other stage is COMPLETE or CLOSED.

**December 23 follow-up** — S3 [timing firmware](../firmware-cli-handoff.md#s3-timing-builds)
reduced first-read latency and IDF console delays. The local suite
passed 90/90. All eight jobs passed on the
[firmware](https://github.com/janhavelka/TMP11x/actions/runs/51346516306)
and [receipt update](https://github.com/janhavelka/TMP11x/actions/runs/51348481837).

**Last numbered checkpoint** — [Stage 44](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/reports/prompt_44.md) fixed
one-shot evidence, EEPROM shadow checks during restoration, S3 receive
saturation and IDF session admission. CI passed all eight jobs on
[the fix](https://github.com/janhavelka/TMP11x/actions/runs/51073050637)
and [receipt integration](https://github.com/janhavelka/TMP11x/actions/runs/51074949389).
Both hosted compilers and the local suite passed 90/90.
The [matrix](../feature-coverage.md#stage-44-audit) and [COM3 evidence](../hil/2026-12-22-likal-coils-u2-com3/README.md)
keep model and timing limits explicit.

[Stage 78](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/reports/prompt_78.md) is COMPLETE.
Scope and feature parity passed. The audit corrected the [owner work
table](../owner-operations.md#clock-and-work-by-api) and matrix. All 90
host tests passed locally and under both compilers in the [eight-job input
run](https://github.com/janhavelka/TMP11x/actions/runs/51054228161) on `8beb2b1`.
Both frameworks have reviewed v2 S3 `address` and `bench` sets for
100 and 400 kHz. All twelve ordinary dry runs passed admission.
No hardware ran in 78.

[Stage 77](https://github.com/janhavelka/TMP11x/blob/adab89e2d510238b909ab39976a57a203f871179/docs/reports/prompt_77.md) is COMPLETE.
All twelve [inventory decisions](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/reports/prompt_76.md#ordered-decisions-for-77)
stood. [Verification](../feature-coverage.md#stage-77-verification) matched
the stage 75 payloads, symbols, commands and tests. All 90 host tests,
seven external runs and the separate paired test passed locally.
[Item 12](../feature-coverage.md#ordered-gaps) includes the separate IDF
zero-session retry finding for 35. The driver and packaged files are unchanged.

**Reviewed firmware baseline** — [Stage 75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md) is COMPLETE.
The [comparison set](../feature-coverage.md#stage-75-comparison) protects
all six models, 71 device signatures, 73 dispatch entries and 90 tests.
The audit corrected target continuity, restoration holds, soak timing
and Clang compatibility. [All eight jobs passed](https://github.com/janhavelka/TMP11x/actions/runs/51045224765)
on `675d8cb`. Each host compiler ran 90 tests. The 30 firmware links
include 25 [reviewed v2 applications](../firmware-cli-handoff.md#reviewed-v2-applications)
and 16 S3 flash sets. The selected builds replace the earlier v2 set.
Preserve all 52 v1 records and [physical restrictions](HANDOFFS.md#physical-retests).

The [changelog](../../CHANGELOG.md) distinguishes the December 11 release
from subsequent changes on `main`. See [feature coverage](../feature-coverage.md)
for model-specific support and [development history](../development-history.md)
for retired prompts, reports and reviews.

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
| [68](deferred/68_repository-cleanup-release.md) | Repository cleanup and release preparation | NOT_STARTED — The early 1.0.0 release left full cleanup open. Start only at the owner's request once every other stage is COMPLETE or CLOSED. Removal and tagging each need separate approval. |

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
  at 400 and 100 kHz inferred missing indications of about 0.04% and 0.25%.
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
