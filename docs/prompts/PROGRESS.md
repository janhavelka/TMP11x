# TMP11x implementation progress

**State:** All six model selections support guarded initialization and recovery, configuration verification and dirty-state tracking, typed conversion settings and timing estimates, latest and fresh temperature reads, and explicit one-shot acquisition. The driver also supports signed temperature limits, therm hysteresis, retained alert events and optional ALERT pin sampling.
TMP117/M/N and TMP119 preserve unmanaged calibration and support guarded volatile offset writes. Fresh samples record the calibration used. TMP116/N refuses offset operations before I²C.
All six models support read-only observations of individual EEPROM shadows and a non-atomic snapshot with identity and lock/busy evidence.
TMP117/M/N and TMP119 support guarded addressed reset. TMP116/N refuses reset before I²C.
All six models support checked register reads after binding. An ordered dump checks identity first and retains completed words and possible flag loss on failure.
The synchronous API can apply a full settings profile, return the last sample with its original acquisition evidence, and measure its age using the bound clock.
The cooperative slot retains its terminal result until a matching take. Configuration jobs use the shared Apply phases. LATEST, CONTINUOUS_FRESH and ONE_SHOT use the shared Acquisition phases.
**Target:** 70 stages in manifest order, including 14 audit checkpoints. Stages 56–67 (added 2026-12-05 and 2026-12-07) generalize the HIL runner and extend the library to every documented chip feature before the final audit. Stages 69 and 70 (added 2026-12-10) add a firmware-timed DATA_READY trace and qualify conversion timing with it. Stage 68 (added 2026-12-07) runs last: repository cleanup and release preparation after testing and soaks. TMP117 is primary, with all six selected BOM-model capability gates covered by every relevant stage.
**Release:** 1.0.0 on 2026-12-11 with the current feature set; see the [changelog](../../CHANGELOG.md).
**Resume after 1.0.0.** Resume stage [69](69_firmware-ready-trace.md) with the four matching CI flash sets. Stage [70](70_hil-ready-timing.md) still requires the accepted stage 69 images and fixture. Stage [56](56_full-feature-contract.md) can complete clean-source acceptance independently before 57. Keep retired stages archived and apply stage 68's separate release gate.
**Repository:** `main`, tracking `origin/main` at `https://github.com/janhavelka/TMP11x.git`.
**Preparation input HEAD:** `6c5e4496d5c896af689228d4bee4382a53c20626` (clean and synchronized at entry).
**Hardware:** Stage 40 is PARTIAL. On 2026-12-05 one Likal_coils head on COM3 answered at 0x4B with DEVICE_ID 0x0117 and passed the read-only campaign with zero sensor data writes. The owner confirmed a TMP117 (TMP117AIDRVR). On 2026-12-07 the stock runner repeated the read-only campaign with read-only polling and passed with the native IDF and the Arduino S3 image. [Rerun](../reports/prompt_40.md#stock-runner-rerun-2026-12-07) The owner then made 400 kHz the main rate and started the soak. Within the read-only grant, the runner's new `--soak-ready` mode passed a 10 min smoke soak, an 8 h soak (28,800 samples) at 400 kHz and a 1 h soak at 100 kHz with zero data writes. The runner inferred missed READY indications at about 0.04% (400 kHz) and 0.25% (100 kHz). At ordinary poll density, CONFIG reads overlapped the predicted conversion window for all 21 inferred missing indications. The exact clear edge remains unobserved. [Soak record](../hil/2026-12-07-likal-coils-u2-com3/README.md#read-only-soak-400-khz-main-and-100-khz) On 2026-12-08 the owner granted volatile writes and stage 41 passed the volatile campaigns at both rates and a 3,600-shot soak at 400 kHz with verified restoration. [Stage 41 record](../hil/2026-12-08-likal-coils-u2-com3/README.md) On 2026-12-09 IDF repeated the campaigns on COM3. The second, TMP117-compatible unit on COM18 passed the campaigns at 400 kHz and a 3,600-shot soak at 100 kHz. [IDF record](../hil/2026-12-09-likal-coils-u2-com3/README.md) · [Second unit](../hil/2026-12-09-likal-coils-com18/README.md)

**Unattended runs, December 9–10.** Each READY soak, the COM18 watch and the COM3 one-shot soak collected 28,800 samples. The one-shot samples spanned 9 h 11 min. Both 20-iteration endurance runs restored the baseline. AVG 1 timing was inconclusive in every COM3 iteration. COM18 had one inconclusive averaging result with no recorded cause. Two firmware mismatches stopped before sensor traffic. COM18 reboot run `093250` failed and `093338` stopped before writing. A separate session verified the restored profile, but the runner still requires authorized live readback. Three MCU reboot trials passed with the sensor powered. [COM3 unattended](../hil/2026-12-10-likal-coils-u2-com3/README.md) · [COM18 unattended](../hil/2026-12-10-likal-coils-com18/README.md)

**Last completed stage:** 54 (audit of the stage 40 and 41 fixture records).
**Last update:** 2026-12-12. Stage 54 passed clean-source acceptance at `f8a61ae`. Stage 56 still awaits acceptance. [Development history](../development-history.md)

Finished stages 1–33, 36–39, 42, 45–51, 53, 55, 66 and 67 were retired on
2026-12-11 after a per-stage audit confirmed their implementation at
`748f241`. Their prompts, reports, the preparation audits and the 2026-11
review responses stay in Git at `ba20399`; the
[development history](../development-history.md) lists each with its final
state. The 2026-12-05 owner direction superseded the preparation audits'
exclusions of EEPROM programming, general-call reset and alert response; see
the [stage 56 contract record](../reports/prompt_56.md) and the
[extension review response](audit-full-feature-extension.md#response--2026-12-07).

| Stage range | Objective | Current state and evidence |
|---|---|---|
| [34](34_arduino-examples.md) | Arduino adapters and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_34.md#phase-d-acceptance) at `7952d5c` predates the [Wire fault correction](../reports/prompt_52.md#phase-c--independent-review). Hard wall time and post-fault controller quiescence remain NOT RUN residual obligations; the owner declined a logic analyzer on 2026-12-07. |
| [35](35_idf-examples.md) | Native ESP-IDF adapter and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_35.md#phase-d-acceptance). All 32 native tests and five S2/S3 links passed at `f0b5cc8`. Hard callback wall time and terminal controller quiescence after a fault remain NOT RUN residual obligations; the owner declined a logic analyzer on 2026-12-07. Stage 36 can consume the verified source. |
| [52](52_audit-34-36.md) | Audit prompts 34–36 with P4 evidence where available | COMPLETE — [Acceptance report](../reports/prompt_52.md#phase-d-acceptance). Verified 33/33 native tests, all twelve firmware images, standalone consumers and peer cancellation/fault checks at `c7fdcae`. Stages 34–36 retain their timing, post-fault and electrical evidence gates. |
| [40](40_hil-readonly.md) | Read-only hardware qualification | PARTIAL — One owner-confirmed TMP117 (TMP117AIDRVR, ID `0x0117`) at `0x4B` passed identity, CONFIG, TEMP, DATA_READY read-to-clear and EEPROM-shadow observations with zero data writes. TMP116/N, TMP117M/N, TMP119 and alert latches NOT RUN. [Physical record](../reports/prompt_40.md#physical-session-2026-12-05) |
| [43](43_ci-checkpoint.md) | First remote CI checkpoint | COMPLETE — All eight hosted jobs passed on `208715c`. Windows, GCC with fatal UBSan and Clang passed 45/45 each. Both package routes and twelve firmware links passed. [Acceptance](../reports/prompt_43.md#phase-d-acceptance) |
| [41](41_hil-volatile-soak.md) | Volatile hardware qualification and soak | COMPLETE — On 2026-12-08, under the owner's volatile grant, the owner-confirmed TMP117AIDRVR at 0x4B passed every volatile campaign at 400 and 100 kHz: mode and one-shot, cycle, averaging timing and abort, alert latches and therm hysteresis, routing registers, offset, invalidate/recover and the addressed reset, plus a 3,600-shot soak at 400 kHz, each with verified restoration. The 8 h and 1 h READY soaks ran on 2026-12-07. On 2026-12-09 the native IDF image and a second TMP117-compatible unit on COM18 provided further campaign, job and soak evidence, and both adapters failed visibly without writes at an empty address. The unattended series added 28,800-sample soaks and three passing MCU reboot trials. Endurance averaging was inconclusive in 20 COM3 iterations and one COM18 iteration. Failed COM18 reboot run 093250 retains its restoration hold after a separate session verified the restored profile. ALERT pin, MOD during a shot, power loss and other models stay NOT RUN (owner deferred the hardware). [Report](../reports/prompt_41.md) |
| [54](54_audit-40-41.md) | Audit physical qualification evidence from stages 40–41 | COMPLETE — Independent reviews covered 47 archived runs. All 48 native tests passed on clean source at `f8a61ae`. Other models remain unqualified and COM18 run 093250 retains its restoration hold. [Audit](../reports/prompt_54.md#phase-d-acceptance) |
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
| [68](68_repository-cleanup-release.md) | Repository cleanup and release preparation | NOT_STARTED — the owner's 2026-12-11 request retired the finished stages and released 1.0.0 early; the full cleanup remains. starts only on the owner's request once every other stage is COMPLETE or CLOSED; removal and tagging each need the owner's OK. |

The [report index](../reports/index.md) lists the open stages' evidence. Final commit/upstream synchronization is recorded in the
task handoff; use Git history to identify the commit containing this checkpoint.
A stage may be COMPLETE only when its owned exit criteria are met. A required
physical stage remains BLOCKED when invoked without a fixture; software tests
and compiled firmware never substitute for physical evidence.
