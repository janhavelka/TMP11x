# Evidence reports

The [development history](../development-history.md#retired-stages) links
the completed prompts and reports at their last revisions. The table keeps
the partial stage reports, the latest audit and the design review for stage 70.

| Scope | Status | Evidence | Remaining gate |
|---|---|---|---|
| [34 — Arduino adapters and observation example](prompt_34.md#checks-before-and-after-dispatch) | PARTIAL | At `aa1737f` all 13 [protocol 2 links](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-20) and eight S3 flash sets passed locally. The 83 host suites include the new admission and retirement tests. | Hard callback timing and post-fault controller quiescence need finite SDK bounds and [authorized measurements](../testing.md#arduino-callback-qualification). |
| [35 — Native ESP-IDF adapter and examples](prompt_35.md#phase-d-acceptance) | PARTIAL | All 32 native tests and five S2/S3 links passed at `f0b5cc8`, including the two-device S3 image. Image identities and ELF digests were verified. | Hard callback wall time and terminal controller quiescence after a fault remain BLOCKED. Stage 36 can consume the verified source. |
| [40 — Read-only hardware qualification](prompt_40.md#physical-session-2026-12-05) | PARTIAL | The December 5 bench campaign and December 7 stock IDF/Arduino campaigns observed the COM3 TMP117 at 0x4B with zero data-write attempts. Read-only soaks ran at 400 and 100 kHz. | Other models, already-asserted alert latches under the read-only recipe, power-on transients, mux route, electrical and accuracy checks remain open. |
| [63 — Bus, EEPROM and runner audit](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md) | COMPLETE | [Eight CI jobs](https://github.com/janhavelka/TMP11x/actions/runs/50742544598) passed at `e4b5a78`. Verified the runner fixes, packaging, 30 links, 25 receipt imports and 16 flash sets. | Stage 64 owns physical trials. |
| [Review of prompts 69 and 70](audit-prompts-69-70.md) | COMPLETE | Two independent audits of the new trace and timing prompts; every finding accepted | Stages 69 and 70 answer the open questions |

See [PROGRESS.md](../prompts/PROGRESS.md) for scheduled audit stages and
current execution status and fixture-specific qualification gates.
