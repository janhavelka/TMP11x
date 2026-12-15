# Requirement-to-stage coverage

A planned prompt is **not** implementation evidence. This is a non-normative
navigation summary; [FULL_COVERAGE](FULL_COVERAGE.md) governs row IDs, owners
and the six canonical evidence columns. Use it with the per-part ledger
established in stage 5 and maintained through stage 44.
The mandatory [R/F/X inventory](FULL_COVERAGE.md) expands this summary to every
register field, protocol/physical requirement and intentional exclusion. No
row disappears merely because it is application-owned or lacks hardware.

| Requirement | Owner stages | Evidence to close |
|---|---|---|
| Current GitHub code and licensing audit | 1–2; every relevant stage | Exact commit/path and adoption decision |
| TI exact-part sources, revisions, hashes | 3–7; 44 | Original PDFs + manifest + page-backed ledger |
| TMP116/TMP117/TMP119 capability selection | 4–5; 13; 32 | Per-model identity and capability fixtures |
| Framework-independent C++17, I2C ownership | 8–12; 28–30; 42 | Native linked no-SDK/installed consumer |
| Ordinary-route protected writes and addresses | 7; 18; 23–26; 31–33; 56–61; 44 | Forbid writes to EEPROM_UL and mapped data words and callbacks at 0x00/0x0C. Guard and shadow reads are allowed. |
| Explicit EEPROM programming | 56, 60–61, 64 | [Commissioning policy](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults) requires verified locked shutdown before unlock and forbids conversions while unlocked. [Stage 56 acceptance](../reports/prompt_56.md#clean-source-acceptance) covers the planned write records and ordinary write denials. Stage 60 owns enforcement. [Stage 61](../reports/prompt_61.md#per-unit-programming-budget) checks reservation and restoration costs offline. The [host write journal](../reports/prompt_61.md#host-write-journal) preserves uncertain charges across process loss. Stage 64 owns fixture evidence. |
| Correct signed measurement and thresholds | 16–17; 21–22; 32–33 | Independent raw literal vectors |
| Addressed reset from UNKNOWN | 57, 61, 64 | [Stage 61](../reports/prompt_61.md#unverified-addressed-reset) checks the live CONFIG command, reset evidence and permission intersection. Stage 64 owns physical effects. |
| Trigger-only one-shot | 57, 61, 64 | [Stage 61](../reports/prompt_61.md#trigger-only-one-shot) separates acknowledgement, deadline and diagnostic READY on six models. MOD readback and active retrigger behavior still need physical evidence. |
| Retained TEMP | 56, 59, 61, 64 | [Stage 59](../reports/prompt_59.md) checks two-byte receive, ownership loss and DATA_READY. [Stage 61](../reports/prompt_61.md#retained-temp) checks the v2 route, adapter counters and [separate S3 builds](../reports/prompt_61.md#retained-temp-board-profiles). Physical evidence remains separate. |
| General-call reset | 56, 59–61, 64 | [Stage 59](../reports/prompt_59.md#segment-reset-checkpoint) checks the isolated callback, alias and session vetoes, timed idle evidence and per-device invalidation. The [host segment fixture](../reports/prompt_61.md#host-segment-actions) checks the confirmed command and named grant. The [S3 broadcast profile](../reports/prompt_61.md#direct-s3-segment-profiles) checks a single direct instance. [Serial replay](../reports/prompt_61.md#direct-serial-segment) checks aggregate ACK and pre-START refusal. |
| SMBus alert response | 56, 59, 61, 64 | [Stage 59](../reports/prompt_59.md#alert-response-checkpoint) checks lowest-address arbitration, termination, raw evidence and uncertainty across aliases. [Adapter tests](../reports/prompt_59.md#adapter-checks) cover independent enables and retirement. [Host scans](../testing.md#segment-rehearsal) check bounded prefixes, separate grants and receive counts. The [S3 ARA profile](../reports/prompt_61.md#direct-s3-segment-profiles) retains indeterminate responses. [Serial tests](../../test/test_hil_serial_segment.py) check actual prefixes against receive attempts. Physical tests remain open. |
| Startup and EEPROM-busy lock | 6–9; 14; 18–21; 23–25; 29–32; 41 | Operation-local 0x04 guard, internal FIRST_ACK/lifecycle invalidation and deterministic I2C traces; fixture evidence stays separate |
| Conversion cycle, average, mode, one-shot | 6; 20–21; 30 | Correct register/timing and fresh samples |
| Alert DATA_READY and destructive-read semantics | 6; 21–22; 26; 30; 56; 59 | Check stale readiness and CONFIG read-clear masks (`0xE000` in alert mode, `0x2000` in therm mode). Keep [ARA pin effects](../eeprom-and-reset-policy.md#operation-boundaries) separate from flag evidence. |
| TMP117/119 offset, not TMP116 offset | 4–5; 7–8; 16; 23; 25–26; 29; 32; 38; 41 | Opt-in management, unmanaged preservation, guard and TMP116 zero-I2C refusal |
| Safe EEPROM-backed shadow observations | 7; 24; 32 | Variant word maps; ordinary data-shadow writes forbidden, explicit stage 60 writes separately gated; no immutable-ID claim |
| Verified config, dirty trust, recovery | 18–19; 28–31 | Injected ambiguous-failure tests |
| Complete profile including limits and owned offset | 8; 18–19; 22–23; 25; 27; 29–33 | Per-field desired/observed trust, unmanaged offset provenance, nonfactory reset and partial replay tests |
| Field-level persistence and arbitrary shadow content | 5; 17; 24–25; 32 | MOD1 not stored; reset conflicts retained; no fabricated serial validity |
| Protocol/electrical limits and actual ADD0 straps | 4–6; 9; 12; 34–36; 40–42 | 1–400 kHz, separate hardware timeout, pointer/ACK/NACK and physical bus evidence |
| Accumulated average and alert latch re-arm | 6; 20–22; 32–33; 41 | All 32 timing pairs, partial-block abort, eight routing combinations |
| Exact-grade/package/accuracy conditions | 4; 32; 40–42 | Orderable ranges, supply/test/thermal conditions and source contradictions |
| Unspecified silicon transitions/coherence | 6; 19–23; 30–32; 41; 44 | Explicit unknowns/policies; no simulator proof of undocumented behavior |
| Excluded silicon capabilities and incompatible families | 4–7; 13; 22–26; 32–33; 38 | Named TMP114/TMP118 negative fixtures; explicit stage 59–60 operations require distinct frame enables |
| Cooperative bounded jobs and retained results | 9; 28–31 | Exact callbacks, deadline and tokens |
| Full native tested behavior | 32–33 | Registered strict CTest/native suite |
| Arduino, IDF, P4 examples | 34–36 | Full target links; unavailable BLOCKED |
| Shared CLI + Python HIL | 37–39, 61, 66–67, 69 | Native CLI and runner negative tests, [v1 receipts and synthetic v2 admission](../reports/prompt_61.md#protocol-2-image-admission), [clean ordinary v2 receipts](../reports/prompt_61.md#retained-temp-board-profiles), [retained receipts and dedicated scratch](../reports/prompt_61.md#dedicated-locked-scratch), [host PROGRAM jobs](../reports/prompt_61.md#host-program-jobs), [runner rehearsal](../reports/prompt_61.md#program-runner-rehearsal), [host restoration](../reports/prompt_61.md#host-reload-and-restoration), [controller restart](../reports/prompt_61.md#host-controller-restart), [native direct PROGRAM](../reports/prompt_61.md#native-direct-program), [owner journal](../reports/prompt_61.md#direct-program-journal), [S3 storage](../reports/prompt_61.md#s3-program-storage), [external owner](../reports/prompt_61.md#external-program-owner), [direct boot and restoration](../reports/prompt_61.md#direct-program-boot), [S3 startup and transport loss](../reports/prompt_61.md#s3-program-startup), [local assignment and USB](../reports/prompt_61.md#s3-unit-and-usb), [direct S3 firmware](../reports/prompt_61.md#s3-program-firmware), [offline serial boot](../reports/prompt_61.md#serial-program-boot), [protected paired reservations](../reports/prompt_61.md#protected-paired-reservations), [serial dispatch](../reports/prompt_61.md#serial-program-dispatch), [serial reload](../reports/prompt_61.md#serial-program-reload), [serial restoration](../reports/prompt_61.md#serial-program-restoration), [operator commands](../reports/prompt_61.md#program-operator-commands), the [READY trace host rehearsal](../reports/prompt_69.md#archive-import-and-host-rehearsal) and [trace acceptance at `96c7b16`](../reports/prompt_69.md#final-verification) |
| Real exact-part hardware qualification | 40–41 | Raw fixture transcripts and restoration evidence by unit and image. [Audit 54](../reports/prompt_54.md#phase-d-acceptance) records the remaining physical gates. |
| Register-write-free observation startup | 8; 14; 26; 34–40 | Bound-only diagnostics; no hidden init/reset; destructive reads disclosed |
| Restorable campaign state | 7; 17; 39; 41; 62 | Restore stable fields only. [Stage 62 regressions](../reports/prompt_62.md#phase-c-independent-review-2026-12-14) block restoration after a refused write, masked transport fault or unexplained transfer during a job or one-shot watch. Never replay flags or commands. |
| Packages, docs, one CI checkpoint, audit | 42–44 | Isolated consumers, exact CI SHA, final audit |
