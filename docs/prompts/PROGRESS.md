# TMP11x implementation progress

**Next eligible stage** — [77, conditional reduction](77_reduce-library-scope.md).
The [manifest](SEQUENCE.json) lists 67 retired stages, one completed checkpoint and eleven open stages.
[Scope review](SCOPE_REDUCTION.md) precedes 44. Physical gates remain open.
Stage 68 requires an explicit owner request after every other stage is COMPLETE or CLOSED.

**Latest software checkpoint** — [Stage 76](../reports/prompt_76.md) is COMPLETE.
The evidence-only inventory found no justified cuts. Stage 77 has an
empty change list to verify against the [comparison set](../feature-coverage.md#stage-75-comparison).
All 90 registered tests and seven external consumer runs passed locally.
[Item 12](../feature-coverage.md#ordered-gaps) includes the separate IDF
zero-session retry finding for 35. The driver and runtime packages are unchanged.

**Last hosted checkpoint** — [Stage 75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md) is COMPLETE.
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
| [35](deferred/35_idf-examples.md) | Native ESP-IDF adapter and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_35.md#phase-d-acceptance). All 32 native tests and five S2/S3 links passed at `f0b5cc8`. Hard callback timing and post-fault quiescence remain NOT RUN. The owner declined a logic analyzer on 2026-12-07. Review repeated zero session values at ordinary IDF boot under [item 12](../feature-coverage.md#ordered-gaps). |
| [40](deferred/40_hil-readonly.md) | Read-only hardware qualification | PARTIAL — One owner-confirmed TMP117 (TMP117AIDRVR, ID `0x0117`) at `0x4B` passed identity, CONFIG, TEMP, DATA_READY read-to-clear and EEPROM-shadow observations with zero data writes. TMP116/N, TMP117M/N, TMP119 and alert latches NOT RUN. [Physical record](../reports/prompt_40.md#physical-session-2026-12-05) |
| [70](deferred/70_hil-ready-timing.md) | Trace-based timing and DATA_READY loss on hardware | PARTIAL — [COM3 captures](../hil/2026-12-21-likal-coils-u2-com3/README.md) include all four profiles. The primary IDF qualification exceeded the read limit. Reconcile remaining analysis and retests in 70. COM18 remains held. |
| [76](76_scope-inventory.md) | Scope inventory | COMPLETE — no justified cuts. |
| [77](77_reduce-library-scope.md) | Conditional reduction | NOT_STARTED — verify the no-change outcome against the reviewed baseline. |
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
