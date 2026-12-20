# Evidence reports

The [development history](../development-history.md#retired-stages) links
the completed prompts and reports at their last revisions. The table keeps
the partial stage reports and the design review for stage 70.

| Scope | Status | Evidence | Remaining gate |
|---|---|---|---|
| [34 — Arduino adapters and observation example](prompt_34.md#checks-before-and-after-dispatch) | PARTIAL | At `aa1737f` all 13 [protocol 2 links](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-20) and eight S3 flash sets passed locally. The 83 host suites include the new admission and retirement tests. | Hard callback timing and post-fault controller quiescence need finite SDK bounds and [authorized measurements](../testing.md#arduino-callback-qualification). |
| [35 — Native ESP-IDF adapter and examples](prompt_35.md#phase-d-acceptance) | PARTIAL | All 32 native tests and five S2/S3 links passed at `f0b5cc8`, including the two-device S3 image. Image identities and ELF digests were verified. | Hard callback wall time and terminal controller quiescence after a fault remain BLOCKED. Stage 36 can consume the verified source. |
| [40 — Read-only hardware qualification](prompt_40.md#physical-session-2026-12-05) | PARTIAL | The December 5 bench campaign and December 7 stock IDF/Arduino campaigns observed the COM3 TMP117 at 0x4B with zero data-write attempts. Read-only soaks ran at 400 and 100 kHz. | Other models, already-asserted alert latches under the read-only recipe, power-on transients, mux route, electrical and accuracy checks remain open. |
| [63 — Bus, EEPROM and runner audit](prompt_63.md) | PARTIAL | Three reviewers rechecked `d1f5181`. Fixed serial unlock and segment admission checks. Release and UBSan each passed 83/83. Rechecked 30 images, 25 receipt imports and 16 flash sets. | Verify all eight CI jobs on the final AgentCore SHA, including PlatformIO packing and GitHub dependency acquisition. |
| [Review of prompts 69 and 70](audit-prompts-69-70.md) | COMPLETE | Two independent audits of the new trace and timing prompts; every finding accepted | Stages 69 and 70 answer the open questions |

See [PROGRESS.md](../prompts/PROGRESS.md) for scheduled audit stages and
current execution status and fixture-specific qualification gates.
