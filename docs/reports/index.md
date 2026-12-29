# Qualification reports

[Audit corrections](audit-corrections.md) records the host runner fixes,
regression checks and remaining evidence for all twelve open decisions.

[Audit findings on main](audit-triage.md) separates remaining evidence
gaps from corrected defects and unsupported claims. See the individual
[design](audit-design.md) and [implementation](audit-implementation.md)
decisions and the [failed or blocked runs](audit-implementation.md#failed-and-blocked-physical-runs).

[Stage 44](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/reports/prompt_44.md) completed the independent review.
[Software](https://github.com/janhavelka/TMP11x/actions/runs/51073050637)
and [scope](../feature-coverage.md#stage-44-audit) passed.
The [COM3 record](../hil/2026-12-22-likal-coils-u2-com3/README.md)
covers the reversible checks, timing limits and independent sensor and
controller restoration. Hardware remains PARTIAL. See [open work](../prompts/PROGRESS.md#open-work).

[Stage 78](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/reports/prompt_78.md) completed the independent scope audit.
All twelve decisions stand. The [matrix](../feature-coverage.md#stage-78-audit)
and [owner guide](../owner-operations.md#clock-and-work-by-api) now
distinguish synchronous state from job state and tracked attempts from
sensor dispatch. All 90 tests passed locally and on both hosted compilers.
The [manual COM3 checks](../prompts/START_HERE.md#manual-com3-hil-before-stage-44)
remain separate from the software verdict.

[Stage 77](https://github.com/janhavelka/TMP11x/blob/adab89e2d510238b909ab39976a57a203f871179/docs/reports/prompt_77.md) verified the no-change outcome. All 90 host
tests, seven external consumer runs and the separate paired test passed.
Both archive payloads, installed symbols and executable sizes matched
[stage 75](../feature-coverage.md#stage-75-comparison).

[Stage 76](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/reports/prompt_76.md) completed the responsibility inventory.
All 90 local tests and seven external consumer runs passed. The review
found no justified cuts and recorded an [IDF boot availability issue](../feature-coverage.md#ordered-gaps)
for stage 35.

[Stage 75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md) completed the independent [chip feature audit](../feature-coverage.md#stage-75-comparison).
[All eight jobs](https://github.com/janhavelka/TMP11x/actions/runs/51045224765)
passed at `675d8cb`. GCC and Clang each ran 90 tests. The reviewed
[firmware selection](../firmware-cli-handoff.md#reviewed-v2-applications)
replaces the earlier v2 builds. Hardware qualification remains partial.

[Stage 71](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/reports/prompt_71.md) completed the [six-model inventory](../feature-coverage.md#chip-test-map).
[Stage 72](https://github.com/janhavelka/TMP11x/blob/b883632071db564214ac59a13de13f16d13b831c/docs/reports/prompt_72.md) closed its four native test gaps. All 83 Release
tests and 11 focused Debug tests passed locally. [Stage 73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/reports/prompt_73.md) closed
the five CLI, runner and image gaps. All 90 Release tests passed.
The [inventory](../accepted-images.json) now includes the 25 reviewed
v2 applications from the final audit and [four subsequent timing builds](../firmware-cli-handoff.md#s3-timing-builds). [Stage 74](https://github.com/janhavelka/TMP11x/blob/d53594fab672f879976bb0db12a18c3f7fbe2a37/docs/reports/prompt_74.md) closed the standalone consumer
gap. The [three clients](../testing.md#protected-consumers), 90 host tests
and [nine target links](../firmware-cli-handoff.md#consumer-link-baseline)
passed locally. The [remaining gaps](../feature-coverage.md#ordered-gaps)
cover policy review and physical qualification.

The [development history](../development-history.md#retired-stages) preserves
completed stage reports and [design reviews](../development-history.md#prompt-reviews).
See [progress](../prompts/PROGRESS.md) for all unfinished stages.

The [chip promptset review](chip-promptset-review.md) records independent
findings on feature coverage, scope reduction and execution order.

| Scope | Status | Evidence | Remaining gate |
|---|---|---|---|
| [34 — Arduino adapters and observation example](prompt_34.md#checks-before-and-after-dispatch) | PARTIAL | At `aa1737f` all 13 [protocol 2 links](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-20) and eight S3 flash sets passed locally. The 83 host suites include the new admission and retirement tests. | Hard callback timing and post-fault controller quiescence need finite SDK bounds and [authorized measurements](../testing.md#arduino-callback-qualification). |
| [35 — Native ESP-IDF adapter and examples](prompt_35.md#phase-d-acceptance) | PARTIAL | All 32 native tests and five S2/S3 links passed at `f0b5cc8`, including the two-device S3 image. Image identities and ELF digests were verified. | Hard callback wall time and terminal controller quiescence after a fault remain BLOCKED. |
| [40 — Read-only hardware qualification](prompt_40.md#physical-session-2026-12-05) | PARTIAL | The December 5 bench campaign and December 7 stock IDF/Arduino campaigns observed the COM3 TMP117 at 0x4B with zero data-write attempts. Read-only soaks ran at 400 and 100 kHz. | Other models, already-asserted alert latches under the read-only recipe, power-on transients, mux route, electrical and accuracy checks remain open. |
