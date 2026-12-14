# Evidence reports

Reports of the open stages. Finished stages were retired on 2026-12-11. Their
reports, the preparation audits and the 2026-11 promptset review stay in Git;
the [development history](../development-history.md) links each one at the
last commit that contains it.

| Scope | Status | Evidence | Remaining gate |
|---|---|---|---|
| [34 — Arduino adapters and observation example](prompt_34.md#phase-d-acceptance) | PARTIAL | All 31 native tests and four S2/S3 links passed at `7952d5c`. [Stage 52](prompt_52.md#phase-c--independent-review) subsequently corrected GPIO validation and Wire fault handling. | Hard callback wall time and post-fault controller quiescence are BLOCKED. Stage 38 owns CLI integration. |
| [35 — Native ESP-IDF adapter and examples](prompt_35.md#phase-d-acceptance) | PARTIAL | All 32 native tests and five S2/S3 links passed at `f0b5cc8`, including the two-device S3 image. Image identities and ELF digests were verified. | Hard callback wall time and terminal controller quiescence after a fault remain BLOCKED. Stage 36 can consume the verified source. |
| [52 — Firmware adapter and P4 audit](prompt_52.md#phase-d-acceptance) | COMPLETE | Both independent reviews and exact-revision acceptance are complete. All 33 native tests, twelve S2/S3/P4 firmware links, both portable consumers and the peer test passed at `c7fdcae`. | Stages 34/35 retain hard callback timing and post-fault controller quiescence. Stage 36 still needs the first busy-bus clear waveform and electrical margins. |
| [40 — Read-only hardware qualification](prompt_40.md#physical-session-2026-12-05) | PARTIAL | The December 5 bench campaign and December 7 stock IDF/Arduino campaigns observed the COM3 TMP117 at 0x4B with zero data-write attempts. Read-only soaks ran at 400 and 100 kHz. | Other models, already-asserted alert latches under the read-only recipe, power-on transients, mux route, electrical and accuracy checks remain open. |
| [41 — Volatile hardware qualification and soak](prompt_41.md) | COMPLETE | The COM3 TMP117 passed volatile trials at 400 and 100 kHz and a 3,600-shot soak at 400 kHz. READY soaks collected 28,800 and 3,600 samples. COM18 added a second compatible unit and a 3,600-shot soak at 100 kHz. | ALERT pin, in-shot MOD, sensor power loss and other models remain open. |
| [54 — Audit of physical qualification](prompt_54.md#phase-d-acceptance) | COMPLETE | Independent reviews covered 47 archived runs. All 48 native tests passed on clean source at `f8a61ae`. | Stage 40 remains PARTIAL across models. The COM18 restoration hold on run 093250 requires authorized live readback. |
| [43 — software CI checkpoint](prompt_43.md#phase-d-acceptance) | COMPLETE | Eight hosted jobs passed on `208715c`. Windows, GCC and Clang each passed 45 tests. Both package routes and 12 firmware links passed. | Stage 44 consumes this checkpoint. Physical qualification remains open. |
| [69 — firmware-timed READY trace](prompt_69.md#final-verification) | COMPLETE | All 48 native tests and eight CI jobs passed at `96c7b16`. Four archived S3 flash sets match `47de01b`. All 21 host captures passed replay. | Stage 70 requires an authorized fixture for physical timing. |
| [56 — full chip-feature contract](prompt_56.md#clean-source-acceptance) | COMPLETE | Three independent datasheet reviews confirmed the corrected contract. Clean-source acceptance passed all 48 native tests at `f56c85a`. | Stages 57–61 implement the contract. Stage 64 owns fixture evidence. |
| [57 — verify-only adoption](prompt_57.md#clean-source-acceptance) | COMPLETE | Release and UBSan trap each passed 51/51 tests at `9e02d03`. Both covered the [replay fix](prompt_57.md#phase-c-independent-review) on all six models. | Stage 58 consumes the API. Stage 61 owns CLI integration and stage 64 owns physical qualification. |
| [58 — owner-loop integration](prompt_58.md#clean-source-acceptance) | COMPLETE | Release and UBSan trap each passed 51/51 at `d33d676`. The shared-bus peer, 45-file archive and 18 firmware links passed locally. | [Stage 62](prompt_62.md) verified owner scheduling, readiness and refusal evidence. |
| [62 — audit of stages 56–58](prompt_62.md#clean-source-acceptance) | COMPLETE | The runner now blocks restoration after lost transfer attribution. Release and UBSan trap each passed 51/51 at `86770a6`. The peer, managed package and 18 firmware links passed. | Stage 59 consumes the audited contracts. Stage 64 owns physical qualification. |
| [59 — bus commands](prompt_59.md#clean-source-acceptance) | COMPLETE | Release and UBSan trap each passed 53/53 at `d65e883` after independent review and fixes. All 18 local firmware links passed with optional frames disabled. | Stage 60 connects EEPROM sessions to reset admission. Stage 61 owns CLI and runner commands. Stage 64 owns physical qualification. |
| [Review of prompts 69 and 70](audit-prompts-69-70.md) | COMPLETE | Two independent audits of the new trace and timing prompts; every finding accepted | Stages 69 and 70 answer the open questions |

See [PROGRESS.md](../prompts/PROGRESS.md) for scheduled audit stages and
current execution status and fixture-specific qualification gates.
