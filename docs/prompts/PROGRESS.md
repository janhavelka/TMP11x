# TMP11x implementation progress

**State:** All six model selections support guarded initialization and recovery, configuration verification and dirty-state tracking, typed conversion settings and timing estimates, latest and fresh temperature reads, and explicit one-shot acquisition. The driver also supports signed temperature limits, therm hysteresis, retained alert events and optional ALERT pin sampling.
TMP117/M/N and TMP119 preserve unmanaged calibration and support guarded volatile offset writes. Fresh samples record the calibration used. TMP116/N refuses offset operations before I²C.
All six models support read-only observations of individual EEPROM shadows and a non-atomic snapshot with identity and lock/busy evidence.
TMP117/M/N and TMP119 support guarded addressed reset. TMP116/N refuses reset before I²C.
All six models support checked register reads after binding. An ordered dump checks identity first and retains completed words and possible flag loss on failure.
The synchronous API can apply a full settings profile, return the last sample with its original acquisition evidence, and measure its age using the bound clock.
The cooperative slot retains its terminal result until a matching take. Configuration jobs use the shared Apply phases. LATEST, CONTINUOUS_FRESH and ONE_SHOT use the shared Acquisition phases.
**Target:** 70 stages in manifest order, including 14 audit checkpoints. Stages 56–67 (added 2026-12-05 and 2026-12-07) generalize the HIL runner and extend the library to every documented chip feature before the final audit. Stages 69 and 70 (added 2026-12-10) add a firmware-timed DATA_READY trace and qualify conversion timing with it. Stage 68 (added 2026-12-07) runs last: repository cleanup and release preparation after testing and soaks. TMP117 is primary, with all six selected BOM-model capability gates covered by every relevant stage.
**Repository:** `main`, tracking `origin/main` at `https://github.com/janhavelka/TMP11x.git`.
**Preparation input HEAD:** `6c5e4496d5c896af689228d4bee4382a53c20626` (clean and synchronized at entry).
**Hardware:** Stage 40 is PARTIAL. On 2026-12-05 one Likal_coils head on COM3 answered at 0x4B with DEVICE_ID 0x0117 and passed the read-only campaign with zero sensor data writes. The owner confirmed a TMP117 (TMP117AIDRVR). On 2026-12-07 the stock runner repeated the read-only campaign with read-only polling and passed with the native IDF and the Arduino S3 image. [Rerun](../reports/prompt_40.md#stock-runner-rerun-2026-12-07) The owner then made 400 kHz the main rate and started the soak. Within the read-only grant, the runner's new `--soak-ready` mode passed a 10 min smoke soak, an 8 h soak (28,800 samples) at 400 kHz and a 1 h soak at 100 kHz with zero data writes. About 0.04% (400 kHz) and 0.25% (100 kHz) of READY indications went unobserved. At ordinary poll density, CONFIG reads overlapped the predicted conversion window for all 21 inferred missing indications. The exact clear edge remains unobserved. [Soak record](../hil/2026-12-07-likal-coils-u2-com3/README.md#read-only-soak-400-khz-main-and-100-khz) On 2026-12-08 the owner granted volatile writes and stage 41 passed the volatile campaigns at both rates and a 3,600-shot soak at 400 kHz with verified restoration. [Stage 41 record](../hil/2026-12-08-likal-coils-u2-com3/README.md) On 2026-12-09 IDF repeated the campaigns on COM3. The second, TMP117-compatible unit on COM18 passed the campaigns at 400 kHz and a 3,600-shot soak at 100 kHz. [IDF record](../hil/2026-12-09-likal-coils-u2-com3/README.md) · [Second unit](../hil/2026-12-09-likal-coils-com18/README.md) On 2026-12-09 and 2026-12-10 an unattended series ran on both boards: 8 h READY, watch and one-shot soaks, the second unit's 100 kHz campaigns, 20-iteration endurance loops and MCU reboot recovery with the sensor powered. Everything passed except averaging timing: AVG 1 stayed INCONCLUSIVE in every COM3 iteration on the IDF console and in one of 20 on COM18. [COM3 unattended](../hil/2026-12-10-likal-coils-u2-com3/README.md) · [COM18 unattended](../hil/2026-12-10-likal-coils-com18/README.md)
**Last completed stage:** 41 (volatile hardware qualification on the tested fixtures).
**Last update:** 2026-12-10. Stage 56 passed 46/46 native tests in the bench checkout at `0f63115`. Its clean-source acceptance and stage 54's separate acceptance remain open. [Stage 56](../reports/prompt_56.md#phase-d-acceptance) · [Stage 54](../reports/prompt_54.md)

Preparation evidence includes the [6b173cc second follow-up](../reports/audit-followup-6b173cc.md),
the [cb73740 follow-up](../reports/audit-followup-cb73740.md#response--2026-11-17),
[individual audit responses](audit.md#response--2026-11-17),
[full promptset audit](../reports/promptset-audit.md)
and [datasheet/functionality gap audit](../reports/feature-gap-audit.md).
The latest [handoff consistency audit](../reports/handoff-audit.md) assigns
every planned deliverable a producer and checks consumer dependencies.
Their exclusions of EEPROM programming, general-call reset and alert response
are superseded by the 2026-12-05 owner direction; see the
[stage 56 contract record](../reports/prompt_56.md) and the
[extension review response](audit-full-feature-extension.md#response--2026-12-07).

| Stage range | Objective | Current state and evidence |
|---|---|---|
| 1 | Current sibling API/ownership audit | COMPLETE — [report](../reports/prompt_1.md) |
| 2 | Toolchain/package/prompt workflow audit | COMPLETE — [report](../reports/prompt_2.md) |
| 3 | Official source intake | COMPLETE — [report](../reports/prompt_3.md); optional TI code access gaps retained |
| 4 | Model identity and board integration | COMPLETE — [report](../reports/prompt_4.md), [variant contract](../variants.md), [board guide](../board-integration.md) |
| 5 | Per-model register, field and feature ledger | COMPLETE — [report](../reports/prompt_5.md), [register ledger](../registers/tmp11x.json), [feature coverage](../feature-coverage.md), [validator](../../tools/check_register_ledger.py) |
| 6 | Conversion timing, freshness and alert behavior | COMPLETE — [report](../reports/prompt_6.md), [behavior contract](../device-behavior.md), [literal vectors](../registers/behavior-vectors.json) |
| 7 | EEPROM and reset safety policy | COMPLETE — [report](../reports/prompt_7.md), [safety policy](../eeprom-and-reset-policy.md), [register ledger](../registers/tmp11x.json). TMP116 POR busy and addressed-reset effects remain open. |
| [45](45_audit-1-7.md) | Audit prompts 1–7 before freezing the API | COMPLETE — [report](../reports/prompt_45.md), including independent findings, fixes and final checks. Open silicon evidence and later qualification gates remain recorded. |
| [8](8_api-architecture.md) | Public API and variant architecture | COMPLETE — [report](../reports/prompt_8.md), [API contract](../api-contracts.md), [architecture](../architecture.md) |
| [9](9_owner-deadline-contract.md) | Cooperative ownership, timing and result contract | COMPLETE — [report](../reports/prompt_9.md), [owner contract](../owner-operations.md) and eleven acceptance traces |
| [46](46_audit-8-9.md) | Audit prompts 8–9 before production code starts | COMPLETE — [report](../reports/prompt_46.md), independent reviews, contract corrections and repeat acceptance checks |
| [10](10_package-foundation.md) | Independent C++17 library foundation | COMPLETE — [report](../reports/prompt_10.md), [host test entrypoint](../testing.md), version tools and verified source exports |
| [11](11_status-values.md) | Portable Status, model and value types | COMPLETE — [report](../reports/prompt_11.md), six model selections, shared capability table and strict Release acceptance |
| [12](12_i2c-register-transport.md) | Bounded 16-bit I2C register transport | COMPLETE — [report](../reports/prompt_12.md), six-model command table, private transport and reusable register fixture. All eight Release tests and the tests-off consumer passed. |
| [13](13_identity-selection.md) | Validate device family for the selected BOM model | COMPLETE — [report](../reports/prompt_13.md). All nine Release tests and the tests-off consumer passed. |
| [14](14_binding-lifecycle.md) | Bus-silent binding, teardown and public identity diagnostics | COMPLETE — [report](../reports/prompt_14.md). All ten Release tests and the tests-off consumer passed. |
| [15](15_passive-health.md) | Passive transport health | COMPLETE — [report](../reports/prompt_15.md). All six model selections recovered from OFFLINE on an ordinary tracked read. All 11 Release tests and the tests-off consumer passed. |
| [16](16_temperature-codec.md) | Signed temperature and threshold codecs and latest reads | COMPLETE — [report](../reports/prompt_16.md). All 65,536 register words round-tripped. Latest-read tests covered all six models and preserved the previous sample on failure or expiry. All 13 Release tests and the tests-off consumer passed. |
| [17](17_config-codecs.md) | Type-safe CONFIG codecs and validation | COMPLETE — [report](../reports/prompt_17.md). All 3,072 steady profiles matched their expected encodings across six models. All 14 Release tests and the tests-off consumer passed. |
| [47](47_audit-10-17.md) | Audit prompts 10–17 before initialization writes | COMPLETE — [report](../reports/prompt_47.md#phase-d-acceptance). Corrected the CMake 3.16 host test command. All 14 Release tests, the extracted consumer and all 393,216 public identity cases passed. |
| [18](18_safe-initialize.md) | EEPROM-safe initialization and configuration writes | COMPLETE — [acceptance report](../reports/prompt_18.md#phase-d-acceptance). All 15 Release tests passed, including guarded begin, recovery and latest reads on six model selections. |
| [19](19_config-trust.md) | Observed configuration, verification and dirty state | COMPLETE — [acceptance report](../reports/prompt_19.md#phase-d-acceptance). All 16 Release tests passed. Partial verification retained the completed reads and detected drift. Guarded replay restored trust. |
| [48](48_audit-18-19.md) | Audit prompts 18–19 before adding settings and acquisition | COMPLETE — [acceptance report](../reports/prompt_48.md#phase-d-acceptance). All 16 Release tests passed, including renewed startup and EEPROM guards, partial verification and alert provenance across recovery. |
| [20](20_conversion-settings.md) | Conversion settings and timing | COMPLETE — [acceptance report](../reports/prompt_20.md#phase-d-acceptance). All 19 Release tests passed, including 384 steady profiles, 192 timing selections and shutdown during averaging. |
| [21](21_fresh-one-shot.md) | Fresh-conversion acquisition and explicit one-shot | COMPLETE — [acceptance report](../reports/prompt_21.md#phase-d-acceptance). All 20 Release tests passed, including guarded one-shot writes, single-use readiness and preservation of outputs on timeout. |
| [49](49_audit-20-21.md) | Audit prompts 20–21 before extending synchronous features | COMPLETE — [acceptance report](../reports/prompt_49.md#phase-d-acceptance). All 20 Release suites passed, including fresh reads after recovery, one-shot guard renewal and deadline clipping across clock wrap. |
| [22](22_limits-alert.md) | Temperature limits, therm mode and ALERT | COMPLETE — [acceptance report](../reports/prompt_22.md#phase-d-acceptance). All 22 Release suites passed, including ordered limit writes, eight pin routes and single delivery of an alert after a failed one-shot TEMP read. |
| [23](23_offset-feature.md) | Opt-in hardware temperature offset | COMPLETE — [acceptance report](../reports/prompt_23.md#phase-d-acceptance). All 22 Release suites passed. Tests verified guarded offset replay, preservation of unmanaged calibration, TMP116/N refusal before I²C, and fresh-sample attribution at both saturation endpoints. |
| [24](24_readonly-eeprom.md) | Read-only EEPROM shadows and traceability metadata | COMPLETE — [acceptance report](../reports/prompt_24.md#phase-d-acceptance). All 23 Release suites passed. Six-model traces verified the shadow maps and lock/busy handling. The public operations preserved seeded words and the private policy refused every protected payload before I²C. |
| [25](25_per-device-reset.md) | Guarded addressed reset and invalidation | COMPLETE — [acceptance report](../reports/prompt_25.md#phase-d-acceptance). All 25 Release suites passed. Tests verified the selected-address command, both waits, retained evidence after ambiguous writes and explicit recovery with managed or unmanaged offset. |
| [26](26_diagnostic-access.md) | Checked register reads and identity-first dumps | COMPLETE — [acceptance report](../reports/prompt_26.md#phase-d-acceptance). All 26 Release suites passed. Six-model traces covered every pointer byte and short reads at every dump position. |
| [27](27_sync-helpers-cache.md) | Synchronous API, samples and snapshots | COMPLETE — [acceptance report](../reports/prompt_27.md#phase-d-acceptance). All 27 Release suites passed. The extracted library passed six-model public tests for binding, profile recovery, cache lifetime and wrap-safe age. |
| [50](50_audit-22-27.md) | Audit prompts 22–27 before cooperative work | COMPLETE — [acceptance report](../reports/prompt_50.md#phase-d-acceptance). Independent reviews verified guarded mutations, diagnostics and sample publication. All 27 Release suites and the packaged six-model fixture passed. |
| [28](28_cooperative-admission.md) | Bus-silent job admission and exactly-once results | COMPLETE — [acceptance report](../reports/prompt_28.md#phase-d-acceptance). All 28 Release suites passed, including occupied-slot exclusion, deadline and callback evidence, and one-time result consumption. |
| [29](29_cooperative-config.md) | Cooperative initialization, configuration and recovery | COMPLETE — [acceptance report](../reports/prompt_29.md#phase-d-acceptance). All 29 Release suites passed. Literal traces verified recovery of drifted polarity, both limits and managed OFFSET where supported across all six models. |
| [30](30_cooperative-measurement.md) | Cooperative measurement jobs | COMPLETE — [acceptance report](../reports/prompt_30.md#phase-d-acceptance). All 30 Release suites and the tests-off consumer passed. The measurement suites cover bus interleaving, guarded one-shot, READY consumption and retention of read evidence at expiry. |
| [31](31_failure-recovery.md) | Cancellation, ambiguous effects, timeout and health | COMPLETE — [acceptance report](../reports/prompt_31.md#phase-d-acceptance). All 30 Release and UBSan trap suites passed, including 14 focused suites. The fault matrices, public wrap deadline and power-loss recovery were independently reviewed. |
| [32](32_variant-model-fixtures.md) | Independent variant fixtures | COMPLETE — [phase-d acceptance](../reports/prompt_32.md#phase-d-acceptance). The six BOM selections passed literal startup, readback, identity and interference fixtures. All 30 registered Release suites passed. |
| [33](33_native-suite.md) | Native qualification | COMPLETE — [phase-d acceptance](../reports/prompt_33.md#phase-d-acceptance). All 30 Release and UBSan trap tests passed. Nine independent headers compiled. The 45-file manifest export passed the tests-off consumer and six-model fixture. |
| [51](51_audit-28-33.md) | Audit prompts 28–33 before firmware and CLI integration | COMPLETE — [acceptance report](../reports/prompt_51.md#phase-d-acceptance). Release and UBSan trap each passed 30/30. The 45-file source export passed the consumer and six-model fixture. |
| [34](34_arduino-examples.md) | Arduino adapters and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_34.md#phase-d-acceptance) at `7952d5c` predates the [Wire fault correction](../reports/prompt_52.md#phase-c--independent-review). Hard wall time and post-fault controller quiescence remain NOT RUN residual obligations; the owner declined a logic analyzer on 2026-12-07. |
| [35](35_idf-examples.md) | Native ESP-IDF adapter and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_35.md#phase-d-acceptance). All 32 native tests and five S2/S3 links passed at `f0b5cc8`. Hard callback wall time and terminal controller quiescence after a fault remain NOT RUN residual obligations; the owner declined a logic analyzer on 2026-12-07. Stage 36 can consume the verified source. |
| [36](36_p4-consumer.md) | P4 consumer integration | COMPLETE — [phase-d acceptance](../reports/prompt_36.md#phase-d-acceptance). All 33 native tests, both standalone builds, the optional peer test, and three P4 and five S2/S3 firmware links passed on `1737292`. Hardware and the first busy-bus clear waveform remain unverified. |
| [52](52_audit-34-36.md) | Audit prompts 34–36 with P4 evidence where available | COMPLETE — [Acceptance report](../reports/prompt_52.md#phase-d-acceptance). Verified 33/33 native tests, all twelve firmware images, standalone consumers and peer cancellation/fault checks at `c7fdcae`. Stages 34–36 retain their timing, post-fault and electrical evidence gates. |
| [37](37_cli-baseline.md) | Shared observation CLI and wire protocol | COMPLETE — [Acceptance](../reports/prompt_37.md#phase-d-acceptance). All 35 native tests passed on clean source `4c70432`, including the compiled parser and golden transcripts. Stage 38 owns firmware wiring and links. |
| [38](38_cli-device-operations.md) | Device operations and firmware CLI | COMPLETE — All 36 native tests and seven protocol-v1 firmware links passed on clean source `13cc373`. Stage 39 consumes the protocol, fixture and verified image identities. [Acceptance](../reports/prompt_38.md#phase-d-acceptance) |
| [39](39_python-hil-runner.md) | Python HIL runner | COMPLETE — All 40 native tests and seven focused suites passed on clean source `7bab339`. Physical testing is NOT RUN. [Acceptance](../reports/prompt_39.md#phase-d-acceptance) |
| [53](53_audit-37-39.md) | Audit prompts 37–39 before physical qualification and packaging | COMPLETE — All 40 native tests and seven CLI firmware links passed on clean source `cab6b38`. The runner verified the seven application BINs. Physical qualification remains open. [Acceptance](../reports/prompt_53.md#phase-d-acceptance) |
| [40](40_hil-readonly.md) | Read-only hardware qualification | PARTIAL — One owner-confirmed TMP117 (TMP117AIDRVR, ID `0x0117`) at `0x4B` passed identity, CONFIG, TEMP, DATA_READY read-to-clear and EEPROM-shadow observations with zero data writes. TMP116/N, TMP117M/N, TMP119 and alert latches NOT RUN. [Physical record](../reports/prompt_40.md#physical-session-2026-12-05) |
| [42](42_package-docs.md) | Package and documentation | COMPLETE — CMake source, extracted and relocated consumers, installed TMP117/TMP102 coexistence, Doxygen, 44/44 native tests and 12 firmware links passed. Local pinned GitHub acquisition is blocked (WinError 10013); the stage 43 hosted job acquired and linked it. [Acceptance](../reports/prompt_42.md#phase-d-acceptance) |
| [55](55_audit-42.md) | Audit prompt 42 before CI and final closure | COMPLETE — Two independent reviews, 44/44 native tests, both 45-file archives, the relocated TMP117/TMP102 consumer and 12 firmware links passed at `64115f5`. Local pinned GitHub acquisition remains blocked; the stage 43 hosted job closed it. [Acceptance](../reports/prompt_55.md#phase-d-acceptance) |
| [43](43_ci-checkpoint.md) | First remote CI checkpoint | COMPLETE — All eight hosted jobs passed on `208715c`. Windows, GCC with fatal UBSan and Clang passed 45/45 each. Both package routes and twelve firmware links passed. [Acceptance](../reports/prompt_43.md#phase-d-acceptance) |
| [66](66_hil-runner-images.md) | HIL runner image inventory and read-only polling campaign | COMPLETE — All 45 native tests passed on `d2a80c1`. The inventory covers 29 images. Three model families passed compiled-fixture polling with zero data or mux writes. [Acceptance](../reports/prompt_66.md#phase-d-acceptance) |
| [67](67_hil-runner-campaigns.md) | Stage 41 runner campaigns and stage 66 runner gaps | COMPLETE — Campaigns `mode`, `avg`, `limits`, `offset`, `recover`, the watch and one-shot soaks, polling verdicts and the fixture stimulus period landed with 46/46 native tests after an independent review. CI passed on `35af3ec`; its ten receipts, including the 400 kHz bench profile, are in the inventory (41 images). [Report](../reports/prompt_67.md#acceptance) |
| [41](41_hil-volatile-soak.md) | Volatile hardware qualification and soak | COMPLETE — On 2026-12-08, under the owner's volatile grant, the owner-confirmed TMP117AIDRVR at 0x4B passed every volatile campaign at 400 and 100 kHz: mode and one-shot, cycle, averaging timing and abort, alert latches and therm hysteresis, routing registers, offset, invalidate/recover and the addressed reset, plus a 3,600-shot soak at 400 kHz, each with verified restoration. The 8 h and 1 h READY soaks ran on 2026-12-07. On 2026-12-09 the native IDF image and a second TMP117-compatible unit on COM18 provided further campaign, job and soak evidence, and both adapters failed visibly without writes at an empty address. The unattended series added 28,800-sample soaks and three passing MCU reboot trials. Endurance averaging was inconclusive in 20 COM3 iterations and one COM18 iteration. Failed COM18 reboot run 093250 retains its restoration hold after a separate session verified the restored profile. ALERT pin, MOD during a shot, power loss and other models stay NOT RUN (owner deferred the hardware). [Report](../reports/prompt_41.md) |
| [54](54_audit-40-41.md) | Audit prompts 40–41 once physical evidence exists | PARTIAL — Independent reviews covered the original 32 runs and 15 later runs. The audit corrected the READY intervals, one-shot duration and COM18 restoration record. All 48 native tests passed at `c50c190` with `clean_source: false`. Acceptance on clean committed source remains open. [Audit](../reports/prompt_54.md#phase-d-acceptance) |
| [69](69_firmware-ready-trace.md) | Firmware-timed DATA_READY trace and model-specific timing verdicts | PARTIAL — All 20 fixture repetitions restored successfully with a synthetic receipt. CI passed all eight jobs and qualified four S3 flash sets at `47de01b`. Durable copies, receipt import and the rehearsal with the imported IDF application remain open. [Report](../reports/prompt_69.md) |
| [70](70_hil-ready-timing.md) | Trace-based timing and DATA_READY loss on hardware | NOT_STARTED — needs stage 69's images and the fixtures stage 41 qualified. |
| [56](56_full-feature-contract.md) | Policy, ledger and API contract for every chip feature | PARTIAL — Three datasheet reviews passed on `0f63115`. All 46 native tests passed with the bench manifest present. Clean-source acceptance remains open. [Acceptance](../reports/prompt_56.md#phase-d-acceptance) |
| [57](57_verify-only-adoption.md) | Verify-only adoption, unverified reset, trigger-only one-shot | NOT_STARTED |
| [58](58_owner-loop-integration.md) | Wait hint and owner-loop integration for shared-bus consumers | NOT_STARTED |
| [62](62_audit-56-58.md) | Audit prompts 56–58 | NOT_STARTED |
| [59](59_bus-level-commands.md) | General-call reset, SMBus alert response, pointer-retained reads | NOT_STARTED |
| [60](60_eeprom-programming.md) | EEPROM programming, power-on defaults, general-purpose words | NOT_STARTED |
| [61](61_cli-runner-full-features.md) | CLI, HIL runner and examples for the full feature set | NOT_STARTED |
| [63](63_audit-59-61.md) | Audit prompts 59–61 | NOT_STARTED |
| [64](64_hil-nonvolatile-bus.md) | Physical adoption, EEPROM programming and bus-wide qualification | NOT_STARTED; each campaign needs an owner grant naming the action, unit and reload path; routed and multi-responder campaigns need runner support. |
| [65](65_audit-64.md) | Audit prompt 64 | NOT_STARTED; fixture-dependent |
| 44 | Final independent audit | NOT_STARTED — reviews stages 56–67 and 69 and available 40/41/54/64/65/70 physical evidence; absent physical results keep the overall result PARTIAL. |
| [68](68_repository-cleanup-release.md) | Repository cleanup and release preparation | NOT_STARTED — starts only on the owner's request once every other stage is COMPLETE or CLOSED; removal and tagging each need the owner's OK. |

The planning review covered the original 44 prompts and shared contracts.
Stage 4 verified archive integrity and documented the six exact BOM models,
identity rules and board conditions. TMP119M remains outside the selected scope.
Stage 6 reviewed the TMP117 E2E DATA_READY capture and retained its conflicting
routing details. The exact clear edge and TEMP byte latching remain unknown.
The related TMP116 thread and optional TI source code were inaccessible.
The subsequent completeness audit adds full per-chip source inventories and
46 mandatory register/behavior/exclusion rows, with focused additions to
32 prompts. The audit established obligations that each stage verifies against
its own deliverables. Stage 25 now explicitly depends on
stage 23 for nonfactory offset reset/recovery tests.
The handoff audit adds `Produces`/`Consumes` declarations to all 44 prompts,
originally 60 artifact IDs and 226 required-input links. Stage 17 additionally requires
16 and stage 23 requires 21. Research, private engines, public integration,
firmware source/link evidence and physical gates now have explicit boundaries
in [HANDOFFS](HANDOFFS.md). No implementation-stage status changed.

The 2026-11-17 review rechecked all 68 later findings and every earlier audit,
with responses in each report. That checkpoint had 61 producer IDs and 263
required-input links, including the stage 12 reusable register fake. Shared
safety, acquisition, offset and integration contracts are reconciled; the
checker now validates coverage IDs/owners and pinned PDF page anchors.
The configured PlatformIO launcher selects the active Core rather than the
inactive default installation. Reference PDF names from `19facbe` remain
descriptive and the original bytes stay pinned. No driver, MCU, CI or physical
qualification stage was executed by this review.

The cb73740 follow-up checks all 42 submitted top-level items and their nested
requests. It reconciles startup-origin defaults/invalidation, one-shot order
and provenance, bounded guard polling, SDK tick/budget admission, fixture
authority and CLI producer boundaries. Prior response overclaims and auditor
citation errors are explicitly corrected. No new implementation stage was run.
That checkpoint retained 61 producer IDs and 263 required-input links.

The 2026-11-18 second follow-up checks all 17 new findings. Startup now uses
only internal FIRST_ACK evidence; Config seeds/caller timestamps are deferred.
Lifecycle/reset, no-wait guard paths and all-settings SD wording agree across
consumers. Fixture grants must be read directly. Stage 10's register-validator
input brings current metadata to 61 producer IDs and 264 required-input links.
SDK evidence names the fixed bus-clear wait and pre-conversion overflow cap.
No implementation, MCU, CI or physical qualification stage was executed.

The [report index](../reports/index.md) separates completed preparation from
stage-owned evidence. Final commit/upstream synchronization is recorded in the
task handoff; use Git history to identify the commit containing this checkpoint.
A stage may be COMPLETE only when its owned exit criteria are met. A required
physical stage remains BLOCKED when invoked without a fixture; software tests
and compiled firmware never substitute for physical evidence.
