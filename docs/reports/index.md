# Evidence reports

The [development history](../development-history.md#retired-stages) links
the completed prompts and reports at their last revisions. The table keeps
the partial stage reports and the design review for stage 70.

| Scope | Status | Evidence | Remaining gate |
|---|---|---|---|
| [34 — Arduino adapters and observation example](prompt_34.md#phase-d-acceptance) | PARTIAL | All 31 native tests and four S2/S3 links passed at `7952d5c`. [Stage 52](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_52.md#phase-c--independent-review) subsequently corrected GPIO validation and Wire fault handling. | Hard callback wall time and post-fault controller quiescence are BLOCKED. Stage 38 owns CLI integration. |
| [35 — Native ESP-IDF adapter and examples](prompt_35.md#phase-d-acceptance) | PARTIAL | All 32 native tests and five S2/S3 links passed at `f0b5cc8`, including the two-device S3 image. Image identities and ELF digests were verified. | Hard callback wall time and terminal controller quiescence after a fault remain BLOCKED. Stage 36 can consume the verified source. |
| [40 — Read-only hardware qualification](prompt_40.md#physical-session-2026-12-05) | PARTIAL | The December 5 bench campaign and December 7 stock IDF/Arduino campaigns observed the COM3 TMP117 at 0x4B with zero data-write attempts. Read-only soaks ran at 400 and 100 kHz. | Other models, already-asserted alert latches under the read-only recipe, power-on transients, mux route, electrical and accuracy checks remain open. |
| [Review of prompts 69 and 70](audit-prompts-69-70.md) | COMPLETE | Two independent audits of the new trace and timing prompts; every finding accepted | Stages 69 and 70 answer the open questions |

See [PROGRESS.md](../prompts/PROGRESS.md) for scheduled audit stages and
current execution status and fixture-specific qualification gates.
