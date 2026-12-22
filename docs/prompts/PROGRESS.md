# TMP11x implementation progress

**Next eligible stage** — [75, independent feature audit](75_audit-chip-features.md).
The [manifest](SEQUENCE.json) lists 65 retired stages, one completed checkpoint and thirteen open stages.
Run [chip features](CHIP_FEATURES.md) and then [scope reduction](SCOPE_REDUCTION.md)
before 44. Missing authorized fixtures constrain physical work separately.
Stage 68 requires an explicit owner request after every other stage is COMPLETE or CLOSED.

**Latest software checkpoint** — [Stage 74](../reports/prompt_74.md) is COMPLETE.
The [standalone clients](../testing.md#protected-consumers) passed seven runs
across source, archive and relocated installation. They cover all six BOM
selections, 71 device signatures and two shared TMP117 routes. All 90 host
tests passed. The [firmware baseline](../firmware-cli-handoff.md#consumer-link-baseline)
records two Arduino and seven native IDF links, including P4. Stage 75
owns independent review and the next hosted checkpoint.

[Stage 73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/reports/prompt_73.md) is COMPLETE.
The [six-model routes](../testing.md#offline-chip-recipes) and [THIGH
trial](../testing.md#witnessed-thigh-marker) passed locally. The 90
Release tests include CLI, fixture, PROGRAM and segment failures.
The [inventory](../accepted-images.json) adds 25 reviewed v2 applications
and retains 52 v1 records. See [the image handoff](../firmware-cli-handoff.md#reviewed-v2-applications)
for all 16 S3 flash sets. Stage 75 owns the next hosted check. Keep
the [physical gates](../testing.md#physical-case-handoff) open.

**Last hosted checkpoint** — The [stage 63 audit](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md)
closed on December 21. [All eight jobs passed at `bd5d16c`](https://github.com/janhavelka/TMP11x/actions/runs/50745157038).
GCC and Clang each passed 83 tests. The 30 firmware images, 25 protocol 2
receipts and 16 S3 flash sets were checked separately. That checkpoint
left the inventory at protocol 1.

The [changelog](../../CHANGELOG.md) distinguishes the December 11 release
from subsequent changes on `main`. See [feature coverage](../feature-coverage.md)
for model-specific support and [development history](../development-history.md)
for retired prompts, reports and reviews.

## Open work

| Open stage | Objective | Current state and evidence |
|---|---|---|
| [34](deferred/34_arduino-examples.md) | Arduino adapters and observation example | PARTIAL — [Checks before and after dispatch](../reports/prompt_34.md#checks-before-and-after-dispatch) at `aa1737f`. All 13 Arduino links, eight S3 flash sets, 12 focused tests and 83 host suites passed locally. Hard callback timing and post-fault controller quiescence remain BLOCKED pending finite SDK bounds and [authorized measurements](../testing.md#arduino-callback-qualification). The owner declined a logic analyzer on 2026-12-07. |
| [35](deferred/35_idf-examples.md) | Native ESP-IDF adapter and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_35.md#phase-d-acceptance). All 32 native tests and five S2/S3 links passed at `f0b5cc8`. Hard callback wall time and terminal controller quiescence after a fault remain NOT RUN residual obligations; the owner declined a logic analyzer on 2026-12-07. |
| [40](deferred/40_hil-readonly.md) | Read-only hardware qualification | PARTIAL — One owner-confirmed TMP117 (TMP117AIDRVR, ID `0x0117`) at `0x4B` passed identity, CONFIG, TEMP, DATA_READY read-to-clear and EEPROM-shadow observations with zero data writes. TMP116/N, TMP117M/N, TMP119 and alert latches NOT RUN. [Physical record](../reports/prompt_40.md#physical-session-2026-12-05) |
| [70](deferred/70_hil-ready-timing.md) | Trace-based timing and DATA_READY loss on hardware | PARTIAL — [COM3 captures](../hil/2026-12-21-likal-coils-u2-com3/README.md) include all four profiles. The primary IDF qualification exceeded the read limit. Reconcile remaining analysis and retests in 70. COM18 remains held. |
| [74](74_firmware-consumer.md) | Standalone consumer | COMPLETE — [relocated clients and target links](../reports/prompt_74.md). |
| [75](75_audit-chip-features.md) | Independent feature audit | NOT_STARTED — baseline for reduction. |
| [76](76_scope-inventory.md) | Scope inventory | NOT_STARTED — classify responsibilities and justify candidates. |
| [77](77_reduce-library-scope.md) | Conditional reduction | NOT_STARTED — retain protected functionality even if no cuts qualify. |
| [78](78_audit-library-scope.md) | Independent scope audit | NOT_STARTED — compare with 75. |
| [79](deferred/79_hil-reversible.md) | Outstanding reversible hardware tests | NOT_STARTED — needs a qualified fixture, stock routes and exclusive action grants. |
| [64](deferred/64_hil-nonvolatile-bus.md) | Physical adoption, EEPROM programming and bus-wide qualification | NOT_STARTED; each campaign needs an owner grant naming the action, unit and reload path; routed and multi-responder campaigns need runner support. |
| [65](deferred/65_audit-64.md) | Audit prompt 64 | NOT_STARTED; fixture-dependent |
| [44](44_final-independent-audit.md) | Final independent audit | NOT_STARTED — reviews stages 56–67, 69 and 71–78 and available 40/41/54/64/65/70/79 physical evidence; absent physical results keep the overall result PARTIAL. |
| [68](deferred/68_repository-cleanup-release.md) | Repository cleanup and release preparation | NOT_STARTED — The early 1.0.0 release left full cleanup open. Start only at the owner's request once every other stage is COMPLETE or CLOSED. Removal and tagging each need separate approval. |

## Fixture evidence

Only an original grant under [COMMON](COMMON.md#blocked-tasks-and-the-final-verdict)
authorizes physical work. These records document previous runs.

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
  restoration hold for reboot run `093250` until the runner obtains
  authorized live readback. Run `093338` stopped before writing.
- **December 9–10** — [COM3](../hil/2026-12-10-likal-coils-u2-com3/README.md)
  and [COM18](../hil/2026-12-10-likal-coils-com18/README.md) each restored
  the baseline in 20 endurance iterations. AVG 1 timing was inconclusive
  throughout on COM3. COM18 had one inconclusive averaging result.
  The READY soaks, COM18 watch and COM3 one-shot soak each collected
  28,800 samples. The one-shot run lasted 9 h 11 min. Three MCU reboot
  trials passed with the sensor powered.
